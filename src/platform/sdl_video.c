/* SPDX-License-Identifier: GPL-2.0-only */
/* SDL3 presentation boundary. Original graphics decoding lives in ID_CA/VL. */
#include "sdl_video.h"
#include "sdl_audio.h"
#include "sdl_input.h"
#include "touch_overlay.h"
#include "touch_tracker.h"
#include "controller_input.h"
#include "controller_ui.h"
#include "virtual_input.h"
#include "engine/ID_TIME.h"
#include "engine/WL_CONTROLS.h"
#include "engine/ID_VL.h"
#include "engine/ID_IN.h"
#include "engine/WL_RENDER.h"
#include "engine/WL_MAIN.h"
#include "engine/WL_SAVE.h"
#include "engine/WL_DEMO.h"
#include "engine/WL_PROFILE.h"
#include "engine/WL_UI_CANVAS.h"
#include "engine/WL_UI_PRESENT.h"
#include "engine/WL_WORKSHOP.h"
#include "engine/game_identity.h"
#include "engine/game_context.h"
#include <stdlib.h>
#include <stdio.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <string.h>

static SDL_Window *window;
#ifdef __ANDROID__
static bool android_text_input;
static void UpdateAndroidTextInput(void)
{
    bool wanted=window && DemoLoopTextInput();
    if(wanted && android_text_input && !SDL_TextInputActive(window) && IN_SDLFocused()) {
        /* Android Back can dismiss the IME without a key event. Treat that as
           cancellation so the editor cannot become trapped without controls. */
        IN_MenuKeyEvent(sc_Escape,true);IN_MenuKeyEvent(sc_Escape,false);
        android_text_input=false;
        return;
    }
    if(wanted==android_text_input) return;
    VirtualInput_Clear();
    if(wanted) {
        /* Return must reach the save editor; SDL can otherwise consume it
           solely to hide the IME when the global hint is set. */
        (void)SDL_SetHint(SDL_HINT_RETURN_KEY_HIDES_IME,"0");
        if(SDL_StartTextInput(window)) android_text_input=true;
        else SDL_Log("Cannot start Android text input: %s",SDL_GetError());
    } else {
        if(window) (void)SDL_StopTextInput(window);
        android_text_input=false;
    }
}
#endif
static const game_context_t *vl_active_context = NULL;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_Texture *ui_texture;
static w3r_byte rgba[VL_PIXELS * 4], last_frame[VL_PIXELS], last_palette[768];
static w3r_byte ui_rgba[W3R_UI_CANVAS_PIXELS * 4], ui_palette[768];
static uint64_t ui_canvas_serial,ui_uploads;
static bool ui_uploaded;
static bool Fail(unsigned operation);
typedef struct { SDL_Texture *texture;w3r_byte *pixels,*rgba;wl_render_target target; } high_surface;
static high_surface high;
static bool high_resolution,enhanced_ui,render_auto,vsync,linear,smooth;

static uint64_t present_ns;
static bool high_smooth;
static wl_present_snapshot presentation;
static unsigned aspect;
static Uint64 auto_retry;
static wl_rectangle high_scene;
static unsigned render_width=640,render_height=480;
static int32_t high_depth[WL_TARGET_MAX_WIDTH];
static uint32_t high_time,high_death_cursor;
static unsigned high_death_phase;
static bool high_dying;
static uint64_t high_serial,high_uploads;
static bool high_world,high_uploaded;
static void FreeHigh(high_surface *s)
{ if(s->texture) SDL_DestroyTexture(s->texture);free(s->pixels);free(s->rgba);memset(s,0,sizeof(*s)); }
#ifdef WOLF3D_DISPLAY_TEST
static unsigned test_desktop_w,test_desktop_h;
static uint64_t surface_creations;
void VL_TestDesktopSize(unsigned w,unsigned h) { test_desktop_w=w;test_desktop_h=h;auto_retry=0; }
uint64_t VL_TestSurfaceCreations(void) { return surface_creations; }
SDL_Texture *VL_TestSceneTexture(void) { return high.texture; }
void VL_TestUICanvasEnabled(bool enabled) { enhanced_ui=enabled;ui_uploaded=false; }
uint64_t VL_TestUICanvasUploads(void) { return ui_uploads; }
#endif
static bool RenderSize(bool automatic,unsigned *w,unsigned *h)
{
    if(!automatic) return true;
#ifdef WOLF3D_DISPLAY_TEST
    if(test_desktop_w && test_desktop_h) return WL_AutoRenderSize(test_desktop_w,test_desktop_h,w,h);
#endif
    const SDL_DisplayMode *desktop=SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window));
    if(!desktop || desktop->w<320 || desktop->h<200) return SDL_SetError("Desktop rendering dimensions unavailable");
    if(!WL_AutoRenderSize((unsigned)desktop->w,(unsigned)desktop->h,w,h))
        return SDL_SetError("Unsupported desktop aspect for automatic rendering");
    return true;
}
static bool CreateHigh(high_surface *s,unsigned w,unsigned h)
{
    memset(s,0,sizeof(*s));
    if(!WL_RenderResolution(w,h)) return SDL_SetError("Unsupported rendering resolution");
    size_t bytes=(size_t)w*h;
    if(Fail(5)) return false;
    s->pixels=malloc(bytes);s->rgba=malloc(bytes*4);
    if(!s->pixels || !s->rgba || !WL_TargetInit(&s->target,s->pixels,bytes,w,h,w)) {
        FreeHigh(s);return SDL_SetError("Cannot allocate rendering surface");
    }
    if(Fail(6)) { FreeHigh(s);return false; }
    s->texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,(int)w,(int)h);
    if(!s->texture || !SDL_SetTextureScaleMode(s->texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST)) { FreeHigh(s);return false; }
#ifdef WOLF3D_DISPLAY_TEST
    ++surface_creations;
#endif
    return true;
}
static bool uploaded;
static uint64_t uploads;
/* Actual fullscreen state always comes from SDL flags. Only an outstanding
   asynchronous request has a target; it never masquerades as actual state. */
static bool integer_scale,pending,target,restore_size,size_pending;
static int window_w=960,window_h=720;
static Uint64 request_deadline;
static int applied_w,applied_h;
static SDL_RendererLogicalPresentation applied_mode=SDL_LOGICAL_PRESENTATION_DISABLED;
static bool suspended,timing_reset;
/* Simulation ticks count only foreground time. Engine deadlines live in this
   same domain, so a background interval cannot expire menus, fades or timers. */
