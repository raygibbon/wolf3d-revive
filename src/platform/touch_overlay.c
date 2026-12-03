/* SPDX-License-Identifier: GPL-2.0-only */
/* Touch controls live entirely in the SDL presentation layer: no framebuffer,
   menu geometry, gameplay rule or original artwork is modified. */
#include "touch_overlay.h"
#include "engine/WL_CONTROLS.h"
#include <math.h>
#include <string.h>
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
#include <SDL3/SDL.h>
#include "tabler_icons.h"
static SDL_Texture *icon_texture;
#endif

void TouchOverlay_ReleaseResources(void)
{
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
    SDL_DestroyTexture(icon_texture);icon_texture=NULL;
#endif
}
#ifdef WOLF3D_TOUCH_COMPOSITION_TEST
bool TouchOverlay_TestIconsReady(void) { return icon_texture!=NULL; }
#endif

typedef enum {
    ROLE_NONE=0,
    ROLE_MOVE=W3R_TOUCH_MOVE,
    ROLE_FIRE=W3R_TOUCH_FIRE,
    ROLE_USE=W3R_TOUCH_USE,
    ROLE_WEAPON=W3R_TOUCH_WEAPON,
    ROLE_MENU=W3R_TOUCH_MENU,
    ROLE_STRAFE=W3R_TOUCH_STRAFE,
    ROLE_SWIPE=100,
    ROLE_RECOVERY=101,
    ROLE_MENU_DPAD=102,ROLE_MENU_CONFIRM=103,ROLE_MENU_BACK=104
} touch_role;
enum { MAX_FINGERS=12 };
#define NAV_DELAY_NS UINT64_C(350000000)
#define NAV_PERIOD_NS UINT64_C(110000000)
#define TOUCH_REFERENCE_WIDTH 960.0
#define TOUCH_TURN_SEPARATION 0.5625f /* 75% of the summed radii */

typedef struct { bool active;w3r_finger_id id;touch_role role;float last_x,last_y,origin_x,origin_y; } finger_slot;
static finger_slot fingers[MAX_FINGERS];
static touch_config config;
static unsigned controller_count;
static bool menu_mode,tap_passthrough,last_visible;
static int context=TOUCH_CONTEXT_MENU;
static unsigned last_style=TOUCH_STYLE_CLASSIC,last_scheme;
static bool last_swap;
static int win_w=960,win_h=720,safe_x,safe_y,safe_w=960,safe_h=720;
static float move_x,move_y,camera_x,camera_y,turn_pixels;
static double turn_remainder;
static int menu_nav_direction;
static uint64_t nav_start_ns,nav_last_ns;
static bool held[2]; /* fire, use */
static unsigned pending_ui,pending_press;
static bool pending_tap;
static float tap_x,tap_y;
static bool editing,edit_finger_active;
static int edit_index;
static w3r_finger_id edit_finger;
static float edit_grab_x,edit_grab_y;
static touch_config edit_snapshot;
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
static int draw_role;
#endif

static void LoadConfig(void)
{
    /* Gameplay and menu controls are independently customisable. The editor
       always edits the gameplay surface, even when opened from the menu. The
       context, not the generic menu-mapping flag, selects the menu layout so
       headless callers that only toggle input mapping keep gameplay geometry. */
    if(context==TOUCH_CONTEXT_MENU && menu_mode && !editing) TouchConfig_GetMenu(&config);
    else TouchConfig_Get(&config);
}
static float Clamp(float value,float low,float high)
{ return value<low?low:value>high?high:value; }
static bool Visible(const touch_config *cfg)
{
    if(context==TOUCH_CONTEXT_INFORMATIONAL) return false;
    ct_gamepad_config gamepad;
    CT_GamepadGet(&gamepad);
    if(cfg->visibility==TOUCH_VISIBILITY_ALWAYS) return true;
    if(cfg->visibility==TOUCH_VISIBILITY_HIDDEN) return false;
    if(gamepad.manual_override) return true;
    if(!gamepad.auto_hide) return true;
    return controller_count==0;
}
void TouchOverlay_SetLayout(int w,int h,int sx,int sy,int sw,int sh)
{
    TouchConfig_ConnectLayoutValidator(TouchOverlay_LayoutValid);
    TouchConfig_ConnectMenuLayoutValidator(TouchOverlay_LayoutValidMenu);
    if(w>0 && h>0) { win_w=w;win_h=h; }
    safe_x=sx;safe_y=sy;safe_w=sw;safe_h=sh;
    if(safe_w<=0 || safe_h<=0) { safe_x=0;safe_y=0;safe_w=win_w;safe_h=win_h; }
    /* Gameplay and menu geometry are independent; recover each one without
       disturbing a valid sibling. The editor owns its staged gameplay layout,
       so an in-progress edit is never reset from under the finger. */
    touch_config gameplay,menu;
    TouchConfig_Get(&gameplay);TouchConfig_GetMenu(&menu);
    if(!editing && !TouchOverlay_LayoutValid(&gameplay)) {
        TouchConfig_ResetLayout(&gameplay);(void)TouchConfig_Set(&gameplay);
    }
    if(!TouchOverlay_LayoutValidMenu(&menu)) {
        TouchConfig_ResetLayout(&menu);(void)TouchConfig_SetMenu(&menu);
    }
    LoadConfig();
    TouchOverlay_ClearAll();
}
void TouchOverlay_SetControllerCount(unsigned count)
{
    LoadConfig();
    bool was=Visible(&config);
    controller_count=count;
    if(was!=Visible(&config)) TouchOverlay_ClearAll();
}
void TouchOverlay_SetMenuMode(bool menu)
{
    if(menu_mode!=menu) { menu_mode=menu;TouchOverlay_ClearAll(); }
}
void TouchOverlay_SetContext(int new_context)
{
    if(context!=new_context) { context=new_context;TouchOverlay_ClearAll(); }
    /* Menus and information screens route taps/navigation; gameplay and the
       workshop editor own their live control surfaces. */
    TouchOverlay_SetMenuMode(new_context==TOUCH_CONTEXT_MENU ||
                              new_context==TOUCH_CONTEXT_INFORMATIONAL);
}
int TouchOverlay_Context(void) { return context; }
void TouchOverlay_SetTapPassthrough(bool enabled)
{
    if(tap_passthrough!=enabled) { tap_passthrough=enabled;TouchOverlay_ClearAll(); }
}
bool TouchOverlay_Visible(void)
{
    LoadConfig();return Visible(&config);
}
static int LayoutIndex(int role)
{
    switch(role) {
    case ROLE_MOVE:case ROLE_MENU_DPAD:return TOUCH_LAYOUT_MOVE;
    case ROLE_FIRE:case ROLE_MENU_CONFIRM:return TOUCH_LAYOUT_FIRE;
    case ROLE_USE:case ROLE_MENU_BACK:return TOUCH_LAYOUT_USE;
    case ROLE_WEAPON:return TOUCH_LAYOUT_WEAPON;
    case ROLE_MENU:return TOUCH_LAYOUT_MENU;
    case ROLE_STRAFE:return TOUCH_LAYOUT_CAMERA;
    default:return -1;
    }
}
static int LayoutRole(int index)
{
    static const int roles[]={ROLE_MOVE,ROLE_FIRE,ROLE_USE,ROLE_WEAPON,ROLE_MENU,ROLE_STRAFE};
    return index>=0 && index<TOUCH_LAYOUT_COUNT?roles[index]:ROLE_NONE;
}
static float Unit(const touch_config *cfg)
{
    float shortest=(float)(safe_w<safe_h?safe_w:safe_h);
    return shortest*(float)cfg->size/100.0f*(float)cfg->scale/100.0f;
}
/* One geometry function, driven by an explicit config snapshot. It has no
   configuration side effects, so candidate positions survive validation. */
