/* SPDX-License-Identifier: GPL-2.0-only */
/* Headless composition oracle for the shared Enhanced 2D canvas. It uses the
   real menu/startup code and SDL presentation, with synthetic WL6 resources. */
#include "engine/WL_MENU.h"
#include "engine/WL_MAIN.h"
#include "engine/WL_DISPLAY.h"
#include "engine/WL_SAVE.h"
#include "engine/ID_CA.h"
#include "engine/ID_VL.h"
#include "engine/ID_VH.h"
#include "engine/ID_US_1.h"
#include "engine/WL_UI_CANVAS.h"
#include "engine/WL_UI_PRESENT.h"
#include "engine/WL_HUD_PRESENT.h"
#include "platform/sdl_video.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { \
    fprintf(stderr,"%d: %s (%s / %s)\n",__LINE__,#x,CA_Error(),SDL_GetError()); \
    exit(1); } } while(0)

static SDL_Renderer *renderer;

static void Logical(int expected_w,int expected_h)
{
    int width=0,height=0;
    SDL_RendererLogicalPresentation mode=SDL_LOGICAL_PRESENTATION_DISABLED;
    CHECK(SDL_GetRenderLogicalPresentation(renderer,&width,&height,&mode));
    CHECK(width==expected_w && height==expected_h);
    CHECK(mode==SDL_LOGICAL_PRESENTATION_LETTERBOX ||
          mode==SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
}

/* Enhanced must not be an exact doubled copy of the Classic framebuffer. The
   native composition draws its own header/footer bands at design coordinates. */
static void CanvasIsNative(const char *stage)
{
    const w3r_byte *pixels=W3R_UiCanvasPixels();
    CHECK(pixels);
    bool differs=false;
    for(int y=0;y<W3R_UI_LEGACY_H && !differs;++y) {
        for(int x=0;x<W3R_UI_LEGACY_W;++x) {
            w3r_byte value=framebuffer[(size_t)y*W3R_UI_LEGACY_W+(size_t)x];
            for(int dy=0;dy<2;++dy) {
                for(int dx=0;dx<2;++dx) {
                    size_t at=(size_t)(y*2+dy)*W3R_UI_DESIGN_W+(size_t)(x*2+dx);
                    if(pixels[at]!=value) { differs=true;break; }
                }
                if(differs) break;
            }
            if(differs) break;
        }
    }
    if(!differs) { fprintf(stderr,"%s: Enhanced canvas is a doubled Classic copy\n",stage);exit(1); }
    /* Top stripe and footer band are native, not a scaled Classic row. */
    CHECK(pixels[0]==0 && pixels[10*W3R_UI_DESIGN_W]==STRIPE);
    CHECK(pixels[389*W3R_UI_DESIGN_W]==STRIPE);
}
static void DesignGeometry(void)
{
    const wl_main_menu_geometry *geometry=WL_MainMenuDesignGeometry();
    const wl_ui_rect *header=WL_UiMenuHeaderRect();
    const wl_ui_rect *footer=WL_UiMenuFooterRect();
    CHECK(geometry->window.x==180 && geometry->window.y==151 &&
          geometry->window.width==280 && geometry->window.height==222);
    CHECK(header->y+header->height<geometry->window.y);
    CHECK(geometry->window.y+geometry->window.height<footer->y);
    CHECK(footer->y+footer->height<=W3R_UI_DESIGN_H);
    for(int row=0;row<MENU_COUNT;++row) {
        wl_ui_rect rect={0};
        CHECK(WL_MainMenuDesignRowRect(row,&rect));
        CHECK(rect.x==geometry->window.x && rect.width==geometry->window.width);
        CHECK(rect.y>=geometry->window.y);
        CHECK(rect.y+rect.height<=geometry->window.y+geometry->window.height);
    }
    int detected=-1;
    CHECK(WL_MainMenuDesignHitTest(geometry->text_x,
                                   geometry->first_row_y+control*geometry->row_pitch,&detected));
    CHECK(detected==control);
    CHECK(WL_MenuSelectRowDesign(geometry->text_x,
                                 geometry->first_row_y+control*geometry->row_pitch));
    CHECK(MainItems.curpos==control);
    CHECK(!WL_MainMenuDesignHitTest(geometry->window.x-1,geometry->first_row_y,&detected));
    CHECK(!WL_MainMenuDesignHitTest(geometry->text_x,header->y+header->height,&detected));
    CHECK(!WL_MainMenuDesignHitTest(geometry->text_x,footer->y,&detected));
    CHECK(!WL_MenuSelectRowDesign(geometry->window.x-1,geometry->first_row_y));
    CHECK(MainItems.curpos==control);
    wl_ui_rect panel={0};
    CHECK(WL_MenuDesignContentRect(UI_SOUND,&panel));
    CHECK(header->y+header->height<panel.y);
    CHECK(panel.y+panel.height<footer->y);
    int legacy_x=0,legacy_y=0;
    CHECK(WL_MenuDesignToLegacy(UI_SOUND,200,160,&legacy_x,&legacy_y));
    CHECK(legacy_x==40 && legacy_y==10);
    CHECK(!WL_MenuDesignToLegacy(UI_SOUND,0,0,&legacy_x,&legacy_y));
}

static uint32_t CanvasHash(const w3r_byte *rgba)
{
    uint32_t hash=2166136261U;
    for(size_t i=0;i<(size_t)W3R_UI_CANVAS_PIXELS*4U;++i) hash=(hash^(uint32_t)rgba[i])*16777619U;
    return hash;
}
static void GameplayHud(void)
{
    const wl_ui_rect *panel=WL_HudDesignRect();
    CHECK(panel && panel->x==8 && panel->y==304 && panel->width==624 && panel->height==88);
    CHECK(panel->y+panel->height<=W3R_UI_DESIGN_H);
    for(unsigned cell=0;cell<WL_HUD_CELL_COUNT;++cell) {
        wl_ui_rect rect={0};
        CHECK(WL_HudCellRect(cell,&rect));
        CHECK(rect.x>=panel->x && rect.y>=panel->y);
        CHECK(rect.x+rect.width<=panel->x+panel->width);
        CHECK(rect.y+rect.height<=panel->y+panel->height);
    }
    wl_ui_rect invalid={0};
    CHECK(!WL_HudCellRect(WL_HUD_CELL_COUNT,&invalid));
    /* Weapon scale is a design decision, not the raycaster's v.h/1.2. */
    CHECK(WL_HudWeaponWidth(640,480)==256 && WL_HudWeaponWidth(1920,1080)==576);
    CHECK(WL_HudWeaponWidth(0,480)==0 && WL_HudWeaponCenterY(0,480)==0.0);
    CHECK(fabs(WL_HudWeaponCenterY(640,480)-196.8)<0.01);
    CHECK(WL_HudWeaponWidth(640,480)!=(unsigned)(VIEWHEIGHT*480/200/1.2));

    wl_present_snapshot sample={0};
    sample.health=100;sample.ammo=8;sample.lives=3;sample.keys=3;sample.score=0;
    sample.faceframe=0;sample.weapon=1;sample.level=1;
    W3R_UiCanvasSetEnabled(true);
    CHECK(WL_UiPresentGameplay(&sample));
    w3r_byte *rgba=malloc((size_t)W3R_UI_CANVAS_PIXELS*4U);CHECK(rgba);
    CHECK(W3R_UiCanvasConvertRGBA(gamepal,rgba,(size_t)W3R_UI_CANVAS_PIXELS*4U));
    size_t outside=(size_t)(panel->y-1)*W3R_UI_DESIGN_W+(size_t)(panel->x+300);
    size_t inside=(size_t)(panel->y+2)*W3R_UI_DESIGN_W+(size_t)(panel->x+2);
    CHECK(rgba[outside*4U+3U]==0 && rgba[inside*4U+3U]==255);
    uint32_t baseline=CanvasHash(rgba);
    sample.health=40;sample.ammo=17;sample.keys=1;sample.score=123450;sample.faceframe=2;
    CHECK(WL_UiPresentGameplay(&sample));
    CHECK(W3R_UiCanvasConvertRGBA(gamepal,rgba,(size_t)W3R_UI_CANVAS_PIXELS*4U));
    CHECK(CanvasHash(rgba)!=baseline);
    sample.health=101;CHECK(!WL_UiPresentGameplay(&sample));
    sample.health=40;CHECK(!WL_UiPresentGameplay(NULL));
    free(rgba);
    puts("Native HUD geometry, transparency, snapshot sensitivity and weapon scale passed.");
}
static void Geometry(void)
{
    const wl_main_menu_geometry *geometry=WL_MainMenuGeometry();
    CHECK(geometry);
    CHECK(geometry->window.x==68 && geometry->window.y==32 &&
          geometry->window.width==178 && geometry->window.height==150);
    CHECK(geometry->text_x==100 && geometry->cursor_x==72);
    CHECK(geometry->first_row_y==35 && geometry->row_pitch==12 &&
          geometry->rows==MENU_COUNT);

    for(int row=0;row<MENU_COUNT;++row) {
        wl_ui_rect rect={0};
        CHECK(WL_MainMenuRowRect(row,&rect));
        CHECK(rect.x==68 && rect.y==32+row*12);
        CHECK(rect.width==178 && rect.height==12);
        CHECK(rect.y>=geometry->window.y);
        CHECK(rect.y+rect.height<=geometry->window.y+geometry->window.height);
    }
    wl_ui_rect rect={0};
    CHECK(!WL_MainMenuRowRect(-1,&rect));
    CHECK(!WL_MainMenuRowRect(MENU_COUNT,&rect));

    int detected=-1;
    CHECK(WL_MainMenuHitTest(geometry->text_x,geometry->first_row_y+control*12,&detected));
    CHECK(detected==control);
    CHECK(WL_MenuSelectRow(geometry->text_x,geometry->first_row_y+control*12));
    CHECK(MainItems.curpos==control);
    CHECK(!WL_MainMenuHitTest(geometry->window.x-1,geometry->first_row_y,&detected));
    CHECK(!WL_MainMenuHitTest(geometry->window.x+geometry->window.width,geometry->first_row_y,&detected));
    CHECK(!WL_MainMenuHitTest(geometry->text_x,geometry->window.y-1,&detected));
    CHECK(!WL_MainMenuHitTest(geometry->text_x,geometry->window.y+geometry->window.height,&detected));
    CHECK(!WL_MainMenuHitTest(geometry->text_x,geometry->window.y+geometry->window.height+1,&detected));
    CHECK(!WL_MenuSelectRow(geometry->window.x-1,geometry->first_row_y));
    CHECK(!WL_MenuSelectRow(geometry->text_x,geometry->window.y+geometry->window.height));
    CHECK(MainItems.curpos==control);

    /* Font metrics are measured through the same cached font used to draw the
       menu, and every legacy label must fit the shared window geometry. */
    int saved_font=fontnumber;
    fontnumber=1;
    for(int row=0;row<MENU_COUNT;++row) {
        int width=0,height=0;
        CHECK(VW_MeasurePropString(MainMenu[row].string,&width,&height));
        CHECK(width>0 && height>0);
        CHECK(geometry->text_x+width<=geometry->window.x+geometry->window.width);
    }
    fontnumber=saved_font;
}

int main(int argc,char **argv)
{
    CHECK(argc==3);
    MM_Startup();
    CHECK(CA_Startup(argv[1]) && VL_SetPalette(gamepal,sizeof(gamepal)) && VL_Startup());
    int count=0;
    SDL_Window **windows=SDL_GetWindows(&count);
    CHECK(windows && count==1);
    renderer=SDL_GetRenderer(windows[0]);
    SDL_free(windows);
    CHECK(renderer);
    Display_Connect(VL_DisplayGet,VL_DisplaySet);
    CHECK(Save_SetDirectory(argv[2]));

    display_settings settings;
    CHECK(VL_DisplayGet(&settings));
    settings.enhanced_ui=true;
    CHECK(VL_DisplaySet(&settings));
    uint64_t before=VL_TestUICanvasUploads();

    /* Full-screen startup art is composited by invalidating the shared base. */
    CHECK(CA_CacheScreen(TITLEPIC));
    CHECK(VW_UpdateScreen());
    CHECK(W3R_UiCanvasEnabled());
    CHECK(VL_TestUICanvasUploads()>before);
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasIsNative("title");

    /* Startup validation and the control panel use the same canvas/geometry. */
    CHECK(DemoLoopStartup(0,true));
    CHECK(VW_UpdateScreen());
    CHECK(DemoLoopState()==UI_MENU);
    CHECK(W3R_UiCanvasEnabled());
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasIsNative("main menu");
    Geometry();
    DesignGeometry();
    GameplayHud();

    /* Classic falls back to the original 320x240 framebuffer; re-enabling
       Enhanced recomposes from the shared menu state in native design space. */
    CHECK(VL_DisplayGet(&settings));
    settings.enhanced_ui=false;
    CHECK(VL_DisplaySet(&settings));
    CHECK(VW_UpdateScreen());
    CHECK(!W3R_UiCanvasEnabled());
    Logical(W3R_UI_LEGACY_W,W3R_UI_CORRECTED_H);

    CHECK(VL_DisplayGet(&settings));
    settings.enhanced_ui=true;
    CHECK(VL_DisplaySet(&settings));
    CHECK(VW_UpdateScreen());
    CHECK(W3R_UiCanvasEnabled());
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasIsNative("reenabled");

    Display_Connect(NULL,NULL);
    VL_Shutdown();
    CA_Shutdown();
    MM_Shutdown();
    CHECK(!MM_TotalBytes());
    puts("Enhanced startup/menu composition, geometry and Classic fallback passed.");
    return 0;
}
