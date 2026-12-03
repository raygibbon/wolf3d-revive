/* SPDX-License-Identifier: GPL-2.0-only */
#include "WL_CONTROLS.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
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
static bool (*menu_layout_validator)(const touch_config *);
/* Safe-area thousandths: the same layout survived rotation, display modes and
   APK updates. A zero control scale is the legacy/default sentinel. */
static const touch_control_layout default_layout[TOUCH_LAYOUT_COUNT]={
    {150,640,100,100,true},{890,850,100,100,true},{680,880,100,100,true},
    {400,910,100,100,true},{940,80,100,100,true},{650,640,100,100,true}
};
static touch_config touch_settings={
    TOUCH_VISIBILITY_AUTOMATIC,TOUCH_STYLE_CLASSIC,25,100,15,10,false,100,
    100,100,100,15,100,45,0,0,false,0,false,
    {{150,640,100,100,true},{890,850,100,100,true},{680,880,100,100,true},
     {400,910,100,100,true},{940,80,100,100,true},{650,640,100,100,true}}
};
static touch_config menu_settings={
    TOUCH_VISIBILITY_ALWAYS,TOUCH_STYLE_CLASSIC,35,100,15,10,false,100,
    100,100,100,15,100,45,0,0,false,0,false,
    {{120,500,100,100,true},{880,500,100,100,true},{500,880,100,100,true},
     {120,880,100,100,true},{940,80,100,100,true},{650,640,100,100,true}}
};
static ct_gamepad_config gamepad_settings={18,100,false,true,false,
    {12,13,14,15,28,1,8,10,11,7},{12,13,14,15,1,2,7},18,100,25,18,false};
