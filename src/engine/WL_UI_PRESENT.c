/* SPDX-License-Identifier: GPL-2.0-only */
/* Native 640x400 interface composition. Classic drawing remains in the
   original framebuffer; the shared canvas is populated from it only for the
   explicitly framed legacy panels and standalone original artwork, never for
   gameplay which composes the transparent native HUD over the world. */
#include "WL_UI_PRESENT.h"
#include "WL_HUD_PRESENT.h"
#include "WL_WORKSHOP_PRESENT.h"
#include "WL_MENU.h"
#include "ID_CA.h"
#include "ID_VL.h"
#include "ID_VH.h"
#include <stdio.h>
#include <string.h>

/* Geometry derived from the actual WL6 assets and font metrics at scale 1:
   OPTIONSPIC 152x48, menu font 13px high, longest row 118px and cursor 24x16.
   The title rect is the artwork itself, not an empty header panel. */
enum {
    menu_art_scale = 2,
    menu_art_w = 152 * menu_art_scale,
    menu_art_h = 48 * menu_art_scale,
    menu_pad_x = 12,
    menu_pad_y = 10,
    menu_cursor_w = 24,
    menu_cursor_gap = 8,
    menu_text_max_w = 118,
    menu_row_pitch = 18,
    menu_panel_w = menu_pad_x * 2 + menu_cursor_w + menu_cursor_gap + menu_text_max_w,
    menu_panel_h = MENU_COUNT * menu_row_pitch + menu_pad_y * 2,
    menu_panel_x = (W3R_UI_DESIGN_W - menu_panel_w) / 2,
    menu_panel_y = 132,
    menu_text_x = menu_panel_x + menu_pad_x + menu_cursor_w + menu_cursor_gap,
    menu_cursor_x = menu_panel_x + menu_pad_x
};
static const wl_main_menu_geometry main_menu_design = {
    { menu_panel_x, menu_panel_y, menu_panel_w, menu_panel_h },
    menu_text_x, menu_cursor_x, menu_panel_y + menu_pad_y, menu_row_pitch, MENU_COUNT
};
static const wl_ui_rect menu_header = {
    (W3R_UI_DESIGN_W - menu_art_w) / 2, 24, menu_art_w, menu_art_h
};
static const wl_ui_rect menu_footer = { 40, 374, 560, 18 };
/* Non-main pages keep their original actions in one native frame. The legacy
   page is blitted once at scale 1 into the content rect; the outer frame and
   all hit-testing are native geometry. */
static const wl_ui_rect page_panel = { 148, 132, 344, 224 };
static const wl_ui_rect page_content = { 160, 144, 320, 200 };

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

