/* SPDX-License-Identifier: GPL-2.0-only */
/* Native-resolution controller setup panel.
   The panel is a separate SDL drawing space: it never writes the Wolf3D
   framebuffer and never changes the game's internal render resolution. */
#include "controller_ui.h"
#include "ui_events.h"
#ifdef __ANDROID__
#include "android_controller_config.h"
#endif
#include "engine/WL_CONTROLS.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { PAGE_ROOT, PAGE_TOUCH, PAGE_PAD, PAGE_PROFILES, PAGE_LAYOUT };
enum { PROFILE_ACTION_NEW=0, PROFILE_ACTION_DUPLICATE, PROFILE_ACTION_DELETE,
       PROFILE_ACTION_RESET, PROFILE_ACTION_RENAME, PROFILE_ACTION_BACK };

static bool active;
static int page;
static int selected;
static bool save_request;
static touch_config snapshot_gameplay,snapshot_menu;
static ct_gamepad_config snapshot_pad;
static int layout_selection;
static bool layout_menu;
static bool dragging;
static float drag_offset_x,drag_offset_y;
static float last_output_w,last_output_h;

static bool renaming;
static SDL_Window *text_window;
static char rename_buffer[CT_CONTROLLER_PROFILE_NAME];
static unsigned rename_length;

/* ---- Tiny 5x7 bitmap font ------------------------------------------------ */
typedef struct { unsigned char rows[7]; } glyph;
static const glyph font_ascii[64]={
    {{0,0,0,0,0,0,0}}, /* space */
    {{4,4,4,4,4,0,4}}, /* ! */
    {{10,10,0,0,0,0,0}}, /* " */
    {{10,31,10,10,31,10,0}}, /* # */
    {{4,15,20,14,5,30,4}}, /* $ */
    {{25,26,4,8,22,11,0}}, /* % */
    {{12,18,20,8,21,18,13}}, /* & */
    {{4,4,0,0,0,0,0}}, /* ' */
    {{2,4,8,8,8,4,2}}, /* ( */
    {{8,4,2,2,2,4,8}}, /* ) */
    {{0,4,21,14,21,4,0}}, /* * */
    {{0,4,4,31,4,4,0}}, /* + */
    {{0,0,0,0,6,4,8}}, /* , */
    {{0,0,0,31,0,0,0}}, /* - */
    {{0,0,0,0,0,6,6}}, /* . */
    {{1,2,4,8,16,0,0}}, /* / */
    {{14,17,19,21,25,17,14}}, /* 0 */
    {{4,12,4,4,4,4,14}}, /* 1 */
    {{14,17,1,2,4,8,31}}, /* 2 */
    {{31,2,4,2,1,17,14}}, /* 3 */
    {{2,6,10,18,31,2,2}}, /* 4 */
    {{31,16,30,1,1,17,14}}, /* 5 */
    {{6,8,16,30,17,17,14}}, /* 6 */
    {{31,1,2,4,8,8,8}}, /* 7 */
    {{14,17,17,14,17,17,14}}, /* 8 */
    {{14,17,17,15,1,2,12}}, /* 9 */
    {{0,6,6,0,6,6,0}}, /* : */
    {{0,6,6,0,6,4,8}}, /* ; */
    {{2,4,8,16,8,4,2}}, /* < */
    {{0,0,31,0,31,0,0}}, /* = */
    {{8,4,2,1,2,4,8}}, /* > */
    {{14,17,1,2,4,0,4}}, /* ? */
    {{14,17,23,21,23,16,14}}, /* @ */
    {{14,17,17,31,17,17,17}}, /* A */
    {{30,17,17,30,17,17,30}}, /* B */
    {{14,17,16,16,16,17,14}}, /* C */
    {{28,18,17,17,17,18,28}}, /* D */
    {{31,16,16,30,16,16,31}}, /* E */
    {{31,16,16,30,16,16,16}}, /* F */
    {{14,17,16,23,17,17,15}}, /* G */
    {{17,17,17,31,17,17,17}}, /* H */
    {{14,4,4,4,4,4,14}}, /* I */
    {{7,2,2,2,2,18,12}}, /* J */
    {{17,18,20,24,20,18,17}}, /* K */
    {{16,16,16,16,16,16,31}}, /* L */
    {{17,27,21,21,17,17,17}}, /* M */
    {{17,17,25,21,19,17,17}}, /* N */
    {{14,17,17,17,17,17,14}}, /* O */
    {{30,17,17,30,16,16,16}}, /* P */
    {{14,17,17,17,21,18,13}}, /* Q */
    {{30,17,17,30,20,18,17}}, /* R */
    {{15,16,16,14,1,1,30}}, /* S */
    {{31,4,4,4,4,4,4}}, /* T */
    {{17,17,17,17,17,17,14}}, /* U */
    {{17,17,17,17,17,10,4}}, /* V */
    {{17,17,17,21,21,21,10}}, /* W */
    {{17,17,10,4,10,17,17}}, /* X */
    {{17,17,10,4,4,4,4}}, /* Y */
    {{31,1,2,4,8,16,31}}, /* Z */
    {{6,4,4,4,4,4,6}}, /* [ */
    {{16,8,4,2,1,0,0}}, /* \ */
    {{12,4,4,4,4,4,12}}, /* ] */
    {{4,10,17,0,0,0,0}}  /* ^ */
};

