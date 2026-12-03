/* SPDX-License-Identifier: GPL-2.0-only */
#include "controller_config_bridge.h"
#include <string.h>

void ControllerConfig_EncodePad(const ct_gamepad_config *c,int *out)
{
    if(!c || !out) return;
    out[0]=(int)c->deadzone;out[1]=(int)c->sensitivity;out[2]=c->invert?1:0;
    out[3]=c->auto_hide?1:0;out[4]=c->manual_override?1:0;
    out[5]=(int)c->right_deadzone;out[6]=(int)c->move_sensitivity;out[7]=c->swap_sticks?1:0;
    out[8]=(int)c->trigger_press;out[9]=(int)c->trigger_release;
    for(unsigned i=0;i<CT_PAD_GAME_ACTIONS;++i) out[10+i]=(int)c->game_binding[i];
    for(unsigned i=0;i<CT_PAD_MENU_ACTIONS;++i) out[10+CT_PAD_GAME_ACTIONS+i]=(int)c->menu_binding[i];
}
bool ControllerConfig_DecodePad(ct_gamepad_config *c,const int *in,size_t count)
{
    if(!c || !in || count!=CONTROLLER_CONFIG_PAD_VALUES || in[0]<0 || in[0]>85 ||
       in[1]<25 || in[1]>300 || in[2]<0 || in[2]>1 || in[3]<0 || in[3]>1 || in[4]<0 || in[4]>1) return false;
    if(in[5]<0 || in[5]>85 || in[6]<25 || in[6]>300 || in[7]<0 || in[7]>1 ||
       in[8]<5 || in[8]>95 || in[9]<0 || in[9]>=in[8]) return false;
    for(unsigned i=10;i<CONTROLLER_CONFIG_PAD_VALUES;++i) if(in[i]<0 || in[i]>CT_PAD_SOURCE_MAX) return false;
    ct_gamepad_config candidate=*c;candidate.deadzone=(unsigned)in[0];candidate.sensitivity=(unsigned)in[1];
    candidate.invert=in[2]!=0;candidate.auto_hide=in[3]!=0;candidate.manual_override=in[4]!=0;
    candidate.right_deadzone=(unsigned)in[5];candidate.move_sensitivity=(unsigned)in[6];candidate.swap_sticks=in[7]!=0;
    candidate.trigger_press=(unsigned)in[8];candidate.trigger_release=(unsigned)in[9];
    for(unsigned i=0;i<CT_PAD_GAME_ACTIONS;++i) candidate.game_binding[i]=(unsigned)in[10+i];
    for(unsigned i=0;i<CT_PAD_MENU_ACTIONS;++i) candidate.menu_binding[i]=(unsigned)in[10+CT_PAD_GAME_ACTIONS+i];
    *c=candidate;return true;
}

void ControllerConfig_EncodeLayout(const touch_config *c,int *out)
{
    if(!c || !out) return;
    out[0]=(int)c->opacity;out[1]=(int)c->size;out[2]=(int)c->scale;
    out[3+TOUCH_LAYOUT_COUNT*5]=(int)c->aim_scheme;
    out[4+TOUCH_LAYOUT_COUNT*5]=(int)c->strafe_deadzone;
    out[5+TOUCH_LAYOUT_COUNT*5]=(int)c->strafe_sensitivity;
    out[6+TOUCH_LAYOUT_COUNT*5]=c->swap_sticks?1:0;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        unsigned j=3+i*5;const touch_control_layout *v=&c->control[i];
        out[j]=(int)v->x;out[j+1]=(int)v->y;out[j+2]=(int)v->scale;
        out[j+3]=(int)v->opacity;out[j+4]=v->enabled?1:0;
    }
}
bool ControllerConfig_DecodeLayout(touch_config *c,const int *in,size_t count)
{
    if(!c || !in || count!=CONTROLLER_CONFIG_LAYOUT_VALUES) return false;
    for(unsigned i=0;i<CONTROLLER_CONFIG_LAYOUT_VALUES;++i) if(in[i]<0) return false;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) if(in[3+i*5+4]>1) return false;
    if(in[3+TOUCH_LAYOUT_COUNT*5]>1) return false;
    if(in[4+TOUCH_LAYOUT_COUNT*5]>85 || in[5+TOUCH_LAYOUT_COUNT*5]<1 ||
       in[5+TOUCH_LAYOUT_COUNT*5]>300 || in[6+TOUCH_LAYOUT_COUNT*5]>1) return false;
    touch_config candidate=*c;
    candidate.aim_scheme=(unsigned)in[3+TOUCH_LAYOUT_COUNT*5];
    candidate.strafe_deadzone=(unsigned)in[4+TOUCH_LAYOUT_COUNT*5];
    candidate.strafe_sensitivity=(unsigned)in[5+TOUCH_LAYOUT_COUNT*5];
    candidate.swap_sticks=in[6+TOUCH_LAYOUT_COUNT*5]!=0;
    candidate.opacity=(unsigned)in[0];candidate.size=(unsigned)in[1];candidate.scale=(unsigned)in[2];
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        unsigned j=3+i*5;touch_control_layout *v=&candidate.control[i];
        v->x=(unsigned)in[j];v->y=(unsigned)in[j+1];v->scale=(unsigned)in[j+2];
        v->opacity=(unsigned)in[j+3];v->enabled=in[j+4]!=0;
    }
    *c=candidate;return true;
}

