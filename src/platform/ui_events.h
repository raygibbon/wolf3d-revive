/* SPDX-License-Identifier: GPL-2.0-only */
/* Shared, engine-independent UI pulses produced by touch and gamepad devices. */
#ifndef W3R_UI_EVENTS_H
#define W3R_UI_EVENTS_H
enum {
    W3R_UI_MENU    = 1u << 0,
    W3R_UI_BACK    = 1u << 1,
    W3R_UI_CONFIRM = 1u << 2,
    W3R_UI_UP      = 1u << 3,
    W3R_UI_DOWN    = 1u << 4,
    W3R_UI_LEFT    = 1u << 5,
    W3R_UI_RIGHT   = 1u << 6,
    W3R_UI_WEAPON  = 1u << 7,
    W3R_UI_WEAPON_PREV = 1u << 8,
    W3R_UI_WEAPON_NEXT = 1u << 9
};
#endif
