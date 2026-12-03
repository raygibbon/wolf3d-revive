/* SPDX-License-Identifier: GPL-2.0-only */
/* Android OS integration only: SDL's launcher activity plus the minimal SAF
   folder picker used to locate user-owned WL6 data. Game logic stays in C11. */
package com.gibbyte.wolf3drevive;

import android.content.Intent;
import android.net.Uri;
import android.util.Log;

import org.libsdl.app.SDLActivity;

public class Wolf3DActivity extends SDLActivity {
    private static final String TAG = "Wolf3D/SAF";

    /* SDL allocates its own file-dialog request codes from 1; this code is
       application-owned and is intercepted before SDL sees the result. */
    private static final int REQUEST_GAME_DATA_TREE = 0x5746;
    private static final String EXTRA_PICKER_ERROR =
        "com.gibbyte.wolf3drevive.saf_error";

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQUEST_GAME_DATA_TREE) {
            String error = data == null ? null : data.getStringExtra(EXTRA_PICKER_ERROR);
            Uri tree = data == null ? null : data.getData();
            if (resultCode == RESULT_OK && tree != null) {
                String treeUri = tree.toString();
                try {
                    getContentResolver().takePersistableUriPermission(
                        tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                } catch (Exception e) {
                    /* Persistence is optional: selected documents are copied into
                       app-private storage during this launch. */
                    Log.w(TAG, "Could not persist folder permission", e);
                }
                Log.i(TAG, "Folder selected: " + treeUri);
                nativeOnGameDataTree(requestCode, resultCode, treeUri, null);
            } else {
                if (error == null || error.isEmpty()) {
                    error = resultCode == RESULT_CANCELED
                        ? "Game-data folder selection was cancelled."
                        : "Android did not return a document tree URI.";
                }
                Log.w(TAG, "Folder selection failed: " + error);
                nativeOnGameDataTree(requestCode, resultCode, null, error);
            }
            return;
        }

        /* SDL 3.4's onActivityResult() calls super first and then assumes a
           non-null Intent for file dialogs. A cancelled result with null data
           produced ActivityThread's Bundle.getString NullPointerException, so
           discard such results here instead of forwarding them. */
        if (data == null) {
            Log.w(TAG, "Ignoring activity result " + requestCode + " with null Intent.");
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    /** Called from native code on SDL's main thread; dispatch to the UI thread. */
    public void showGameDataFolderPicker() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION |
                                Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                try {
                    Log.i(TAG, "Requesting ACTION_OPEN_DOCUMENT_TREE (" +
                          REQUEST_GAME_DATA_TREE + ").");
                    startActivityForResult(intent, REQUEST_GAME_DATA_TREE);
                } catch (Exception e) {
                    String message = e.getMessage();
                    if (message == null || message.isEmpty()) {
                        message = "No Android document picker is available.";
                    }
                    Log.e(TAG, "Cannot start document tree picker", e);
                    Intent failure = new Intent();
                    failure.putExtra(EXTRA_PICKER_ERROR, message);
                    onActivityResult(REQUEST_GAME_DATA_TREE, RESULT_CANCELED, failure);
                }
            }
        });
    }

    public static native void nativeOnGameDataTree(int requestCode, int resultCode,
                                                   String treeUri, String error);
    private static native void nativeOnControllerLayout(int token, int[] values);
    static native void nativeControllerCaptureStart();
    static native int nativeControllerCaptureSource();
    static native void nativeControllerCaptureStop();

    /** SDL thread supplies a detached snapshot; Android owns this dialog. */
    public void showControllerLayout(final int token, final int[] values, final int[] defaults) {
        runOnUiThread(() -> {
            if (isFinishing() || isDestroyed()) { nativeOnControllerLayout(token, null); return; }
            try { ControllerLayoutDialog.show(this, values, defaults,
                    result -> nativeOnControllerLayout(token, result)); }
            catch (RuntimeException error) {
                Log.e(TAG, "Unable to open controller layout", error);
                nativeOnControllerLayout(token, null);
            }
        });
    }

    public void showControllerLayoutError() {
        runOnUiThread(() -> android.widget.Toast.makeText(this,
            "Layout could not be saved. Check control spacing and try again.",
            android.widget.Toast.LENGTH_LONG).show());
    }

}