static const glyph *Glyph(unsigned char c)
{
    if(c>='a' && c<='z') c=(unsigned char)(c-'a'+'A');
    if(c<32 || c>94) c='?';
    return &font_ascii[c-32];
}
static float TextWidth(const char *text,float scale)
{ return text?(float)strlen(text)*6.0f*scale:0.0f; }
static void DrawText(SDL_Renderer *renderer,float x,float y,float scale,const char *text)
{
    if(!text) return;
    for(const unsigned char *s=(const unsigned char *)text;*s;++s) {
        const glyph *g=Glyph(*s);
        for(unsigned row=0;row<7;++row) for(unsigned column=0;column<5;++column)
            if(g->rows[row]&(1U<<(4U-column))) {
                SDL_FRect pixel={x+(float)column*scale,y+(float)row*scale,scale,scale};
                (void)SDL_RenderFillRect(renderer,&pixel);
            }
        x+=6.0f*scale;
    }
}
static void DrawTextRight(SDL_Renderer *renderer,float right,float y,float scale,const char *text)
{ DrawText(renderer,right-TextWidth(text,scale),y,scale,text); }

/* ---- Layout helpers ------------------------------------------------------ */
typedef struct { float panel_x,panel_y,panel_w,panel_h,row_x,row_y,row_w,row_h,title_scale; } panel_geometry;

static int RowCount(void)
{
    switch(page) {
    case PAGE_ROOT:return 8;
    case PAGE_TOUCH:return 15;
    case PAGE_PAD:return 7;
    case PAGE_PROFILES:return (int)CT_ControllerProfileCount()+6;
    default:return 0;
    }
}
static panel_geometry Geometry(float w,float h)
{
    panel_geometry g;
    float margin=w*0.045f;if(margin<14.0f) margin=14.0f;
    g.panel_x=margin;g.panel_y=margin;g.panel_w=w-2.0f*margin;g.panel_h=h-2.0f*margin;
    if(g.panel_w<240.0f) g.panel_w=w;
    float header=h*0.115f;if(header<44.0f) header=44.0f;
    float footer=h*0.075f;if(footer<30.0f) footer=30.0f;
    int count=RowCount();if(count<1) count=1;
    float area=g.panel_h-header-footer;
    float row_h=area/(float)count;
    if(row_h>54.0f) row_h=54.0f;
    if(row_h<20.0f) row_h=20.0f;
    g.row_h=row_h;
    g.row_w=g.panel_w-2.0f*(g.panel_w*0.045f);
    if(g.row_w<120.0f) g.row_w=g.panel_w;
    g.row_x=g.panel_x+(g.panel_w-g.row_w)*0.5f;
    g.row_y=g.panel_y+header;
    g.title_scale=g.panel_h/300.0f;if(g.title_scale<1.6f) g.title_scale=1.6f;
    return g;
}
/* The same output-pixel rectangles drive painting and pointer hit testing. */
static SDL_FRect LayoutExitButton(bool save,float w,float h)
{
    float button_w=w*0.12f,button_h=h*0.075f;
    return (SDL_FRect){w*(save?0.72f:0.85f),h*0.035f,button_w,button_h};
}
enum { LAYOUT_SIZE_DOWN, LAYOUT_SIZE_UP, LAYOUT_ALPHA_DOWN, LAYOUT_ALPHA_UP,
       LAYOUT_VISIBLE, LAYOUT_RESET, LAYOUT_CONTEXT, LAYOUT_ACTION_COUNT };
static SDL_FRect LayoutActionButton(unsigned action,float w,float h)
{
    float margin=w*0.035f,gap=w*0.006f;
    float width=(w-2.0f*margin-gap*(float)(LAYOUT_ACTION_COUNT-1))/(float)LAYOUT_ACTION_COUNT;
    return (SDL_FRect){margin+(float)action*(width+gap),h*0.13f,width,h*0.075f};
}
bool ControllerUI_RowRect(int row,float w,float h,float *x,float *y,float *width,float *height)
{
    int count=RowCount();
    if(row<0 || row>=count || w<1.0f || h<1.0f) return false;
    panel_geometry g=Geometry(w,h);
    if(x) *x=g.row_x;
    if(y) *y=g.row_y+(float)row*g.row_h;
    if(width) *width=g.row_w;
    if(height) *height=g.row_h;
    return true;
}

