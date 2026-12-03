/* SPDX-License-Identifier: GPL-2.0-only */
#include "WL_CONTROLS.h"
#include "WL_MENU.h"
#include "WL_DISPLAY.h"
#include "ID_IN.h"
#include "ID_VH.h"
#include "ID_CA.h"
#include "ID_US_1.h"
#include "ID_SD.h"
#include <stdio.h>
/* Android gets a compact touch page behind the existing Control menu. The
   test macro exposes the same page to headless contracts without changing the
   desktop golden menu, which stays byte-for-byte identical. */
#if defined(__ANDROID__) || defined(WOLF3D_TOUCH_SETTINGS_TEST)
#define TOUCH_SETTINGS_PAGE 1
#else
#define TOUCH_SETTINGS_PAGE 0
#endif
static unsigned row,binding,alternative,control_row;
static bool Draw(void);
static enum { CONTROL_ROOT,CONTROL_OPTIONS,CONTROL_SENSITIVITY,CONTROL_TOUCH,CONTROL_EDIT } page;
static bool bindings_page,waiting,conflict;
#if TOUCH_SETTINGS_PAGE
static bool DrawTouch(void),DrawEdit(void);
static int HandleTouch(void),HandleEdit(void);
#endif
static const char *KeyName(unsigned key,char text[24])
{
    if(!key) return "-";
    if(key>=4 && key<=29) { text[0]=(char)('A'+key-4);text[1]=0;return text; }
    if(key>=30 && key<=38) { text[0]=(char)('1'+key-30);text[1]=0;return text; }
    if(key>=58 && key<=69) { (void)snprintf(text,24,"F%u",key-57);return text; }
    if(key>=89 && key<=97) { (void)snprintf(text,24,"KP %u",key-88);return text; }
    switch(key) {
    case 39:return "0";case 40:return "Enter";case 41:return "Esc";case 42:return "Backspace";
    case 43:return "Tab";case 44:return "Space";case 79:return "Right";case 80:return "Left";
    case 57:return "Caps Lock";case 73:return "Insert";case 74:return "Home";case 75:return "Page Up";
    case 76:return "Delete";case 77:return "End";case 78:return "Page Down";case 98:return "KP 0";
    case 81:return "Down";case 82:return "Up";case 224:return "L Ctrl";case 225:return "L Shift";
    case 226:return "L Alt";case 228:return "R Ctrl";case 229:return "R Shift";case 230:return "R Alt";
    default:(void)snprintf(text,24,"Key %u",key);return text;
    }
}
static bool Text(int x,int y,const char *text) { PrintX=x;PrintY=y;return US_Print(text); }
static unsigned DisplayRow(void) { return 7U; }
static unsigned OptionRows(void)
{
    return Display_Available()?8U:7U;
}
static const char *OptionLabel(unsigned item)
{
    static const char *const base[]={"Preset","Mouse","Sensitivity","Invert mouse X",
        "Reset defaults","Key bindings","Controller setup"};
    if(item<7) return base[item];
    if(Display_Available() && item==DisplayRow()) return "Display settings";
    return "";
}
static void CycleTouchVisibility(int direction)
{
    touch_config touch;TouchConfig_Get(&touch);
    touch.visibility=TouchConfig_CycleVisibility(touch.visibility,direction);
    (void)TouchConfig_Set(&touch);
}
#if TOUCH_SETTINGS_PAGE
enum { TOUCH_ROWS=10, EDIT_ROWS=10 };
static unsigned TouchStep(unsigned value,unsigned minimum,unsigned maximum,unsigned step,int direction)
{
    int next=(int)value+(direction<0?-(int)step:(int)step);
    if(next<(int)minimum) return minimum;
    if(next>(int)maximum) return maximum;
    return (unsigned)next;
}
static void AdjustTouch(unsigned setting,int direction)
{
    touch_config touch;TouchConfig_Get(&touch);
    switch(setting) {
    case 0:touch.visibility=TouchConfig_CycleVisibility(touch.visibility,direction<0?-1:1);break;
    case 1:touch.style=TouchConfig_CycleStyle(touch.style,direction<0?-1:1);break;
    case 3:touch.opacity=TouchStep(touch.opacity,10,100,5,direction);break;
    case 4:touch.scale=TouchStep(touch.scale,50,160,5,direction);break;
    case 5:touch.sensitivity=TouchStep(touch.sensitivity,1,40,1,direction);break;
    case 6:touch.deadzone=TouchStep(touch.deadzone,0,85,5,direction);break;
    case 7:touch.invert=!touch.invert;break;
    case 8:TouchConfig_ResetLayout(&touch);break;
    default:return;
    }
    (void)TouchConfig_Set(&touch);
}
static bool DrawTouch(void)
{
    ClearMScreen();DrawStripes(10);DrawWindow(20,50,280,124,BKGDCOLOR);
    fontnumber=1;fontcolor=TEXTCOLOR;
    if(!VWB_DrawPic(80,0,C_CUSTOMIZEPIC)) return false;
    fontnumber=0;
    static const char *const labels[]={"Touch Overlay","Control Style","Edit Touch Layout","Opacity",
        "Control Scale","Turn Sensitivity","Joystick Dead Zone","Invert Turning","Reset Touch Layout","Back"};
    touch_config touch;TouchConfig_Get(&touch);
    for(unsigned i=0;i<TOUCH_ROWS;++i) {
        fontcolor=i==row?HIGHLIGHT:TEXTCOLOR;int y=52+(int)i*12;char value[32];
        if(!Text(56,y,labels[i])) return false;
        if(i==0) (void)snprintf(value,sizeof(value),"%s",TouchConfig_VisibilityName(touch.visibility));
        else if(i==1) (void)snprintf(value,sizeof(value),"%s",TouchConfig_StyleName(touch.style));
        else if(i==7) (void)snprintf(value,sizeof(value),"%s",touch.invert?"On":"Off");
        else if(i==2 || i==8 || i==9) (void)snprintf(value,sizeof(value),"Enter");
        else {
            unsigned amount=i==3?touch.opacity:i==4?touch.scale:i==5?touch.sensitivity:touch.deadzone;
            (void)snprintf(value,sizeof(value),i==5?"%u / 40":"%u%%",amount);
        }
        if(!Text(207,y,value)) return false;
    }
    if(!VWB_DrawPic(24,50+(int)row*12,MenuCursorPicture())) return false;
    fontcolor=TEXTCOLOR;return VWB_DrawPic(112,184,C_MOUSELBACKPIC);
}
static int HandleTouch(void)
{
    if(IN_ConsumePress(sc_Escape) || (row==9 && IN_ConsumePress(sc_Enter))) {
        (void)SD_PlaySound(ESCPRESSEDSND,0,0);
        page=CONTROL_OPTIONS;row=6;IN_ClearKeysDown();return Draw()?0:-3;
    }
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    bool left=IN_ConsumePress(sc_LeftArrow),right=IN_ConsumePress(sc_RightArrow);
    bool enter=IN_ConsumePress(sc_Enter);
    if(up || down) { MenuCursorMoved();(void)SD_PlaySound(MOVEGUN1SND,0,0);row=(row+(up?TOUCH_ROWS-1U:1U))%TOUCH_ROWS; }
    if(row==2 && enter && TouchEditor_Available()) {
        TouchEditor_Enter();page=CONTROL_EDIT;row=0;
        (void)SD_PlaySound(SHOOTSND,0,0);IN_ClearKeysDown();return Draw()?0:-3;
    }
    if(left || right || enter) {
        if(row<2 || (row>=3 && row<=8)) AdjustTouch(row,left?-1:1);
        (void)SD_PlaySound(SHOOTSND,0,0);
        IN_ClearKeysDown();
    }
    return !(up || down || left || right || enter) || Draw()?0:-3;
}
static bool DrawEdit(void)
{
    static const char *const control_names[]={"Move","Fire","Interact","Weapon","Pause","Camera"};
    static const char *const labels[]={"Control","Size","Opacity preview","Handedness",
        "Move left","Move right","Move up","Move down","Save","Cancel"};
    ClearMScreen();DrawStripes(10);DrawWindow(20,50,280,124,BKGDCOLOR);
    fontnumber=1;fontcolor=TEXTCOLOR;
    if(!VWB_DrawPic(80,0,C_CUSTOMIZEPIC)) return false;
    fontnumber=0;
    touch_config touch;TouchConfig_Get(&touch);
    int selection=TouchEditor_Selection();
    for(unsigned i=0;i<EDIT_ROWS;++i) {
        fontcolor=i==row?HIGHLIGHT:TEXTCOLOR;int y=52+(int)i*12;char value[32];
        if(!Text(56,y,labels[i])) return false;
        if(i==0) (void)snprintf(value,sizeof(value),"%s",control_names[selection>=0 && selection<TOUCH_LAYOUT_COUNT?selection:0]);
        else if(i==1) (void)snprintf(value,sizeof(value),"%u%%",touch.control[selection>=0 && selection<TOUCH_LAYOUT_COUNT?selection:0].scale);
        else if(i==2) (void)snprintf(value,sizeof(value),"%u%%",touch.opacity);
        else if(i==3) (void)snprintf(value,sizeof(value),"%s",touch.control[TOUCH_LAYOUT_MOVE].x>=500U?"Left":"Right");
        else if(i>=4 && i<8) (void)snprintf(value,sizeof(value),"Enter");
        else (void)snprintf(value,sizeof(value),"%s",i==8?"Apply":"Restore");
        if(!Text(207,y,value)) return false;
    }
    if(!VWB_DrawPic(24,50+(int)row*12,MenuCursorPicture())) return false;
    fontcolor=TEXTCOLOR;return VWB_DrawPic(112,184,C_MOUSELBACKPIC);
}
static int HandleEdit(void)
{
    /* A lifecycle clear can cancel editing outside this menu. Return exactly
       once instead of leaving a page that no longer has an active editor. */
    if(!TouchEditor_Active()) { page=CONTROL_TOUCH;row=2;return Draw()?0:-3; }
    if(IN_ConsumePress(sc_Escape)) {
        (void)SD_PlaySound(ESCPRESSEDSND,0,0);TouchEditor_Cancel();
        page=CONTROL_TOUCH;row=2;IN_ClearKeysDown();return Draw()?0:-3;
    }
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    bool left=IN_ConsumePress(sc_LeftArrow),right=IN_ConsumePress(sc_RightArrow);
    bool enter=IN_ConsumePress(sc_Enter);
    if(up || down) { MenuCursorMoved();(void)SD_PlaySound(MOVEGUN1SND,0,0);row=(row+(up?EDIT_ROWS-1U:1U))%EDIT_ROWS; }
    if(left || right) {
        int delta=left?-1:1;
        if(row==0) {
            int next=TouchEditor_Selection()+delta;
            if(next<0) next=TOUCH_LAYOUT_COUNT-1;
            if(next>=TOUCH_LAYOUT_COUNT) next=0;
            TouchEditor_Select(next);
        } else if(row==1) TouchEditor_Size(delta);
        else if(row==2) AdjustTouch(3,delta);
        else if(row==3) TouchEditor_Mirror();
    }
    if(enter) {
        if(row>=4 && row<8) {
            static const int moves[4][2]={{-1,0},{1,0},{0,-1},{0,1}};
            TouchEditor_Nudge(moves[row-4][0],moves[row-4][1]);
        } else if(row==8) { TouchEditor_Save();page=CONTROL_TOUCH;row=2; }
        else if(row==9) { TouchEditor_Cancel();page=CONTROL_TOUCH;row=2; }
    }
    if(up || down || left || right || enter) {
        (void)SD_PlaySound(SHOOTSND,0,0);IN_ClearKeysDown();return Draw()?0:-3;
    }
    return 0;
}
#endif
static bool DrawOptions(void)
{
    ClearMScreen();DrawStripes(10);DrawWindow(20,50,280,124,BKGDCOLOR);
    fontnumber=1;fontcolor=TEXTCOLOR;
    if(!VWB_DrawPic(80,0,C_CUSTOMIZEPIC)) return false;
    fontnumber=0;
    if(bindings_page) {
        if(!Text(30,53,"Action") || !Text(171,53,"Key 1") || !Text(234,53,"Key 2")) return false;
        unsigned first=(binding/5)*5;
        for(unsigned i=first;i<first+5 && i<CT_ACTIONS;++i) {
            int y=65+(int)(i-first)*17;fontcolor=i==binding?HIGHLIGHT:TEXTCOLOR;
            if(!Text(56,y,CT_ActionName((ct_action)i))) return false;
            for(unsigned slot=0;slot<2;++slot) {
                char key[24];fontcolor=i==binding && slot==alternative?HIGHLIGHT:TEXTCOLOR;
                if(!Text(slot?234:171,y,KeyName(CT_Binding((ct_action)i,slot),key))) return false;
            }
        }
        if(!VWB_DrawPic(24,63+(int)(binding-first)*17,MenuCursorPicture())) return false;
        fontcolor=HIGHLIGHT;
        if(!Text(30,153,waiting?(conflict?"Key reserved or in use.":"Press a key; Esc cancels."):"Enter binds; Delete clears.")) return false;
        fontcolor=TEXTCOLOR;return VWB_DrawPic(112,184,C_MOUSELBACKPIC);
    }
    unsigned rows=OptionRows();int pitch=rows>8U?14:16;
    for(unsigned i=0;i<rows;++i) {
        fontcolor=i==row?HIGHLIGHT:TEXTCOLOR;int y=52+(int)i*pitch;char value[32];
        if(!Text(56,y,OptionLabel(i))) return false;
        if(i==0) (void)snprintf(value,sizeof(value),"%s",CT_Preset()==CT_CLASSIC?"Classic":"Modern");
        else if(i==1) (void)snprintf(value,sizeof(value),"%s",CT_MouseEnabled()?"On":"Off");
        else if(i==2) (void)snprintf(value,sizeof(value),"%u / 40",CT_Sensitivity());
        else if(i==3) (void)snprintf(value,sizeof(value),"%s",CT_Invert()?"On":"Off");
        else if(i==6) {
            touch_config touch;TouchConfig_Get(&touch);
            (void)snprintf(value,sizeof(value),"%s",TouchConfig_VisibilityName(touch.visibility));
        }
        else (void)snprintf(value,sizeof(value),"Enter");
        if(!Text(207,y,value)) return false;
    }
    if(!VWB_DrawPic(24,50+(int)row*pitch,MenuCursorPicture())) return false;
    fontcolor=TEXTCOLOR;return VWB_DrawPic(112,184,C_MOUSELBACKPIC);
}
static bool ControlActive(unsigned item)
{ return item==0 || item==5 || (item==4 && CT_MouseEnabled()) || (item==6 && Display_Available()); }
static bool Draw(void)
{
#if TOUCH_SETTINGS_PAGE
    if(page==CONTROL_TOUCH) return DrawTouch();
    if(page==CONTROL_EDIT) return DrawEdit();
#endif
    if(page==CONTROL_OPTIONS) return DrawOptions();
    ClearMScreen();fontnumber=1;fontcolor=TEXTCOLOR;
    if(!VWB_DrawPic(112,184,C_MOUSELBACKPIC)) return false;
    if(page==CONTROL_SENSITIVITY) {
        DrawWindow(10,80,300,30,BKGDCOLOR);
        int w,h;const char *title="Adjust Mouse Sensitivity";
        if(!VW_MeasurePropString(title,&w,&h) || !Text((320-w)/2,82,title) ||
           !Text(14,95,"Slow") || !Text(269,95,"Fast")) return false;
        VWB_Bar(60,97,200,10,TEXTCOLOR);
        unsigned offset=(CT_Sensitivity()-1)*180/39;
        DrawWindow(60+(int)offset,97,20,10,HIGHLIGHT);
        return true;
    }
    DrawStripes(10);
    if(!VWB_DrawPic(80,0,C_CONTROLPIC)) return false;
    DrawWindow(16,62,284,102,BKGDCOLOR);
    static const char *const labels[]={"Mouse Enabled","Joystick Enabled","Use joystick port 2",
        "Gravis GamePad Enabled","Mouse Sensitivity","Customize controls","Display settings"};
    for(unsigned i=0;i<7;++i) {
        bool connected=i==1 && CT_GamepadConnected();
        fontcolor=(ControlActive(i) || connected)?(i==control_row?HIGHLIGHT:TEXTCOLOR):DEACTIVE;
        if(!Text(80,70+(int)i*13,connected?"Joystick Connected":labels[i])) return false;
        if(i<4 && !VWB_DrawPic(56,73+(int)i*13,((i==0 && CT_MouseEnabled()) || connected)?C_SELECTEDPIC:C_NOTSELECTEDPIC)) return false;
    }
    return VWB_DrawPic(24,68+(int)control_row*13,MenuCursorPicture());
}
bool DrawControlsMenu(void) { return Draw(); }
bool ResumeControlsMenu(void) { IN_ClearKeysDown();return Draw(); }
bool BeginControlsMenu(void)
{
    if(TouchEditor_Active()) TouchEditor_Cancel();
    MenuCursorMoved();control_row=row=0;page=CONTROL_ROOT;bindings_page=waiting=conflict=false;
    return ResumeControlsMenu();
}
static int HandleOptions(void)
{
    if(waiting) {
        if(IN_ConsumePress(sc_Escape)) { waiting=false;IN_ClearKeysDown();return Draw()?0:-3; }
        unsigned key=CT_NextKey();
        if(key) {
            if(CT_Bind((ct_action)binding,alternative,key)) waiting=false;
            else conflict=true;
            IN_ClearKeysDown();return Draw()?0:-3;
        }
        return 0;
    }
    if(IN_ConsumePress(sc_Escape)) {
        (void)SD_PlaySound(ESCPRESSEDSND,0,0);
        if(bindings_page) { bindings_page=false;return Draw()?0:-3; }
        return -1;
    }
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    bool left=IN_ConsumePress(sc_LeftArrow),right=IN_ConsumePress(sc_RightArrow);
    bool enter=IN_ConsumePress(sc_Enter);
    if(up || down) { MenuCursorMoved();(void)SD_PlaySound(MOVEGUN1SND,0,0); }
    if(bindings_page) {
        if(up || down) binding=(binding+(up?CT_ACTIONS-1U:1U))%CT_ACTIONS;
        if(left || right) alternative^=1U;
        if(IN_ConsumePress(0x53)) { (void)CT_Bind((ct_action)binding,alternative,0);return Draw()?0:-3; }
        if(enter) { waiting=true;conflict=false;IN_ClearKeysDown(); }
        return !(up || down || left || right || enter) || Draw()?0:-3;
    }
    unsigned rows=OptionRows();
    if(up || down) row=(row+(up?rows-1U:1U))%rows;
    if(left || right || enter) {
        if(row==0) CT_SelectPreset(CT_Preset()==CT_CLASSIC?CT_MODERN:CT_CLASSIC);
        else if(row==1) CT_SetMouse(!CT_MouseEnabled());
        else if(row==2) {
            unsigned sensitivity=CT_Sensitivity();
            if(left && sensitivity>1) --sensitivity;
            if((right || enter) && sensitivity<40) ++sensitivity;
            CT_SetSensitivity(sensitivity);
        } else if(row==3) CT_SetInvert(!CT_Invert());
        else if(row==4 && enter) CT_Reset(CT_Preset());
        else if(row==5 && enter) { bindings_page=true;binding=alternative=0; }
        else if(row==6) {
            if(enter && ControllerSetup_Available()) ControllerSetup_Open();
            else if(!ControllerSetup_Available()) {
#if TOUCH_SETTINGS_PAGE
                if(enter) { page=CONTROL_TOUCH;row=0; }
                else CycleTouchVisibility(left?-1:1);
#else
                CycleTouchVisibility(left?-1:1);
#endif
            }
        }
        else if(Display_Available() && row==DisplayRow() && enter) return 2;
        if(enter) (void)SD_PlaySound(SHOOTSND,0,0);
        IN_ClearKeysDown();
    }
    return !(up || down || left || right || enter) || Draw()?0:-3;
}