static uint64_t paused_ns,pause_started_ns;
static char display_error[160];
static bool consumed[SDL_SCANCODE_COUNT];
#ifdef WOLF3D_DISPLAY_TEST
static unsigned fault;
uint64_t VL_TestSceneUploads(void) { return high_uploads; }
void VL_TestDisplayFailure(unsigned operation) { fault=operation; }
void VL_TestExpireDisplayRequest(void) { request_deadline=0; }
void VL_TestAppliedPresentation(int *width,int *height,int *mode)
{
    if(width) *width=applied_w;
    if(height) *height=applied_h;
    if(mode) *mode=(int)applied_mode;
}
static bool Fail(unsigned operation) { if(fault!=operation) return false;fault=0;SDL_SetError("Injected display failure");return true; }
#else
static bool Fail(unsigned operation) { (void)operation;return false; }
#endif
static uint64_t ActiveNS(uint64_t now_ns)
{
    if(suspended && pause_started_ns && now_ns>=pause_started_ns)
        return pause_started_ns>paused_ns?pause_started_ns-paused_ns:0;
    return now_ns>=paused_ns?now_ns-paused_ns:0;
}
uint64_t VL_GetTicksNS(void) { return ActiveNS(SDL_GetTicksNS()); }
/* Android app lifecycle events are only delivered to event watchers. Clear
   input there too: SDL may block the native thread during pause, so the main
   loop's suspended branch is not guaranteed to run. */
static bool SDLCALL LifecycleWatch(void *userdata, SDL_Event *event)
{
    (void)userdata;
    switch (event->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        if(!suspended) { pause_started_ns=SDL_GetTicksNS();suspended=true; }
        timing_reset=true;VirtualInput_Clear();
        Audio_SetPaused(true);IN_SDLFocusLost();break;
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        if(suspended && pause_started_ns) {
            uint64_t now_ns=SDL_GetTicksNS();
            paused_ns+=now_ns-pause_started_ns;pause_started_ns=0;
        }
        suspended=false;timing_reset=true;request_deadline=0;auto_retry=0;
        VirtualInput_Clear();IN_SDLFocusGained();break;
    default:break;
    }
    return true;
}
/* True only while the original simulation owns the frame: intermission,
   victory and loading presentations keep menu-like touch handling. */
static bool GameplayPresentation(void)
{
    ui_state state=DemoLoopState();
    if(state!=UI_GAME) return false;
    if(!GameRunning()) return false;
    return true;
}
/* One authoritative presentation/input context resolver for the frame. */
static int PresentationContext(void)
{
    ui_state state=DemoLoopState();
#ifdef __ANDROID__
    if(DemoLoopTextInput()) return TOUCH_CONTEXT_INFORMATIONAL;
#endif
    if(GameplayPresentation()) return WL_WorkshopEnabled()?TOUCH_CONTEXT_WORKSHOP:TOUCH_CONTEXT_GAMEPLAY;
    /* Startup artwork still needs navigation for touch-only players. */
    if(state==UI_RATING || state==UI_TITLE) return TOUCH_CONTEXT_MENU;
    if(WL_UiStartupArtwork(state)) return TOUCH_CONTEXT_INFORMATIONAL;
    if(state==UI_DEMO || state==UI_DONE) return TOUCH_CONTEXT_INFORMATIONAL;
    return TOUCH_CONTEXT_MENU;
}
static bool MenuLikeState(void)
{
    ui_state state=DemoLoopState();
    if(GameplayPresentation()) return false;
    if(state==UI_DEMO || state==UI_DONE) return false;
    return true;
}
#if defined(__ANDROID__) || defined(WOLF3D_DISPLAY_TEST)
/* The physical window -> logical step belongs to SDL; the shared transform
   owns logical -> original framebuffer. Both Classic 320x240 and Enhanced
   640x480 menus therefore end at the same authoritative menu geometry. */
static void DispatchMenuTap(float nx,float ny)
{
    int ww=0,wh=0;float x=0.0f,y=0.0f;
    if(!window || !SDL_GetWindowSize(window,&ww,&wh) || ww<1 || wh<1 ||
       !SDL_RenderCoordinatesFromWindow(renderer,(float)ww*nx,(float)wh*ny,&x,&y)) return;
    int lw=applied_w,lh=applied_h;
    SDL_RendererLogicalPresentation mode=applied_mode;
    if(lw<1 || lh<1 || !SDL_GetRenderLogicalPresentation(renderer,&lw,&lh,&mode)) return;
    if(enhanced_ui && (MenuLikeState() || WL_WorkshopEnabled())) {
        int design_x=0,design_y=0;
        if(!W3R_UiLogicalToDesign((int)x,(int)y,lw,lh,&design_x,&design_y)) return;
        VirtualInput_HandleDesignTap(design_x,design_y);return;
    }
    int legacy_x=0,legacy_y=0;
    if(!W3R_UiLogicalToLegacy((int)x,(int)y,lw,lh,false,&legacy_x,&legacy_y)) return;
    VirtualInput_HandleTap(legacy_x,legacy_y);
}
#endif
#ifdef __ANDROID__
/* Finger positions and SDL_RenderCoordinatesFromWindow both use window
   coordinates, so the safe area is applied in that same space. */