const wl_main_menu_geometry *WL_MainMenuDesignGeometry(void) { return &main_menu_design; }
const wl_ui_rect *WL_UiMenuHeaderRect(void) { return &menu_header; }
const wl_ui_rect *WL_UiMenuFooterRect(void) { return &menu_footer; }
bool WL_UiPageHeaderRect(ui_state state,wl_ui_rect *rect)
{
    int width=0,height=0;
    if(!rect) return false;
    fontnumber=1;
    if(!VW_MeasureDesignString(StateTitle(state),1,&width,&height)) return false;
    rect->width=width+24;rect->height=height+12;
    rect->x=(W3R_UI_DESIGN_W-rect->width)/2;rect->y=24;
    return true;
}
bool WL_MainMenuDesignRowRect(int row, wl_ui_rect *rect)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    if(!rect || row<0 || row>=g->rows) return false;
    *rect=(wl_ui_rect){g->window.x,g->first_row_y+row*g->row_pitch,
                       g->window.width,g->row_pitch};
    return true;
}
bool WL_MainMenuDesignHitTest(int x,int y,int *row)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    const wl_ui_rect *w=&g->window;
    int row_bottom=g->first_row_y+g->rows*g->row_pitch;
    if(!row || x<w->x || y<g->first_row_y || x>=w->x+w->width || y>=row_bottom) return false;
    int candidate=(y-g->first_row_y)/g->row_pitch;
    if(candidate<0 || candidate>=g->rows) return false;
    *row=candidate;return true;
}
bool WL_MenuDesignContentRect(int state,wl_ui_rect *rect)
{
    if(!rect) return false;
    if((ui_state)state==UI_MENU) { *rect=WL_MainMenuDesignGeometry()->window;return true; }
    if((ui_state)state==UI_DONE || (ui_state)state==UI_GAME) return false;
    *rect=page_content;return true;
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
    W3R_UiCanvasFillDesign(0,0,W3R_UI_DESIGN_W,8,0);
    W3R_UiCanvasHLineDesign(0,W3R_UI_DESIGN_W-1,8,STRIPE);
    /* The footer is part of the red menu field; reserve it before the bottom
       decorative band so instructions are never clipped. */
    W3R_UiCanvasFillDesign(0,menu_footer.y-2,W3R_UI_DESIGN_W,
                           menu_footer.height+2,BORDCOLOR);
    W3R_UiCanvasHLineDesign(0,W3R_UI_DESIGN_W-1,menu_footer.y-2,STRIPE);
    W3R_UiCanvasFillDesign(0,392,W3R_UI_DESIGN_W,8,0);
}
static void BevelWindow(const wl_ui_rect *r,w3r_byte fill)
{
    W3R_UiCanvasFillDesign(r->x,r->y,r->width,r->height,fill);
    W3R_UiCanvasHLineDesign(r->x,r->x+r->width-1,r->y,BORD2COLOR);
    W3R_UiCanvasVLineDesign(r->y,r->y+r->height-1,r->x,BORD2COLOR);
    W3R_UiCanvasHLineDesign(r->x,r->x+r->width-1,r->y+r->height-1,BORDCOLOR);
    W3R_UiCanvasVLineDesign(r->y,r->y+r->height-1,r->x+r->width-1,BORDCOLOR);
    W3R_UiCanvasHLineDesign(r->x+1,r->x+r->width-2,r->y+1,STRIPE);
}
static bool Footer(void)
{
#if defined(__ANDROID__)
    static const char hint[]="Tap select   Swipe move   Back";
#else
    static const char hint[]="Enter select   Up/Down move   Esc back";
#endif
    fontnumber=1;
    return CenteredText(hint,menu_footer.y+2,1,HIGHLIGHT);
}
static bool Header(ui_state state)
{
    wl_ui_rect rect;
    if(!WL_UiPageHeaderRect(state,&rect)) return false;
    W3R_UiCanvasFillDesign(rect.x,rect.y,rect.width,rect.height,BORDCOLOR);
    W3R_UiCanvasHLineDesign(rect.x,rect.x+rect.width-1,
                            rect.y+rect.height-1,STRIPE);
    fontnumber=1;
    return CenteredText(StateTitle(state),rect.y+6,1,HIGHLIGHT);
}
static bool PresentMainMenu(void)
{
    const wl_main_menu_geometry *g=WL_MainMenuDesignGeometry();
    /* OPTIONSPIC reserves palette index 0 as its background. Skip only that
       colour so no rectangular header artefact surrounds the original art. */
    if(!CA_CacheGrChunk(C_OPTIONSPIC)) return false;
    if(!VWB_DrawDesignPicTransparent(menu_header.x,menu_header.y,
                                     C_OPTIONSPIC,menu_art_scale,0)) return false;

    BevelWindow(&g->window,BKGDCOLOR);
    fontnumber=1;
    for(int i=0;i<MENU_COUNT;++i) {
        fontcolor=MainMenu[i].active?(i==MainItems.curpos?HIGHLIGHT:TEXTCOLOR):(w3r_byte)UI_DESIGN_DISABLED;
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
    wl_ui_rect content;
    if(!WL_MenuDesignContentRect((int)state,&content)) return false;
    BevelWindow(&page_panel,BKGDCOLOR);
    if(!W3R_UiCanvasBlitIndexed(framebuffer,W3R_UI_LEGACY_W,W3R_UI_LEGACY_H,
                                 content.x,content.y,1)) return false;
    (void)W3R_UiCanvasRectDesign(content.x,content.y,content.width,content.height,
                                 BORD2COLOR,DEACTIVE);
    if(!Header(state)) return false;
    return Footer();
}

static bool PresentStandaloneArtwork(void)
{
    /* Original fullscreen artwork: full corrected design canvas at the
       original artwork's own aspect ratio, doubled to design resolution with
       nearest-neighbour scaling. No red frame, heading, footer or navigation
       hint is drawn; the cached artwork already contains the original content
       (including the sign-on prompt where applicable). */
    W3R_UiCanvasClearTransparent();
    if(!W3R_UiCanvasBlitIndexed(framebuffer,W3R_UI_LEGACY_W,W3R_UI_LEGACY_H,0,0,2)) return false;
    return true;
}

bool WL_UiStartupArtwork(ui_state state)
{
    switch(state) {
    case UI_SIGNON: case UI_TITLE: case UI_CREDITS: case UI_HIGHSCORES:
    case UI_SCORES: case UI_RATING:
        /* Original fullscreen artwork and informational screens are presented
           as standalone compositions, not framed menu pages. */
        return true;
    default: return false;
    }
}

bool WL_UiPresentEnhanced(void)
{
    if(!W3R_UiCanvasEnabled()) return false;
    ui_state state=DemoLoopState();
    if(state==UI_MENU) { Backdrop(); return PresentMainMenu(); }
    if(state==UI_DONE || state==UI_GAME) return Footer();
    if(WL_UiStartupArtwork(state)) return PresentStandaloneArtwork();
    /* Interactive menus, dialogs and transitional screens share the framed
       native panel; drawing and hit-testing consume the same design geometry. */
    Backdrop();
    return LegacyPanelPage(state);
}

bool WL_UiPresentGameplay(const wl_present_snapshot *snapshot)
{ return WL_HudCompose(snapshot); }
bool WL_UiPresentWorkshop(unsigned scene_width,unsigned scene_height)
{ return WL_WorkshopCompose(scene_width,scene_height); }
bool WL_UiWorkshopTap(int design_x,int design_y)
{ return WL_WorkshopDesignTap(design_x,design_y); }
