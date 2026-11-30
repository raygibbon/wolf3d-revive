/* SPDX-License-Identifier: GPL-2.0-only */
#include "engine/WL_UI_CANVAS.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { if(!(condition)) { \
    fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#condition); return 1; } } while(0)

static int Geometry(void)
{
    int x=0,y=0;
    CHECK(W3R_UI_LEGACY_W==320 && W3R_UI_LEGACY_H==200);
    CHECK(W3R_UI_DESIGN_W==640 && W3R_UI_DESIGN_H==400);
    CHECK(W3R_UI_PRESENT_4X3_W==640 && W3R_UI_PRESENT_4X3_H==480);
    CHECK(W3R_UiLegacyToDesign(100,95,&x,&y) && x==200 && y==190);
    CHECK(W3R_UiDesignToLegacy(x,y,&x,&y) && x==100 && y==95);
    CHECK(!W3R_UiLegacyToDesign(320,0,&x,&y));
    CHECK(!W3R_UiDesignToLegacy(0,400,&x,&y));

    /* Classic row 5 is displayed at logical y=114 before any menu hit-test. */
    CHECK(W3R_UiLegacyToCorrected(100,95,&x,&y) && x==100 && y==114);
    CHECK(W3R_UiCorrectedToLegacy(x,y,&x,&y) && x==100 && y==95);
    CHECK(W3R_UiDesignToPresentation(200,200,&x,&y) && x==200 && y==240);

    /* The same original row is at logical y=228 on the Enhanced 640x480
       presentation; both spaces must invert to the same 320x200 menu row. */
    CHECK(W3R_UiLegacyToLogical(100,95,320,240,false,&x,&y) && x==100 && y==114);
    CHECK(W3R_UiLogicalToLegacy(x,y,320,240,false,&x,&y) && x==100 && y==95);
    CHECK(W3R_UiLegacyToLogical(100,95,640,480,true,&x,&y) && x==200 && y==228);
    CHECK(W3R_UiLogicalToLegacy(x,y,640,480,true,&x,&y) && x==100 && y==95);
    CHECK(!W3R_UiLogicalToLegacy(640,0,640,480,true,&x,&y));
    CHECK(!W3R_UiLogicalToLegacy(0,480,640,480,true,&x,&y));
    CHECK(!W3R_UiLogicalToLegacy(-1,0,640,480,true,&x,&y));
    CHECK(W3R_UiNormalizedToLegacy(0.5f,0.48f,640,480,true,&x,&y) && x==160 && y==95);
    CHECK(!W3R_UiNormalizedToLegacy(-0.01f,0.5f,640,480,true,&x,&y));

    wl_ui_rect rect;
    CHECK(W3R_UiFitCorrected(1280,720,&rect) && rect.x==160 && rect.y==0 &&
          rect.width==960 && rect.height==720);
    CHECK(W3R_UiFitCorrected(640,480,&rect) && rect.x==0 && rect.y==0 &&
          rect.width==640 && rect.height==480);
    CHECK(W3R_UiFitCorrected(1001,601,&rect) && rect.width==801 && rect.height==601 &&
          rect.x==100 && rect.y==0);
    puts("ok");
    return 0;
}