/* ---- Values and actions -------------------------------------------------- */
static void TouchStep(unsigned *value,unsigned low,unsigned high,unsigned step,int direction)
{
    int next=(int)*value+(direction<0?-(int)step:(int)step);
    if(next<(int)low) next=(int)low;
    if(next>(int)high) next=(int)high;
    *value=(unsigned)next;
}
static const char *RunName(unsigned mode)
{ static const char *const names[]={"Automatic","Always run","Always walk"};return mode<3?names[mode]:"Automatic"; }
static void RowText(int row,char *label,size_t label_size,char *value,size_t value_size)
{
    touch_config touch;TouchConfig_Get(&touch);
    ct_gamepad_config pad;CT_GamepadGet(&pad);
    label[0]=value[0]=0;
    if(page==PAGE_ROOT) {
        static const char *const labels[]={"Touch Visibility","Touch Style","Touch Tuning",
            "Edit Touch Layout","Gamepad","Controller Profiles","Reset Input Settings","Close"};
        (void)snprintf(label,label_size,"%s",labels[row]);
        if(row==0) (void)snprintf(value,value_size,"%s",TouchConfig_VisibilityName(touch.visibility));
        else if(row==1) (void)snprintf(value,value_size,"%s",TouchConfig_StyleName(touch.style));
        else if(row==6) (void)snprintf(value,value_size,"Enter");
        else (void)snprintf(value,value_size,"Enter");
    } else if(page==PAGE_TOUCH) {
        static const char *const labels[]={"Opacity","Control Size","Move/Turn Dead Zone",
            "Move Sensitivity","Turn Sensitivity","Touch Aim Sensitivity",
            "Strafe Dead Zone","Strafe Sensitivity","Swap Stick Roles",
            "Aim Region Start","Aim Side","Run Behaviour","Floating Joystick",
            "Reset Touch Layout","Back"};
        (void)snprintf(label,label_size,"%s",labels[row]);
        switch(row) {
        case 0:(void)snprintf(value,value_size,"%u%%",touch.opacity);break;
        case 1:(void)snprintf(value,value_size,"%u%%",touch.size);break;
        case 2:(void)snprintf(value,value_size,"%u%%",touch.deadzone);break;
        case 3:(void)snprintf(value,value_size,"%u%%",touch.move_sensitivity);break;
        case 4:(void)snprintf(value,value_size,"%u%%",touch.turn_sensitivity);break;
        case 5:(void)snprintf(value,value_size,"%u%%",touch.aim_sensitivity);break;
        case 6:(void)snprintf(value,value_size,"%u%%",touch.strafe_deadzone);break;
        case 7:(void)snprintf(value,value_size,"%u%%",touch.strafe_sensitivity);break;
        case 8:(void)snprintf(value,value_size,"%s",touch.swap_sticks?"On":"Off");break;
        case 9:(void)snprintf(value,value_size,"%u%%",touch.aim_start);break;
        case 10:(void)snprintf(value,value_size,"%s",touch.aim_side?"Left":"Right");break;
        case 11:(void)snprintf(value,value_size,"%s",RunName(touch.run_mode));break;
        case 12:(void)snprintf(value,value_size,"%s",touch.floating?"On":"Off");break;
        default:(void)snprintf(value,value_size,"Enter");break;
        }
    } else if(page==PAGE_PAD) {
        static const char *const labels[]={"Dead Zone","Turn Sensitivity","Invert Turn Axis",
            "Auto-hide Touch Overlay","Keep Overlay With Pad","Swap Strafe / Turn Sticks","Back"};
        (void)snprintf(label,label_size,"%s",labels[row]);
        switch(row) {
        case 0:(void)snprintf(value,value_size,"%u%%",pad.deadzone);break;
        case 1:(void)snprintf(value,value_size,"%u%%",pad.sensitivity);break;
        case 2:(void)snprintf(value,value_size,"%s",pad.invert?"On":"Off");break;
        case 3:(void)snprintf(value,value_size,"%s",pad.auto_hide?"On":"Off");break;
        case 4:(void)snprintf(value,value_size,"%s",pad.manual_override?"On":"Off");break;
        case 5:(void)snprintf(value,value_size,"%s",pad.swap_sticks?"On":"Off");break;
        default:(void)snprintf(value,value_size,"Enter");break;
        }
    } else if(page==PAGE_PROFILES) {
        unsigned count=CT_ControllerProfileCount();int active_index=CT_ControllerProfileActive();
        if(row<(int)count) {
            const ct_controller_profile *profile=CT_ControllerProfileGet((unsigned)row);
            (void)snprintf(label,label_size,"%s%s",profile?profile->name:"?",
                           (int)row==active_index?" *":"");
            (void)snprintf(value,value_size,"%s",(int)row==active_index?"Active":"Select");
        } else {
            static const char *const actions[]={"New Profile","Duplicate Active","Delete Active",
                "Reset Active","Rename Active","Back"};
            int action=row-(int)count;
            (void)snprintf(label,label_size,"%s",action>=0 && action<6?actions[action]:"");
            (void)snprintf(value,value_size,"Enter");
        }
    }
}
static void ResetAll(void)
{
    touch_config touch;TouchConfig_Defaults(&touch);
    (void)TouchConfig_Set(&touch);
    touch_config menu;TouchConfig_GetMenu(&menu);
    TouchConfig_Defaults(&menu);
    menu.visibility=TOUCH_VISIBILITY_ALWAYS;
    (void)TouchConfig_SetMenu(&menu);
    ct_gamepad_config pad;CT_GamepadDefaults(&pad);
    (void)CT_GamepadSet(&pad);
    layout_selection=0;
}
static void EnterLayout(void)
{
    TouchConfig_Get(&snapshot_gameplay);
    TouchConfig_GetMenu(&snapshot_menu);
    CT_GamepadGet(&snapshot_pad);
    page=PAGE_LAYOUT;selected=0;layout_selection=0;dragging=false;layout_menu=false;
}
static void LayoutGet(touch_config *config)
{ if(layout_menu) TouchConfig_GetMenu(config);else TouchConfig_Get(config); }
static bool LayoutSet(const touch_config *config)
{ return layout_menu?TouchConfig_SetMenu(config):TouchConfig_LayoutValid(config) && TouchConfig_Set(config); }
static void BeginRename(void)
{
    int active_index=CT_ControllerProfileActive();
    const ct_controller_profile *profile=CT_ControllerProfileGet((unsigned)active_index);
    if(!profile) return;
    renaming=true;
    text_window=SDL_GetKeyboardFocus();
    if(text_window) (void)SDL_StartTextInput(text_window);
    (void)snprintf(rename_buffer,sizeof(rename_buffer),"%s",profile->name);
    rename_length=(unsigned)strlen(rename_buffer);
}
static void EndRename(bool commit)
{
    if(commit && rename_length) (void)CT_ControllerProfileRename((unsigned)CT_ControllerProfileActive(),rename_buffer);
    if(text_window) (void)SDL_StopTextInput(text_window);
    text_window=NULL;renaming=false;rename_length=0;rename_buffer[0]=0;
}
static bool AdjustRow(int row,int direction)
{
    touch_config touch;TouchConfig_Get(&touch);
    ct_gamepad_config pad;CT_GamepadGet(&pad);
    if(page==PAGE_ROOT) {
        if(row==0) touch.visibility=TouchConfig_CycleVisibility(touch.visibility,direction<0?-1:1);
        else if(row==1) touch.style=TouchConfig_CycleStyle(touch.style,direction<0?-1:1);
        else if(row==2) { page=PAGE_TOUCH;selected=0;return true; }
        else if(row==3) { EnterLayout();return true; }
        else if(row==4) { page=PAGE_PAD;selected=0;return true; }
        else if(row==5) { page=PAGE_PROFILES;selected=CT_ControllerProfileActive();return true; }
        else if(row==6) ResetAll();
        else if(row==7) { ControllerUI_Close();return true; }
        else return false;
        (void)TouchConfig_Set(&touch);
        return true;
    }
    if(page==PAGE_TOUCH) {
        switch(row) {
        case 0:TouchStep(&touch.opacity,10,100,5,direction);break;
        case 1:TouchStep(&touch.size,50,160,5,direction);break;
        case 2:TouchStep(&touch.deadzone,0,85,5,direction);break;
        case 3:TouchStep(&touch.move_sensitivity,1,300,10,direction);break;
        case 4:TouchStep(&touch.turn_sensitivity,1,300,10,direction);break;
        case 5:TouchStep(&touch.aim_sensitivity,1,300,10,direction);break;
        case 6:TouchStep(&touch.strafe_deadzone,0,85,5,direction);break;
        case 7:TouchStep(&touch.strafe_sensitivity,1,300,10,direction);break;
        case 8:touch.swap_sticks=!touch.swap_sticks;break;
        case 9:TouchStep(&touch.aim_start,0,90,5,direction);break;
        case 10:touch.aim_side=touch.aim_side?0U:1U;break;
        case 11:touch.run_mode=(touch.run_mode+(direction<0?2U:1U))%3U;break;
        case 12:touch.floating=!touch.floating;break;
        case 13:TouchConfig_ResetLayout(&touch);break;
        case 14:page=PAGE_ROOT;selected=2;return true;
        default:return false;
        }
        (void)TouchConfig_Set(&touch);
        return true;
    }
    if(page==PAGE_PAD) {
        switch(row) {
        case 0:TouchStep(&pad.deadzone,0,85,5,direction);break;
        case 1:TouchStep(&pad.sensitivity,25,300,10,direction);break;
        case 2:pad.invert=!pad.invert;break;
        case 3:pad.auto_hide=!pad.auto_hide;break;
        case 4:pad.manual_override=!pad.manual_override;break;
        case 5:pad.swap_sticks=!pad.swap_sticks;break;
        case 6:page=PAGE_ROOT;selected=4;return true;
        default:return false;
        }
        (void)CT_GamepadSet(&pad);
        return true;
    }
    if(page==PAGE_PROFILES) {
        unsigned count=CT_ControllerProfileCount();
        if(row<(int)count) {
            (void)CT_ControllerProfileApply((unsigned)row);
            selected=(int)count; /* keep the action rows below the list stable */
            return true;
        }
        int action=row-(int)count;
        switch(action) {
        case PROFILE_ACTION_NEW:(void)CT_ControllerProfileAdd(NULL);break;
        case PROFILE_ACTION_DUPLICATE:(void)CT_ControllerProfileDuplicate((unsigned)CT_ControllerProfileActive());break;
        case PROFILE_ACTION_DELETE:(void)CT_ControllerProfileDelete((unsigned)CT_ControllerProfileActive());break;
        case PROFILE_ACTION_RESET:CT_ControllerProfileReset((unsigned)CT_ControllerProfileActive());break;
        case PROFILE_ACTION_RENAME:BeginRename();break;
        case PROFILE_ACTION_BACK:page=PAGE_ROOT;selected=5;break;
        default:return false;
        }
        return true;
    }
    return false;
}