static void UpdateTouchLayout(void)
{
    int w=0,h=0;
    if(!window || !SDL_GetWindowSize(window,&w,&h) || w<1 || h<1) return;
    SDL_Rect safe={0};int sx=0,sy=0,sw=w,sh=h;
    if(SDL_GetWindowSafeArea(window,&safe) && safe.w>0 && safe.h>0 &&
       safe.x>=0 && safe.y>=0 && safe.x+safe.w<=w && safe.y+safe.h<=h) {
        sx=safe.x;sy=safe.y;sw=safe.w;sh=safe.h;
    }
    TouchOverlay_SetLayout(w,h,sx,sy,sw,sh);
}
static void HandleFinger(const SDL_Event *event)
{
    uint64_t now_ns=SDL_GetTicksNS();
    bool release=event->type==SDL_EVENT_FINGER_UP || event->type==SDL_EVENT_FINGER_CANCELED;
    if(!release) {
        float nx=event->tfinger.x,ny=event->tfinger.y;
        if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    }
    /* Physical liveness is tracked separately from overlay slot ownership. */
    switch(event->type) {
    case SDL_EVENT_FINGER_DOWN:
        TouchTracker_Down(event->tfinger.fingerID,now_ns);
        TouchOverlay_FingerDown(event->tfinger.fingerID,event->tfinger.x,event->tfinger.y);
        break;
    case SDL_EVENT_FINGER_MOTION:
        TouchTracker_Move(event->tfinger.fingerID,now_ns);
        TouchOverlay_FingerMove(event->tfinger.fingerID,event->tfinger.x,event->tfinger.y);
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        TouchTracker_Up(event->tfinger.fingerID,now_ns);
        TouchOverlay_FingerUp(event->tfinger.fingerID,event->type==SDL_EVENT_FINGER_CANCELED);
        break;
    default:break;
    }
}
static void ConsumeMenuTap(void)
{
    float nx=0.0f,ny=0.0f;
    if(!TouchOverlay_ConsumeTap(&nx,&ny)) return;
    DispatchMenuTap(nx,ny);
}
#endif
#ifdef WOLF3D_DISPLAY_TEST
void VL_TestMenuTap(float nx,float ny) { DispatchMenuTap(nx,ny); }
#endif
static bool Fullscreen(void) { return window && (SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN)!=0; }
static bool DisplayError(void)
{
    (void)SDL_strlcpy(display_error,SDL_GetError(),sizeof(display_error));
    SDL_Log("Display change failed: %s",display_error);return false;
}
static bool WorldPresentation(void)
{
    /* Intermission and end-text pages can live inside UI_GAME, but contain
       the original DOS interface rather than a widescreen world. */
    return GameRunning() && (DemoLoopState()==UI_GAME || DemoLoopState()==UI_DEMO) &&
        !GameIntermission() && !GameVictoryPresentation() && !GameLoadingScreen();
}
static bool ApplyPresentation(void)
{
    int w,h;if(!renderer || !SDL_GetRenderOutputSize(renderer,&w,&h)) return false;
    /* SDL integer mode enforces at least 1x and otherwise crops tiny windows.
       Fall back to fit below the corrected canvas's minimum drawable size. */
    int lw=320,lh=240;
    bool world=high_resolution && WorldPresentation();
    if(world && high_scene.width) { lw=(int)high_scene.width;lh=(int)high_scene.height; }
    else if(enhanced_ui && MenuLikeState()) { lw=W3R_UI_PRESENT_4X3_W;lh=W3R_UI_PRESENT_4X3_H; }
    /* Integer scaling belongs to the DOS canvas. Enhanced scenes fit the
       output independently, even when the menu uses integer scaling. */
    SDL_RendererLogicalPresentation mode=!world && integer_scale && w>=lw && h>=lh?
        SDL_LOGICAL_PRESENTATION_INTEGER_SCALE:SDL_LOGICAL_PRESENTATION_LETTERBOX;
    if(applied_mode==mode && applied_w==lw && applied_h==lh) return true;
    if(Fail(2) || !SDL_SetRenderLogicalPresentation(renderer,lw,lh,mode)) return false;
    applied_mode=mode;applied_w=lw;applied_h=lh;return true;
}
static bool SettingsFailure(high_surface *candidate)
{
    char saved[160];(void)SDL_strlcpy(saved,SDL_GetError(),sizeof(saved));
    (void)SDL_SetRenderVSync(renderer,vsync?1:0);
    (void)SDL_SetTextureScaleMode(texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
    if(ui_texture) (void)SDL_SetTextureScaleMode(ui_texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
    if(high.texture) (void)SDL_SetTextureScaleMode(high.texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
    FreeHigh(candidate);(void)SDL_SetError("%s",saved);return DisplayError();
}
static void RememberWindow(void)
{
    if(!window || pending || (SDL_GetWindowFlags(window)&(SDL_WINDOW_FULLSCREEN|SDL_WINDOW_MINIMIZED|SDL_WINDOW_MAXIMIZED))) return;
    int w,h;if(SDL_GetWindowSize(window,&w,&h) && w>0 && h>0) { window_w=w;window_h=h; }
}
static bool WindowSize(int w,int h) { return !Fail(3) && SDL_SetWindowSize(window,w,h); }
static void RefreshDisplay(void)
{
    if(!window) return;
    if(pending && Fullscreen()==target) {
        if(!target && restore_size) {
            restore_size=false;
            if(!WindowSize(window_w,window_h)) { (void)DisplayError();pending=false; }
            else size_pending=true;
        }
        int w=0,h=0;
        if(size_pending && SDL_GetWindowSize(window,&w,&h) && w==window_w && h==window_h) size_pending=false;
        if(!size_pending) { pending=false;IN_SDLDiscardInput(); }
    }
    if(pending && SDL_GetTicks()>=request_deadline) {
        pending=size_pending=restore_size=false;
        SDL_SetError("Window manager did not apply the display request");(void)DisplayError();IN_SDLDiscardInput();
    }
    RememberWindow();
}
bool VL_DisplayGet(display_settings *s)
{
    if(!window || !renderer || !s) return false;
    RefreshDisplay();memset(s,0,sizeof(*s));s->fullscreen=Fullscreen();s->integer=integer_scale;s->pending=pending;
    s->width=window_w;s->height=window_h;
    s->high_resolution=high_resolution;s->enhanced_ui=enhanced_ui;
    s->render_width=render_width;s->render_height=render_height;
    s->render_auto=render_auto;s->aspect=aspect;s->vsync=vsync;s->linear=linear;s->smooth=smooth;
    for(unsigned i=1;i<=5;++i) if(window_w==(int)i*320 && window_h==(int)i*240) s->scale=i;
    if(!SDL_GetRenderOutputSize(renderer,&s->pixel_width,&s->pixel_height)) return false;
    (void)SDL_strlcpy(s->error,display_error,sizeof(s->error));return true;
}
bool VL_DisplayPreferences(display_settings *s)
{
    if(!VL_DisplayGet(s)) return false;
    if(pending) s->fullscreen=target;
    return true;
}
bool VL_DisplaySet(const display_settings *s)
{
    if(!window || !renderer || !s || s->scale>5 || (!s->scale && (s->width<1 || s->height<1 || s->width>16384 || s->height>16384))) return SDL_SetError("Invalid display settings");
    RefreshDisplay();if(pending) return SDL_SetError("Fullscreen request still pending");
    unsigned rw=s->render_width?s->render_width:640,rh=s->render_height?s->render_height:480;
    if(!((rw==640 && rh==480) || (rw==1280 && rh==720) || (rw==1920 && rh==1080)) || s->aspect>5)
        return SDL_SetError("Unsupported rendering resolution/aspect");
    unsigned actual_w=rw,actual_h=rh;
    if(s->high_resolution && !RenderSize(s->render_auto,&actual_w,&actual_h)) return DisplayError();
    high_surface candidate={0};
    bool replace=s->high_resolution && (!high.texture || actual_w!=high.target.width || actual_h!=high.target.height);
    if(replace && !CreateHigh(&candidate,actual_w,actual_h)) return DisplayError();
    if(s->vsync!=vsync && (Fail(7) || !SDL_SetRenderVSync(renderer,s->vsync?1:0))) { return SettingsFailure(&candidate); }
    SDL_ScaleMode filter=s->linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST;
    if(Fail(8) || !SDL_SetTextureScaleMode(texture,filter) ||
       (ui_texture && !SDL_SetTextureScaleMode(ui_texture,filter)) ||
       (high.texture && !SDL_SetTextureScaleMode(high.texture,filter)) ||
       (candidate.texture && !SDL_SetTextureScaleMode(candidate.texture,filter))) {
        (void)SDL_SetRenderVSync(renderer,vsync?1:0);
        (void)SDL_SetTextureScaleMode(texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
        if(ui_texture) (void)SDL_SetTextureScaleMode(ui_texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
        if(high.texture) (void)SDL_SetTextureScaleMode(high.texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST);
        return SettingsFailure(&candidate);
    }
    RememberWindow();bool old_integer=integer_scale,old_enhanced_ui=enhanced_ui;
    integer_scale=s->integer;enhanced_ui=s->enhanced_ui;
    if(!ApplyPresentation()) { integer_scale=old_integer;enhanced_ui=old_enhanced_ui;return SettingsFailure(&candidate); }
    int old_w=window_w,old_h=window_h;
    if(s->scale) { window_w=(int)s->scale*320;window_h=(int)s->scale*240; }
    else { window_w=s->width;window_h=s->height; }
    if(s->fullscreen!=Fullscreen()) {
        IN_SDLCapture(window,false,false);IN_SDLDiscardInput();
        bool denied=Fail(4);
        if(Fail(1) || (!denied && ((s->fullscreen && !SDL_SetWindowFullscreenMode(window,NULL)) || !SDL_SetWindowFullscreen(window,s->fullscreen)))) {
            window_w=old_w;window_h=old_h;integer_scale=old_integer;enhanced_ui=old_enhanced_ui;
            char error[160];(void)SDL_strlcpy(error,SDL_GetError(),sizeof(error));
            (void)ApplyPresentation();(void)SDL_SetError("%s",error);return SettingsFailure(&candidate);
        }
        pending=true;target=s->fullscreen;restore_size=!target;request_deadline=SDL_GetTicks()+3000;
    } else if(!Fullscreen() && (window_w!=old_w || window_h!=old_h)) {
        if(!WindowSize(window_w,window_h)) {
            window_w=old_w;window_h=old_h;integer_scale=old_integer;enhanced_ui=old_enhanced_ui;
            char error[160];(void)SDL_strlcpy(error,SDL_GetError(),sizeof(error));
            (void)ApplyPresentation();(void)SDL_SetError("%s",error);return SettingsFailure(&candidate);
        }
        IN_SDLCapture(window,false,false);IN_SDLDiscardInput();
        pending=size_pending=true;target=false;request_deadline=SDL_GetTicks()+3000;
    }
    if(replace) { FreeHigh(&high);high=candidate; }
    if(!s->high_resolution) FreeHigh(&high);
    if(replace || high_resolution!=s->high_resolution || aspect!=s->aspect || render_auto!=s->render_auto || smooth!=s->smooth) high_uploaded=false;
    if(enhanced_ui!=old_enhanced_ui) ui_uploaded=false;
    high_resolution=s->high_resolution;render_width=rw;render_height=rh;
    aspect=s->aspect;render_auto=s->render_auto;vsync=s->vsync;linear=s->linear;smooth=s->smooth;auto_retry=0;
    display_error[0]=0;return true;
}
static bool Shortcut(const SDL_KeyboardEvent *key)
{
    unsigned code=(unsigned)key->scancode;
    if(code>=SDL_SCANCODE_COUNT) return false;
    if(consumed[code]) { if(key->type==SDL_EVENT_KEY_UP) consumed[code]=false;return true; }
    if(key->type!=SDL_EVENT_KEY_DOWN || key->repeat || !IN_SDLFocused()) return false;
    bool full=(code==SDL_SCANCODE_RETURN || code==SDL_SCANCODE_KP_ENTER) && (key->mod&SDL_KMOD_ALT);
    if(!full && code!=SDL_SCANCODE_F11 && code!=SDL_SCANCODE_F12) return false;
    if(code==SDL_SCANCODE_F12) {
        consumed[code]=true;
        if(!VL_Screenshot()) { (void)SDL_strlcpy(display_error,SDL_GetError(),sizeof(display_error));SDL_Log("Screenshot failed: %s",display_error); }
        return true;
    }
    consumed[code]=true;
    if(full) {
        if(key->mod&SDL_KMOD_LALT) consumed[SDL_SCANCODE_LALT]=true;
        if(key->mod&SDL_KMOD_RALT) consumed[SDL_SCANCODE_RALT]=true;
        IN_SDLDiscardInput();
    }
    display_settings s;if(!VL_DisplayGet(&s) || s.pending) return true;
    if(full) s.fullscreen=!s.fullscreen;else s.integer=!s.integer;
    (void)VL_DisplaySet(&s);return true;
}

const char *VL_Error(void) { return SDL_GetError(); }

void VL_Shutdown(void)
{
#ifdef __ANDROID__
    if(android_text_input && window) (void)SDL_StopTextInput(window);
    android_text_input=false;
#endif
    ControllerUI_Shutdown();
    VirtualInput_Shutdown();
    TouchTracker_Reset();
    SDL_RemoveEventWatch(LifecycleWatch,NULL);
    IN_SDLFocusLost();
#ifdef WOLF3D_DISPLAY_TEST
    test_desktop_w=test_desktop_h=0;surface_creations=0;
#endif
    present_ns=0;high_uploads=ui_uploads=0;smooth=high_smooth=false;FreeHigh(&high);high_resolution=high_uploaded=render_auto=vsync=linear=false;enhanced_ui=false;ui_uploaded=false;ui_canvas_serial=0;aspect=0;high_scene=(wl_rectangle){0};render_width=640;render_height=480;
    W3R_UiCanvasReset();
    SDL_DestroyTexture(ui_texture); ui_texture = NULL;
    SDL_DestroyTexture(texture); texture = NULL;
    TouchOverlay_ReleaseResources();
    SDL_DestroyRenderer(renderer); renderer = NULL;
    SDL_DestroyWindow(window); window = NULL;
    SDL_Quit();
    uploaded=false;integer_scale=pending=target=restore_size=size_pending=false;
    window_w=960;window_h=720;applied_mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    display_error[0]=0;memset(consumed,0,sizeof(consumed));IN_SDLFocusLost();
    suspended=false;timing_reset=false;paused_ns=pause_started_ns=0;request_deadline=0;auto_retry=0;
    vl_active_context = NULL;
}

bool VL_Startup(void)
{
    static game_context_t default_ctx;
    if (!GameContext_InitDefault(&default_ctx)) return false;
    return VL_StartupWithContext(&default_ctx);
}

bool VL_StartupWithContext(const game_context_t *ctx)
{
    const game_identity_t *identity = GameContext_Identity(ctx);
    if (!identity) return false;
    char error[512];
    VL_Shutdown();
    SDL_SetMainReady();
#ifdef __ANDROID__
    /* SDLActivity owns the Android lifecycle. Synthetic touch-mouse events are
       filtered in the input layer; restrict launch to landscape here. */
    (void)SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    (void)SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "0");
    /* Keep the native thread running so the main loop can pause deliberately
       instead of relying on SDL's blocking pause behaviour. */
    (void)SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) goto failed;
#ifdef __ANDROID__
    window = SDL_CreateWindow(identity->display_title, 960, 720, SDL_WINDOW_FULLSCREEN);
#else
    window = SDL_CreateWindow(identity->display_title, 960, 720, SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
#endif
    if (!window) goto failed;
    renderer = SDL_CreateRenderer(window, NULL);
    if (!renderer) goto failed;
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                SDL_TEXTUREACCESS_STREAMING, W3R_SCREEN_WIDTH, W3R_SCREEN_HEIGHT);
    if (!texture || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST)) goto failed;
    ui_texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   W3R_UI_DESIGN_W, W3R_UI_DESIGN_H);
    if (!ui_texture || !SDL_SetTextureScaleMode(ui_texture, SDL_SCALEMODE_NEAREST) ||
        !SDL_SetTextureBlendMode(ui_texture, SDL_BLENDMODE_BLEND) || !ApplyPresentation()) goto failed;
    /* Editor bridge is inert on desktop because the extra menu rows are
       compiled out; registering it here keeps the engine SDL-independent. */
    TouchOverlay_ConnectEditor();
    Controller_Init();
    ControllerUI_Init();
#ifdef __ANDROID__
    TouchOverlay_ClearAll();
    UpdateTouchLayout();
#endif
    TouchTracker_Reset();
    SDL_AddEventWatch(LifecycleWatch,NULL);
    suspended=false;timing_reset=false;paused_ns=pause_started_ns=0;
    IN_SDLReset();uploads = 0;
    vl_active_context = ctx;
    return true;
failed:
    (void)SDL_strlcpy(error,SDL_GetError(),sizeof(error));
    VL_Shutdown();
    (void)SDL_SetError("%s",error);
    return false;
}
static double RefreshRate(float current,float desktop)
{
    double rate=current;
    if(!(rate>=1.0 && rate<=10000.0)) rate=desktop;
    if(!(rate>=1.0 && rate<=10000.0)) rate=60.0;
    return rate>240.0?240.0:rate;
}
#ifdef WOLF3D_DISPLAY_TEST
double VL_TestRefreshRate(float current,float desktop) { return RefreshRate(current,desktop); }
#endif
double VL_MonitorRefreshRate(void)
{
    if(!window) return 60.0;
    SDL_DisplayID display=SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode *mode=SDL_GetCurrentDisplayMode(display);
    float current=mode?mode->refresh_rate:0.0f;
    if(current>=1.0f && current<=10000.0f) return RefreshRate(current,0.0f);
    mode=SDL_GetDesktopDisplayMode(display);
    return RefreshRate(current,mode?mode->refresh_rate:0.0f);
}
bool VL_VSyncPaced(double refresh)
{
    int interval=0;
    return renderer && SDL_GetRenderVSync(renderer,&interval) && interval!=0 &&
        (double)present_ns>=500000000.0/refresh;
}
uint64_t VL_GetTicks70(void) { return TimeCount_FromNS(ActiveNS(SDL_GetTicksNS())); }
bool VL_IsSuspended(void) { return suspended; }
bool VL_ConsumeTimingReset(void)
{
    if (!timing_reset) return false;
    timing_reset=false;return true;
}
void VL_Sleep(unsigned ms) { SDL_Delay(ms); }
uint64_t VL_TextureUploads(void) { return uploads; }

static bool VL_DrawScreen(void)
{
    if (!renderer || !texture) return false;
    bool changed=!uploaded || memcmp(last_frame,framebuffer,VL_PIXELS) || memcmp(last_palette,palette,768);
    bool world=WorldPresentation();
    /* Enhanced keeps one canvas for menus and a transparent native HUD layer
       over high-resolution gameplay. Classic and low-resolution gameplay never
       enter this path. */
    bool ui_canvas=enhanced_ui && (MenuLikeState() || (high_resolution && world));
    W3R_UiCanvasSetEnabled(ui_canvas);
    if(high_resolution && world) {
        unsigned tw=render_width,th=render_height;
        if(!RenderSize(render_auto,&tw,&th)) { (void)DisplayError();tw=high.target.width;th=high.target.height; }
        if(!high.texture || high.target.width!=tw || high.target.height!=th) {
            high_surface candidate;
            if(SDL_GetTicks()<auto_retry || !CreateHigh(&candidate,tw,th)) {
                if(SDL_GetTicks()>=auto_retry) { (void)DisplayError();auto_retry=SDL_GetTicks()+1000; }
                if(!high.texture) return false;
                tw=high.target.width;th=high.target.height;
            } else { FreeHigh(&high);high=candidate;high_uploaded=false;auto_retry=0; }
        }
        unsigned aw=4,ah=3;
        static const unsigned ratios[][2]={{4,3},{4,3},{16,9},{16,10},{21,9},{32,9}};
        if(aspect) { aw=ratios[aspect][0];ah=ratios[aspect][1]; }
        else {
            int pw,ph;if(!SDL_GetRenderOutputSize(renderer,&pw,&ph) || pw<1 || ph<1) return false;
            aw=(unsigned)pw;ah=(unsigned)ph;
            if((uint64_t)aw*3<(uint64_t)ah*4) { aw=4;ah=3; }
            if((uint64_t)aw*9>(uint64_t)ah*32) { aw=32;ah=9; }
        }
        wl_rectangle scene;
        if(!WL_AspectFit(tw,th,aw,ah,&scene)) return SDL_SetError("Invalid aspect geometry");
        if(memcmp(&scene,&high_scene,sizeof(scene))) high_uploaded=false;
        high_scene=scene;
    }
    if(!ApplyPresentation()) return false;
    uint32_t death_cursor=0;unsigned death_phase=GameDeathPresentation(&death_cursor);
    bool dying=world && gamestate.died;
    bool interpolate=high_resolution && smooth && world && (GameCanSave() || Demo_Active() || (dying && death_phase==1)) && (!dying || death_phase==1) && !gamestate.victoryflag;
    bool sampled=interpolate && WL_PresentSample(SDL_GetTicksNS(),&presentation);
    if(ui_canvas) {
        if(world) {
            if(WL_WorkshopEnabled()) {
                if(!WL_UiPresentWorkshop(high_scene.width,high_scene.height))
                    return SDL_SetError("Enhanced Workshop composition failed");
            } else {
                const wl_present_snapshot *hud=sampled?&presentation:WL_PresentCurrent();
                if(!WL_UiPresentGameplay(hud)) return SDL_SetError("Enhanced HUD composition failed");
            }
        } else if(!WL_UiPresentEnhanced()) return false;
    }
    if(high_resolution && world && (!high_uploaded || changed || world!=high_world || sampled || sampled!=high_smooth || dying!=high_dying || (dying && (death_phase!=high_death_phase || death_cursor!=high_death_cursor)) || (world && (high_time!=gamestate.TimeCount || high_serial!=WL_RenderSerial())))) {
        if(!WL_RenderSnapshot(&high.target,high_depth,WL_TARGET_MAX_WIDTH,world,high_scene.width,high_scene.height,enhanced_ui,sampled?&presentation:NULL,Audio_Pump)) return SDL_SetError("High-resolution scene rendering failed");
        WL_PROFILE_BEGIN(convert_start);
        /* Build words from RGBA bytes so the lookup is endian independent.
           malloc gives the destination the alignment required for word stores. */
        uint32_t colors[256];
        for(unsigned i=0;i<256;++i) {
            w3r_byte color[4];
            for(unsigned c=0;c<3;++c) { unsigned value=palette[i*3+c];color[c]=(w3r_byte)((value<<2)|(value>>4)); }
            color[3]=255;memcpy(&colors[i],color,sizeof(color));
        }
        for(unsigned y=0;y<high.target.height;++y) {
            if(y%32==0) Audio_Pump();
            const w3r_byte *source=high.pixels+(size_t)y*high.target.width;
            uint32_t *destination=(uint32_t *)high.rgba+(size_t)y*high.target.width;
            for(unsigned x=0;x<high.target.width;++x) destination[x]=colors[source[x]];
        }
        WL_PROFILE_END(convert,convert_start);
        WL_PROFILE_BEGIN(upload_start);
        if(!SDL_UpdateTexture(high.texture,NULL,high.rgba,(int)high.target.width*4)) return false;
        WL_PROFILE_END(upload,upload_start);
        high_smooth=sampled;high_death_cursor=death_cursor;high_death_phase=death_phase;high_dying=dying;
        high_uploaded=true;high_time=gamestate.TimeCount;high_world=world;high_serial=WL_RenderSerial();++high_uploads;
    }
    if (changed) {
        if (!VL_ConvertRGBA(rgba,sizeof(rgba)) ||
            !SDL_UpdateTexture(texture,NULL,rgba,W3R_SCREEN_WIDTH*4)) return false;
        memcpy(last_frame,framebuffer,VL_PIXELS); memcpy(last_palette,palette,768);
        uploaded = true; ++uploads;
    }
    if(ui_canvas && (!ui_uploaded || W3R_UiCanvasSerial()!=ui_canvas_serial ||
                     memcmp(ui_palette,palette,768))) {
        if(!ui_texture || !W3R_UiCanvasConvertRGBA(palette,ui_rgba,sizeof(ui_rgba)) ||
           !SDL_UpdateTexture(ui_texture,NULL,ui_rgba,W3R_UI_DESIGN_W*4)) return false;
        ui_canvas_serial=W3R_UiCanvasSerial();memcpy(ui_palette,palette,768);ui_uploaded=true;++ui_uploads;
    }
    int w,h;if(!SDL_GetRenderOutputSize(renderer,&w,&h)) return false;
    if(!SDL_SetRenderDrawColor(renderer,0,0,0,255) || !SDL_RenderClear(renderer)) return false;
    if(w<4 || h<3) return true;
    if(high_resolution && world) {
        SDL_FRect src={(float)high_scene.x,(float)high_scene.y,(float)high_scene.width,(float)high_scene.height};
        if(!SDL_RenderTexture(renderer,high.texture,&src,NULL)) return false;
        if(ui_canvas) {
            /* The design layer occupies the 4:3 corrected region inside the
               aspect-fitted scene. Widescreen margins remain world background. */
            wl_rectangle content;
            if(!WL_AspectFit(high_scene.width,high_scene.height,4,3,&content))
                return SDL_SetError("Invalid enhanced HUD geometry");
            SDL_FRect destination={(float)content.x,(float)content.y,
                                  (float)content.width,(float)content.height};
            if(!SDL_RenderTexture(renderer,ui_texture,NULL,&destination)) return false;
        }
        return true;
    }
    if(ui_canvas) return SDL_RenderTexture(renderer,ui_texture,NULL,NULL);
    return SDL_RenderTexture(renderer,texture,NULL,NULL);
}

static void SyncCapture(void) { RefreshDisplay();IN_SDLCapture(window,CT_Gameplay() && !pending,!pending); }
static bool WindowToOutput(float wx,float wy,float *ox,float *oy)
{
    int ww=0,wh=0,ow=0,oh=0;
    if(!window || !renderer) return false;
    if(!SDL_GetWindowSize(window,&ww,&wh) || ww<1 || wh<1) return false;
    if(!SDL_GetRenderOutputSize(renderer,&ow,&oh) || ow<1 || oh<1) return false;
    *ox=wx*(float)ow/(float)ww;*oy=wy*(float)oh/(float)wh;return true;
}
/* The overlay and the controller setup panel are independent full-output
   composition passes. SDL logical presentation belongs to the original game
   and can letterbox or crop; draw native-resolution controls only after
   temporarily restoring full-output coordinates, then put every renderer
   state field back so the presentation cache remains authoritative for the
   next frame. Touch controls never render beneath the setup panel. */
static void DrawOverlayPass(void)
{
    if(!renderer) return;
    int output_w=0,output_h=0;
    if(!SDL_GetRenderOutputSize(renderer,&output_w,&output_h) || output_w<1 || output_h<1) return;
    bool panel=ControllerUI_Active();
    /* Presentation is restored from the game cache after surface resets;
       preserve the remaining drawing state across this independent pass. */
    SDL_BlendMode blend=SDL_BLENDMODE_NONE;
    SDL_Color colour={0,0,0,0};
    SDL_Rect viewport,clip;
    float scale_x=1.0f,scale_y=1.0f;
    bool viewport_set=SDL_RenderViewportSet(renderer);
    bool clip_set=SDL_RenderClipEnabled(renderer);
    bool have_viewport=SDL_GetRenderViewport(renderer,&viewport);
    bool have_clip=SDL_GetRenderClipRect(renderer,&clip);
    bool have_scale=SDL_GetRenderScale(renderer,&scale_x,&scale_y);
    bool have_blend=SDL_GetRenderDrawBlendMode(renderer,&blend);
    bool have_colour=SDL_GetRenderDrawColor(renderer,&colour.r,&colour.g,&colour.b,&colour.a);
    if(!SDL_SetRenderLogicalPresentation(renderer,0,0,SDL_LOGICAL_PRESENTATION_DISABLED)) return;
    (void)SDL_SetRenderViewport(renderer,NULL);
    (void)SDL_SetRenderScale(renderer,1.0f,1.0f);
    (void)SDL_SetRenderClipRect(renderer,NULL);
    if(panel) (void)ControllerUI_Draw(renderer,output_w,output_h);
    else TouchOverlay_Draw(renderer);
    /* Restore from the cache used to draw the game frame. SDL can reset the
       renderer view asynchronously (surface recreation on Android); copying
       that reset state here would leave every later frame unscaled. */
    (void)SDL_SetRenderLogicalPresentation(renderer,applied_w,applied_h,applied_mode);
    (void)SDL_SetRenderViewport(renderer,viewport_set && have_viewport?&viewport:NULL);
    (void)SDL_SetRenderScale(renderer,have_scale?scale_x:1.0f,have_scale?scale_y:1.0f);
    (void)SDL_SetRenderClipRect(renderer,clip_set && have_clip?&clip:NULL);
    if(have_colour) (void)SDL_SetRenderDrawColor(renderer,colour.r,colour.g,colour.b,colour.a);
    if(have_blend) (void)SDL_SetRenderDrawBlendMode(renderer,blend);
}
bool VW_UpdateScreen(void)
{
    SyncCapture();Audio_Pump();
    if(!VL_DrawScreen()) return false;
    Audio_Pump();
    /* Composition boundary: native controls sit above the untouched game
       frame and disappear completely before the final present when hidden. */
    DrawOverlayPass();
    uint64_t start=SDL_GetTicksNS();bool ok=SDL_RenderPresent(renderer);
    present_ns=SDL_GetTicksNS()-start;
#ifdef WOLF3D_BENCHMARK
    WL_Profile.present+=present_ns;
#endif
    return ok;
}

bool VL_Capture(const char *path)
{
    SDL_Surface *surface;
    if (!path || !VL_DrawScreen()) return false;
    /* Read back the logical-scoped content while a logical presentation is
       active so SDL clips to the logical viewport and excludes letterbox bars;
       restore the presentation state afterwards. */
    SDL_RendererLogicalPresentation saved_mode;
    int logical_w=0,logical_h=0;
    bool have_presentation=SDL_GetRenderLogicalPresentation(renderer,&logical_w,&logical_h,&saved_mode);
    if(have_presentation &&
       !SDL_SetRenderLogicalPresentation(renderer,logical_w,logical_h,saved_mode)) return false;
    surface = SDL_RenderReadPixels(renderer, NULL);
    if(have_presentation) (void)SDL_SetRenderLogicalPresentation(renderer,logical_w,logical_h,saved_mode);
    if (!surface) return false;
    bool ok = SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    return ok;
}
#if defined(WOLF3D_DISPLAY_TEST) && defined(WOLF3D_TOUCH_COMPOSITION_TEST)
bool VL_TestCaptureComposed(const char *path)
{
    if (!path || !renderer || !VL_DrawScreen()) return false;
    DrawOverlayPass();
    SDL_RendererLogicalPresentation saved_mode;
    int logical_w=0,logical_h=0;
    bool have_presentation=SDL_GetRenderLogicalPresentation(renderer,&logical_w,&logical_h,&saved_mode);
    if(have_presentation &&
       !SDL_SetRenderLogicalPresentation(renderer,0,0,SDL_LOGICAL_PRESENTATION_DISABLED)) return false;
    SDL_Surface *surface = SDL_RenderReadPixels(renderer, NULL);
    if(have_presentation) (void)SDL_SetRenderLogicalPresentation(renderer,logical_w,logical_h,saved_mode);
    if (!surface) return false;
    bool ok = SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    return ok;
}
#endif

static void ResetRenderTargets(void)
{
    TouchOverlay_ReleaseResources();
    if(texture) { SDL_DestroyTexture(texture);texture=NULL; }
    if(ui_texture) { SDL_DestroyTexture(ui_texture);ui_texture=NULL; }
    uploaded=false;ui_uploaded=false;
    FreeHigh(&high);high_uploaded=false;auto_retry=0;
    applied_mode=SDL_LOGICAL_PRESENTATION_DISABLED;applied_w=applied_h=0;
    if(renderer) {
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,
                                  W3R_SCREEN_WIDTH,W3R_SCREEN_HEIGHT);
        if(!texture) (void)DisplayError();
        ui_texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,
                                     W3R_UI_DESIGN_W,W3R_UI_DESIGN_H);
        if(!ui_texture || !SDL_SetTextureScaleMode(ui_texture,linear?SDL_SCALEMODE_LINEAR:SDL_SCALEMODE_NEAREST) ||
           !SDL_SetTextureBlendMode(ui_texture,SDL_BLENDMODE_BLEND)) (void)DisplayError();
    }
}

