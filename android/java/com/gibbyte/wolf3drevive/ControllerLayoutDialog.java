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
    static void show(Activity activity, int[] values, int[] defaults, Result result) {
        Context theme = new ContextThemeWrapper(activity, android.R.style.Theme_Material_NoActionBar);
        TouchLayout layout = new TouchLayout(values, defaults);
        TouchLayoutView preview = new TouchLayoutView(theme, layout);
        LinearLayout panel = new LinearLayout(theme); panel.setOrientation(LinearLayout.VERTICAL);
        panel.addView(preview);
        TextView selected = new TextView(theme); selected.setText("Tap a control to adjust it"); panel.addView(selected);
        SeekBar global = settingSlider(theme, panel, "Global opacity", 10, 100, layout.globalOpacity);
        SeekBar scale = settingSlider(theme, panel, "Selected size", 50, 160, 100);
        SeekBar opacity = settingSlider(theme, panel, "Selected opacity", 5, 100, 100);
        CheckBox enabled = new CheckBox(theme); enabled.setText("Selected control enabled");
        enabled.setEnabled(false); panel.addView(enabled);
        TextView catalogueLabel = new TextView(theme); catalogueLabel.setText("Control catalogue"); panel.addView(catalogueLabel);
        Spinner catalogue = new Spinner(theme);
        catalogue.setAdapter(new ArrayAdapter<>(theme, android.R.layout.simple_spinner_dropdown_item, TouchLayout.LABELS));
        panel.addView(catalogue);
        preview.setPreviewOpacity(global.getProgress() + 10);
        preview.setPreviewSize(layout.globalSize);
        preview.setSelectionListener(index -> { selected.setText(TouchLayout.LABELS[index]); scale.setProgress(layout.scale[index] - 50); opacity.setProgress(layout.opacity[index] - 5); enabled.setEnabled(true); enabled.setChecked(layout.enabled[index]); if (catalogue.getSelectedItemPosition() != index) catalogue.setSelection(index); });
        catalogue.setOnItemSelectedListener(new android.widget.AdapterView.OnItemSelectedListener() {
            public void onItemSelected(android.widget.AdapterView<?> parent, android.view.View view, int index, long id) { if (preview.selected() != index) preview.select(index); }
            public void onNothingSelected(android.widget.AdapterView<?> parent) { }
        });
        enabled.setOnClickListener(v -> { int i = preview.selected(); if (i >= 0) { layout.enabled[i] = enabled.isChecked(); preview.invalidate(); } });
        scale.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Selected size: " + (p + 50) + "%"); if (user && preview.selected() >= 0) { layout.scale[preview.selected()] = p + 50; preview.invalidate(); } }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        opacity.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Selected opacity: " + (p + 5) + "%"); if (user && preview.selected() >= 0) { layout.opacity[preview.selected()] = p + 5; preview.invalidate(); } }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        global.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar b, int p, boolean user) { ((TextView)b.getTag()).setText("Global opacity: " + (p + 10) + "%"); preview.setPreviewOpacity(p + 10); }
            public void onStartTrackingTouch(SeekBar b) { } public void onStopTrackingTouch(SeekBar b) { }
        });
        Button resetSelected = new Button(theme); resetSelected.setText("Reset selected control");
        resetSelected.setOnClickListener(v -> { int i = preview.selected(); if (i >= 0) { layout.reset(i); enabled.setChecked(layout.enabled[i]); scale.setProgress(layout.scale[i]-50); opacity.setProgress(layout.opacity[i]-5); preview.invalidate(); } }); panel.addView(resetSelected);
        Button resetAll = new Button(theme); resetAll.setText("Reset all controls");
        resetAll.setOnClickListener(v -> { layout.resetAll(); global.setProgress(defaults[0]-10); int i=preview.selected(); if(i>=0) { scale.setProgress(layout.scale[i]-50); opacity.setProgress(layout.opacity[i]-5); enabled.setChecked(layout.enabled[i]); } preview.invalidate(); }); panel.addView(resetAll);
        ScrollView scroll = new ScrollView(theme); scroll.addView(panel);
        final boolean[] delivered = {false};
        AlertDialog dialog = new AlertDialog.Builder(theme).setTitle("Drag controls to reposition")
            .setView(scroll).setPositiveButton("Save", null).setNegativeButton("Cancel", null).create();
        dialog.setOnDismissListener(d -> { if (!delivered[0]) result.finish(null); });
        dialog.setOnShowListener(d -> dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> {
            layout.globalOpacity = global.getProgress() + 10;
            if (!preview.validLayout()) { Toast.makeText(activity, "Controls are too close together", Toast.LENGTH_SHORT).show(); return; }
            delivered[0] = true; result.finish(layout.values()); dialog.dismiss();
        }));
        dialog.show();
    }
}
