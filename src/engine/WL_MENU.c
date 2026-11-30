/* SPDX-License-Identifier: GPL-2.0-only */
/* WL_MENU.C by John Romero (C) 1992 Id Software, Inc.
   GOODTIMES control-panel slice; blocking HandleMenu is now tic-driven.
   Gameplay-dependent rows retain original disabled rendering and are skipped. */
#include "engine/game_definition.h"
#include "WL_MENU.h"
#include "WL_MAIN.h"
#include "WL_LEVEL.h"
#include "WL_SAVE.h"
#include "WL_DISPLAY.h"
#include "ID_CA.h"
#include "ID_VH.h"
#include "ID_US_1.h"
#include "ID_IN.h"
#include "ID_SD.h"
#include <ctype.h>
#include <string.h>
#include <stdio.h>
enum { MAIN_MENU_TOP=35,MAIN_MENU_ROW=12,MAIN_MENU_LEFT=68,MAIN_MENU_TEXT_X=100,
       MAIN_MENU_CURSOR_X=72 };
static const wl_main_menu_geometry main_menu_geometry = {
    { MAIN_MENU_LEFT, MAIN_MENU_TOP-3, 178, MAIN_MENU_ROW*MENU_COUNT+6 },
    MAIN_MENU_TEXT_X, MAIN_MENU_CURSOR_X, MAIN_MENU_TOP, MAIN_MENU_ROW, MENU_COUNT
};
const wl_main_menu_geometry *WL_MainMenuGeometry(void) { return &main_menu_geometry; }
bool WL_MainMenuRowRect(int row, wl_ui_rect *rect)
{
    const wl_main_menu_geometry *geometry = WL_MainMenuGeometry();
    if (!rect || row < 0 || row >= geometry->rows) return false;
    *rect = (wl_ui_rect){ geometry->window.x,
                          geometry->window.y + row * geometry->row_pitch,
                          geometry->window.width, geometry->row_pitch };
    return true;
}
bool WL_MainMenuHitTest(int x, int y, int *row)
{
    const wl_main_menu_geometry *geometry = WL_MainMenuGeometry();
    const wl_ui_rect *window = &geometry->window;
    if (!row || x < window->x || y < window->y ||
        x >= window->x + window->width || y >= window->y + window->height) return false;
    int candidate = (y - window->y) / geometry->row_pitch;
    if (candidate < 0 || candidate >= geometry->rows) return false;
    *row = candidate;
    return true;
}
bool WL_MenuContentRect(int state, wl_ui_rect *rect)
{
    if (!rect) return false;
    switch ((ui_state)state) {
    case UI_MENU: *rect = WL_MainMenuGeometry()->window; return true;
    case UI_EPISODE: *rect = (wl_ui_rect){6,19,308,162}; return true;
    case UI_DIFFICULTY: *rect = (wl_ui_rect){45,90,225,67}; return true;
    case UI_SOUND: *rect = (wl_ui_rect){40,17,250,162}; return true;
    case UI_CONTROLS: *rect = (wl_ui_rect){10,50,300,124}; return true;
    case UI_DISPLAY: *rect = (wl_ui_rect){20,34,280,144}; return true;
    case UI_VIEW: *rect = (wl_ui_rect){0,160,320,40}; return true;
    case UI_SAVE:
    case UI_LOAD: *rect = (wl_ui_rect){75,50,175,88}; return true;
    case UI_JUKEBOX: *rect = (wl_ui_rect){22,64,280,91}; return true;
    default: return false;
    }
}
bool WL_MenuContentContains(int state, int x, int y)
{
    wl_ui_rect rect;
    if (!WL_MenuContentRect(state,&rect)) return false;
    return x>=rect.x && y>=rect.y && x<rect.x+rect.width && y<rect.y+rect.height;
}
CP_iteminfo MainItems = {76, MAIN_MENU_TOP, MENU_COUNT, viewscores, 24};
CP_itemtype MainMenu[MENU_COUNT] = {
    {0,"New Game"}, {0,"New Level"}, {0,"Load Level"}, {0,"Save Level"},
    {0,"Sound"}, {1,"Control"}, {0,"Load Game"}, {0,"Save Game"},
    {1,"Change View"}, {1,"View Scores"}, {1,"Back to Demo"}, {1,"Quit"}
};
static int shape = C_CURSOR1PIC;
static uint64_t gun_next, move_next,menu_time,navigation_next;
static bool gun_first;
int MenuCursorPicture(void) { return shape; }
void MenuCursorMoved(void) { shape=C_CURSOR1PIC; }
void ResetMenuCursor(uint64_t ticks)
{ shape=C_CURSOR1PIC;gun_first=true;gun_next=ticks+9;menu_time=navigation_next=ticks; }
int MenuNavigation(void)
{
    bool up=IN_ConsumePress(sc_UpArrow),down=IN_ConsumePress(sc_DownArrow);
    bool held=Keyboard[sc_UpArrow] || Keyboard[sc_DownArrow];
    if(!held) navigation_next=menu_time;
    if(up || down || (held && menu_time>=navigation_next)) {
        navigation_next=menu_time+20;
        return up || (!down && Keyboard[sc_UpArrow])?-1:1;
    }
    return 0;
}
bool TickMenuCursor(uint64_t ticks)
{
    menu_time=ticks;
    if (ticks >= gun_next) {
        /* Original first 8-tic blink, then alternate 8/70-tic intervals. */
        if (gun_first) { shape = C_CURSOR2PIC; gun_next += 9; gun_first = false; }
        if (ticks >= gun_next) gun_next += ((ticks-gun_next)/80)*80;
        while (ticks >= gun_next) {
            if (shape == C_CURSOR2PIC) { shape = C_CURSOR1PIC; gun_next += 71; }
            else { shape = C_CURSOR2PIC; gun_next += 9; }
        }
        return true;
    }
    return false;
}
void ClearMScreen(void) { VWB_Bar(0, 0, 320, 200, BORDCOLOR); }
void DrawStripes(int y) { VWB_Bar(0, y, 320, 24, 0); VWB_Hlin(0, 319, y + 22, STRIPE); }
static void DrawOutline(int x, int y, int w, int h, w3r_byte color1, w3r_byte color2)
{
    VWB_Hlin(x,x+w,y,color2); VWB_Vlin(y,y+h,x,color2);
    VWB_Hlin(x,x+w,y+h,color1); VWB_Vlin(y,y+h,x+w,color1);
}
void DrawWindow(int x, int y, int w, int h, w3r_byte color)
{
    VWB_Bar(x,y,w,h,color); DrawOutline(x,y,w,h,BORD2COLOR,DEACTIVE);
}
bool DrawMainMenu(void)
{
    const wl_main_menu_geometry *geometry = WL_MainMenuGeometry();
    ClearMScreen();
    if (!VWB_DrawPic(112,184,C_MOUSELBACKPIC)) return false;
    DrawStripes(10);
    if (!VWB_DrawPic(84,0,C_OPTIONSPIC)) return false;
    DrawWindow(geometry->window.x,geometry->window.y,geometry->window.width,
               geometry->window.height,BKGDCOLOR);
    fontnumber = 1; WindowX = geometry->text_x;
    for (int i = 0; i < MENU_COUNT; ++i) {
        fontcolor = MainMenu[i].active ? (i == MainItems.curpos ? HIGHLIGHT : TEXTCOLOR) : DEACTIVE;
        PrintX = geometry->text_x;
        PrintY = geometry->first_row_y + i * geometry->row_pitch;
        if (!US_Print(MainMenu[i].string)) return false;
    }
    return VWB_DrawPic(geometry->cursor_x,
                       geometry->first_row_y-2 + MainItems.curpos * geometry->row_pitch,shape);
}
bool SetupControlPanel(uint64_t ticks)
{
    if (!VW_ValidateFont(1)) return false;
    MainMenu[changeview].active=1;
    MainMenu[newlevel].active=*Save_Directory()?1:0;
    MainMenu[loadlevel].active=*Save_Directory() && WL_LevelExists(Save_Directory())?1:0;
    MainMenu[savelevel].active=*Save_Directory() && GameAuthoredLevel() && GameCanSave()?1:0;
    MainMenu[loadgame].active=*Save_Directory()?1:0;
    MainMenu[savegame].active=GameCanSave() && *Save_Directory()?1:0;
    MainMenu[viewscores].string=GameRunning()?"End Game":"View Scores";
    MainMenu[backtodemo].string=GameRunning()?"Back to Game":"Back to Demo";
    if (MainItems.curpos < 0 || MainItems.curpos >= MENU_COUNT || !MainMenu[MainItems.curpos].active) MainItems.curpos = viewscores;
    ResetMenuCursor(ticks);move_next=ticks;
    return DrawMainMenu();
}
bool WL_MenuSelectRow(int x,int y)
{
    /* Drawing and hit-testing consume the same legacy geometry. The Enhanced
       canvas and Android tap transforms must still invert to these pixels. */
    int row=0;
    if(!WL_MainMenuHitTest(x,y,&row) || !MainMenu[row].active) return false;
    MainItems.curpos=row;MenuCursorMoved();return true;
}
static void MoveGun(int direction)
{
    do { MainItems.curpos = (MainItems.curpos + direction + MENU_COUNT) % MENU_COUNT; }
    while (!MainMenu[MainItems.curpos].active);
    shape = C_CURSOR1PIC;
    (void)SD_PlaySound(MOVEGUN1SND,0,0);
}
int HandleMenu(uint64_t ticks)
{
    bool redraw = false;
    bool up = IN_ConsumePress(sc_UpArrow), down = IN_ConsumePress(sc_DownArrow);
    if (up || down || ((Keyboard[sc_UpArrow] || Keyboard[sc_DownArrow]) && ticks >= move_next)) {
        int direction = (up || (!down && Keyboard[sc_UpArrow])) ? -1 : 1;
        uint64_t moves = up || down ? 1 : (ticks - move_next) / 20 + 1;
        unsigned available = 0;
        for (int i = 0; i < MENU_COUNT; ++i) if (MainMenu[i].active) ++available;
        /* Repeated cycles return to the same selection; avoid catch-up loops. */
        for (uint64_t n = 0; n < moves % available; ++n) MoveGun(direction);
        move_next = up || down ? ticks + 20 : move_next + moves * 20;
        redraw = true;
    }
    if (!Keyboard[sc_UpArrow] && !Keyboard[sc_DownArrow]) move_next = ticks;
    char ascii;
    while ((ascii=IN_NextASCII()) != 0) {
        int key = toupper((unsigned char)ascii);
        for (int offset = 1; offset <= MENU_COUNT; ++offset) {
            int item = (MainItems.curpos + offset) % MENU_COUNT;
            if (MainMenu[item].active && MainMenu[item].string[0] == key) {
                MainItems.curpos = item; shape = C_CURSOR1PIC; redraw = true; break;
            }
        }
    }
    if(TickMenuCursor(ticks)) redraw=true;
    if (redraw && !DrawMainMenu()) return -3;
    bool escape=IN_ConsumePress(sc_Escape);
    bool enter=IN_ConsumePress(sc_Enter), space=IN_ConsumePress(sc_Space);
    if (escape) { (void)SD_PlaySound(ESCPRESSEDSND,0,0);return -1; }
    if (enter || space) { (void)SD_PlaySound(SHOOTSND,0,0);return MainItems.curpos; }
    return -2;
}
bool Message(const char *text) { return MessageAtHeight(text,200); }
bool MessageAtHeight(const char *text,unsigned area_height)
{
    char line[256];
    int width = 0, height = 0, line_height = 0;
    fontnumber = 1;
    const char *p = text;
    for (;;) {
        const char *end = strchr(p,'\n'); size_t size = end ? (size_t)(end-p) : strlen(p);
        int w;
        if (size >= sizeof(line)) return CA_Fail("Dialog line too long");
        memcpy(line,p,size); line[size]=0;
        if (!VW_MeasurePropString(line,&w,&line_height)) return false;
        height += line_height;
        /* Preserve Message's original final-line padding rule. */
        if(!end) { if(w+10>width) width=w+10;break; }
        if(w>width) width=w;
        p = end+1;
    }
    PrintY = (int)(area_height/2) - height/2; PrintX = WindowX = 160-width/2;
    DrawWindow(WindowX-5,PrintY-5,width+10,height+10,TEXTCOLOR);
    DrawOutline(WindowX-5,PrintY-5,width+10,height+10,0,HIGHLIGHT);
    fontcolor = 0;
    return US_Print(text);
}