static bool gamepad_connected;
void CT_GamepadSetConnected(bool connected) { gamepad_connected=connected; }
bool CT_GamepadConnected(void) { return gamepad_connected; }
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
void TouchConfig_ConnectMenuLayoutValidator(bool (*validator)(const touch_config *))
{ menu_layout_validator=validator; }
bool TouchConfig_LayoutValid(const touch_config *config)
{ return layout_validator?layout_validator(config):true; }
bool TouchConfig_LayoutValidMenu(const touch_config *config)
{ return menu_layout_validator?menu_layout_validator(config):true; }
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
    out->move_sensitivity=100;out->turn_sensitivity=100;out->aim_sensitivity=100;
    out->strafe_deadzone=15;out->strafe_sensitivity=100;
    out->aim_start=45;out->aim_side=0;out->run_mode=0;out->floating=false;
    out->aim_scheme=0;out->swap_sticks=false;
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
    if(touch_settings.move_sensitivity<1) touch_settings.move_sensitivity=1;
    if(touch_settings.move_sensitivity>300) touch_settings.move_sensitivity=300;
    if(touch_settings.turn_sensitivity<1) touch_settings.turn_sensitivity=1;
    if(touch_settings.turn_sensitivity>300) touch_settings.turn_sensitivity=300;
    if(touch_settings.aim_sensitivity<1) touch_settings.aim_sensitivity=1;
    if(touch_settings.aim_sensitivity>300) touch_settings.aim_sensitivity=300;
    if(touch_settings.strafe_deadzone>85) touch_settings.strafe_deadzone=85;
    if(touch_settings.strafe_sensitivity<1) touch_settings.strafe_sensitivity=1;
    if(touch_settings.strafe_sensitivity>300) touch_settings.strafe_sensitivity=300;
    if(touch_settings.aim_start>90) touch_settings.aim_start=90;
    if(touch_settings.aim_side>1) touch_settings.aim_side=0;
    if(touch_settings.run_mode>2) touch_settings.run_mode=0;
    if(touch_settings.aim_scheme>1) touch_settings.aim_scheme=0;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        touch_control_layout *c=&touch_settings.control[i];
        if(!c->scale) { *c=default_layout[i];continue; }
        if(c->scale<50 || c->scale>160) c->scale=100;
        if(c->opacity>100U) c->opacity=100U;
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
void TouchConfig_GetMenu(touch_config *out) { if(out) *out=menu_settings; }
bool TouchConfig_SetMenu(const touch_config *in)
{
    if(!in || in->visibility>TOUCH_VISIBILITY_HIDDEN) return false;
    menu_settings=*in;
    if(menu_settings.style>TOUCH_STYLE_MODERN) menu_settings.style=TOUCH_STYLE_CLASSIC;
    if(menu_settings.opacity<10) menu_settings.opacity=10;
    if(menu_settings.opacity>100) menu_settings.opacity=100;
    if(menu_settings.size<50) menu_settings.size=50;
    if(menu_settings.size>160) menu_settings.size=160;
    if(menu_settings.deadzone>85) menu_settings.deadzone=85;
    if(menu_settings.scale<50 || menu_settings.scale>160) menu_settings.scale=100;
    if(menu_settings.move_sensitivity<1) menu_settings.move_sensitivity=1;
    if(menu_settings.move_sensitivity>300) menu_settings.move_sensitivity=300;
    if(menu_settings.turn_sensitivity<1) menu_settings.turn_sensitivity=1;
    if(menu_settings.turn_sensitivity>300) menu_settings.turn_sensitivity=300;
    if(menu_settings.aim_sensitivity<1) menu_settings.aim_sensitivity=1;
    if(menu_settings.aim_sensitivity>300) menu_settings.aim_sensitivity=300;
    if(menu_settings.strafe_deadzone>85) menu_settings.strafe_deadzone=85;
    if(menu_settings.strafe_sensitivity<1) menu_settings.strafe_sensitivity=1;
    if(menu_settings.strafe_sensitivity>300) menu_settings.strafe_sensitivity=300;
    if(menu_settings.aim_start>90) menu_settings.aim_start=90;
    if(menu_settings.aim_side>1) menu_settings.aim_side=0;
    if(menu_settings.run_mode>2) menu_settings.run_mode=0;
    if(menu_settings.aim_scheme>1) menu_settings.aim_scheme=0;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        touch_control_layout *c=&menu_settings.control[i];
        if(!c->scale) { *c=default_layout[i];continue; }
        if(c->scale<50 || c->scale>160) c->scale=100;
        if(c->opacity>100U) c->opacity=100U;
        if(c->x>1000U) c->x=1000U;
        if(c->y>1000U) c->y=1000U;
    }
    if(menu_layout_validator && !menu_layout_validator(&menu_settings)) {
        menu_settings.scale=100;
        memcpy(menu_settings.control,default_layout,sizeof(default_layout));
        if(!menu_layout_validator(&menu_settings)) menu_settings.size=100;
    }
    return true;
}
void CT_GamepadDefaults(ct_gamepad_config *out)
{
    if(!out) return;
    out->deadzone=18;out->sensitivity=100;out->invert=false;
    out->auto_hide=true;out->manual_override=false;
    out->right_deadzone=18;out->move_sensitivity=100;out->trigger_press=25;out->trigger_release=18;out->swap_sticks=false;
    static const unsigned game[]={12,13,14,15,28,1,8,10,11,7};
    static const unsigned menu[]={12,13,14,15,1,2,7};
    memcpy(out->game_binding,game,sizeof(game));memcpy(out->menu_binding,menu,sizeof(menu));
}
void CT_GamepadGet(ct_gamepad_config *out) { if(out) *out=gamepad_settings; }
bool CT_GamepadSet(const ct_gamepad_config *in)
{
    if(!in) return false;
    gamepad_settings=*in;
    if(gamepad_settings.deadzone>85) gamepad_settings.deadzone=85;
    if(gamepad_settings.sensitivity<25) gamepad_settings.sensitivity=25;
    if(gamepad_settings.sensitivity>300) gamepad_settings.sensitivity=300;
    if(gamepad_settings.right_deadzone>85) gamepad_settings.right_deadzone=85;
    if(gamepad_settings.move_sensitivity<25) gamepad_settings.move_sensitivity=25;
    if(gamepad_settings.move_sensitivity>300) gamepad_settings.move_sensitivity=300;
    if(gamepad_settings.trigger_press<5 || gamepad_settings.trigger_press>95) gamepad_settings.trigger_press=25;
    if(gamepad_settings.trigger_release>=gamepad_settings.trigger_press) gamepad_settings.trigger_release=gamepad_settings.trigger_press-1;
    ct_gamepad_config defaults;CT_GamepadDefaults(&defaults);
    for(unsigned i=0;i<CT_PAD_GAME_ACTIONS;++i) if(gamepad_settings.game_binding[i]>CT_PAD_SOURCE_MAX) gamepad_settings.game_binding[i]=defaults.game_binding[i];
    for(unsigned i=0;i<CT_PAD_MENU_ACTIONS;++i) if(gamepad_settings.menu_binding[i]>CT_PAD_SOURCE_MAX) gamepad_settings.menu_binding[i]=defaults.menu_binding[i];
    return true;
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
    if(!(virtual_state[source].deadzone>=0.0f) || virtual_state[source].deadzone>=0.95f)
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
    float deadzone=state->deadzone;
    if(!(deadzone>=0.0f) || deadzone>=0.95f) deadzone=CT_VDEADZONE;
    float ax=state->move_x,ay=state->move_y;
    if(ax>1.0f) ax=1.0f; else if(ax< -1.0f) ax= -1.0f;
    if(ay>1.0f) ay=1.0f; else if(ay< -1.0f) ay= -1.0f;
    float length=sqrtf(ax*ax+ay*ay);
    if(length<=0.0f) return false;
    if(deadzone>0.0f && length<=deadzone) return false;
    /* Rescale the live range so crossing the dead zone starts at zero and a
       full-deflection stick still reaches the original maximum speed. This
       also bounds diagonal magnitude to one. */
    float scale=deadzone>0.0f?(length-deadzone)/((1.0f-deadzone)*length):1.0f;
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

/* ---- Named controller profiles ------------------------------------------ */
static ct_controller_profile controller_profiles[CT_CONTROLLER_PROFILES_MAX];
static unsigned controller_profile_count;
static int controller_profile_active;
static bool controller_profiles_ready;

static void MenuDefaults(touch_config *out)
{
    TouchConfig_Defaults(out);
    out->visibility=TOUCH_VISIBILITY_ALWAYS;
    out->opacity=35;
    static const touch_control_layout menu_layout[TOUCH_LAYOUT_COUNT]={
        {120,500,100,100,true},{880,500,100,100,true},{500,880,100,100,true},
        {120,880,100,100,true},{940,80,100,100,true}
    };
    memcpy(out->control,menu_layout,sizeof(menu_layout));
}
void CT_ControllerProfileDefaults(ct_controller_profile *out,const char *name)
{
    if(!out) return;
    memset(out,0,sizeof(*out));
    if(name) { strncpy(out->name,name,sizeof(out->name)-1);out->name[sizeof(out->name)-1]=0; }
    TouchConfig_Defaults(&out->gameplay);
    MenuDefaults(&out->menu);
    CT_GamepadDefaults(&out->gamepad);
}
static void EnsureProfiles(void)
{
    if(controller_profiles_ready) return;
    controller_profiles_ready=true;controller_profile_count=1;controller_profile_active=0;
    CT_ControllerProfileDefaults(&controller_profiles[0],"Default");
    controller_profiles[0].gameplay=touch_settings;
    controller_profiles[0].menu=menu_settings;
    controller_profiles[0].gamepad=gamepad_settings;
}
unsigned CT_ControllerProfileCount(void) { EnsureProfiles();return controller_profile_count; }
const ct_controller_profile *CT_ControllerProfileGet(unsigned index)
{
    EnsureProfiles();
    return index<controller_profile_count?&controller_profiles[index]:NULL;
}
int CT_ControllerProfileActive(void) { EnsureProfiles();return controller_profile_active; }
void CT_ControllerProfileCapture(void)
{
    EnsureProfiles();
    if(controller_profile_active<0 || (unsigned)controller_profile_active>=controller_profile_count) return;
    ct_controller_profile *p=&controller_profiles[controller_profile_active];
    p->gameplay=touch_settings;p->menu=menu_settings;p->gamepad=gamepad_settings;
}
bool CT_ControllerProfileApply(unsigned index)
{
    EnsureProfiles();
    if(index>=controller_profile_count) return false;
    touch_settings=controller_profiles[index].gameplay;
    menu_settings=controller_profiles[index].menu;
    gamepad_settings=controller_profiles[index].gamepad;
    (void)TouchConfig_Set(&touch_settings);
    (void)TouchConfig_SetMenu(&menu_settings);
    (void)CT_GamepadSet(&gamepad_settings);
    controller_profile_active=(int)index;
    CT_Clear();CT_VirtualClearEdges();
    return true;
}
bool CT_ControllerProfileAdd(const char *name)
{
    EnsureProfiles();
    if(controller_profile_count>=CT_CONTROLLER_PROFILES_MAX) return false;
    char fallback[CT_CONTROLLER_PROFILE_NAME];
    (void)snprintf(fallback,sizeof(fallback),"Profile %u",controller_profile_count+1U);
    CT_ControllerProfileDefaults(&controller_profiles[controller_profile_count],name && *name?name:fallback);
    ++controller_profile_count;
    return true;
}
bool CT_ControllerProfileDuplicate(unsigned index)
{
    EnsureProfiles();
    if(index>=controller_profile_count || controller_profile_count>=CT_CONTROLLER_PROFILES_MAX) return false;
    ct_controller_profile *dst=&controller_profiles[controller_profile_count],*src=&controller_profiles[index];
    *dst=*src;
    char suffix[8]=" Copy";size_t length=strlen(dst->name),room=sizeof(dst->name)-1U;
    if(length+strlen(suffix)>room) length=room-strlen(suffix);
    dst->name[length]=0;strncat(dst->name,suffix,sizeof(dst->name)-strlen(dst->name)-1U);
    ++controller_profile_count;
    return true;
}
bool CT_ControllerProfileDelete(unsigned index)
{
    EnsureProfiles();
    if(index>=controller_profile_count || controller_profile_count<=1) return false;
    for(unsigned i=index+1;i<controller_profile_count;++i) controller_profiles[i-1]=controller_profiles[i];
    --controller_profile_count;
    if((unsigned)index<(unsigned)controller_profile_active) --controller_profile_active;
    if((unsigned)controller_profile_active>=controller_profile_count)
        controller_profile_active=(int)controller_profile_count-1;
    if((int)index==controller_profile_active || (unsigned)index<(unsigned)controller_profile_active)
        (void)CT_ControllerProfileApply((unsigned)controller_profile_active);
    return true;
}
bool CT_ControllerProfileRename(unsigned index,const char *name)
{
    EnsureProfiles();
    if(index>=controller_profile_count || !name) return false;
    const char *start=name;while(*start==' ' || *start=='\t') ++start;
    size_t length=strlen(start);while(length && (start[length-1]==' ' || start[length-1]=='\t')) --length;
    if(!length) return false;
    if(length>=sizeof(controller_profiles[index].name)) length=sizeof(controller_profiles[index].name)-1U;
    memcpy(controller_profiles[index].name,start,length);
    controller_profiles[index].name[length]=0;
    return true;
}
void CT_ControllerProfileReset(unsigned index)
{
    EnsureProfiles();
    if(index>=controller_profile_count) return;
    char name[CT_CONTROLLER_PROFILE_NAME];
    memcpy(name,controller_profiles[index].name,sizeof(name));
    CT_ControllerProfileDefaults(&controller_profiles[index],name);
    if((int)index==controller_profile_active) (void)CT_ControllerProfileApply(index);
}
void CT_ControllerProfileLoad(const ct_controller_profile *list,unsigned count,int active)
{
    EnsureProfiles();
    if(!list || !count) return;
    if(count>CT_CONTROLLER_PROFILES_MAX) count=CT_CONTROLLER_PROFILES_MAX;
    memcpy(controller_profiles,list,count*sizeof(*list));
    controller_profile_count=count;
    for(unsigned i=0;i<count;++i) {
        controller_profiles[i].name[sizeof(controller_profiles[i].name)-1]=0;
        if(!controller_profiles[i].name[0]) (void)snprintf(controller_profiles[i].name,sizeof(controller_profiles[i].name),"Profile %u",i+1U);
        /* Validate every profile on load and persist the sanitised values so
           later apply/export never resurrects out-of-range fields. Visibility
           is the one field the setters reject rather than clamp. */
        if(controller_profiles[i].gameplay.visibility>TOUCH_VISIBILITY_HIDDEN)
            controller_profiles[i].gameplay.visibility=TOUCH_VISIBILITY_AUTOMATIC;
        if(controller_profiles[i].menu.visibility>TOUCH_VISIBILITY_HIDDEN)
            controller_profiles[i].menu.visibility=TOUCH_VISIBILITY_AUTOMATIC;
        (void)TouchConfig_Set(&controller_profiles[i].gameplay);
        controller_profiles[i].gameplay=touch_settings;
        (void)TouchConfig_SetMenu(&controller_profiles[i].menu);
        controller_profiles[i].menu=menu_settings;
        ct_gamepad_config g=controller_profiles[i].gamepad;
        (void)CT_GamepadSet(&g);
        controller_profiles[i].gamepad=gamepad_settings;
    }
    if(active<0 || (unsigned)active>=count) active=0;
    controller_profile_active=active;
    touch_settings=controller_profiles[active].gameplay;
    menu_settings=controller_profiles[active].menu;
    gamepad_settings=controller_profiles[active].gamepad;
    (void)TouchConfig_Set(&touch_settings);
    (void)TouchConfig_SetMenu(&menu_settings);
    (void)CT_GamepadSet(&gamepad_settings);
}
unsigned CT_ControllerProfileExport(ct_controller_profile *list,unsigned capacity,int *active)
{
    EnsureProfiles();
    if(active) *active=controller_profile_active;
    if(!list || !capacity) return 0;
    unsigned count=controller_profile_count<capacity?controller_profile_count:capacity;
    for(unsigned i=0;i<count;++i) list[i]=controller_profiles[i];
    return count;
}

/* ---- Native-resolution setup panel bridge ------------------------------- */
static controller_setup_ops setup_ops;
void ControllerSetup_Connect(const controller_setup_ops *ops)
{
    if(ops) setup_ops=*ops;
    else memset(&setup_ops,0,sizeof(setup_ops));
}
bool ControllerSetup_Available(void) { return setup_ops.open!=NULL && (!setup_ops.available || setup_ops.available()); }
void ControllerSetup_Open(void) { if(setup_ops.open) setup_ops.open(); }
