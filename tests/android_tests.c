/* SPDX-License-Identifier: GPL-2.0-only */
/* A12 headless contracts for the Android port. No device, emulator or owned
   WL6 data is needed: virtual input, overlay policy, lifecycle, SAF storage
   and the presentation boundary are exercised through their native APIs. */
#include "platform/android_data.h"
#include "platform/controller_input.h"
#include "platform/touch_overlay.h"
#include "platform/ui_events.h"
#include "platform/virtual_input.h"
#include "platform/sdl_video.h"
#include "engine/ID_VL.h"
#include "engine/ID_IN.h"
#include "engine/WL_CONTROLS.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s (%s)\n",__LINE__,#x,SDL_GetError());exit(1); } } while(0)

static uint32_t Hash(const void *p,size_t n)
{
    const unsigned char *bytes=p;uint32_t h=2166136261U;
    while(n--) h=(h^*bytes++)*16777619U;
    return h;
}

static void Virtual(void)
{
    CT_Clear();
    CHECK(!CT_Down(CT_FORWARD) && !CT_Down(CT_BACK) &&
          !CT_Down(CT_STRAFE_LEFT) && !CT_Down(CT_STRAFE_RIGHT) && !CT_Down(CT_FIRE));
    ct_virtual_state state;memset(&state,0,sizeof(state));
    state.deadzone=0.3f;state.move_y=1.0f;
    CT_VirtualSet(0,&state);
    CHECK(CT_Down(CT_FORWARD) && !CT_Down(CT_BACK));
    CT_VirtualClear(0);CHECK(!CT_Down(CT_FORWARD));
    state.move_y= -1.0f;state.move_x=1.0f;state.buttons=CT_VFIRE|CT_VUSE|CT_VRUN;
    CT_VirtualSet(1,&state);
    CHECK(CT_Down(CT_BACK) && CT_Down(CT_STRAFE_RIGHT) &&
          CT_Down(CT_FIRE) && CT_Down(CT_USE) && CT_Down(CT_RUN));
    state.move_y=1.0f;state.move_x=0.0f;state.buttons=0;
    CT_VirtualSet(0,&state);
    CHECK(CT_Down(CT_FORWARD) && CT_Down(CT_BACK)); /* independent sources */
    CT_VirtualClear(0);CT_VirtualClear(1);CT_Clear();
    /* A zero deadzone means an inactive source even with a non-zero axis. */
    memset(&state,0,sizeof(state));state.move_y=1.0f;
    CT_VirtualSet(0,&state);CHECK(!CT_Down(CT_FORWARD));CT_VirtualClear(0);
    /* One-shot edges are consumed exactly once. */
    CT_EndTic();CT_VirtualAction(CT_WEAPON2);
    CHECK(CT_Pressed(CT_WEAPON2) && !CT_Pressed(CT_WEAPON2));
    /* Relative turn is accumulated from both sources and drained once. */
    CT_Clear();memset(&state,0,sizeof(state));state.deadzone=0.3f;state.turn=123;
    CT_VirtualSet(0,&state);
    CHECK(CT_MouseTurn()==123 && CT_MouseTurn()==0);
    state.turn= -50;CT_VirtualSet(1,&state);
    CHECK(CT_MouseTurn()== -50 && CT_MouseTurn()==0);
    CT_Clear();
}

