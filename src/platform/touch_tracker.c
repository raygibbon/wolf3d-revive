/* SPDX-License-Identifier: GPL-2.0-only */
#include "touch_tracker.h"
#include <string.h>

static SDL_FingerID fingers[TOUCH_TRACKER_MAX];
static unsigned count;
static uint64_t last_touch_ns;

static unsigned Find(SDL_FingerID finger)
{
    for(unsigned i=0;i<count;++i) if(fingers[i]==finger) return i;
    return count;
}

void TouchTracker_Reset(void)
{
    memset(fingers,0,sizeof(fingers));count=0;last_touch_ns=0;
}
void TouchTracker_Down(SDL_FingerID finger,uint64_t now_ns)
{
    if(Find(finger)<count) { last_touch_ns=now_ns;return; }
    if(count>=TOUCH_TRACKER_MAX) return; /* bounded; never leaks a phantom touch */
    fingers[count++]=finger;last_touch_ns=now_ns;
}
void TouchTracker_Move(SDL_FingerID finger,uint64_t now_ns)
{
    if(Find(finger)<count) last_touch_ns=now_ns;
}
void TouchTracker_Up(SDL_FingerID finger,uint64_t now_ns)
{
    unsigned index=Find(finger);
    if(index>=count) return;
    for(unsigned i=index+1;i<count;++i) fingers[i-1]=fingers[i];
    --fingers[count-1];--count;
    if(!count) last_touch_ns=now_ns;
}
unsigned TouchTracker_Count(void) { return count; }
bool TouchTracker_Suppressed(uint64_t now_ns)
{
    if(count) return true;
    return last_touch_ns && now_ns-last_touch_ns<TOUCH_TRACKER_SETTLE_NS;
}
