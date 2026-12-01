/* SPDX-License-Identifier: GPL-2.0-only */
/* Shared enhanced 2D canvas and the coordinate transforms that keep menu
   drawing, text metrics and touch hit-testing in one logical space. */
#include "WL_UI_CANVAS.h"
#include <string.h>

static w3r_byte canvas_pixels[W3R_UI_CANVAS_PIXELS];
static w3r_byte canvas_opaque[W3R_UI_CANVAS_PIXELS];
static bool canvas_enabled,base_ready,needs_base;
static uint64_t canvas_serial;

void W3R_UiCanvasReset(void)
{
    memset(canvas_pixels,0,sizeof(canvas_pixels));
    memset(canvas_opaque,0,sizeof(canvas_opaque));
    canvas_enabled=false;base_ready=false;needs_base=false;canvas_serial=0;
}
void W3R_UiCanvasSetEnabled(bool enabled)
{
    if(canvas_enabled==enabled) return;
    canvas_enabled=enabled;base_ready=false;needs_base=enabled;++canvas_serial;
}
bool W3R_UiCanvasEnabled(void) { return canvas_enabled; }
void W3R_UiCanvasInvalidateBase(void)
{
    if(!canvas_enabled) return;
    base_ready=false;needs_base=true;++canvas_serial;
}
bool W3R_UiCanvasEnsureBase(const w3r_byte classic[W3R_UI_LEGACY_W * W3R_UI_LEGACY_H])
{
    if(!canvas_enabled) return false;
    if(base_ready && !needs_base) return true;
    if(!classic) return false;
    for(int y=0;y<W3R_UI_LEGACY_H;++y) {
        for(int x=0;x<W3R_UI_LEGACY_W;++x) {
            w3r_byte value=classic[(size_t)y*W3R_UI_LEGACY_W+(size_t)x];
            int dx=x*2,dy=y*2;
            canvas_pixels[(size_t)dy*W3R_UI_DESIGN_W+(size_t)dx]=value;
            canvas_pixels[(size_t)dy*W3R_UI_DESIGN_W+(size_t)dx+1]=value;
            canvas_pixels[(size_t)(dy+1)*W3R_UI_DESIGN_W+(size_t)dx]=value;
            canvas_pixels[(size_t)(dy+1)*W3R_UI_DESIGN_W+(size_t)dx+1]=value;
        }
    }
    memset(canvas_opaque,1,sizeof(canvas_opaque));
    base_ready=true;needs_base=false;++canvas_serial;
    return true;
}
uint64_t W3R_UiCanvasSerial(void) { return canvas_serial; }
const w3r_byte *W3R_UiCanvasPixels(void) { return canvas_pixels; }

/* Raw fill is shared by every native primitive. It clips in design space and
   marks only written pixels opaque, so transparent overlays stay transparent. */
