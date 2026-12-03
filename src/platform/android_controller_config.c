/* SPDX-License-Identifier: GPL-2.0-only */
#include "android_controller_config.h"
#ifdef __ANDROID__
#include "controller_config_bridge.h"
#include "controller_input.h"
#include "virtual_input.h"
#include <SDL3/SDL.h>
#include <jni.h>
#include <string.h>

enum { LAYOUT_VALUES=CONTROLLER_CONFIG_LAYOUT_VALUES, VALUE_COUNT=2*LAYOUT_VALUES+CONTROLLER_CONFIG_PAD_VALUES };
/* The UI callback only writes this mailbox. All engine settings are read and
   modified on the SDL thread, including cancellation and persistence. */
static SDL_Mutex *mailbox_lock;
static int generation;
static int pending_token;
static bool pending, pending_save, active, save_request;
static jint pending_values[VALUE_COUNT];
static controller_config_session session;
void AndroidControllerConfig_Init(void) { if(!mailbox_lock) mailbox_lock=SDL_CreateMutex(); }
void AndroidControllerConfig_Shutdown(void)
{
    /* Keep the mutex alive: a queued Java dismissal can arrive during SDL
       teardown, and will be discarded by the next generation. */
    ++generation;active=false;ControllerConfig_Cancel(&session);
}
void AndroidControllerConfig_Open(void)
{
    if(active || !mailbox_lock) return;
    JNIEnv *env=(JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity=(jobject)SDL_GetAndroidActivity();
    if(!env || !activity) return;
    jclass cls=(*env)->GetObjectClass(env,activity);
    jmethodID method=cls?(*env)->GetMethodID(env,cls,"showControllerLayout","(I[I[I)V"):NULL;
    jintArray values=(*env)->NewIntArray(env,VALUE_COUNT),defaults=(*env)->NewIntArray(env,VALUE_COUNT);
    if(method && values && defaults && !(*env)->ExceptionCheck(env)) {
        ControllerConfig_Begin(&session);
        ct_controller_profile def;CT_ControllerProfileDefaults(&def,"Defaults");
        jint packed[VALUE_COUNT];ControllerConfig_EncodeLayout(&session.gameplay,packed);
        ControllerConfig_EncodeLayout(&session.menu,packed+LAYOUT_VALUES);
        ControllerConfig_EncodePad(&session.gamepad,packed+2*LAYOUT_VALUES);
        (*env)->SetIntArrayRegion(env,values,0,VALUE_COUNT,packed);
        ControllerConfig_EncodeLayout(&def.gameplay,packed);
        ControllerConfig_EncodeLayout(&def.menu,packed+LAYOUT_VALUES);
        ControllerConfig_EncodePad(&def.gamepad,packed+2*LAYOUT_VALUES);
        (*env)->SetIntArrayRegion(env,defaults,0,VALUE_COUNT,packed);
        if(session.active && !(*env)->ExceptionCheck(env)) {
            active=true;++generation;VirtualInput_Clear();
            (*env)->CallVoidMethod(env,activity,method,(jint)generation,values,defaults);
            if((*env)->ExceptionCheck(env)) { active=false;ControllerConfig_Cancel(&session); }
        }
    }
    if((*env)->ExceptionCheck(env)) { SDL_Log("Android controller dialog could not be opened");(*env)->ExceptionClear(env); }
    if(values) (*env)->DeleteLocalRef(env,values);
    if(defaults) (*env)->DeleteLocalRef(env,defaults);
    if(cls) (*env)->DeleteLocalRef(env,cls);
    (*env)->DeleteLocalRef(env,activity);
}
JNIEXPORT void JNICALL Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeOnControllerLayout
    (JNIEnv *env,jclass unused,jint token,jintArray values)
{
    (void)unused;if(!mailbox_lock) return;
    jint copy[VALUE_COUNT];bool valid=values && (*env)->GetArrayLength(env,values)==VALUE_COUNT;
    if(valid) { (*env)->GetIntArrayRegion(env,values,0,VALUE_COUNT,copy);if((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env);valid=false; } }
    SDL_LockMutex(mailbox_lock);
    if(!pending || token>=pending_token) {
        pending_token=token;pending_save=valid;pending=true;
        if(valid) memcpy(pending_values,copy,sizeof(copy));
    }
    SDL_UnlockMutex(mailbox_lock);
}
void AndroidControllerConfig_Poll(void)
{
    if(!mailbox_lock) return;
    jint values[VALUE_COUNT];bool ready,save;int token;
    SDL_LockMutex(mailbox_lock);ready=pending;pending=false;token=pending_token;save=pending_save;
    if(ready && save) memcpy(values,pending_values,sizeof(values));
    SDL_UnlockMutex(mailbox_lock);
    if(!ready || !active || token!=generation) return;
    if(save && ControllerConfig_DecodeLayout(&session.gameplay,values,LAYOUT_VALUES) &&
       ControllerConfig_DecodeLayout(&session.menu,values+LAYOUT_VALUES,LAYOUT_VALUES) &&
       ControllerConfig_DecodePad(&session.gamepad,values+2*LAYOUT_VALUES,CONTROLLER_CONFIG_PAD_VALUES) && ControllerConfig_Commit(&session)) save_request=true;
    else {
        ControllerConfig_Cancel(&session);
        if(save) {
            JNIEnv *env=(JNIEnv *)SDL_GetAndroidJNIEnv();
            jobject activity=(jobject)SDL_GetAndroidActivity();
            if(env && activity) {
                jclass cls=(*env)->GetObjectClass(env,activity);
                jmethodID method=cls?(*env)->GetMethodID(env,cls,"showControllerLayoutError","()V"):NULL;
                if(method) (*env)->CallVoidMethod(env,activity,method);
                if((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
                if(cls) (*env)->DeleteLocalRef(env,cls);
                (*env)->DeleteLocalRef(env,activity);
            }
        }
    }
    active=false;VirtualInput_Clear();
}
bool AndroidControllerConfig_Active(void) { return active; }
bool AndroidControllerConfig_ConsumeSave(void) { bool result=save_request;save_request=false;return result; }
/* Java remapping polls this SDL-semantic capture instead of translating raw
   Android keycodes, so the dialog and runtime agree on every controller. */
JNIEXPORT void JNICALL Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeControllerCaptureStart
    (JNIEnv *env,jclass unused) { (void)env;(void)unused;Controller_CaptureStart(); }
JNIEXPORT jint JNICALL Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeControllerCaptureSource
    (JNIEnv *env,jclass unused) { (void)env;(void)unused;return (jint)Controller_CaptureSource(); }
JNIEXPORT void JNICALL Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeControllerCaptureStop
    (JNIEnv *env,jclass unused) { (void)env;(void)unused;Controller_CaptureStop(); }
#else
void AndroidControllerConfig_Init(void) {}
void AndroidControllerConfig_Shutdown(void) {}
void AndroidControllerConfig_Open(void) {}
void AndroidControllerConfig_Poll(void) {}
bool AndroidControllerConfig_Active(void) { return false; }
bool AndroidControllerConfig_ConsumeSave(void) { return false; }
#endif