/* ---- Lifecycle ----------------------------------------------------------- */
static bool Available(void) { return true; }
static void OpenPanel(void)
{
    TouchConfig_Get(&snapshot_gameplay);
    TouchConfig_GetMenu(&snapshot_menu);
    CT_GamepadGet(&snapshot_pad);
    active=true;page=PAGE_ROOT;selected=0;renaming=false;dragging=false;
    layout_selection=0;save_request=false;
    CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
}
void ControllerUI_Open(void) { if(!active) OpenPanel(); }
void ControllerUI_Close(void)
{
    if(!active) return;
    if(renaming) EndRename(false);
    active=false;renaming=false;dragging=false;
    CT_ControllerProfileCapture();
    save_request=true;
    CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
}
bool ControllerUI_Active(void) { return active; }
bool ControllerUI_ConsumeSaveRequest(void)
{ bool result=save_request;save_request=false;return result; }
static void Connect(void)
{
#ifdef __ANDROID__
    static const controller_setup_ops ops={Available,AndroidControllerConfig_Open};
#else
    static const controller_setup_ops ops={Available,OpenPanel};
#endif
    ControllerSetup_Connect(&ops);
}
void ControllerUI_Init(void) {
#ifdef __ANDROID__
    AndroidControllerConfig_Init();
#endif
    Connect();
}
void ControllerUI_Shutdown(void)
{
#ifdef __ANDROID__
    AndroidControllerConfig_Shutdown();
#endif
    if(active) ControllerUI_Close();
    ControllerSetup_Connect(NULL);
}

