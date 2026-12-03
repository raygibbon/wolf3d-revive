/* SPDX-License-Identifier: GPL-2.0-only
 * Adapted from RiftDeck, reused with the author's GPL-2.0-compatible permission. */
package com.gibbyte.wolf3drevive;

/** Staged normalized control centers; the C settings remain authoritative. */
final class TouchLayout {
    static final String[] NAMES = {"move", "fire", "use", "weapon", "menu", "strafe"};
    static final String[] LABELS = {"MOVE / TURN", "FIRE", "USE", "WEAPON", "MENU", "STRAFE"};
    static final int META = 3 + NAMES.length * 5;
    final int[] x = new int[NAMES.length], y = new int[NAMES.length], scale = new int[NAMES.length], opacity = new int[NAMES.length];
    final boolean[] enabled = new boolean[NAMES.length];
    private final int[] defaults;
    int globalOpacity, globalSize, globalScale, aimScheme, strafeDeadzone, strafeSensitivity;
    boolean swapSticks;
    TouchLayout(int[] values, int[] defaults) {
        this.defaults = defaults.clone();
        globalOpacity = values[0]; globalSize = values[1]; globalScale = values[2]; aimScheme=values[META];
        strafeDeadzone=values[META+1]; strafeSensitivity=values[META+2]; swapSticks=values[META+3]!=0;
        for (int i = 0; i < NAMES.length; i++) read(values, i);
    }
    private void read(int[] values, int i) {
        int j = 3 + i * 5; x[i] = values[j]; y[i] = values[j+1];
        scale[i] = values[j+2]; opacity[i] = values[j+3]; enabled[i] = values[j+4] != 0;
    }
    void reset(int i) { read(defaults, i); }
    void resetAll() { for (int i = 0; i < NAMES.length; i++) reset(i); }
    static int clamp(int value) { return Math.max(0, Math.min(1000, value)); }
    boolean canPlace(int selected, int newX, int newY) { return canPlace(selected, newX, newY, NAMES.length); }
    boolean active(int index, boolean menu) {
        if (index < 0 || index >= NAMES.length || !enabled[index]) return false;
        if (menu && index > 2) return false;
        return !(aimScheme == 1 && index == 5);
    }
    boolean canPlace(int selected, int newX, int newY, int count) {
        for (int i = 0; i < count; i++) if (i != selected && active(i, count == 3)) {
            long dx = (long)clamp(newX) - x[i], dy = (long)clamp(newY) - y[i];
            if (dx * dx + dy * dy < 2500) return false;
        }
        return true;
    }
    int[] values() {
        int[] values = new int[7 + NAMES.length * 5];
        values[0] = globalOpacity; values[1] = globalSize; values[2] = globalScale; values[META]=aimScheme;
        values[META+1]=strafeDeadzone; values[META+2]=strafeSensitivity; values[META+3]=swapSticks ? 1 : 0;
        for (int i = 0; i < NAMES.length; i++) {
            int j = 3 + i * 5; values[j] = x[i]; values[j+1] = y[i];
            values[j+2] = scale[i]; values[j+3] = opacity[i]; values[j+4] = enabled[i] ? 1 : 0;
        }
        return values;
    }
}