static void FillRaw(int x,int y,int width,int height,w3r_byte color)
{
    if(width<=0 || height<=0 || x<0 || y<0 ||
       x>=W3R_UI_DESIGN_W || y>=W3R_UI_DESIGN_H) return;
    if(width>W3R_UI_DESIGN_W-x) width=W3R_UI_DESIGN_W-x;
    if(height>W3R_UI_DESIGN_H-y) height=W3R_UI_DESIGN_H-y;
    for(int row=y;row<y+height;++row) {
        size_t at=(size_t)row*W3R_UI_DESIGN_W+(size_t)x;
        memset(canvas_pixels+at,color,(size_t)width);
        memset(canvas_opaque+at,1,(size_t)width);
    }
}
void W3R_UiCanvasClear(w3r_byte color)
{
    memset(canvas_pixels,color,sizeof(canvas_pixels));
    memset(canvas_opaque,1,sizeof(canvas_opaque));
    ++canvas_serial;
}
void W3R_UiCanvasClearTransparent(void)
{
    memset(canvas_pixels,0,sizeof(canvas_pixels));
    memset(canvas_opaque,0,sizeof(canvas_opaque));
    ++canvas_serial;
}
void W3R_UiCanvasFillDesign(int x,int y,int width,int height,w3r_byte color)
{
    FillRaw(x,y,width,height,color);
    ++canvas_serial;
}
bool W3R_UiCanvasHLineDesign(int x1,int x2,int y,w3r_byte color)
{
    if(x1<0 || x2<x1 || y<0 || y>=W3R_UI_DESIGN_H || x1>=W3R_UI_DESIGN_W) return false;
    if(x2>=W3R_UI_DESIGN_W) x2=W3R_UI_DESIGN_W-1;
    FillRaw(x1,y,x2-x1+1,1,color);++canvas_serial;return true;
}
bool W3R_UiCanvasVLineDesign(int y1,int y2,int x,w3r_byte color)
{
    if(y1<0 || y2<y1 || x<0 || x>=W3R_UI_DESIGN_W || y1>=W3R_UI_DESIGN_H) return false;
    if(y2>=W3R_UI_DESIGN_H) y2=W3R_UI_DESIGN_H-1;
    FillRaw(x,y1,1,y2-y1+1,color);++canvas_serial;return true;
}
bool W3R_UiCanvasRectDesign(int x,int y,int width,int height,
                            w3r_byte color1,w3r_byte color2)
{
    if(width<=0 || height<=0 || x<0 || y<0 ||
       x>=W3R_UI_DESIGN_W || y>=W3R_UI_DESIGN_H) return false;
    bool ok=W3R_UiCanvasHLineDesign(x,x+width-1,y,color2) &&
            W3R_UiCanvasVLineDesign(y,y+height-1,x,color2) &&
            W3R_UiCanvasHLineDesign(x,x+width-1,y+height-1,color1) &&
            W3R_UiCanvasVLineDesign(y,y+height-1,x+width-1,color1);
    return ok;
}
void W3R_UiCanvasFillLegacy(int x,int y,int width,int height,w3r_byte color)
{
    if(width<=0 || height<=0 || x<0 || y<0 ||
       x>=W3R_UI_LEGACY_W || y>=W3R_UI_LEGACY_H) return;
    if(width>W3R_UI_LEGACY_W-x) width=W3R_UI_LEGACY_W-x;
    if(height>W3R_UI_LEGACY_H-y) height=W3R_UI_LEGACY_H-y;
    W3R_UiCanvasFillDesign(x*2,y*2,width*2,height*2,color);
}

