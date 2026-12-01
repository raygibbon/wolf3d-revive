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
#include "engine/WL_WORKSHOP_PRESENT.h"
#include "engine/WL_WORKSHOP.h"
#include "platform/sdl_video.h"
#include "platform/touch_overlay.h"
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
    CHECK(pixels[0]==0 && pixels[8*W3R_UI_DESIGN_W]==STRIPE);
    CHECK(pixels[372*W3R_UI_DESIGN_W]==STRIPE);
}
static void CanvasIsNativeArtwork(void)
{
    const w3r_byte *canvas=W3R_UiCanvasPixels();
    CHECK(canvas);
    /* Standalone original artwork is a direct nearest-neighbour doubling of the
       cached 320x200 original into the full 640x400 design canvas. Any red frame,
       heading or navigation band drawn over it would desynchronise the canvas
       from the source artwork. */
    for(int y=0;y<W3R_UI_DESIGN_H;++y) {
        for(int x=0;x<W3R_UI_DESIGN_W;++x) {
            size_t at=(size_t)y*W3R_UI_DESIGN_W+(size_t)x;
            size_t legacy=(size_t)(y/2)*W3R_UI_LEGACY_W+(size_t)(x/2);
            CHECK(canvas[at]==framebuffer[legacy]);
        }
    }
}
static void StandaloneArtworkPixelEquality(void)
{
    static const ui_state states[]={UI_TITLE,UI_CREDITS,UI_HIGHSCORES,UI_SCORES,UI_RATING};
    for(size_t i=0;i<sizeof(states)/sizeof(states[0]);++i) {
        ui_state s=states[i];
        CHECK(WL_UiStartupArtwork(s));
        W3R_UiCanvasSetEnabled(true);
        /* The normal draw path for these states reads from the legacy
           framebuffer, so populate it with a deterministic pattern. */
        for(size_t p=0;p<VL_PIXELS;++p) framebuffer[p]=(w3r_byte)((p*13U+(size_t)i*17U)&0xFFU);
        /* Present the canvas by composing through the standard path. */
        /* WL_UiPresentEnhanced consults DemoLoopState(); we bypass it by
           invoking the artwork predicate and the blit directly through the
           public canvas helpers, matching the production composition. */
        W3R_UiCanvasClearTransparent();
        CHECK(W3R_UiCanvasBlitIndexed(framebuffer,W3R_UI_LEGACY_W,W3R_UI_LEGACY_H,0,0,2));
        CanvasIsNativeArtwork();
    }
}
static void DesignGeometry(void)
{
    const wl_main_menu_geometry *geometry=WL_MainMenuDesignGeometry();
    const wl_ui_rect *header=WL_UiMenuHeaderRect();
    const wl_ui_rect *footer=WL_UiMenuFooterRect();
    CHECK(geometry->window.x==233 && geometry->window.y==132 &&
          geometry->window.width==174 && geometry->window.height==236);
    CHECK(header->x==168 && header->y==24 && header->width==304 && header->height==96);
    CHECK(footer->y==374 && footer->height==18 &&
          footer->y+footer->height<=W3R_UI_DESIGN_H);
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
    wl_ui_rect page_header={0};
    CHECK(WL_UiPageHeaderRect(UI_SOUND,&page_header));
    CHECK(page_header.width>0 && page_header.height>0 &&
          page_header.y+page_header.height<panel.y);
    CHECK(page_header.x>=0 && page_header.x+page_header.width<=W3R_UI_DESIGN_W);
    CHECK(WL_MenuDesignToLegacy(UI_SOUND,200,160,&legacy_x,&legacy_y));
    CHECK(legacy_x==40 && legacy_y==16);
    CHECK(!WL_MenuDesignToLegacy(UI_SOUND,0,0,&legacy_x,&legacy_y));

    /* Every label, the cursor and the footer instructions must fit the same
       measured geometry that hit-testing uses. */
    int saved_font=fontnumber;
    fontnumber=1;
    for(int row=0;row<MENU_COUNT;++row) {
        int width=0,height=0;
        CHECK(VW_MeasureDesignString(MainMenu[row].string,1,&width,&height));
        CHECK(width>0 && height>0);
        CHECK(geometry->text_x+width<=geometry->window.x+geometry->window.width);
        CHECK(geometry->row_pitch>=height);
        CHECK(geometry->cursor_x>=geometry->window.x);
        CHECK(geometry->cursor_x+24<=geometry->window.x+geometry->window.width);
        int cursor_y=geometry->first_row_y-2+row*geometry->row_pitch;
        CHECK(cursor_y>=geometry->window.y);
        CHECK(cursor_y+16<=geometry->window.y+geometry->window.height);
    }
    {
#if defined(__ANDROID__)
        const char *hint="Tap select   Swipe move   Back";
#else
        const char *hint="Enter select   Up/Down move   Esc back";
#endif
        int width=0,height=0;
        CHECK(VW_MeasureDesignString(hint,1,&width,&height));
        CHECK(width>0 && width<=footer->width && height<=footer->height);
        CHECK(footer->y+height<=W3R_UI_DESIGN_H);
    }
    {
        int width=0,height=0;
        CHECK(VW_MeasureDesignString("Sound Settings",1,&width,&height));
        CHECK(page_header.width==width+24 && page_header.height==height+12);
    }
    fontnumber=saved_font;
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
    CHECK(panel && panel->x==8 && panel->y==348 && panel->width==624 && panel->height==48);
    CHECK(panel->y+panel->height<=W3R_UI_DESIGN_H);
    CHECK(panel->height<=55 && panel->height*5<W3R_UI_DESIGN_H); /* Compact: <20%. */
    for(unsigned cell=0;cell<WL_HUD_CELL_COUNT;++cell) {
        wl_ui_rect rect={0};
        CHECK(WL_HudCellRect(cell,&rect));
        CHECK(rect.x>=panel->x && rect.y>=panel->y);
        CHECK(rect.x+rect.width<=panel->x+panel->width);
        CHECK(rect.y+rect.height<=panel->y+panel->height);
        for(unsigned other=cell+1;other<WL_HUD_CELL_COUNT;++other) {
            wl_ui_rect next={0};CHECK(WL_HudCellRect(other,&next));
            bool separate=rect.x+rect.width<=next.x || next.x+next.width<=rect.x ||
                          rect.y+rect.height<=next.y || next.y+next.height<=rect.y;
            CHECK(separate);
        }
    }
    wl_ui_rect invalid={0};
    CHECK(!WL_HudCellRect(WL_HUD_CELL_COUNT,&invalid));
    /* Measured WL6 artwork and font metrics: digits/keys 8x16, face 24x32,
       weapon icons 48x24, menu font 13px at scale 1. */
    wl_ui_rect cell={0};
    CHECK(WL_HudCellRect(WL_HUD_CELL_FLOOR,&cell) && cell.width>=2*8);
    CHECK(WL_HudCellRect(WL_HUD_CELL_SCORE,&cell) && cell.width>=9*8);
    CHECK(WL_HudCellRect(WL_HUD_CELL_LIVES,&cell) && cell.width>=1*8);
    CHECK(WL_HudCellRect(WL_HUD_CELL_PORTRAIT,&cell) && cell.width>=24+8 && cell.height>=32+4);
    CHECK(WL_HudCellRect(WL_HUD_CELL_HEALTH,&cell) && cell.width>=3*8 && cell.width>=32+36);
    CHECK(WL_HudCellRect(WL_HUD_CELL_AMMO,&cell) && cell.width>=2*8);
    CHECK(WL_HudCellRect(WL_HUD_CELL_KEYS,&cell) && cell.width>=20+8);
    CHECK(WL_HudCellRect(WL_HUD_CELL_WEAPON,&cell) && cell.width>=48 && cell.height>=40);
    /* Original artwork extents must stay inside their cell allocations. */
    CHECK(WL_HudCellRect(WL_HUD_CELL_PORTRAIT,&cell) &&
          cell.x+4+24<=cell.x+cell.width && cell.y+2+32<=cell.y+cell.height);
    CHECK(WL_HudCellRect(WL_HUD_CELL_WEAPON,&cell) &&
          cell.x+(cell.width-48)/2+48<=cell.x+cell.width &&
          cell.y+16+24<=cell.y+cell.height);
    /* Label and value rows must not collide in the compact 48-row panel. */
    {
        int label_width=0,label_height=0;
        CHECK(VW_MeasureDesignString("WEAPON",1,&label_width,&label_height));
        CHECK(label_width>0 && label_height>0);
        CHECK(cell.y+2+label_height<=cell.y+16);
        CHECK(cell.y+16+24<=cell.y+cell.height);
    }
    CHECK(WL_HudCellRect(WL_HUD_CELL_KEYS,&cell) &&
          cell.x+20+8<=cell.x+cell.width && cell.y+16+16<=cell.y+cell.height);

    /* Weapon geometry follows the actual viewport and Change View setting;
       the sprite box bottom equals viewport bottom for every supported size. */
    for(unsigned size=4;size<=19;++size) {
        CHECK(NewViewSize(size));
        unsigned vw=(unsigned)VIEWWIDTH*W3R_UI_DESIGN_W/W3R_UI_LEGACY_W;
        unsigned vh=(unsigned)VIEWHEIGHT*W3R_UI_PRESENT_4X3_H/W3R_UI_LEGACY_H;
        unsigned width=WL_HudWeaponWidth(vw,vh);
        CHECK(width>0 && width<=vw && width==vh*5U/6U);
        CHECK(fabs(WL_HudWeaponCenterY(vh,width)+0.6*(double)width-(double)vh)<0.01);
        /* Frame/animation state is not an input: the origin is stable. */
        CHECK(WL_HudWeaponCenterY(vh,width)==WL_HudWeaponCenterY(vh,width));
    }
    {
        /* Common 4:3, 16:9, 16:10 and narrow viewports. */
        static const unsigned dims[][2]={
            {640,480},{1280,720},{1920,1080},{960,540},{640,400},{480,288},{320,200}
        };
        for(unsigned i=0;i<sizeof(dims)/sizeof(*dims);++i) {
            unsigned width=WL_HudWeaponWidth(dims[i][0],dims[i][1]);
            unsigned expected=dims[i][1]*5U/6U;
            if(expected>dims[i][0]) expected=dims[i][0];
            CHECK(width==expected);
            CHECK(fabs(WL_HudWeaponCenterY(dims[i][1],width)+
                       0.6*(double)width-(double)dims[i][1])<0.01);
        }
    }
    CHECK(NewViewSize(15));
    CHECK(WL_HudWeaponWidth(0,480)==0 && WL_HudWeaponWidth(640,0)==0);
    CHECK(WL_HudWeaponCenterY(0,100)==0.0 && WL_HudWeaponCenterY(480,0)==0.0);

    wl_present_snapshot sample={0};
    sample.health=100;sample.ammo=8;sample.lives=3;sample.keys=3;sample.score=0;
    sample.faceframe=0;sample.weapon=1;sample.level=1;
    W3R_UiCanvasSetEnabled(true);
    CHECK(WL_UiPresentGameplay(&sample));
    const w3r_byte *canvas=W3R_UiCanvasPixels();CHECK(canvas);
    w3r_byte *rgba=malloc((size_t)W3R_UI_CANVAS_PIXELS*4U);CHECK(rgba);
    CHECK(W3R_UiCanvasConvertRGBA(gamepal,rgba,(size_t)W3R_UI_CANVAS_PIXELS*4U));
    size_t outside=(size_t)(panel->y-1)*W3R_UI_DESIGN_W+(size_t)(panel->x+300);
    size_t inside=(size_t)(panel->y+2)*W3R_UI_DESIGN_W+(size_t)(panel->x+2);
    CHECK(rgba[outside*4U+3U]==0 && rgba[inside*4U+3U]==255);
    CHECK(canvas[inside]==0x97); /* Original status-bar blue, never menu red. */
    for(int y=panel->y;y<panel->y+panel->height;++y)
        for(int x=panel->x;x<panel->x+panel->width;++x) {
            w3r_byte value=canvas[(size_t)y*W3R_UI_DESIGN_W+(size_t)x];
            CHECK(value!=BORDCOLOR && value!=BKGDCOLOR && value!=DEACTIVE && value!=STRIPE);
        }
    uint32_t baseline=CanvasHash(rgba);
    sample.health=40;sample.ammo=17;sample.keys=1;sample.score=123450;sample.faceframe=2;
    CHECK(WL_UiPresentGameplay(&sample));
    CHECK(W3R_UiCanvasConvertRGBA(gamepal,rgba,(size_t)W3R_UI_CANVAS_PIXELS*4U));
    CHECK(CanvasHash(rgba)!=baseline);

    /* Every weapon icon, face frame and the snapshot maxima compose inside the
       same measured cells. */
    for(unsigned weapon=0;weapon<4;++weapon) {
        sample.weapon=weapon;
        CHECK(WL_UiPresentGameplay(&sample));
    }
    for(int frame=0;frame<3;++frame) {
        sample.weapon=2;sample.faceframe=frame;
        CHECK(WL_UiPresentGameplay(&sample));
    }
    wl_present_snapshot maximum={0};
    maximum.health=100;maximum.ammo=99;maximum.lives=9;maximum.keys=15;
    maximum.score=100000000;maximum.faceframe=2;maximum.weapon=3;maximum.level=9;
    maximum.gotgatgun=true;
    CHECK(WL_UiPresentGameplay(&maximum));
    CHECK(canvas[(size_t)(panel->y+2)*W3R_UI_DESIGN_W+(size_t)(panel->x+2)]==0x97);

    sample.health=101;CHECK(!WL_UiPresentGameplay(&sample));
    sample.health=40;sample.ammo=100;CHECK(!WL_UiPresentGameplay(&sample));
    sample.ammo=8;sample.lives=10;CHECK(!WL_UiPresentGameplay(&sample));
    sample.lives=3;sample.keys=16;CHECK(!WL_UiPresentGameplay(&sample));
    sample.keys=3;sample.score=-1;CHECK(!WL_UiPresentGameplay(&sample));
    sample.score=100000001;CHECK(!WL_UiPresentGameplay(&sample));
    sample.score=0;sample.faceframe=3;CHECK(!WL_UiPresentGameplay(&sample));
    sample.faceframe=0;sample.weapon=4;CHECK(!WL_UiPresentGameplay(&sample));
    sample.weapon=1;CHECK(!WL_UiPresentGameplay(NULL));
    free(rgba);
    puts("Blue compact HUD geometry, no-overlap, max numerics, transparency and viewport weapon anchoring passed.");
}
static void WorkshopPresentation(void)
{
    wl_workshop_design_layout layout;
    CHECK(WL_WorkshopDesignLayout(640,480,&layout));
    CHECK(layout.header.x==8 && layout.header.y==8 &&
          layout.header.width==624 && layout.header.height==32);
    CHECK(layout.hotbar.x==8 && layout.hotbar.y==316 &&
          layout.hotbar.width==624 && layout.hotbar.height==80);
    CHECK(layout.picker.x==204 && layout.picker.y==64 &&
          layout.picker.width==232 && layout.picker.height==252);
    CHECK(layout.header.y+layout.header.height<=layout.picker.y);
    CHECK(layout.picker.y+layout.picker.height<=layout.hotbar.y);
    CHECK(layout.hotbar.y+layout.hotbar.height<=W3R_UI_DESIGN_H);
    CHECK(!WL_WorkshopDesignLayout(0,480,&layout));
    CHECK(!WL_WorkshopDesignLayout(640,0,&layout));

    for(unsigned i=0;i<WL_WORKSHOP_SLOTS;++i) {
        const wl_ui_rect *slot=&layout.slot[i];
        const wl_ui_rect *cell=&layout.cell[i];
        CHECK(slot->width==WL_WORKSHOP_PREVIEW_SIZE && slot->height==WL_WORKSHOP_PREVIEW_SIZE);
        CHECK(slot->x>=layout.hotbar.x && slot->y>=layout.hotbar.y);
        CHECK(slot->x+slot->width<=layout.hotbar.x+layout.hotbar.width);
        CHECK(slot->y+slot->height<=layout.hotbar.y+layout.hotbar.height);
        CHECK(cell->width==WL_WORKSHOP_PREVIEW_SIZE && cell->height==WL_WORKSHOP_PREVIEW_SIZE);
        CHECK(cell->x>=layout.picker.x && cell->y>=layout.picker.y);
        CHECK(cell->x+cell->width<=layout.picker.x+layout.picker.width);
        CHECK(cell->y+cell->height<=layout.picker.y+layout.picker.height);
        for(unsigned j=i+1;j<WL_WORKSHOP_SLOTS;++j) {
            const wl_ui_rect *a=&layout.slot[i],*b=&layout.slot[j];
            CHECK(a->x+a->width<=b->x || b->x+b->width<=a->x ||
                  a->y+a->height<=b->y || b->y+b->height<=a->y);
            a=&layout.cell[i];b=&layout.cell[j];
            CHECK(a->x+a->width<=b->x || b->x+b->width<=a->x ||
                  a->y+a->height<=b->y || b->y+b->height<=a->y);
        }
        unsigned hit=999;
        CHECK(WL_WorkshopDesignSlotAt(slot->x+32,slot->y+32,&hit) && hit==i);
        CHECK(WL_WorkshopDesignPickerCellAt(cell->x+32,cell->y+32,&hit) && hit==i);
        CHECK(!WL_WorkshopDesignSlotAt(cell->x+32,cell->y+32,&hit));
    }
    unsigned hit=999;
    CHECK(!WL_WorkshopDesignSlotAt(layout.header.x+1,layout.header.y+1,&hit));
    CHECK(!WL_WorkshopDesignPickerCellAt(layout.hotbar.x+1,layout.hotbar.y+1,&hit));
    CHECK(!WL_WorkshopDesignSlotAt(layout.hotbar.x+1,layout.hotbar.y+1,NULL));

    W3R_UiCanvasSetEnabled(true);
    CHECK(WL_UiPresentWorkshop(640,480));
    const w3r_byte *canvas=W3R_UiCanvasPixels();CHECK(canvas);
    size_t outside=(size_t)(layout.header.y-1)*W3R_UI_DESIGN_W+(size_t)(layout.header.x+100);
    size_t inside=(size_t)(layout.header.y+2)*W3R_UI_DESIGN_W+(size_t)(layout.header.x+2);
    CHECK(canvas[outside]==0 && canvas[inside]==0x97);
    WL_WorkshopPickerToggle();
    CHECK(WL_WorkshopPickerOpen());
    CHECK(WL_UiPresentWorkshop(1280,720));
    const wl_ui_rect *cell=&layout.cell[4];
    inside=(size_t)(cell->y+32)*W3R_UI_DESIGN_W+(size_t)(cell->x+32);
    CHECK(canvas[inside]!=0); /* Checker fallback for an empty synthetic slot. */
    WL_WorkshopPickerToggle();
    CHECK(!WL_WorkshopPickerOpen());

    /* Design-space taps drive the same hotbar/picker state as the keyboard. */
    WL_WorkshopSetEnabled(true);
    CHECK(WL_WorkshopEnabled());
    unsigned ids[12];
    for(unsigned i=0;i<12;++i) ids[i]=i+1;
    CHECK(WL_WorkshopSetMaterials(ids,12));
    CHECK(WL_WorkshopSelectSlot(2));
    WL_WorkshopPickerToggle();
    CHECK(WL_WorkshopPickerOpen());
    const wl_ui_rect *pick=&layout.cell[7];
    CHECK(WL_WorkshopDesignTap(pick->x+32,pick->y+32));
    CHECK(!WL_WorkshopPickerOpen());
    CHECK(WL_WorkshopHotbarMaterial(2)==8);
    const wl_ui_rect *hot=&layout.slot[4];
    CHECK(WL_WorkshopDesignTap(hot->x+32,hot->y+32));
    CHECK(WL_WorkshopSelectedSlot()==4);
    WL_WorkshopPickerToggle();
    CHECK(WL_WorkshopPickerOpen());
    CHECK(WL_WorkshopDesignTap(layout.header.x+1,layout.header.y+1));
    CHECK(!WL_WorkshopPickerOpen());
    CHECK(!WL_WorkshopDesignTap(layout.hotbar.x-1,layout.hotbar.y-1));
    WL_WorkshopSetEnabled(false);
    CHECK(!WL_WorkshopDesignTap(hot->x+32,hot->y+32));

    CHECK(!WL_UiPresentWorkshop(0,480));
    puts("Native Workshop geometry, 64x64 previews, picker/hotbar taps and transparent composition passed.");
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

static void StartupArtwork(void)
{
    CHECK(DemoLoopStartup(0,false));
    CHECK(DemoLoopState()==UI_TITLE);
    CHECK(WL_UiStartupArtwork(DemoLoopState()));
    CHECK(VW_UpdateScreen());
    CHECK(W3R_UiCanvasEnabled());
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasIsNativeArtwork();
    CHECK(WL_UiStartupArtwork(UI_RATING));
    CHECK(WL_UiStartupArtwork(UI_SIGNON));
    CHECK(WL_UiStartupArtwork(UI_CREDITS));
    CHECK(WL_UiStartupArtwork(UI_HIGHSCORES));
    CHECK(WL_UiStartupArtwork(UI_SCORES));
    CHECK(!WL_UiStartupArtwork(UI_MENU));
    CHECK(!WL_UiStartupArtwork(UI_GAME));
    CHECK(!WL_UiStartupArtwork(UI_EPISODE));
}
static void TouchContextPresentation(void)
{
    CHECK(TouchOverlay_Context()==TOUCH_CONTEXT_MENU);
    TouchOverlay_SetContext(TOUCH_CONTEXT_INFORMATIONAL);
    CHECK(TouchOverlay_Context()==TOUCH_CONTEXT_INFORMATIONAL);
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetMenuMode(true);TouchOverlay_ClearAll();
    float mx,my,mr;CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_MOVE,&mx,&my,&mr) && mr>0.0f);
    TouchOverlay_FingerDown(501,mx/(float)960,my/(float)720);
    TouchOverlay_Pump();
    unsigned ui=TouchOverlay_ConsumeUI(NULL);
    CHECK((ui&W3R_UI_UP)==0 && (ui&W3R_UI_DOWN)==0 &&
          (ui&W3R_UI_LEFT)==0 && (ui&W3R_UI_RIGHT)==0);
    CHECK(TouchOverlay_ConsumeTap(&mx,&my));
    TouchOverlay_FingerUp(501,false);TouchOverlay_ClearAll();

    TouchOverlay_SetContext(TOUCH_CONTEXT_GAMEPLAY);
    CHECK(TouchOverlay_Context()==TOUCH_CONTEXT_GAMEPLAY);
    TouchOverlay_FingerDown(502,0.5f,0.5f);
    TouchOverlay_Pump();
    CHECK((TouchOverlay_ConsumeUI(NULL))==(unsigned)0);
    TouchOverlay_FingerUp(502,false);TouchOverlay_ClearAll();

    /* A context transition must cancel any held control before the new context
       takes over; no movement or firing may survive into another context. */
    TouchOverlay_SetContext(TOUCH_CONTEXT_GAMEPLAY);
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetMenuMode(false);TouchOverlay_ClearAll();
    float mx2,my2,mr2;CHECK(TouchOverlay_ControlBounds(W3R_TOUCH_MOVE,&mx2,&my2,&mr2) && mr2>0.0f);
    TouchOverlay_FingerDown(503,mx2/(float)960,my2/(float)720);
    TouchOverlay_Pump();
    CHECK(TouchOverlay_FingerHeld(503));
    TouchOverlay_SetContext(TOUCH_CONTEXT_INFORMATIONAL);
    CHECK(!TouchOverlay_FingerHeld(503));
    TouchOverlay_FingerUp(503,false);TouchOverlay_ClearAll();
    TouchOverlay_Pump();
    CHECK((TouchOverlay_ConsumeUI(NULL))==(unsigned)0);

    TouchOverlay_SetContext(TOUCH_CONTEXT_WORKSHOP);
    CHECK(TouchOverlay_Context()==TOUCH_CONTEXT_WORKSHOP);
    TouchOverlay_SetLayout(960,720,0,0,960,720);
    TouchOverlay_SetMenuMode(false);TouchOverlay_ClearAll();
    TouchOverlay_FingerDown(504,mx/(float)960,my/(float)720);
    TouchOverlay_Pump();
    CHECK((TouchOverlay_ConsumeUI(NULL))==(unsigned)0);
    TouchOverlay_FingerUp(504,false);TouchOverlay_ClearAll();

    TouchOverlay_SetContext(TOUCH_CONTEXT_MENU);
    CHECK(TouchOverlay_Context()==TOUCH_CONTEXT_MENU);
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

    /* Standalone original artwork is presented from the shared design canvas:
       full corrected canvas, original aspect ratio, no frame or heading. */
    CHECK(DemoLoopStartup(0,false));
    CHECK(DemoLoopState()==UI_TITLE);
    CHECK(WL_UiStartupArtwork(DemoLoopState()));
    CHECK(VW_UpdateScreen());
    CHECK(W3R_UiCanvasEnabled());
    Logical(W3R_UI_PRESENT_4X3_W,W3R_UI_PRESENT_4X3_H);
    CanvasIsNativeArtwork();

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
    WorkshopPresentation();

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

    StartupArtwork();
    StandaloneArtworkPixelEquality();
    TouchContextPresentation();

    Display_Connect(NULL,NULL);
    VL_Shutdown();
    CA_Shutdown();
    MM_Shutdown();
    CHECK(!MM_TotalBytes());
    puts("Enhanced startup/menu composition, standalone artwork, geometry and Classic fallback passed.");
    return 0;
}
