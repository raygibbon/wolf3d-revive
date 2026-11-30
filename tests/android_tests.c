/* SPDX-License-Identifier: GPL-2.0-only */
/* A12 headless contracts for the Android port. No device, emulator or owned
   WL6 data is needed: virtual input, overlay policy, lifecycle, SAF storage
   and the presentation boundary are exercised through their native APIs. */
#include "platform/android_data.h"
#include "platform/config_file.h"
#include "platform/controller_input.h"
#include "platform/touch_overlay.h"
#include "platform/touch_tracker.h"
#include "platform/ui_events.h"
#include "platform/virtual_input.h"
#include "platform/sdl_audio.h"
#include "platform/sdl_video.h"
#include "engine/ID_VL.h"
#include "engine/ID_IN.h"
#include "engine/ID_CA.h"
#include "engine/ID_MM.h"
#include "engine/ID_SD.h"
#include "engine/WL_DEF.h"
#include "engine/WL_ACTOR.h"
#include "engine/WL_CONTROLS.h"
#include "engine/WL_MAIN.h"
#include "engine/WL_MENU.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s (%s)\n",__LINE__,#x,SDL_GetError());exit(1); } } while(0)

static const char *const wl6_names[]={
    "AUDIOHED.WL6","AUDIOT.WL6","GAMEMAPS.WL6","MAPHEAD.WL6",
    "VGADICT.WL6","VGAGRAPH.WL6","VGAHEAD.WL6","VSWAP.WL6"
};
#define WL6_COUNT (sizeof(wl6_names)/sizeof(wl6_names[0]))

static uint32_t Hash(const void *p,size_t n)
{
    const unsigned char *bytes=p;uint32_t h=2166136261U;
    while(n--) h=(h^*bytes++)*16777619U;
    return h;
}

static bool PathExistsForTest(const char *path);

static void Path(char *out,size_t size,const char *dir,const char *name)
{
    CHECK(SDL_snprintf(out,size,"%s/%s",dir,name)>0);
}

static void WriteBytes(const char *path,const void *data,size_t length)
{
    FILE *file=fopen(path,"wb");CHECK(file);
    CHECK(fwrite(data,1,length,file)==length);CHECK(fclose(file)==0);
}

static int ReadByte(const char *path)
{
    FILE *file=fopen(path,"rb");CHECK(file);int value=fgetc(file);CHECK(fclose(file)==0);return value;
}

static void NoPath(const char *path)
{
    SDL_PathInfo info;CHECK(!SDL_GetPathInfo(path,&info));
}

/* Minimal WL6 fixture: presence/non-empty plus a self-consistent graphics
   header. It is not playable content, but it passes the structural validation
   used before a transactional import is committed. */
static void MakeDataset(const char *dir,char marker)
{
    CHECK(SDL_CreateDirectory(dir) || PathExistsForTest(dir));
    char path[4096];
    for(size_t i=0;i<WL6_COUNT;++i) { Path(path,sizeof(path),dir,wl6_names[i]);WriteBytes(path,&marker,1); }
    unsigned char dict[1020]={0};
    Path(path,sizeof(path),dir,"VGADICT.WL6");WriteBytes(path,dict,sizeof(dict));
    unsigned char head[(NUMCHUNKS+1)*3]={0};
    head[NUMCHUNKS*3]=16; /* terminal VGAGRAPH offset */
    Path(path,sizeof(path),dir,"VGAHEAD.WL6");WriteBytes(path,head,sizeof(head));
    unsigned char graph[16]={1};
    Path(path,sizeof(path),dir,"VGAGRAPH.WL6");WriteBytes(path,graph,sizeof(graph));
    CHECK(CA_ValidateDirectory(dir));
}

static bool PathExistsForTest(const char *path)
{
    SDL_PathInfo info;return SDL_GetPathInfo(path,&info);
}

static void ClearDirectory(const char *dir)
{
    char path[4096];
    for(size_t i=0;i<WL6_COUNT;++i) { Path(path,sizeof(path),dir,wl6_names[i]);(void)remove(path); }
    Path(path,sizeof(path),dir,"sources.txt");(void)remove(path);
    Path(path,sizeof(path),dir,"SENTINEL");(void)remove(path);
    (void)SDL_RemovePath(dir);
}