/* WL_MENU.C DrawNewEpisode/DrawNewGame. Both use the same input queue as
   the control panel; a selection clears edges before entering the next page.
   The original Wolfenstein pages are fixed at six episode and four difficulty
   slots. Definitions may carry more entries, but this legacy presentation
   clamps to those limits for rendering, cursor placement and navigation. */
enum { LEGACY_EPISODE_LIMIT = 6, LEGACY_DIFFICULTY_LIMIT = 4 };

static unsigned SelectionCount(const game_definition_t *def, bool episode)
{
    unsigned count = episode ? GameDefinition_EpisodeCount(def)
                             : GameDefinition_DifficultyCount(def);
    unsigned limit = episode ? LEGACY_EPISODE_LIMIT : LEGACY_DIFFICULTY_LIMIT;
    return count > limit ? limit : count;
}

bool DrawNewSelection(const game_definition_t *def, bool episode, unsigned choice)
{
    if (!def) def = GameDefinition_Default();
    if (!GameDefinition_Valid(def)) return false;
    unsigned count = SelectionCount(def, episode);
    /* A page with no selectable row cannot accept a valid selection. */
    if (count == 0) return false;
    if (choice >= count) choice = 0;
    ClearMScreen();
    if (!VWB_DrawPic(112,184,C_MOUSELBACKPIC)) return false;
    fontnumber=1;fontcolor=TEXTCOLOR;
    if (episode) {
        DrawWindow(6,19,308,162,BKGDCOLOR);
        PrintX=72;PrintY=2;if (!US_Print("Which episode to play?")) return false;
        for (unsigned i=0;i<count;++i) {
            if (!VWB_DrawPic(42,23+(int)i*26,C_EPISODE1PIC+(int)i)) return false;
            fontcolor=i==choice ? HIGHLIGHT : TEXTCOLOR;
            char label[80];(void)snprintf(label,sizeof(label),"Episode %u\n%s",i+1,GameDefinition_EpisodeName(def,i));
            PrintX=98;PrintY=23+(int)i*26;if (!US_Print(label)) return false;
        }
        return VWB_DrawPic(10,24+(int)choice*26,C_CURSOR1PIC);
    }
    PrintX=70;PrintY=68;if (!US_Print("How tough are you?")) return false;
    DrawWindow(45,90,225,67,BKGDCOLOR);
    for (unsigned i=0;i<count;++i) {
        fontcolor=i==choice ? HIGHLIGHT : TEXTCOLOR;
        PrintX=74;PrintY=100+(int)i*13;if (!US_Print(GameDefinition_DifficultyName(def,i))) return false;
    }
    return VWB_DrawPic(50,98+(int)choice*13,C_CURSOR1PIC) &&
        VWB_DrawPic(235,107,C_BABYMODEPIC+(int)choice);
}
int HandleNewSelection(const game_definition_t *def, uint64_t ticks, bool episode, unsigned *choice)
{
    if (!def) def = GameDefinition_Default();
    if (!choice || !GameDefinition_Valid(def)) return -3;
    unsigned count = SelectionCount(def, episode);
    if (count == 0) return -3;
    /* Normalize before any key is consumed so Enter/Space can never accept
       an index that this presentation cannot display. */
    if (*choice >= count) *choice = 0;
    bool up=IN_ConsumePress(sc_UpArrow),down=IN_ConsumePress(sc_DownArrow);
    if (up || down || ((Keyboard[sc_UpArrow] || Keyboard[sc_DownArrow]) && ticks>=move_next)) {
        *choice=(*choice+((up || (!down && Keyboard[sc_UpArrow])) ? count-1 : 1))%count;
        move_next=ticks+20;
        (void)SD_PlaySound(MOVEGUN1SND,0,0);
        if (!DrawNewSelection(def,episode,*choice)) return -3;
    }
    bool escape=IN_ConsumePress(sc_Escape),enter=IN_ConsumePress(sc_Enter),space=IN_ConsumePress(sc_Space);
    if (escape) { (void)SD_PlaySound(ESCPRESSEDSND,0,0);return -1; }
    if ((enter || space) && *choice < count) { (void)SD_PlaySound(SHOOTSND,0,0);return 1; }
    return 0;
}

