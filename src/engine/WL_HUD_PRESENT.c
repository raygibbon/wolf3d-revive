/* SPDX-License-Identifier: GPL-2.0-only */
/* Native Enhanced HUD composition. This module owns design-space geometry and
   writes only the shared UI canvas; the raycaster, framebuffer and simulation
   are never modified. */
#include "WL_HUD_PRESENT.h"
#include "WL_MENU.h"
#include "ID_CA.h"
#include "ID_VH.h"
#include <stdio.h>

/* Status-bar palette colours from the original WL6 bar. Red belongs only to
   the menu system; these indices are the original blue/bevel artwork colours. */
enum {
    hud_blue = 0x97,
    hud_dark = 0x7f,
    hud_darker = 0x9f,
    hud_bevel = 0x8a,
    hud_text = 0x88,
    hud_dim = 0x8c
};

/* Design content is 640x400; the compact bar occupies only 48 rows. Cells are
   computed from measured WL6 artwork (digits/keys 8x16, face 24x32, weapon
   icons 48x24) and scale-1 font metrics (13px high). The 40-row cell keeps the
   label row and the 16/24px value row vertically disjoint. */
static const wl_ui_rect hud_panel = { 8, 348, 624, 48 };
static const wl_ui_rect hud_cells[WL_HUD_CELL_COUNT] = {
    {  20, 352,  52, 40 }, /* FLOOR: 2 digits */
    {  80, 352, 104, 40 }, /* SCORE: 9 digits at maximum */
    { 192, 352,  48, 40 }, /* LIVES: 1 digit */
    { 248, 352,  32, 40 }, /* PORTRAIT: 24x32 face */
    { 288, 352,  76, 40 }, /* HEALTH: 3 digits plus compact bar */
    { 372, 352,  56, 40 }, /* AMMO: 2 digits */
    { 436, 352,  72, 40 }, /* KEYS: two 8x16 icons */
    { 516, 352, 112, 40 }  /* WEAPON: 48x24 icon */
};

const wl_ui_rect *WL_HudDesignRect(void) { return &hud_panel; }
bool WL_HudCellRect(unsigned cell, wl_ui_rect *rect)
{
    if(!rect || cell>=WL_HUD_CELL_COUNT) return false;
    *rect=hud_cells[cell];return true;
}

unsigned WL_HudWeaponWidth(unsigned view_width,unsigned view_height)
{
    uint64_t width;
    if(!view_width || !view_height) return 0;
    /* Original first-person scaling: sprite box height is 1.2 * width and
       fills the playable viewport height. Clamp only for a narrower viewport. */
    width=(uint64_t)view_height*5U/6U;
    if(width>(uint64_t)view_width) width=view_width;
    return width>0xFFFFFFFFU?0:(unsigned)width;
}
double WL_HudWeaponCenterY(unsigned view_height,unsigned weapon_width)
{
    if(!view_height || !weapon_width) return 0.0;
    /* Shape() draws a box of height 1.2 * width around this centre. Solving
       centre + 0.6 * width = view_height anchors the box to viewport bottom. */
    return (double)view_height-0.6*(double)weapon_width;
}

static bool Label(const char *text,int x,int y,w3r_byte color)
{
    return VW_DrawDesignString(text,x,y,1,color);
}
/* The WL6 digit, key and weapon-icon chunks reserve 0x97 as their background.
   Skipping only that explicit index prevents rectangular blocks without
   making legitimate blue artwork elsewhere transparent. */