static void MakeOldDestination(const char *dir)
{
    char path[4096];
    ClearDirectory(dir);
    CHECK(SDL_CreateDirectory(dir));
    for(size_t i=0;i<WL6_COUNT;++i) { Path(path,sizeof(path),dir,wl6_names[i]);WriteBytes(path,"O",1); }
    Path(path,sizeof(path),dir,"SENTINEL");WriteBytes(path,"O",1);
    CHECK(AndroidData_ValidateDirectory(dir));
}

static void CheckOldDestination(const char *dir)
{
    char path[4096];
    Path(path,sizeof(path),dir,"AUDIOHED.WL6");CHECK(ReadByte(path)=='O');
    Path(path,sizeof(path),dir,"SENTINEL");CHECK(ReadByte(path)=='O');
}

static void ImportTests(const char *root)
{
    char source[4096],destination[4096],stage[4096],backup[4096],path[4096],huge[4096],opaque[4096];
    CHECK(snprintf(source,sizeof(source),"%s/src",root)>0);
    CHECK(snprintf(destination,sizeof(destination),"%s/wl6",root)>0);
    CHECK(snprintf(stage,sizeof(stage),"%s/wl6.stage",root)>0);
    CHECK(snprintf(backup,sizeof(backup),"%s/wl6.backup",root)>0);
    MakeDataset(source,'N');

    static char paths[WL6_COUNT][4096];
    android_data_document_t docs[WL6_COUNT];
    for(size_t i=0;i<WL6_COUNT;++i) {
        CHECK(snprintf(paths[i],sizeof(paths[i]),"%s/%s",source,wl6_names[i])>0);
        docs[i].source=paths[i];docs[i].display_name=wl6_names[i];
    }
    char error[512];
    error[0]=0;

    /* A complete, valid selection replaces the old dataset as one unit. */
    MakeOldDestination(destination);
    CHECK(AndroidData_ImportDocuments(docs,(unsigned)WL6_COUNT,destination,error,sizeof(error)));
    CHECK(CA_ValidateDirectory(destination));NoPath(stage);NoPath(backup);
    Path(path,sizeof(path),destination,"AUDIOHED.WL6");CHECK(ReadByte(path)=='N');
    Path(path,sizeof(path),destination,"SENTINEL");NoPath(path);

    /* Duplicate canonical names are ambiguous and leave the old data intact. */
    MakeOldDestination(destination);
    android_data_document_t changed[WL6_COUNT];memcpy(changed,docs,sizeof(docs));
    changed[1].display_name="AUDIOHED.WL6";
    CHECK(!AndroidData_ImportDocuments(changed,(unsigned)WL6_COUNT,destination,error,sizeof(error)));
    CHECK(strstr(error,"Duplicate")!=NULL);CheckOldDestination(destination);NoPath(stage);

    /* An incomplete selection never partially overwrites installed data. */
    MakeOldDestination(destination);
    CHECK(!AndroidData_ImportDocuments(docs,(unsigned)WL6_COUNT-1,destination,error,sizeof(error)));
    CHECK(strstr(error,"incomplete")!=NULL);CheckOldDestination(destination);NoPath(stage);

    /* An unreadable document is an interrupted import: no partial commit. */
    MakeOldDestination(destination);
    memcpy(changed,docs,sizeof(docs));
    CHECK(snprintf(huge,sizeof(huge),"%s/missing.WL6",root)>0);
    changed[0].source=huge;
    CHECK(!AndroidData_ImportDocuments(changed,(unsigned)WL6_COUNT,destination,error,sizeof(error)));
    CheckOldDestination(destination);NoPath(stage);

    /* Per-file and aggregate bounds are enforced before any commit. */
    FILE *file=fopen(huge,"wb");CHECK(file);
    CHECK(fseek(file,(long)(ANDROID_DATA_MAX_FILE_BYTES+1),SEEK_SET)==0);
    CHECK(fputc(0,file)!=EOF);CHECK(fclose(file)==0);
    MakeOldDestination(destination);
    memcpy(changed,docs,sizeof(docs));changed[0].source=huge;
    CHECK(!AndroidData_ImportDocuments(changed,(unsigned)WL6_COUNT,destination,error,sizeof(error)));
    CHECK(strstr(error,"limit")!=NULL);CheckOldDestination(destination);NoPath(stage);

    /* Opaque SAF ids rely on the supplied display name, not URI tail parsing. */
    MakeOldDestination(destination);
    CHECK(snprintf(opaque,sizeof(opaque),"%s/opaque-document-id",root)>0);
    WriteBytes(opaque,"X",1);
    memcpy(changed,docs,sizeof(docs));
    changed[WL6_COUNT-1].source=opaque;changed[WL6_COUNT-1].display_name="vswap.wl6";
    CHECK(AndroidData_ImportDocuments(changed,(unsigned)WL6_COUNT,destination,error,sizeof(error)));
    CHECK(CA_ValidateDirectory(destination));NoPath(stage);
    Path(path,sizeof(path),destination,"VSWAP.WL6");CHECK(ReadByte(path)=='X');

    /* Recovery removes a staging directory left by an interrupted import. */
    MakeOldDestination(destination);
    CHECK(SDL_CreateDirectory(stage));
    Path(path,sizeof(path),stage,"AUDIOHED.WL6");WriteBytes(path,"X",1);
    CHECK(AndroidData_Recover(destination,error,sizeof(error)));
    NoPath(stage);CheckOldDestination(destination);

    /* Recovery restores the installed dataset when the swap was interrupted. */
    ClearDirectory(destination);
    ClearDirectory(backup);
    MakeDataset(backup,'B');
    CHECK(AndroidData_Recover(destination,error,sizeof(error)));
    CHECK(CA_ValidateDirectory(destination));NoPath(backup);
    Path(path,sizeof(path),destination,"AUDIOHED.WL6");CHECK(ReadByte(path)=='B');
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
    /* Several presentation pumps can occur before one gameplay tic: an
       undrained delta from the same source must not be overwritten. */
    CT_Clear();memset(&state,0,sizeof(state));state.deadzone=0.3f;
    state.turn=17;CT_VirtualSet(0,&state);
    state.turn=25;CT_VirtualSet(0,&state);
    CHECK(CT_MouseTurn()==42 && CT_MouseTurn()==0);

    /* Weapon cycling is owned by gameplay rules, not the input device. */
    CHECK(WL_WeaponCycle(wp_pistol,wp_machinegun,1)==wp_machinegun);
    CHECK(WL_WeaponCycle(wp_knife,wp_chaingun,-1)==wp_chaingun);
    CHECK(WL_WeaponCycle(wp_chaingun,wp_chaingun,1)==wp_knife);
    CHECK(WL_WeaponCycle(wp_pistol,wp_chaingun,0)==wp_pistol);
    CT_Clear();gamestate.ammo=25;gamestate.bestweapon=wp_chaingun;
    gamestate.chosenweapon=wp_pistol;gamestate.weapon=wp_pistol;
    CT_VirtualWeaponCycle(1);CheckWeaponChange();
    CHECK(gamestate.weapon==wp_machinegun && gamestate.chosenweapon==wp_machinegun);
    CT_VirtualWeaponCycle(-1);CheckWeaponChange();
    CHECK(gamestate.weapon==wp_pistol && gamestate.chosenweapon==wp_pistol);
    /* A cycle request is consumed once, including a NULL gameplay context. */
    CHECK(CT_ConsumeWeaponCycle()==0);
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
    /* A repeated finger id cannot own a second control. Full-width SDL finger
       ids must not be truncated to an int-sized slot key. */
    const SDL_FingerID wide=(SDL_FingerID)UINT64_C(0x1abcdef012345678);
    TouchOverlay_FingerDown(wide,0.88f,0.52f);TouchOverlay_FingerDown(wide,0.88f,0.52f);
    TouchOverlay_Pump();CHECK(TouchOverlay_FingerHeld(wide) && CT_Down(CT_FIRE));
    TouchOverlay_FingerUp(wide,true);TouchOverlay_Pump();CHECK(!CT_Down(CT_FIRE));

    /* A second finger on the same control is aggregated, and taking the first
       away cannot strand the other finger's held action. */
    TouchOverlay_FingerDown(3,0.18f,0.66f);
    TouchOverlay_FingerDown(4,0.18f,0.66f);
    TouchOverlay_FingerMove(4,0.18f,0.50f);TouchOverlay_Pump();CHECK(CT_Down(CT_FORWARD));
    TouchOverlay_FingerUp(3,false);TouchOverlay_Pump();CHECK(CT_Down(CT_FORWARD));
    TouchOverlay_FingerUp(4,false);TouchOverlay_Pump();CHECK(!CT_Down(CT_FORWARD));

    /* Changing visibility clears held controls and queued UI edges. */
    TouchOverlay_FingerDown(9,0.88f,0.52f);CHECK(TouchOverlay_FingerHeld(9));
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));
    TouchOverlay_Pump();CHECK(!TouchOverlay_FingerHeld(9) && !CT_Down(CT_FIRE));
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);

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
    CHECK(Controller_MapTurn(2.0f,10,false,CONTROLLER_TURN_DEADZONE)==90); /* clamps before scaling */
    CHECK(Controller_MapTurn(2.0f,10,true,CONTROLLER_TURN_DEADZONE)== -90);
    CHECK(Controller_MapTurn(1.0f,0,false,CONTROLLER_TURN_DEADZONE)==90);
    /* The calibrated deadzone suppresses stick noise without killing full rate. */
    CHECK(Controller_MapTurn(0.1f,10,false,CONTROLLER_TURN_DEADZONE)==0);
    int partial=Controller_MapTurn(0.5f,10,false,CONTROLLER_TURN_DEADZONE);
    CHECK(partial>0 && partial<90);
    CHECK(Controller_Count()==0);
    unsigned weapon=99;CHECK(Controller_ConsumeUI(&weapon)==0 && weapon==0);
    Controller_HandleEvent(NULL);Controller_Pump();Controller_ClearTransientState();
    Controller_Shutdown();
}