static void Centre(int which,const touch_config *cfg,float *x,float *y,float *radius)
{
    int index=LayoutIndex(which);
    float factor=0.040f,individual=1.0f;
    float fx=0.07f,fy=0.07f;
    if(index>=0) {
        fx=(float)cfg->control[index].x/1000.0f;
        fy=(float)cfg->control[index].y/1000.0f;
        individual=(float)cfg->control[index].scale/100.0f;
        if(index==TOUCH_LAYOUT_MOVE || index==TOUCH_LAYOUT_CAMERA) factor=0.125f;
        else if(index==TOUCH_LAYOUT_FIRE) factor=0.085f;
        else if(index==TOUCH_LAYOUT_USE) factor=0.070f;
        else if(index==TOUCH_LAYOUT_WEAPON) factor=0.042f;
        else if(index==TOUCH_LAYOUT_MENU) factor=0.050f;
    }
    float r=Unit(cfg)*factor*individual;
    float sw=(float)safe_w,sh=(float)safe_h;
    float maximum=(sw<sh?sw:sh)*0.5f;
    if(r>maximum) r=maximum;
    float px=(float)safe_x+fx*sw,py=(float)safe_y+fy*sh;
    *x=Clamp(px,(float)safe_x+r,(float)safe_x+sw-r);
    *y=Clamp(py,(float)safe_y+r,(float)safe_y+sh-r);
    *radius=r;
}
bool TouchOverlay_ControlBounds(int role,float *x,float *y,float *radius)
{
    LoadConfig();
    if(LayoutIndex(role)<0) return false;
    Centre(role,&config,x,y,radius);
    return true;
}
/* Validates every proposed control at once, including global or individual
   scale changes. Centring clamps each circle inside the safe area. Disabled
   controls and controls that are inactive for the selected scheme/context do
   not reserve touch space, matching the runtime pick policy. */
static bool LayoutActive(const touch_config *cfg,unsigned index,bool menu_context)
{
    if(!cfg->control[index].enabled) return false;
    if(menu_context && index>TOUCH_LAYOUT_USE) return false;
    if(cfg->aim_scheme==1 && index==TOUCH_LAYOUT_STRAFE) return false;
    return true;
}
static bool LayoutValidInternal(const touch_config *cfg,bool menu_context)
{
    if(!cfg) return false;
    float x[TOUCH_LAYOUT_COUNT],y[TOUCH_LAYOUT_COUNT],r[TOUCH_LAYOUT_COUNT];
    bool active[TOUCH_LAYOUT_COUNT];
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        Centre(LayoutRole((int)i),cfg,&x[i],&y[i],&r[i]);
        active[i]=LayoutActive(cfg,i,menu_context);
    }
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) for(unsigned j=i+1;j<TOUCH_LAYOUT_COUNT;++j) {
        if(!active[i] || !active[j]) continue;
        float dx=x[i]-x[j],dy=y[i]-y[j],sum=r[i]+r[j];
        if(dx*dx+dy*dy<sum*sum*TOUCH_TURN_SEPARATION) return false;
    }
    return true;
}
bool TouchOverlay_LayoutValid(const touch_config *cfg)
{ return LayoutValidInternal(cfg,false); }
bool TouchOverlay_LayoutValidMenu(const touch_config *cfg)
{ return LayoutValidInternal(cfg,true); }
static bool InSafe(float px,float py)
{
    return px>=(float)safe_x && px<=(float)safe_x+(float)safe_w &&
           py>=(float)safe_y && py<=(float)safe_y+(float)safe_h;
}
static bool Inside(int role,float px,float py,const touch_config *cfg)
{
    float x,y,r;Centre(role,cfg,&x,&y,&r);
    float dx=px-x,dy=py-y;
    return dx*dx+dy*dy<=r*r;
}
/* The single visibility/interaction policy used by both drawing and picking.
   Unavailable controls are invisible and cannot consume a touch. */
