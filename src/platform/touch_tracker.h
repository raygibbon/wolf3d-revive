/* SPDX-License-Identifier: GPL-2.0-only */
/* Physical touch liveness, independent of touch-overlay control ownership.
   This keeps synthetic-mouse suppression from depending on UI slot state. */
#ifndef W3R_TOUCH_TRACKER_H
#define W3R_TOUCH_TRACKER_H
#include <stdbool.h>
#include <stdint.h>
#include <SDL3/SDL_touch.h>

#define TOUCH_TRACKER_MAX 16
/* Settling window after the last physical touch, for SDL synthetic mice. */
#define TOUCH_TRACKER_SETTLE_NS UINT64_C(300000000)

void TouchTracker_Reset(void);
/* All calls are idempotent for a given finger id. `now_ns` is SDL wall time. */
void TouchTracker_Down(SDL_FingerID finger,uint64_t now_ns);
void TouchTracker_Move(SDL_FingerID finger,uint64_t now_ns);
void TouchTracker_Up(SDL_FingerID finger,uint64_t now_ns);
unsigned TouchTracker_Count(void);
bool TouchTracker_Suppressed(uint64_t now_ns);
#endif