static void TouchTracker(void)
{
    const uint64_t now=SDL_GetTicksNS();
    TouchTracker_Reset();CHECK(TouchTracker_Count()==0 && !TouchTracker_Suppressed(now));
    const SDL_FingerID wide=(SDL_FingerID)UINT64_C(0xfedcba9876543210);
    TouchTracker_Down(wide,now+1000);CHECK(TouchTracker_Count()==1);
    TouchTracker_Down(wide,now+1100);CHECK(TouchTracker_Count()==1); /* idempotent */
    CHECK(TouchTracker_Suppressed(now+1100));
    TouchTracker_Move(wide,now+1200);CHECK(TouchTracker_Suppressed(now+1200));
    TouchTracker_Up(wide,now+1300);CHECK(TouchTracker_Count()==0);
    CHECK(TouchTracker_Suppressed(now+1300));
    CHECK(!TouchTracker_Suppressed(now+1300+TOUCH_TRACKER_SETTLE_NS));
    TouchTracker_Reset();CHECK(!TouchTracker_Suppressed(now+1300));
}

static void UIContext(void)
{
    IN_ClearKeysDown();CT_Clear();
    /* Normal menus consume Enter; confirmation rows consume only Y/N. */
    VirtualInput_DispatchUI(UI_MENU,W3R_UI_CONFIRM,0);
    CHECK(IN_ConsumePress(sc_Enter) && !IN_ConsumePress(sc_Y) &&
          !IN_ConsumePress(sc_N) && !IN_ConsumePress(sc_Escape));
    IN_ClearKeysDown();
    VirtualInput_DispatchUI(UI_CONFIRM,W3R_UI_CONFIRM,0);
    CHECK(IN_ConsumePress(sc_Y) && !IN_ConsumePress(sc_Enter));
    IN_ClearKeysDown();
    VirtualInput_DispatchUI(UI_CONFIRM,W3R_UI_BACK,0);
    CHECK(IN_ConsumePress(sc_N) && !IN_ConsumePress(sc_Escape));
    IN_ClearKeysDown();
    VirtualInput_DispatchUI(UI_MENU,W3R_UI_BACK,0);
    CHECK(IN_ConsumePress(sc_Escape) && !IN_ConsumePress(sc_N));
    IN_ClearKeysDown();CT_EndTic();

    /* Gameplay opens the original pause/menu with CT_MENU only. No Escape is
       left queued to close the menu on the following frame. */
    VirtualInput_DispatchUI(UI_GAME,W3R_UI_MENU,0);
    CHECK(CT_Pressed(CT_MENU) && !IN_ConsumePress(sc_Escape));
    VirtualInput_DispatchUI(UI_GAME,W3R_UI_BACK,0);
    CHECK(CT_Pressed(CT_MENU) && !IN_ConsumePress(sc_N));
    IN_ClearKeysDown();CT_EndTic();

    /* Main-menu taps keep the original row geometry and confirm on release. */
    MainItems.curpos=viewscores;
    VirtualInput_DispatchTap(UI_MENU,100,35+5*12);
    CHECK(MainItems.curpos==control && IN_ConsumePress(sc_Enter));
    IN_ClearKeysDown();MainItems.curpos=viewscores;
    VirtualInput_DispatchTap(UI_CONFIRM,300,100);CHECK(IN_ConsumePress(sc_Y));
    IN_ClearKeysDown();
    VirtualInput_DispatchTap(UI_CONFIRM,20,100);CHECK(IN_ConsumePress(sc_N));
    IN_ClearKeysDown();
    VirtualInput_DispatchTap(UI_GAME,100,100);CHECK(!IN_AnyPressed());

    /* The original controls menu can cycle overlay visibility and persists it. */
    touch_config config;TouchConfig_Get(&config);
    config.visibility=TOUCH_VISIBILITY_AUTOMATIC;CHECK(TouchConfig_Set(&config));
    CHECK(TouchConfig_CycleVisibility(TOUCH_VISIBILITY_AUTOMATIC,1)==TOUCH_VISIBILITY_ALWAYS);
    CHECK(TouchConfig_CycleVisibility(TOUCH_VISIBILITY_ALWAYS,-1)==TOUCH_VISIBILITY_AUTOMATIC);
    CHECK(!strcmp(TouchConfig_VisibilityName(TOUCH_VISIBILITY_ALWAYS),"Always visible"));
    config.visibility=TOUCH_VISIBILITY_ALWAYS;CHECK(TouchConfig_Set(&config));
}