static bool MenuRecoveryNeeded(const touch_config *cfg)
{
    return context==TOUCH_CONTEXT_MENU && menu_mode && (!cfg->control[0].enabled || !cfg->control[1].enabled || !cfg->control[2].enabled);
}
static bool ControlAvailable(int role,const touch_config *cfg)
{
    if(role==ROLE_RECOVERY)
        return (!Visible(cfg) && cfg->visibility==TOUCH_VISIBILITY_HIDDEN) || (Visible(cfg) && MenuRecoveryNeeded(cfg));
    int index=LayoutIndex(role);
    if(index<0 || !Visible(cfg)) return false;
    if(editing) return true; /* all five controls stay usable while editing */
    if(!cfg->control[index].enabled) return false;
    if(role==ROLE_STRAFE && cfg->aim_scheme!=0) return false;
    if(menu_mode && role==ROLE_WEAPON) return false;
    return true;
}
static touch_role Pick(float px,float py,const touch_config *cfg)
{
    static const int buttons[]={ROLE_FIRE,ROLE_USE,ROLE_WEAPON,ROLE_MENU,ROLE_STRAFE,ROLE_MOVE};
    static const int menu_buttons[]={ROLE_MENU_CONFIRM,ROLE_MENU_BACK,ROLE_MENU_DPAD};
    if(menu_mode && !editing) {
        for(unsigned i=0;i<sizeof(menu_buttons)/sizeof(menu_buttons[0]);++i)
            if(ControlAvailable(menu_buttons[i],cfg) && Inside(menu_buttons[i],px,py,cfg))
                return (touch_role)menu_buttons[i];
        return ROLE_NONE;
    }
    for(unsigned i=0;i<sizeof(buttons)/sizeof(buttons[0]);++i)
        if(ControlAvailable(buttons[i],cfg) && Inside(buttons[i],px,py,cfg))
            return (touch_role)buttons[i];
    /* The only implicit surface is Modern swipe-to-turn. It is invisible, is
       disabled by menus/editing/Classic and starts anywhere unoccupied. */
    float aim_fraction=(px-(float)safe_x)/(float)safe_w;
    bool in_aim=cfg->aim_side ? aim_fraction<=1.0f-(float)cfg->aim_start/100.0f
                              : aim_fraction>=(float)cfg->aim_start/100.0f;
    if(!menu_mode && !editing && cfg->aim_scheme==1 && cfg->style==TOUCH_STYLE_MODERN &&
       Visible(cfg) && InSafe(px,py) && in_aim) return ROLE_SWIPE;
    return ROLE_NONE;
}
static finger_slot *Find(w3r_finger_id finger)
{
    for(unsigned i=0;i<MAX_FINGERS;++i)
        if(fingers[i].active && fingers[i].id==finger) return &fingers[i];
    return NULL;
}
bool TouchOverlay_FingerHeld(w3r_finger_id finger) { return Find(finger)!=NULL; }
static bool RoleHeld(touch_role role)
{
    for(unsigned i=0;i<MAX_FINGERS;++i)
        if(fingers[i].active && fingers[i].role==role) return true;
    return false;
}
static void Recompute(void)
{
    held[0]=RoleHeld(ROLE_FIRE);held[1]=RoleHeld(ROLE_USE);
    camera_x=camera_y=0.0f;
    for(unsigned i=0;i<MAX_FINGERS;++i) if(fingers[i].active && fingers[i].role==ROLE_STRAFE) {
        float x,y,r;Centre(ROLE_STRAFE,&config,&x,&y,&r);
        float dx=(fingers[i].last_x-x)/(r>1.0f?r:1.0f),dy=(fingers[i].last_y-y)/(r>1.0f?r:1.0f);
        float length=sqrtf(dx*dx+dy*dy);if(length>1.f) { dx/=length;dy/=length; }
        camera_x=dx;camera_y=dy;break;
    }
    move_x=move_y=0.0f;
    finger_slot *move=NULL;float best= -1.0f;
    /* Several fingers may own the same analog control. Use the one with the
       largest displacement so lifting another finger cannot strand movement. */
    for(unsigned i=0;i<MAX_FINGERS;++i) if(fingers[i].active &&
       fingers[i].role==(menu_mode?ROLE_MENU_DPAD:ROLE_MOVE)) {
        float x,y,r;Centre(ROLE_MOVE,&config,&x,&y,&r);
        if(config.floating && !menu_mode) { x=fingers[i].origin_x;y=fingers[i].origin_y; }
        float dx=(fingers[i].last_x-x)/(r>1.0f?r:1.0f);
        float dy=(fingers[i].last_y-y)/(r>1.0f?r:1.0f);
        float length=sqrtf(dx*dx+dy*dy);
        if(length>best) { best=length;move=&fingers[i]; }
    }
    if(move) {
        float x,y,r;Centre(ROLE_MOVE,&config,&x,&y,&r);
        if(config.floating && !menu_mode) { x=move->origin_x;y=move->origin_y; }
        float dx=(move->last_x-x)/(r>1.0f?r:1.0f);
        float dy=(move->last_y-y)/(r>1.0f?r:1.0f);
        float length=sqrtf(dx*dx+dy*dy);
        if(length>1.0f) { dx/=length;dy/=length; }
        move_x=dx;move_y=dy;
    }
}
static void Press(touch_role role)
{
    if(editing) return; /* editing never activates an underlying control */
    if(menu_mode) {
        switch(role) {
        case ROLE_MENU_CONFIRM:pending_ui|=W3R_UI_CONFIRM;break;
        case ROLE_MENU_BACK:pending_ui|=W3R_UI_BACK;break;
        case ROLE_RECOVERY: {
            /* Restore navigation for this session without overwriting the saved profile. */
            touch_config recovered=config;
            for(unsigned i=0;i<3;++i) recovered.control[i].enabled=true;
            (void)TouchConfig_SetMenu(&recovered);
            break;
        }
        default:break;
        }
        return;
    }
    switch(role) {
    case ROLE_WEAPON:pending_ui|=W3R_UI_WEAPON_NEXT;break;
    case ROLE_MENU:case ROLE_RECOVERY:pending_ui|=W3R_UI_MENU;break;
    default:break;
    }
}
static bool ApplyCandidate(const touch_config *candidate)
{
    if(!TouchOverlay_LayoutValid(candidate)) return false;
    (void)TouchConfig_Set(candidate);return true;
}
static void EditorExitBounds(bool save,float *x,float *y,float *r)
{
    *x=(float)safe_x+(save?0.40f:0.60f)*(float)safe_w;
    *y=(float)safe_y+0.09f*(float)safe_h;
    *r=0.055f*(float)(safe_w<safe_h?safe_w:safe_h);
}
static void UpdateMenuNavigation(void);
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny)
{
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    if(Find(finger)) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    LoadConfig();
    touch_role role=ROLE_NONE;
    if(editing) {
        float bx,by,br;
        EditorExitBounds(true,&bx,&by,&br);
        if((px-bx)*(px-bx)+(py-by)*(py-by)<=br*br) { TouchOverlay_ApplyEdit();return; }
        EditorExitBounds(false,&bx,&by,&br);
        if((px-bx)*(px-bx)+(py-by)*(py-by)<=br*br) { TouchOverlay_CancelEdit();return; }
        role=Pick(px,py,&config);
        int index=LayoutIndex(role);
        if(index<0 || edit_finger_active) return;
        float x,y,r;Centre(role,&config,&x,&y,&r);(void)r;
        edit_index=index;edit_finger=finger;edit_finger_active=true;
        edit_grab_x=px-x;edit_grab_y=py-y;
        return;
    }
    if(Visible(&config)) {
        if(MenuRecoveryNeeded(&config) && Inside(ROLE_RECOVERY,px,py,&config)) role=ROLE_RECOVERY;
        else role=Pick(px,py,&config);
    }
    else if(config.visibility==TOUCH_VISIBILITY_HIDDEN && Inside(ROLE_RECOVERY,px,py,&config))
        role=ROLE_RECOVERY;
    if(role==ROLE_NONE) {
        /* A tap outside a visible control reaches the original menu pixels;
           it never becomes an arbitrary hidden navigation region. */
        if(menu_mode || tap_passthrough) { pending_tap=true;tap_x=nx;tap_y=ny; }
        return;
    }
    if(role==ROLE_STRAFE && RoleHeld(role)) return;
    for(unsigned i=0;i<MAX_FINGERS;++i) if(!fingers[i].active) {
        fingers[i]=(finger_slot){true,finger,role,px,py,px,py};
        if(role==ROLE_FIRE) pending_press|=CT_VFIRE;
        if(role==ROLE_USE) pending_press|=CT_VUSE;
        Press(role);Recompute();if(menu_mode) UpdateMenuNavigation();return;
    }
}
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny)
{
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    if(editing) {
        if(!edit_finger_active || finger!=edit_finger) return;
        LoadConfig();
        float px=(float)win_w*nx-edit_grab_x,py=(float)win_h*ny-edit_grab_y;
        float x,y,r;Centre(LayoutRole(edit_index),&config,&x,&y,&r);
        px=Clamp(px,(float)safe_x+r,(float)safe_x+(float)safe_w-r);
        py=Clamp(py,(float)safe_y+r,(float)safe_y+(float)safe_h-r);
        unsigned cx=(unsigned)((px-(float)safe_x)*1000.0f/(float)safe_w+0.5f);
        unsigned cy=(unsigned)((py-(float)safe_y)*1000.0f/(float)safe_h+0.5f);
        if(cx>1000U) cx=1000U;
        if(cy>1000U) cy=1000U;
        touch_config candidate=config;
        candidate.control[edit_index].x=cx;candidate.control[edit_index].y=cy;
        if(ApplyCandidate(&candidate)) config=candidate;
        return;
    }
    finger_slot *slot=Find(finger);
    if(!slot) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    /* Ownership is fixed at press time. Crossing another control's circle
       cannot retarget this finger or activate a second control. */
    if(slot->role==ROLE_SWIPE) turn_pixels+=px-slot->last_x;
    slot->last_x=px;slot->last_y=py;
    if(slot->role==ROLE_MOVE || slot->role==ROLE_STRAFE || slot->role==ROLE_MENU_DPAD) { Recompute();if(menu_mode) UpdateMenuNavigation(); }
}
void TouchOverlay_FingerUp(w3r_finger_id finger,bool cancelled)
{
    if(editing) {
        if(edit_finger_active && finger==edit_finger) { edit_finger_active=false;Recompute(); }
        return;
    }
    finger_slot *slot=Find(finger);
    if(!slot) return;
    touch_role role=slot->role;
    slot->active=false;slot->role=ROLE_NONE;
    if(cancelled && (role==ROLE_FIRE || role==ROLE_USE) && !RoleHeld(role))
        pending_press&=~(role==ROLE_FIRE?CT_VFIRE:CT_VUSE);
    if(role==ROLE_SWIPE && cancelled && !RoleHeld(ROLE_SWIPE)) {
        turn_pixels=0.0f;turn_remainder=0.0;
    }
    Recompute();
    if(menu_mode) UpdateMenuNavigation();
}
void TouchOverlay_ClearAll(void)
{
    LoadConfig();
    memset(fingers,0,sizeof(fingers));memset(held,0,sizeof(held));
    edit_finger_active=false;
    move_x=move_y=camera_x=camera_y=turn_pixels=0.0f;turn_remainder=0.0;menu_nav_direction=0;
    nav_start_ns=nav_last_ns=0;
    pending_ui=pending_press=0;pending_tap=false;tap_x=tap_y=0.0f;
    last_visible=Visible(&config);last_style=config.style;last_scheme=config.aim_scheme;
    last_swap=config.swap_sticks;
}
static uint64_t Now(void)
{
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
    return (uint64_t)SDL_GetTicksNS();
#else
    return 0;
#endif
}
static void UpdateMenuNavigation(void)
{
    int direction=0;
    float ax=fabsf(move_x),ay=fabsf(move_y);
    /* Digital pad has a small neutral centre; direction uses the dominant axis. */
    if(ax*ax+ay*ay>=0.04f) {
        if(ay>=ax) direction=move_y<0.0f?W3R_UI_UP:W3R_UI_DOWN;
        else direction=move_x<0.0f?W3R_UI_LEFT:W3R_UI_RIGHT;
    }
    uint64_t now=Now();
    if(direction!=menu_nav_direction) {
        menu_nav_direction=direction;
        if(direction) { pending_ui|=(unsigned)direction;nav_start_ns=nav_last_ns=now; }
    } else if(direction && now>=nav_start_ns+NAV_DELAY_NS && now>=nav_last_ns+NAV_PERIOD_NS) {
        pending_ui|=(unsigned)direction;nav_last_ns=now;
    }
}
/* Radial dead-zone and live-range rescale shared by both touch sticks. The
   centre starts at zero and full deflection reaches the original maximum
   without a digital step. Zero dead zone means no dead zone. */
