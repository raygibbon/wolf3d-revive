/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SDL_AUDIO_BACKEND_H
#define SDL_AUDIO_BACKEND_H
#include <stdbool.h>
bool Audio_Startup(void);
void Audio_Pump(void);
void Audio_Shutdown(void);
bool Audio_Active(void);
void Audio_SetPaused(bool paused); /* Android lifecycle: no audio while backgrounded. */
const char *Audio_Error(void);
#ifdef WOLF3D_DISPLAY_TEST
int Audio_TestQueuedBytes(void);
void Audio_TestQueueMS(unsigned ms);
unsigned Audio_TestTargetMS(void);
#endif
#endif
