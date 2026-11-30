/* SPDX-License-Identifier: GPL-2.0-only */
/* Touch and gamepad pulses are translated into the same set-1 key edges and
   CT actions that the original menu and gameplay loops already consume. */
#include "virtual_input.h"
#include "touch_overlay.h"
#include "controller_input.h"
#include "ui_events.h"
#include "engine/ID_IN.h"
#include "engine/WL_CONTROLS.h"
#include "engine/WL_MENU.h"
#include <string.h>

static void Pulse(unsigned scan)
{
    IN_MenuKeyEvent(scan,true);
    IN_MenuKeyEvent(scan,false);
}
static void Confirm(void) { Pulse(sc_Enter);Pulse(sc_Y); }
static void Back(void) { Pulse(sc_Escape);Pulse(sc_N); }
static void Weapon(unsigned index)
{
    static const ct_action actions[4]={CT_WEAPON1,CT_WEAPON2,CT_WEAPON3,CT_WEAPON4};
    if(index && index<=4) CT_VirtualAction(actions[index-1]);
}
static void Dispatch(unsigned ui,unsigned weapon)
{
    if(ui&W3R_UI_WEAPON) Weapon(weapon);
    if(ui&W3R_UI_MENU) { CT_VirtualAction(CT_MENU);Pulse(sc_Escape); }
    if(ui&W3R_UI_BACK) Back();
    if(ui&W3R_UI_CONFIRM) Confirm();
    if(ui&W3R_UI_UP) Pulse(sc_UpArrow);
    if(ui&W3R_UI_DOWN) Pulse(sc_DownArrow);
    if(ui&W3R_UI_LEFT) Pulse(sc_LeftArrow);
    if(ui&W3R_UI_RIGHT) Pulse(sc_RightArrow);
}
void VirtualInput_Pump(void)
{
    TouchOverlay_Pump();
    Controller_Pump();
    unsigned touch_weapon=0,pad_weapon=0;
    unsigned ui=TouchOverlay_ConsumeUI(&touch_weapon)|Controller_ConsumeUI(&pad_weapon);
    Dispatch(ui,touch_weapon?touch_weapon:pad_weapon);
}
void VirtualInput_HandleTap(int x,int y)
{
    if(WL_MenuSelectRow(x,y)) Confirm();
}
void VirtualInput_Clear(void)
{
    (void)TouchOverlay_ConsumeUI(NULL);
    (void)Controller_ConsumeUI(NULL);
    TouchOverlay_ClearAll();
    CT_VirtualClear(0);CT_VirtualClear(1);
}
void VirtualInput_Shutdown(void)
{
    VirtualInput_Clear();
    Controller_Shutdown();
}