static bool StickVector(float x,float y,float deadzone,float *out_x,float *out_y)
{
    if(!(deadzone>=0.0f) || deadzone>=0.95f) deadzone=0.0f;
    float length=sqrtf(x*x+y*y);
    if(length<=0.0f) return false;
    if(deadzone>0.0f && length<=deadzone) return false;
    float scale=deadzone>0.0f?(length-deadzone)/((1.0f-deadzone)*length):1.0f;
    float sx=x*scale,sy=y*scale;
    float live=sqrtf(sx*sx+sy*sy);
    if(live>1.0f) { sx/=live;sy/=live; }
    *out_x=sx;*out_y=sy;
    return true;
}
static float StickTurnRate(float x,float y,float deadzone,bool invert)
{
    float sx=0.0f,sy=0.0f;
    if(!StickVector(x,y,deadzone,&sx,&sy)) return 0.0f;
    float rate=invert?-sx:sx;
    return Clamp(rate,-1.0f,1.0f);
}
void TouchOverlay_Pump(void)
{
    LoadConfig();
    /* A style, scheme or stick-role change is a controller replacement:
       abandon every held finger so no stale axis survives the transition. */
    if(last_style!=config.style || last_scheme!=config.aim_scheme ||
       last_swap!=config.swap_sticks || last_visible!=Visible(&config)) TouchOverlay_ClearAll();
    if(editing) { CT_VirtualClear(0);return; }
    if(context==TOUCH_CONTEXT_INFORMATIONAL) {
        /* Startup artwork and other informational screens use plain tap or
           keyboard input; no virtual movement/action may persist. */
        CT_VirtualClear(0);return;
    }
    if(menu_mode) {
        /* Menus use the joystick and visible buttons only. No touch source may
           leave movement, turning or firing behind for gameplay. */
        CT_VirtualClear(0);
        UpdateMenuNavigation();
        return;
    }
    ct_virtual_state state;
    memset(&state,0,sizeof(state));
    state.deadzone=(float)config.deadzone/100.0f;
    state.buttons=(held[0]?CT_VFIRE:0u)|(held[1]?CT_VUSE:0u)|pending_press;
    pending_press=0;
    float run_axis=0.0f;
    if(config.aim_scheme==0) {
        /* Default dual analogue: the left stick moves (vertical) and turns
           (horizontal); the right stick strafes horizontally only. Swapping
           exchanges those two physical roles without changing either tuning
           contract. Each stick is dead-zoned and rescaled independently. */
        float move_stick_x=config.swap_sticks?camera_x:move_x;
        float move_stick_y=config.swap_sticks?camera_y:move_y;
        float strafe_stick_x=config.swap_sticks?move_x:camera_x;
        float mx=0.0f,my=0.0f,sx=0.0f,sy=0.0f;
        bool moving=StickVector(move_stick_x,move_stick_y,state.deadzone,&mx,&my);
        bool strafing=StickVector(strafe_stick_x,0.0f,
                                  (float)config.strafe_deadzone/100.0f,&sx,&sy);
        state.move_x=strafing?Clamp(sx*(float)config.strafe_sensitivity/100.0f,-1.0f,1.0f):0.0f;
        state.move_y=moving?Clamp(-my*(float)config.move_sensitivity/100.0f,-1.0f,1.0f):0.0f;
        float rate=moving?(config.invert?-mx:mx):0.0f;
        state.turn_rate=Clamp(rate*(float)config.sensitivity/10.0f*
                              (float)config.turn_sensitivity/100.0f,-2.0f,2.0f);
        run_axis=moving?sqrtf(mx*mx+my*my):0.0f;
        turn_pixels=0.0f;turn_remainder=0.0;
        /* Both stick vectors already include their own dead zone; suppress the
           engine's combined-vector dead zone so it cannot couple the two. */
        state.deadzone=0.001f;
    } else if(config.style==TOUCH_STYLE_CLASSIC) {
        /* Classic reinterpretation: the stick's vertical axis is movement and
           its horizontal axis is a proportional turn rate. It never emits
           strafe or relative swipe counts. Held rate is converted once per
           GameStep, so presentation rate cannot multiply turn speed. */
        state.move_y=Clamp(-move_y*(float)config.move_sensitivity/100.0f,-1.0f,1.0f);
        /* Feed both axes so the dead zone is radial, not horizontal-only. */
        float rate=StickTurnRate(move_x,move_y,state.deadzone,config.invert);
        state.turn_rate=Clamp(rate*(float)config.sensitivity/10.0f*
                              (float)config.turn_sensitivity/100.0f,-2.0f,2.0f);
        run_axis=sqrtf(move_x*move_x+move_y*move_y);
    } else {
        /* Modern keeps the stick's horizontal axis as strafe. Free-surface
           swipes are the only touch source of relative turns. */
        state.move_x=Clamp(move_x*(float)config.move_sensitivity/100.0f,-1.0f,1.0f);
        state.move_y=Clamp(-move_y*(float)config.move_sensitivity/100.0f,-1.0f,1.0f);
        /* Normalise to a 960px reference safe width so the same finger fraction
           produces the same turn at every resolution and aspect ratio. The
           fractional count is carried between pumps. */
        double scale=(double)config.sensitivity*0.25*(TOUCH_REFERENCE_WIDTH/(double)safe_w)*
                     (double)config.aim_sensitivity/100.0;
        if(config.invert) scale= -scale;
        double counts=(double)turn_pixels*scale+turn_remainder;
        turn_pixels=0.0f;
        if(counts>8192.0) counts=8192.0;
        if(counts< -8192.0) counts= -8192.0;
        int whole=(int)counts;
        turn_remainder=counts-(double)whole;
        state.turn=whole;
        run_axis=sqrtf(move_x*move_x+move_y*move_y);
    }
    if(config.run_mode==1 || (config.run_mode==0 && run_axis>=0.80f)) state.buttons|=CT_VRUN;
    CT_VirtualSet(0,&state);
}
unsigned TouchOverlay_ConsumeUI(unsigned *weapon)
{
    unsigned result=pending_ui;
    pending_ui=0;
    /* Weapon cycling is owned by gameplay; no fixed weapon index is emitted. */
    if(weapon) *weapon=0;
    return result;
}
bool TouchOverlay_ConsumeTap(float *nx,float *ny)
{
    if(editing || !pending_tap) return false;
    pending_tap=false;
    if(nx) *nx=tap_x;
    if(ny) *ny=tap_y;
    return true;
}
void TouchOverlay_SetEditMode(bool enable)
{
    if(enable==editing) return;
    if(enable) {
        TouchConfig_Get(&config);edit_snapshot=config;edit_index=0;
        edit_finger_active=false;editing=true;
    } else {
        editing=false;edit_finger_active=false;
    }
    TouchOverlay_ClearAll();
}
bool TouchOverlay_EditMode(void) { return editing; }
int TouchOverlay_EditSelection(void) { return edit_index; }
void TouchOverlay_SetEditSelection(int index)
{
    if(editing && index>=0 && index<TOUCH_LAYOUT_COUNT) edit_index=index;
}
void TouchOverlay_AdjustEditSize(int direction)
{
    if(!editing || !direction) return;
    LoadConfig();
    int next=(int)config.control[edit_index].scale+(direction>0?10:-10);
    next=next<50?50:next>160?160:next;
    touch_config candidate=config;
    candidate.control[edit_index].scale=(unsigned)next;
    if(ApplyCandidate(&candidate)) config=candidate;
}
void TouchOverlay_NudgeEdit(int dx,int dy)
{
    if(!editing || (!dx && !dy)) return;
    LoadConfig();
    int x=(int)config.control[edit_index].x+dx*20;
    int y=(int)config.control[edit_index].y+dy*20;
    x=x<0?0:x>1000?1000:x;y=y<0?0:y>1000?1000:y;
    touch_config candidate=config;
    candidate.control[edit_index].x=(unsigned)x;candidate.control[edit_index].y=(unsigned)y;
    if(ApplyCandidate(&candidate)) config=candidate;
}
void TouchOverlay_MirrorEditLayout(void)
{
    if(!editing) return;
    LoadConfig();
    touch_config candidate=config;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        unsigned x=candidate.control[i].x;
        candidate.control[i].x=x>1000U?0U:1000U-x;
    }
    if(ApplyCandidate(&candidate)) config=candidate;
}
void TouchOverlay_ResetEditLayout(void)
{
    if(!editing) return;
    LoadConfig();TouchConfig_ResetLayout(&config);(void)TouchConfig_Set(&config);
    edit_index=0;
}
void TouchOverlay_ApplyEdit(void) { if(editing) TouchOverlay_SetEditMode(false); }
void TouchOverlay_CancelEdit(void)
{
    if(!editing) return;
    (void)TouchConfig_Set(&edit_snapshot);
    TouchOverlay_SetEditMode(false);
}
void TouchOverlay_ConnectEditor(void)
{
    TouchConfig_ConnectLayoutValidator(TouchOverlay_LayoutValid);
    TouchConfig_ConnectMenuLayoutValidator(TouchOverlay_LayoutValidMenu);
    static const touch_editor_ops ops={
        TouchOverlay_SetEditMode,TouchOverlay_EditMode,TouchOverlay_EditSelection,
        TouchOverlay_SetEditSelection,TouchOverlay_AdjustEditSize,TouchOverlay_NudgeEdit,
        TouchOverlay_MirrorEditLayout,TouchOverlay_ResetEditLayout,
        TouchOverlay_ApplyEdit,TouchOverlay_CancelEdit
    };
    TouchEditor_Connect(&ops);
}

