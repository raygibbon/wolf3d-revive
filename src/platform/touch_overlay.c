/* SPDX-License-Identifier: GPL-2.0-only */
/* Touch controls live entirely in the SDL presentation layer: no framebuffer,
   menu geometry, gameplay rule or original artwork is modified. */
#include "touch_overlay.h"
#include "engine/WL_CONTROLS.h"
#include <math.h>
#include <string.h>
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
#include <SDL3/SDL.h>
#endif

typedef enum {
    ROLE_NONE=0,
    ROLE_MOVE=W3R_TOUCH_MOVE,
    ROLE_TURN=W3R_TOUCH_TURN,
    ROLE_FIRE=W3R_TOUCH_FIRE,
    ROLE_USE=W3R_TOUCH_USE,
    ROLE_WEAPON_PREV=W3R_TOUCH_WEAPON_PREV,
    ROLE_WEAPON_NEXT=W3R_TOUCH_WEAPON_NEXT,
    ROLE_MENU=W3R_TOUCH_MENU,
    ROLE_RECOVERY=100
} touch_role;
enum { MAX_FINGERS=12 };
#define NAV_DELAY_NS UINT64_C(350000000)
#define NAV_PERIOD_NS UINT64_C(110000000)
#define TOUCH_REFERENCE_WIDTH 960.0

typedef struct { bool active;w3r_finger_id id;touch_role role;float last_x,last_y; } finger_slot;
static finger_slot fingers[MAX_FINGERS];
static touch_config config;
static unsigned controller_count;
static bool menu_mode,last_visible;
static int win_w=960,win_h=720,safe_x,safe_y,safe_w=960,safe_h=720;
static float move_x,move_y,turn_pixels;
static double turn_remainder;
static int menu_nav_direction;
static uint64_t nav_start_ns,nav_last_ns;
static bool held[3]; /* fire, use; index 2 reserved for held edge actions */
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
static float Clamp(float value,float low,float high)
{ return value<low?low:value>high?high:value; }
static int LayoutIndex(int role)
{
    switch(role) {
    case ROLE_MOVE:return TOUCH_LAYOUT_MOVE;
    case ROLE_FIRE:return TOUCH_LAYOUT_FIRE;
    case ROLE_USE:return TOUCH_LAYOUT_USE;
    case ROLE_WEAPON_PREV:return TOUCH_LAYOUT_WEAPON_PREV;
    case ROLE_WEAPON_NEXT:return TOUCH_LAYOUT_WEAPON_NEXT;
    case ROLE_MENU:return TOUCH_LAYOUT_MENU;
    default:return -1;
    }
}
static int LayoutRole(int index)
{
    static const int roles[]={ROLE_MOVE,ROLE_FIRE,ROLE_USE,ROLE_WEAPON_PREV,ROLE_WEAPON_NEXT,ROLE_MENU};
    return index>=0 && index<TOUCH_LAYOUT_COUNT?roles[index]:ROLE_NONE;
}
static float Unit(void)
{
    LoadConfig();
    float shortest=(float)(safe_w<safe_h?safe_w:safe_h);
    return shortest*(float)config.size/100.0f;
}
/* One layout table: drawing, hit-testing and headless geometry contracts all
   call Centre(). Positions are thousandths of the safe area; radii use its
   shorter side, then individual and overall scale, so aspect changes never
   stretch a circle or move it outside the safe area. */
