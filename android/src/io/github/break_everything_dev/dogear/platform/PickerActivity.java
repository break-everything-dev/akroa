// SPDX-License-Identifier: MIT
package io.github.break_everything_dev.dogear.platform;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;

/**
 * Shows the system folder picker (ACTION_OPEN_DOCUMENT_TREE, ADR-027) for
 * modules/platform/src/android/AndroidFolderPicker, keeps the grant across
 * restarts (takePersistableUriPermission) and reports the tree URI.
 *
 * A translucent activity of its own receives the result, so Dogear needs no
 * private Qt API to see onActivityResult.
 */
public final class PickerActivity extends Activity
{
    private static final String EXTRA_REQUEST = "dogear.request";
    private static final String EXTRA_WRITABLE = "dogear.writable";
    private static final int PICK_FOLDER = 1;

    private static native void nativeFolderPicked(int request, String uri);

    private int mRequest;
    private boolean mWritable;
    private boolean mDelivered;

    /** Called from Qt's thread. */
    public static void start(Context context, int request, boolean writable)
    {
        final Intent intent = new Intent(context, PickerActivity.class)
                .putExtra(EXTRA_REQUEST, request)
                .putExtra(EXTRA_WRITABLE, writable);
        if (!(context instanceof Activity))
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        context.startActivity(intent);
    }

    @Override
    protected void onCreate(Bundle state)
    {
        super.onCreate(state);
        mRequest = getIntent().getIntExtra(EXTRA_REQUEST, 0);
        mWritable = getIntent().getBooleanExtra(EXTRA_WRITABLE, false);
        if (state != null)
            return; // recreated while the picker is showing: wait for its result
        int flags = Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION;
        if (mWritable)
            flags |= Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
        final Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).addFlags(flags);
        try {
            startActivityForResult(pick, PICK_FOLDER);
        } catch (ActivityNotFoundException e) {
            Log.w(MediaBridge.TAG, "no folder picker on this device");
            deliver(null);
            finish();
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data)
    {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_FOLDER)
            return;
        String picked = null;
        final Uri tree = data == null ? null : data.getData();
        if (resultCode == RESULT_OK && tree != null) {
            // Library folders are only read (OB-14); exports need to add files.
            int keep = Intent.FLAG_GRANT_READ_URI_PERMISSION;
            if (mWritable)
                keep |= Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
            keep &= data.getFlags();
            try {
                getContentResolver().takePersistableUriPermission(tree, keep);
                picked = tree.toString();
            } catch (SecurityException e) {
                Log.w(MediaBridge.TAG, "the folder grant could not be kept: " + e);
            }
        }
        deliver(picked);
        finish();
    }

    @Override
    protected void onDestroy()
    {
        if (isFinishing())
            deliver(null); // closed some other way: tell C++ it was cancelled
        super.onDestroy();
    }

    private void deliver(String uri)
    {
        if (mDelivered)
            return;
        mDelivered = true;
        try {
            nativeFolderPicked(mRequest, uri);
        } catch (UnsatisfiedLinkError e) {
            Log.e(MediaBridge.TAG, "the native side is not registered", e);
        }
    }
}