static int Canvas(void)
{
    w3r_byte classic[W3R_UI_LEGACY_W*W3R_UI_LEGACY_H];
    memset(classic,0,sizeof(classic));
    classic[95*320+100]=42;
    W3R_UiCanvasReset();
    CHECK(!W3R_UiCanvasEnabled());
    W3R_UiCanvasSetEnabled(true);
    CHECK(W3R_UiCanvasEnabled());
    CHECK(W3R_UiCanvasEnsureBase(classic));
    const w3r_byte *pixels=W3R_UiCanvasPixels();
    CHECK(pixels[190*640+200]==42 && pixels[190*640+201]==42 &&
          pixels[191*640+200]==42 && pixels[191*640+201]==42);

    /* Invalidation re-reads the authoritative classic framebuffer. */
    classic[95*320+100]=7;
    W3R_UiCanvasInvalidateBase();
    CHECK(W3R_UiCanvasEnsureBase(classic));
    CHECK(pixels[190*640+200]==7 && pixels[191*640+201]==7);

    W3R_UiCanvasFillLegacy(0,0,320,200,3);
    CHECK(pixels[0]==3 && pixels[399*640+639]==3);
    W3R_UiCanvasFillLegacy(300,190,40,40,9);
    CHECK(pixels[398*640+638]==9);
    W3R_UiCanvasFillDesign(638,398,10,10,11);
    CHECK(pixels[399*640+639]==11);

    /* Planar original art is nearest-doubled into the design canvas. */
    static const w3r_byte planar[4]={1,2,3,4};
    CHECK(W3R_UiCanvasBlitPlanar(planar,sizeof(planar),4,1,0,0));
    /* Four original pixels become four 2x2 design blocks. */
    CHECK(pixels[0]==1 && pixels[1]==1 && pixels[2]==2 && pixels[3]==2 &&
          pixels[4]==3 && pixels[5]==3 && pixels[6]==4 && pixels[7]==4);
    CHECK(pixels[640]==1 && pixels[641]==1 && pixels[642]==2 && pixels[643]==2 &&
          pixels[644]==3 && pixels[645]==3 && pixels[646]==4 && pixels[647]==4);
    CHECK(!W3R_UiCanvasBlitPlanar(planar,sizeof(planar)-1,4,1,0,0));
    CHECK(!W3R_UiCanvasBlitPlanar(planar,sizeof(planar),4,1,318,0));

    w3r_byte palette[768]={0},rgba[W3R_UI_CANVAS_PIXELS*4];
    palette[1*3]=63;palette[1*3+1]=32;palette[1*3+2]=0;
    W3R_UiCanvasFillDesign(10,10,2,2,1);
    CHECK(W3R_UiCanvasConvertRGBA(palette,rgba,sizeof(rgba)));
    size_t i=(size_t)10*640+10;
    CHECK(rgba[i*4]==255 && rgba[i*4+1]==(w3r_byte)((32<<2)|(32>>4)) &&
          rgba[i*4+2]==0 && rgba[i*4+3]==255);
    CHECK(!W3R_UiCanvasConvertRGBA(palette,rgba,sizeof(rgba)-1));

    W3R_UiCanvasSetEnabled(false);
    CHECK(!W3R_UiCanvasEnabled());
    puts("ok");
    return 0;
}