/* Validate the complete candidate before changing live state. Setters perform
   legacy recovery by clamping, which is inappropriate for an edited session:
   malformed or stale UI results must leave all three settings untouched. */
static bool TouchValid(const touch_config *c)
{
    if(c->visibility>TOUCH_VISIBILITY_HIDDEN || c->style>TOUCH_STYLE_MODERN ||
       c->opacity<10 || c->opacity>100 || c->size<50 || c->size>160 ||
       c->deadzone>85 || c->sensitivity<1 || c->sensitivity>40 ||
       c->scale<50 || c->scale>160 || c->move_sensitivity<1 || c->move_sensitivity>300 ||
       c->turn_sensitivity<1 || c->turn_sensitivity>300 || c->aim_sensitivity<1 ||
       c->aim_sensitivity>300 || c->strafe_deadzone>85 ||
       c->strafe_sensitivity<1 || c->strafe_sensitivity>300 ||
       c->aim_start>90 || c->aim_side>1 || c->run_mode>2 || c->aim_scheme>1) return false;
    for(unsigned i=0;i<TOUCH_LAYOUT_COUNT;++i) {
        const touch_control_layout *v=&c->control[i];
        if(v->x>1000 || v->y>1000 || v->scale<50 || v->scale>160 || v->opacity>100) return false;
    }
    return true;
}
void ControllerConfig_Begin(controller_config_session *session)
{
    if(!session) return;
    memset(session,0,sizeof(*session));
    TouchConfig_Get(&session->gameplay);TouchConfig_GetMenu(&session->menu);
    CT_GamepadGet(&session->gamepad);
    session->profile_index=CT_ControllerProfileActive();
    const ct_controller_profile *profile=CT_ControllerProfileGet((unsigned)session->profile_index);
    if(!profile) return;
    memcpy(session->profile_name,profile->name,sizeof(session->profile_name));
    session->active=true;
}
bool ControllerConfig_Commit(controller_config_session *session)
{
    if(!session || !session->active || session->profile_index!=CT_ControllerProfileActive()) return false;
    const ct_controller_profile *profile=CT_ControllerProfileGet((unsigned)session->profile_index);
    if(!profile || memcmp(profile->name,session->profile_name,sizeof(session->profile_name))!=0 ||
       !TouchValid(&session->gameplay) ||
       !TouchValid(&session->menu) || !TouchConfig_LayoutValid(&session->gameplay) ||
       !TouchConfig_LayoutValidMenu(&session->menu) ||
       session->gamepad.deadzone>85 || session->gamepad.sensitivity<25 ||
       session->gamepad.sensitivity>300) return false;
    (void)TouchConfig_Set(&session->gameplay);
    (void)TouchConfig_SetMenu(&session->menu);
    (void)CT_GamepadSet(&session->gamepad);
    CT_ControllerProfileCapture();
    session->active=false;
    return true;
}
void ControllerConfig_Cancel(controller_config_session *session)
{ if(session) session->active=false; }