bool VL_PollQuit(void)
{
#ifdef __ANDROID__
    UpdateAndroidTextInput();
#endif
    SyncCapture();
    TouchOverlay_SetContext(PresentationContext());
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
    TouchOverlay_SetMenuMode(MenuLikeState());
    TouchOverlay_SetTapPassthrough(!MenuLikeState() && WL_WorkshopEnabled());
#endif
    SDL_Event event;
    bool quit = false;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit = true;
        else if (event.type == SDL_EVENT_WINDOW_RESIZED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            /* Surface recreation or rotation: recompute logical presentation. */
            applied_mode=SDL_LOGICAL_PRESENTATION_DISABLED;applied_w=applied_h=0;
#ifdef __ANDROID__
            TouchTracker_Reset();
            UpdateTouchLayout();
#endif
        }
        else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            memset(consumed,0,sizeof(consumed));IN_SDLFocusLost();
            VirtualInput_Clear();
        }
        else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) IN_SDLFocusGained();
        else if (event.type == SDL_EVENT_RENDER_TARGETS_RESET ||
                 event.type == SDL_EVENT_RENDER_DEVICE_RESET) ResetRenderTargets();
        else if (event.type == SDL_EVENT_RENDER_DEVICE_LOST) { /* SDL reports an unrecoverable context. */
            (void)SDL_SetError("SDL renderer device lost");quit=true;
        }
        /* Events queued around a lifecycle transition must not become resumed input. */
        else if (suspended) continue;
        else if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED)
            Controller_HandleEvent(&event);
        else if (ControllerUI_Active()) {
            /* The native setup panel owns input while active. Convert window
               coordinates to renderer output pixels; never route to gameplay. */
            if(event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) {
                if(!ControllerUI_Key((int)event.key.key,event.type==SDL_EVENT_KEY_DOWN) &&
                   event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                   event.key.key==SDLK_ESCAPE) ControllerUI_Close();
            } else if(event.type==SDL_EVENT_TEXT_INPUT) {
                ControllerUI_Text(event.text.text);
            } else if(event.type==SDL_EVENT_MOUSE_MOTION) {
                float ox,oy; if(WindowToOutput(event.motion.x,event.motion.y,&ox,&oy)) ControllerUI_PointerMove(ox,oy);
            } else if(event.type==SDL_EVENT_MOUSE_BUTTON_DOWN || event.type==SDL_EVENT_MOUSE_BUTTON_UP) {
                if(event.button.button==SDL_BUTTON_LEFT) {
                    float ox,oy;
                    if(WindowToOutput(event.button.x,event.button.y,&ox,&oy)) {
                        if(event.type==SDL_EVENT_MOUSE_BUTTON_DOWN) ControllerUI_PointerDown(ox,oy);
                        else ControllerUI_PointerUp(ox,oy);
                    }
                }
            } else if(event.type==SDL_EVENT_FINGER_DOWN || event.type==SDL_EVENT_FINGER_MOTION ||
                      event.type==SDL_EVENT_FINGER_UP || event.type==SDL_EVENT_FINGER_CANCELED) {
                int ow=0,oh=0;
                if(renderer && SDL_GetRenderOutputSize(renderer,&ow,&oh) && ow>0 && oh>0) {
                    float ox=event.tfinger.x*(float)ow,oy=event.tfinger.y*(float)oh;
                    if(event.type==SDL_EVENT_FINGER_DOWN) ControllerUI_PointerDown(ox,oy);
                    else if(event.type==SDL_EVENT_FINGER_MOTION) ControllerUI_PointerMove(ox,oy);
                    else ControllerUI_PointerUp(ox,oy);
                }
            }
        }
