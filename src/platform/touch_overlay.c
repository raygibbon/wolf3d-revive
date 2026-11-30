/* SPDX-License-Identifier: GPL-2.0-only */
/* Touch controls live entirely in the SDL presentation layer: no framebuffer,
   menu geometry, gameplay rule or original artwork is modified. */
#include "touch_overlay.h"
#include "engine/WL_CONTROLS.h"
#include <math.h>
#include <string.h>
#ifdef __ANDROID__
#include <SDL3/SDL.h>
#endif

typedef enum {
    ROLE_NONE=0,ROLE_MOVE,ROLE_TURN,ROLE_FIRE,ROLE_USE,ROLE_RUN,
    ROLE_WEAPON1,ROLE_WEAPON2,ROLE_WEAPON3,ROLE_WEAPON4,ROLE_MENU,
    ROLE_UP,ROLE_DOWN,ROLE_LEFT,ROLE_RIGHT,ROLE_CONFIRM,ROLE_BACK
} touch_role;
enum { MAX_FINGERS=12 };
typedef struct { bool active;w3r_finger_id id;touch_role role;float last_x,last_y; } finger_slot;
static finger_slot fingers[MAX_FINGERS];
static touch_config config;
static unsigned controller_count;
static bool menu_mode,last_visible;
static int win_w=960,win_h=720,safe_x,safe_y,safe_w=960,safe_h=720;
static float move_x,move_y,turn_pixels;
static bool held[8]; /* fire,use,run,weapons,menu */
static unsigned pending_ui,pending_weapon;
static bool pending_tap;
static float tap_x,tap_y;

static void LoadConfig(void) { TouchConfig_Get(&config); }
void TouchOverlay_SetLayout(int w,int h,int sx,int sy,int sw,int sh)
{
    if(w>0 && h>0) { win_w=w;win_h=h; }
    safe_x=sx;safe_y=sy;safe_w=sw;safe_h=sh;
    if(safe_w<=0 || safe_h<=0) { safe_x=0;safe_y=0;safe_w=win_w;safe_h=win_h; }
    TouchOverlay_ClearAll();
}
void TouchOverlay_SetControllerCount(unsigned count)
{
    bool was=TouchOverlay_Visible();
    controller_count=count;
    if(was!=TouchOverlay_Visible()) TouchOverlay_ClearAll();
}
void TouchOverlay_SetMenuMode(bool menu)
{
    if(menu_mode!=menu) { menu_mode=menu;TouchOverlay_ClearAll(); }
}
bool TouchOverlay_Visible(void)
{
    LoadConfig();
    if(config.visibility==TOUCH_VISIBILITY_ALWAYS) return true;
    if(config.visibility==TOUCH_VISIBILITY_HIDDEN) return false;
    return controller_count==0;
}

