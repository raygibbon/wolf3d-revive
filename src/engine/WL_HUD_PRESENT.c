/* SPDX-License-Identifier: GPL-2.0-only */
/* Native Enhanced HUD composition. This module owns design-space geometry and
   writes only the shared UI canvas; the raycaster, framebuffer and simulation
   are never modified. */
#include "WL_HUD_PRESENT.h"
#include "WL_ASPECT.h"
#include "WL_MENU.h"
#include "ID_CA.h"
#include "ID_VH.h"
#include <stdio.h>

/* Design content is 640x400 and maps to a corrected 4:3 640x480 image. The
   world viewport ends at design y=304, so the HUD starts exactly below it but
   owns independent cells rather than reusing the original 320x40 strip. */
static const wl_ui_rect hud_panel = { 8, 304, 624, 88 };
static const wl_ui_rect hud_cells[WL_HUD_CELL_COUNT] = {
    { 20, 312, 168, 72 }, { 200, 312, 228, 72 }, { 440, 312, 176, 72 }
};
/* One weapon decision in design pixels. It is deliberately not v.h/1.2. */
enum { weapon_design_width = 256, weapon_design_center_y = 164 };

const wl_ui_rect *WL_HudDesignRect(void) { return &hud_panel; }
bool WL_HudCellRect(unsigned cell, wl_ui_rect *rect)
{
    if(!rect || cell>=WL_HUD_CELL_COUNT) return false;
    *rect=hud_cells[cell];return true;
}
static bool DesignContent(unsigned scene_width,unsigned scene_height,wl_rectangle *content)
{
    if(!content || !scene_width || !scene_height) return false;
    wl_rectangle scene={0,0,scene_width,scene_height};
    return WL_AspectFit(scene.width,scene.height,4,3,content);
}
unsigned WL_HudWeaponWidth(unsigned scene_width,unsigned scene_height)
{
    wl_rectangle content;
    if(!DesignContent(scene_width,scene_height,&content)) return 0;
    return (unsigned)(((uint64_t)weapon_design_width*(uint64_t)content.width)/
                      (uint64_t)W3R_UI_DESIGN_W);
}
double WL_HudWeaponCenterY(unsigned scene_width,unsigned scene_height)
{
    wl_rectangle content;
    if(!DesignContent(scene_width,scene_height,&content)) return 0.0;
    /* The fitted content height is already the corrected 4:3 height, so design
       y scales by content.height/design_h; the residual offset letterboxes it. */
    return (double)weapon_design_center_y*(double)content.height/
            (double)W3R_UI_DESIGN_H+(double)(scene_height-content.height)/2;
}

