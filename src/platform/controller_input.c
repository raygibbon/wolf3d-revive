/* SPDX-License-Identifier: GPL-2.0-only */
/* SDL3 gamepad adapter. One deterministic active controller feeds gameplay. */
#include "controller_input.h"
#include "touch_overlay.h"
#include "engine/WL_CONTROLS.h"
#include <SDL3/SDL.h>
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
static bool previous_button[SDL_GAMEPAD_BUTTON_COUNT];
static bool initialized;
static bool gameplay_enabled,gameplay_armed;

void Controller_MapStick(float x,float y,float *move_x,float *move_y)
{
    if(move_x) { if(x>1.0f) x=1.0f;if(x< -1.0f) x= -1.0f;*move_x=x; }
    if(move_y) { if(y>1.0f) y=1.0f;if(y< -1.0f) y= -1.0f;*move_y=y; }
}
int Controller_MapTurn(float x,unsigned sensitivity,bool invert,float deadzone)
{
    if(x>1.0f) x=1.0f;
    if(x< -1.0f) x= -1.0f;
    if(!(deadzone>0.0f && deadzone<1.0f)) deadzone=CONTROLLER_TURN_DEADZONE;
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
static void SyncHistory(void)
{
    if(active_pad)
        for(unsigned i=0;i<SDL_GAMEPAD_BUTTON_COUNT;++i)
            previous_button[i]=SDL_GetGamepadButton(active_pad,(SDL_GamepadButton)i);
    else
        memset(previous_button,0,sizeof(previous_button));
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
        gameplay_armed=false;Controller_ClearTransientState();
    }
    TouchOverlay_SetControllerCount(count);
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
    ClearPending();memset(previous_button,0,sizeof(previous_button));
    TouchOverlay_SetControllerCount(0);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    initialized=false;
    gameplay_enabled=false;gameplay_armed=false;
}
void Controller_HandleEvent(const void *opaque)
{
    const SDL_Event *event=(const SDL_Event *)opaque;
    if(!event || !initialized) return;
    if(event->type==SDL_EVENT_GAMEPAD_ADDED) Add(event->gdevice.which);
    else if(event->type==SDL_EVENT_GAMEPAD_REMOVED) Remove(event->gdevice.which);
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
static void Edge(SDL_GamepadButton button,unsigned flag)
{
    bool down=SDL_GetGamepadButton(active_pad,button);
    if(down && !previous_button[button]) pending_ui|=flag;
    previous_button[button]=down;
}
void Controller_Pump(void)
{
    if(!initialized || !active_pad) return;
    ct_gamepad_config cfg;
    CT_GamepadGet(&cfg);
    ct_virtual_state state;
    memset(&state,0,sizeof(state));
    if(gameplay_enabled && !gameplay_armed) {
        bool neutral=true;
        for(int axis=SDL_GAMEPAD_AXIS_LEFTX;axis<=SDL_GAMEPAD_AXIS_RIGHTY;++axis)
            if(abs((int)SDL_GetGamepadAxis(active_pad,(SDL_GamepadAxis)axis))>6000) neutral=false;
        if(SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>8192 ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_SOUTH) ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_LEFT_STICK) ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_UP) ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_DOWN) ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_LEFT) ||
           SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) neutral=false;
        if(neutral) gameplay_armed=true;
    }
    state.deadzone=(float)cfg.deadzone/100.0f;
    if(!(state.deadzone>0.0f && state.deadzone<0.95f)) state.deadzone=CT_VDEADZONE;
    float lx=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFTX)/32767.0f;
    float ly=(float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_LEFTY)/32767.0f;
    Controller_MapStick(lx,-ly,&state.move_x,&state.move_y);
    /* D-pad directions are digital buttons; only the stick axes are analogue.
       Keeping them separate prevents a d-pad from being scaled by dead zone. */
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_UP)) state.buttons|=CT_VFORWARD;
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_DOWN)) state.buttons|=CT_VBACK;
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_LEFT)) state.buttons|=CT_VSTRAFE_LEFT;
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) state.buttons|=CT_VSTRAFE_RIGHT;
    unsigned turn_sensitivity=cfg.sensitivity/10U;
    if(!turn_sensitivity) turn_sensitivity=1U;
    state.turn=Controller_MapTurn((float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHTX)/32767.0f,
                                   turn_sensitivity,cfg.invert,
                                   (float)cfg.deadzone/100.0f);
    if((float)SDL_GetGamepadAxis(active_pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)/32767.0f>0.25f) state.buttons|=CT_VFIRE;
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_SOUTH)) state.buttons|=CT_VUSE;
    if(SDL_GetGamepadButton(active_pad,SDL_GAMEPAD_BUTTON_LEFT_STICK)) state.buttons|=CT_VRUN;
    if(gameplay_enabled && gameplay_armed) CT_VirtualSet(1,&state);
    else CT_VirtualClear(1);
    Edge(SDL_GAMEPAD_BUTTON_DPAD_UP,W3R_UI_UP);
    Edge(SDL_GAMEPAD_BUTTON_DPAD_DOWN,W3R_UI_DOWN);
    Edge(SDL_GAMEPAD_BUTTON_DPAD_LEFT,W3R_UI_LEFT);
    Edge(SDL_GAMEPAD_BUTTON_DPAD_RIGHT,W3R_UI_RIGHT);
    Edge(SDL_GAMEPAD_BUTTON_SOUTH,W3R_UI_CONFIRM);
    Edge(SDL_GAMEPAD_BUTTON_EAST,W3R_UI_BACK);
    Edge(SDL_GAMEPAD_BUTTON_START,W3R_UI_MENU);
    Edge(SDL_GAMEPAD_BUTTON_BACK,W3R_UI_MENU);
    /* Shoulders cycle owned weapons through gameplay rules, not fixed slots. */
    Edge(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,W3R_UI_WEAPON_PREV);
    Edge(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,W3R_UI_WEAPON_NEXT);
}