static float Unit(void) { return (float)safe_h*(float)config.size/100.0f; }
static void Centre(int which,float *x,float *y,float *radius)
{
    float u=Unit();
    switch(which) {
    case ROLE_MOVE:   *x=(float)safe_x+0.18f*(float)safe_w;*y=(float)safe_y+0.66f*(float)safe_h;*radius=u*0.110f;break;
    case ROLE_FIRE:   *x=(float)safe_x+0.88f*(float)safe_w;*y=(float)safe_y+0.52f*(float)safe_h;*radius=u*0.075f;break;
    case ROLE_USE:    *x=(float)safe_x+0.88f*(float)safe_w;*y=(float)safe_y+0.78f*(float)safe_h;*radius=u*0.065f;break;
    case ROLE_RUN:    *x=(float)safe_x+0.71f*(float)safe_w;*y=(float)safe_y+0.88f*(float)safe_h;*radius=u*0.055f;break;
    case ROLE_WEAPON1:case ROLE_WEAPON2:case ROLE_WEAPON3:case ROLE_WEAPON4:
        *x=(float)safe_x+(0.40f+0.085f*(float)(which-ROLE_WEAPON1))*(float)safe_w;
        *y=(float)safe_y+0.88f*(float)safe_h;*radius=u*0.045f;break;
    case ROLE_MENU:   *x=(float)safe_x+0.94f*(float)safe_w;*y=(float)safe_y+0.09f*(float)safe_h;*radius=u*0.050f;break;
    case ROLE_UP:     *x=(float)safe_x+0.22f*(float)safe_w;*y=(float)safe_y+0.85f*(float)safe_h;*radius=u*0.050f;break;
    case ROLE_DOWN:   *x=(float)safe_x+0.22f*(float)safe_w;*y=(float)safe_y+0.95f*(float)safe_h;*radius=u*0.050f;break;
    case ROLE_LEFT:   *x=(float)safe_x+0.09f*(float)safe_w;*y=(float)safe_y+0.90f*(float)safe_h;*radius=u*0.050f;break;
    case ROLE_RIGHT:  *x=(float)safe_x+0.35f*(float)safe_w;*y=(float)safe_y+0.90f*(float)safe_h;*radius=u*0.050f;break;
    case ROLE_CONFIRM:*x=(float)safe_x+0.78f*(float)safe_w;*y=(float)safe_y+0.90f*(float)safe_h;*radius=u*0.060f;break;
    case ROLE_BACK:   *x=(float)safe_x+0.90f*(float)safe_w;*y=(float)safe_y+0.90f*(float)safe_h;*radius=u*0.060f;break;
    default:          *x=(float)safe_x+0.06f*(float)safe_w;*y=(float)safe_y+0.06f*(float)safe_h;*radius=u*0.060f;break;
    }
}
static bool Inside(int role,float px,float py)
{
    float x,y,r;Centre(role,&x,&y,&r);
    float dx=px-x,dy=py-y;
    return dx*dx+dy*dy<=r*r;
}
static touch_role Pick(float px,float py)
{
    if(menu_mode) {
        /* Menus keep their original pixels: taps are hit-tested against the
           original row geometry by the platform layer, not drawn over here. */
        return ROLE_NONE;
    }
    if(!TouchOverlay_Visible()) {
        /* Documented recovery hotspot: top-left corner opens the menu. */
        return px<(float)safe_x+0.12f*(float)safe_w && py<(float)safe_y+0.12f*(float)safe_h
             ? ROLE_MENU:ROLE_NONE;
    }
    static const int buttons[]={ROLE_FIRE,ROLE_USE,ROLE_RUN,ROLE_WEAPON1,ROLE_WEAPON2,ROLE_WEAPON3,ROLE_WEAPON4,ROLE_MENU};
    for(unsigned i=0;i<sizeof(buttons)/sizeof(buttons[0]);++i) if(Inside(buttons[i],px,py)) return (touch_role)buttons[i];
    if(Inside(ROLE_MOVE,px,py)) return ROLE_MOVE;
    if(px>=(float)safe_x+0.40f*(float)safe_w && py>=(float)safe_y+0.10f*(float)safe_h &&
       py<=(float)safe_y+0.72f*(float)safe_h) return ROLE_TURN;
    return ROLE_NONE;
}
static finger_slot *Find(w3r_finger_id finger)
{
    for(unsigned i=0;i<MAX_FINGERS;++i) if(fingers[i].active && fingers[i].id==finger) return &fingers[i];
    return NULL;
}
static bool RoleHeld(touch_role role)
{
    for(unsigned i=0;i<MAX_FINGERS;++i)
        if(fingers[i].active && fingers[i].role==role) return true;
    return false;
}
static void Recompute(void)
{
    held[0]=RoleHeld(ROLE_FIRE);held[1]=RoleHeld(ROLE_USE);held[2]=RoleHeld(ROLE_RUN);
    for(unsigned i=0;i<4;++i) held[3+i]=RoleHeld((touch_role)(ROLE_WEAPON1+i));
    move_x=move_y=0.0f;
    finger_slot *move=NULL;float best= -1.0f;
    /* Several fingers may own the same analog control. Use the one with the
       largest displacement so lifting another finger cannot strand movement. */
    for(unsigned i=0;i<MAX_FINGERS;++i) if(fingers[i].active && fingers[i].role==ROLE_MOVE) {
        float x,y,r;Centre(ROLE_MOVE,&x,&y,&r);
        float dx=(fingers[i].last_x-x)/(r>1.0f?r:1.0f),dy=(fingers[i].last_y-y)/(r>1.0f?r:1.0f);
        float length=sqrtf(dx*dx+dy*dy);
        if(length>best) { best=length;move=&fingers[i]; }
    }
    if(move) {
        float x,y,r;Centre(ROLE_MOVE,&x,&y,&r);
        float dx=(move->last_x-x)/(r>1.0f?r:1.0f),dy=(move->last_y-y)/(r>1.0f?r:1.0f);
        float length=sqrtf(dx*dx+dy*dy);
        if(length>1.0f) { dx/=length;dy/=length; }
        move_x=dx;move_y=dy;
    }
}
static void Press(touch_role role)
{
    switch(role) {
    case ROLE_WEAPON1:case ROLE_WEAPON2:case ROLE_WEAPON3:case ROLE_WEAPON4:
        pending_weapon=(unsigned)(role-ROLE_WEAPON1+1);pending_ui|=W3R_UI_WEAPON;break;
    case ROLE_MENU:pending_ui|=W3R_UI_MENU;break;
    case ROLE_UP:pending_ui|=W3R_UI_UP;break;
    case ROLE_DOWN:pending_ui|=W3R_UI_DOWN;break;
    case ROLE_LEFT:pending_ui|=W3R_UI_LEFT;break;
    case ROLE_RIGHT:pending_ui|=W3R_UI_RIGHT;break;
    case ROLE_CONFIRM:pending_ui|=W3R_UI_CONFIRM;break;
    case ROLE_BACK:pending_ui|=W3R_UI_BACK;break;
    default:break;
    }
}
bool TouchOverlay_FingerHeld(w3r_finger_id finger)
{ return Find(finger)!=NULL; }
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny)
{
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    if(Find(finger)) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    touch_role role=Pick(px,py);
    if(role==ROLE_NONE) {
        if(menu_mode) { pending_tap=true;tap_x=nx;tap_y=ny; }
        return;
    }
    for(unsigned i=0;i<MAX_FINGERS;++i) if(!fingers[i].active) {
        fingers[i]=(finger_slot){true,finger,role,px,py};
        Press(role);Recompute();return;
    }
}
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny)
{
    finger_slot *slot=Find(finger);
    if(!slot || !(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    if(slot->role==ROLE_TURN) turn_pixels+=px-slot->last_x;
    slot->last_x=px;slot->last_y=py;
    if(slot->role==ROLE_MOVE) Recompute();
}
void TouchOverlay_FingerUp(w3r_finger_id finger,bool cancelled)
{
    finger_slot *slot=Find(finger);
    if(!slot) return;
    touch_role role=slot->role;
    slot->active=false;slot->role=ROLE_NONE;
    if(role==ROLE_TURN && cancelled && !RoleHeld(ROLE_TURN)) turn_pixels=0.0f;
    Recompute();
}
void TouchOverlay_ClearAll(void)
{
    memset(fingers,0,sizeof(fingers));memset(held,0,sizeof(held));
    move_x=move_y=turn_pixels=0.0f;pending_ui=pending_weapon=0;
    pending_tap=false;tap_x=tap_y=0.0f;
    last_visible=TouchOverlay_Visible();
}
void TouchOverlay_Pump(void)
{
    LoadConfig();
    /* Visibility can change in the original controls menu; held roles must
       not survive that transition. */
    if(last_visible!=TouchOverlay_Visible()) TouchOverlay_ClearAll();
    ct_virtual_state state;
    memset(&state,0,sizeof(state));
    state.move_x=move_x;state.move_y= -move_y; /* screen Y grows downward */
    state.deadzone=(float)config.deadzone/100.0f;
    state.buttons=(held[0]?CT_VFIRE:0u)|(held[1]?CT_VUSE:0u)|(held[2]?CT_VRUN:0u);
    float sensitivity=(float)config.sensitivity/10.0f;
    if(config.invert) sensitivity= -sensitivity;
    /* CT_VirtualSet adds relative turn to any undrained delta, so a faster
       presentation rate cannot overwrite turn before gameplay consumes it. */
    state.turn=(int)(turn_pixels*sensitivity*2.5f);
    turn_pixels=0.0f;
    CT_VirtualSet(0,&state);
}
unsigned TouchOverlay_ConsumeUI(unsigned *weapon)
{
    unsigned result=pending_ui;
    pending_ui=0;
    if(weapon) *weapon=pending_weapon;
    pending_weapon=0; /* NULL consumption must also drop stale weapon edges */
    return result;
}
bool TouchOverlay_ConsumeTap(float *nx,float *ny)
{
    if(!pending_tap) return false;
    pending_tap=false;
    if(nx) *nx=tap_x;
    if(ny) *ny=tap_y;
    return true;
}

#ifdef __ANDROID__
static void DrawButton(SDL_Renderer *renderer,int role,const char *label,bool active)
{
    float cx,cy,r,lx,ly,rx,ry;
    Centre(role,&cx,&cy,&r);
    if(!SDL_RenderCoordinatesFromWindow(renderer,cx,cy,&lx,&ly) ||
       !SDL_RenderCoordinatesFromWindow(renderer,cx+r,cy+r,&rx,&ry)) return;
    float rw=rx-lx,rh=ry-ly;
    if(!(rw>0.0f && rh>0.0f)) return;
    unsigned char alpha=(unsigned char)(config.opacity*255/100);
    (void)SDL_SetRenderDrawColor(renderer,active?50:28,active?190:44,active?180:60,alpha);
    SDL_FRect box={lx-rw,ly-rh,rw*2.0f,rh*2.0f};
    (void)SDL_RenderFillRect(renderer,&box);
    (void)SDL_SetRenderDrawColor(renderer,180,205,195,(unsigned char)(alpha+40>255?255:alpha+40));
    (void)SDL_RenderRect(renderer,&box);
    if(label && rw>6.0f) (void)SDL_RenderDebugText(renderer,lx-rw*0.65f,ly-rh*0.35f,label);
}
#endif
void TouchOverlay_Draw(void *opaque)
{
#ifdef __ANDROID__
    SDL_Renderer *renderer=(SDL_Renderer *)opaque;
    if(!renderer) return;
    bool visible=TouchOverlay_Visible();
    /* Menus are never decorated: original fonts, colours and geometry stay
       byte-for-byte equivalent to the desktop frame. */
    if(!visible || menu_mode) {
        if(last_visible && !visible) TouchOverlay_ClearAll();
        last_visible=visible;return;
    }
    last_visible=true;
    SDL_BlendMode previous=SDL_BLENDMODE_NONE;
    (void)SDL_GetRenderDrawBlendMode(renderer,&previous);
    (void)SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    DrawButton(renderer,ROLE_MOVE,"MOVE",false);
    DrawButton(renderer,ROLE_FIRE,"FIRE",held[0]);
    DrawButton(renderer,ROLE_USE,"USE",held[1]);
    DrawButton(renderer,ROLE_RUN,"RUN",held[2]);
    DrawButton(renderer,ROLE_WEAPON1,"1",false);
    DrawButton(renderer,ROLE_WEAPON2,"2",false);
    DrawButton(renderer,ROLE_WEAPON3,"3",false);
    DrawButton(renderer,ROLE_WEAPON4,"4",false);
    DrawButton(renderer,ROLE_MENU,"MENU",false);
    (void)SDL_SetRenderDrawBlendMode(renderer,previous);
#else
    (void)opaque;
#endif
}