#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
static bool WindowPoint(SDL_Renderer *renderer,float x,float y,SDL_FPoint *out)
{ return SDL_RenderCoordinatesFromWindow(renderer,x,y,&out->x,&out->y); }
static unsigned char Alpha(bool faint,bool fill,const touch_config *cfg)
{
    unsigned per_control=100;
    int index=LayoutIndex(draw_role);
    if(index>=0 && cfg->control[index].opacity<100U) per_control=cfg->control[index].opacity;
    unsigned alpha=cfg->opacity*per_control*255u/10000u;
    if(editing) alpha=alpha+(255u-alpha)*2u/3u;
    if(faint) alpha=alpha*3u/4u;
    if(fill) alpha/=6u;
    return (unsigned char)alpha;
}
static void StrokeColour(SDL_Renderer *renderer,bool active,bool faint,const touch_config *cfg)
{
    unsigned char alpha=Alpha(faint,false,cfg);
    if(active && alpha<255) alpha=(unsigned char)((unsigned)alpha+(255u-(unsigned)alpha)*2u/3u);
    bool highlight=editing && draw_role==edit_index;
    (void)SDL_SetRenderDrawColor(renderer,highlight?255:active?255:225,
                                 highlight?235:active?255:235,highlight?180:active?255:240,alpha);
}
static void FillColour(SDL_Renderer *renderer,bool faint,const touch_config *cfg)
{
    unsigned char alpha=Alpha(faint,true,cfg);
    (void)SDL_SetRenderDrawColor(renderer,230,230,235,alpha);
}
static void StrokeLine(SDL_Renderer *renderer,float x1,float y1,float x2,float y2,
                       bool active,bool faint,const touch_config *cfg)
{
    SDL_FPoint a,b;
    if(!WindowPoint(renderer,x1,y1,&a) || !WindowPoint(renderer,x2,y2,&b)) return;
    StrokeColour(renderer,active,faint,cfg);
    (void)SDL_RenderLine(renderer,a.x,a.y,b.x,b.y);
}
static void StrokeCircle(SDL_Renderer *renderer,float cx,float cy,float rx,float ry,
                         bool active,bool faint,const touch_config *cfg)
{
    enum { SEGMENTS=32 };
    SDL_FPoint points[SEGMENTS+1];
    for(int i=0;i<=SEGMENTS;++i) {
        float angle=6.28318530718f*(float)i/(float)SEGMENTS;
        if(!WindowPoint(renderer,cx+cosf(angle)*rx,cy+sinf(angle)*ry,&points[i])) return;
    }
    StrokeColour(renderer,active,faint,cfg);
    (void)SDL_RenderLines(renderer,points,SEGMENTS+1);
}
static void FillCircle(SDL_Renderer *renderer,float cx,float cy,float radius,
                       bool faint,const touch_config *cfg)
{
    enum { STRIPS=12 };
    if(!(radius>1.0f)) return;
    FillColour(renderer,faint,cfg);
    for(int i=0;i<STRIPS;++i) {
        float y0=-radius+2.0f*radius*(float)i/(float)STRIPS;
        float y1=-radius+2.0f*radius*(float)(i+1)/(float)STRIPS;
        float half=sqrtf(radius*radius-((y0+y1)*0.5f)*((y0+y1)*0.5f));
        SDL_FPoint a,b;
        if(!WindowPoint(renderer,cx-half,cy+y0,&a) || !WindowPoint(renderer,cx+half,cy+y1,&b)) return;
        SDL_FRect rect={a.x,a.y,b.x-a.x,b.y-a.y};
        if(rect.w>0.0f && rect.h>0.0f) (void)SDL_RenderFillRect(renderer,&rect);
    }
}
static void StrokeChevron(SDL_Renderer *renderer,float cx,float cy,float r,
                          bool right,bool active,const touch_config *cfg)
{
    float dx=right?0.35f*r:-0.35f*r;
    StrokeLine(renderer,cx-dx,cy-0.30f*r,cx+dx,cy,active,false,cfg);
    StrokeLine(renderer,cx+dx,cy,cx-dx,cy+0.30f*r,active,false,cfg);
}
/* Raster masks are extracted from RiftDeck's MIT-licensed Tabler atlas. */
static bool DrawTabler(SDL_Renderer *renderer,int icon,float cx,float cy,float radius,
                       bool active,const touch_config *cfg)
{
    if(icon<0 || icon>=W3R_ICON_COUNT) return false;
    if(!icon_texture) {
        SDL_Surface *surface=SDL_CreateSurface(W3R_ICON_SIZE*W3R_ICON_COUNT,W3R_ICON_SIZE,SDL_PIXELFORMAT_RGBA32);
        if(!surface) return false;
        bool ok=true;
        for(int n=0;n<W3R_ICON_COUNT && ok;++n)
            for(int y=0;y<W3R_ICON_SIZE && ok;++y)
                for(int x=0;x<W3R_ICON_SIZE;++x)
                    if(!SDL_WriteSurfacePixel(surface,n*W3R_ICON_SIZE+x,y,255,255,255,
                       w3r_icon_alpha[n][y*W3R_ICON_SIZE+x])) { ok=false;break; }
        if(ok) icon_texture=SDL_CreateTextureFromSurface(renderer,surface);
        SDL_DestroySurface(surface);
        if(!icon_texture) return false;
        (void)SDL_SetTextureBlendMode(icon_texture,SDL_BLENDMODE_BLEND);
        (void)SDL_SetTextureScaleMode(icon_texture,SDL_SCALEMODE_LINEAR);
    }
    float half=radius*0.55f;
    SDL_FPoint a,b;
    if(!WindowPoint(renderer,cx-half,cy-half,&a) || !WindowPoint(renderer,cx+half,cy+half,&b)) return false;
    SDL_FRect src={(float)(icon*W3R_ICON_SIZE),0,(float)W3R_ICON_SIZE,(float)W3R_ICON_SIZE};
    SDL_FRect dst={a.x,a.y,b.x-a.x,b.y-a.y};
    unsigned char alpha=Alpha(false,false,cfg);
    if(active && alpha<255) alpha=(unsigned char)((unsigned)alpha+(255u-(unsigned)alpha)*2u/3u);
    (void)SDL_SetTextureAlphaMod(icon_texture,alpha);
    return SDL_RenderTexture(renderer,icon_texture,&src,&dst);
}
static void DrawControl(SDL_Renderer *renderer,int role,const touch_config *cfg)
{
    draw_role=role;
    float cx,cy,rx;Centre(role,cfg,&cx,&cy,&rx);float ry=rx;
    if(role==ROLE_MOVE && cfg->floating && !menu_mode && !editing)
        for(unsigned i=0;i<MAX_FINGERS;++i) if(fingers[i].active && fingers[i].role==ROLE_MOVE) {
            cx=fingers[i].origin_x;cy=fingers[i].origin_y;break;
        }
    bool held_role=RoleHeld((touch_role)role);
    bool move_live=(role==ROLE_MOVE || role==ROLE_MENU_DPAD) && (move_x!=0.0f || move_y!=0.0f);
    bool active=held_role||move_live;
    bool pressed_feedback=held_role && role!=ROLE_MOVE;
    if(editing && role==LayoutRole(edit_index))
        StrokeCircle(renderer,cx,cy,rx*1.18f,ry*1.18f,true,true,cfg);
    FillCircle(renderer,cx,cy,rx,false,cfg);
    StrokeCircle(renderer,cx,cy,rx,ry,active,false,cfg);
    int icon=role==ROLE_MENU_CONFIRM?4:role==ROLE_MENU_BACK?5:role==ROLE_FIRE?0:role==ROLE_USE?1:
             role==ROLE_WEAPON?2:role==ROLE_MENU?3:-1;
    if(icon>=0 && DrawTabler(renderer,icon,cx,cy,rx,active,cfg)) return;
    switch(role) {
    case ROLE_MENU_DPAD:case ROLE_MOVE:case ROLE_STRAFE: {
        if(role==ROLE_MENU_DPAD) {
            /* Four digital direction targets share the pad's existing menu
               position and ownership; no gameplay joystick is drawn here. */
            const float a=0.21f*rx,b=0.48f*rx,c=0.72f*rx;
            StrokeLine(renderer,cx-a,cy-b,cx,cy-c,active,false,cfg);
            StrokeLine(renderer,cx,cy-c,cx+a,cy-b,active,false,cfg);
            StrokeLine(renderer,cx-a,cy+b,cx,cy+c,active,false,cfg);
            StrokeLine(renderer,cx,cy+c,cx+a,cy+b,active,false,cfg);
            StrokeLine(renderer,cx-b,cy-a,cx-c,cy,active,false,cfg);
            StrokeLine(renderer,cx-c,cy,cx-b,cy+a,active,false,cfg);
            StrokeLine(renderer,cx+b,cy-a,cx+c,cy,active,false,cfg);
            StrokeLine(renderer,cx+c,cy,cx+b,cy+a,active,false,cfg);
            break;
        }
        /* The gameplay joystick thumb follows the finger. */
        float tx=cx+(role==ROLE_STRAFE?camera_x:move_x)*rx*0.55f,ty=cy+(role==ROLE_STRAFE?camera_y:move_y)*ry*0.55f;
        bool thumb=role==ROLE_STRAFE?(camera_x!=0.0f || camera_y!=0.0f):(move_x!=0.0f || move_y!=0.0f);
        if(editing && held_role) thumb=true;
        FillCircle(renderer,tx,ty,rx*0.24f,true,cfg);
        StrokeCircle(renderer,tx,ty,rx*0.24f,ry*0.24f,thumb,!thumb,cfg);
        break;
    }
    case ROLE_MENU_CONFIRM:case ROLE_FIRE:
        if(role==ROLE_MENU_CONFIRM) { /* check mark = confirm */
            StrokeLine(renderer,cx-0.38f*rx,cy,cx-0.08f*rx,cy+0.28f*ry,active,false,cfg);
            StrokeLine(renderer,cx-0.08f*rx,cy+0.28f*ry,cx+0.42f*rx,cy-0.34f*ry,active,false,cfg);
        } else { /* crosshair = fire */
            StrokeLine(renderer,cx-0.52f*rx,cy,cx-0.20f*rx,cy,active,false,cfg);
            StrokeLine(renderer,cx+0.20f*rx,cy,cx+0.52f*rx,cy,active,false,cfg);
            StrokeLine(renderer,cx,cy-0.52f*ry,cx,cy-0.20f*ry,active,false,cfg);
            StrokeLine(renderer,cx,cy+0.20f*ry,cx,cy+0.52f*ry,active,false,cfg);
            StrokeCircle(renderer,cx,cy,rx*0.14f,ry*0.14f,active,false,cfg);
        }
        break;
    case ROLE_MENU_BACK:case ROLE_USE:
        if(role==ROLE_MENU_BACK) StrokeChevron(renderer,cx,cy,rx,false,active,cfg);
        else { /* door = interact */
            float w=0.42f*rx,h=0.52f*ry;
            StrokeLine(renderer,cx-w,cy-h,cx+w,cy-h,active,false,cfg);
            StrokeLine(renderer,cx+w,cy-h,cx+w,cy+h,active,false,cfg);
            StrokeLine(renderer,cx+w,cy+h,cx-w,cy+h,active,false,cfg);
            StrokeLine(renderer,cx-w,cy+h,cx-w,cy-h,active,false,cfg);
            StrokeLine(renderer,cx+w*0.45f,cy,cx+w*0.75f,cy,active,false,cfg);
        }
        break;
    case ROLE_WEAPON:
        StrokeChevron(renderer,cx,cy,rx,true,active||pressed_feedback,cfg);
        StrokeLine(renderer,cx-0.42f*rx,cy,cx+0.10f*rx,cy,active,false,cfg);
        break;
    case ROLE_MENU:case ROLE_RECOVERY:
        if(menu_mode && role==ROLE_MENU) {
            StrokeLine(renderer,cx-0.35f*rx,cy-0.35f*ry,cx+0.35f*rx,cy+0.35f*ry,active,false,cfg);
            StrokeLine(renderer,cx+0.35f*rx,cy-0.35f*ry,cx-0.35f*rx,cy+0.35f*ry,active,false,cfg);
        } else {
            float bar=0.14f*rx;
            StrokeLine(renderer,cx-bar,cy-0.40f*ry,cx-bar,cy+0.40f*ry,active,false,cfg);
            StrokeLine(renderer,cx+bar,cy-0.40f*ry,cx+bar,cy+0.40f*ry,active,false,cfg);
        }
        break;
    default:break;
    }
}
#endif

