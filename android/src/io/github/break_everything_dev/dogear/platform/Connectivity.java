// SPDX-License-Identifier: MIT
package io.github.break_everything_dev.dogear.platform;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.os.Build;
import android.util.Log;

/**
 * Whether the default network is metered (ADR-018: "Wi-Fi only" downloads),
 * for modules/platform/src/android/AndroidNetworkMonitor. Changes arrive on
 * ConnectivityManager's thread and go to C++, which queues them.
 */
public final class Connectivity
{
    private static native void nativeMeteredChanged(boolean metered);

    private static ConnectivityManager sManager;
    private static ConnectivityManager.NetworkCallback sCallback;

    private Connectivity() { }

    /** Starts following the default network; returns whether it is metered now. */
    public static synchronized boolean start(Context context)
    {
        sManager = context.getSystemService(ConnectivityManager.class);
        if (sManager == null)
            return false;
        if (sCallback == null) {
            sCallback = new ConnectivityManager.NetworkCallback() {
                @Override
                public void onCapabilitiesChanged(Network network, NetworkCapabilities caps)
                {
                    report(isMetered(caps));
                }
            };
            try {
                sManager.registerDefaultNetworkCallback(sCallback);
            } catch (RuntimeException e) {
                Log.w(MediaBridge.TAG, "cannot follow the network: " + e);
                sCallback = null;
            }
        }
        return sManager.isActiveNetworkMetered();
    }

    public static synchronized void stop()
    {
        if (sManager != null && sCallback != null) {
            try {
                sManager.unregisterNetworkCallback(sCallback);
            } catch (RuntimeException ignored) {
                // already gone
            }
        }
        sCallback = null;
    }

    static boolean isMetered(NetworkCapabilities caps)
    {
        if (caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_NOT_METERED))
            return false;
        return !(Build.VERSION.SDK_INT >= 30
                 && caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_TEMPORARILY_NOT_METERED));
    }

    private static void report(boolean metered)
    {
        try {
            nativeMeteredChanged(metered);
        } catch (UnsatisfiedLinkError e) {
            Log.e(MediaBridge.TAG, "the native side is not registered", e);
        }
    }
}
