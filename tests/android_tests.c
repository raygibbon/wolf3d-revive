/* SPDX-License-Identifier: GPL-2.0-only */
/* A12 headless contracts for the Android port. No device, emulator or owned
   WL6 data is needed: virtual input, overlay policy, lifecycle, SAF storage
   and the presentation boundary are exercised through their native APIs. */
#include "platform/android_data.h"
#include "platform/config_file.h"
#include "platform/controller_input.h"
#include "platform/controller_config_bridge.h"
#include "platform/controller_ui.h"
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
#include "engine/WL_UI_PRESENT.h"
#include "engine/WL_SAVE.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"%d: %s (%s; %s)\n",__LINE__,#x,CA_Error(),SDL_GetError());exit(1); } } while(0)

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

static touch_config DefaultTouch(void)
{
    touch_config config;TouchConfig_Defaults(&config);config.aim_scheme=1;return config;
}
static bool MovingForward(void)
{
    ct_virtual_move move;CT_VirtualMove(&move);return move.forward>0.5f;
}
static void TouchTuning(void)
{
    touch_config cfg=DefaultTouch();cfg.style=TOUCH_STYLE_MODERN;
    cfg.move_sensitivity=50;cfg.run_mode=2;cfg.aim_start=60;
    CHECK(TouchConfig_Set(&cfg));
    TouchOverlay_SetContext(TOUCH_CONTEXT_GAMEPLAY);
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetControllerCount(0);
    TouchOverlay_FingerDown(1,0.15f,0.64f);
    TouchOverlay_FingerMove(1,0.15f,0.50f);TouchOverlay_Pump();
    ct_virtual_move move;CT_VirtualMove(&move);CHECK(move.forward>0.1f && move.forward<0.7f && !move.run);
    TouchOverlay_FingerUp(1,false);TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(2,0.50f,0.40f);CHECK(!TouchOverlay_FingerHeld(2));
    TouchOverlay_FingerDown(3,0.70f,0.40f);CHECK(TouchOverlay_FingerHeld(3));
    TouchOverlay_FingerMove(3,0.75f,0.40f);TouchOverlay_Pump();CHECK(CT_MouseTurn()!=0);
    TouchOverlay_ClearAll();cfg.aim_side=1;cfg.run_mode=1;CHECK(TouchConfig_Set(&cfg));
    TouchOverlay_FingerDown(4,0.30f,0.40f);CHECK(TouchOverlay_FingerHeld(4));
    TouchOverlay_Pump();CT_VirtualMove(&move);CHECK(move.run);
    TouchOverlay_ClearAll();cfg.floating=true;cfg.run_mode=2;CHECK(TouchConfig_Set(&cfg));
    TouchOverlay_FingerDown(5,0.18f,0.64f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward==0.0f && move.strafe==0.0f);
    TouchOverlay_FingerMove(5,0.18f,0.54f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward>0.0f && !move.run);
    TouchOverlay_ClearAll();
    /* Default dual analogue keeps the sticks independent: the left stick moves
       and turns while the right stick only strafes. Fire and cancellation stay
       simultaneous, and vertical strafe-stick motion creates no axis. */
    TouchConfig_Defaults(&cfg);cfg.visibility=TOUCH_VISIBILITY_ALWAYS;
    CHECK(TouchConfig_Set(&cfg));TouchOverlay_ClearAll();
    float mx,my,mr,cx,cy,cr,fx,fy,fr;
    CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_MOVE,&mx,&my,&mr));
    CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_STRAFE,&cx,&cy,&cr));
    CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_FIRE,&fx,&fy,&fr));
    TouchOverlay_FingerDown(20,mx/960.f,my/720.f);
    TouchOverlay_FingerMove(20,(mx+mr*.7f)/960.f,(my-mr*.7f)/720.f);
    TouchOverlay_FingerDown(21,cx/960.f,cy/720.f);
    TouchOverlay_FingerMove(21,(cx+cr*.6f)/960.f,cy/720.f);
    TouchOverlay_FingerDown(22,fx/960.f,fy/720.f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward>0 && move.strafe>0 && CT_Down(CT_FIRE));
    CHECK(CT_VirtualTurnCounts(100)>0);
    CT_VirtualClearEdges();
    TouchOverlay_FingerUp(21,true);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward>0 && move.strafe==0 && CT_Down(CT_FIRE));
    CHECK(CT_VirtualTurnCounts(100)>0);
    TouchOverlay_FingerUp(20,false);TouchOverlay_FingerUp(22,false);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward==0 && move.strafe==0 && !CT_Down(CT_FIRE));
    TouchOverlay_FingerDown(23,cx/960.f,cy/720.f);
    TouchOverlay_FingerMove(23,cx/960.f,(cy-cr*.8f)/720.f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward==0 && move.strafe==0 && CT_VirtualTurnCounts(100)==0);
    /* Swapping exchanges the physical roles and clears any held input. */
    TouchOverlay_FingerDown(24,mx/960.f,my/720.f);TouchOverlay_Pump();
    cfg.swap_sticks=true;CHECK(TouchConfig_Set(&cfg));TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward==0 && move.strafe==0);
    TouchOverlay_FingerDown(24,mx/960.f,my/720.f);
    TouchOverlay_FingerMove(24,(mx+mr*.7f)/960.f,my/720.f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward==0 && move.strafe>0);
    TouchOverlay_FingerDown(25,cx/960.f,cy/720.f);
    TouchOverlay_FingerMove(25,(cx+cr*.5f)/960.f,(cy-cr*.7f)/720.f);TouchOverlay_Pump();
    CT_VirtualMove(&move);CHECK(move.forward>0 && move.strafe>0);
    CHECK(CT_VirtualTurnCounts(100)>0);
    TouchOverlay_FingerUp(24,false);TouchOverlay_FingerUp(25,false);TouchOverlay_Pump();
    cfg.swap_sticks=false;CHECK(TouchConfig_Set(&cfg));
    TouchOverlay_SetContext(TOUCH_CONTEXT_MENU);TouchOverlay_Pump();CHECK(CT_VirtualTurnCounts(100)==0);
    TouchOverlay_SetContext(TOUCH_CONTEXT_GAMEPLAY);
    TouchOverlay_ClearAll();cfg=DefaultTouch();CHECK(TouchConfig_Set(&cfg));
}
static bool TapControl(w3r_finger_id finger,int role)
{
    float x,y,r;
    if(!TouchOverlay_ControlBounds(role,&x,&y,&r)) return false;
    TouchOverlay_FingerDown(finger,x/960.0f,y/720.0f);
    return TouchOverlay_FingerHeld(finger);
}
static void DragControl(w3r_finger_id finger,int role,float nx,float ny)
{
    float x,y,r;CHECK(TouchOverlay_ControlBounds(role,&x,&y,&r));
    TouchOverlay_FingerDown(finger,x/960.0f,y/720.0f);
    TouchOverlay_FingerMove(finger,nx,ny);
    TouchOverlay_FingerUp(finger,false);
}
static bool SameLayout(const touch_config *a,const touch_config *b)
{
    if(a->scale!=b->scale) return false;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i)
        if(a->control[i].x!=b->control[i].x || a->control[i].y!=b->control[i].y ||
           a->control[i].scale!=b->control[i].scale) return false;
    return true;
}
static void Virtual(void)
{
    CT_Clear();
    CHECK(!CT_Down(CT_FORWARD) && !CT_Down(CT_BACK) &&
          !CT_Down(CT_STRAFE_LEFT) && !CT_Down(CT_STRAFE_RIGHT) && !CT_Down(CT_FIRE));
    ct_virtual_state state;memset(&state,0,sizeof(state));
    state.deadzone=0.3f;state.move_y=1.0f;
    CT_VirtualSet(0,&state);
    ct_virtual_move move;CT_VirtualMove(&move);
    CHECK(move.forward>0.99f && move.strafe==0.0f && !CT_Down(CT_FORWARD));
    CT_VirtualClear(0);CT_VirtualMove(&move);CHECK(move.forward==0.0f);
    state.move_y= -1.0f;state.move_x=1.0f;state.buttons=CT_VFIRE|CT_VUSE|CT_VRUN;
    CT_VirtualSet(1,&state);CT_VirtualMove(&move);
    CHECK(move.forward< -0.7f && move.strafe>0.7f &&
          sqrtf(move.forward*move.forward+move.strafe*move.strafe)<=1.001f &&
          CT_Down(CT_FIRE) && CT_Down(CT_USE) && CT_Down(CT_RUN));
    /* Gamepad D-pad directions are digital; analogue axes never masquerade
       as full-speed digital presses. */
    state.buttons=CT_VFORWARD|CT_VSTRAFE_RIGHT;state.move_x=state.move_y=0.0f;
    CT_VirtualSet(1,&state);
    CHECK(CT_Down(CT_FORWARD) && CT_Down(CT_STRAFE_RIGHT) && !CT_Down(CT_BACK));
    /* A dominant analogue source wins; adding two sources cannot speed up. */
    memset(&state,0,sizeof(state));state.deadzone=0.3f;state.move_y=0.5f;
    CT_VirtualSet(0,&state);
    memset(&state,0,sizeof(state));state.deadzone=0.3f;state.move_x=1.0f;state.move_y=1.0f;
    CT_VirtualSet(1,&state);CT_VirtualMove(&move);
    CHECK(move.forward>0.0f && move.strafe>0.0f &&
          sqrtf(move.forward*move.forward+move.strafe*move.strafe)<=1.001f);
    state.move_y= -1.0f;state.move_x= -1.0f;
    CT_VirtualSet(1,&state);CT_VirtualMove(&move);CHECK(move.forward<0.0f && move.strafe<0.0f);
    CT_VirtualClear(0);CT_VirtualClear(1);CT_Clear();
    /* A zero deadzone means no dead zone (F02): even a small axis produces
       proportional movement, while a full axis reaches the original maximum. */
    memset(&state,0,sizeof(state));state.deadzone=0.0f;state.move_y=0.25f;
    CT_VirtualSet(0,&state);CT_VirtualMove(&move);CHECK(move.forward>0.24f && move.forward<0.26f);CT_VirtualClear(0);
    memset(&state,0,sizeof(state));state.deadzone=0.0f;state.move_y=1.0f;
    CT_VirtualSet(0,&state);CT_VirtualMove(&move);CHECK(move.forward>0.99f);CT_VirtualClear(0);
    /* Virtual Fire and Use generate one engine make edge per press. Holding
       a level and calling Set repeatedly never fires again until release. */
    CT_Clear();memset(&state,0,sizeof(state));state.deadzone=0.3f;state.buttons=CT_VUSE|CT_VFIRE;
    CT_VirtualSet(0,&state);
    CHECK(CT_Pressed(CT_USE) && !CT_Pressed(CT_USE));
    CHECK(CT_Pressed(CT_FIRE) && !CT_Pressed(CT_FIRE));
    CT_VirtualSet(0,&state);CT_EndTic();
    CHECK(!CT_Pressed(CT_USE) && !CT_Pressed(CT_FIRE));
    state.buttons=0;CT_VirtualSet(0,&state);
    state.buttons=CT_VUSE;CT_VirtualSet(0,&state);
    CHECK(CT_Pressed(CT_USE) && !CT_Pressed(CT_USE));
    CT_Clear();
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

static int TurnDrag(int w,int h,unsigned finger,float start_x,unsigned steps,float step,bool invert)
{
    touch_config config=DefaultTouch();
    config.visibility=TOUCH_VISIBILITY_ALWAYS;config.style=TOUCH_STYLE_MODERN;
    config.sensitivity=1;config.invert=invert;
    CHECK(TouchConfig_Set(&config));
    TouchOverlay_SetLayout(w,h,0,0,w,h);TouchOverlay_SetMenuMode(false);
    TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();CT_Clear();
    TouchOverlay_FingerDown(finger,start_x,0.40f);
    CHECK(TouchOverlay_FingerHeld(finger));
    int total=0;
    for(unsigned i=0;i<steps;++i) {
        TouchOverlay_FingerMove(finger,start_x+step*(float)(i+1),0.40f);
        TouchOverlay_Pump();total+=CT_MouseTurn();
    }
    TouchOverlay_FingerUp(finger,false);
    return total;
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
    touch_config invalid=DefaultTouch();invalid.visibility=3;
    CHECK(!TouchConfig_Set(&invalid));
    touch_config extreme=DefaultTouch();
    extreme.opacity=5;extreme.size=999;extreme.deadzone=200;extreme.sensitivity=0;
    CHECK(TouchConfig_Set(&extreme));TouchConfig_Get(&config);
    CHECK(config.opacity==10 && config.size==160 && config.deadzone==85 && config.sensitivity==1);
    touch_config defaults=DefaultTouch();
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);
    CHECK(TouchOverlay_Visible());CT_Clear();

    /* Relative turn retains its sub-count remainder across presentation pumps.
       Twenty tiny drags must turn as much as one equivalent large drag, and a
       wider display must not multiply the same normalised finger motion. */
    int split=TurnDrag(960,720,1,0.60f,20,0.004f,false);
    int single=TurnDrag(960,720,1,0.60f,1,0.080f,false);
    int wide=TurnDrag(1920,1080,1,0.60f,20,0.004f,false);
    int inverted=TurnDrag(960,720,1,0.60f,20,0.004f,true);
    CHECK(split==19 && single==19 && wide==19 && inverted== -19);
    CHECK(TouchConfig_Set(&defaults));

    /* Classic reinterpretation: the stick's horizontal axis is a held
       proportional turn rate, not strafe and not a relative swipe. Its vertical
       axis can still move at the same time. */
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_ClearAll();CT_Clear();
    TouchOverlay_FingerDown(30,0.15f,0.64f);
    TouchOverlay_FingerMove(30,0.25f,0.50f);
    TouchOverlay_Pump();
    ct_virtual_move stick;CT_VirtualMove(&stick);
    CHECK(stick.forward>0.5f && stick.strafe==0.0f && CT_MouseTurn()==0);
    int held=CT_VirtualTurnCounts(35);
    CHECK(held>0 && held<=35);
    TouchOverlay_FingerUp(30,false);TouchOverlay_Pump();
    CHECK(CT_VirtualTurnCounts(35)==0);

    /* The dead zone is radial: a short diagonal stays neutral even when its
       horizontal component is nonzero, while a full forward stick with a small
       horizontal component turns proportionally. */
    TouchOverlay_FingerDown(31,0.15f,0.64f);
    TouchOverlay_FingerMove(31,0.159f,0.628f);
    TouchOverlay_Pump();CHECK(CT_VirtualTurnCounts(35)==0);
    TouchOverlay_FingerMove(31,0.159f,0.516f);
    TouchOverlay_Pump();CHECK(CT_VirtualTurnCounts(35)>0);
    TouchOverlay_FingerUp(31,false);TouchOverlay_Pump();

    /* Two fingers own independent controls simultaneously. */
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_ClearAll();CT_Clear();
    TouchOverlay_FingerDown(1,0.15f,0.64f);CHECK(TouchOverlay_FingerHeld(1));
    TouchOverlay_FingerMove(1,0.15f,0.50f);TouchOverlay_Pump();CHECK(MovingForward());
    TouchOverlay_FingerDown(2,0.89f,0.85f);TouchOverlay_Pump();CHECK(CT_Down(CT_FIRE));
    TouchOverlay_FingerUp(2,false);TouchOverlay_Pump();CT_EndTic();
    CHECK(!CT_Down(CT_FIRE) && MovingForward() && !TouchOverlay_FingerHeld(2));
    TouchOverlay_FingerUp(1,true);TouchOverlay_Pump();CHECK(!MovingForward());
    /* A repeated finger id cannot own a second control. Full-width SDL finger
       ids must not be truncated to an int-sized slot key. */
    const SDL_FingerID wide_id=(SDL_FingerID)UINT64_C(0x1abcdef012345678);
    TouchOverlay_FingerDown(wide_id,0.89f,0.85f);TouchOverlay_FingerDown(wide_id,0.89f,0.85f);
    TouchOverlay_Pump();CHECK(TouchOverlay_FingerHeld(wide_id) && CT_Down(CT_FIRE));
    TouchOverlay_FingerUp(wide_id,true);TouchOverlay_Pump();CT_EndTic();CHECK(!CT_Down(CT_FIRE));

    /* A second finger on the same control is aggregated, and taking the first
       away cannot strand the other finger's held action. */
    TouchOverlay_FingerDown(3,0.15f,0.64f);
    TouchOverlay_FingerDown(4,0.15f,0.64f);
    TouchOverlay_FingerMove(4,0.15f,0.50f);TouchOverlay_Pump();CHECK(MovingForward());
    TouchOverlay_FingerUp(3,false);TouchOverlay_Pump();CHECK(MovingForward());
    TouchOverlay_FingerUp(4,false);TouchOverlay_Pump();CHECK(!MovingForward());

    /* Changing visibility clears held controls and queued UI edges. */
    TouchOverlay_FingerDown(9,0.89f,0.85f);CHECK(TouchOverlay_FingerHeld(9));
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));
    TouchOverlay_Pump();CT_EndTic();CHECK(!TouchOverlay_FingerHeld(9) && !CT_Down(CT_FIRE));
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);

    /* Visible menu controls map to original menu actions; no gameplay action
       survives a menu pump. A tap outside them still reaches original pixels. */
    TouchOverlay_SetMenuMode(true);TouchOverlay_ClearAll();CT_Clear();
    CHECK(TapControl(20,W3R_TOUCH_FIRE)); /* fire = confirm */
    CHECK(!CT_Down(CT_FIRE) && !CT_Pressed(CT_FIRE));
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_CONFIRM)!=0);
    TouchOverlay_FingerUp(20,false);
    CHECK(TapControl(21,W3R_TOUCH_USE)); /* interact = back */
    CHECK(!CT_Down(CT_USE) && !CT_Pressed(CT_USE));
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_BACK)!=0);
    TouchOverlay_FingerUp(21,false);
    float menu_x,menu_y,menu_r;
    CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_MOVE,&menu_x,&menu_y,&menu_r));
    CHECK(TapControl(22,W3R_TOUCH_MOVE));
    TouchOverlay_FingerMove(22,menu_x/960.0f,(menu_y-menu_r)/720.0f);TouchOverlay_Pump();
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_UP)!=0);
    CHECK(!CT_Down(CT_FORWARD) && !CT_Down(CT_FIRE) && CT_MouseTurn()==0);
    TouchOverlay_FingerUp(22,false);TouchOverlay_Pump();
    /* Each arrow also works as a direct press, without a joystick drag. */
    const float offsets[4][2]={{0.0f,-0.75f},{0.0f,0.75f},{-0.75f,0.0f},{0.75f,0.0f}};
    const unsigned directions[4]={W3R_UI_UP,W3R_UI_DOWN,W3R_UI_LEFT,W3R_UI_RIGHT};
    for(unsigned i=0;i<4;++i) {
        TouchOverlay_FingerDown(100+i,(menu_x+offsets[i][0]*menu_r)/960.0f,
                                (menu_y+offsets[i][1]*menu_r)/720.0f);
        TouchOverlay_Pump();CHECK(TouchOverlay_ConsumeUI(NULL)==directions[i]);
        TouchOverlay_FingerUp(100+i,false);TouchOverlay_Pump();
        CHECK(TouchOverlay_ConsumeUI(NULL)==0 && !CT_Down(CT_FIRE));
    }
    for(unsigned i=0;i<2;++i) {
        TouchOverlay_FingerDown(110+i,menu_x/960.0f,(menu_y-0.75f*menu_r)/720.0f);
        TouchOverlay_FingerUp(110+i,false);
        CHECK(TouchOverlay_ConsumeUI(NULL)==W3R_UI_UP);
    }
    TouchOverlay_FingerDown(23,0.40f,0.91f); /* weapon cycle is gameplay-only */
    CHECK(TouchOverlay_ConsumeUI(NULL)==0);
    TouchOverlay_FingerUp(23,false);
    TouchOverlay_FingerDown(4,0.5f,0.5f);
    float nx= -1.0f,ny= -1.0f;
    CHECK(TouchOverlay_ConsumeTap(&nx,&ny) && nx>0.49f && nx<0.51f && ny>0.49f && ny<0.51f);
    CHECK(!TouchOverlay_ConsumeTap(&nx,&ny));
    TouchOverlay_FingerUp(4,false);TouchOverlay_SetMenuMode(false);

    /* Workshop keeps gameplay controls but forwards taps outside them. */
    TouchOverlay_SetTapPassthrough(true);TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(24,0.5f,0.5f);
    CHECK(TouchOverlay_ConsumeTap(&nx,&ny) && nx>0.49f && nx<0.51f);
    CHECK(!TouchOverlay_ConsumeTap(&nx,&ny));
    TouchOverlay_FingerUp(24,false);
    TouchOverlay_SetTapPassthrough(false);TouchOverlay_ClearAll();

    /* Manual Off keeps a visible recovery hotspot; controller hand-off does
       not leave an arbitrary hidden navigation region. */
    config.visibility=TOUCH_VISIBILITY_HIDDEN;CHECK(TouchConfig_Set(&config));TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(5,0.07f,0.07f);
    CHECK((TouchOverlay_ConsumeUI(NULL)&W3R_UI_MENU)!=0);
    TouchOverlay_FingerUp(5,false);
    TouchOverlay_FingerDown(6,0.5f,0.5f);CHECK(TouchOverlay_ConsumeUI(NULL)==0);
    TouchOverlay_FingerUp(6,false);TouchOverlay_ClearAll();
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_SetControllerCount(0);
    TouchOverlay_FingerDown(7,0.40f,0.91f); /* one forward weapon cycle */
    unsigned weapon=99;unsigned ui=TouchOverlay_ConsumeUI(&weapon);
    CHECK((ui&W3R_UI_WEAPON_NEXT)!=0 && weapon==0);
    TouchOverlay_FingerUp(7,false);
    TouchOverlay_FingerDown(8,0.94f,0.08f); /* menu edge, no weapon */
    ui=TouchOverlay_ConsumeUI(&weapon);
    CHECK((ui&W3R_UI_MENU)!=0 && weapon==0);
    TouchOverlay_FingerUp(8,false);TouchOverlay_ClearAll();
}