static void Overlay(void)
{
    touch_config config;TouchConfig_Get(&config);
    config.visibility=TOUCH_VISIBILITY_AUTOMATIC;CHECK(TouchConfig_Set(&config));
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetMenuMode(false);TouchOverlay_ClearAll();
    TouchOverlay_SetControllerCount(0);CHECK(TouchOverlay_Visible());
    TouchOverlay_SetControllerCount(1);CHECK(!TouchOverlay_Visible());
    config.visibility=TOUCH_VISIBILITY_ALWAYS;CHECK(TouchConfig_Set(&config));CHECK(TouchOverlay_Visible());
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));CHECK(!TouchOverlay_Visible());
    CHECK(!TouchConfig_Set(&(touch_config){3,50,100,30,10,false}));
    touch_config extreme={TOUCH_VISIBILITY_AUTOMATIC,5,999,200,0,false};
    CHECK(TouchConfig_Set(&extreme));TouchConfig_Get(&config);
    CHECK(config.opacity==10 && config.size==160 && config.deadzone==85 && config.sensitivity==1);
    touch_config defaults={TOUCH_VISIBILITY_AUTOMATIC,65,100,30,10,false};
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);
    CHECK(TouchOverlay_Visible());CT_Clear();

    /* Two fingers own independent controls simultaneously. */
    TouchOverlay_FingerDown(1,0.18f,0.66f);CHECK(TouchOverlay_FingerHeld(1));
    TouchOverlay_FingerMove(1,0.18f,0.50f);TouchOverlay_Pump();CHECK(CT_Down(CT_FORWARD));
    TouchOverlay_FingerDown(2,0.88f,0.52f);TouchOverlay_Pump();CHECK(CT_Down(CT_FIRE));
    TouchOverlay_FingerUp(2,false);TouchOverlay_Pump();
    CHECK(!CT_Down(CT_FIRE) && CT_Down(CT_FORWARD) && !TouchOverlay_FingerHeld(2));
    TouchOverlay_FingerUp(1,true);TouchOverlay_Pump();CHECK(!CT_Down(CT_FORWARD));
    /* A repeated finger id cannot own a second control. */
    TouchOverlay_FingerDown(3,0.88f,0.52f);TouchOverlay_FingerDown(3,0.88f,0.52f);
    TouchOverlay_Pump();CHECK(CT_Down(CT_FIRE));
    TouchOverlay_FingerUp(3,true);TouchOverlay_Pump();CHECK(!CT_Down(CT_FIRE));

    /* Menus are not decorated; a tap is delivered once in original geometry space. */
    TouchOverlay_SetMenuMode(true);TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(4,0.5f,0.5f);
    float nx= -1.0f,ny= -1.0f;
    CHECK(TouchOverlay_ConsumeTap(&nx,&ny) && nx>0.49f && nx<0.51f && ny>0.49f && ny<0.51f);
    CHECK(!TouchOverlay_ConsumeTap(&nx,&ny));
    TouchOverlay_FingerUp(4,false);TouchOverlay_SetMenuMode(false);
    /* With the overlay hidden, only the documented recovery hotspot is live. */
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(5,0.02f,0.02f);
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_MENU)!=0);
    TouchOverlay_FingerUp(5,false);
    TouchOverlay_FingerDown(6,0.5f,0.5f);CHECK(TouchOverlay_ConsumeUI(NULL)==0);
    TouchOverlay_FingerUp(6,false);TouchOverlay_ClearAll();
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);
    /* Consuming with a NULL weapon sink must drop the pending weapon index too. */
    TouchOverlay_FingerDown(7,0.40f,0.88f); /* weapon 1 */
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_WEAPON)!=0);
    TouchOverlay_FingerUp(7,false);
    TouchOverlay_FingerDown(8,0.94f,0.09f); /* menu edge, no weapon */
    unsigned weapon=99;unsigned ui=TouchOverlay_ConsumeUI(&weapon);
    CHECK((ui&W3R_UI_MENU)!=0 && weapon==0);
    TouchOverlay_FingerUp(8,false);TouchOverlay_ClearAll();
}

static void Controller(void)
{
    float x=99.0f,y=99.0f;
    Controller_MapStick(2.0f, -2.0f,&x,&y);CHECK(x==1.0f && y== -1.0f);
    Controller_MapStick( -2.0f,0.5f,&x,&y);CHECK(x== -1.0f && y==0.5f);
    CHECK(Controller_MapTurn(2.0f,10,false)==90);   /* axis clamps before scaling */
    CHECK(Controller_MapTurn(2.0f,10,true)== -90);
    CHECK(Controller_MapTurn(1.0f,0,false)==90);
    CHECK(Controller_Count()==0);
    unsigned weapon=99;CHECK(Controller_ConsumeUI(&weapon)==0 && weapon==0);
    Controller_HandleEvent(NULL);Controller_Pump();Controller_Shutdown();
}

