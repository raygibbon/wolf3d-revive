/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_CONTROLS_H
#define WL_CONTROLS_H
#include <stdbool.h>
/* USB physical-key identifiers, matching SDL3 scancodes without an SDL
   dependency in the simulation. Zero is unbound. Menu keys stay in ID_IN. */
#define CT_KEYS 512U
typedef enum { CT_CLASSIC,CT_MODERN } ct_preset;
typedef enum { CT_FORWARD,CT_BACK,CT_LEFT,CT_RIGHT,CT_STRAFE_LEFT,CT_STRAFE_RIGHT,
    CT_RUN,CT_ALT,CT_FIRE,CT_USE,CT_WEAPON1,CT_WEAPON2,CT_WEAPON3,CT_WEAPON4,CT_MENU,CT_ACTIONS } ct_action;
/* Minimal virtual input state shared by touch and gamepad devices. It feeds
   the same actions as physical keys; gameplay logic never learns the source. */
#define CT_VFIRE 1u
#define CT_VUSE 2u
#define CT_VRUN 4u
/* Digital gamepad directions remain explicit so an analogue axis is never
   mistaken for a full-speed digital press by the original movement code. */
#define CT_VFORWARD 8u
#define CT_VBACK 16u
#define CT_VSTRAFE_LEFT 32u
#define CT_VSTRAFE_RIGHT 64u
#define CT_VDEADZONE 0.35f
/* Touch presentation preferences are engine-independent settings, so the
   original controls menu can edit them without depending on an SDL module.
   Layout coordinates are thousandths of the Android safe area; storing them
   as integers keeps the existing bounded TOML parser authoritative. */
typedef enum { TOUCH_VISIBILITY_AUTOMATIC=0, TOUCH_VISIBILITY_ALWAYS=1, TOUCH_VISIBILITY_HIDDEN=2 } touch_visibility;
/* Touchscreen interpretation only. It is independent of the desktop keyboard
   preset and physical gamepad mappings. */
typedef enum { TOUCH_STYLE_CLASSIC=0, TOUCH_STYLE_MODERN=1 } touch_style;
enum { TOUCH_LAYOUT_MOVE,TOUCH_LAYOUT_FIRE,TOUCH_LAYOUT_USE,
       TOUCH_LAYOUT_WEAPON,TOUCH_LAYOUT_MENU,TOUCH_LAYOUT_CAMERA,
       /* The second dual-stick control is a strafe stick. The legacy name is
          retained as an alias so existing callers and saved profiles migrate. */
       TOUCH_LAYOUT_STRAFE=TOUCH_LAYOUT_CAMERA,TOUCH_LAYOUT_COUNT };
typedef struct { unsigned x,y,scale,opacity; bool enabled; } touch_control_layout;
typedef struct {
    unsigned visibility,style,opacity,size,deadzone,sensitivity;
    bool invert;
    unsigned scale; /* overall control scale, percent */
    unsigned move_sensitivity,turn_sensitivity,aim_sensitivity;
    unsigned strafe_deadzone,strafe_sensitivity; /* independent strafe stick */
    unsigned aim_start; /* 0..100, percent from left; swipe aim region begins here */
    unsigned aim_side;  /* 0 right, 1 left */
    unsigned run_mode;  /* 0 auto, 1 always run, 2 always walk */
    bool floating;
    unsigned aim_scheme; /* 0 dual stick, 1 legacy */
    bool swap_sticks;    /* dual stick: exchange move/turn and strafe roles */
    touch_control_layout control[TOUCH_LAYOUT_COUNT];
} touch_config;
void TouchConfig_Defaults(touch_config *config);
void TouchConfig_Get(touch_config *config);
bool TouchConfig_Set(const touch_config *config);
void TouchConfig_ResetLayout(touch_config *config);
const char *TouchConfig_StyleName(unsigned style);
unsigned TouchConfig_CycleStyle(unsigned style,int direction);
/* The SDL presentation layer owns safe-area geometry but settings live in the
   engine. Connect a pure validator so menu/config changes use the same rules. */
void TouchConfig_ConnectLayoutValidator(bool (*validator)(const touch_config *));
void TouchConfig_ConnectMenuLayoutValidator(bool (*validator)(const touch_config *));
bool TouchConfig_LayoutValid(const touch_config *config);
bool TouchConfig_LayoutValidMenu(const touch_config *config);
/* The original controls menu owns the edit page; the SDL presentation layer
   owns the actual drag state. This narrow bridge keeps the engine SDL-free. */