static void GeometryFor(int w,int h)
{
    /* A global scale change must be validated as a complete layout, not one
       control at a time. The canonical five-control layout stays reachable. */
    touch_config scaled=DefaultTouch();scaled.scale=160;
    CHECK(TouchConfig_Set(&scaled));
    TouchOverlay_SetLayout(w,h,0,0,w,h);TouchOverlay_SetMenuMode(false);TouchOverlay_ClearAll();
    touch_config current;TouchConfig_Get(&current);
    CHECK(current.scale==160 && TouchOverlay_LayoutValid(&current));
    static const int roles[]={W3R_TOUCH_MOVE,W3R_TOUCH_FIRE,W3R_TOUCH_USE,
        W3R_TOUCH_WEAPON,W3R_TOUCH_MENU,W3R_TOUCH_CAMERA};
    float x[TOUCH_LAYOUT_COUNT],y[TOUCH_LAYOUT_COUNT],r[TOUCH_LAYOUT_COUNT];
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        CHECK(TouchOverlay_ControlBounds(roles[i],&x[i],&y[i],&r[i]));
        CHECK(x[i]-r[i]>= -0.01f && y[i]-r[i]>= -0.01f &&
              x[i]+r[i]<=(float)w+0.01f && y[i]+r[i]<=(float)h+0.01f);
    }
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) for(unsigned j=i+1;j<TOUCH_LAYOUT_COUNT;++j) {
        float dx=x[i]-x[j],dy=y[i]-y[j],sum=r[i]+r[j];
        CHECK(dx*dx+dy*dy+0.01f>=sum*sum*0.5625f);
    }
    /* An explicit overlapping snapshot is rejected without mutating live
       settings, so editor candidates cannot rely on stale global state. */
    touch_config overlap=current;
    overlap.control[TOUCH_LAYOUT_FIRE].x=overlap.control[TOUCH_LAYOUT_MOVE].x;
    overlap.control[TOUCH_LAYOUT_FIRE].y=overlap.control[TOUCH_LAYOUT_MOVE].y;
    CHECK(!TouchOverlay_LayoutValid(&overlap));
    touch_config live;TouchConfig_Get(&live);
    CHECK(TouchOverlay_LayoutValid(&live) &&
          live.control[TOUCH_LAYOUT_FIRE].x==current.control[TOUCH_LAYOUT_FIRE].x);
    /* Disabled and scheme-inactive controls do not reserve touch space, so a
       deliberate overlap with an inactive control is not a false conflict. */
    touch_config inactive=current;
    inactive.control[TOUCH_LAYOUT_FIRE].x=inactive.control[TOUCH_LAYOUT_MOVE].x;
    inactive.control[TOUCH_LAYOUT_FIRE].y=inactive.control[TOUCH_LAYOUT_MOVE].y;
    inactive.control[TOUCH_LAYOUT_FIRE].enabled=false;
    CHECK(TouchOverlay_LayoutValid(&inactive));
    inactive.control[TOUCH_LAYOUT_FIRE].enabled=true;
    CHECK(!TouchOverlay_LayoutValid(&inactive));
    /* Legacy/swipe hides the strafe stick, so its position cannot conflict. */
    inactive.aim_scheme=1;
    inactive.control[TOUCH_LAYOUT_STRAFE].x=inactive.control[TOUCH_LAYOUT_FIRE].x;
    inactive.control[TOUCH_LAYOUT_STRAFE].y=inactive.control[TOUCH_LAYOUT_FIRE].y;
    inactive.control[TOUCH_LAYOUT_FIRE].enabled=false;
    CHECK(TouchOverlay_LayoutValid(&inactive));
    inactive.aim_scheme=0;
    inactive.control[TOUCH_LAYOUT_FIRE].enabled=true;
    CHECK(!TouchOverlay_LayoutValid(&inactive));
    /* Menu validation only reserves D-pad/confirm/back. */
    touch_config menu=DefaultTouch();menu.aim_scheme=0;
    menu.control[TOUCH_LAYOUT_WEAPON].x=menu.control[TOUCH_LAYOUT_MOVE].x;
    menu.control[TOUCH_LAYOUT_WEAPON].y=menu.control[TOUCH_LAYOUT_MOVE].y;
    menu.control[TOUCH_LAYOUT_STRAFE].x=menu.control[TOUCH_LAYOUT_FIRE].x;
    menu.control[TOUCH_LAYOUT_STRAFE].y=menu.control[TOUCH_LAYOUT_FIRE].y;
    CHECK(TouchOverlay_LayoutValidMenu(&menu));
    menu.control[TOUCH_LAYOUT_USE].x=menu.control[TOUCH_LAYOUT_MOVE].x;
    menu.control[TOUCH_LAYOUT_USE].y=menu.control[TOUCH_LAYOUT_MOVE].y;
    CHECK(!TouchOverlay_LayoutValidMenu(&menu));
    menu.control[TOUCH_LAYOUT_USE].enabled=false;
    CHECK(TouchOverlay_LayoutValidMenu(&menu));
}
static void OverlayGeometry(void)
{
    GeometryFor(640,360);   /* narrow landscape */
    GeometryFor(960,720);   /* Classic 4:3 */
    GeometryFor(1920,1080); /* Enhanced 16:9 */
    GeometryFor(2560,1080); /* ultrawide */
    GeometryFor(1280,800);  /* tablet */
    touch_config defaults=DefaultTouch();
    CHECK(TouchConfig_Set(&defaults));
    CHECK(VL_Startup());
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetMenuMode(false);
    TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();
    CHECK(TouchOverlay_Visible());
    uint32_t before=Hash(framebuffer,VL_PIXELS);
    CHECK(VW_UpdateScreen());
    CHECK(TouchOverlay_TestIconsReady());
    int logical_w=0,logical_h=0,cached_w=0,cached_h=0,cached_mode=0;
    SDL_RendererLogicalPresentation mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    int window_count=0;SDL_Window **windows=SDL_GetWindows(&window_count);
    CHECK(windows && window_count==1);
    SDL_Renderer *presenter=SDL_GetRenderer(windows[0]);SDL_free(windows);
    CHECK(presenter && SDL_GetRenderLogicalPresentation(presenter,&logical_w,&logical_h,&mode));
    VL_TestAppliedPresentation(&cached_w,&cached_h,&cached_mode);
    CHECK(logical_w==cached_w && logical_h==cached_h && (int)mode==cached_mode);
    CHECK(mode!=SDL_LOGICAL_PRESENTATION_DISABLED && logical_w>0 && logical_h>0);
    CHECK(Hash(framebuffer,VL_PIXELS)==before);
    /* An SDL surface/view reset can clear the renderer view behind the game's
       presentation cache. The composition pass must restore the cached mode,
       not silently preserve the reset state. */
    CHECK(SDL_SetRenderLogicalPresentation(presenter,0,0,SDL_LOGICAL_PRESENTATION_DISABLED));
    TouchOverlay_ReleaseResources();CHECK(!TouchOverlay_TestIconsReady());
    CHECK(VW_UpdateScreen());
    CHECK(TouchOverlay_TestIconsReady());
    logical_w=logical_h=cached_w=cached_h=cached_mode=0;
    mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    CHECK(SDL_GetRenderLogicalPresentation(presenter,&logical_w,&logical_h,&mode));
    VL_TestAppliedPresentation(&cached_w,&cached_h,&cached_mode);
    CHECK(logical_w==cached_w && logical_h==cached_h && (int)mode==cached_mode);
    CHECK(mode!=SDL_LOGICAL_PRESENTATION_DISABLED && logical_w>0 && logical_h>0);
    /* Enhanced configuration must not lose logical presentation after the
       overlay pass, even while the original menus are on screen. */
    display_settings display;CHECK(VL_DisplayGet(&display));
    display.high_resolution=true;display.render_width=1280;display.render_height=720;
    display.aspect=2;display.integer=false;display.smooth=false;
    CHECK(VL_DisplaySet(&display));
    CHECK(VW_UpdateScreen());
    logical_w=logical_h=cached_w=cached_h=cached_mode=0;
    mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    CHECK(SDL_GetRenderLogicalPresentation(presenter,&logical_w,&logical_h,&mode));
    VL_TestAppliedPresentation(&cached_w,&cached_h,&cached_mode);
    CHECK(logical_w==cached_w && logical_h==cached_h && (int)mode==cached_mode);
    CHECK(mode!=SDL_LOGICAL_PRESENTATION_DISABLED && logical_w>0 && logical_h>0);
    CHECK(Hash(framebuffer,VL_PIXELS)==before);
    VL_Shutdown();
    CHECK(TouchConfig_Set(&defaults));
}
static void TouchArena(void)
{
    InitObjects();doornum=0;ResetPushwalls();
    for(int x=0;x<64;++x) for(int y=0;y<64;++y) {
        tilemap[x][y]=(uint8_t)((!x || !y || x==63 || y==63)?1:0);
        areaMap[x][y]=0;
    }
    player.x=player.y=10*TILEGLOBAL+TILEGLOBAL/2;player.tilex=player.tiley=10;player.angle=0;
    player.areanumber=0;player.flags=0;ResetMovement();IN_ClearKeysDown();
}
static void TouchGameplay(const char *data,const char *slots)
{
    MM_Startup();CHECK(CA_Startup(data));CHECK(VL_SetPalette(gamepal,768));CHECK(Save_SetDirectory(slots));
    touch_config defaults=DefaultTouch();
    CHECK(TouchConfig_Set(&defaults));
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetMenuMode(false);
    TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();
    uint64_t ticks=0;
    CT_Reset(CT_CLASSIC);CHECK(GameStart(ticks));TouchArena();
    /* Classic stick right is a held analogue turn. Ten presentation pumps do
       not multiply it; GameStep converts the held rate exactly once. */
    TouchOverlay_FingerDown(1,0.15f,0.64f);
    for(unsigned i=0;i<10;++i) {
        TouchOverlay_FingerMove(1,0.15f+0.01f*(float)(i+1),0.64f);TouchOverlay_Pump();
    }
    TouchOverlay_FingerUp(1,false);
    CHECK(GameStep(++ticks));CHECK(player.angle>340 && player.angle<360);

    touch_config modern=DefaultTouch();modern.style=TOUCH_STYLE_MODERN;
    CHECK(TouchConfig_Set(&modern));TouchOverlay_ClearAll();
    CT_Reset(CT_MODERN);CHECK(GameStart(ticks));TouchArena();
    /* Modern turns only from an unoccupied gameplay-surface swipe. */
    TouchOverlay_FingerDown(2,0.60f,0.40f);
    for(unsigned i=0;i<10;++i) {
        TouchOverlay_FingerMove(2,0.60f+0.01f*(float)(i+1),0.40f);TouchOverlay_Pump();
    }
    TouchOverlay_FingerUp(2,false);
    CHECK(GameStep(++ticks));CHECK(player.angle>340 && player.angle<360);
    CHECK(TouchConfig_Set(&defaults));TouchOverlay_ClearAll();

    /* One Classic stick can move and turn while another finger fires in the
       same simulation tic, without a strafe channel or swipe region. */
    CT_Reset(CT_CLASSIC);CHECK(GameStart(ticks));TouchArena();
    int32_t start_x=player.x;
    TouchOverlay_FingerDown(3,0.15f,0.64f);
    TouchOverlay_FingerMove(3,0.25f,0.50f);
    TouchOverlay_FingerDown(4,0.89f,0.85f);
    TouchOverlay_Pump();
    ct_virtual_move move;CT_VirtualMove(&move);
    CHECK(move.forward>0.0f && move.strafe==0.0f && CT_Down(CT_FIRE));
    CHECK(GameStep(++ticks));CHECK(player.x!=start_x && player.angle>340 && player.angle<360);
    TouchOverlay_ClearAll();GameStop();CA_Shutdown();MM_Shutdown();CHECK(!MM_TotalBytes());
}
static void UseArena(unsigned lock)
{
    TouchArena();
    playstate=ex_playing;
    gamestate.died=false;gamestate.victoryflag=false;gamestate.attackframe=0;
    gamestate.keys=0;gamestate.secretcount=0;
    tilemap[11][10]=128U;
    memset(&doorobjlist[0],0,sizeof(doorobjlist[0]));
    doorobjlist[0].x=11;doorobjlist[0].y=10;
    doorobjlist[0].lock=lock;doorobjlist[0].action=dr_closed;
    doornum=1;
    staticblock[11][10]=false;
}
static void TouchUse(const char *data,const char *slots)
{
    uint64_t ticks=0;
    touch_config defaults=DefaultTouch();
    MM_Startup();CHECK(CA_Startup(data));CHECK(VL_SetPalette(gamepal,768));CHECK(Save_SetDirectory(slots));
    CHECK(TouchConfig_Set(&defaults));
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetMenuMode(false);
    TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();
    CT_Reset(CT_CLASSIC);CHECK(GameStart(ticks));

    /* The whole door path is the production one: overlay ownership, a virtual
       rising edge, CT_Pressed(CT_USE), then the original Cmd_Use(). */
    UseArena(0);
    CHECK(TapControl(1,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_opening);
    TouchOverlay_FingerUp(1,false);TouchOverlay_ClearAll();CT_Clear();

    doorobjlist[0].action=dr_open;doorobjlist[0].position=65535;
    CHECK(TapControl(2,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_closing);
    TouchOverlay_FingerUp(2,false);TouchOverlay_ClearAll();CT_Clear();

    /* A locked door obeys the original key inventory, with no touch-side rule. */
    UseArena(1);
    CHECK(TapControl(3,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_closed);
    TouchOverlay_FingerUp(3,false);TouchOverlay_ClearAll();CT_Clear();
    gamestate.keys=1;
    CHECK(TapControl(4,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_opening);
    TouchOverlay_FingerUp(4,false);TouchOverlay_ClearAll();CT_Clear();

    /* Pushwalls use the same contextual action and original simulation state. */
    UseArena(0);
    tilemap[11][10]=2;pushable[11][10]=true;
    CHECK(TapControl(5,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(pwallstate==1 && tilemap[12][10]==2 && tilemap[11][10]==(2U|0xc0U) &&
          gamestate.secretcount==1 && !pushable[11][10]);
    TouchOverlay_ClearAll();CT_Clear();

    /* Moving, firing and swiping in the same tic must not suppress Use. */
    UseArena(0);
    int32_t start_x=player.x;
    CHECK(TapControl(6,W3R_TOUCH_MOVE));
    TouchOverlay_FingerMove(6,0.15f,0.50f);
    CHECK(TapControl(7,W3R_TOUCH_FIRE));
    CHECK(TapControl(8,W3R_TOUCH_USE));
    /* Keep the existing Move finger and add horizontal stick turn: no swipe
       rectangle is needed for a simultaneous turn. */
    TouchOverlay_FingerMove(6,0.25f,0.50f);
    TouchOverlay_Pump();
    CHECK(MovingForward() && CT_Down(CT_FIRE));
    CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_opening && player.x!=start_x && player.angle!=0);
    TouchOverlay_ClearAll();CT_Clear();

    /* A held button makes exactly one edge. Later pumps and tics must not
       toggle the door again until the finger is released and pressed anew. */
    UseArena(0);
    doorobjlist[0].action=dr_open;doorobjlist[0].position=65535;
    CHECK(TapControl(10,W3R_TOUCH_USE));
    TouchOverlay_Pump();TouchOverlay_Pump();TouchOverlay_Pump();
    CHECK(GameStep(++ticks));CHECK(doorobjlist[0].action==dr_closing);
    TouchOverlay_Pump();CHECK(GameStep(++ticks));CHECK(doorobjlist[0].action==dr_closing);
    TouchOverlay_FingerUp(10,false);TouchOverlay_ClearAll();CT_Clear();

    /* A quick press and release between presentation pumps is latched; a
       cancelled touch is discarded. */
    UseArena(0);
    CHECK(TapControl(11,W3R_TOUCH_USE));
    TouchOverlay_FingerUp(11,false);
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_opening);
    TouchOverlay_ClearAll();CT_Clear();
    UseArena(0);
    CHECK(TapControl(12,W3R_TOUCH_USE));
    TouchOverlay_FingerUp(12,true);
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(doorobjlist[0].action==dr_closed);
    TouchOverlay_ClearAll();CT_Clear();

    /* In menus the same control is Back, never a gameplay Use edge. */
    UseArena(0);TouchOverlay_SetMenuMode(true);
    CHECK(TapControl(13,W3R_TOUCH_USE));
    TouchOverlay_Pump();
    unsigned ui=TouchOverlay_ConsumeUI(NULL);
    ct_virtual_move move;CT_VirtualMove(&move);
    CHECK((ui&W3R_UI_BACK)!=0 && !CT_Pressed(CT_USE) && !CT_Down(CT_FIRE));
    CHECK(move.forward==0.0f && move.strafe==0.0f && doorobjlist[0].action==dr_closed);
    TouchOverlay_SetMenuMode(false);TouchOverlay_ClearAll();CT_Clear();

    /* Layout editing pauses every gamepad and touch action, including edges
       already generated by a device before the pump. */
    UseArena(0);TouchOverlay_ConnectEditor();TouchEditor_Enter();
    CHECK(TouchEditor_Available() && TouchEditor_Active());
    TouchEditor_Select(TOUCH_LAYOUT_USE);
    float ex,ey,er;CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_USE,&ex,&ey,&er));
    TouchOverlay_FingerDown(14,ex/960.0f,ey/720.0f);
    CHECK(!TouchOverlay_FingerHeld(14)); /* editing captures no gameplay source */
    ct_virtual_state pad;memset(&pad,0,sizeof(pad));
    pad.deadzone=0.3f;pad.move_y=1.0f;pad.buttons=CT_VFIRE|CT_VUSE;
    CT_VirtualSet(1,&pad);
    VirtualInput_Pump();
    CT_VirtualMove(&move);
    CHECK(!CT_Pressed(CT_USE) && !CT_Pressed(CT_FIRE) && !CT_Down(CT_FIRE));
    CHECK(move.forward==0.0f && move.strafe==0.0f && TouchOverlay_ConsumeUI(NULL)==0);
    CHECK(doorobjlist[0].action==dr_closed);
    TouchEditor_Cancel();CHECK(!TouchEditor_Active());
    TouchOverlay_ClearAll();CT_Clear();

    /* Elevators are the final contextual case: entering intermission ends the
       gameplay pass cleanly. */
    UseArena(0);tilemap[11][10]=21;
    CHECK(TapControl(15,W3R_TOUCH_USE));
    TouchOverlay_Pump();CHECK(GameStep(++ticks));
    CHECK(tilemap[11][10]==22 && playstate!=ex_playing);

    TouchOverlay_ClearAll();GameStop();CA_Shutdown();MM_Shutdown();CHECK(!MM_TotalBytes());
    CHECK(TouchConfig_Set(&defaults));
}
static void MenuPulse(unsigned scan)
{
    IN_MenuKeyEvent(scan,true);IN_MenuKeyEvent(scan,false);
    CHECK(HandleControlsMenu()>=0);IN_ClearKeysDown();
}
static void TouchMenu(const char *data)
{
    MM_Startup();CHECK(CA_Startup(data));CHECK(VL_SetPalette(gamepal,768));CHECK(VL_Startup());
    touch_config defaults=DefaultTouch();
    CHECK(TouchConfig_Set(&defaults));
    IN_ClearKeysDown();ResetMenuCursor(0);CHECK(BeginControlsMenu());
    MenuPulse(sc_DownArrow);MenuPulse(sc_Enter);
    for(unsigned i=0;i<6;++i) MenuPulse(sc_DownArrow);
    MenuPulse(sc_Enter);CHECK(ControllerUI_Active());ControllerUI_Close();
    ControllerSetup_Connect(NULL); /* Exercise legacy fallback without a platform panel. */
    IN_ClearKeysDown();ResetMenuCursor(0);CHECK(BeginControlsMenu());
    MenuPulse(sc_DownArrow); /* Customize controls */
    MenuPulse(sc_Enter);     /* options page */
    for(unsigned i=0;i<6;++i) MenuPulse(sc_DownArrow); /* Touch controls row */
    MenuPulse(sc_Enter);     /* Android touch page */
    CHECK(DrawControlsMenu());
    MenuPulse(sc_RightArrow);                  /* Overlay = Always */
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Control Style = Modern */
    MenuPulse(sc_DownArrow);MenuPulse(sc_DownArrow);  /* skip Edit Touch Layout */
    MenuPulse(sc_RightArrow);                         /* Opacity 30 */
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Control Scale 105 */
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Turn Sensitivity 11 */
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Dead zone 20 */
    MenuPulse(sc_DownArrow);MenuPulse(sc_Enter);      /* Invert on */
    touch_config touch;TouchConfig_Get(&touch);
    CHECK(touch.visibility==TOUCH_VISIBILITY_ALWAYS && touch.style==TOUCH_STYLE_MODERN &&
          touch.opacity==30 && touch.scale==105 && touch.deadzone==20 &&
          touch.sensitivity==11 && touch.invert);
    MenuPulse(sc_Escape);MenuPulse(sc_Escape);
    CHECK(TouchConfig_Set(&defaults));
    VL_Shutdown();CA_Shutdown();MM_Shutdown();CHECK(!MM_TotalBytes());
}
static void LayoutEditor(const char *data)
{
    touch_config baseline;TouchConfig_Defaults(&baseline);
    touch_config current;
    MM_Startup();CHECK(CA_Startup(data));CHECK(VL_SetPalette(gamepal,768));CHECK(VL_Startup());
    ControllerSetup_Connect(NULL); /* Exercise legacy fallback without a platform panel. */
    CHECK(TouchConfig_Set(&baseline));
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetMenuMode(true);TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();
    IN_ClearKeysDown();ResetMenuCursor(0);CHECK(BeginControlsMenu());
    MenuPulse(sc_DownArrow);MenuPulse(sc_Enter); /* Customize controls -> options */
    for(unsigned i=0;i<6;++i) MenuPulse(sc_DownArrow); /* Touch overlay row */
    MenuPulse(sc_Enter);                         /* Android touch settings */
    CHECK(DrawControlsMenu());
    for(unsigned i=0;i<2;++i) MenuPulse(sc_DownArrow); /* Edit Touch Layout */
    MenuPulse(sc_Enter);
    CHECK(TouchEditor_Available() && TouchEditor_Active());
    CHECK(DrawControlsMenu());

    /* Selection, drag, size, opacity preview, handedness and nudge all pass
       through the original menu and the shared overlay geometry. */
    for(unsigned i=0;i<TOUCH_LAYOUT_USE;++i) MenuPulse(sc_RightArrow);
    CHECK(TouchEditor_Selection()==TOUCH_LAYOUT_USE);
    DragControl(1,W3R_TOUCH_USE,0.64f,0.80f);
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].x>=638 && current.control[TOUCH_LAYOUT_USE].x<=642);
    CHECK(current.control[TOUCH_LAYOUT_USE].y>=798 && current.control[TOUCH_LAYOUT_USE].y<=802);

    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Size */
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].scale==110);
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Opacity preview */
    TouchConfig_Get(&current);
    CHECK(current.opacity==baseline.opacity+5);
    MenuPulse(sc_DownArrow);MenuPulse(sc_RightArrow); /* Handedness */
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_MOVE].x==850 && current.control[TOUCH_LAYOUT_USE].x==360 &&
          current.control[TOUCH_LAYOUT_MENU].x==60);
    MenuPulse(sc_DownArrow); /* Move left */
    unsigned before_x=current.control[TOUCH_LAYOUT_USE].x;
    MenuPulse(sc_Enter);
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].x==before_x-20U);

    /* Reset restores the canonical layout while leaving tuning alone. */
    TouchEditor_Reset();
    TouchConfig_Get(&current);
    CHECK(SameLayout(&current,&baseline) && current.opacity==baseline.opacity+5);
    TouchEditor_Select(TOUCH_LAYOUT_USE); /* Reset returns selection to Move. */
    TouchEditor_Size(1);
    TouchEditor_Nudge(1,0);
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].scale==110 &&
          current.control[TOUCH_LAYOUT_USE].x==baseline.control[TOUCH_LAYOUT_USE].x+20U);

    /* Save applies the snapshot by ending edit mode; the settings page keeps
       the live configuration. */
    for(unsigned i=4;i<8;++i) MenuPulse(sc_DownArrow);
    MenuPulse(sc_Enter);
    CHECK(!TouchEditor_Active());
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].scale==110 &&
          current.control[TOUCH_LAYOUT_USE].x==baseline.control[TOUCH_LAYOUT_USE].x+20U &&
          current.opacity==baseline.opacity+5);
    CHECK(DrawControlsMenu());

    /* Cancel restores the edit entry snapshot, including size changes. */
    MenuPulse(sc_Enter);CHECK(TouchEditor_Active());
    TouchEditor_Select(TOUCH_LAYOUT_USE);
    TouchEditor_Size(1);
    TouchConfig_Get(&current);CHECK(current.control[TOUCH_LAYOUT_USE].scale==120);
    MenuPulse(sc_UpArrow); /* row 0 wraps to Cancel */
    MenuPulse(sc_Enter);
    CHECK(!TouchEditor_Active());
    TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].scale==110);

    /* The regular touch page Reset only clears layout, not tuning. */
    for(unsigned i=0;i<6;++i) MenuPulse(sc_DownArrow); /* row 8: Reset */
    MenuPulse(sc_Enter);
    TouchConfig_Get(&current);
    CHECK(SameLayout(&current,&baseline) && current.opacity==baseline.opacity+5);

    /* A lifecycle clear abandons an in-progress edit and restores its snapshot. */
    for(unsigned i=0;i<6;++i) MenuPulse(sc_UpArrow); /* back to Edit Touch Layout */
    MenuPulse(sc_Enter);CHECK(TouchEditor_Active());
    TouchEditor_Select(TOUCH_LAYOUT_USE);
    TouchEditor_Size(1);
    VirtualInput_Clear();
    CHECK(!TouchEditor_Active());
    TouchConfig_Get(&current);
    CHECK(SameLayout(&current,&baseline) && current.opacity==baseline.opacity+5);
    CHECK(HandleControlsMenu()>=0);
    CHECK(DrawControlsMenu());

    /* The original in-game editor has touchable save and cancel controls. */
    TouchEditor_Enter();CHECK(TouchEditor_Active());
    TouchEditor_Select(TOUCH_LAYOUT_USE);TouchEditor_Size(1);
    TouchOverlay_FingerDown(70,0.60f,0.09f);
    CHECK(!TouchEditor_Active());TouchConfig_Get(&current);
    CHECK(SameLayout(&current,&baseline));
    TouchEditor_Enter();CHECK(TouchEditor_Active());
    TouchEditor_Select(TOUCH_LAYOUT_USE);TouchEditor_Size(1);
    TouchOverlay_FingerDown(71,0.40f,0.09f);
    CHECK(!TouchEditor_Active());TouchConfig_Get(&current);
    CHECK(current.control[TOUCH_LAYOUT_USE].scale==110);

    TouchOverlay_SetMenuMode(false);
    CHECK(TouchConfig_Set(&baseline));
    VL_Shutdown();CA_Shutdown();MM_Shutdown();CHECK(!MM_TotalBytes());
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
    /* Remapping captures SDL semantic ids, never raw Android keycodes. */
    CHECK(Controller_GamepadButtonSource(SDL_GAMEPAD_BUTTON_SOUTH)==1);
    CHECK(Controller_GamepadButtonSource(SDL_GAMEPAD_BUTTON_DPAD_UP)==12);
    CHECK(Controller_GamepadButtonSource(SDL_GAMEPAD_BUTTON_MISC1)==16);
    CHECK(Controller_GamepadButtonSource(SDL_GAMEPAD_BUTTON_COUNT)==0);
    CHECK(Controller_Count()==0);
    unsigned weapon=99;CHECK(Controller_ConsumeUI(&weapon)==0 && weapon==0);
    Controller_HandleEvent(NULL);Controller_Pump();Controller_ClearTransientState();
    Controller_Shutdown();
    /* Exercise context transitions with an SDL virtual gamepad. */
    CHECK(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
    SDL_VirtualJoystickDesc desc;SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask=(1U<<SDL_GAMEPAD_AXIS_COUNT)-1U;
    desc.button_mask=(1U<<SDL_GAMEPAD_BUTTON_COUNT)-1U;
    SDL_JoystickID id=SDL_AttachVirtualJoystick(&desc);CHECK(id!=0);
    SDL_Joystick *stick=SDL_OpenJoystick(id);CHECK(stick);
    Controller_Init();CHECK(Controller_Count()==1 && CT_GamepadConnected());
    Controller_CaptureStart();CHECK(Controller_CaptureSource()==0);
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_DPAD_UP,true));
    SDL_UpdateJoysticks();
    SDL_Event captured;while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_CaptureSource()==12);
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_DPAD_UP,false));
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    Controller_CaptureStop();CHECK(Controller_CaptureSource()==0);
    /* F01: held-at-open input must not be assigned; a clean press after
       release is captured. Disconnect clears capture state. */
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,true));
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    Controller_CaptureStart();CHECK(Controller_CaptureSource()==0);
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_CaptureSource()==0);
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,false));
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_CaptureSource()==0);
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,true));
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_CaptureSource()==1);
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,false));
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    Controller_CaptureStop();CHECK(Controller_CaptureSource()==0);
    Controller_CaptureStart();
    SDL_CloseJoystick(stick);SDL_DetachVirtualJoystick(id);
    while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_CaptureSource()==0);
    Controller_CaptureStop();
    id=SDL_AttachVirtualJoystick(&desc);CHECK(id!=0);
    stick=SDL_OpenJoystick(id);CHECK(stick);
    SDL_UpdateJoysticks();while(SDL_PollEvent(&captured)) Controller_HandleEvent(&captured);
    CHECK(Controller_Count()==1);
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,-25000));
    SDL_UpdateJoysticks();Controller_SetGameplay(false);Controller_Pump();
    ct_virtual_move move;CT_VirtualMove(&move);CHECK(move.forward==0.0f && !CT_Down(CT_FIRE));
    Controller_SetGameplay(true);Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward==0.0f && !CT_Down(CT_FIRE));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,0));
    SDL_UpdateJoysticks();Controller_Pump();
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,-25000));
    SDL_UpdateJoysticks();Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward>0.0f && CT_Down(CT_FIRE));
    /* Hysteresis holds fire through trigger noise, then releases below threshold. */
    CT_VirtualClearEdges();
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-18000));
    SDL_UpdateJoysticks();Controller_Pump();CHECK(CT_Down(CT_FIRE));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-25000));
    SDL_UpdateJoysticks();Controller_Pump();CHECK(!CT_Down(CT_FIRE));
    /* A held menu/back button must be released before gameplay re-arms. */
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,0));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_EAST,true));
    SDL_UpdateJoysticks();Controller_SetGameplay(false);Controller_Pump();Controller_SetGameplay(true);Controller_Pump();
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));
    SDL_UpdateJoysticks();Controller_Pump();CHECK(!CT_Down(CT_FIRE));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_EAST,false));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768));
    SDL_UpdateJoysticks();Controller_Pump();
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));
    SDL_UpdateJoysticks();Controller_Pump();CHECK(CT_Down(CT_FIRE));
    Controller_ClearTransientState();CT_VirtualClearEdges();Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward==0.0f && !CT_Down(CT_FIRE));
    Controller_SetGameplay(false);Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward==0.0f && !CT_Down(CT_FIRE));
    /* Remapped game and menu actions must reach the engine and remain isolated. */
    ct_gamepad_config old_pad,remap;CT_GamepadGet(&old_pad);remap=old_pad;
    remap.game_binding[CT_PAD_FIRE]=1;remap.game_binding[CT_PAD_USE]=CT_PAD_SOURCE_RIGHT_TRIGGER;
    remap.menu_binding[CT_PAD_MENU_CONFIRM]=3;CHECK(CT_GamepadSet(&remap));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768));
    Controller_SetGameplay(false);SDL_UpdateJoysticks();Controller_Pump();
    Controller_SetGameplay(true);SDL_UpdateJoysticks();Controller_Pump();
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,true));SDL_UpdateJoysticks();Controller_Pump();
    CHECK(CT_Down(CT_FIRE) && !CT_Down(CT_USE));
    CHECK(!(Controller_ConsumeUI(NULL)&W3R_UI_CONFIRM));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_SOUTH,false));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));SDL_UpdateJoysticks();
    CT_VirtualClearEdges();Controller_Pump();CHECK(CT_Down(CT_USE) && !CT_Down(CT_FIRE));
    /* A button held while switching contexts cannot make an action edge. */
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_WEST,true));SDL_UpdateJoysticks();
    Controller_SetGameplay(false);Controller_Pump();CHECK(!(Controller_ConsumeUI(NULL)&W3R_UI_CONFIRM));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_WEST,false));SDL_UpdateJoysticks();Controller_Pump();
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_WEST,true));SDL_UpdateJoysticks();Controller_Pump();
    CHECK(Controller_ConsumeUI(NULL)&W3R_UI_CONFIRM);CHECK(!CT_Down(CT_USE));
    CHECK(SDL_SetJoystickVirtualButton(stick,SDL_GAMEPAD_BUTTON_WEST,false));SDL_UpdateJoysticks();Controller_Pump();
    /* Re-arm gameplay after the menu-context check, then verify the swap. */
    Controller_SetGameplay(true);SDL_UpdateJoysticks();Controller_Pump();
    /* Swapping takes the turn axis from the left stick and strafe from the
       right, while forward/back remains on the left stick's vertical axis. */
    ct_gamepad_config swapped=old_pad;swapped.swap_sticks=false;CHECK(CT_GamepadSet(&swapped));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTX,16384));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,-20000));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHTX,16384));
    SDL_UpdateJoysticks();Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward>0.0f && move.strafe>0.0f && CT_MouseTurn()>0);
    swapped.swap_sticks=true;CHECK(CT_GamepadSet(&swapped));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTX,-16384));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHTX,16384));
    SDL_UpdateJoysticks();Controller_Pump();CT_VirtualMove(&move);
    CHECK(move.forward>0.0f && move.strafe>0.0f && CT_MouseTurn()<0);
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTX,0));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,0));
    CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_RIGHTX,0));
    SDL_UpdateJoysticks();Controller_Pump();
    CHECK(CT_GamepadSet(&old_pad));CT_VirtualClearEdges();
    Controller_Shutdown();CHECK(!CT_GamepadConnected());SDL_CloseJoystick(stick);CHECK(SDL_DetachVirtualJoystick(id));
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