/* ---- Navigation ---------------------------------------------------------- */
void ControllerUI_UI(unsigned ui)
{
    if(!active) return;
    if(renaming) return; /* text entry consumes keyboard only */
    if(page==PAGE_LAYOUT) {
        if(ui&W3R_UI_BACK) { ControllerUI_LayoutCancel();return; }
        if(ui&W3R_UI_CONFIRM) { ControllerUI_LayoutCommit();return; }
        if(ui&W3R_UI_UP) (void)ControllerUI_LayoutNudge(0,-1);
        if(ui&W3R_UI_DOWN) (void)ControllerUI_LayoutNudge(0,1);
        if(ui&W3R_UI_LEFT) (void)ControllerUI_LayoutNudge(-1,0);
        if(ui&W3R_UI_RIGHT) (void)ControllerUI_LayoutNudge(1,0);
        return;
    }
    int count=RowCount();
    if(selected>=count) selected=count-1;
    if(selected<0) selected=0;
    if(ui&W3R_UI_UP) selected=(selected+count-1)%count;
    if(ui&W3R_UI_DOWN) selected=(selected+1)%count;
    if(ui&(W3R_UI_LEFT|W3R_UI_RIGHT))
        (void)AdjustRow(selected,(ui&W3R_UI_RIGHT)?1:-1);
    if(ui&W3R_UI_CONFIRM) (void)AdjustRow(selected,1);
    if(ui&W3R_UI_BACK) {
        if(page==PAGE_ROOT) ControllerUI_Close();
        else if(page==PAGE_TOUCH) { page=PAGE_ROOT;selected=2; }
        else if(page==PAGE_PAD) { page=PAGE_ROOT;selected=4; }
        else if(page==PAGE_PROFILES) { page=PAGE_ROOT;selected=5; }
    }
    if(ui&W3R_UI_MENU) ControllerUI_Close();
}

/* ---- Pointer ------------------------------------------------------------- */
bool ControllerUI_PointerDown(float x,float y)
{
    if(!active) return false;
    if(page==PAGE_LAYOUT) {
        SDL_FRect save=LayoutExitButton(true,last_output_w,last_output_h);
        SDL_FRect cancel=LayoutExitButton(false,last_output_w,last_output_h);
        if(x>=save.x && x<save.x+save.w && y>=save.y && y<save.y+save.h) {
            dragging=false;ControllerUI_LayoutCommit();return true;
        }
        if(x>=cancel.x && x<cancel.x+cancel.w && y>=cancel.y && y<cancel.y+cancel.h) {
            dragging=false;ControllerUI_LayoutCancel();return true;
        }
        for(unsigned action=0;action<LAYOUT_ACTION_COUNT;++action) {
            SDL_FRect button=LayoutActionButton(action,last_output_w,last_output_h);
            if(x<button.x || x>=button.x+button.w || y<button.y || y>=button.y+button.h) continue;
            dragging=false;
            switch(action) {
            case LAYOUT_SIZE_DOWN:(void)ControllerUI_LayoutResize(-1);break;
            case LAYOUT_SIZE_UP:(void)ControllerUI_LayoutResize(1);break;
            case LAYOUT_ALPHA_DOWN:(void)ControllerUI_LayoutOpacity(-1);break;
            case LAYOUT_ALPHA_UP:(void)ControllerUI_LayoutOpacity(1);break;
            case LAYOUT_VISIBLE:(void)ControllerUI_LayoutToggleEnabled();break;
            case LAYOUT_RESET:ControllerUI_LayoutReset();break;
            case LAYOUT_CONTEXT:layout_menu=!layout_menu;layout_selection=0;break;
            }
            return true;
        }
        /* Pick the nearest control whose circle contains the pointer. */
        touch_config touch;LayoutGet(&touch);
        float best=1e9f;int best_index=-1;
        for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
            if(layout_menu && i>TOUCH_LAYOUT_USE) continue;
            float cx=(float)touch.control[i].x/1000.0f*last_output_w;
            float cy=(float)touch.control[i].y/1000.0f*last_output_h;
            float radius=(last_output_w<last_output_h?last_output_w:last_output_h)*0.06f;
            float dx=x-cx,dy=y-cy,distance=sqrtf(dx*dx+dy*dy);
            if(distance<=radius*1.6f && distance<best) { best=distance;best_index=(int)i; }
        }
        if(best_index>=0) {
            layout_selection=best_index;
            touch_control_layout *control=&touch.control[best_index];
            float cx=(float)control->x/1000.0f*last_output_w,cy=(float)control->y/1000.0f*last_output_h;
            drag_offset_x=x-cx;drag_offset_y=y-cy;dragging=true;
        }
        return true;
    }
    int count=RowCount();
    for(int row=0;row<count;++row) {
        float rx,ry,rw,rh;
        if(!ControllerUI_RowRect(row,last_output_w,last_output_h,&rx,&ry,&rw,&rh)) continue;
        if(y>=ry && y<ry+rh && x>=rx && x<rx+rw) {
            selected=row;
            /* Left and right edges allow touch users to adjust both ways. */
            (void)AdjustRow(row,x<rx+rw*0.33f?-1:1);
            return true;
        }
    }
    return true;
}
void ControllerUI_PointerMove(float x,float y)
{
    if(!active || page!=PAGE_LAYOUT || !dragging) return;
    touch_config touch;LayoutGet(&touch);
    if(layout_selection<0 || layout_selection>=TOUCH_LAYOUT_COUNT) return;
    float cx=x-drag_offset_x,cy=y-drag_offset_y;
    cx=cx<0.0f?0.0f:cx>last_output_w?last_output_w:cx;
    cy=cy<0.0f?0.0f:cy>last_output_h?last_output_h:cy;
    touch_control_layout *control=&touch.control[layout_selection];
    control->x=(unsigned)(cx*1000.0f/last_output_w+0.5f);
    control->y=(unsigned)(cy*1000.0f/last_output_h+0.5f);
    (void)LayoutSet(&touch);
}
void ControllerUI_PointerUp(float x,float y)
{
    (void)x;(void)y;dragging=false;
}