/* Original DrawSoundMenu panels and graphics; Revive exposes supported
   synthesis/effects settings, not obsolete physical-device selections. */
static unsigned sound_choice,volume_choice;
static bool volume_page;
bool DrawSoundSettings(void)
{
    unsigned music,effects;bool mon,eon;SD_GetSettings(&music,&effects,&mon,&eon);
    ClearMScreen();fontnumber=1;fontcolor=TEXTCOLOR;
    if(!VWB_DrawPic(112,184,C_MOUSELBACKPIC)) return false;
    if(volume_page) {
        DrawStripes(10);DrawWindow(40,65,240,80,BKGDCOLOR);
        int w,h;if(!VW_MeasurePropString("Volume",&w,&h)) return false;
        PrintX=(320-w)/2;PrintY=14;if(!US_Print("Volume")) return false;
        for(unsigned i=0;i<2;++i) {
            char text[48];(void)snprintf(text,sizeof(text),"%s: %u%%",i?"Effects":"Music",i?effects:music);
            fontcolor=i==volume_choice?HIGHLIGHT:TEXTCOLOR;PrintX=80;PrintY=80+(int)i*26;
            if(!US_Print(text)) return false;
        }
        return VWB_DrawPic(48,78+(int)volume_choice*26,MenuCursorPicture());
    }
    DrawWindow(40,17,250,45,BKGDCOLOR);
    DrawWindow(40,82,250,45,BKGDCOLOR);
    DrawWindow(40,147,250,32,BKGDCOLOR);
    if(!VWB_DrawPic(100,0,C_FXTITLEPIC) || !VWB_DrawPic(100,65,C_DIGITITLEPIC) ||
       !VWB_DrawPic(100,130,C_MUSICTITLEPIC)) return false;
    static const int ys[]={20,33,46,150,163};
    static const char *const labels[]={"None","AdLib effects","Adjust volumes","None","AdLib music"};
    for(unsigned i=0;i<5;++i) {
        fontcolor=i==sound_choice?HIGHLIGHT:TEXTCOLOR;PrintX=100;PrintY=ys[i];
        if(!US_Print(labels[i])) return false;
        if(i!=2) {
            bool on=i==0?!eon:i==1?eon:i==3?!mon:mon;
            if(!VWB_DrawPic(72,ys[i]+2,on?C_SELECTEDPIC:C_NOTSELECTEDPIC)) return false;
        }
    }
    /* Digitized playback shares the existing effects enable/volume setting.
       This is a status panel, not a second independently persisted device. */
    fontcolor=TEXTCOLOR;PrintX=100;PrintY=85;
    if(!US_Print("With sound effects") || !VWB_DrawPic(72,87,eon && SD_DigitizedMode()?C_SELECTEDPIC:C_NOTSELECTEDPIC)) return false;
    fontnumber=0;PrintX=80;PrintY=108;
    if(!US_Print("Original digitized samples")) return false;
    return VWB_DrawPic(48,ys[sound_choice]-2,MenuCursorPicture());
}
bool BeginSoundSettings(void)
{ sound_choice=volume_choice=0;volume_page=false;MenuCursorMoved();IN_ClearKeysDown();return DrawSoundSettings(); }
int HandleSoundSettings(void)
{
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    bool left=IN_ConsumePress(sc_LeftArrow),right=IN_ConsumePress(sc_RightArrow);
    bool enter=IN_ConsumePress(sc_Enter)|IN_ConsumePress(sc_Space);
    if(IN_ConsumePress(sc_Escape)) {
        (void)SD_PlaySound(ESCPRESSEDSND,0,0);
        if(!volume_page) return -1;
        volume_page=false;return DrawSoundSettings()?0:-3;
    }
    if(up || down) {
        MenuCursorMoved();
        if(volume_page) volume_choice^=1U;
        else sound_choice=(sound_choice+(up?4U:1U))%5;
        (void)SD_PlaySound(MOVEGUN1SND,0,0);
    }
    if(left || right || enter) {
        unsigned m,e;bool mon,eon;SD_GetSettings(&m,&e,&mon,&eon);
        if(volume_page) {
            unsigned *v=volume_choice?&e:&m;
            if(left) *v=*v>=5?*v-5:0;
            else *v=*v<=95?*v+5:100;
            SD_SetVolumes(m,e);
        } else {
            if(sound_choice==0) eon=false;
            else if(sound_choice==1) eon=true;
            else if(sound_choice==2 && enter) { volume_page=true;volume_choice=0; }
            else if(sound_choice==3) mon=false;
            else if(sound_choice==4) mon=true;
            SD_SetEnabled(mon,eon);
        }
        (void)SD_PlaySound(SHOOTSND,0,0);
    }
    if((up || down || left || right || enter) && !DrawSoundSettings()) return -3;
    return 0;
}