static void ControllerSetup(const char *dir)
{
    CHECK(VL_Startup()); /* Config_Save snapshots live display preferences */
    ControllerUI_Init();
    CHECK(ControllerSetup_Available());
    ControllerUI_TestReset();
    CHECK(!ControllerUI_Active());
    ControllerSetup_Open();CHECK(ControllerUI_Active());
    ControllerUI_Close();CHECK(!ControllerUI_Active());
    CHECK(ControllerUI_ConsumeSaveRequest() && !ControllerUI_ConsumeSaveRequest());

    /* A platform editor stages changes; cancel or malformed results leave
       gameplay, menu and gamepad settings unchanged. */
    controller_config_session edit;ControllerConfig_Begin(&edit);
    touch_config initial_game=edit.gameplay,initial_menu=edit.menu;
    ct_gamepad_config initial_pad=edit.gamepad;
    int pad_values[CONTROLLER_CONFIG_PAD_VALUES];
    ControllerConfig_EncodePad(&initial_pad,pad_values);
    ct_gamepad_config decoded_pad=initial_pad;
    CHECK(ControllerConfig_DecodePad(&decoded_pad,pad_values,CONTROLLER_CONFIG_PAD_VALUES));
    CHECK(decoded_pad.deadzone==initial_pad.deadzone && decoded_pad.sensitivity==initial_pad.sensitivity && decoded_pad.auto_hide==initial_pad.auto_hide);
    pad_values[0]=86;
    CHECK(!ControllerConfig_DecodePad(&decoded_pad,pad_values,CONTROLLER_CONFIG_PAD_VALUES));
    CHECK(decoded_pad.deadzone==initial_pad.deadzone);
    ControllerConfig_EncodePad(&initial_pad,pad_values);
    pad_values[2]=2;
    CHECK(!ControllerConfig_DecodePad(&decoded_pad,pad_values,CONTROLLER_CONFIG_PAD_VALUES));
    CHECK(!ControllerConfig_DecodePad(&decoded_pad,pad_values,CONTROLLER_CONFIG_PAD_VALUES-1));
    int layout_values[CONTROLLER_CONFIG_LAYOUT_VALUES];
    ControllerConfig_EncodeLayout(&initial_game,layout_values);
    touch_config decoded=initial_game;
    CHECK(ControllerConfig_DecodeLayout(&decoded,layout_values,CONTROLLER_CONFIG_LAYOUT_VALUES));
    CHECK(decoded.control[TOUCH_LAYOUT_FIRE].x==initial_game.control[TOUCH_LAYOUT_FIRE].x);
    layout_values[3]= -1;
    CHECK(!ControllerConfig_DecodeLayout(&decoded,layout_values,CONTROLLER_CONFIG_LAYOUT_VALUES));
    CHECK(decoded.control[0].x==initial_game.control[0].x);
    layout_values[3]=(int)initial_game.control[0].x;
    layout_values[7]=2;
    CHECK(!ControllerConfig_DecodeLayout(&decoded,layout_values,CONTROLLER_CONFIG_LAYOUT_VALUES));
    CHECK(!ControllerConfig_DecodeLayout(&decoded,layout_values,CONTROLLER_CONFIG_LAYOUT_VALUES-1));
    edit.gameplay.opacity=initial_game.opacity==100?95:initial_game.opacity+5;
    edit.menu.control[0].x=1001;
    CHECK(!ControllerConfig_Commit(&edit));
    touch_config unchanged;TouchConfig_Get(&unchanged);CHECK(unchanged.opacity==initial_game.opacity);
    TouchConfig_GetMenu(&unchanged);CHECK(unchanged.control[0].x==initial_menu.control[0].x);
    ControllerConfig_Cancel(&edit);CHECK(!ControllerConfig_Commit(&edit));
    ControllerConfig_Begin(&edit);
    edit.gameplay.opacity=initial_game.opacity==100?95:initial_game.opacity+5;
    edit.menu.opacity=initial_menu.opacity==100?95:initial_menu.opacity+5;
    edit.gamepad.deadzone=initial_pad.deadzone==85?80:initial_pad.deadzone+5;
    CHECK(ControllerConfig_Commit(&edit) && !ControllerConfig_Commit(&edit));
    TouchConfig_Get(&unchanged);CHECK(unchanged.opacity!=initial_game.opacity);
    TouchConfig_GetMenu(&unchanged);CHECK(unchanged.opacity!=initial_menu.opacity);
    ControllerConfig_Begin(&edit);edit.gameplay=initial_game;edit.menu=initial_menu;edit.gamepad=initial_pad;
    CHECK(ControllerConfig_Commit(&edit));

    /* Menu editor changes stage independently; cancellation and profile switching
       must leave the gameplay layout untouched. */
    ControllerConfig_Begin(&edit);
    edit.menu.control[0].x=321;edit.menu.control[1].opacity=62;
    edit.menu.control[2].enabled=false;
    ControllerConfig_Cancel(&edit);
    TouchConfig_GetMenu(&unchanged);
    CHECK(unchanged.control[0].x==initial_menu.control[0].x);
    ControllerConfig_Begin(&edit);
    edit.menu.control[0].x=321;edit.menu.control[1].opacity=62;
    edit.menu.control[2].enabled=false;
    CHECK(ControllerConfig_Commit(&edit));
    TouchConfig_GetMenu(&unchanged);
    CHECK(unchanged.control[0].x==321 && unchanged.control[1].opacity==62 && !unchanged.control[2].enabled);
    TouchConfig_Get(&unchanged);
    CHECK(unchanged.control[0].x==initial_game.control[0].x);
    /* A conflicting menu layout is rejected transactionally even when the
       gameplay layout is valid; live menu geometry stays untouched. */
    ControllerConfig_Begin(&edit);
    edit.menu.control[1].x=edit.menu.control[0].x;
    edit.menu.control[1].y=edit.menu.control[0].y;
    CHECK(!ControllerConfig_Commit(&edit));
    TouchConfig_GetMenu(&unchanged);
    CHECK(unchanged.control[0].x==321);
    ControllerConfig_Begin(&edit);edit.menu=initial_menu;CHECK(ControllerConfig_Commit(&edit));

    /* Hiding menu navigation leaves a touch recovery button. It restores the
       live navigation controls without changing gameplay settings. */
    touch_config disabled=initial_menu;
    disabled.control[0].enabled=disabled.control[1].enabled=disabled.control[2].enabled=false;
    CHECK(TouchConfig_SetMenu(&disabled));
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetContext(TOUCH_CONTEXT_MENU);
    TouchOverlay_FingerDown(701,0.07f,0.07f);TouchOverlay_FingerUp(701,false);
    TouchConfig_GetMenu(&unchanged);
    CHECK(unchanged.control[0].enabled && unchanged.control[1].enabled && unchanged.control[2].enabled);
    TouchConfig_Get(&unchanged);CHECK(unchanged.control[0].x==initial_game.control[0].x);
    CHECK(TouchConfig_SetMenu(&initial_menu));TouchOverlay_SetContext(TOUCH_CONTEXT_GAMEPLAY);

    /* Profile CRUD and name trimming. */
    CHECK(CT_ControllerProfileCount()==1 && CT_ControllerProfileActive()==0);
    const ct_controller_profile *profile=CT_ControllerProfileGet(0);
    CHECK(profile && !strcmp(profile->name,"Default"));
    CHECK(CT_ControllerProfileAdd("Racing"));
    CHECK(CT_ControllerProfileRename(1,"  Track  "));
    profile=CT_ControllerProfileGet(1);
    CHECK(profile && !strcmp(profile->name,"Track"));
    CHECK(CT_ControllerProfileDuplicate(1));
    profile=CT_ControllerProfileGet(2);
    CHECK(profile && !strcmp(profile->name,"Track Copy"));

    /* A result returned after a profile change must never overwrite the
       newly selected profile with the previous profile's snapshot. */
    ControllerConfig_Begin(&edit);
    CHECK(CT_ControllerProfileApply(1));
    TouchConfig_Get(&unchanged);
    unsigned selected_opacity=unchanged.opacity;
    edit.gameplay.opacity=selected_opacity==100?95:selected_opacity+5;
    CHECK(!ControllerConfig_Commit(&edit));
    TouchConfig_Get(&unchanged);CHECK(unchanged.opacity==selected_opacity);
    ControllerConfig_Cancel(&edit);
    CHECK(CT_ControllerProfileApply(0));

    /* Capture keeps gameplay, menu and gamepad surfaces independent. */
    touch_config gameplay;TouchConfig_Defaults(&gameplay);TouchConfig_Get(&gameplay);
    gameplay.visibility=TOUCH_VISIBILITY_ALWAYS;gameplay.style=TOUCH_STYLE_MODERN;
    gameplay.opacity=70;gameplay.turn_sensitivity=175;
    CHECK(TouchConfig_Set(&gameplay));
    touch_config menu;TouchConfig_GetMenu(&menu);
    menu.visibility=TOUCH_VISIBILITY_HIDDEN;menu.opacity=50;
    CHECK(TouchConfig_SetMenu(&menu));
    ct_gamepad_config pad;CT_GamepadDefaults(&pad);
    pad.deadzone=40;pad.sensitivity=140;pad.invert=true;pad.auto_hide=false;pad.manual_override=true;
    CHECK(CT_GamepadSet(&pad));
    CHECK(CT_ControllerProfileActive()==0);
    CT_ControllerProfileCapture();

    CHECK(CT_ControllerProfileAdd("Defaults"));
    CHECK(CT_ControllerProfileApply(3));
    touch_config live;TouchConfig_Get(&live);
    CHECK(live.visibility==TOUCH_VISIBILITY_AUTOMATIC && live.opacity==25 && live.style==TOUCH_STYLE_CLASSIC);
    CHECK(CT_ControllerProfileApply(0));
    TouchConfig_Get(&live);
    CHECK(live.visibility==TOUCH_VISIBILITY_ALWAYS && live.opacity==70 &&
          live.style==TOUCH_STYLE_MODERN && live.turn_sensitivity==175);
    TouchConfig_GetMenu(&menu);CHECK(menu.visibility==TOUCH_VISIBILITY_HIDDEN && menu.opacity==50);
    CT_GamepadGet(&pad);CHECK(pad.deadzone==40 && pad.sensitivity==140 && pad.invert &&
                              !pad.auto_hide && pad.manual_override);

    /* Deleting a lower profile shifts the active index without changing the
       selected profile; deleting the active profile falls back deterministically. */
    CHECK(CT_ControllerProfileApply(3));
    CHECK(CT_ControllerProfileDelete(1));
    CHECK(CT_ControllerProfileCount()==3 && CT_ControllerProfileActive()==2);
    profile=CT_ControllerProfileGet(2);CHECK(profile && !strcmp(profile->name,"Defaults"));
    CHECK(CT_ControllerProfileDelete(2));
    CHECK(CT_ControllerProfileCount()==2 && CT_ControllerProfileActive()==1);
    CHECK(CT_ControllerProfileDelete(0));
    CHECK(CT_ControllerProfileCount()==1 && CT_ControllerProfileActive()==0);

    /* Loading rejects/repairs out-of-range data in every profile before it can
       be applied or exported again. */
    ct_controller_profile seeded[2];
    CT_ControllerProfileDefaults(&seeded[0],"Broken");
    CT_ControllerProfileDefaults(&seeded[1],"Valid");
    seeded[0].gameplay.visibility=9;seeded[0].gameplay.opacity=1;seeded[0].gameplay.size=999;
    seeded[0].gameplay.control[0].x=5000;
    seeded[0].menu.visibility=7;seeded[0].menu.opacity=1;
    seeded[0].gamepad.deadzone=200;seeded[0].gamepad.sensitivity=1;
    seeded[1].gameplay.visibility=TOUCH_VISIBILITY_ALWAYS;seeded[1].gameplay.opacity=60;
    seeded[1].menu.visibility=TOUCH_VISIBILITY_HIDDEN;seeded[1].menu.opacity=45;
    seeded[1].menu.control[0].x=321;seeded[1].menu.control[1].scale=130;
    seeded[1].menu.control[2].opacity=48;seeded[1].menu.control[2].enabled=false;
    seeded[1].gamepad.deadzone=33;seeded[1].gamepad.sensitivity=175;seeded[1].gamepad.invert=true;
    CT_ControllerProfileLoad(seeded,2,1);
    CHECK(CT_ControllerProfileCount()==2 && CT_ControllerProfileActive()==1);
    profile=CT_ControllerProfileGet(0);
    /* The out-of-range coordinate is clamped, which makes the layout overlap;
       the canonical-layout fallback then replaces the whole control array. */
    touch_config canonical;TouchConfig_Defaults(&canonical);
    CHECK(profile && profile->gameplay.visibility==TOUCH_VISIBILITY_AUTOMATIC &&
          profile->gameplay.opacity==10 && profile->gameplay.size==160 &&
          profile->gameplay.control[0].x==canonical.control[0].x &&
          profile->menu.visibility==TOUCH_VISIBILITY_AUTOMATIC && profile->menu.opacity==10 &&
          profile->gamepad.deadzone==85 && profile->gamepad.sensitivity==25);
    TouchConfig_Get(&live);CHECK(live.visibility==TOUCH_VISIBILITY_ALWAYS && live.opacity==60);
    TouchConfig_GetMenu(&menu);CHECK(menu.visibility==TOUCH_VISIBILITY_HIDDEN && menu.opacity==45);
    CT_GamepadGet(&pad);CHECK(pad.deadzone==33 && pad.sensitivity==175 && pad.invert);

    /* Headless panel rows cover every page and stay inside output pixels. */
    ControllerUI_TestReset();
    CHECK(ControllerUI_Page()==CONTROLLER_UI_ROOT && ControllerUI_RowCount()==8);
    CHECK(!ControllerUI_TestSelect(8) && ControllerUI_TestSelect(2));
    CHECK(ControllerUI_TestAdjust(1));
    CHECK(ControllerUI_Page()==CONTROLLER_UI_TOUCH && ControllerUI_RowCount()==15);
    CHECK(ControllerUI_SelectedRow()==0);
    TouchConfig_Get(&live);unsigned before=live.opacity;
    CHECK(ControllerUI_TestAdjust(1));TouchConfig_Get(&live);
    CHECK(live.opacity==(before<100U?before+5U:100U));
    /* Physical page exposes the strafe/turn swap directly. */
    ControllerUI_TestSetPage(CONTROLLER_UI_ROOT);
    CHECK(ControllerUI_TestSelect(4) && ControllerUI_TestAdjust(1));
    CHECK(ControllerUI_Page()==CONTROLLER_UI_PAD && ControllerUI_RowCount()==7);
    CT_GamepadGet(&pad);bool pad_swap=pad.swap_sticks;
    CHECK(ControllerUI_TestSelect(5) && ControllerUI_TestAdjust(1));
    CT_GamepadGet(&pad);CHECK(pad.swap_sticks!=pad_swap);
    /* Return to the root page; the layout editor is the root's fourth row. */
    ControllerUI_TestSetPage(CONTROLLER_UI_ROOT);
    CHECK(ControllerUI_TestSelect(3) && ControllerUI_TestAdjust(1));
    CHECK(ControllerUI_Page()==CONTROLLER_UI_LAYOUT);
    CHECK(ControllerUI_LayoutSelection()==0);
    TouchConfig_Get(&live);float old_x=(float)live.control[TOUCH_LAYOUT_USE].x,
                         old_y=(float)live.control[TOUCH_LAYOUT_USE].y;
    ControllerUI_LayoutSelect(TOUCH_LAYOUT_USE);
    CHECK(ControllerUI_LayoutNudge(2,-2));
    TouchConfig_Get(&live);
    CHECK(live.control[TOUCH_LAYOUT_USE].x==(unsigned)(old_x+10.0f) &&
          live.control[TOUCH_LAYOUT_USE].y==(unsigned)(old_y-10.0f));
    CHECK(ControllerUI_LayoutResize(1));TouchConfig_Get(&live);
    CHECK(live.control[TOUCH_LAYOUT_USE].scale==110);
    CHECK(ControllerUI_LayoutOpacity(-1));TouchConfig_Get(&live);
    CHECK(live.control[TOUCH_LAYOUT_USE].opacity==95);
    CHECK(ControllerUI_LayoutToggleEnabled());TouchConfig_Get(&live);
    CHECK(!live.control[TOUCH_LAYOUT_USE].enabled);

    float x,y,w,h;unsigned geometry[][2]={{1920U,1080U},{1280U,720U},{960U,720U}};
    for(unsigned page_index=0;page_index<4;++page_index) {
        static const int pages[]={CONTROLLER_UI_ROOT,CONTROLLER_UI_TOUCH,
                                  CONTROLLER_UI_PAD,CONTROLLER_UI_PROFILES};
        ControllerUI_TestSetPage(pages[page_index]);
        int rows=ControllerUI_RowCount();CHECK(rows>0);
        for(int row=0;row<rows;++row)
            for(unsigned n=0;n<sizeof(geometry)/sizeof(geometry[0]);++n) {
                CHECK(ControllerUI_RowRect(row,(float)geometry[n][0],(float)geometry[n][1],&x,&y,&w,&h));
                CHECK(x>=0.0f && y>=0.0f && w>0.0f && h>0.0f &&
                      x+w<=(float)geometry[n][0] && y+h<=(float)geometry[n][1]);
            }
    }

    /* Touch users can save or cancel without a keyboard or gamepad. */
    ControllerUI_TestReset();ControllerUI_Open();
    CHECK(ControllerUI_TestSelect(3) && ControllerUI_TestAdjust(1));
    TouchConfig_Get(&live);unsigned original_x=live.control[TOUCH_LAYOUT_MOVE].x;
    CHECK(ControllerUI_PointerDown((float)live.control[TOUCH_LAYOUT_USE].x*1.28f,
                                   (float)live.control[TOUCH_LAYOUT_USE].y*0.72f));
    ControllerUI_PointerUp(0,0);CHECK(ControllerUI_LayoutSelection()==TOUCH_LAYOUT_USE);
    unsigned old_scale=live.control[TOUCH_LAYOUT_USE].scale;
    unsigned old_opacity=live.control[TOUCH_LAYOUT_USE].opacity;
    bool old_enabled=live.control[TOUCH_LAYOUT_USE].enabled;
    CHECK(ControllerUI_PointerDown(0.235f*1280.0f,0.165f*720.0f));
    CHECK(ControllerUI_PointerDown(0.365f*1280.0f,0.165f*720.0f));
    CHECK(ControllerUI_PointerDown(0.635f*1280.0f,0.165f*720.0f));
    TouchConfig_Get(&live);
    CHECK(live.control[TOUCH_LAYOUT_USE].scale==old_scale+10U &&
          live.control[TOUCH_LAYOUT_USE].opacity==old_opacity-5U &&
          live.control[TOUCH_LAYOUT_USE].enabled!=old_enabled);
    /* Hidden controls stay selectable in the editor. */
    CHECK(ControllerUI_PointerDown((float)live.control[TOUCH_LAYOUT_USE].x*1.28f,
                                   (float)live.control[TOUCH_LAYOUT_USE].y*0.72f));
    ControllerUI_PointerUp(0,0);CHECK(ControllerUI_LayoutSelection()==TOUCH_LAYOUT_USE);
    TouchConfig_GetMenu(&menu);unsigned menu_x=menu.control[TOUCH_LAYOUT_MOVE].x;
    CHECK(ControllerUI_PointerDown(0.90f*1280.0f,0.165f*720.0f));
    CHECK(ControllerUI_LayoutNudge(1,0));
    TouchConfig_GetMenu(&menu);CHECK(menu.control[TOUCH_LAYOUT_MOVE].x==menu_x+5U);
    TouchConfig_Get(&live);CHECK(live.control[TOUCH_LAYOUT_MOVE].x==original_x);
    CHECK(ControllerUI_PointerDown(0.90f*1280.0f,0.165f*720.0f));
    ControllerUI_LayoutSelect(TOUCH_LAYOUT_MOVE);
    CHECK(ControllerUI_LayoutNudge(1,0));
    CHECK(ControllerUI_PointerDown(0.78f*1280.0f,0.07f*720.0f));
    CHECK(ControllerUI_Page()==CONTROLLER_UI_TOUCH && ControllerUI_ConsumeSaveRequest());
    TouchConfig_Get(&live);CHECK(live.control[TOUCH_LAYOUT_MOVE].x==original_x+5U);
    ControllerUI_TestSetPage(CONTROLLER_UI_ROOT);
    CHECK(ControllerUI_TestSelect(3) && ControllerUI_TestAdjust(1));
    CHECK(ControllerUI_LayoutNudge(1,0));
    CHECK(ControllerUI_PointerDown(0.91f*1280.0f,0.07f*720.0f));
    CHECK(ControllerUI_Page()==CONTROLLER_UI_TOUCH);
    TouchConfig_Get(&live);CHECK(live.control[TOUCH_LAYOUT_MOVE].x==original_x+5U);
    ControllerUI_Close();

    /* Full profile/config persistence round trip. */
    CT_ControllerProfileDefaults(&seeded[0],"Classic");
    CT_ControllerProfileDefaults(&seeded[1],"Persist");
    seeded[1].gameplay.visibility=TOUCH_VISIBILITY_ALWAYS;seeded[1].gameplay.opacity=65;
    seeded[1].menu.visibility=TOUCH_VISIBILITY_HIDDEN;seeded[1].menu.opacity=45;
    seeded[1].menu.control[0].x=321;seeded[1].menu.control[1].scale=130;
    seeded[1].menu.control[2].opacity=48;seeded[1].menu.control[2].enabled=false;
    seeded[1].gamepad.deadzone=33;seeded[1].gamepad.sensitivity=175;seeded[1].gamepad.invert=true;
    seeded[1].gamepad.game_binding[CT_PAD_FIRE]=3;seeded[1].gamepad.menu_binding[CT_PAD_MENU_CONFIRM]=4;
    seeded[1].gamepad.right_deadzone=22;seeded[1].gamepad.move_sensitivity=155;
    seeded[1].gamepad.swap_sticks=true;seeded[1].gamepad.trigger_press=45;seeded[1].gamepad.trigger_release=22;
    CT_ControllerProfileLoad(seeded,2,1);
    CHECK(CT_ControllerProfileApply(1));
    CHECK(Config_Save(dir));
    touch_config hidden;TouchConfig_Defaults(&hidden);hidden.visibility=TOUCH_VISIBILITY_HIDDEN;
    CHECK(TouchConfig_Set(&hidden));
    ControllerUI_TestReset();
    CHECK(Config_Load(dir)==CONFIG_LOADED);
    CHECK(CT_ControllerProfileCount()==2 && CT_ControllerProfileActive()==1);
    profile=CT_ControllerProfileGet(1);
    CHECK(profile && profile->gamepad.game_binding[CT_PAD_FIRE]==3 && profile->gamepad.menu_binding[CT_PAD_MENU_CONFIRM]==4 &&
          profile->gamepad.right_deadzone==22 && profile->gamepad.move_sensitivity==155 && profile->gamepad.swap_sticks &&
          profile->gamepad.trigger_press==45 && profile->gamepad.trigger_release==22);
    CHECK(profile && !strcmp(profile->name,"Persist") &&
          profile->gameplay.visibility==TOUCH_VISIBILITY_ALWAYS &&
          profile->gameplay.opacity==65 && profile->menu.visibility==TOUCH_VISIBILITY_HIDDEN &&
          profile->menu.opacity==45 && profile->menu.control[0].x==321 &&
          profile->menu.control[1].scale==130 && profile->menu.control[2].opacity==48 &&
          !profile->menu.control[2].enabled && profile->gamepad.deadzone==33 &&
          profile->gamepad.sensitivity==175 && profile->gamepad.invert);
    TouchConfig_Get(&live);CHECK(live.visibility==TOUCH_VISIBILITY_ALWAYS && live.opacity==65);
    TouchConfig_GetMenu(&menu);CHECK(menu.visibility==TOUCH_VISIBILITY_HIDDEN && menu.opacity==45);

    /* The full set of profiles must survive the larger binding schema. */
    ct_controller_profile full[CT_CONTROLLER_PROFILES_MAX];
    for(unsigned i=0;i<CT_CONTROLLER_PROFILES_MAX;++i) {
        char name[CT_CONTROLLER_PROFILE_NAME];(void)snprintf(name,sizeof(name),"Pad%u",i);
        CT_ControllerProfileDefaults(&full[i],name);full[i].gamepad.game_binding[CT_PAD_FIRE]=i+1;
    }
    CT_ControllerProfileLoad(full,CT_CONTROLLER_PROFILES_MAX,CT_CONTROLLER_PROFILES_MAX-1);
    CHECK(Config_Save(dir));CHECK(Config_Load(dir)==CONFIG_LOADED);
    CHECK(CT_ControllerProfileCount()==CT_CONTROLLER_PROFILES_MAX);
    for(unsigned i=0;i<CT_CONTROLLER_PROFILES_MAX;++i) {
        const ct_controller_profile *item=CT_ControllerProfileGet(i);
        CHECK(item && item->gamepad.game_binding[CT_PAD_FIRE]==i+1);
    }
    ControllerUI_Shutdown();
    CHECK(!ControllerSetup_Available());
    VL_Shutdown();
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

    /* Menus and quick dialogs consume original keys; weapon cycling remains
       gameplay-only even when a touch edge reaches the shared dispatcher. */
    VirtualInput_DispatchUI(UI_CONTROLS,W3R_UI_WEAPON_NEXT,0);
    CHECK(CT_ConsumeWeaponCycle()==0);
    VirtualInput_DispatchUI(UI_QUICK,W3R_UI_CONFIRM,0);
    CHECK(IN_ConsumePress(sc_Y) && !IN_ConsumePress(sc_Enter));
    IN_ClearKeysDown();
    VirtualInput_DispatchUI(UI_DEMO,W3R_UI_CONFIRM,0);
    CHECK(IN_ConsumePress(sc_Enter));
    IN_ClearKeysDown();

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

    /* Direct taps are bounded by the same geometry that draws the menus. A
       miss on the main menu cannot fall through to generic navigation bands. */
    wl_ui_rect rect={0};
    CHECK(WL_MenuContentRect(UI_MENU,&rect));
    CHECK(rect.x==68 && rect.y==32 && rect.width==178 && rect.height==150);
    CHECK(WL_MenuContentContains(UI_MENU,100,35+control*12));
    CHECK(!WL_MenuContentContains(UI_MENU,10,100));
    CHECK(!WL_MenuContentContains(UI_MENU,100,200));
    IN_ClearKeysDown();MainItems.curpos=viewscores;
    VirtualInput_DispatchTap(UI_MENU,10,100);
    CHECK(MainItems.curpos==viewscores && !IN_ConsumePress(sc_Enter) && !IN_ConsumePress(sc_Escape));
    VirtualInput_DispatchTap(UI_MENU,100,200);
    CHECK(MainItems.curpos==viewscores && !IN_ConsumePress(sc_Enter) && !IN_ConsumePress(sc_Escape));
    CHECK(WL_MenuContentRect(UI_CONTROLS,&rect));
    CHECK(rect.x==10 && rect.y==50 && rect.width==300 && rect.height==124);
    CHECK(!WL_MenuContentContains(UI_CONTROLS,100,40));
    CHECK(WL_MenuContentRect(UI_DISPLAY,&rect));
    CHECK(rect.x==20 && rect.y==34 && rect.width==280 && rect.height==144);
    IN_ClearKeysDown();
    VirtualInput_DispatchTap(UI_DISPLAY,10,10);
    CHECK(!IN_ConsumePress(sc_Enter) && !IN_ConsumePress(sc_Escape) && !IN_ConsumePress(sc_LeftArrow));
    IN_ClearKeysDown();

    /* Enhanced touches use native 640x400 geometry. They hit the same row
       actions and emit the same key stream as mouse/keyboard and Classic taps. */
    const wl_main_menu_geometry *design=WL_MainMenuDesignGeometry();
    CHECK(design->window.x==233 && design->window.y==132 &&
          design->window.width==174 && design->window.height==236);
    int native_row=-1;
    CHECK(WL_MainMenuDesignHitTest(design->text_x,design->first_row_y+control*design->row_pitch+8,&native_row));
    CHECK(native_row==control);
    IN_ClearKeysDown();MainItems.curpos=viewscores;
    VirtualInput_DispatchTapDesign(UI_MENU,design->text_x,
                                   design->first_row_y+control*design->row_pitch+8);
    CHECK(MainItems.curpos==control && IN_ConsumePress(sc_Enter));
    IN_ClearKeysDown();MainItems.curpos=viewscores;
    VirtualInput_DispatchTapDesign(UI_MENU,design->text_x,WL_UiMenuHeaderRect()->y+10);
    CHECK(MainItems.curpos==viewscores && !IN_AnyPressed());
    IN_ClearKeysDown();
    VirtualInput_DispatchTapDesign(UI_CONFIRM,100,200);CHECK(IN_ConsumePress(sc_N));
    IN_ClearKeysDown();
    VirtualInput_DispatchTapDesign(UI_CONFIRM,400,200);CHECK(IN_ConsumePress(sc_Y));
    IN_ClearKeysDown();
    CHECK(WL_MenuDesignContains(UI_DISPLAY,200,160));
    CHECK(!WL_MenuDesignContains(UI_DISPLAY,100,40));
    VirtualInput_DispatchTapDesign(UI_DISPLAY,170,160);
    CHECK(IN_ConsumePress(sc_Escape));IN_ClearKeysDown();
    VirtualInput_DispatchTapDesign(UI_GAME,300,200);CHECK(!IN_AnyPressed());

    /* Gamepad and Android virtual-joystick UI edges converge on the original
       menu key stream; keyboard, mouse and direct taps use that stream too. */
    VirtualInput_DispatchUI(UI_MENU,W3R_UI_DOWN,0);
    CHECK(IN_ConsumePress(sc_DownArrow) && !IN_ConsumePress(sc_UpArrow));
    IN_ClearKeysDown();
    touch_config defaults=DefaultTouch();
    defaults.style=TOUCH_STYLE_MODERN;
    CHECK(TouchConfig_Set(&defaults));
    TouchOverlay_SetLayout(960,720,0,0,960,720);TouchOverlay_SetMenuMode(true);
    TouchOverlay_SetControllerCount(0);TouchOverlay_ClearAll();CT_Clear();
    float mx,my,mr;CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_MOVE,&mx,&my,&mr) && mr>0.0f);
    TouchOverlay_FingerDown(91,mx/960.0f,my/720.0f);
    TouchOverlay_FingerMove(91,mx/960.0f,(my-mr)/720.0f);
    TouchOverlay_Pump();
    unsigned ui=TouchOverlay_ConsumeUI(NULL);
    CHECK((ui&W3R_UI_UP)!=0 && !(ui&W3R_UI_DOWN));
    VirtualInput_DispatchUI(UI_MENU,ui,0);
    CHECK(IN_ConsumePress(sc_UpArrow) && !IN_ConsumePress(sc_DownArrow));
    TouchOverlay_FingerUp(91,false);TouchOverlay_ClearAll();
    TouchOverlay_SetMenuMode(false);CHECK(TouchConfig_Set(&defaults));

    /* The original controls menu can cycle overlay visibility and persists it. */
    touch_config config;TouchConfig_Get(&config);
    config.visibility=TOUCH_VISIBILITY_AUTOMATIC;CHECK(TouchConfig_Set(&config));
    CHECK(TouchConfig_CycleVisibility(TOUCH_VISIBILITY_AUTOMATIC,1)==TOUCH_VISIBILITY_ALWAYS);
    CHECK(TouchConfig_CycleVisibility(TOUCH_VISIBILITY_ALWAYS,-1)==TOUCH_VISIBILITY_AUTOMATIC);
    CHECK(!strcmp(TouchConfig_VisibilityName(TOUCH_VISIBILITY_ALWAYS),"Always visible"));
    CHECK(TouchConfig_CycleStyle(TOUCH_STYLE_CLASSIC,1)==TOUCH_STYLE_MODERN);
    CHECK(TouchConfig_CycleStyle(TOUCH_STYLE_MODERN,-1)==TOUCH_STYLE_CLASSIC);
    CHECK(!strcmp(TouchConfig_StyleName(TOUCH_STYLE_CLASSIC),"Classic"));
    config.visibility=TOUCH_VISIBILITY_ALWAYS;CHECK(TouchConfig_Set(&config));
}