static bool Label(const char *text,int x,int y,w3r_byte color)
{
    return VW_DrawDesignString(text,x,y,1,color);
}
static bool Number(int value,unsigned width,int x,int y,int scale)
{
    char text[16];
    int n=snprintf(text,sizeof(text),"%d",value<0?0:value);
    if(n<0 || (size_t)n>=sizeof(text)) return false;
    unsigned length=(unsigned)n;
    if(length>width) {
        const char *tail=text+(size_t)(length-width);
        for(unsigned i=0;i<width;++i)
            if(!VWB_DrawDesignPic(x+(int)i*8*scale,y,N_0PIC+(unsigned char)tail[i]-'0',scale)) return false;
        return true;
    }
    for(unsigned i=0;i<width-length;++i)
        if(!VWB_DrawDesignPic(x+(int)i*8*scale,y,N_BLANKPIC,scale)) return false;
    for(unsigned i=0;i<length;++i)
        if(!VWB_DrawDesignPic(x+(int)(width-length+i)*8*scale,y,
                              N_0PIC+(unsigned char)text[i]-'0',scale)) return false;
    return true;
}
static bool Health(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *cell=&hud_cells[WL_HUD_CELL_HEALTH];
    int face=snapshot->health?FACE1APIC+3*((100-snapshot->health)/16)+snapshot->faceframe:FACE8APIC;
    if(snapshot->gotgatgun) face=GOTGATLINGPIC;
    if(!VWB_DrawDesignPic(cell->x+8,cell->y+2,face,2)) return false;
    if(!Label("HEALTH",cell->x+48,cell->y+2,TEXTCOLOR) ||
       !Number(snapshot->health,3,cell->x+48,cell->y+18,2)) return false;
    int bar=(cell->x+100),width=56;
    W3R_UiCanvasFillDesign(bar,cell->y+24,width,8,DEACTIVE);
    int filled=(snapshot->health>100||snapshot->health<0)?0:(snapshot->health*width+50)/100;
    if(filled>0) W3R_UiCanvasFillDesign(bar,cell->y+24,filled,8,HIGHLIGHT);
    return true;
}
static bool Combat(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *cell=&hud_cells[WL_HUD_CELL_COMBAT];
    unsigned level=snapshot->level%10+1;
    return Label("LEVEL",cell->x+4,cell->y+2,TEXTCOLOR) &&
           Number((int)level,2,cell->x+48,cell->y+2,2) &&
           Label("AMMO",cell->x+4,cell->y+28,TEXTCOLOR) &&
           Number(snapshot->ammo,3,cell->x+48,cell->y+28,2) &&
           Label("SCORE",cell->x+4,cell->y+52,TEXTCOLOR) &&
           Number(snapshot->score,6,cell->x+48,cell->y+50,2);
}
static bool Status(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *cell=&hud_cells[WL_HUD_CELL_STATUS];
    if(!VWB_DrawDesignPic(cell->x+8,cell->y+2,
                          (snapshot->keys&1)?GOLDKEYPIC:NOKEYPIC,2)) return false;
    if(!VWB_DrawDesignPic(cell->x+32,cell->y+2,
                          (snapshot->keys&2)?SILVERKEYPIC:NOKEYPIC,2)) return false;
    if(!Number(snapshot->lives,1,cell->x+76,cell->y+2,2)) return false;
    if(!VWB_DrawDesignPic(cell->x+112,cell->y+2,
                          KNIFEPIC+(int)snapshot->weapon,2)) return false;
    return Label("KEYS",cell->x+8,cell->y+50,DEACTIVE) &&
           Label("LIVES",cell->x+72,cell->y+50,DEACTIVE) &&
           Label("WEAPON",cell->x+104,cell->y+50,DEACTIVE);
}
bool WL_HudCompose(const wl_present_snapshot *snapshot)
{
    if(!W3R_UiCanvasEnabled() || !snapshot ||
       snapshot->health<0 || snapshot->health>100 || snapshot->ammo<0 || snapshot->ammo>99 ||
       snapshot->lives<0 || snapshot->lives>9 || snapshot->keys<0 || snapshot->keys>15 ||
       snapshot->score<0 || snapshot->score>100000000 || snapshot->faceframe<0 ||
       snapshot->faceframe>2 || snapshot->weapon>3) return false;
    W3R_UiCanvasClearTransparent();
    W3R_UiCanvasFillDesign(hud_panel.x,hud_panel.y,hud_panel.width,hud_panel.height,BKGDCOLOR);
    (void)W3R_UiCanvasRectDesign(hud_panel.x,hud_panel.y,hud_panel.width,hud_panel.height,
                                 BORD2COLOR,DEACTIVE);
    W3R_UiCanvasHLineDesign(hud_panel.x+1,hud_panel.x+hud_panel.width-2,
                            hud_panel.y+1,STRIPE);
    W3R_UiCanvasVLineDesign(hud_cells[0].y+2,hud_cells[0].y+hud_cells[0].height-2,
                            hud_cells[1].x-12,DEACTIVE);
    W3R_UiCanvasVLineDesign(hud_cells[0].y+2,hud_cells[0].y+hud_cells[0].height-2,
                            hud_cells[2].x-12,DEACTIVE);
    fontnumber=1;
    return Health(snapshot) && Combat(snapshot) && Status(snapshot);
}