typedef struct {
    void (*set_editing)(bool);
    bool (*editing)(void);
    int (*selection)(void);
    void (*select)(int);
    void (*size)(int);
    void (*nudge)(int,int);
    void (*mirror)(void);
    void (*reset)(void);
    void (*apply)(void);
    void (*cancel)(void);
} touch_editor_ops;
void TouchEditor_Connect(const touch_editor_ops *ops);
bool TouchEditor_Available(void);
/* Native-resolution controller setup panel. The SDL presentation layer owns
   the window-sized drawing and pointer input; the engine menu only opens it.
   This keeps the classic 320x200/640x400 canvases untouched. */
typedef struct {
    bool (*available)(void);
    void (*open)(void);
} controller_setup_ops;
void ControllerSetup_Connect(const controller_setup_ops *ops);
bool ControllerSetup_Available(void);
void ControllerSetup_Open(void);
void TouchEditor_Enter(void);
bool TouchEditor_Active(void);
int TouchEditor_Selection(void);
void TouchEditor_Select(int index);
void TouchEditor_Size(int direction);
void TouchEditor_Nudge(int dx,int dy);
void TouchEditor_Mirror(void);
void TouchEditor_Reset(void);
void TouchEditor_Save(void);
void TouchEditor_Cancel(void);
const char *TouchConfig_VisibilityName(unsigned visibility);
unsigned TouchConfig_CycleVisibility(unsigned visibility,int direction);
typedef struct {
    float move_x,move_y; /* forward is +move_y, strafe right is +move_x */
    float deadzone;
    int turn;            /* relative swipe/gamepad counts, drained once */
    float turn_rate;     /* held analogue turn, -2..2 normal digital rate */
    unsigned buttons;    /* CT_V* bitmask */
} ct_virtual_state;
/* Normalised analogue translation after dead-zone and diagonal clamping.
   Source ownership stays inside the input layer: one dominant source wins so
   two axes can never add up to more than the original maximum speed. */
typedef struct { float forward,strafe; bool run; } ct_virtual_move;
/* Source 0 is touch, source 1 is gamepad; each owns independent state. */
void CT_VirtualSet(unsigned source,const ct_virtual_state *state);
void CT_VirtualClear(unsigned source);
/* Drops pending virtual make edges without clearing physical menu keys. Used
   when an edit/lifecycle transition must abandon device input mid-frame. */
void CT_VirtualClearEdges(void);
void CT_VirtualMove(ct_virtual_move *move);
/* Converts the held analogue turn rate to engine turn counts once per
   simulation tic, carrying the fractional remainder between tics. It is kept
   separate from CT_MouseTurn()'s relative accumulator. */
int CT_VirtualTurnCounts(unsigned maximum);
void CT_VirtualAction(ct_action action); /* one-shot weapon/menu edge */
/* One-shot owned-weapon cycling request: -1 previous, +1 next. */
void CT_VirtualWeaponCycle(int direction);
int CT_ConsumeWeaponCycle(void);
typedef struct {
    unsigned binding[CT_ACTIONS][2];
    bool mouse,invert;
    unsigned sensitivity;
} ct_profile;
/* Physical gamepad interpretation. Independent of the keyboard preset and of
   the touchscreen style, so a controller can be tuned without changing the
   desktop mouse/keyboard feel. */
/* Normalised gamepad source: 0 unbound, 1..26 SDL semantic button + 1,
   27 left trigger, 28 right trigger. Separate arrays prevent context leaks. */
enum { CT_PAD_FORWARD,CT_PAD_BACKWARD,CT_PAD_STRAFE_LEFT,CT_PAD_STRAFE_RIGHT,
       CT_PAD_FIRE,CT_PAD_USE,CT_PAD_RUN,CT_PAD_WEAPON_PREV,CT_PAD_WEAPON_NEXT,
       CT_PAD_OPEN_MENU,CT_PAD_GAME_ACTIONS };
enum { CT_PAD_MENU_UP,CT_PAD_MENU_DOWN,CT_PAD_MENU_LEFT,CT_PAD_MENU_RIGHT,
       CT_PAD_MENU_CONFIRM,CT_PAD_MENU_BACK,CT_PAD_MENU_PAUSE,CT_PAD_MENU_ACTIONS };