static void TouchSettings(const char *dir)
{
    touch_config config;
    CHECK(VL_Startup()); /* Config_Save snapshots live display preferences */
    config.visibility=TOUCH_VISIBILITY_ALWAYS;config.style=TOUCH_STYLE_MODERN;
    CHECK(TouchConfig_Set(&config));
    CHECK(Config_Save(dir));
    TouchConfig_Get(&config);
    CHECK(config.visibility==TOUCH_VISIBILITY_ALWAYS && config.style==TOUCH_STYLE_MODERN);
    config.visibility=TOUCH_VISIBILITY_HIDDEN;config.style=TOUCH_STYLE_CLASSIC;
    CHECK(TouchConfig_Set(&config));
    CHECK(Config_Load(dir)==CONFIG_LOADED);
    TouchConfig_Get(&config);CHECK(config.visibility==TOUCH_VISIBILITY_ALWAYS && config.style==TOUCH_STYLE_MODERN);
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
    state.deadzone=0.3f;state.move_y=1.0f;state.turn_rate=1.0f;
    CT_VirtualSet(0,&state);
    CHECK(MovingForward() && CT_VirtualTurnCounts(35)>0);
    VirtualInput_Clear();CHECK(!MovingForward() && CT_VirtualTurnCounts(35)==0);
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
    else if(!strcmp(mode,"touch_tuning")) TouchTuning();
    else if(!strcmp(mode,"overlay_geometry")) OverlayGeometry();
    else if(!strcmp(mode,"touch_gameplay")) { CHECK(argc==4);TouchGameplay(argv[2],argv[3]); }
    else if(!strcmp(mode,"touch_menu")) { CHECK(argc==3);TouchMenu(argv[2]); }
    else if(!strcmp(mode,"touch_use")) { CHECK(argc==4);TouchUse(argv[2],argv[3]); }
    else if(!strcmp(mode,"layout_editor")) { CHECK(argc==3);LayoutEditor(argv[2]); }
    else if(!strcmp(mode,"controller")) Controller();
    else if(!strcmp(mode,"controller_setup")) { CHECK(argc==3);ControllerSetup(argv[2]); }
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
