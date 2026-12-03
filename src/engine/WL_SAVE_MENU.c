/* SPDX-License-Identifier: GPL-2.0-only */
/* WL_MENU.C DrawLoadSaveScreen/CP_SaveGame/CP_LoadGame, resumed through the
   existing menu input queue. Six slots as requested; no separate UI toolkit. */
#include "WL_MENU.h"
#include "WL_SAVE.h"
#include "ID_VH.h"
#include "ID_US_1.h"
#include "ID_IN.h"
#include "ID_CA.h"
#include "ID_SD.h"
#if defined(__has_include)
#  if __has_include(<SDL3/SDL.h>)
#    include <SDL3/SDL.h>
#    define WL_SAVE_HAS_SDL_TEXTINPUT 1
#  endif
#endif
#include <stdio.h>
#include <string.h>
static save_info entries[SAVE_SLOTS];
static unsigned selected;
static bool saving;
unsigned SaveMenuSelected(void) { return selected; }
static enum { PICK_SLOT,OVERWRITE,EDIT_NAME,SLOT_ERROR,SLOT_WORK } phase;
bool SaveMenuEditing(void) { return phase==EDIT_NAME; }
bool SaveMenuConfirmingOverwrite(void) { return phase==OVERWRITE; }
static char name[SAVE_DESCRIPTION];
static uint64_t work_at;
static bool work_done;
#ifdef WL_SAVE_HAS_SDL_TEXTINPUT
static SDL_Window *text_window;
static void StopSaveTextInput(void)
{
    if(text_window) { (void)SDL_StopTextInput(text_window); text_window=NULL; }
}
static void StartSaveTextInput(void)
{
    text_window=SDL_GetKeyboardFocus();
    if(text_window) (void)SDL_StartTextInput(text_window);
}
#else
static void StopSaveTextInput(void) {}
static void StartSaveTextInput(void) {}
#endif
static bool DrawSlots(void)
{
    ClearMScreen();DrawStripes(10);
    if(!VWB_DrawPic(60,0,saving?C_SAVEGAMEPIC:C_LOADGAMEPIC) || !VWB_DrawPic(112,184,C_MOUSELBACKPIC)) return false;
    DrawWindow(75,50,175,6*13+10,BKGDCOLOR);
    fontnumber=0;
    for(unsigned i=0;i<SAVE_SLOTS;++i) {
        const save_info *e=&entries[i];char line[SAVE_DESCRIPTION];
        const char *label=e->status==SAVE_EMPTY?"- empty -":e->status==SAVE_UNSUPPORTED?"Unsupported version":e->status==SAVE_CORRUPT?"Corrupt save":e->status==SAVE_UNAVAILABLE?"Storage unavailable":e->description;
        (void)snprintf(line,sizeof(line),"%s",phase==EDIT_NAME && i==selected?name:label);
        int width,height;
        while(*line) {
            if(!VW_MeasurePropString(line,&width,&height)) return false;
            if(width<=121) break;
            line[strlen(line)-1]=0;
        }
        fontcolor=i==selected?HIGHLIGHT:TEXTCOLOR;PrintX=111;PrintY=56+(int)i*13;
        if(!US_Print(line)) return false;
    }
    if(!VWB_DrawPic(85,53+(int)selected*13,C_CURSOR1PIC)) return false;
    fontcolor=TEXTCOLOR;char details[80];
    if(entries[selected].status==SAVE_VALID)
        (void)snprintf(details,sizeof(details),"Slot %u  E%u / Floor %u / Skill %u",selected+1,entries[selected].episode+1,entries[selected].level+1,entries[selected].difficulty+1);
    else (void)snprintf(details,sizeof(details),"Slot %u",selected+1);
    PrintX=75;PrintY=147;if(!US_Print(details)) return false;
    PrintX=75;PrintY=163;
    return US_Print(phase==EDIT_NAME?"Enter saves; Esc cancels":"Enter selects; Esc returns");
}
bool BeginSaveMenu(bool save)
{
    StopSaveTextInput();
    saving=save;phase=PICK_SLOT;
    for(unsigned i=0;i<SAVE_SLOTS;++i) Save_ReadInfo(i,&entries[i]);
    return DrawSlots();
}
static bool BeginName(void)
{
    phase=EDIT_NAME;
    (void)snprintf(name,sizeof(name),"%s",entries[selected].status==SAVE_VALID?entries[selected].description:"");
    IN_ClearKeysDown();
    StartSaveTextInput();
    return DrawSlots();
}
static bool Error(const char *text)
{
    StopSaveTextInput();
    phase=SLOT_ERROR;IN_ClearKeysDown();fontnumber=1;
    /* Measure the original proportional font, rather than guessing a character
       count: wide letters can otherwise push the dialog off the screen. */
    char message[384],line[256];size_t at=0,len=0;
    for(const char *p=text;*p && at<sizeof(message)-40;++p) {
        if(*p=='\n') { message[at++]='\n';len=0;continue; }
        if(len+2>=sizeof(line)) { message[at++]='\n';len=0; }
        line[len]=*p;line[len+1]=0;int width,height;
        if(!VW_MeasurePropString(line,&width,&height)) return false;
        if(width>260 && len) {
            message[at++]='\n';len=0;
            if(*p==' ') continue;
            line[0]=*p;line[1]=0;
        }
        message[at++]=*p;++len;
    }
    (void)strcpy(message+at,"\nPress a key to return.");
    return DrawSlots() && Message(message);
}
int HandleSaveMenu(uint64_t ticks)
{
    if(phase==SLOT_ERROR) {
        if(IN_AnyPressed()) { phase=PICK_SLOT;IN_ClearKeysDown();if(!DrawSlots()) return -3; }
        return 0;
    }
    if(phase==SLOT_WORK) {
        if(ticks<work_at) return 0;
        if(work_done) return 1;
        if(!DrawSaveActivity(saving,true)) return -3;
        bool ok=saving?Save_Write(selected,name,entries[selected].status!=SAVE_EMPTY):Save_Load(selected,ticks);
        if(!ok) return Error(CA_Error())?0:-3;
        work_done=true;work_at=ticks+1;IN_ClearKeysDown();return 0;
    }
    if(phase==OVERWRITE) {
        int answer=HandleConfirmation(ticks);if(answer==-3) return -3;
        if(answer>0) { if(!BeginName()) return -3; }
        else if(answer<0) { phase=PICK_SLOT;if(!DrawSlots()) return -3; }
        return 0;
    }
    if(phase==EDIT_NAME) {
        if(IN_ConsumePress(sc_Escape)) { StopSaveTextInput();phase=PICK_SLOT;IN_ClearKeysDown();return DrawSlots()?0:-3; }
        bool redraw=false;
        if(IN_ConsumePress(0x0e) && *name) { name[strlen(name)-1]=0;redraw=true; }
        char ch;
        while((ch=IN_NextASCII())!=0) {
            size_t n=strlen(name);
            if(n>=SAVE_DESCRIPTION-1) continue;
            name[n]=ch;name[n+1]=0;int width,height;fontnumber=0;
            if(!VW_MeasurePropString(name,&width,&height)) return -3;
            if(width>121) name[n]=0;else redraw=true;
        }
        if(IN_ConsumePress(sc_Enter)) {
            if(!*name) (void)snprintf(name,sizeof(name),"E%d Floor %d",gamestate.episode+1,gamestate.mapon+1);
            StopSaveTextInput();
            phase=SLOT_WORK;work_at=ticks+1;work_done=false;IN_ClearKeysDown();
            (void)SD_PlaySound(SHOOTSND,0,0);return DrawSaveActivity(true,false)?0:-3;
        }
        return !redraw || DrawSlots()?0:-3;
    }
    if(IN_ConsumePress(sc_Escape)) { StopSaveTextInput();(void)SD_PlaySound(ESCPRESSEDSND,0,0);return -1; }
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    if(up || down) { selected=(selected+(up?SAVE_SLOTS-1U:1U))%SAVE_SLOTS;(void)SD_PlaySound(MOVEGUN1SND,0,0);if(!DrawSlots()) return -3; }
    if(IN_ConsumePress(sc_Enter) || IN_ConsumePress(sc_Space)) {
        if(saving) {
            if(!GameCanSave()) return Error("No active game can be saved.")?0:-3;
            if(entries[selected].status==SAVE_EMPTY) return BeginName()?0:-3;
            phase=OVERWRITE;IN_ClearKeysDown();fontnumber=1;
            return BeginConfirmation(entries[selected].status==SAVE_VALID?"There's already a game\nsaved at this position.\n      Overwrite?":"Replace this invalid save?\nY / N",ticks)?0:-3;
        }
        if(entries[selected].status!=SAVE_VALID) return Error("This slot cannot be loaded.")?0:-3;
        phase=SLOT_WORK;work_at=ticks+1;work_done=false;IN_ClearKeysDown();
        (void)SD_PlaySound(SHOOTSND,0,0);return DrawSaveActivity(false,false)?0:-3;
    }
    return 0;
}
