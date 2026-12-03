/* SPDX-License-Identifier: GPL-2.0-only */
/* SDL3 gamepad adapter. One deterministic active controller feeds gameplay. */
#include "controller_input.h"
#include "touch_overlay.h"
#include "engine/WL_CONTROLS.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_gamepad.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_GAMEPADS=8 };
typedef struct { SDL_JoystickID id;SDL_Gamepad *pad; } gamepad_slot;
static gamepad_slot pads[MAX_GAMEPADS];
static unsigned count;
static SDL_JoystickID active_id;
static SDL_Gamepad *active_pad;
static unsigned pending_ui,pending_weapon;
static bool previous_game[CT_PAD_GAME_ACTIONS],previous_menu[CT_PAD_MENU_ACTIONS];
static bool trigger_left,trigger_right,previous_back_alias;
static bool initialized;
static bool gameplay_enabled,gameplay_armed;
/* Capture state is written by the SDL event thread and polled from the Android
   Java UI thread via JNI. Atomics make the mailbox race-free; generation rejects
   stale results from a previous dialog. */
static SDL_AtomicInt capture_active;
static SDL_AtomicInt capture_source;
static SDL_AtomicInt capture_generation;
static SDL_AtomicInt capture_armed;

void Controller_MapStick(float x,float y,float *move_x,float *move_y)
{
    if(move_x) { if(x>1.0f) x=1.0f;if(x< -1.0f) x= -1.0f;*move_x=x; }
    if(move_y) { if(y>1.0f) y=1.0f;if(y< -1.0f) y= -1.0f;*move_y=y; }
}
int Controller_MapTurn(float x,unsigned sensitivity,bool invert,float deadzone)
{
    if(x>1.0f) x=1.0f;
    if(x< -1.0f) x= -1.0f;
    if(!(deadzone>=0.0f && deadzone<1.0f)) deadzone=CONTROLLER_TURN_DEADZONE;
    float magnitude=fabsf(x);
    if(magnitude<=deadzone) return 0;
    /* Rescale the live range so a calibrated stick still reaches full rate. */
    x=(x<0.0f?-1.0f:1.0f)*(magnitude-deadzone)/(1.0f-deadzone);
    float rate=(float)(sensitivity? sensitivity:10)/10.0f;
    if(invert) rate= -rate;
    return (int)(x*rate*90.0f);
}
static void ClearPending(void)
{
    pending_ui=pending_weapon=0;
    CT_VirtualClear(1);
}
/* Sources use stable SDL semantic buttons, not device-specific raw indices. */
static bool SourceDown(unsigned source)
{
    if(!active_pad || !source) return false;
    if(source==CT_PAD_SOURCE_LEFT_TRIGGER) return trigger_left;
    if(source==CT_PAD_SOURCE_RIGHT_TRIGGER) return trigger_right;
    return source<=SDL_GAMEPAD_BUTTON_COUNT && SDL_GetGamepadButton(active_pad,(SDL_GamepadButton)(source-1));
}
static void SyncHistory(void)
{
    ct_gamepad_config cfg;CT_GamepadGet(&cfg);
    trigger_left=active_pad && SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)>8192;
    trigger_right=active_pad && SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8192;
    for(unsigned i=0;i<CT_PAD_GAME_ACTIONS;++i) previous_game[i]=SourceDown(cfg.game_binding[i]);
    for(unsigned i=0;i<CT_PAD_MENU_ACTIONS;++i) previous_menu[i]=SourceDown(cfg.menu_binding[i]);
    previous_back_alias=SourceDown(5);
}
void Controller_ClearTransientState(void)
{
    gameplay_armed=false;
    ClearPending();
    SyncHistory();
}
void Controller_SetGameplay(bool enabled)
{
    if(gameplay_enabled==enabled) return;
    gameplay_enabled=enabled;gameplay_armed=false;
    Controller_ClearTransientState();CT_VirtualClearEdges();
}
static void Refresh(void)
{
    SDL_Gamepad *old_pad=active_pad;
    SDL_JoystickID old_id=active_id;
    active_pad=NULL;active_id=0;
    for(unsigned i=0;i<count;++i)
        if(!active_pad || (unsigned)pads[i].id<(unsigned)active_id) {
            active_pad=pads[i].pad;active_id=pads[i].id;
        }
    if(!active_pad || old_pad!=active_pad || old_id!=active_id) {
        gameplay_armed=false;
        SDL_SetAtomicInt(&capture_source,0);
        SDL_SetAtomicInt(&capture_armed,0);
        Controller_ClearTransientState();
    }
    TouchOverlay_SetControllerCount(count);
    CT_GamepadSetConnected(count>0);
}
static void Add(SDL_JoystickID id)
{
    if(!id) return;
    for(unsigned i=0;i<count;++i) if(pads[i].id==id) return;
    if(count==MAX_GAMEPADS) return;
    SDL_Gamepad *pad=SDL_OpenGamepad(id);
    if(!pad) return;
    pads[count++]=(gamepad_slot){id,pad};
    Refresh();
}
static void Remove(SDL_JoystickID id)
{
    for(unsigned i=0;i<count;++i) if(pads[i].id==id) {
        SDL_CloseGamepad(pads[i].pad);
        for(unsigned j=i+1;j<count;++j) pads[j-1]=pads[j];
        --count;
        Refresh();
        return;
    }
}
void Controller_Init(void)
{
    if(initialized) return;
    if(!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return;
    initialized=true;count=0;active_pad=NULL;active_id=0;
    int total=0;
    SDL_JoystickID *ids=SDL_GetGamepads(&total);
    if(ids) {
        for(int i=0;i<total;++i) Add(ids[i]);
        SDL_free(ids);
    }
    Controller_ClearTransientState();
    TouchOverlay_SetControllerCount(count);
}
void Controller_Shutdown(void)
{
    if(!initialized) return;
    for(unsigned i=0;i<count;++i) SDL_CloseGamepad(pads[i].pad);
    memset(pads,0,sizeof(pads));count=0;active_pad=NULL;active_id=0;
    ClearPending();memset(previous_game,0,sizeof(previous_game));memset(previous_menu,0,sizeof(previous_menu));
    trigger_left=trigger_right=false;
    TouchOverlay_SetControllerCount(0);CT_GamepadSetConnected(false);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    initialized=false;
    gameplay_enabled=false;gameplay_armed=false;
}
int Controller_GamepadButtonSource(unsigned button)
{ return button<SDL_GAMEPAD_BUTTON_COUNT?(int)button+1:0; }
static bool CaptureNeutral(SDL_Gamepad *pad)
{
    if(!pad) return false;
    for(int button=0;button<SDL_GAMEPAD_BUTTON_COUNT;++button)
        if(SDL_GetGamepadButton(pad,(SDL_GamepadButton)button)) return false;
    for(int axis=SDL_GAMEPAD_AXIS_LEFT_TRIGGER;axis<=SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;++axis)
        if(SDL_GetGamepadAxis(pad,(SDL_GamepadAxis)axis)>8192) return false;
    return true;
}
void Controller_CaptureStart(void)
{
    SDL_SetAtomicInt(&capture_source,0);
    SDL_SetAtomicInt(&capture_armed,0);
    SDL_AddAtomicInt(&capture_generation,1);
    SDL_SetAtomicInt(&capture_active,1);
}
void Controller_CaptureStop(void)
{
    SDL_SetAtomicInt(&capture_active,0);
    SDL_SetAtomicInt(&capture_armed,0);
    SDL_SetAtomicInt(&capture_source,0);
}
int Controller_CaptureSource(void)
{
    if(!SDL_GetAtomicInt(&capture_active)) return 0;
    return SDL_GetAtomicInt(&capture_source);
}
void Controller_HandleEvent(const void *opaque)
{
    const SDL_Event *event=(const SDL_Event *)opaque;
    if(!event || !initialized) return;
    if(event->type==SDL_EVENT_GAMEPAD_ADDED) Add(event->gdevice.which);
    else if(event->type==SDL_EVENT_GAMEPAD_REMOVED) Remove(event->gdevice.which);
    if(!SDL_GetAtomicInt(&capture_active)) return;
    if(!active_pad || event->gdevice.which!=active_id) return;
    if(!SDL_GetAtomicInt(&capture_armed)) {
        if(CaptureNeutral(active_pad)) {
            SDL_SetAtomicInt(&capture_armed,1);
        } else {
            /* Ignore inputs held across capture start. Arm on a clean press if
               the pad is otherwise neutral, or wait for full neutral. */
            bool only_this=false;
            if(event->type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                only_this=true;
                for(int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;++b)
                    if(b!=(int)event->gbutton.button && SDL_GetGamepadButton(active_pad,(SDL_GamepadButton)b)) only_this=false;
                for(int a=SDL_GAMEPAD_AXIS_LEFT_TRIGGER;a<=SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;++a)
                    if(SDL_GetGamepadAxis(active_pad,(SDL_GamepadAxis)a)>8192) only_this=false;
            } else if(event->type==SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                      (event->gaxis.axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
                       event->gaxis.axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) &&
                      event->gaxis.value>8192) {
                only_this=true;
                for(int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;++b)
                    if(SDL_GetGamepadButton(active_pad,(SDL_GamepadButton)b)) only_this=false;
                int other=event->gaxis.axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER?SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
                if(SDL_GetGamepadAxis(active_pad,(SDL_GamepadAxis)other)>8192) only_this=false;
            }
            if(!only_this) return;
            SDL_SetAtomicInt(&capture_armed,1);
        }
    }
    if(SDL_GetAtomicInt(&capture_source)) return;
    if(event->type==SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        /* SDL semantic buttons are contiguous; trigger pseudo-sources occupy
           the two ids after the last button so Java and C share one table. */
        int source=Controller_GamepadButtonSource((unsigned)event->gbutton.button);
        if(source) SDL_SetAtomicInt(&capture_source,source);
    } else if(event->type==SDL_EVENT_GAMEPAD_AXIS_MOTION &&
              event->gaxis.axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER &&
              event->gaxis.value>8192) SDL_SetAtomicInt(&capture_source,CT_PAD_SOURCE_LEFT_TRIGGER);
    else if(event->type==SDL_EVENT_GAMEPAD_AXIS_MOTION &&
            event->gaxis.axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER &&
            event->gaxis.value>8192) SDL_SetAtomicInt(&capture_source,CT_PAD_SOURCE_RIGHT_TRIGGER);
}
unsigned Controller_Count(void) { return count; }
unsigned Controller_ConsumeUI(unsigned *weapon)
{
    unsigned result=pending_ui;
    pending_ui=0;
    if(weapon) *weapon=pending_weapon;
    pending_weapon=0;
    return result;
}
static void EdgeAction(unsigned source,bool *previous,unsigned flag,bool allowed)
{
    bool down=SourceDown(source);
    if(allowed && down && !*previous) pending_ui|=flag;
    *previous=down;
}
void Controller_Pump(void)
{
    if(!initialized || !active_pad) return;
    if(SDL_GetAtomicInt(&capture_active)) {
        CT_VirtualClear(1);
        if(!SDL_GetAtomicInt(&capture_armed) && CaptureNeutral(active_pad))
            SDL_SetAtomicInt(&capture_armed,1);
        return;
    }
    ct_gamepad_config cfg;
    CT_GamepadGet(&cfg);
    ct_virtual_state state;
    memset(&state,0,sizeof(state));
    if(gameplay_enabled && !gameplay_armed) {
        bool neutral=true;
        for(int axis=SDL_GAMEPAD_AXIS_LEFTX;axis<=SDL_GAMEPAD_AXIS_RIGHTY;++axis)
            if(abs((int)SDL_GetGamepadAxis(active_pad,(SDL_GamepadAxis)axis))>6000) neutral=false;
        for(int axis=SDL_GAMEPAD_AXIS_LEFT_TRIGGER;axis<=SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;++axis)
            if(SDL_GetGamepadAxis(active_pad,(SDL_GamepadAxis)axis)>8192) neutral=false;
        for(int button=0;button<SDL_GAMEPAD_BUTTON_COUNT;++button)
            if(SDL_GetGamepadButton(active_pad,(SDL_GamepadButton)button)) neutral=false;
        if(neutral) gameplay_armed=true;
    }
    state.deadzone=(float)cfg.deadzone/100.0f;
    if(state.deadzone==0.0f) state.deadzone=0.000001f;
    if(!(state.deadzone>0.0f && state.deadzone<0.95f)) state.deadzone=CT_VDEADZONE;
    /* Forward/back always stays on the left stick. The swap exchanges only
       the strafe and turn axes, so the player can choose left-turn/right-strafe
       (matching the default touch layout) without losing left-stick movement. */
    float lx=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFTX)/32767.0f;
    float ly=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFTY)/32767.0f;
    float rx=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHTX)/32767.0f;
    float strafe_axis=cfg.swap_sticks?rx:lx;
    float turn_axis=cfg.swap_sticks?lx:rx;
    Controller_MapStick(strafe_axis*(float)cfg.move_sensitivity/100.f,
                        -ly*(float)cfg.move_sensitivity/100.f,&state.move_x,&state.move_y);
    float left_trigger=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)/32767.0f;
    float right_trigger=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)/32767.0f;
    if(trigger_left ? left_trigger<=(float)cfg.trigger_release/100.f : left_trigger>(float)cfg.trigger_press/100.f) trigger_left=!trigger_left;
    if(trigger_right ? right_trigger<=(float)cfg.trigger_release/100.f : right_trigger>(float)cfg.trigger_press/100.f) trigger_right=!trigger_right;
    static const unsigned bits[]={CT_VFORWARD,CT_VBACK,CT_VSTRAFE_LEFT,CT_VSTRAFE_RIGHT,CT_VFIRE,CT_VUSE,CT_VRUN};
    for(unsigned i=0;i<sizeof(bits)/sizeof(bits[0]);++i)
        if(SourceDown(cfg.game_binding[i])) state.buttons|=bits[i];
    unsigned turn_sensitivity=cfg.sensitivity/10U;
    if(!turn_sensitivity) turn_sensitivity=1U;
    state.turn=Controller_MapTurn(turn_axis,turn_sensitivity,cfg.invert,
                                   (float)(cfg.swap_sticks?cfg.deadzone:cfg.right_deadzone)/100.0f);
    if(gameplay_enabled && gameplay_armed) CT_VirtualSet(1,&state);
    else CT_VirtualClear(1);
    for(unsigned i=0;i<7;++i) previous_game[i]=SourceDown(cfg.game_binding[i]);
    EdgeAction(cfg.game_binding[CT_PAD_WEAPON_PREV],&previous_game[CT_PAD_WEAPON_PREV],W3R_UI_WEAPON_PREV,gameplay_enabled && gameplay_armed);
    EdgeAction(cfg.game_binding[CT_PAD_WEAPON_NEXT],&previous_game[CT_PAD_WEAPON_NEXT],W3R_UI_WEAPON_NEXT,gameplay_enabled && gameplay_armed);
    EdgeAction(cfg.game_binding[CT_PAD_OPEN_MENU],&previous_game[CT_PAD_OPEN_MENU],W3R_UI_MENU,gameplay_enabled && gameplay_armed);
    /* Preserve the legacy Select/Back shortcut unless the user assigns it. */
    bool back_assigned=false;
    for(unsigned i=0;i<CT_PAD_GAME_ACTIONS;++i) if(cfg.game_binding[i]==5) back_assigned=true;
    EdgeAction(5,&previous_back_alias,W3R_UI_MENU,gameplay_enabled && gameplay_armed && !back_assigned && cfg.game_binding[CT_PAD_OPEN_MENU]==7);
    static const unsigned menu_flags[]={W3R_UI_UP,W3R_UI_DOWN,W3R_UI_LEFT,W3R_UI_RIGHT,W3R_UI_CONFIRM,W3R_UI_BACK,W3R_UI_MENU};
    for(unsigned i=0;i<CT_PAD_MENU_ACTIONS;++i)
        EdgeAction(cfg.menu_binding[i],&previous_menu[i],menu_flags[i],!gameplay_enabled);

}
