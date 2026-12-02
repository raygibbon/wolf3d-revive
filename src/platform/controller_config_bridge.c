/* SPDX-License-Identifier: GPL-2.0-only */
#include "controller_config_bridge.h"
#include <string.h>

void ControllerConfig_EncodeLayout(const touch_config *c,int *out)
{
    if(!c || !out) return;
    out[0]=(int)c->opacity;out[1]=(int)c->size;out[2]=(int)c->scale;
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
    touch_config candidate=*c;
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
       c->aim_sensitivity>300 || c->aim_start>90 || c->aim_side>1 || c->run_mode>2) return false;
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