static void Lifecycle(void)
{
    CHECK(VL_Startup());
    CHECK(!VL_IsSuspended() && !VL_ConsumeTimingReset());
    SDL_Event event;memset(&event,0,sizeof(event));
    event.type=SDL_EVENT_WILL_ENTER_BACKGROUND;
    CHECK(SDL_PushEvent(&event));SDL_PumpEvents();
    while(SDL_PollEvent(&event)) { }
    CHECK(VL_IsSuspended() && VL_ConsumeTimingReset() && !VL_ConsumeTimingReset());
    ct_virtual_state state;memset(&state,0,sizeof(state));
    state.deadzone=0.3f;state.move_y=1.0f;CT_VirtualSet(0,&state);
    CHECK(CT_Down(CT_FORWARD));VirtualInput_Clear();CHECK(!CT_Down(CT_FORWARD));
    memset(&event,0,sizeof(event));event.type=SDL_EVENT_DID_ENTER_FOREGROUND;
    CHECK(SDL_PushEvent(&event));SDL_PumpEvents();
    while(SDL_PollEvent(&event)) { }
    CHECK(!VL_IsSuspended() && VL_ConsumeTimingReset() && !VL_ConsumeTimingReset());
    VL_Shutdown();
}

static void Storage(const char *dir)
{
    static const char *const names[]={
        "AUDIOHED.WL6","AUDIOT.WL6","GAMEMAPS.WL6","MAPHEAD.WL6",
        "VGADICT.WL6","VGAGRAPH.WL6","VGAHEAD.WL6","VSWAP.WL6"
    };
    char path[4096];
    CHECK(!AndroidData_ValidateDirectory(NULL) && !AndroidData_ValidateDirectory(""));
    CHECK(!AndroidData_ValidateDirectory(dir));
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);++i) {
        CHECK(SDL_snprintf(path,sizeof(path),"%s%s",dir,names[i])>0);
        FILE *file=fopen(path,"wb");CHECK(file);CHECK(fputc('x',file)!=EOF);CHECK(fclose(file)==0);
    }
    CHECK(AndroidData_ValidateDirectory(dir));
    CHECK(SDL_snprintf(path,sizeof(path),"%s%s",dir,names[0])>0);
    FILE *file=fopen(path,"wb");CHECK(file);CHECK(fclose(file)==0);
    CHECK(!AndroidData_ValidateDirectory(dir)); /* empty archive rejected */
    file=fopen(path,"wb");CHECK(file);CHECK(fputc('x',file)!=EOF);CHECK(fclose(file)==0);
    CHECK(remove(path)==0);CHECK(!AndroidData_ValidateDirectory(dir));
    file=fopen(path,"wb");CHECK(file);CHECK(fputc('x',file)!=EOF);CHECK(fclose(file)==0);
    CHECK(AndroidData_ValidateDirectory(dir));
    char name[64];
    AndroidData_CanonicalName("content://com.android.externalstorage.documents/document/1234%3AAUDIOHED.WL6",name);
    CHECK(!strcmp(name,"AUDIOHED.WL6"));
    AndroidData_CanonicalName("content://x/document/raw:GAMEMAPS.WL6?foo=1",name);
    CHECK(!strcmp(name,"GAMEMAPS.WL6"));
    AndroidData_CanonicalName("VSWAP.WL6",name);CHECK(!strcmp(name,"VSWAP.WL6"));
}

static void Presentation(void)
{
    uint32_t before=Hash(framebuffer,VL_PIXELS);
    touch_config config;TouchConfig_Get(&config);
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetMenuMode(false);
    CHECK(!TouchOverlay_Visible());
    TouchOverlay_Draw(NULL);
    TouchOverlay_FingerDown(1,0.5f,0.5f);TouchOverlay_FingerUp(1,false);
    TouchOverlay_ClearAll();TouchOverlay_SetControllerCount(2);TouchOverlay_SetControllerCount(0);
    CHECK(Hash(framebuffer,VL_PIXELS)==before);
    config.visibility=TOUCH_VISIBILITY_AUTOMATIC;CHECK(TouchConfig_Set(&config));
}

int main(int argc,char **argv)
{
    CHECK(argc>=2);
    const char *mode=argv[1];
    if(!strcmp(mode,"virtual")) Virtual();
    else if(!strcmp(mode,"overlay")) Overlay();
    else if(!strcmp(mode,"controller")) Controller();
    else if(!strcmp(mode,"lifecycle")) Lifecycle();
    else if(!strcmp(mode,"storage")) { CHECK(argc==3);Storage(argv[2]); }
    else if(!strcmp(mode,"presentation")) Presentation();
    else { fprintf(stderr,"unknown mode: %s\n",mode);return 1; }
    puts("ok");return 0;
}
