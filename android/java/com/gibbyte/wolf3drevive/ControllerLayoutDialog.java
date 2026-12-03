/* SPDX-License-Identifier: GPL-2.0-only
 * Adapted from RiftDeck LauncherActivity, with the author's permission. */
package com.gibbyte.wolf3drevive;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.view.ContextThemeWrapper;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

final class ControllerLayoutDialog {
    interface Result { void finish(int[] values); }
    private static SeekBar settingSlider(Context activity, LinearLayout panel, String label, int min, int max, int value) {
        TextView title = new TextView(activity); panel.addView(title);
        SeekBar slider = new SeekBar(activity); slider.setMax(max - min);
        slider.setProgress(Math.max(0, Math.min(max - min, value - min)));
        slider.setTag(title); title.setText(label + ": " + (slider.getProgress() + min) + "%");
        panel.addView(slider); return slider;
    }
    private static void updateSliderLabel(SeekBar slider, String label, int minimum) {
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar view,int value,boolean user) { ((TextView)view.getTag()).setText(label + ": " + (value + minimum) + "%"); }
            public void onStartTrackingTouch(SeekBar view) { }
            public void onStopTrackingTouch(SeekBar view) { }
        });
    }
    private static String connectedGamepad() {
        for (int id : android.view.InputDevice.getDeviceIds()) {
            android.view.InputDevice device = android.view.InputDevice.getDevice(id);
            if (device != null && (device.getSources() & android.view.InputDevice.SOURCE_JOYSTICK) == android.view.InputDevice.SOURCE_JOYSTICK)
                return device.getName();
        }
        return null;
    }
    private static int gamepadKey(int code) {
        switch(code) {
        case android.view.KeyEvent.KEYCODE_BUTTON_A:return 1;
        case android.view.KeyEvent.KEYCODE_BUTTON_B:return 2;
        case android.view.KeyEvent.KEYCODE_BUTTON_X:return 3;
        case android.view.KeyEvent.KEYCODE_BUTTON_Y:return 4;
        case android.view.KeyEvent.KEYCODE_BUTTON_SELECT:return 5;
        case android.view.KeyEvent.KEYCODE_BUTTON_MODE:return 6;
        case android.view.KeyEvent.KEYCODE_BUTTON_START:return 7;
        case android.view.KeyEvent.KEYCODE_BUTTON_THUMBL:return 8;
        case android.view.KeyEvent.KEYCODE_BUTTON_THUMBR:return 9;
        case android.view.KeyEvent.KEYCODE_BUTTON_L1:return 10;
        case android.view.KeyEvent.KEYCODE_BUTTON_R1:return 11;
        case android.view.KeyEvent.KEYCODE_DPAD_UP:return 12;
        case android.view.KeyEvent.KEYCODE_DPAD_DOWN:return 13;
        case android.view.KeyEvent.KEYCODE_DPAD_LEFT:return 14;
        case android.view.KeyEvent.KEYCODE_DPAD_RIGHT:return 15;
        case android.view.KeyEvent.KEYCODE_BUTTON_L2:return 27;
        case android.view.KeyEvent.KEYCODE_BUTTON_R2:return 28;
        default:return 0;
        }
    }
    private static void captureGamepad(Context theme,int[] working,int context,int action,Runnable refresh) {
        AlertDialog capture=new AlertDialog.Builder(theme).setTitle("Assign " + GamepadBindings.LABELS[context][action])
            .setMessage("Press a button, trigger, D-pad direction or stick click. SDL semantic mapping is used, so the same control is captured on every controller.")
            .setNegativeButton("Cancel",null).create();
        final boolean[] stopped={false};
        final android.os.Handler handler=new android.os.Handler(android.os.Looper.getMainLooper());
        final Runnable poll=new Runnable() {
            public void run() {
                if (stopped[0]) return;
                int source=Wolf3DActivity.nativeControllerCaptureSource();
                if (source>0) {
                    GamepadBindings.assign(working,context,action,source);
                    capture.dismiss(); refresh.run(); return;
                }
                handler.postDelayed(this,50);
            }
        };
        capture.setOnShowListener(ignored->{ Wolf3DActivity.nativeControllerCaptureStart(); handler.post(poll); });
        capture.setOnDismissListener(ignored->{ stopped[0]=true; handler.removeCallbacks(poll); Wolf3DActivity.nativeControllerCaptureStop(); });
        capture.show();
    }
    private static void showGamepadDiagnostic(Context theme) {
        TextView semantic=new TextView(theme);semantic.setPadding(24,16,24,0);
        semantic.setText("SDL semantic input: waiting");
        TextView output=new TextView(theme);output.setPadding(24,8,24,16);
        String name=connectedGamepad();output.setText(name==null?"No gamepad connected":"Android input: " + name + "\nPress buttons or move sticks. Game actions are not sent from this screen.");
        LinearLayout body=new LinearLayout(theme);body.setOrientation(LinearLayout.VERTICAL);
        body.addView(semantic);body.addView(output);
        ScrollView scroll=new ScrollView(theme);scroll.addView(body);
        AlertDialog dialog=new AlertDialog.Builder(theme).setTitle("Controller input test").setView(scroll).setPositiveButton("Close",null).create();
        dialog.setOnKeyListener((d,code,event)->{
            android.view.InputDevice device=event.getDevice();
            if(device==null || (device.getSources() & android.view.InputDevice.SOURCE_GAMEPAD)!=android.view.InputDevice.SOURCE_GAMEPAD) return false;
            output.setText("Android input: " + device.getName() + "\nVendor: " + device.getVendorId() + " Product: " + device.getProductId() + "\nButton: " + android.view.KeyEvent.keyCodeToString(code) + " / raw " + gamepadKey(code) + "\nState: " + (event.getAction()==android.view.KeyEvent.ACTION_DOWN?"down":"up"));return true;
        });
        final boolean[] stopped={false};
        final android.os.Handler handler=new android.os.Handler(android.os.Looper.getMainLooper());
        final Runnable poll=new Runnable() {
            public void run() {
                if (stopped[0]) return;
                int source=Wolf3DActivity.nativeControllerCaptureSource();
                if (source>0) semantic.setText("SDL semantic input: " + GamepadBindings.name(source) + " (#" + source + ")");
                handler.postDelayed(this,50);
            }
        };
        dialog.setOnShowListener(ignored->{ android.view.View root=dialog.getWindow().getDecorView();root.setFocusableInTouchMode(true);root.requestFocus();
            Wolf3DActivity.nativeControllerCaptureStart();handler.post(poll);
            root.setOnGenericMotionListener((v,event)->{
                android.view.InputDevice device=event.getDevice();
                if(device==null || (event.getSource() & android.view.InputDevice.SOURCE_JOYSTICK)!=android.view.InputDevice.SOURCE_JOYSTICK) return false;
                output.setText(String.format(java.util.Locale.ROOT,"Android input: %s\nVendor: %d Product: %d\nLeft: %.2f, %.2f\nRight: %.2f, %.2f\nTriggers: %.2f, %.2f\nD-pad: %.0f, %.0f",device.getName(),device.getVendorId(),device.getProductId(),event.getAxisValue(android.view.MotionEvent.AXIS_X),event.getAxisValue(android.view.MotionEvent.AXIS_Y),event.getAxisValue(android.view.MotionEvent.AXIS_Z),event.getAxisValue(android.view.MotionEvent.AXIS_RZ),Math.max(event.getAxisValue(android.view.MotionEvent.AXIS_LTRIGGER),event.getAxisValue(android.view.MotionEvent.AXIS_BRAKE)),Math.max(event.getAxisValue(android.view.MotionEvent.AXIS_RTRIGGER),event.getAxisValue(android.view.MotionEvent.AXIS_GAS)),event.getAxisValue(android.view.MotionEvent.AXIS_HAT_X),event.getAxisValue(android.view.MotionEvent.AXIS_HAT_Y)));return true;
            });
        });
        dialog.setOnDismissListener(ignored->{ stopped[0]=true;handler.removeCallbacks(poll);Wolf3DActivity.nativeControllerCaptureStop(); });
        dialog.show();
    }
    private static void showGamepad(Context theme, int[] staged, int[] defaults) {
        int[] working=staged.clone(); final int[] context={0}, selected={0};
        LinearLayout panel = new LinearLayout(theme); panel.setOrientation(LinearLayout.VERTICAL);
        TextView status = new TextView(theme); String name=connectedGamepad();
        status.setText(name == null ? "No gamepad connected. Turn it on and connect it in Android settings." : "Android device: " + name); panel.addView(status);
        Spinner mode=new Spinner(theme);mode.setAdapter(new ArrayAdapter<>(theme,android.R.layout.simple_spinner_dropdown_item,new String[]{"Gameplay", "Menu"}));panel.addView(mode);
        Spinner action=new Spinner(theme);panel.addView(action);TextView current=new TextView(theme);panel.addView(current);
        Runnable refresh=()->current.setText("Assigned: " + GamepadBindings.name(working[GamepadBindings.offset(context[0])+selected[0]]));
        mode.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> p,android.view.View v,int index,long id) { context[0]=index;selected[0]=0;action.setAdapter(new ArrayAdapter<>(theme,android.R.layout.simple_spinner_dropdown_item,GamepadBindings.LABELS[index]));refresh.run(); }
            public void onNothingSelected(android.widget.AdapterView<?> p) { }
        });
        action.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> p,android.view.View v,int index,long id) { selected[0]=index;refresh.run(); }
            public void onNothingSelected(android.widget.AdapterView<?> p) { }
        });
        Button diagnostic=new Button(theme);diagnostic.setText("Test controller input");diagnostic.setOnClickListener(v->showGamepadDiagnostic(theme));panel.addView(diagnostic);
        Button assign=new Button(theme);assign.setText("Press to bind");assign.setOnClickListener(v->captureGamepad(theme,working,context[0],selected[0],refresh));panel.addView(assign);
        Button clear=new Button(theme);clear.setText("Clear binding");clear.setOnClickListener(v->{GamepadBindings.assign(working,context[0],selected[0],0);refresh.run();});panel.addView(clear);
        Button reset=new Button(theme);reset.setText("Reset selected binding");reset.setOnClickListener(v->{GamepadBindings.assign(working,context[0],selected[0],defaults[GamepadBindings.offset(context[0])+selected[0]]);refresh.run();});panel.addView(reset);
        Button resetContext=new Button(theme);resetContext.setText("Reset current controls");resetContext.setOnClickListener(v->{GamepadBindings.resetContext(working,defaults,context[0]);refresh.run();});panel.addView(resetContext);
        SeekBar deadzone=settingSlider(theme,panel,"Move/strafe dead zone",0,85,working[0]);
        SeekBar rightDeadzone=settingSlider(theme,panel,"Turn stick dead zone",0,85,working[5]);
        SeekBar moveSensitivity=settingSlider(theme,panel,"Movement sensitivity",25,300,working[6]);
        SeekBar sensitivity=settingSlider(theme,panel,"Turning sensitivity",25,300,working[1]);
        SeekBar triggerPress=settingSlider(theme,panel,"Trigger activation threshold",5,95,working[8]);
        SeekBar triggerRelease=settingSlider(theme,panel,"Trigger release threshold",0,95,working[9]);
        updateSliderLabel(rightDeadzone,"Turn stick dead zone",0);updateSliderLabel(moveSensitivity,"Movement sensitivity",25);
        updateSliderLabel(triggerPress,"Trigger activation threshold",5);updateSliderLabel(triggerRelease,"Trigger release threshold",0);
        updateSliderLabel(deadzone,"Move/strafe dead zone",0);updateSliderLabel(sensitivity,"Turning sensitivity",25);
        CheckBox invert=new CheckBox(theme);invert.setText("Invert turning");invert.setChecked(working[2]!=0);panel.addView(invert);
        final boolean[] padSwap={working[7]!=0};
        Button swap=new Button(theme);
        Runnable refreshSwap=()->swap.setText(padSwap[0]
            ? "Sticks: left turns / right strafes (tap to swap)"
            : "Sticks: left strafes / right turns (tap to swap)");
        swap.setOnClickListener(v->{padSwap[0]=!padSwap[0];refreshSwap.run();});
        refreshSwap.run();panel.addView(swap);
        CheckBox hide=new CheckBox(theme);hide.setText("Automatically hide touch controls when a gamepad is connected");hide.setChecked(working[3]!=0);panel.addView(hide);
        CheckBox keep=new CheckBox(theme);keep.setText("Keep touch controls visible with a gamepad");keep.setChecked(working[4]!=0);panel.addView(keep);
        TextView note=new TextView(theme);note.setText("Save the main controller dialog to apply these settings.");panel.addView(note);
        ScrollView scroll=new ScrollView(theme);scroll.addView(panel);
        new AlertDialog.Builder(theme).setTitle("Physical controller").setView(scroll)
            .setPositiveButton("Done",(d,w)->{working[0]=deadzone.getProgress();working[1]=sensitivity.getProgress()+25;working[2]=invert.isChecked()?1:0;working[3]=hide.isChecked()?1:0;working[4]=keep.isChecked()?1:0;working[5]=rightDeadzone.getProgress();working[6]=moveSensitivity.getProgress()+25;working[7]=padSwap[0]?1:0;working[8]=triggerPress.getProgress()+5;working[9]=Math.min(triggerRelease.getProgress(),working[8]-1);System.arraycopy(working,0,staged,0,working.length);})
            .setNeutralButton("Restore defaults",(d,w)->System.arraycopy(defaults,0,staged,0,staged.length))
            .setNegativeButton("Cancel",null).show();
    }
    static void show(Activity activity, int[] values, int[] defaults, Result result) {
        Context theme = new ContextThemeWrapper(activity, android.R.style.Theme_Material_NoActionBar);
        int n = 7 + TouchLayout.NAMES.length * 5;
        if (values.length != n * 2 + GamepadBindings.COUNT || defaults.length != n * 2 + GamepadBindings.COUNT) { result.finish(null); return; }
        TouchLayout[] layouts = { new TouchLayout(java.util.Arrays.copyOfRange(values, 0, n), java.util.Arrays.copyOfRange(defaults, 0, n)),
            new TouchLayout(java.util.Arrays.copyOfRange(values, n, n * 2), java.util.Arrays.copyOfRange(defaults, n, n * 2)) };
        final int[] context = {0};
        TouchLayoutView preview = new TouchLayoutView(theme, layouts[0]);
        LinearLayout panel = new LinearLayout(theme); panel.setOrientation(LinearLayout.VERTICAL);
        Spinner selector = new Spinner(theme);
        selector.setAdapter(new ArrayAdapter<>(theme, android.R.layout.simple_spinner_dropdown_item, new String[]{"Gameplay Controls", "Menu Controls"}));
        panel.addView(selector);
        int[] gamepad=java.util.Arrays.copyOfRange(values,n*2,n*2+GamepadBindings.COUNT);
        int[] gamepadDefaults=java.util.Arrays.copyOfRange(defaults,n*2,n*2+GamepadBindings.COUNT);
        Button gamepadButton=new Button(theme);gamepadButton.setText("Physical gamepad settings");
        gamepadButton.setOnClickListener(v->showGamepad(theme,gamepad,gamepadDefaults));panel.addView(gamepadButton);
        final String[] gameplayLabels = TouchLayout.LABELS.clone();
        final Runnable[] refreshLabels = {null};
        Spinner scheme = new Spinner(theme); scheme.setAdapter(new ArrayAdapter<>(theme,android.R.layout.simple_spinner_dropdown_item,new String[]{"Dual analogue: move/turn left, strafe right", "Swipe / classic"}));
        scheme.setSelection(layouts[0].aimScheme); panel.addView(scheme);
        final boolean[] touchSwap = { layouts[0].swapSticks };
        Button swap = new Button(theme);
        Runnable refreshSwap = () -> {
            boolean swapped=touchSwap[0];
            swap.setText(swapped
                ? "Touch sticks: left strafes / right moves+turns (tap to swap)"
                : "Touch sticks: left moves+turns / right strafes (tap to swap)");
            gameplayLabels[0]=swapped?"STRAFE":"MOVE / TURN";
            gameplayLabels[5]=swapped?"MOVE / TURN":"STRAFE";
            layouts[0].swapSticks=swapped; layouts[1].swapSticks=swapped;
            if (refreshLabels[0]!=null) refreshLabels[0].run();
            preview.invalidate();
        };
        swap.setOnClickListener(v -> { touchSwap[0] = !touchSwap[0]; refreshSwap.run(); });
        panel.addView(swap);
        SeekBar strafeDeadzone = settingSlider(theme, panel, "Strafe stick dead zone", 0, 85, layouts[0].strafeDeadzone);
        SeekBar strafeSensitivity = settingSlider(theme, panel, "Strafe stick sensitivity", 1, 300, layouts[0].strafeSensitivity);
        updateSliderLabel(strafeDeadzone, "Strafe stick dead zone", 0);
        updateSliderLabel(strafeSensitivity, "Strafe stick sensitivity", 1);
        scheme.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> parent, android.view.View view, int index, long id) {
                layouts[0].aimScheme=index; layouts[1].aimScheme=index;
                preview.invalidate();
                preview.post(() -> { if (!preview.validLayout()) Toast.makeText(theme, "Controls overlap in this scheme; adjust before saving.", Toast.LENGTH_SHORT).show(); });
            }
            public void onNothingSelected(android.widget.AdapterView<?> parent) { }
        });
        refreshSwap.run();
        panel.addView(preview);
        TextView selected = new TextView(theme); selected.setText("Tap a control to adjust it"); panel.addView(selected);
        SeekBar global = settingSlider(theme, panel, "Global opacity", 10, 100, layouts[context[0]].globalOpacity);
        SeekBar scale = settingSlider(theme, panel, "Selected size", 50, 160, 100);
        SeekBar opacity = settingSlider(theme, panel, "Selected opacity", 5, 100, 100);
        CheckBox enabled = new CheckBox(theme); enabled.setText("Selected control enabled");
        enabled.setEnabled(false); panel.addView(enabled);
        TextView catalogueLabel = new TextView(theme); catalogueLabel.setText("Control catalogue"); panel.addView(catalogueLabel);
        Spinner catalogue = new Spinner(theme);
        catalogue.setAdapter(new ArrayAdapter<>(theme, android.R.layout.simple_spinner_dropdown_item, gameplayLabels));
        panel.addView(catalogue);
        preview.setPreviewOpacity(global.getProgress() + 10);
        preview.setPreviewSize(layouts[context[0]].globalSize);
        refreshLabels[0] = () -> {
            if (context[0] == 0) {
                int sel = catalogue.getSelectedItemPosition();
                catalogue.setAdapter(new ArrayAdapter<>(theme, android.R.layout.simple_spinner_dropdown_item, gameplayLabels));
                if (sel >= 0 && sel < gameplayLabels.length) catalogue.setSelection(sel);
                int ps = preview.selected();
                if (ps >= 0 && ps < gameplayLabels.length) selected.setText(gameplayLabels[ps]);
            }
        };
        selector.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> parent, android.view.View view, int index, long id) {
                layouts[context[0]].globalOpacity = global.getProgress() + 10;
                context[0] = index; preview.setLayout(layouts[index], index == 1);
                preview.setPreviewSize(layouts[index].globalSize); global.setProgress(layouts[index].globalOpacity - 10);
                preview.setPreviewOpacity(layouts[index].globalOpacity);
                catalogue.setAdapter(new ArrayAdapter<>(theme, android.R.layout.simple_spinner_dropdown_item, index == 0 ? gameplayLabels : new String[]{"D-PAD", "CONFIRM", "BACK"}));
                selected.setText("Tap a control to adjust it"); enabled.setEnabled(false);
            }
            public void onNothingSelected(android.widget.AdapterView<?> parent) { }
        });
        preview.setSelectionListener(index -> { String[] labels = context[0] == 0 ? gameplayLabels : new String[]{"D-PAD", "CONFIRM", "BACK"}; selected.setText(labels[index]); scale.setProgress(layouts[context[0]].scale[index] - 50); opacity.setProgress(layouts[context[0]].opacity[index] - 5); enabled.setEnabled(true); enabled.setChecked(layouts[context[0]].enabled[index]); if (catalogue.getSelectedItemPosition() != index) catalogue.setSelection(index); });
        catalogue.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> parent, android.view.View view, int index, long id) { if (preview.selected() != index) preview.select(index); }
            public void onNothingSelected(android.widget.AdapterView<?> parent) { }
        });
        enabled.setOnClickListener(v -> { int i = preview.selected(); if (i >= 0) { layouts[context[0]].enabled[i] = enabled.isChecked(); preview.invalidate(); } });
        scale.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Selected size: " + (p + 50) + "%"); if (user && preview.selected() >= 0) { layouts[context[0]].scale[preview.selected()] = p + 50; preview.invalidate(); } }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        opacity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Selected opacity: " + (p + 5) + "%"); if (user && preview.selected() >= 0) { layouts[context[0]].opacity[preview.selected()] = p + 5; preview.invalidate(); } }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        global.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Global opacity: " + (p + 10) + "%"); preview.setPreviewOpacity(p + 10); }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        Button resetSelected = new Button(theme); resetSelected.setText("Reset selected control");
        resetSelected.setOnClickListener(v -> { int i = preview.selected(); if (i >= 0) { layouts[context[0]].reset(i); enabled.setChecked(layouts[context[0]].enabled[i]); scale.setProgress(layouts[context[0]].scale[i]-50); opacity.setProgress(layouts[context[0]].opacity[i]-5); preview.invalidate(); } }); panel.addView(resetSelected);
        Button resetAll = new Button(theme); resetAll.setText("Reset all controls");
        resetAll.setOnClickListener(v -> { layouts[context[0]].resetAll(); global.setProgress(defaults[context[0]*n]-10); int i=preview.selected(); if(i>=0) { scale.setProgress(layouts[context[0]].scale[i]-50); opacity.setProgress(layouts[context[0]].opacity[i]-5); enabled.setChecked(layouts[context[0]].enabled[i]); } preview.invalidate(); }); panel.addView(resetAll);
        ScrollView scroll = new ScrollView(theme); scroll.addView(panel);
        final boolean[] delivered = {false};
        AlertDialog dialog = new AlertDialog.Builder(theme).setTitle("Drag controls to reposition")
            .setView(scroll).setPositiveButton("Save", null).setNegativeButton("Cancel", null).create();
        dialog.setOnDismissListener(d -> { if (!delivered[0]) result.finish(null); });
        dialog.setOnShowListener(d -> dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            layouts[context[0]].globalOpacity = global.getProgress() + 10;
            layouts[0].aimScheme = scheme.getSelectedItemPosition();
            layouts[0].swapSticks = touchSwap[0];
            layouts[0].strafeDeadzone = strafeDeadzone.getProgress();
            layouts[0].strafeSensitivity = strafeSensitivity.getProgress() + 1;
            boolean valid = preview.validLayout();
            int other = 1 - context[0]; preview.setLayout(layouts[other], other == 1);
            preview.setPreviewSize(layouts[other].globalSize); valid = valid && preview.validLayout();
            preview.setLayout(layouts[context[0]], context[0] == 1); preview.setPreviewSize(layouts[context[0]].globalSize);
            if (!valid) { Toast.makeText(activity, "Controls are too close together", Toast.LENGTH_SHORT).show(); return; }
            int[] packed = new int[n * 2 + GamepadBindings.COUNT]; System.arraycopy(layouts[0].values(), 0, packed, 0, n); System.arraycopy(layouts[1].values(), 0, packed, n, n); System.arraycopy(gamepad,0,packed,n*2,GamepadBindings.COUNT);
            delivered[0] = true; result.finish(packed); dialog.dismiss();
        }));
        dialog.show();
    }
}
