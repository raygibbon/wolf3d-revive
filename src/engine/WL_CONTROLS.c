/* SPDX-License-Identifier: GPL-2.0-only */
#include "WL_CONTROLS.h"
#include <float.h>
#include <math.h>
#include <string.h>
static ct_preset preset;
static ct_profile profiles[2];
static bool initialized[2];
static bool gameplay;
void CT_SetGameplay(bool active) { gameplay=active; }
bool CT_Gameplay(void) { return gameplay; }
static unsigned bindings[CT_ACTIONS][2]={
    {82,96},{81,90},{80,92},{79,94},{0,0},{0,0},{225,229},{226,230},
    {224,228},{44,0},{30,0},{31,0},{32,0},{33,0},{41,0}
};
static bool keys[CT_KEYS],pressed[CT_KEYS],buttons[4],clicks[4],mouse,invert;
static unsigned sensitivity=10,nextkey;
static double motion;
static ct_virtual_state virtual_state[2];
static bool virtual_pressed[CT_ACTIONS];
static int virtual_weapon_cycle;
static double turn_rate_remainder[2];
static bool (*layout_validator)(const touch_config *);
/* Safe-area thousandths: the same layout survived rotation, display modes and
   APK updates. A zero control scale is the legacy/default sentinel. */
static const touch_control_layout default_layout[TOUCH_LAYOUT_COUNT]={
    {150,640,100},{890,850,100},{680,880,100},{400,910,100},{940,80,100}
};
static touch_config touch_settings={
    TOUCH_VISIBILITY_AUTOMATIC,TOUCH_STYLE_CLASSIC,25,100,15,10,false,100,
    {{150,640,100},{890,850,100},{680,880,100},{400,910,100},{940,80,100}}
};
static const char *const visibility_names[]={"Automatic","Always visible","Always hidden"};
static const char *const style_names[]={"Classic","Modern"};
const char *TouchConfig_VisibilityName(unsigned visibility)
{ return visibility<3?visibility_names[visibility]:visibility_names[0]; }
const char *TouchConfig_StyleName(unsigned style)
{ return style<2?style_names[style]:style_names[0]; }
unsigned TouchConfig_CycleStyle(unsigned style,int direction)
{
    if(style>1) style=TOUCH_STYLE_CLASSIC;
    return direction<0?(style?TOUCH_STYLE_CLASSIC:TOUCH_STYLE_MODERN):(style+1U)%2U;
}
void TouchConfig_ConnectLayoutValidator(bool (*validator)(const touch_config *))
{ layout_validator=validator; }
bool TouchConfig_LayoutValid(const touch_config *config)
{ return layout_validator?layout_validator(config):true; }
unsigned TouchConfig_CycleVisibility(unsigned visibility,int direction)
{
    if(visibility>2) visibility=0;
    if(direction<0) return visibility?visibility-1U:2U;
    return (visibility+1U)%3U;
}
void TouchConfig_Defaults(touch_config *out)
{
    if(!out) return;
    memset(out,0,sizeof(*out));
    out->visibility=TOUCH_VISIBILITY_AUTOMATIC;out->style=TOUCH_STYLE_CLASSIC;
    out->opacity=25;out->size=100;out->deadzone=15;out->sensitivity=10;out->scale=100;
    memcpy(out->control,default_layout,sizeof(default_layout));
}
void TouchConfig_Get(touch_config *out) { if(out) *out=touch_settings; }
bool TouchConfig_Set(const touch_config *in)
{
    if(!in || in->visibility>TOUCH_VISIBILITY_HIDDEN) return false;
    touch_settings=*in;
    if(touch_settings.style>TOUCH_STYLE_MODERN) touch_settings.style=TOUCH_STYLE_CLASSIC;
    if(touch_settings.opacity<10) touch_settings.opacity=10;
    if(touch_settings.opacity>100) touch_settings.opacity=100;
    if(touch_settings.size<50) touch_settings.size=50;
    if(touch_settings.size>160) touch_settings.size=160;
    if(touch_settings.deadzone>85) touch_settings.deadzone=85;
    if(touch_settings.sensitivity<1) touch_settings.sensitivity=1;
    if(touch_settings.sensitivity>40) touch_settings.sensitivity=40;
    if(touch_settings.scale<50 || touch_settings.scale>160) touch_settings.scale=100;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        touch_control_layout *c=&touch_settings.control[i];
        if(!c->scale) { *c=default_layout[i];continue; }
        if(c->scale<50 || c->scale>160) c->scale=100;
        if(c->x>1000U) c->x=1000U;
        if(c->y>1000U) c->y=1000U;
    }
    /* Range-clamped settings can still overlap after a resize, global scale
       change or legacy migration. Fall back to the canonical geometry so every
       control remains reachable; tuning and visibility settings are retained. */
    if(layout_validator && !layout_validator(&touch_settings)) {
        touch_settings.scale=100;
        memcpy(touch_settings.control,default_layout,sizeof(default_layout));
        if(!layout_validator(&touch_settings)) touch_settings.size=100;
    }
    return true;
}
void TouchConfig_ResetLayout(touch_config *config)
{
    if(!config) return;
    config->scale=100;
    memcpy(config->control,default_layout,sizeof(default_layout));
}
static touch_editor_ops editor_ops;
void TouchEditor_Connect(const touch_editor_ops *ops)
{
    if(ops) editor_ops=*ops;
    else memset(&editor_ops,0,sizeof(editor_ops));
}
bool TouchEditor_Available(void) { return editor_ops.set_editing!=NULL; }
void TouchEditor_Enter(void) { if(editor_ops.set_editing) editor_ops.set_editing(true); }
bool TouchEditor_Active(void) { return editor_ops.editing && editor_ops.editing(); }
int TouchEditor_Selection(void) { return editor_ops.selection?editor_ops.selection():0; }
void TouchEditor_Select(int index) { if(editor_ops.select) editor_ops.select(index); }
void TouchEditor_Size(int direction) { if(editor_ops.size) editor_ops.size(direction); }
void TouchEditor_Nudge(int dx,int dy) { if(editor_ops.nudge) editor_ops.nudge(dx,dy); }
void TouchEditor_Mirror(void) { if(editor_ops.mirror) editor_ops.mirror(); }
void TouchEditor_Reset(void) { if(editor_ops.reset) editor_ops.reset(); }
void TouchEditor_Save(void) { if(editor_ops.apply) editor_ops.apply(); }
void TouchEditor_Cancel(void) { if(editor_ops.cancel) editor_ops.cancel(); }
void CT_VirtualSet(unsigned source,const ct_virtual_state *state)
{
    if(source>=2 || !state) return;
    /* A held virtual button is only a level. The original engine fires Use
       from CT_Pressed(CT_USE), so the make edge must be generated here for
       every virtual device. Repeating Set() while held never makes a second
       edge; CT_EndTic() clears the pulse without clearing the held level. */
    unsigned rising=state->buttons & ~(virtual_state[source].buttons) & (CT_VFIRE|CT_VUSE);
    if(rising&CT_VFIRE) CT_VirtualAction(CT_FIRE);
    if(rising&CT_VUSE) CT_VirtualAction(CT_USE);
    /* `turn` is a relative accumulator, not a held axis. Adding it to any
       undrained delta prevents a faster presentation pump from discarding
       input before the next 70 Hz gameplay consumer reads it. */
    long long turn=(long long)virtual_state[source].turn+(long long)state->turn;
    if(turn>8192) turn=8192;
    if(turn< -8192) turn= -8192;
    virtual_state[source]=*state;
    virtual_state[source].turn=(int)turn;
    float rate=virtual_state[source].turn_rate;
    if(rate>2.0f) rate=2.0f; else if(rate< -2.0f) rate= -2.0f;
    virtual_state[source].turn_rate=rate;
    if(rate==0.0f) turn_rate_remainder[source]=0.0;
    if(!(virtual_state[source].deadzone>=0.0f && virtual_state[source].deadzone<0.95f))
        virtual_state[source].deadzone=CT_VDEADZONE;
}
void CT_VirtualClear(unsigned source)
{
    if(source>=2) return;
    memset(&virtual_state[source],0,sizeof(virtual_state[source]));
    turn_rate_remainder[source]=0.0;
}
void CT_VirtualClearEdges(void)
{
    memset(virtual_pressed,0,sizeof(virtual_pressed));
    virtual_weapon_cycle=0;
}
static bool AnalogVector(const ct_virtual_state *state,float *x,float *y)
{
    if(!(state->deadzone>0.0f && state->deadzone<0.95f)) return false;
    float ax=state->move_x,ay=state->move_y;
    if(ax>1.0f) ax=1.0f; else if(ax< -1.0f) ax= -1.0f;
    if(ay>1.0f) ay=1.0f; else if(ay< -1.0f) ay= -1.0f;
    float length=sqrtf(ax*ax+ay*ay);
    if(length<=state->deadzone) return false;
    /* Rescale the live range so crossing the dead zone starts at zero and a
       full-deflection stick still reaches the original maximum speed. This
       also bounds diagonal magnitude to one. */
    float scale=(length-state->deadzone)/((1.0f-state->deadzone)*length);
    float sx=ax*scale,sy=ay*scale;
    /* The rescale can exceed one on a diagonal; clamp again so no source or
       combination can move faster than the original full-speed translation. */
    float live=sqrtf(sx*sx+sy*sy);
    if(live>1.0f) { sx/=live;sy/=live; }
    *x=sx;*y=sy;return true;
}
void CT_VirtualMove(ct_virtual_move *out)
{
    if(!out) return;
    out->forward=out->strafe=0.0f;out->run=false;
    float best=0.0f;
    for(unsigned i=0;i<2;++i) {
        float x=0.0f,y=0.0f;
        if(AnalogVector(&virtual_state[i],&x,&y)) {
            float length=x*x+y*y;
            if(length>best) { best=length;out->strafe=x;out->forward=y; }
        }
        if(virtual_state[i].buttons&CT_VRUN) out->run=true;
    }
}
int CT_VirtualTurnCounts(unsigned maximum)
{
    if(maximum>128U) maximum=128U;
    int result=0;double magnitude=0.0;
    for(unsigned i=0;i<2;++i) {
        double rate=(double)virtual_state[i].turn_rate;
        if(rate>2.0) rate=2.0; else if(rate< -2.0) rate= -2.0;
        double wanted=rate*(double)maximum+turn_rate_remainder[i];
        int whole=(int)wanted;
        turn_rate_remainder[i]=wanted-(double)whole;
        if(fabs(rate)>magnitude) { magnitude=fabs(rate);result=whole; }
    }
    int limit=(int)maximum*2;
    if(result>limit) result=limit;
    if(result< -limit) result= -limit;
    return result;
}
void CT_VirtualAction(ct_action action)
{ if((unsigned)action<CT_ACTIONS) virtual_pressed[action]=true; }
void CT_VirtualWeaponCycle(int direction)
{ if(direction) virtual_weapon_cycle=direction>0?1:-1; }
int CT_ConsumeWeaponCycle(void)
{
    int result=virtual_weapon_cycle;virtual_weapon_cycle=0;return result;
}
void CT_Clear(void)
{
    memset(keys,0,sizeof(keys));memset(buttons,0,sizeof(buttons));motion=0;
    memset(virtual_state,0,sizeof(virtual_state));memset(turn_rate_remainder,0,sizeof(turn_rate_remainder));
    virtual_weapon_cycle=0;CT_EndTic();
}
void CT_ClearMouseButtons(void) { memset(buttons,0,sizeof(buttons));memset(clicks,0,sizeof(clicks)); }
void CT_EndTic(void)
{
    memset(pressed,0,sizeof(pressed));memset(clicks,0,sizeof(clicks));
    memset(virtual_pressed,0,sizeof(virtual_pressed));virtual_weapon_cycle=0;nextkey=0;
    for(unsigned i=0;i<2;++i) virtual_state[i].turn=0;
}
void CT_DefaultProfile(ct_preset value,ct_profile *profile)
{
    static const unsigned classic[CT_ACTIONS][2]={
        {82,96},{81,90},{80,92},{79,94},{0,0},{0,0},{225,229},{226,230},
        {224,228},{44,0},{30,0},{31,0},{32,0},{33,0},{41,0}
    };
    memset(profile,0,sizeof(*profile));memcpy(profile->binding,classic,sizeof(classic));
    profile->mouse=value==CT_MODERN;profile->sensitivity=10;
    if(value==CT_MODERN) {
        profile->binding[CT_FORWARD][0]=26;profile->binding[CT_FORWARD][1]=82;
        profile->binding[CT_BACK][0]=22;profile->binding[CT_BACK][1]=81;
        profile->binding[CT_STRAFE_LEFT][0]=4;profile->binding[CT_STRAFE_RIGHT][0]=7;
    }
}
static bool ValidKey(unsigned action,unsigned key)
{
    return key<CT_KEYS && (!key || key>=4) &&
        !(key==41 && action!=CT_MENU) && !(key>=58 && key<=69);
}
bool CT_ValidProfile(const ct_profile *profile)
{
    if(!profile || profile->sensitivity<1 || profile->sensitivity>40) return false;
    bool used[CT_KEYS]={false};
    for(unsigned a=0;a<CT_ACTIONS;++a) for(unsigned slot=0;slot<2;++slot) {
        unsigned key=profile->binding[a][slot];
        if(!ValidKey(a,key) || (key && used[key])) return false;
        if(key) used[key]=true;
    }
    return true;
}
void CT_GetProfile(ct_preset value,ct_profile *profile)
{
    if(value==preset) {
        memset(profile,0,sizeof(*profile));memcpy(profile->binding,bindings,sizeof(bindings));
        profile->mouse=mouse;profile->invert=invert;profile->sensitivity=sensitivity;
    } else if((unsigned)value<2 && initialized[value]) *profile=profiles[value];
    else CT_DefaultProfile(value,profile);
}
bool CT_SetProfile(ct_preset value,const ct_profile *profile)
{
    if((unsigned)value>=2 || !CT_ValidProfile(profile)) return false;
    profiles[value]=*profile;initialized[value]=true;
    if(value==preset) {
        memcpy(bindings,profile->binding,sizeof(bindings));mouse=profile->mouse;
        invert=profile->invert;sensitivity=profile->sensitivity;CT_Clear();
    }
    return true;
}
void CT_SelectPreset(ct_preset value)
{
    if((unsigned)value>=2 || value==preset) return;
    CT_GetProfile(preset,&profiles[preset]);initialized[preset]=true;
    ct_profile next;CT_GetProfile(value,&next);preset=value;(void)CT_SetProfile(value,&next);
}
void CT_Reset(ct_preset value)
{
    if((unsigned)value>=2) return;
    if(value!=preset) { CT_GetProfile(preset,&profiles[preset]);initialized[preset]=true; }
    ct_profile defaults;CT_DefaultProfile(value,&defaults);preset=value;(void)CT_SetProfile(value,&defaults);
}
ct_preset CT_Preset(void) { return preset; }
void CT_Key(unsigned key,bool down)
{
    if(!key || key>=CT_KEYS) return;
    if(down && !keys[key]) { pressed[key]=true;nextkey=key; }
    keys[key]=down;
}
void CT_LegacyKey(unsigned scan,bool down)
{
    /* Legacy engine/test callers use original set-1 keys. SDL feeds the USB
       keys directly and updates menu state through IN_MenuKeyEvent instead. */
    static const unsigned letters[26]={0x1e,0x30,0x2e,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1f,0x14,0x16,0x2f,0x11,0x2d,0x15,0x2c};
    for(unsigned i=0;i<26;++i) if(scan==letters[i]) { CT_Key(i+4,down);return; }
    if(scan>=2 && scan<=10) { CT_Key(scan+28,down);return; }
    unsigned key=0;
    switch(scan) {
    case 11:key=39;break;case 1:key=41;break;case 0x1c:key=40;break;case 0x39:key=44;break;
    case 0x48:key=82;break;case 0x50:key=81;break;case 0x4b:key=80;break;case 0x4d:key=79;break;
    case 0x2a:key=225;break;case 0x36:key=229;break;case 0x1d:key=224;break;case 0x38:key=226;break;
    default:break;
    }
    CT_Key(key,down);
}
void CT_MouseButton(unsigned button,bool down)
{
    if(!mouse || button>=4 || !button) return;
    if(down && !buttons[button]) clicks[button]=true;
    buttons[button]=down;
}
void CT_MouseMotion(double x)
{
    if(!mouse || !(x>=-DBL_MAX && x<=DBL_MAX)) return;
    if(x>4096) x=4096;
    if(x< -4096) x=-4096;
    motion+=x*(double)sensitivity*(invert?-1.0:1.0);
    if(motion>7200) motion=7200;
    if(motion< -7200) motion=-7200;
}
int CT_MouseTurn(void)
{
    int value=(int)motion;motion-=value;
    for(unsigned i=0;i<2;++i) { value+=virtual_state[i].turn;virtual_state[i].turn=0; }
    if(value>8192) value=8192;
    if(value< -8192) value= -8192;
    return value;
}
bool CT_Down(ct_action action)
{
    if((unsigned)action>=CT_ACTIONS) return false;
    for(unsigned slot=0;slot<2;++slot) { unsigned key=bindings[action][slot];if(key && (keys[key] || pressed[key])) return true; }
    unsigned button=action==CT_FIRE?1U:action==CT_USE?3U:0U;
    if(mouse && button && (buttons[button] || clicks[button])) return true;
    if((action==CT_FIRE || action==CT_USE) && virtual_pressed[action]) return true;
    unsigned flag=0;
    if(action==CT_FIRE) flag=CT_VFIRE;
    else if(action==CT_USE) flag=CT_VUSE;
    else if(action==CT_RUN) flag=CT_VRUN;
    else if(action==CT_FORWARD) flag=CT_VFORWARD;
    else if(action==CT_BACK) flag=CT_VBACK;
    else if(action==CT_STRAFE_RIGHT) flag=CT_VSTRAFE_RIGHT;
    else if(action==CT_STRAFE_LEFT) flag=CT_VSTRAFE_LEFT;
    for(unsigned i=0;i<2;++i) if(flag && (virtual_state[i].buttons&flag)) return true;
    return false;
}
bool CT_Pressed(ct_action action)
{
    if((unsigned)action>=CT_ACTIONS) return false;
    bool result=false;
    for(unsigned slot=0;slot<2;++slot) { unsigned key=bindings[action][slot];if(key && pressed[key]) { result=true;pressed[key]=false; } }
    unsigned button=action==CT_USE?3U:action==CT_FIRE?1U:0U;
    if(mouse && button && clicks[button]) { result=true;clicks[button]=false; }
    if(virtual_pressed[action]) { result=true;virtual_pressed[action]=false; }
    return result;
}
unsigned CT_Binding(ct_action action,unsigned slot) { return (unsigned)action<CT_ACTIONS && slot<2?bindings[action][slot]:0; }
bool CT_Bind(ct_action action,unsigned slot,unsigned key)
{
    if((unsigned)action>=CT_ACTIONS || slot>=2 || !ValidKey((unsigned)action,key)) return false;
    /* Escape remains a safe menu/cancel key; F1-F10 are DOS panel shortcuts; F11 controls scaling and F12 captures screenshots. */
    if((key==41 && action!=CT_MENU) || (key>=58 && key<=69)) return false;
    if(key) for(unsigned a=0;a<CT_ACTIONS;++a) for(unsigned s=0;s<2;++s)
        if((a!=(unsigned)action || s!=slot) && bindings[a][s]==key) return false;
    bindings[action][slot]=key;CT_Clear();return true;
}
const char *CT_ActionName(ct_action action)
{
    static const char *const names[]={"Forward","Backward","Turn left","Turn right","Strafe left","Strafe right","Run","Alt strafe","Fire","Use / open","Knife","Pistol","Machine gun","Chaingun","Menu"};
    return (unsigned)action<CT_ACTIONS?names[action]:"Unknown";
}
bool CT_MouseEnabled(void) { return mouse; }
void CT_SetMouse(bool value) { mouse=value;CT_Clear(); }
unsigned CT_Sensitivity(void) { return sensitivity; }
void CT_SetSensitivity(unsigned value) { if(value>=1 && value<=40) { sensitivity=value;motion=0; } }
bool CT_Invert(void) { return invert; }
void CT_SetInvert(bool value) { invert=value;motion=0; }
unsigned CT_NextKey(void) { unsigned key=nextkey;nextkey=0;return key; }