int HandleControlsMenu(void)
{
#if TOUCH_SETTINGS_PAGE
    if(page==CONTROL_TOUCH) return HandleTouch();
    if(page==CONTROL_EDIT) return HandleEdit();
#endif
    if(page==CONTROL_OPTIONS) {
        int action=HandleOptions();
        if(action==-1) { page=CONTROL_ROOT;IN_ClearKeysDown();return Draw()?0:-3; }
        return action;
    }
    if(IN_ConsumePress(sc_Escape)) {
        (void)SD_PlaySound(ESCPRESSEDSND,0,0);
        if(page==CONTROL_ROOT) return -1;
        page=CONTROL_ROOT;IN_ClearKeysDown();return Draw()?0:-3;
    }
    int direction=MenuNavigation();bool up=direction<0,down=direction>0;
    bool left=IN_ConsumePress(sc_LeftArrow),right=IN_ConsumePress(sc_RightArrow);
    bool enter=IN_ConsumePress(sc_Enter)|IN_ConsumePress(sc_Space);
    if(enter) (void)SD_PlaySound(SHOOTSND,0,0);
    if(up || down) { MenuCursorMoved();(void)SD_PlaySound(MOVEGUN1SND,0,0); }
    if(page==CONTROL_SENSITIVITY) {
        unsigned value=CT_Sensitivity();
        if((left || down) && value>1) --value;
        if((right || up) && value<40) ++value;
        CT_SetSensitivity(value);
        if(enter) page=CONTROL_ROOT;
    } else {
        if(up || down) do { control_row=(control_row+(up?6U:1U))%7; } while(!ControlActive(control_row));
        if(left || right || enter) {
            if(control_row==0) CT_SetMouse(!CT_MouseEnabled());
            else if(control_row==4 && enter) page=CONTROL_SENSITIVITY;
            else if(control_row==5 && enter) { page=CONTROL_OPTIONS;row=0; }
            else if(control_row==6 && enter && Display_Available()) return 2;
        }
    }
    return !(up || down || left || right || enter) || Draw()?0:-3;
}
