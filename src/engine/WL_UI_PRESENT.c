/* SPDX-License-Identifier: GPL-2.0-only */
/* Native 640x400 interface composition. Classic drawing remains in the
   original framebuffer; this module never reads it except for the explicitly
   framed legacy panels used by non-main menu pages. */
#include "WL_UI_PRESENT.h"
#include "WL_MENU.h"
#include "ID_CA.h"
#include "ID_VL.h"
#include "ID_VH.h"
#include <stdio.h>
#include <string.h>

/* Native main-menu layout: dedicated header, menu and footer bands. The gaps
   are part of the contract; title art and rows cannot overlap. */
static const wl_main_menu_geometry main_menu_design = {
    { 180, 151, 280, 222 }, 220, 196, 154, 18, MENU_COUNT
};
static const wl_ui_rect menu_header = { 40, 24, 560, 106 };
static const wl_ui_rect menu_footer = { 40, 378, 560, 20 };
/* Other pages keep their original action model in one explicitly framed
   legacy-scale panel. The panel itself is native geometry. */
static const wl_ui_rect page_panel = { 160, 150, 320, 200 };

const wl_main_menu_geometry *WL_MainMenuDesignGeometry(void) { return &main_menu_design; }
const wl_ui_rect *WL_UiMenuHeaderRect(void) { return &menu_header; }
const wl_ui_rect *WL_UiMenuFooterRect(void) { return &menu_footer; }
bool WL_MainMenuDesignRowRect(int row, wl_ui_rect *rect)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    if(!rect || row<0 || row>=g->rows) return false;
    *rect=(wl_ui_rect){g->window.x,g->window.y+row*g->row_pitch,
                       g->window.width,g->row_pitch};
    return true;
}
bool WL_MainMenuDesignHitTest(int x,int y,int *row)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    const wl_ui_rect *w=&g->window;
    if(!row || x<w->x || y<w->y || x>=w->x+w->width || y>=w->y+w->height) return false;
    int candidate=(y-w->y)/g->row_pitch;
    if(candidate<0 || candidate>=g->rows) return false;
    *row=candidate;return true;
}
bool WL_MenuDesignContentRect(int state,wl_ui_rect *rect)
{
    if(!rect) return false;
    if((ui_state)state==UI_MENU) { *rect=WL_MainMenuDesignGeometry()->window;return true; }
    if((ui_state)state==UI_DONE || (ui_state)state==UI_GAME) return false;
    *rect=page_panel;return true;
}
bool WL_MenuDesignContains(int state,int x,int y)
{
    wl_ui_rect rect;
    if(!WL_MenuDesignContentRect(state,&rect)) return false;
    return x>=rect.x && y>=rect.y && x<rect.x+rect.width && y<rect.y+rect.height;
}
bool WL_MenuDesignToLegacy(int state,int design_x,int design_y,
                           int *legacy_x,int *legacy_y)
{
    wl_ui_rect rect;
    if(!legacy_x || !legacy_y || !WL_MenuDesignContentRect(state,&rect) ||
       !WL_MenuDesignContains(state,design_x,design_y)) return false;
    if((ui_state)state==UI_MENU) {
        const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
        *legacy_x=g->text_x+(design_x-g->text_x)/2;
        *legacy_y=g->first_row_y+(design_y-g->first_row_y)/2;
    } else {
        *legacy_x=design_x-rect.x;*legacy_y=design_y-rect.y;
    }
    return true;
}
bool WL_MenuSelectRowDesign(int x,int y)
{
    int row=0;
    if(!WL_MainMenuDesignHitTest(x,y,&row) || !MainMenu[row].active) return false;
    MainItems.curpos=row;MenuCursorMoved();return true;
}

