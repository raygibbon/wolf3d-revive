/* SPDX-License-Identifier: GPL-2.0-only */
/* Native Enhanced Workshop composition. The editing world and all input state
   remain owned by WL_WORKSHOP; this module only writes the transparent UI
   canvas using the same 640x400 design coordinates as menus and HUD. */
#include "WL_WORKSHOP_PRESENT.h"
#include "WL_DEF.h"
#include "ID_PM.h"
#include "ID_VH.h"
#include "WL_WORLD_EDIT.h"
#include <stdio.h>
#include <string.h>

enum {
    ui_blue = 0x97,
    ui_dark = 0x7f,
    ui_darker = 0x9f,
    ui_bevel = 0x8a,
    ui_text = 0x88,
    ui_highlight = 0x13
};

/* The top strip and bottom hotbar stay outside every supported gameplay
   viewport (the largest Change View size ends at design y=312). The picker is
   a temporary centred overlay; closing it restores the full editing space. */
static const wl_ui_rect ws_header = { 8, 8, 624, 32 };
static const wl_ui_rect ws_hotbar = { 8, 316, 624, 80 };
static const wl_ui_rect ws_picker = { 204, 64, 232, 252 };
static const wl_ui_rect ws_slot[WL_WORKSHOP_SLOTS] = {
    {  16, 322, 64, 64 }, {  84, 322, 64, 64 }, { 152, 322, 64, 64 },
    { 220, 322, 64, 64 }, { 288, 322, 64, 64 }, { 356, 322, 64, 64 },
    { 424, 322, 64, 64 }, { 492, 322, 64, 64 }, { 560, 322, 64, 64 }
};
static const wl_ui_rect ws_cell[WL_WORKSHOP_SLOTS] = {
    { 220,  88, 64, 64 }, { 292,  88, 64, 64 }, { 364,  88, 64, 64 },
    { 220, 160, 64, 64 }, { 292, 160, 64, 64 }, { 364, 160, 64, 64 },
    { 220, 232, 64, 64 }, { 292, 232, 64, 64 }, { 364, 232, 64, 64 }
};

static const wl_workshop_design_layout design_layout = {
    { 8, 8, 624, 32 }, { 8, 316, 624, 80 }, { 204, 64, 232, 252 },
    {
        {  16, 322, 64, 64 }, {  84, 322, 64, 64 }, { 152, 322, 64, 64 },
        { 220, 322, 64, 64 }, { 288, 322, 64, 64 }, { 356, 322, 64, 64 },
        { 424, 322, 64, 64 }, { 492, 322, 64, 64 }, { 560, 322, 64, 64 }
    },
    {
        { 220,  88, 64, 64 }, { 292,  88, 64, 64 }, { 364,  88, 64, 64 },
        { 220, 160, 64, 64 }, { 292, 160, 64, 64 }, { 364, 160, 64, 64 },
        { 220, 232, 64, 64 }, { 292, 232, 64, 64 }, { 364, 232, 64, 64 }
    }
};

bool WL_WorkshopDesignLayout(unsigned scene_width,unsigned scene_height,
                             wl_workshop_design_layout *layout)
{
    wl_ui_rect content;
    if(!layout || scene_width<W3R_UI_DESIGN_W/2 || scene_height<W3R_UI_DESIGN_H/2) return false;
    if(!W3R_UiFitCorrected((int)scene_width,(int)scene_height,&content) ||
       content.width<W3R_UI_DESIGN_W/2 || content.height<W3R_UI_DESIGN_H/2) return false;
    *layout=design_layout;
    return true;
}
bool WL_WorkshopDesignSlotAt(int x,int y,unsigned *slot)
{
    if(!slot) return false;
    for(unsigned i=0;i<WL_WORKSHOP_SLOTS;++i) {
        const wl_ui_rect *r=&ws_slot[i];
        if(x>=r->x && y>=r->y && x<r->x+r->width && y<r->y+r->height) {
            *slot=i;return true;
        }
    }
    return false;
}
bool WL_WorkshopDesignPickerCellAt(int x,int y,unsigned *cell)
{
    if(!cell) return false;
    for(unsigned i=0;i<WL_WORKSHOP_SLOTS;++i) {
        const wl_ui_rect *r=&ws_cell[i];
        if(x>=r->x && y>=r->y && x<r->x+r->width && y<r->y+r->height) {
            *cell=i;return true;
        }
    }
    return false;
}
static bool Inside(const wl_ui_rect *r,int x,int y)
{ return r && x>=r->x && y>=r->y && x<r->x+r->width && y<r->y+r->height; }
bool WL_WorkshopDesignTap(int x,int y)
{
    unsigned index=0;
    if(!WL_WorkshopEnabled()) return false;
    if(WL_WorkshopPickerOpen()) {
        /* The picker is modal: a cell assigns, a tap outside dismisses it. */
        if(WL_WorkshopDesignPickerCellAt(x,y,&index)) {
            (void)WL_WorkshopPickerAssign(index);
            return true;
        }
        if(!Inside(&ws_picker,x,y)) WL_WorkshopPickerToggle();
        return true;
    }
    if(WL_WorkshopDesignSlotAt(x,y,&index)) {
        (void)WL_WorkshopSelectSlot(index);
        return true;
    }
    return false;
}