static void TouchSettings(const char *dir)
{
    touch_config config;
    CHECK(VL_Startup()); /* Config_Save snapshots live display preferences */
    config.visibility=TOUCH_VISIBILITY_ALWAYS;CHECK(TouchConfig_Set(&config));
    CHECK(Config_Save(dir));
    TouchConfig_Get(&config);
    CHECK(config.visibility==TOUCH_VISIBILITY_ALWAYS);
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));
    CHECK(Config_Load(dir)==CONFIG_LOADED);
    TouchConfig_Get(&config);CHECK(config.visibility==TOUCH_VISIBILITY_ALWAYS);
    VL_Shutdown();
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
    /* Simulation time is frozen for the whole background interval. Engine
       deadlines use this clock, so they cannot expire while the app is hidden. */
    uint64_t frozen_ns=VL_GetTicksNS(),frozen70=VL_GetTicks70();
    SDL_Delay(40);
    CHECK(VL_GetTicksNS()==frozen_ns && VL_GetTicks70()==frozen70);
    ct_virtual_state state;memset(&state,0,sizeof(state));
    state.deadzone=0.3f;state.move_y=1.0f;CT_VirtualSet(0,&state);
    CHECK(CT_Down(CT_FORWARD));VirtualInput_Clear();CHECK(!CT_Down(CT_FORWARD));
    memset(&event,0,sizeof(event));event.type=SDL_EVENT_DID_ENTER_FOREGROUND;
    CHECK(SDL_PushEvent(&event));SDL_PumpEvents();
    while(SDL_PollEvent(&event)) { }
    CHECK(!VL_IsSuspended() && VL_ConsumeTimingReset() && !VL_ConsumeTimingReset());
    /* Resume must not credit the hidden interval as gameplay time. */
    uint64_t resumed_ns=VL_GetTicksNS();
    CHECK(resumed_ns>=frozen_ns && resumed_ns-frozen_ns<10000000U);
    CHECK(VL_GetTicks70()>=frozen70 && VL_GetTicks70()-frozen70<=1U);
    SDL_Delay(40);
    CHECK(VL_GetTicksNS()>resumed_ns && VL_GetTicks70()>frozen70);
    VL_Shutdown();
}

