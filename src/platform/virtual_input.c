/* SPDX-License-Identifier: GPL-2.0-only */
/* Touch and gamepad pulses are translated into the same set-1 key edges and
   CT actions that the original menu and gameplay loops already consume. */
#include "virtual_input.h"
#include "touch_overlay.h"
#include "controller_input.h"
#include "controller_ui.h"
#ifdef __ANDROID__
#include "android_controller_config.h"
#endif
#include "touch_tracker.h"
#include "ui_events.h"
#include "engine/ID_IN.h"
#include "engine/WL_CONTROLS.h"
#include "engine/WL_MENU.h"
#include "engine/WL_UI_PRESENT.h"
#include "engine/WL_WORKSHOP.h"
#include <string.h>

static void Pulse(unsigned scan)
{
    IN_MenuKeyEvent(scan,true);
    IN_MenuKeyEvent(scan,false);
}
static bool Gameplay(ui_state state) { return state==UI_GAME; }
static bool Confirmation(ui_state state)
{
    return state==UI_CONFIRM || state==UI_QUICK ||
           (state==UI_SAVE && SaveMenuConfirmingOverwrite());
}
static void Confirm(ui_state state)
{
    /* A confirmation consumes Y/N. Emitting Enter as well leaves a stale key
       for the next screen; gameplay has no keyboard confirm row. Attract and
       message pages advance on any key, so Enter is their virtual confirm. */
    if(Confirmation(state)) Pulse(sc_Y);
    else if(state==UI_DEMO) Pulse(sc_Enter);
    else if(!Gameplay(state)) Pulse(sc_Enter);
}
static void Back(ui_state state)
{
    if(Confirmation(state)) Pulse(sc_N);
    else if(Gameplay(state)) CT_VirtualAction(CT_MENU);
    else if(state==UI_DEMO) Pulse(sc_Enter); /* skip the attract sequence */
    else Pulse(sc_Escape);
}
static void Weapon(unsigned index)
{
    static const ct_action actions[4]={CT_WEAPON1,CT_WEAPON2,CT_WEAPON3,CT_WEAPON4};
    if(index && index<=4) CT_VirtualAction(actions[index-1]);
}
void VirtualInput_DispatchUI(ui_state state,unsigned ui,unsigned weapon)
{
    bool workshop=state==UI_GAME && WL_WorkshopEnabled();
    if(workshop) {
        if(ui&W3R_UI_BACK) WL_WorkshopPickerToggle();
        if(!WL_WorkshopPickerOpen() && (ui&(W3R_UI_WEAPON_PREV|W3R_UI_WEAPON_NEXT)))
            WL_WorkshopCycle((ui&W3R_UI_WEAPON_NEXT)?1:-1);
        ui&=~(unsigned)(W3R_UI_BACK|W3R_UI_WEAPON_PREV|W3R_UI_WEAPON_NEXT|W3R_UI_WEAPON);
    }
    /* Menu and title-screen touches must never reach gameplay weapon rules. */
    if(state==UI_GAME && (ui&(W3R_UI_WEAPON_PREV|W3R_UI_WEAPON_NEXT)))
        CT_VirtualWeaponCycle((ui&W3R_UI_WEAPON_NEXT)?1:-1);
    if(state==UI_GAME && (ui&W3R_UI_WEAPON)) Weapon(weapon);
    /* One menu action: gameplay uses CT_MENU, menus use Escape. Emitting both
       left an Escape pending that could immediately close the opened menu. */
    if(ui&W3R_UI_MENU) {
        if(Gameplay(state)) CT_VirtualAction(CT_MENU);
        else Pulse(sc_Escape);
    }
    if(ui&W3R_UI_BACK) Back(state);
    if(ui&W3R_UI_CONFIRM) Confirm(state);
    if(!Gameplay(state)) {
        if(ui&W3R_UI_UP) Pulse(sc_UpArrow);
        if(ui&W3R_UI_DOWN) Pulse(sc_DownArrow);
        if(ui&W3R_UI_LEFT) Pulse(sc_LeftArrow);
        if(ui&W3R_UI_RIGHT) Pulse(sc_RightArrow);
    }
}
void VirtualInput_Pump(void)
{
#ifdef __ANDROID__
    if(DemoLoopTextInput()) {
        Controller_SetGameplay(false);
        CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
        (void)TouchOverlay_ConsumeUI(NULL);Controller_Pump();
        (void)Controller_ConsumeUI(NULL);
        return;
    }
    if(AndroidControllerConfig_Active()) {
        Controller_SetGameplay(false);
        CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
        (void)TouchOverlay_ConsumeUI(NULL);Controller_Pump();
        (void)Controller_ConsumeUI(NULL);
        return;
    }
#endif
    /* The native controller setup panel is a modal platform surface. Gameplay
       and menu input stay inert; gamepad UI pulses navigate the panel. */
    if(ControllerUI_Active()) {
        Controller_SetGameplay(false);
        CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
        (void)TouchOverlay_ConsumeUI(NULL);
        Controller_Pump();
        unsigned weapon=0;
        ControllerUI_UI(Controller_ConsumeUI(&weapon));
        return;
    }
    Controller_SetGameplay(!TouchOverlay_EditMode() && DemoLoopState()==UI_GAME);
    TouchOverlay_Pump();
    /* Editing pauses gameplay and menu activation, including the gamepad:
       otherwise a held pad could fire or move while the layout is being set. */
    if(TouchOverlay_EditMode()) {
        Controller_SetGameplay(false);
        CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
        (void)TouchOverlay_ConsumeUI(NULL);
        (void)Controller_ConsumeUI(NULL);
        return;
    }
    Controller_Pump();
    unsigned touch_weapon=0,pad_weapon=0;
    unsigned ui=TouchOverlay_ConsumeUI(&touch_weapon)|Controller_ConsumeUI(&pad_weapon);
    VirtualInput_DispatchUI(DemoLoopState(),ui,touch_weapon?touch_weapon:pad_weapon);
}
void VirtualInput_DispatchTap(ui_state state,int x,int y)
{
    /* Original menus and the confirmation prompt keep their pixels. Touch
       taps select an active main-menu row; other menu rows use the original
       navigation edges, with centre = confirm and far-left = back. */
    if(Confirmation(state)) { if(x<160) Back(state);else Confirm(state);return; }
    /* The main menu's row cells are the only selectable targets. A miss must
       not fall through to the generic navigation bands: an outside tap would
       otherwise act on arbitrary menu content. */
    if(state==UI_MENU) { if(WL_MenuSelectRow(x,y)) Confirm(state);return; }
    if(Gameplay(state)) { (void)WL_WorkshopLegacyTap(x,y);return; }
    if(state==UI_DONE) return;
    if(!WL_MenuContentContains((int)state,x,y)) return;
    if(x<48) Back(state);
    else if(y<40) Pulse(sc_UpArrow);
    else if(y>160) Pulse(sc_DownArrow);
    else if(x<96) Pulse(sc_LeftArrow);
    else if(x>224) Pulse(sc_RightArrow);
    else Confirm(state);
}
void VirtualInput_HandleTap(int x,int y)
{
    VirtualInput_DispatchTap(DemoLoopState(),x,y);
}
void VirtualInput_DispatchTapDesign(ui_state state,int x,int y)
{
    if(Confirmation(state)) { if(x<W3R_UI_DESIGN_W/2) Back(state);else Confirm(state);return; }
    if(state==UI_MENU) {
        if(WL_MenuSelectRowDesign(x,y)) Confirm(state);
        return;
    }
    if(Gameplay(state)) { (void)WL_UiWorkshopTap(x,y);return; }
    if(state==UI_DONE) return;
    int legacy_x=0,legacy_y=0;
    if(!WL_MenuDesignToLegacy((int)state,x,y,&legacy_x,&legacy_y)) return;
    /* The shared navigation bands operate in the panel's legacy coordinates. */
    if(legacy_x<48) Back(state);
    else if(legacy_y<40) Pulse(sc_UpArrow);
    else if(legacy_y>160) Pulse(sc_DownArrow);
    else if(legacy_x<96) Pulse(sc_LeftArrow);
    else if(legacy_x>224) Pulse(sc_RightArrow);
    else Confirm(state);
}
void VirtualInput_HandleDesignTap(int x,int y)
{
    VirtualInput_DispatchTapDesign(DemoLoopState(),x,y);
}
void VirtualInput_Clear(void)
{
    /* A focus/surface transition while editing abandons the in-progress drag
       and restores the snapshot. The menu page observes the state change and
       returns to the regular touch settings page. */
    TouchOverlay_CancelEdit();
    (void)TouchOverlay_ConsumeUI(NULL);
    (void)Controller_ConsumeUI(NULL);
    TouchOverlay_ClearAll();
    TouchTracker_Reset();
    Controller_ClearTransientState();
    CT_VirtualClear(0);CT_VirtualClear(1);CT_VirtualClearEdges();
}
void VirtualInput_Shutdown(void)
{
    VirtualInput_Clear();
    Controller_Shutdown();
}