static void Centre(int which,float *x,float *y,float *radius)
{
    int index=LayoutIndex(which);
    float factor=0.040f,individual=1.0f;
    float fx=0.07f,fy=0.07f;
    if(index>=0) {
        fx=(float)config.control[index].x/1000.0f;
        fy=(float)config.control[index].y/1000.0f;
        individual=(float)config.control[index].scale/100.0f;
        if(index==TOUCH_LAYOUT_MOVE) factor=0.125f;
        else if(index==TOUCH_LAYOUT_FIRE) factor=0.085f;
        else if(index==TOUCH_LAYOUT_USE) factor=0.070f;
        else if(index==TOUCH_LAYOUT_WEAPON_PREV || index==TOUCH_LAYOUT_WEAPON_NEXT) factor=0.042f;
        else if(index==TOUCH_LAYOUT_MENU) factor=0.050f;
    }
    float r=Unit()*factor*individual*(float)config.scale/100.0f;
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
    if(LayoutIndex(role)<0) return false;
    Centre(role,x,y,radius);
    return true;
}
static float RectPenalty(float rx,float ry,float rw,float rh)
{
    float penalty=0.0f;
    for(int i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        float x,y,r;Centre(LayoutRole(i),&x,&y,&r);
        float dx=x-Clamp(x,rx,rx+rw),dy=y-Clamp(y,ry,ry+rh);
        if(dx*dx+dy*dy<r*r) penalty+=3.14159265f*r*r;
    }
    return penalty;
}
void TouchOverlay_TurnBounds(float *x,float *y,float *w,float *h)
{
    /* The free right-side surface is preferred, but a custom layout can move
       controls into it. Pick the least-occluded large surface instead of
       forcing an arbitrary hidden region under a moved button. */
    static const float candidates[4][4]={
        {0.38f,0.16f,0.62f,0.54f}, {0.00f,0.16f,0.30f,0.54f},
        {0.20f,0.00f,0.60f,0.20f}, {0.20f,0.70f,0.60f,0.30f}
    };
    float best=-1.0f,bx=0.0f,by=0.0f,bw=0.0f,bh=0.0f;
    for(unsigned i=0;i<4;++i) {
        float cx=(float)safe_x+candidates[i][0]*(float)safe_w;
        float cy=(float)safe_y+candidates[i][1]*(float)safe_h;
        float cw=candidates[i][2]*(float)safe_w,ch=candidates[i][3]*(float)safe_h;
        float score=cw*ch-2.0f*RectPenalty(cx,cy,cw,ch);
        if(score>best) { best=score;bx=cx;by=cy;bw=cw;bh=ch; }
    }
    if(x) *x=bx;
    if(y) *y=by;
    if(w) *w=bw;
    if(h) *h=bh;
}
static bool Inside(int role,float px,float py)
{
    float x,y,r;Centre(role,&x,&y,&r);
    float dx=px-x,dy=py-y;
    return dx*dx+dy*dy<=r*r;
}
static bool InTurn(float px,float py)
{
    float x,y,w,h;TouchOverlay_TurnBounds(&x,&y,&w,&h);
    return px>=x && px<=x+w && py>=y && py<=y+h;
}
static touch_role Pick(float px,float py)
{
    static const int buttons[]={ROLE_FIRE,ROLE_USE,ROLE_WEAPON_PREV,ROLE_WEAPON_NEXT,ROLE_MENU,ROLE_MOVE};
    for(unsigned i=0;i<sizeof(buttons)/sizeof(buttons[0]);++i)
        if(Inside(buttons[i],px,py)) return (touch_role)buttons[i];
    if(!menu_mode && !editing && InTurn(px,py)) return ROLE_TURN;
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
    held[0]=RoleHeld(ROLE_FIRE);held[1]=RoleHeld(ROLE_USE);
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
    if(editing) return; /* editing never activates an underlying control */
    if(menu_mode) {
        switch(role) {
        case ROLE_FIRE:pending_ui|=W3R_UI_CONFIRM;break;
        case ROLE_USE:pending_ui|=W3R_UI_BACK;break;
        case ROLE_MENU:case ROLE_RECOVERY:pending_ui|=W3R_UI_MENU;break;
        default:break; /* weapons and turn produce no gameplay action in menus */
        }
        return;
    }
    switch(role) {
    case ROLE_WEAPON_PREV:pending_ui|=W3R_UI_WEAPON_PREV;break;
    case ROLE_WEAPON_NEXT:pending_ui|=W3R_UI_WEAPON_NEXT;break;
    case ROLE_MENU:case ROLE_RECOVERY:pending_ui|=W3R_UI_MENU;break;
    default:break;
    }
}
bool TouchOverlay_FingerHeld(w3r_finger_id finger)
{ return Find(finger)!=NULL; }
static bool CanPlace(int index,unsigned x,unsigned y)
{
    touch_config saved=config;
    unsigned old_x=config.control[index].x,old_y=config.control[index].y;
    config.control[index].x=x;config.control[index].y=y;
    bool ok=true;
    for(int i=0;i<TOUCH_LAYOUT_COUNT && ok;++i) {
        if(i==index) continue;
        float ax,ay,ar,bx,by,br;
        Centre(LayoutRole(index),&ax,&ay,&ar);Centre(LayoutRole(i),&bx,&by,&br);
        float dx=ax-bx,dy=ay-by;
        if(dx*dx+dy*dy<(ar+br)*(ar+br)*0.5625f) ok=false; /* 75% separation */
    }
    config.control[index].x=old_x;config.control[index].y=old_y;
    config=saved;
    return ok;
}
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny)
{
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    if(Find(finger)) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    if(editing) {
        touch_role role=Pick(px,py);
        int index=LayoutIndex(role);
        if(index<0 || edit_finger_active) return;
        float x,y,r;Centre(role,&x,&y,&r);(void)r;
        edit_index=index;edit_finger=finger;edit_finger_active=true;
        edit_grab_x=px-x;edit_grab_y=py-y;
        return;
    }
    LoadConfig();
    touch_role role=ROLE_NONE;
    if(TouchOverlay_Visible()) role=Pick(px,py);
    else if(config.visibility==TOUCH_VISIBILITY_HIDDEN && Inside(ROLE_RECOVERY,px,py)) role=ROLE_RECOVERY;
    if(role==ROLE_NONE) {
        /* A tap outside a visible control reaches the original menu pixels;
           it never becomes an arbitrary hidden navigation region. */
        if(menu_mode) { pending_tap=true;tap_x=nx;tap_y=ny; }
        return;
    }
    for(unsigned i=0;i<MAX_FINGERS;++i) if(!fingers[i].active) {
        fingers[i]=(finger_slot){true,finger,role,px,py};
        if(role==ROLE_FIRE) pending_press|=CT_VFIRE;
        if(role==ROLE_USE) pending_press|=CT_VUSE;
        Press(role);Recompute();return;
    }
}
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny)
{
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return;
    if(editing) {
        if(!edit_finger_active || finger!=edit_finger) return;
        LoadConfig();
        float px=(float)win_w*nx-(float)edit_grab_x,py=(float)win_h*ny-(float)edit_grab_y;
        float x,y,r;Centre(LayoutRole(edit_index),&x,&y,&r);
        px=Clamp(px,(float)safe_x+r,(float)safe_x+(float)safe_w-r);
        py=Clamp(py,(float)safe_y+r,(float)safe_y+(float)safe_h-r);
        unsigned cx=(unsigned)((px-(float)safe_x)*1000.0f/(float)safe_w+0.5f);
        unsigned cy=(unsigned)((py-(float)safe_y)*1000.0f/(float)safe_h+0.5f);
        if(cx>1000U) cx=1000U;
        if(cy>1000U) cy=1000U;
        if(CanPlace(edit_index,cx,cy)) {
            config.control[edit_index].x=cx;config.control[edit_index].y=cy;
            (void)TouchConfig_Set(&config);
        }
        return;
    }
    finger_slot *slot=Find(finger);
    if(!slot) return;
    float px=(float)win_w*nx,py=(float)win_h*ny;
    if(slot->role==ROLE_TURN) turn_pixels+=px-slot->last_x;
    slot->last_x=px;slot->last_y=py;
    if(slot->role==ROLE_MOVE) Recompute();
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
    if(role==ROLE_TURN && cancelled && !RoleHeld(ROLE_TURN)) { turn_pixels=0.0f;turn_remainder=0.0; }
    Recompute();
}
void TouchOverlay_ClearAll(void)
{
    memset(fingers,0,sizeof(fingers));memset(held,0,sizeof(held));
    edit_finger_active=false;
    move_x=move_y=turn_pixels=0.0f;turn_remainder=0.0;menu_nav_direction=0;
    nav_start_ns=nav_last_ns=0;
    pending_ui=pending_press=0;pending_tap=false;tap_x=tap_y=0.0f;
    last_visible=TouchOverlay_Visible();
}
static uint64_t Now(void)
{
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_COMPOSITION_TEST)
    return SDL_GetTicksNS();