/* ---- Layout editor ------------------------------------------------------- */
int ControllerUI_LayoutSelection(void) { return layout_selection; }
void ControllerUI_LayoutSelect(int index)
{
    if(index>=0 && index<TOUCH_LAYOUT_COUNT) layout_selection=index;
}
bool ControllerUI_LayoutNudge(int dx,int dy)
{
    if(page!=PAGE_LAYOUT) return false;
    touch_config touch;LayoutGet(&touch);
    int x=(int)touch.control[layout_selection].x+dx*5;
    int y=(int)touch.control[layout_selection].y+dy*5;
    x=x<0?0:x>1000?1000:x;y=y<0?0:y>1000?1000:y;
    touch.control[layout_selection].x=(unsigned)x;
    touch.control[layout_selection].y=(unsigned)y;
    return LayoutSet(&touch);
}
bool ControllerUI_LayoutResize(int direction)
{
    if(page!=PAGE_LAYOUT) return false;
    touch_config touch;LayoutGet(&touch);
    int scale=(int)touch.control[layout_selection].scale+(direction<0?-10:10);
    scale=scale<50?50:scale>160?160:scale;
    touch.control[layout_selection].scale=(unsigned)scale;
    return LayoutSet(&touch);
}
bool ControllerUI_LayoutOpacity(int direction)
{
    if(page!=PAGE_LAYOUT) return false;
    touch_config touch;LayoutGet(&touch);
    int opacity=(int)touch.control[layout_selection].opacity+(direction<0?-5:5);
    opacity=opacity<10?10:opacity>100?100:opacity;
    touch.control[layout_selection].opacity=(unsigned)opacity;
    return LayoutSet(&touch);
}
bool ControllerUI_LayoutToggleEnabled(void)
{
    if(page!=PAGE_LAYOUT) return false;
    touch_config touch;LayoutGet(&touch);
    touch.control[layout_selection].enabled=!touch.control[layout_selection].enabled;
    return LayoutSet(&touch);
}
void ControllerUI_LayoutReset(void)
{
    touch_config touch;LayoutGet(&touch);
    if(layout_menu) {
        ct_controller_profile defaults;CT_ControllerProfileDefaults(&defaults,"Default");
        memcpy(touch.control,defaults.menu.control,sizeof(touch.control));touch.scale=defaults.menu.scale;
    } else TouchConfig_ResetLayout(&touch);
    (void)LayoutSet(&touch);
}
void ControllerUI_LayoutCommit(void)
{
    page=PAGE_TOUCH;selected=1;
    CT_ControllerProfileCapture();
    save_request=true;
}
void ControllerUI_LayoutCancel(void)
{
    (void)TouchConfig_Set(&snapshot_gameplay);
    (void)TouchConfig_SetMenu(&snapshot_menu);
    (void)CT_GamepadSet(&snapshot_pad);
    page=PAGE_TOUCH;selected=3;
}

/* ---- Keyboard ------------------------------------------------------------ */
bool ControllerUI_Key(int keycode,bool down)
{
    if(!active) return false;
    if(!down) return true;
    if(renaming) {
        if(keycode==SDLK_ESCAPE) { EndRename(false);return true; }
        if(keycode==SDLK_RETURN || keycode==SDLK_KP_ENTER) { EndRename(true);return true; }
        if(keycode==SDLK_BACKSPACE) {
            if(rename_length) rename_buffer[--rename_length]=0;
            return true;
        }
        return true;
    }
    if(page==PAGE_LAYOUT) {
        if(keycode==SDLK_ESCAPE) { ControllerUI_LayoutCancel();return true; }
        if(keycode==SDLK_RETURN || keycode==SDLK_KP_ENTER) { ControllerUI_LayoutCommit();return true; }
        if(keycode==SDLK_TAB) { layout_selection=(layout_selection+1)%TOUCH_LAYOUT_COUNT;return true; }
        if(keycode==SDLK_LEFT) return ControllerUI_LayoutNudge(-1,0);
        if(keycode==SDLK_RIGHT) return ControllerUI_LayoutNudge(1,0);
        if(keycode==SDLK_UP) return ControllerUI_LayoutNudge(0,-1);
        if(keycode==SDLK_DOWN) return ControllerUI_LayoutNudge(0,1);
        if(keycode==SDLK_PLUS || keycode==SDLK_EQUALS) return ControllerUI_LayoutResize(1);
        if(keycode==SDLK_MINUS) return ControllerUI_LayoutResize(-1);
        if(keycode==SDLK_LEFTBRACKET) return ControllerUI_LayoutOpacity(-1);
        if(keycode==SDLK_RIGHTBRACKET) return ControllerUI_LayoutOpacity(1);
        if(keycode=='h' || keycode=='H') return ControllerUI_LayoutToggleEnabled();
        if(keycode=='r' || keycode=='R') { ControllerUI_LayoutReset();return true; }
        return true;
    }
    int count=RowCount();
    if(keycode==SDLK_ESCAPE || keycode==SDLK_BACKSPACE) {
        if(page==PAGE_ROOT) ControllerUI_Close();
        else if(page==PAGE_TOUCH) { page=PAGE_ROOT;selected=2; }
        else if(page==PAGE_PAD) { page=PAGE_ROOT;selected=4; }
        else if(page==PAGE_PROFILES) { page=PAGE_ROOT;selected=5; }
        return true;
    }
    if(keycode==SDLK_UP) { selected=(selected+count-1)%count;return true; }
    if(keycode==SDLK_DOWN) { selected=(selected+1)%count;return true; }
    if(keycode==SDLK_LEFT) { (void)AdjustRow(selected,-1);return true; }
    if(keycode==SDLK_RIGHT) { (void)AdjustRow(selected,1);return true; }
    if(keycode==SDLK_RETURN || keycode==SDLK_KP_ENTER || keycode==' ') {
        (void)AdjustRow(selected,1);return true;
    }
    return true;
}
void ControllerUI_Text(const char *text)
{
    if(!active || !renaming || !text) return;
    for(const unsigned char *p=(const unsigned char *)text;*p;++p)
        if(*p>=32 && *p<=126 && rename_length+1<sizeof(rename_buffer)) {
            rename_buffer[rename_length++]=(char)*p;
            rename_buffer[rename_length]=0;
        }
}