/* WL_MENU.C endStrings and Confirm. Keep DOS operator precedence: the
   original expression is first & (7 + (second & 1)), not (first & 7)+bit. */
const char *MenuQuitMessage(unsigned first,unsigned second)
{
    static const char *const sayings[]={
        "Dost thou wish to\nleave with such hasty\nabandon?",
        "Chickening out...\nalready?",
        "Press N for more carnage.\nPress Y to be a weenie.",
        "So, you think you can\nquit this easily, huh?",
        "Press N to save the world.\nPress Y to abandon it in\nits hour of need.",
        "Press N if you are brave.\nPress Y to cower in shame.",
        "Heroes, press N.\nWimps, press Y.",
        "You are at an intersection.\nA sign says, 'Press Y to quit.'\n>",
        "For guns and glory, press N.\nFor work and worry, press Y."
    };
    return sayings[first & (7U+(second & 1U))];
}
static int confirm_x,confirm_y,confirm_answer;
static uint64_t confirm_next;
static bool confirm_blink;
bool BeginConfirmation(const char *text,uint64_t ticks) { return BeginConfirmationAtHeight(text,ticks,200); }
bool BeginConfirmationAtHeight(const char *text,uint64_t ticks,unsigned height)
{
    if(!MessageAtHeight(text,height)) return false;
    confirm_x=PrintX;confirm_y=PrintY;confirm_answer=0;
    confirm_next=ticks+10;confirm_blink=false;IN_ClearKeysDown();return true;
}
int HandleConfirmation(uint64_t ticks)
{
    if(!confirm_answer) {
        bool yes=IN_ConsumePress(sc_Y),no=IN_ConsumePress(sc_N)|IN_ConsumePress(sc_Escape);
        if(yes || no) confirm_answer=yes?1:-1;
    }
    if(confirm_answer) {
        if(Keyboard[sc_Y] || Keyboard[sc_N] || Keyboard[sc_Escape]) return 0;
        int answer=confirm_answer;confirm_answer=0;IN_ClearKeysDown();
        (void)SD_PlaySound(answer>0?SHOOTSND:ESCPRESSEDSND,0,0);return answer;
    }
    if(ticks>=confirm_next) {
        uint64_t count=(ticks-confirm_next)/10+1;confirm_next+=count*10;
        /* DOS first erases, then draws, at ten-tic intervals. */
        bool draw=confirm_blink;if(count%2) confirm_blink=!confirm_blink;
        if(count%2==0) draw=!draw;
        VWB_Bar(confirm_x,confirm_y,8,13,TEXTCOLOR);
        if(draw) { fontnumber=1;fontcolor=0;PrintX=confirm_x;PrintY=confirm_y;if(!US_Print("_")) return -3; }
    }
    return 0;
}

/* WL_MENU.C DrawLSAction and WL_MAIN.C DiskFlopAnim. Native operation
   phases expose both original disk pictures without blocking event polling. */
bool DrawSaveActivity(bool saving,bool second)
{
    DrawWindow(96,80,130,42,TEXTCOLOR);DrawOutline(96,80,130,42,0,HIGHLIGHT);
    if(!VWB_DrawPic(104,85,C_DISKLOADING1PIC+(second?1:0))) return false;
    fontnumber=1;fontcolor=0;PrintX=142;PrintY=93;
    return US_Print(saving?"Saving...":"Loading...");
}