static bool Asset(int x,int y,int chunk)
{
    return VWB_DrawDesignPicTransparent(x,y,chunk,1,hud_blue);
}
static bool Number(int value,unsigned width,int x,int y)
{
    char text[16];
    int n=snprintf(text,sizeof(text),"%d",value<0?0:value);
    if(n<0 || (size_t)n>=sizeof(text)) return false;
    unsigned length=(unsigned)n;
    if(length>width) {
        const char *tail=text+(size_t)(length-width);
        for(unsigned i=0;i<width;++i)
            if(!Asset(x+(int)i*8,y,N_0PIC+(unsigned char)tail[i]-'0')) return false;
        return true;
    }
    for(unsigned i=0;i<width-length;++i)
        if(!Asset(x+(int)i*8,y,N_BLANKPIC)) return false;
    for(unsigned i=0;i<length;++i)
        if(!Asset(x+(int)(width-length+i)*8,y,N_0PIC+(unsigned char)text[i]-'0')) return false;
    return true;
}
static bool Floor(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_FLOOR];
    return Label("FLOOR",c->x,c->y+2,hud_text) &&
           Number((int)snapshot->level%10+1,2,c->x,c->y+16);
}
static bool Score(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_SCORE];
    /* The snapshot permits 100000000: nine digits at 8px each. */
    return Label("SCORE",c->x,c->y+2,hud_text) &&
           Number(snapshot->score,9,c->x,c->y+16);
}
static bool Lives(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_LIVES];
    return Label("LIVES",c->x,c->y+2,hud_text) &&
           Number(snapshot->lives,1,c->x,c->y+16);
}
static bool Portrait(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_PORTRAIT];
    int face=snapshot->health?FACE1APIC+3*((100-snapshot->health)/16)+snapshot->faceframe:FACE8APIC;
    if(snapshot->gotgatgun) face=GOTGATLINGPIC;
    /* Face artwork has legitimate 0x00 and 0x97 pixels; draw it opaque. Its
       own blue background matches the bar, so no rectangle is introduced. */
    return VWB_DrawDesignPic(c->x+4,c->y+2,face,1);
}
static bool Health(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_HEALTH];
    if(!Label("HEALTH",c->x,c->y+2,hud_text) ||
       !Number(snapshot->health,3,c->x,c->y+16)) return false;
    W3R_UiCanvasFillDesign(c->x+32,c->y+20,36,8,hud_dark);
    int filled=(snapshot->health*36+50)/100;
    if(filled>0) W3R_UiCanvasFillDesign(c->x+32,c->y+20,filled,8,hud_bevel);
    return true;
}
static bool Ammo(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_AMMO];
    return Label("AMMO",c->x,c->y+2,hud_text) &&
           Number(snapshot->ammo,2,c->x,c->y+16);
}
static bool Keys(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_KEYS];
    return Label("KEYS",c->x,c->y+2,hud_text) &&
           Asset(c->x+4,c->y+16,(snapshot->keys&1)?GOLDKEYPIC:NOKEYPIC) &&
           Asset(c->x+20,c->y+16,(snapshot->keys&2)?SILVERKEYPIC:NOKEYPIC);
}
static bool Weapon(const wl_present_snapshot *snapshot)
{
    const wl_ui_rect *c=&hud_cells[WL_HUD_CELL_WEAPON];
    return Label("WEAPON",c->x,c->y+2,hud_text) &&
           Asset(c->x+(c->width-48)/2,c->y+16,KNIFEPIC+(int)snapshot->weapon);
}
static void Bevel(void)
{
    W3R_UiCanvasFillDesign(hud_panel.x,hud_panel.y,hud_panel.width,hud_panel.height,hud_blue);
    W3R_UiCanvasHLineDesign(hud_panel.x,hud_panel.x+hud_panel.width-1,
                            hud_panel.y,hud_dark);
    W3R_UiCanvasVLineDesign(hud_panel.y,hud_panel.y+hud_panel.height-1,
                            hud_panel.x,hud_dark);
    W3R_UiCanvasHLineDesign(hud_panel.x,hud_panel.x+hud_panel.width-1,
                            hud_panel.y+hud_panel.height-1,hud_darker);
    W3R_UiCanvasVLineDesign(hud_panel.y,hud_panel.y+hud_panel.height-1,
                            hud_panel.x+hud_panel.width-1,hud_darker);
    W3R_UiCanvasHLineDesign(hud_panel.x+1,hud_panel.x+hud_panel.width-2,
                            hud_panel.y+1,hud_bevel);
    W3R_UiCanvasVLineDesign(hud_panel.y+1,hud_panel.y+hud_panel.height-2,
                            hud_panel.x+1,hud_bevel);
    static const int separators[]={ 76,188,244,284,368,432,512 };
    for(unsigned i=0;i<sizeof(separators)/sizeof(*separators);++i)
        W3R_UiCanvasVLineDesign(hud_panel.y+6,hud_panel.y+hud_panel.height-6,
                                separators[i],hud_dark);
}
bool WL_HudCompose(const wl_present_snapshot *snapshot)
{
    if(!W3R_UiCanvasEnabled() || !snapshot ||
        snapshot->health<0 || snapshot->health>100 || snapshot->ammo<0 || snapshot->ammo>99 ||
        snapshot->lives<0 || snapshot->lives>9 || snapshot->keys<0 || snapshot->keys>15 ||
        snapshot->score<0 || snapshot->score>100000000 || snapshot->faceframe<0 ||
        snapshot->faceframe>2 || snapshot->weapon>3) return false;
    W3R_UiCanvasClearTransparent();
    Bevel();
    fontnumber=1;
    return Floor(snapshot) && Score(snapshot) && Lives(snapshot) && Portrait(snapshot) &&
           Health(snapshot) && Ammo(snapshot) && Keys(snapshot) && Weapon(snapshot);
}
