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
#include "platform/sdl_video.h"
#include <SDL3/SDL.h>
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

static void CanvasMatchesClassic(const char *stage)
{
    const w3r_byte *pixels=W3R_UiCanvasPixels();
    CHECK(pixels);
    for(int y=0;y<W3R_UI_LEGACY_H;++y) {
        for(int x=0;x<W3R_UI_LEGACY_W;++x) {
            w3r_byte value=framebuffer[(size_t)y*W3R_UI_LEGACY_W+(size_t)x];
            for(int dy=0;dy<2;++dy) {
                for(int dx=0;dx<2;++dx) {
                    size_t at=(size_t)(y*2+dy)*W3R_UI_DESIGN_W+(size_t)(x*2+dx);
                    if(pixels[at]!=value) {
                        fprintf(stderr,"%s: design mismatch at legacy %d,%d\n",stage,x,y);
                        exit(1);
                    }
                }
            }
        }
    }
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
    CanvasMatchesClassic("title");

    /* Startup validation and the control panel use the same canvas/geometry. */
    CHECK(DemoLoopStartup(0,true));
    CHECK(VW_UpdateScreen());
    CHECK(DemoLoopState()==UI_MENU);
    CHECK(W3R_UiCanvasEnabled());
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasMatchesClassic("main menu");
    Geometry();

    /* Classic falls back to the original 320x240 logical canvas; re-enabling
       Enhanced recomposes from the authoritative classic framebuffer. */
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
    CanvasMatchesClassic("reenabled");

    Display_Connect(NULL,NULL);
    VL_Shutdown();
    CA_Shutdown();
    MM_Shutdown();
    CHECK(!MM_TotalBytes());
    puts("Enhanced startup/menu composition, geometry and Classic fallback passed.");
    return 0;
}