void TouchOverlay_Draw(void *opaque)
{
    LoadConfig();
    bool visible=Visible(&config);
    if(last_visible && !visible) TouchOverlay_ClearAll();
    last_visible=visible;
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
    SDL_Renderer *renderer=(SDL_Renderer *)opaque;
    if(!renderer) return;
    if(!editing && !visible && config.visibility!=TOUCH_VISIBILITY_HIDDEN) return;
    SDL_BlendMode previous=SDL_BLENDMODE_NONE;
    SDL_Color colour={0,0,0,0};
    (void)SDL_GetRenderDrawBlendMode(renderer,&previous);
    (void)SDL_GetRenderDrawColor(renderer,&colour.r,&colour.g,&colour.b,&colour.a);
    (void)SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    if(!editing && !visible) {
        /* Manual Off keeps one small, visible recovery control; an automatic
           controller hand-off leaves no overlay at all. */
        DrawControl(renderer,ROLE_RECOVERY,&config);
    } else {
        static const int roles[]={ROLE_MOVE,ROLE_FIRE,ROLE_USE,ROLE_WEAPON,ROLE_MENU,ROLE_STRAFE};
        static const int menu_roles[]={ROLE_MENU_DPAD,ROLE_MENU_CONFIRM,ROLE_MENU_BACK};
        const int *draw_roles=menu_mode && !editing?menu_roles:roles;
        unsigned role_count=menu_mode && !editing?3U:TOUCH_LAYOUT_COUNT;
        for(unsigned i=0;i<role_count;++i)
            if(ControlAvailable(draw_roles[i],&config)) DrawControl(renderer,draw_roles[i],&config);
        if(!editing && MenuRecoveryNeeded(&config)) DrawControl(renderer,ROLE_RECOVERY,&config);
        if(editing) {
            float x,y,r;
            draw_role=ROLE_NONE;
            EditorExitBounds(true,&x,&y,&r);
            FillCircle(renderer,x,y,r,false,&config);
            StrokeCircle(renderer,x,y,r,r,true,false,&config);
            StrokeLine(renderer,x-0.48f*r,y,x-0.12f*r,y+0.35f*r,true,false,&config);
            StrokeLine(renderer,x-0.12f*r,y+0.35f*r,x+0.5f*r,y-0.38f*r,true,false,&config);
            EditorExitBounds(false,&x,&y,&r);
            FillCircle(renderer,x,y,r,false,&config);
            StrokeCircle(renderer,x,y,r,r,true,false,&config);
            StrokeLine(renderer,x-0.38f*r,y-0.38f*r,x+0.38f*r,y+0.38f*r,true,false,&config);
            StrokeLine(renderer,x+0.38f*r,y-0.38f*r,x-0.38f*r,y+0.38f*r,true,false,&config);
        }
    }
    (void)SDL_SetRenderDrawColor(renderer,colour.r,colour.g,colour.b,colour.a);
    (void)SDL_SetRenderDrawBlendMode(renderer,previous);
#else
    (void)opaque;
    if(!visible && config.visibility==TOUCH_VISIBILITY_HIDDEN) {
        /* Geometry contracts still exercise the recovery bounds headlessly. */
        float x,y,r;Centre(ROLE_RECOVERY,&config,&x,&y,&r);
        (void)x;(void)y;(void)r;
    }
#endif
}
