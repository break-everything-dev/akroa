// SPDX-License-Identifier: MIT
package io.github.break_everything_dev.dogear.platform;

import android.app.Notification;
import android.app.Service;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.util.Log;

/**
 * The mediaPlayback foreground service (ADR-026). It runs in Dogear's own
 * process and does nothing but keep that process in the foreground while a
 * book plays, showing MediaBridge's notification. MediaBridge starts it on
 * play and stops it after a pause (or when playback is cleared).
 *
 * Swiping Dogear away from Recents ends the process (Qt exits when its
 * activity is destroyed), and with it playback: the position is saved every
 * few seconds and when the activity stops, so nothing is lost.
 */
public final class PlaybackService extends Service
{
    @Override
    public IBinder onBind(Intent intent)
    {
        return null;
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId)
    {
        final MediaBridge bridge = MediaBridge.instance();
        // startForegroundService() obliges us to call startForeground() in
        // every case, even when there is nothing to show any more.
        goForeground(bridge != null ? bridge.buildNotification()
                                    : MediaBridge.placeholderNotification(this));
        if (bridge == null) {
            stop(true);
            return START_NOT_STICKY;
        }
        bridge.onServiceStarted(this);
        return START_NOT_STICKY;
    }

    void goForeground(Notification notification)
    {
        if (Build.VERSION.SDK_INT >= 29)
            startForeground(MediaBridge.NOTIFICATION_ID, notification,
                            ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        else
            startForeground(MediaBridge.NOTIFICATION_ID, notification);
    }

    void stop(boolean removeNotification)
    {
        stopForeground(removeNotification ? STOP_FOREGROUND_REMOVE : STOP_FOREGROUND_DETACH);
        stopSelf();
    }

    @Override
    public void onTaskRemoved(Intent rootIntent)
    {
        // Qt's activity is being destroyed and will exit the process.
        Log.i(MediaBridge.TAG, "task removed");
        super.onTaskRemoved(rootIntent);
    }

    @Override
    public void onDestroy()
    {
        final MediaBridge bridge = MediaBridge.instance();
        if (bridge != null)
            bridge.onServiceDestroyed(this);
        super.onDestroy();
    }
}