#ifdef __ANDROID__
        else if(DemoLoopTextInput()) {
            /* IMEs deliver committed text separately from physical key
               scancodes. Never send these keys to gameplay bindings. */
            if(event.type==SDL_EVENT_TEXT_INPUT) IN_QueueText(event.text.text);
            else if(event.type==SDL_EVENT_KEY_DOWN) {
                unsigned scan=IN_MapSDLScancode((unsigned)event.key.scancode);
                if(scan==sc_Enter || scan==sc_Escape || scan==0x0e || scan==0x53 ||
                   scan==0x47 || scan==0x4f || scan==sc_LeftArrow || scan==sc_RightArrow) {
                    IN_MenuKeyEvent(scan,true);IN_MenuKeyEvent(scan,false);
                }
            }
        }
        else if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION ||
                 event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED)
            HandleFinger(&event);
        /* SDL can synthesise mouse events from touches; ignore those while a
           finger is down and for a short settling window afterwards. */
        else if (event.type == SDL_EVENT_MOUSE_MOTION) {
            if(!TouchTracker_Suppressed(SDL_GetTicksNS()))
                IN_SDLPointerMotion(event.motion.xrel,event.motion.yrel);
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            if(!TouchTracker_Suppressed(SDL_GetTicksNS()))
                IN_SDLMouseButton(event.button.button,event.type==SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
#else
        else if (event.type == SDL_EVENT_MOUSE_MOTION) IN_SDLPointerMotion(event.motion.xrel,event.motion.yrel);
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            IN_SDLMouseButton(event.button.button,event.type==SDL_EVENT_MOUSE_BUTTON_DOWN);
#endif
        else if(event.type==SDL_EVENT_KEY_DOWN || event.type==SDL_EVENT_KEY_UP) {
            if(!Shortcut(&event.key)) {
                if(event.type==SDL_EVENT_KEY_DOWN && event.key.repeat) IN_SDLRepeat((unsigned)event.key.scancode);
                else IN_SDLKey((unsigned)event.key.scancode,event.type==SDL_EVENT_KEY_DOWN);
            }
        }

    }
#ifdef __ANDROID__
    if(!ControllerUI_Active() && !DemoLoopTextInput()) ConsumeMenuTap();
#endif
    SyncCapture();return quit;
}

bool VL_Screenshot(void)
{
    return VL_ScreenshotWithContext(vl_active_context);
}

bool VL_ScreenshotWithContext(const game_context_t *ctx)
{
    const game_identity_t *identity = GameContext_Identity(ctx);
    if (!identity) return false;
    char *dir=SDL_GetPrefPath(NULL,identity->prefs_id);if(!dir) return false;
    char path[4096];bool ok=false;
    /* Monotonic suffix plus existence check prevents overwriting prior shots. */
    for(unsigned i=0;i<1000;++i) {
        int n=snprintf(path,sizeof(path),"%sscreenshot-%llu-%u.bmp",dir,(unsigned long long)SDL_GetTicksNS(),i);
        if(n<=0 || (size_t)n>=sizeof(path)) { SDL_SetError("Screenshot path too long");break; }
        SDL_PathInfo info;
        if(SDL_GetPathInfo(path,&info)) continue;
        ok=VL_Capture(path);break;
    }
    SDL_free(dir);return ok;
}