enum { CT_PAD_SOURCE_LEFT_TRIGGER=27,CT_PAD_SOURCE_RIGHT_TRIGGER=28,CT_PAD_SOURCE_MAX=28 };
typedef struct {
    unsigned deadzone;    /* percent, 0..85 */
    unsigned sensitivity; /* percent, 25..300 */
    bool invert;
    bool auto_hide;       /* automatic mode hides touch controls when a pad is connected */
    bool manual_override; /* keep the touch overlay even with a pad connected */
    unsigned game_binding[CT_PAD_GAME_ACTIONS],menu_binding[CT_PAD_MENU_ACTIONS];
    unsigned right_deadzone,move_sensitivity,trigger_press,trigger_release;
    bool swap_sticks;     /* exchange strafe/turn axes; left stick still moves */
} ct_gamepad_config;
/* Connection status is supplied by the platform adapter, not a user setting. */
void CT_GamepadSetConnected(bool connected);
bool CT_GamepadConnected(void);
void CT_GamepadDefaults(ct_gamepad_config *config);
void CT_GamepadGet(ct_gamepad_config *config);
bool CT_GamepadSet(const ct_gamepad_config *config);
/* Menu touch layouts are stored separately from gameplay layouts. */
void TouchConfig_GetMenu(touch_config *config);
bool TouchConfig_SetMenu(const touch_config *config);
/* One named controller profile bundles the three independently tunable
   surfaces. Profiles are versioned through the configuration schema and use
   normalised safe-area coordinates, so they move between resolutions. */
#define CT_CONTROLLER_PROFILES_MAX 8
#define CT_CONTROLLER_PROFILE_NAME 24
typedef struct {
    char name[CT_CONTROLLER_PROFILE_NAME];
    touch_config gameplay;
    touch_config menu;
    ct_gamepad_config gamepad;
} ct_controller_profile;
void CT_ControllerProfileDefaults(ct_controller_profile *profile,const char *name);
unsigned CT_ControllerProfileCount(void);
const ct_controller_profile *CT_ControllerProfileGet(unsigned index);
int CT_ControllerProfileActive(void);
/* Capture the live settings into the active profile, or load a profile into
   the live settings. Applying clears transient input to prevent ghost actions. */
void CT_ControllerProfileCapture(void);
bool CT_ControllerProfileApply(unsigned index);
bool CT_ControllerProfileAdd(const char *name);
bool CT_ControllerProfileDuplicate(unsigned index);
bool CT_ControllerProfileDelete(unsigned index);
bool CT_ControllerProfileRename(unsigned index,const char *name);
void CT_ControllerProfileReset(unsigned index);
/* Replace the in-memory profile table during configuration loading. */
void CT_ControllerProfileLoad(const ct_controller_profile *profiles,unsigned count,int active);
/* Copy all profiles out for serialisation. Returns the number written. */
unsigned CT_ControllerProfileExport(ct_controller_profile *profiles,unsigned capacity,int *active);
void CT_DefaultProfile(ct_preset preset,ct_profile *profile);
void CT_GetProfile(ct_preset preset,ct_profile *profile);
bool CT_SetProfile(ct_preset preset,const ct_profile *profile);
bool CT_ValidProfile(const ct_profile *profile);
void CT_SelectPreset(ct_preset preset); /* Retains each preset's custom profile. */
void CT_Reset(ct_preset preset); /* Explicit reset to defaults for this preset. */
void CT_SetGameplay(bool active);
bool CT_Gameplay(void);
ct_preset CT_Preset(void);
void CT_Key(unsigned key,bool down);
void CT_LegacyKey(unsigned scan,bool down);
void CT_MouseButton(unsigned button,bool down);
void CT_MouseMotion(double x);
void CT_Clear(void);
void CT_ClearMouseButtons(void);
void CT_EndTic(void);
bool CT_Down(ct_action action);
bool CT_Pressed(ct_action action);
int CT_MouseTurn(void);
unsigned CT_Binding(ct_action action,unsigned alternative);
/* Reject duplicate assignments atomically. action/slot/zero are validated. */
bool CT_Bind(ct_action action,unsigned alternative,unsigned key);
const char *CT_ActionName(ct_action action);
bool CT_MouseEnabled(void);
void CT_SetMouse(bool enabled);
unsigned CT_Sensitivity(void);
void CT_SetSensitivity(unsigned sensitivity);
bool CT_Invert(void);
void CT_SetInvert(bool invert);
/* Binding capture consumes physical keys without changing menu navigation. */
unsigned CT_NextKey(void);
#endif