bool W3R_UiCanvasBlitPlanar(const w3r_byte *source,size_t length,
                            int width,int height,int x,int y)
{
    size_t plane_size,row_size;
    if(!source || width<=0 || height<=0 || width>W3R_UI_LEGACY_W ||
       height>W3R_UI_LEGACY_H || width%4 || x<0 || y<0 ||
       x>W3R_UI_LEGACY_W-width || y>W3R_UI_LEGACY_H-height) return false;
    if(length!=(size_t)width*(size_t)height) return false;
    row_size=(size_t)width/4;
    plane_size=row_size*(size_t)height;
    for(size_t plane=0;plane<4;++plane) {
        for(size_t row=0;row<(size_t)height;++row) {
            for(size_t col=0;col<row_size;++col) {
                w3r_byte value=source[plane*plane_size+row*row_size+col];
                W3R_UiCanvasFillDesign((x+(int)col*4+(int)plane)*2,
                                       (y+(int)row)*2,2,2,value);
            }
        }
    }
    return true;
}
bool W3R_UiCanvasBlitIndexed(const w3r_byte *source,int source_width,
                             int source_height,int x,int y,int scale)
{
    if(!source || source_width<=0 || source_height<=0 || scale<1 || scale>8 ||
       x<0 || y<0 || x>=W3R_UI_DESIGN_W || y>=W3R_UI_DESIGN_H) return false;
    if((int64_t)source_width*scale>INT32_MAX || (int64_t)source_height*scale>INT32_MAX) return false;
    for(int row=0;row<source_height;++row) {
        for(int col=0;col<source_width;++col)
            FillRaw(x+col*scale,y+row*scale,scale,scale,
                    source[(size_t)row*(size_t)source_width+(size_t)col]);
    }
    ++canvas_serial;return true;
}
bool W3R_UiCanvasBlitPlanarDesign(const w3r_byte *source,size_t length,
                                  int width,int height,int x,int y,int scale)
{
    size_t plane_size,row_size;
    if(!source || width<=0 || height<=0 || width>W3R_UI_LEGACY_W ||
       height>W3R_UI_LEGACY_H || width%4 || scale<1 || scale>8 ||
       x<0 || y<0 || x>=W3R_UI_DESIGN_W || y>=W3R_UI_DESIGN_H) return false;
    if((int64_t)width*scale>INT32_MAX || (int64_t)height*scale>INT32_MAX) return false;
    if(length!=(size_t)width*(size_t)height) return false;
    row_size=(size_t)width/4;
    plane_size=row_size*(size_t)height;
    for(size_t plane=0;plane<4;++plane) {
        for(size_t row=0;row<(size_t)height;++row) {
            for(size_t col=0;col<row_size;++col) {
                int offset=(int)col*4+(int)plane;
                int px=x+offset*scale,py=y+(int)row*scale;
                if(px<0 || py<0 || px>=W3R_UI_DESIGN_W || py>=W3R_UI_DESIGN_H) continue;
                FillRaw(px,py,scale,scale,
                        source[plane*plane_size+row*row_size+col]);
            }
        }
    }
    ++canvas_serial;return true;
}
bool W3R_UiCanvasBlitPlanarDesignTransparent(const w3r_byte *source, size_t length,
                                             int width, int height, int x, int y,
                                             int scale, w3r_byte transparent)
{
    size_t plane_size,row_size;
    if(!source || width<=0 || height<=0 || width>W3R_UI_LEGACY_W ||
       height>W3R_UI_LEGACY_H || width%4 || scale<1 || scale>8 ||
       x<0 || y<0 || x>=W3R_UI_DESIGN_W || y>=W3R_UI_DESIGN_H) return false;
    if((int64_t)width*scale>INT32_MAX || (int64_t)height*scale>INT32_MAX) return false;
    if(length!=(size_t)width*(size_t)height) return false;
    row_size=(size_t)width/4;
    plane_size=row_size*(size_t)height;
    for(size_t plane=0;plane<4;++plane) {
        for(size_t row=0;row<(size_t)height;++row) {
            for(size_t col=0;col<row_size;++col) {
                w3r_byte value=source[plane*plane_size+row*row_size+col];
                if(value==transparent) continue;
                int px=x+((int)col*4+(int)plane)*scale,py=y+(int)row*scale;
                if(px<0 || py<0 || px>=W3R_UI_DESIGN_W || py>=W3R_UI_DESIGN_H) continue;
                FillRaw(px,py,scale,scale,value);
            }
        }
    }
    ++canvas_serial;return true;
}
bool W3R_UiCanvasConvertRGBA(const w3r_byte palette[768],w3r_byte *dest,size_t length)
{
    if(!palette || !dest || length<(size_t)W3R_UI_CANVAS_PIXELS*4) return false;
    for(size_t i=0;i<(size_t)W3R_UI_CANVAS_PIXELS;++i) {
        size_t color=(size_t)canvas_pixels[i]*3;
        for(size_t channel=0;channel<3;++channel) {
            unsigned value=palette[color+channel];
            dest[i*4+channel]=(w3r_byte)((value<<2)|(value>>4));
        }
        dest[i*4+3]=canvas_opaque[i]?255:0;
    }
    return true;
}

