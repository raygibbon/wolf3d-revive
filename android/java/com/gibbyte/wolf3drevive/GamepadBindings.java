/* SPDX-License-Identifier: GPL-2.0-only */
package com.gibbyte.wolf3drevive;

/** Per-profile semantic SDL button bindings; zero means unassigned. */
final class GamepadBindings {
    static final int GAME_COUNT=10, MENU_COUNT=7, OFFSET=10, COUNT=OFFSET+GAME_COUNT+MENU_COUNT;
    static final String[][] LABELS={
        {"Move forward", "Move backward", "Strafe left", "Strafe right", "Fire", "Interact / open door", "Run", "Previous weapon", "Next weapon", "Open menu"},
        {"Navigate up", "Navigate down", "Navigate left", "Navigate right", "Confirm", "Back", "Pause / resume"}};
    private static final String[] NAMES={"Unassigned","A / south","B / east","X / west","Y / north","Select","Guide","Start","Left stick click","Right stick click","Left shoulder","Right shoulder","D-pad up","D-pad down","D-pad left","D-pad right","Extra 1","Right paddle 1","Left paddle 1","Right paddle 2","Left paddle 2","Touchpad","Extra 2","Extra 3","Extra 4","Extra 5","Extra 6","Left trigger","Right trigger"};
    static int offset(int context) { return OFFSET+(context==0?0:GAME_COUNT); }
    static String name(int source) { return source>=0 && source<NAMES.length?NAMES[source]:"Unknown"; }
    static void assign(int[] values,int context,int action,int source) {
        if(context<0 || context>1 || action<0 || action>=LABELS[context].length || source<0 || source>=NAMES.length) return;
        int start=offset(context), old=values[start+action];
        if(source!=0) for(int i=0;i<LABELS[context].length;i++)
            if(i!=action && values[start+i]==source) values[start+i]=old;
        values[start+action]=source;
    }
    static void resetContext(int[] values,int[] defaults,int context) {
        System.arraycopy(defaults,offset(context),values,offset(context),LABELS[context].length);
    }
    private GamepadBindings() { }
}