static void Panel(const wl_ui_rect *r)
{
    W3R_UiCanvasFillDesign(r->x,r->y,r->width,r->height,ui_blue);
    W3R_UiCanvasHLineDesign(r->x,r->x+r->width-1,r->y,ui_dark);
    W3R_UiCanvasVLineDesign(r->y,r->y+r->height-1,r->x,ui_dark);
    W3R_UiCanvasHLineDesign(r->x,r->x+r->width-1,r->y+r->height-1,ui_darker);
    W3R_UiCanvasVLineDesign(r->y,r->y+r->height-1,r->x+r->width-1,ui_darker);
    W3R_UiCanvasHLineDesign(r->x+1,r->x+r->width-2,r->y+1,ui_bevel);
    W3R_UiCanvasVLineDesign(r->y+1,r->y+r->height-2,r->x+1,ui_bevel);
}
static bool Label(const char *text,int x,int y,w3r_byte color)
{ return VW_DrawDesignString(text,x,y,1,color); }
static bool Centered(const char *text,int y,w3r_byte color)
{
    int width=0,height=0;
    if(!VW_MeasureDesignString(text,1,&width,&height)) return false;
    return Label(text,(W3R_UI_DESIGN_W-width)/2,y,color);
}
static bool FitText(char *line,size_t size,int max_width)
{
    int width=0,height=0;
    if(!line || !size || !VW_MeasureDesignString(line,1,&width,&height)) return false;
    while(width>max_width) {
        size_t length=strlen(line);
        if(length<=1) { line[0]=0;break; }
        line[length-1]=0;
        if(!VW_MeasureDesignString(line,1,&width,&height)) return false;
    }
    return true;
}
static void Checker(int x,int y)
{
    for(int row=0;row<WL_WORKSHOP_PREVIEW_SIZE/4;++row)
        for(int col=0;col<WL_WORKSHOP_PREVIEW_SIZE/4;++col)
            W3R_UiCanvasFillDesign(x+col*4,y+row*4,4,4,
                                   ((row+col)&1)?ui_dark:ui_darker);
}
static bool Texture(int x,int y,unsigned id)
{
    size_t length=0;
    const w3r_byte *page;
    if(!id) { Checker(x,y);return true; }
    page=PM_GetPage((id-1U)*2U,&length);
    if(!page || length<(size_t)WL_WORKSHOP_PREVIEW_SIZE*WL_WORKSHOP_PREVIEW_SIZE) {
        Checker(x,y);return true;
    }
    return W3R_UiCanvasBlitIndexed(page,WL_WORKSHOP_PREVIEW_SIZE,
                                   WL_WORKSHOP_PREVIEW_SIZE,x,y,1);
}
static bool ValidTarget(const wl_workshop_target *target)
{
    return target && ((target->has_place && target->place_result==WL_EDIT_OK) ||
                      (target->has_remove && target->remove_result==WL_EDIT_OK));
}
static void Crosshair(void)
{
    const wl_workshop_target *target=WL_WorkshopTarget();
    w3r_byte color=ValidTarget(target)?ui_highlight:ui_text;
    int cx=(VIEWX+(int)VIEWWIDTH/2)*2,cy=(VIEWY+(int)VIEWHEIGHT/2)*2;
    enum { arm=12,gap=3 };
    W3R_UiCanvasHLineDesign(cx-arm,cx-gap,cy,color);
    W3R_UiCanvasHLineDesign(cx+gap,cx+arm,cy,color);
    W3R_UiCanvasVLineDesign(cy-arm,cy-gap,cx,color);
    W3R_UiCanvasVLineDesign(cy+gap,cy+arm,cx,color);
}
static bool DrawHeader(void)
{
    const wl_workshop_target *target=WL_WorkshopTarget();
    char line[128];
    Panel(&ws_header);
    Label("WORKSHOP",ws_header.x+8,ws_header.y+4,ui_highlight);
    if(target && target->hit)
        (void)snprintf(line,sizeof(line),"W%u P%d,%d %s  R%d,%d %s  FIRE=PLACE USE=REMOVE `=EXIT",
                       WL_WorkshopWall(),target->place_x,target->place_y,
                       WL_EditResultName(target->place_result),
                       target->remove_x,target->remove_y,
                       WL_EditResultName(target->remove_result));
    else
        (void)snprintf(line,sizeof(line),"W%u NO TARGET  FIRE=PLACE USE=REMOVE `=EXIT",
                       WL_WorkshopWall());
    if(!FitText(line,sizeof(line),ws_header.width-160)) return false;
    return Label(line,ws_header.x+88,ws_header.y+5,
                 ValidTarget(target)?ui_highlight:ui_text);
}
static bool DrawHotbar(void)
{
    unsigned selected=WL_WorkshopSelectedSlot();
    Panel(&ws_hotbar);
    for(unsigned i=0;i<WL_WORKSHOP_SLOTS;++i) {
        const wl_ui_rect *r=&ws_slot[i];
        unsigned id=WL_WorkshopHotbarMaterial(i);
        w3r_byte border=i==selected?ui_highlight:ui_dark;
        if(!Texture(r->x,r->y,id)) return false;
        W3R_UiCanvasRectDesign(r->x,r->y,r->width,r->height,border,border);
        W3R_UiCanvasFillDesign(r->x+2,r->y+2,12,12,ui_darker);
        char digit[2]={(char)('1'+(int)i),0};
        if(!Label(digit,r->x+4,r->y+2,i==selected?ui_highlight:ui_text)) return false;
    }
    return true;
}
static bool DrawPicker(void)
{
    if(!WL_WorkshopPickerOpen()) return true;
    unsigned count=WL_WorkshopPickerPageCount(),page=WL_WorkshopPickerPage();
    if(count && page>=count) page=count-1;
    unsigned current=WL_WorkshopHotbarMaterial(WL_WorkshopSelectedSlot());
    char line[96];
    Panel(&ws_picker);
    (void)snprintf(line,sizeof(line),"TILE PICKER  PAGE %u/%u",count?page+1:0,count);
    if(!Centered(line,ws_picker.y+4,ui_highlight)) return false;
    for(unsigned i=0;i<WL_WORKSHOP_SLOTS;++i) {
        const wl_ui_rect *r=&ws_cell[i];
        unsigned index=page*WL_WORKSHOP_SLOTS+i;
        unsigned id=WL_WorkshopMaterialAt(index);
        w3r_byte border=(id && id==current)?ui_highlight:ui_dark;
        if(!Texture(r->x,r->y,id)) return false;
        W3R_UiCanvasRectDesign(r->x,r->y,r->width,r->height,border,border);
        W3R_UiCanvasFillDesign(r->x+2,r->y+2,12,12,ui_darker);
        char digit[2]={(char)('1'+(int)i),0};
        if(!Label(digit,r->x+4,r->y+2,border)) return false;
    }
    return Centered("1-9 ASSIGN   E CLOSE",ws_picker.y+ws_picker.height-14,ui_text);
}

bool WL_WorkshopCompose(unsigned scene_width,unsigned scene_height)
{
    wl_workshop_design_layout layout;
    if(!W3R_UiCanvasEnabled() ||
       !WL_WorkshopDesignLayout(scene_width,scene_height,&layout)) return false;
    W3R_UiCanvasClearTransparent();
    int saved_font=fontnumber;
    w3r_byte saved_color=fontcolor;
    fontnumber=1;
    Crosshair();
    bool ok=DrawHeader() && DrawHotbar() && DrawPicker();
    fontnumber=saved_font;fontcolor=saved_color;
    return ok;
}