static bool ValidSize(int width,int height)
{ return width>0 && height>0 && width<=65536 && height<=65536; }
static bool Scale(int value,int from,int to,int *result)
{
    int64_t scaled=(int64_t)value*(int64_t)to/(int64_t)from;
    if(scaled<0 || scaled>INT32_MAX) return false;
    *result=(int)scaled;
    return true;
}
static int Bound(int value,int limit)
{ return value<0?0:(value>=limit?limit-1:value); }

bool W3R_UiLegacyToDesign(int legacy_x,int legacy_y,int *design_x,int *design_y)
{
    if(!design_x || !design_y || legacy_x<0 || legacy_y<0 ||
       legacy_x>=W3R_UI_LEGACY_W || legacy_y>=W3R_UI_LEGACY_H) return false;
    *design_x=legacy_x*2;*design_y=legacy_y*2;return true;
}
bool W3R_UiDesignToLegacy(int design_x,int design_y,int *legacy_x,int *legacy_y)
{
    if(!legacy_x || !legacy_y || design_x<0 || design_y<0 ||
       design_x>=W3R_UI_DESIGN_W || design_y>=W3R_UI_DESIGN_H) return false;
    *legacy_x=design_x/2;*legacy_y=design_y/2;return true;
}
bool W3R_UiLogicalToDesign(int logical_x,int logical_y,int logical_w,int logical_h,
                           int *design_x,int *design_y)
{
    if(!design_x || !design_y || !ValidSize(logical_w,logical_h) ||
       logical_x<0 || logical_y<0 || logical_x>=logical_w || logical_y>=logical_h) return false;
    if(!Scale(logical_x,logical_w,W3R_UI_DESIGN_W,design_x) ||
       !Scale(logical_y,logical_h,W3R_UI_DESIGN_H,design_y)) return false;
    *design_x=Bound(*design_x,W3R_UI_DESIGN_W);
    *design_y=Bound(*design_y,W3R_UI_DESIGN_H);
    return true;
}
bool W3R_UiDesignToLogical(int design_x,int design_y,int logical_w,int logical_h,
                           int *logical_x,int *logical_y)
{
    if(!logical_x || !logical_y || !ValidSize(logical_w,logical_h) ||
       design_x<0 || design_y<0 ||
       design_x>=W3R_UI_DESIGN_W || design_y>=W3R_UI_DESIGN_H) return false;
    if(!Scale(design_x,W3R_UI_DESIGN_W,logical_w,logical_x) ||
       !Scale(design_y,W3R_UI_DESIGN_H,logical_h,logical_y)) return false;
    *logical_x=Bound(*logical_x,logical_w);*logical_y=Bound(*logical_y,logical_h);
    return true;
}
bool W3R_UiLegacyToCorrected(int legacy_x,int legacy_y,int *corrected_x,int *corrected_y)
{
    if(!corrected_x || !corrected_y || !Scale(legacy_x,W3R_UI_LEGACY_W,W3R_UI_LEGACY_W,corrected_x) ||
       !Scale(legacy_y,W3R_UI_LEGACY_H,W3R_UI_CORRECTED_H,corrected_y)) return false;
    return legacy_x>=0 && legacy_x<W3R_UI_LEGACY_W &&
           legacy_y>=0 && legacy_y<W3R_UI_LEGACY_H;
}
bool W3R_UiCorrectedToLegacy(int corrected_x,int corrected_y,int *legacy_x,int *legacy_y)
{
    if(!legacy_x || !legacy_y || !ValidSize(corrected_x,corrected_y) ||
       corrected_x>=W3R_UI_LEGACY_W || corrected_y>=W3R_UI_CORRECTED_H) return false;
    if(!Scale(corrected_x,W3R_UI_LEGACY_W,W3R_UI_LEGACY_W,legacy_x) ||
       !Scale(corrected_y,W3R_UI_CORRECTED_H,W3R_UI_LEGACY_H,legacy_y)) return false;
    return true;
}
bool W3R_UiDesignToPresentation(int design_x,int design_y,int *present_x,int *present_y)
{
    if(!present_x || !present_y || design_x<0 || design_y<0 ||
       design_x>=W3R_UI_DESIGN_W || design_y>=W3R_UI_DESIGN_H) return false;
    *present_x=design_x;
    return Scale(design_y,W3R_UI_DESIGN_H,W3R_UI_PRESENT_4X3_H,present_y);
}
bool W3R_UiLogicalToLegacy(int logical_x,int logical_y,int logical_w,int logical_h,
                           bool enhanced,int *legacy_x,int *legacy_y)
{
    int design_x=0,design_y=0;
    if(!legacy_x || !legacy_y || !ValidSize(logical_w,logical_h) ||
       logical_x<0 || logical_y<0 || logical_x>=logical_w || logical_y>=logical_h) return false;
    if(enhanced) {
        if(!Scale(logical_x,logical_w,W3R_UI_DESIGN_W,&design_x) ||
           !Scale(logical_y,logical_h,W3R_UI_DESIGN_H,&design_y) ||
           !W3R_UiDesignToLegacy(Bound(design_x,W3R_UI_DESIGN_W),
                                 Bound(design_y,W3R_UI_DESIGN_H),legacy_x,legacy_y)) return false;
        return true;
    }
    return W3R_UiCorrectedToLegacy(Bound(logical_x,W3R_UI_LEGACY_W),
                                   Bound(logical_y,W3R_UI_CORRECTED_H),legacy_x,legacy_y);
}
bool W3R_UiLegacyToLogical(int legacy_x,int legacy_y,int logical_w,int logical_h,
                           bool enhanced,int *logical_x,int *logical_y)
{
    int design_x=0,design_y=0;
    if(!logical_x || !logical_y || !ValidSize(logical_w,logical_h) ||
       legacy_x<0 || legacy_y<0 ||
       legacy_x>=W3R_UI_LEGACY_W || legacy_y>=W3R_UI_LEGACY_H) return false;
    if(enhanced) {
        design_x=legacy_x*2;design_y=legacy_y*2;
        if(!Scale(design_x,W3R_UI_DESIGN_W,logical_w,logical_x) ||
           !Scale(design_y,W3R_UI_DESIGN_H,logical_h,logical_y)) return false;
    } else {
        if(!W3R_UiLegacyToCorrected(legacy_x,legacy_y,&design_x,&design_y) ||
           !Scale(design_x,W3R_UI_LEGACY_W,logical_w,logical_x) ||
           !Scale(design_y,W3R_UI_CORRECTED_H,logical_h,logical_y)) return false;
    }
    *logical_x=Bound(*logical_x,logical_w);*logical_y=Bound(*logical_y,logical_h);
    return true;
}
bool W3R_UiNormalizedToLegacy(float nx,float ny,int logical_w,int logical_h,
                              bool enhanced,int *legacy_x,int *legacy_y)
{
    double x,y;
    if(!(nx>=0.0f && nx<=1.0f && ny>=0.0f && ny<=1.0f)) return false;
    if(!ValidSize(logical_w,logical_h)) return false;
    x=(double)nx*(double)logical_w;y=(double)ny*(double)logical_h;
    if(x<(double)logical_w) x=(double)(int)x;else x=(double)(logical_w-1);
    if(y<(double)logical_h) y=(double)(int)y;else y=(double)(logical_h-1);
    return W3R_UiLogicalToLegacy((int)x,(int)y,logical_w,logical_h,enhanced,legacy_x,legacy_y);
}
bool W3R_UiFitCorrected(int output_w,int output_h,wl_ui_rect *rect)
{
    if(!rect || !ValidSize(output_w,output_h)) return false;
    if((int64_t)output_w*4<=(int64_t)output_h*3) {
        rect->width=output_w;
        rect->height=(int)((int64_t)output_w*4/3);
    } else {
        rect->height=output_h;
        rect->width=(int)((int64_t)output_h*4/3);
    }
    if(rect->width<1 || rect->height<1) return false;
    rect->x=(output_w-rect->width)/2;rect->y=(output_h-rect->height)/2;
    return true;
}