static void RendererReset(void)
{
    CHECK(VL_Startup());
    memset(palette,31,768);memset(framebuffer,17,VL_PIXELS);
    CHECK(VW_UpdateScreen());
    uint64_t before=VL_TextureUploads();
    SDL_Event event;memset(&event,0,sizeof(event));
    event.type=SDL_EVENT_RENDER_DEVICE_RESET;
    CHECK(SDL_PushEvent(&event));CHECK(!VL_PollQuit());
    /* Reset destroys GPU objects: the next presentation must recreate the
       main texture and re-upload the preserved DOS frame. */
    CHECK(VW_UpdateScreen());CHECK(VL_TextureUploads()>before);
    memset(&event,0,sizeof(event));event.type=SDL_EVENT_RENDER_TARGETS_RESET;
    CHECK(SDL_PushEvent(&event));CHECK(!VL_PollQuit());
    CHECK(VW_UpdateScreen());
    VL_Shutdown();
}

static void AudioLifecycle(const char *dir)
{
    MM_Startup();CHECK(CA_Startup(dir));
    SD_SetEnabled(true,true);SD_SetDigitizedMode(true);
    CHECK(Audio_Startup());CHECK(Audio_Active());Audio_Pump();
    int queued=Audio_TestQueuedBytes();CHECK(queued>0);
    Audio_SetPaused(true);CHECK(Audio_Active());
    SDL_Delay(30);CHECK(Audio_TestQueuedBytes()==queued);
    /* A background generation change must not survive resume: old PCM is
       discarded before the first foreground producer pump. */
    SD_FlushOutput();Audio_SetPaused(false);
    CHECK(Audio_Active() && Audio_TestQueuedBytes()==0);
    Audio_Pump();CHECK(Audio_TestQueuedBytes()>0);
    Audio_SetPaused(false);CHECK(Audio_Active());
    Audio_Shutdown();CHECK(!Audio_Active());
    CA_Shutdown();MM_Shutdown();CHECK(!MM_TotalBytes());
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
    AndroidData_CanonicalName("content://com.android.externalstorage.documents/document/1234%3Aaudiot.wl6",name);
    CHECK(!strcmp(name,"AUDIOT.WL6")); /* lowercase SAF names are accepted */
    AndroidData_CanonicalName("VSWAP.WL6",name);CHECK(!strcmp(name,"VSWAP.WL6"));
}