#else
    return 0;
#endif
}
static void UpdateMenuNavigation(void)
{
    int direction=0;
    float ax=fabsf(move_x),ay=fabsf(move_y);
    if(ax>0.55f || ay>0.55f) {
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
void TouchOverlay_Pump(void)
{
    LoadConfig();
    /* Visibility can change in the original controls menu; held roles must
       not survive that transition. */
    if(last_visible!=TouchOverlay_Visible()) TouchOverlay_ClearAll();
    if(editing) { CT_VirtualClear(0);return; }
    if(menu_mode) {
        /* Menus use the joystick and visible buttons only. No touch source
           may leave movement, turning or firing behind for gameplay. */
        CT_VirtualClear(0);
        UpdateMenuNavigation();
        return;
    }
    ct_virtual_state state;
    memset(&state,0,sizeof(state));
    state.move_x=move_x;state.move_y= -move_y; /* screen Y grows downward */
    state.deadzone=(float)config.deadzone/100.0f;
    state.buttons=(held[0]?CT_VFIRE:0u)|(held[1]?CT_VUSE:0u)|pending_press;
    pending_press=0;
    /* Normalise to a 960px reference safe width so the same finger fraction
       produces the same turn at every resolution and aspect ratio. The
       fractional count is carried between pumps: presentation rate must never
       decide whether a small drag becomes a whole simulation count. */
    double scale=(double)config.sensitivity*0.25*(TOUCH_REFERENCE_WIDTH/(double)safe_w);
    if(config.invert) scale= -scale;
    double counts=(double)turn_pixels*scale+turn_remainder;
    turn_pixels=0.0f;
    if(counts>8192.0) counts=8192.0;
    if(counts< -8192.0) counts= -8192.0;
    int whole=(int)counts;
    turn_remainder=counts-(double)whole;
    state.turn=whole;
    CT_VirtualSet(0,&state);
}
unsigned TouchOverlay_ConsumeUI(unsigned *weapon)
{
    unsigned result=pending_ui;
    pending_ui=0;
    /* Weapon cycling is owned by gameplay; menus and hidden overlays emit
       no weapon index, so a stale value must never be replayed. */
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
        LoadConfig();edit_snapshot=config;edit_index=0;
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
    config.control[edit_index].scale=(unsigned)next;
    (void)TouchConfig_Set(&config);
}
void TouchOverlay_NudgeEdit(int dx,int dy)
{
    if(!editing || (!dx && !dy)) return;
    LoadConfig();
    int x=(int)config.control[edit_index].x+dx*20;
    int y=(int)config.control[edit_index].y+dy*20;
    x=x<0?0:x>1000?1000:x;y=y<0?0:y>1000?1000:y;
    if(CanPlace(edit_index,(unsigned)x,(unsigned)y)) {
        config.control[edit_index].x=(unsigned)x;config.control[edit_index].y=(unsigned)y;
        (void)TouchConfig_Set(&config);
    }
}
void TouchOverlay_MirrorEditLayout(void)
{
    if(!editing) return;
    LoadConfig();
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        unsigned x=config.control[i].x;
        config.control[i].x=x>1000U?0U:1000U-x;
    }
    (void)TouchConfig_Set(&config);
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
static void StrokeColour(SDL_Renderer *renderer,bool active,bool faint)
{
    unsigned char alpha=(unsigned char)(config.opacity*255u/100u);
    if(editing) alpha=(unsigned char)(alpha+((255u-alpha)*2u/3u));
    if(faint) alpha=(unsigned char)((unsigned)alpha*3u/4u);
    if(active && alpha<255) alpha=(unsigned char)((unsigned)alpha+((255u-(unsigned)alpha)*2u/3u));
    bool highlight=editing && draw_role==edit_index;
    (void)SDL_SetRenderDrawColor(renderer,highlight?255:active?255:225,
                                 highlight?235:active?255:235,highlight?180:active?255:240,alpha);
}
static void StrokeLine(SDL_Renderer *renderer,float x1,float y1,float x2,float y2,bool active,bool faint)
{
    SDL_FPoint a,b;
    if(!WindowPoint(renderer,x1,y1,&a) || !WindowPoint(renderer,x2,y2,&b)) return;
    StrokeColour(renderer,active,faint);
    (void)SDL_RenderLine(renderer,a.x,a.y,b.x,b.y);
}
static void StrokeCircle(SDL_Renderer *renderer,float cx,float cy,float rx,float ry,bool active,bool faint)
{
    enum { SEGMENTS=32 };
    SDL_FPoint points[SEGMENTS+1];
    for(int i=0;i<=SEGMENTS;++i) {
        float angle=6.28318530718f*(float)i/(float)SEGMENTS;
        if(!WindowPoint(renderer,cx+cosf(angle)*rx,cy+sinf(angle)*ry,&points[i])) return;
    }
    StrokeColour(renderer,active,faint);
    (void)SDL_RenderLines(renderer,points,SEGMENTS+1);
}
static void StrokeChevron(SDL_Renderer *renderer,float cx,float cy,float r,bool right,bool active)
{
    float dx=right?0.35f*r:-0.35f*r;
    StrokeLine(renderer,cx-dx,cy-0.30f*r,cx+dx,cy,active,false);
    StrokeLine(renderer,cx+dx,cy,cx-dx,cy+0.30f*r,active,false);
}
static void DrawControl(SDL_Renderer *renderer,int role)
{
    draw_role=role;
    float cx,cy,rx,ry;Centre(role,&cx,&cy,&rx);ry=rx;
    bool active=RoleHeld((touch_role)role);
    if(role==ROLE_MOVE) active=active||move_x!=0.0f||move_y!=0.0f;
    if(editing && role==LayoutRole(edit_index)) StrokeCircle(renderer,cx,cy,rx*1.18f,ry*1.18f,true,true);
    StrokeCircle(renderer,cx,cy,rx,ry,active,false);
    switch(role) {
    case ROLE_MOVE:
        if(menu_mode) {
            StrokeLine(renderer,cx,cy-0.45f*rx,cx,cy-0.15f*rx,active,false);
            StrokeLine(renderer,cx,cy+0.15f*rx,cx,cy+0.45f*rx,active,false);
            StrokeLine(renderer,cx-0.45f*rx,cy,cx-0.15f*rx,cy,active,false);
            StrokeLine(renderer,cx+0.15f*rx,cy,cx+0.45f*rx,cy,active,false);
        } else {
            /* Moving thumb indicator stays within the same circular body. */
            float tx=cx+move_x*rx*0.55f,ty=cy+move_y*ry*0.55f;
            StrokeCircle(renderer,tx,ty,rx*0.24f,ry*0.24f,true,false);
        }
        break;
    case ROLE_FIRE:
        if(menu_mode) { /* check mark = confirm */
            StrokeLine(renderer,cx-0.38f*rx,cy,cx-0.08f*rx,cy+0.28f*ry,active,false);
            StrokeLine(renderer,cx-0.08f*rx,cy+0.28f*ry,cx+0.42f*rx,cy-0.34f*ry,active,false);
        } else { /* crosshair = fire */
            StrokeLine(renderer,cx-0.52f*rx,cy,cx-0.20f*rx,cy,active,false);
            StrokeLine(renderer,cx+0.20f*rx,cy,cx+0.52f*rx,cy,active,false);
            StrokeLine(renderer,cx,cy-0.52f*ry,cx,cy-0.20f*ry,active,false);
            StrokeLine(renderer,cx,cy+0.20f*ry,cx,cy+0.52f*ry,active,false);
            StrokeCircle(renderer,cx,cy,rx*0.14f,ry*0.14f,active,false);
        }
        break;
    case ROLE_USE:
        if(menu_mode) {
            StrokeChevron(renderer,cx,cy,rx,false,active);
        } else { /* door = interact */
            float w=0.42f*rx,h=0.52f*ry;
            StrokeLine(renderer,cx-w,cy-h,cx+w,cy-h,active,false);
            StrokeLine(renderer,cx+w,cy-h,cx+w,cy+h,active,false);
            StrokeLine(renderer,cx+w,cy+h,cx-w,cy+h,active,false);
            StrokeLine(renderer,cx-w,cy+h,cx-w,cy-h,active,false);
            StrokeLine(renderer,cx+w*0.45f,cy,cx+w*0.75f,cy,active,false);
        }
        break;
    case ROLE_WEAPON_PREV:StrokeChevron(renderer,cx,cy,rx,false,active);break;
    case ROLE_WEAPON_NEXT:StrokeChevron(renderer,cx,cy,rx,true,active);break;
    case ROLE_MENU:case ROLE_RECOVERY:
        if(menu_mode && role==ROLE_MENU) {
            StrokeLine(renderer,cx-0.35f*rx,cy-0.35f*ry,cx+0.35f*rx,cy+0.35f*ry,active,false);
            StrokeLine(renderer,cx+0.35f*rx,cy-0.35f*ry,cx-0.35f*rx,cy+0.35f*ry,active,false);
        } else {
            float bar=0.14f*rx;
            StrokeLine(renderer,cx-bar,cy-0.40f*ry,cx-bar,cy+0.40f*ry,active,false);
            StrokeLine(renderer,cx+bar,cy-0.40f*ry,cx+bar,cy+0.40f*ry,active,false);
        }
        break;
    default:break;
    }
}
static void DrawTurnHint(SDL_Renderer *renderer)
{
    float x,y,w,h;TouchOverlay_TurnBounds(&x,&y,&w,&h);
    float cy=y+h*0.50f,left=x+w*0.42f,right=x+w*0.68f,r=h*0.055f;
    StrokeLine(renderer,left-r,cy,left+r,cy,false,true);
    StrokeChevron(renderer,left-r,cy,r,false,false);
    StrokeLine(renderer,right-r,cy,right+r,cy,false,true);
    StrokeChevron(renderer,right+r,cy,r,true,false);
}
#endif

void TouchOverlay_Draw(void *opaque)
{
    LoadConfig();
    bool visible=TouchOverlay_Visible();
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
        DrawControl(renderer,ROLE_RECOVERY);
    } else {
        if(!editing) DrawTurnHint(renderer);
        DrawControl(renderer,ROLE_MOVE);
        DrawControl(renderer,ROLE_FIRE);
        DrawControl(renderer,ROLE_USE);
        DrawControl(renderer,ROLE_MENU);
        if(!menu_mode) {
            DrawControl(renderer,ROLE_WEAPON_PREV);
            DrawControl(renderer,ROLE_WEAPON_NEXT);
        }
    }
    (void)SDL_SetRenderDrawColor(renderer,colour.r,colour.g,colour.b,colour.a);
    (void)SDL_SetRenderDrawBlendMode(renderer,previous);
#else
    (void)opaque;
    if(!visible && config.visibility==TOUCH_VISIBILITY_HIDDEN) {
        /* Geometry contracts still exercise the recovery bounds headlessly. */
        float x,y,r;Centre(ROLE_RECOVERY,&x,&y,&r);
        (void)x;(void)y;(void)r;
    }
#endif
}
