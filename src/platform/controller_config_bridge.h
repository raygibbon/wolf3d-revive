/* SPDX-License-Identifier: GPL-2.0-only */
/* Transaction boundary shared by a platform configuration interface and the
   existing engine settings. Call only on the SDL/game thread. */
#ifndef W3R_CONTROLLER_CONFIG_BRIDGE_H
#define W3R_CONTROLLER_CONFIG_BRIDGE_H
#include "engine/WL_CONTROLS.h"
#include <stddef.h>

/* opacity, size, scale, per-control entries, aim scheme, strafe dead zone,
   strafe sensitivity, swap sticks. The older layout prefix keeps its offsets. */
enum { CONTROLLER_CONFIG_LAYOUT_VALUES=7+TOUCH_LAYOUT_COUNT*5 };
enum { CONTROLLER_CONFIG_PAD_VALUES=10+CT_PAD_GAME_ACTIONS+CT_PAD_MENU_ACTIONS };
void ControllerConfig_EncodePad(const ct_gamepad_config *config,int *values);
bool ControllerConfig_DecodePad(ct_gamepad_config *config,const int *values,size_t count);
void ControllerConfig_EncodeLayout(const touch_config *config,int *values);
bool ControllerConfig_DecodeLayout(touch_config *config,const int *values,size_t count);

typedef struct {
    touch_config gameplay;
    touch_config menu;
    ct_gamepad_config gamepad;
    int profile_index;
    char profile_name[CT_CONTROLLER_PROFILE_NAME];
    bool active;
} controller_config_session;

void ControllerConfig_Begin(controller_config_session *session);
bool ControllerConfig_Commit(controller_config_session *session);
void ControllerConfig_Cancel(controller_config_session *session);
#endif