static void FolderNames(void)
{
    char canonical[ANDROID_DATA_NAME_MAX];
    CHECK(AndroidData_MatchRequiredName("audiohed.wl6",canonical)==0);
    CHECK(!strcmp(canonical,"AUDIOHED.WL6"));
    CHECK(AndroidData_MatchRequiredName("content://com.android.externalstorage.documents/document/1234%3Avswap.WL6",canonical)==7);
    CHECK(!strcmp(canonical,"VSWAP.WL6"));
    CHECK(AndroidData_MatchRequiredName("readme.txt",canonical)== -1);
    CHECK(!strcmp(canonical,"README.TXT"));
    CHECK(AndroidData_MatchRequiredName(NULL,canonical)== -1);
    CHECK(canonical[0]==0);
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
    else if(!strcmp(mode,"touch_tracker")) TouchTracker();
    else if(!strcmp(mode,"ui_context")) UIContext();
    else if(!strcmp(mode,"touch_settings")) { CHECK(argc==3);TouchSettings(argv[2]); }
    else if(!strcmp(mode,"lifecycle")) Lifecycle();
    else if(!strcmp(mode,"renderer_reset")) RendererReset();
    else if(!strcmp(mode,"audio_lifecycle")) { CHECK(argc==3);AudioLifecycle(argv[2]); }
    else if(!strcmp(mode,"storage")) { CHECK(argc==3);Storage(argv[2]); }
    else if(!strcmp(mode,"folder_names")) FolderNames();
    else if(!strcmp(mode,"import")) { CHECK(argc==3);ImportTests(argv[2]); }
    else if(!strcmp(mode,"presentation")) Presentation();
    else { fprintf(stderr,"unknown mode: %s\n",mode);return 1; }
    puts("ok");return 0;
}
