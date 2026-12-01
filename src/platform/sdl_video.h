/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef SDL_VIDEO_H
#define SDL_VIDEO_H
#include <stdbool.h>
#include <stdint.h>
#include "display_settings.h"
#include "engine/game_context.h"

bool VL_Startup(void);
bool VL_StartupWithContext(const game_context_t *ctx);
bool VL_DisplayGet(display_settings *settings);
bool VL_DisplayPreferences(display_settings *settings); /* Pending accepted intent for persistence. */
bool VL_DisplaySet(const display_settings *settings);
#ifdef WOLF3D_DISPLAY_TEST
/* One-shot fault injection, compiled only into the display test executable. */
uint64_t VL_TestSceneUploads(void);
void VL_TestDesktopSize(unsigned width,unsigned height);
uint64_t VL_TestSurfaceCreations(void);
struct SDL_Texture *VL_TestSceneTexture(void);
void VL_TestDisplayFailure(unsigned operation); /* 1 fullscreen, 2 scaling, 3 size, 4 denied request, 5 allocation, 6 texture, 7 VSync, 8 filter */
void VL_TestExpireDisplayRequest(void);
/* Game presentation cache after the independent overlay composition pass. */
void VL_TestAppliedPresentation(int *width,int *height,int *mode);
void VL_TestUICanvasEnabled(bool enabled);
uint64_t VL_TestUICanvasUploads(void);
/* Exercise the production touch-normalised menu tap path on the host. The
   Android finger path and this hook call the same conversion function. */
void VL_TestMenuTap(float normalized_x, float normalized_y);
#endif
#if defined(WOLF3D_DISPLAY_TEST) && defined(WOLF3D_TOUCH_COMPOSITION_TEST)
/* Capture the game frame with the independent touch overlay pass applied. */
bool VL_TestCaptureComposed(const char *path);
#endif
uint64_t VL_GetTicks70(void);
/* Android lifecycle: true between background and foreground events. */
bool VL_IsSuspended(void);
/* Timing reference changed; the main loop must restart its 70 Hz schedule. */
bool VL_ConsumeTimingReset(void);
/* Pause-aware wall time in nanoseconds, shared with the simulation scheduler. */
uint64_t VL_GetTicksNS(void);
double VL_MonitorRefreshRate(void); /* Current output Hz, bounded, 60 Hz fallback. */
bool VL_VSyncPaced(double refresh); /* Last present actually blocked for VSync. */
#ifdef WOLF3D_DISPLAY_TEST
double VL_TestRefreshRate(float current,float desktop);
#endif
void VL_Sleep(unsigned ms);
uint64_t VL_TextureUploads(void);
void VL_Shutdown(void);
bool VW_UpdateScreen(void);
bool VL_PollQuit(void);
/* Diagnostic capture of the rendered viewport; game artwork stays local. */
bool VL_Screenshot(void);
bool VL_ScreenshotWithContext(const game_context_t *ctx);
bool VL_Capture(const char *path);
const char *VL_Error(void);
#endif