static bool CenteredText(const char *text,int y,int scale,w3r_byte color)
{
    int width=0,height=0;
    if(!VW_MeasureDesignString(text,scale,&width,&height)) return false;
    return VW_DrawDesignString(text,(W3R_UI_DESIGN_W-width)/2,y,scale,color);
}
static void Backdrop(void)
{
    W3R_UiCanvasClear(BORDCOLOR);
    W3R_UiCanvasFillDesign(0,0,W3R_UI_DESIGN_W,10,0);
    W3R_UiCanvasHLineDesign(0,W3R_UI_DESIGN_W-1,10,STRIPE);
    W3R_UiCanvasFillDesign(0,390,W3R_UI_DESIGN_W,10,0);
    W3R_UiCanvasHLineDesign(0,W3R_UI_DESIGN_W-1,389,STRIPE);
}
static void DesignWindow(const wl_ui_rect *r,w3r_byte fill)
{
    W3R_UiCanvasFillDesign(r->x,r->y,r->width,r->height,fill);
    (void)W3R_UiCanvasRectDesign(r->x,r->y,r->width,r->height,BORD2COLOR,DEACTIVE);
}
static bool Footer(void)
{
    fontnumber=1;fontcolor=DEACTIVE;
    return CenteredText("Enter select   Up/Down move   Esc back",menu_footer.y,1,TEXTCOLOR) &&
           CenteredText("Wolf3D Revive  -  Enhanced interface",menu_footer.y+12,1,DEACTIVE);
}
static const char *StateTitle(ui_state state)
{
    switch(state) {
    case UI_TITLE: return "Wolfenstein 3D";
    case UI_CREDITS: return "Credits";
    case UI_HIGHSCORES: case UI_SCORES: return "High Scores";
    case UI_MENU: return "Main Menu";
    case UI_CONFIRM: case UI_QUICK: return "Confirm";
    case UI_EPISODE: return "Choose Episode";
    case UI_DIFFICULTY: return "Choose Difficulty";
    case UI_ERROR: return "Error";
    case UI_SOUND: return "Sound Settings";
    case UI_SAVE: return "Save Game";
    case UI_LOAD: return "Load Game";
    case UI_CONTROLS: return "Controls";
    case UI_DISPLAY: return "Display";
    case UI_VIEW: return "Change View";
    case UI_BOSS: return "Boss";
    case UI_RATING: return "Rating";
    case UI_SIGNON: return "Sign On";
    case UI_PAUSE: return "Paused";
    case UI_RESULTS: return "Results";
    case UI_MESSAGE: return "Message";
    case UI_JUKEBOX: return "Jukebox";
    case UI_DISK: return "Disk Activity";
    case UI_WARP: return "Warp";
    default: return "Wolf3D Revive";
    }
}
static bool Header(const char *title)
{
    DesignWindow(&menu_header,BKGDCOLOR);
    fontnumber=1;fontcolor=HIGHLIGHT;
    return CenteredText(title,menu_header.y+30,2,HIGHLIGHT);
}
static bool PresentMainMenu(void)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    DesignWindow(&menu_header,BKGDCOLOR);
    if(!CA_CacheGrChunk(C_OPTIONSPIC)) return false;
    pictabletype title=pictable[C_OPTIONSPIC-STARTPICS];
    int scale=(title.width*2<=(int)menu_header.width-32 &&
               title.height*2<=(int)menu_header.height-24)?2:1;
    int tx=menu_header.x+((int)menu_header.width-title.width*scale)/2;
    int ty=menu_header.y+((int)menu_header.height-title.height*scale)/2;
    if(!VWB_DrawDesignPic(tx,ty,C_OPTIONSPIC,scale)) return false;

    DesignWindow(&g->window,BKGDCOLOR);
    fontnumber=1;
    for(int i=0;i<MENU_COUNT;++i) {
        fontcolor=MainMenu[i].active?(i==MainItems.curpos?HIGHLIGHT:TEXTCOLOR):DEACTIVE;
        if(!VW_DrawDesignString(MainMenu[i].string,g->text_x,
                                g->first_row_y+i*g->row_pitch,1,fontcolor)) return false;
    }
    if(!VWB_DrawDesignPic(g->cursor_x,
                          g->first_row_y-2+MainItems.curpos*g->row_pitch,
                          MenuCursorPicture(),1)) return false;
    return Footer();
}
static bool LegacyPanelPage(ui_state state)
{
    wl_ui_rect panel;
    if(!WL_MenuDesignContentRect((int)state,&panel)) return false;
    DesignWindow(&panel,BKGDCOLOR);
    if(!W3R_UiCanvasBlitIndexed(framebuffer,W3R_UI_LEGACY_W,W3R_UI_LEGACY_H,
                                panel.x,panel.y,1)) return false;
    (void)W3R_UiCanvasRectDesign(panel.x,panel.y,panel.width,panel.height,
                                 BORD2COLOR,DEACTIVE);
    if(!Header(StateTitle(state))) return false;
    return Footer();
}

bool WL_UiPresentEnhanced(void)
{
    if(!W3R_UiCanvasEnabled()) return false;
    Backdrop();
    ui_state state=DemoLoopState();
    if(state==UI_MENU) return PresentMainMenu();
    if(state==UI_DONE || state==UI_GAME) return Footer();
    return LegacyPanelPage(state);
}

/* E4/E5 hooks are declared now so platform composition can add transparent
   gameplay and Workshop layers without a second renderer. Until their milestone
   reports exist these return false and draw nothing. */
bool WL_UiPresentGameplay(void) { (void)W3R_UiCanvasClearTransparent();return true; }
bool WL_UiPresentWorkshop(void) { (void)W3R_UiCanvasClearTransparent();return true; }