/* ---- Drawing ------------------------------------------------------------- */
static void DrawPanel(SDL_Renderer *renderer,const panel_geometry *g,const char *title)
{
    SDL_SetRenderDrawColor(renderer,0,0,0,170);
    int output_w=0,output_h=0;
    if(SDL_GetRenderOutputSize(renderer,&output_w,&output_h)) {
        SDL_FRect full={0,0,(float)output_w,(float)output_h};
        (void)SDL_RenderFillRect(renderer,&full);
    }
    SDL_SetRenderDrawColor(renderer,16,20,28,246);
    SDL_FRect panel={g->panel_x,g->panel_y,g->panel_w,g->panel_h};
    (void)SDL_RenderFillRect(renderer,&panel);
    SDL_SetRenderDrawColor(renderer,90,120,160,255);
    (void)SDL_RenderRect(renderer,&panel);
    SDL_SetRenderDrawColor(renderer,235,240,248,255);
    DrawText(renderer,g->panel_x+g->panel_w*0.04f,g->panel_y+g->panel_h*0.035f,g->title_scale,title);
}
static void DrawRows(SDL_Renderer *renderer,const panel_geometry *g,int count)
{
    if(page==PAGE_PROFILES && renaming) {
        SDL_SetRenderDrawColor(renderer,18,24,34,250);
        SDL_FRect box={g->row_x,g->row_y,g->row_w,g->row_h*2.2f};
        if(box.y+box.h>g->panel_y+g->panel_h) box.y=g->panel_y+g->panel_h-box.h;
        (void)SDL_RenderFillRect(renderer,&box);
        SDL_SetRenderDrawColor(renderer,90,120,160,255);
        (void)SDL_RenderRect(renderer,&box);
        SDL_SetRenderDrawColor(renderer,235,240,248,255);
        float scale=g->row_h/12.0f;if(scale<1.4f) scale=1.4f;
        DrawText(renderer,box.x+12,box.y+8,scale,"PROFILE NAME:");
        DrawText(renderer,box.x+12,box.y+8+10*scale,scale,rename_buffer);
        DrawText(renderer,box.x+12,box.y+box.h-12*scale,scale,"ENTER SAVE  ESC CANCEL");
        return;
    }
    for(int row=0;row<count;++row) {
        float x,y,w,h;
        if(!ControllerUI_RowRect(row,last_output_w,last_output_h,&x,&y,&w,&h)) continue;
        bool highlight=row==selected;
        if(highlight) {
            SDL_SetRenderDrawColor(renderer,54,88,132,235);
            SDL_FRect bar={x,y,w,h-1.0f};
            (void)SDL_RenderFillRect(renderer,&bar);
        } else if((row&1)==0) {
            SDL_SetRenderDrawColor(renderer,24,30,42,180);
            SDL_FRect bar={x,y,w,h-1.0f};
            (void)SDL_RenderFillRect(renderer,&bar);
        }
        char label[96],value[64];
        RowText(row,label,sizeof(label),value,sizeof(value));
        float scale=h/13.0f;if(scale<1.2f) scale=1.2f;
        float text_y=y+(h-7.0f*scale)*0.5f;
        SDL_SetRenderDrawColor(renderer,highlight?255:220,highlight?255:228,highlight?255:238,255);
        DrawText(renderer,x+12.0f,text_y,scale,label);
        SDL_SetRenderDrawColor(renderer,highlight?210:160,highlight?235:190,highlight?255:215,255);
        DrawTextRight(renderer,x+w-12.0f,text_y,scale,value);
    }
}
static void DrawLayout(SDL_Renderer *renderer,const panel_geometry *g)
{
    static const char *const game_names[]={"MOVE","FIRE","USE","WEAPON","MENU","STRAFE"};
    static const char *const menu_names[]={"D PAD","CONFIRM","BACK","","",""};
    const char *const *names=layout_menu?menu_names:game_names;
    touch_config touch;LayoutGet(&touch);
    SDL_SetRenderDrawColor(renderer,0,0,0,120);
    SDL_FRect area={0,0,last_output_w,last_output_h};
    (void)SDL_RenderFillRect(renderer,&area);
    float shortest=last_output_w<last_output_h?last_output_w:last_output_h;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        if(layout_menu && i>TOUCH_LAYOUT_USE) continue;
        float cx=(float)touch.control[i].x/1000.0f*last_output_w;
        float cy=(float)touch.control[i].y/1000.0f*last_output_h;
        float radius=shortest*0.040f*(float)touch.size/100.0f*(float)touch.scale/100.0f*
                     (float)touch.control[i].scale/100.0f;
        bool on=(int)i==layout_selection;
        unsigned alpha=touch.opacity*255U/100U;
        if(touch.control[i].opacity<100U) alpha=alpha*touch.control[i].opacity/100U;
        if(on) alpha=alpha+(255U-alpha)*2U/3U;
        if(alpha<70U) alpha=70U;
        SDL_SetRenderDrawColor(renderer,on?255:210,on?235:225,on?180:235,(Uint8)alpha);
        for(int ring=0;ring<32;++ring) {
            float a0=6.28318530718f*(float)ring/32.0f;
            float a1=6.28318530718f*(float)(ring+1)/32.0f;
            (void)SDL_RenderLine(renderer,cx+cosf(a0)*radius,cy+sinf(a0)*radius,
                                 cx+cosf(a1)*radius,cy+sinf(a1)*radius);
        }
        if(!touch.control[i].enabled) {
            (void)SDL_RenderLine(renderer,cx-radius*0.7f,cy-radius*0.7f,cx+radius*0.7f,cy+radius*0.7f);
            (void)SDL_RenderLine(renderer,cx+radius*0.7f,cy-radius*0.7f,cx-radius*0.7f,cy+radius*0.7f);
        }
        SDL_SetRenderDrawColor(renderer,on?255:220,on?250:230,on?210:245,255);
        float scale=shortest/300.0f;if(scale<1.3f) scale=1.3f;
        DrawText(renderer,cx-TextWidth(names[i],scale)*0.5f,cy+radius+6.0f,scale,names[i]);
    }
    /* Draw actions last so a control near the top cannot obscure them. */
    for(unsigned i=0;i<2;++i) {
        bool save=i==0;
        SDL_FRect button=LayoutExitButton(save,last_output_w,last_output_h);
        SDL_SetRenderDrawColor(renderer,54,88,132,255);
        (void)SDL_RenderFillRect(renderer,&button);
        SDL_SetRenderDrawColor(renderer,235,240,248,255);
        (void)SDL_RenderRect(renderer,&button);
        const char *label=save?"SAVE":"CANCEL";
        float scale=button.h/12.0f;
        if(TextWidth(label,scale)>button.w-8.0f) scale=(button.w-8.0f)/((float)strlen(label)*6.0f);
        if(scale>0.0f) DrawText(renderer,button.x+(button.w-TextWidth(label,scale))*0.5f,
                                button.y+(button.h-7.0f*scale)*0.5f,scale,label);
    }
    const char *const actions[]={"SIZE -","SIZE +","ALPHA -","ALPHA +","SHOW/HIDE","RESET",layout_menu?"MENU":"GAME"};
    for(unsigned i=0;i<LAYOUT_ACTION_COUNT;++i) {
        SDL_FRect button=LayoutActionButton(i,last_output_w,last_output_h);
        SDL_SetRenderDrawColor(renderer,38,62,91,255);(void)SDL_RenderFillRect(renderer,&button);
        SDL_SetRenderDrawColor(renderer,235,240,248,255);(void)SDL_RenderRect(renderer,&button);
        float scale=button.h/12.0f;
        if(TextWidth(actions[i],scale)>button.w-8.0f) scale=(button.w-8.0f)/((float)strlen(actions[i])*6.0f);
        if(scale>0.0f) DrawText(renderer,button.x+(button.w-TextWidth(actions[i],scale))*0.5f,
                                button.y+(button.h-7.0f*scale)*0.5f,scale,actions[i]);
    }
    SDL_SetRenderDrawColor(renderer,235,240,248,255);
    float scale=g->row_h/15.0f;if(scale<1.2f) scale=1.2f;
    float y=g->panel_y+g->panel_h-30.0f*scale;
    char line[160];
    touch_control_layout *selected_control=&touch.control[layout_selection<0?0:layout_selection];
    (void)snprintf(line,sizeof(line),"%s  SIZE %u%%  OPACITY %u%%  %s",
                   names[layout_selection<0?0:layout_selection],selected_control->scale,
                   selected_control->opacity,selected_control->enabled?"VISIBLE":"HIDDEN");
    DrawText(renderer,g->row_x,y,scale,line);
    y+=9.0f*scale;
    DrawText(renderer,g->row_x,y,scale,"ARROWS MOVE   +/- SIZE   [ ] OPACITY   H HIDE   R RESET");
    y+=9.0f*scale;
    DrawText(renderer,g->row_x,y,scale,"ENTER SAVE   ESC CANCEL   TAB NEXT CONTROL");
}
bool ControllerUI_Draw(void *opaque,int output_w,int output_h)
{
    SDL_Renderer *renderer=(SDL_Renderer *)opaque;
    if(!active || !renderer || output_w<1 || output_h<1) return false;
    last_output_w=(float)output_w;last_output_h=(float)output_h;
    panel_geometry g=Geometry((float)output_w,(float)output_h);
    static const char *const titles[]={"CONTROLLER SETUP","TOUCH CONTROLS","GAMEPAD",
        "CONTROLLER PROFILES","EDIT TOUCH LAYOUT"};
    if(page<0 || page>PAGE_LAYOUT) page=PAGE_ROOT;
    DrawPanel(renderer,&g,titles[page]);
    int count=RowCount();
    if(page==PAGE_LAYOUT) DrawLayout(renderer,&g);
    else DrawRows(renderer,&g,count);
    return true;
}

/* ---- Headless contracts -------------------------------------------------- */
void ControllerUI_TestReset(void)
{
    active=false;page=PAGE_ROOT;selected=0;save_request=false;renaming=false;dragging=false;
    layout_selection=0;last_output_w=1280.0f;last_output_h=720.0f;
}
void ControllerUI_TestSetPage(int next) { page=next;selected=0; }
int ControllerUI_Page(void) { return page; }
int ControllerUI_RowCount(void) { return RowCount(); }
int ControllerUI_SelectedRow(void) { return selected; }
bool ControllerUI_TestSelect(int row)
{
    if(row<0 || row>=RowCount()) return false;
    selected=row;return true;
}
bool ControllerUI_TestAdjust(int direction) { return AdjustRow(selected,direction); }