static int NativeDesign(void)
{
    w3r_byte classic[W3R_UI_LEGACY_W*W3R_UI_LEGACY_H];
    memset(classic,0,sizeof(classic));
    W3R_UiCanvasReset();
    W3R_UiCanvasSetEnabled(true);

    W3R_UiCanvasClearTransparent();
    const w3r_byte *pixels=W3R_UiCanvasPixels();
    w3r_byte palette[768]={0},rgba[W3R_UI_CANVAS_PIXELS*4];
    size_t at=(size_t)201*640+201;
    CHECK(W3R_UiCanvasConvertRGBA(palette,rgba,sizeof(rgba)));
    CHECK(rgba[at*4+3]==0);

    /* One design pixel at an odd coordinate, with no adjacent 2x2 block. */
    W3R_UiCanvasFillDesign(201,201,1,1,42);
    CHECK(pixels[201*640+201]==42);
    CHECK(pixels[201*640+202]!=42 && pixels[202*640+201]!=42 && pixels[202*640+202]!=42);
    CHECK(W3R_UiCanvasConvertRGBA(palette,rgba,sizeof(rgba)));
    CHECK(rgba[at*4+3]==255 && rgba[(at+1)*4+3]==0 && rgba[(at+640)*4+3]==0);

    W3R_UiCanvasHLineDesign(3,9,7,11);
    W3R_UiCanvasVLineDesign(5,13,7,12);
    CHECK(pixels[7*640+3]==11 && pixels[7*640+9]==11);
    CHECK(pixels[5*640+7]==12 && pixels[13*640+7]==12);
    CHECK(!W3R_UiCanvasHLineDesign(9,3,7,11));
    CHECK(!W3R_UiCanvasVLineDesign(13,5,7,12));

    W3R_UiCanvasClear(1);
    W3R_UiCanvasRectDesign(11,13,17,19,3,4);
    CHECK(pixels[13*640+11]==4 && pixels[13*640+27]==3);
    CHECK(pixels[31*640+11]==3 && pixels[31*640+27]==3);
    CHECK(pixels[20*640+20]==1);

    /* Explicit scale 1 keeps a 4x1 source at four native pixels; scale 3 makes
       twelve. Neither size is inferred from the canvas resolution. */
    static const w3r_byte planar[4]={5,6,7,8};
    W3R_UiCanvasClear(0);
    CHECK(W3R_UiCanvasBlitPlanarDesign(planar,sizeof(planar),4,1,101,103,1));
    CHECK(pixels[103*640+101]==5 && pixels[103*640+102]==6 &&
          pixels[103*640+103]==7 && pixels[103*640+104]==8 && pixels[103*640+105]==0);
    W3R_UiCanvasClear(0);
    CHECK(W3R_UiCanvasBlitPlanarDesign(planar,sizeof(planar),4,1,101,103,3));
    CHECK(pixels[103*640+101]==5 && pixels[103*640+103]==5 &&
          pixels[103*640+104]==6 && pixels[103*640+106]==6 &&
          pixels[103*640+110]==8 && pixels[103*640+112]==8 &&
          pixels[103*640+113]==0 && pixels[105*640+101]==5);
    CHECK(!W3R_UiCanvasBlitPlanarDesign(planar,sizeof(planar)-1,4,1,101,103,1));
    CHECK(!W3R_UiCanvasBlitPlanarDesign(planar,sizeof(planar),4,1,101,103,0));

    static const w3r_byte indexed[4]={21,22,23,24};
    W3R_UiCanvasClear(0);
    CHECK(W3R_UiCanvasBlitIndexed(indexed,2,2,639,399,1));
    CHECK(pixels[399*640+639]==21);
    CHECK(W3R_UiCanvasBlitIndexed(indexed,2,2,10,10,2));
    CHECK(pixels[10*640+10]==21 && pixels[11*640+11]==21 &&
          pixels[10*640+12]==22 && pixels[12*640+10]==23 && pixels[12*640+12]==24);

    /* Native logical transforms invert without passing through 320x200. */
    int dx=0,dy=0,lx=0,ly=0;
    CHECK(W3R_UiLogicalToDesign(320,240,640,480,&dx,&dy) && dx==320 && dy==200);
    CHECK(W3R_UiDesignToLogical(dx,dy,640,480,&lx,&ly) && lx==320 && ly==240);
    CHECK(W3R_UiLogicalToDesign(101,119,640,480,&dx,&dy) && dx==101 && dy==99);
    CHECK(W3R_UiDesignToLogical(dx,dy,640,480,&lx,&ly) && lx>=100 && lx<=101 && ly>=118 && ly<=120);
    CHECK(!W3R_UiLogicalToDesign(640,0,640,480,&dx,&dy));
    CHECK(!W3R_UiDesignToLogical(0,400,640,480,&lx,&ly));

    (void)classic;
    W3R_UiCanvasSetEnabled(false);
    puts("ok");
    return 0;
}

int main(int argc,char **argv)
{
    if(argc==2 && !strcmp(argv[1],"geometry")) return Geometry();
    if(argc==2 && !strcmp(argv[1],"canvas")) return Canvas();
    if(argc==2 && !strcmp(argv[1],"native")) return NativeDesign();
    if(Geometry() || Canvas() || NativeDesign()) return 1;
    puts("ok");
    return 0;
}
