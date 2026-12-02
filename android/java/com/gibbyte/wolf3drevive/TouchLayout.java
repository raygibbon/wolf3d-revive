/* SPDX-License-Identifier: GPL-2.0-only
 * Adapted from RiftDeck, reused with the author's GPL-2.0-compatible permission. */
package com.gibbyte.wolf3drevive;

/** Staged normalized control centers; the C settings remain authoritative. */
final class TouchLayout {
    static final String[] NAMES = {"move", "fire", "use", "weapon", "menu"};
    static final String[] LABELS = {"MOVE", "FIRE", "USE", "WEAPON", "MENU"};
    final int[] x = new int[5], y = new int[5], scale = new int[5], opacity = new int[5];
    final boolean[] enabled = new boolean[5];
    private final int[] defaults;
    int globalOpacity, globalSize, globalScale;
    TouchLayout(int[] values, int[] defaults) {
        this.defaults = defaults.clone();
        globalOpacity = values[0]; globalSize = values[1]; globalScale = values[2];
        for (int i = 0; i < NAMES.length; i++) read(values, i);
    }
    private void read(int[] values, int i) {
        int j = 3 + i * 5; x[i] = values[j]; y[i] = values[j+1];
        scale[i] = values[j+2]; opacity[i] = values[j+3]; enabled[i] = values[j+4] != 0;
    }
    void reset(int i) { read(defaults, i); }
    void resetAll() { for (int i = 0; i < NAMES.length; i++) reset(i); }
    static int clamp(int value) { return Math.max(0, Math.min(1000, value)); }
    boolean canPlace(int selected, int newX, int newY) {
        for (int i = 0; i < NAMES.length; i++) if (i != selected) {
            long dx = (long)clamp(newX) - x[i], dy = (long)clamp(newY) - y[i];
            if (dx * dx + dy * dy < 2500) return false;
        }
        return true;
    }
    int[] values() {
        int[] values = new int[3 + NAMES.length * 5];
        values[0] = globalOpacity; values[1] = globalSize; values[2] = globalScale;
        for (int i = 0; i < NAMES.length; i++) {
            int j = 3 + i * 5; values[j] = x[i]; values[j+1] = y[i];
            values[j+2] = scale[i]; values[j+3] = opacity[i]; values[j+4] = enabled[i] ? 1 : 0;
        }
        return values;
    }
}
