// SPDX-License-Identifier: MIT
package io.github.break_everything_dev.dogear.platform;

import android.Manifest;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.os.SystemClock;
import android.util.Log;
import android.view.KeyEvent;

import java.lang.ref.WeakReference;
import java.util.Locale;
import java.util.UUID;

/**
 * The Android half of Dogear's media controls (ADR-026, ADR-029); the C++
 * half is modules/platform/src/android/AndroidMediaSession.
 *
 * Owns the framework MediaSession (notification, lock screen, Bluetooth and
 * headset keys), the mediaPlayback foreground service that keeps the
 * process alive while playing, audio focus (pause, never duck: spoken word),
 * the becoming-noisy receiver, and the wake and Wi-Fi locks.
 *
 * Threads: the static entry points are called from Qt's thread and only
 * post to the main looper; all state below lives on the main thread.
 * Commands go back to C++ through nativeCommand(), which queues them to the
 * Qt thread.
 */
public final class MediaBridge
{
    static final String TAG = "DogearPlayback";
    static final int NOTIFICATION_ID = 0xD06;

    // Keep in step with modules/platform/src/MediaCommand.h.
    static final int CMD_PLAY = 1;
    static final int CMD_PAUSE = 2;
    static final int CMD_TOGGLE = 3;
    static final int CMD_STOP = 4;
    static final int CMD_NEXT = 5;
    static final int CMD_PREVIOUS = 6;
    static final int CMD_SKIP_FORWARD = 7;
    static final int CMD_SKIP_BACKWARD = 8;
    static final int CMD_SEEK = 9;
    static final int CMD_SPEED = 10;
    static final int CMD_BECOMING_NOISY = 11;
    static final int CMD_INTERRUPTION_BEGAN = 12;
    static final int CMD_INTERRUPTION_ENDED = 13;

    private static final String CHANNEL_ID = "playback";
    private static final String EXTRA_COMMAND = "command";
    private static final String EXTRA_TOKEN = "token";
    /** Headset presses closer together than this are one gesture (LR-INT-6). */
    private static final long MULTI_PRESS_WINDOW_MS = 400;
    /** Paused this long, the service leaves the foreground (the notification
     *  can then be dismissed and Android may reclaim the process). */
    private static final long PAUSED_FOREGROUND_GRACE_MS = 10 * 60 * 1000;
    private static final int NOTIFICATION_PERMISSION_REQUEST = 0xD0E;
    private static final String PREFERENCES = "dogear.platform";
    private static final String ASKED_FOR_NOTIFICATIONS = "askedForNotifications";
    private static final int COVER_NONE = 0;

    private static native void nativeCommand(int command, long value, double number);

    private static final Handler sMain = new Handler(Looper.getMainLooper());
    private static MediaBridge sInstance; // main thread only

    // ---- Entry points from C++ (Qt thread) -------------------------------

    public static void start(final Context context)
    {
        sMain.post(() -> {
            if (sInstance == null)
                sInstance = new MediaBridge(context);
        });
    }

    public static void release()
    {
        sMain.post(() -> {
            if (sInstance != null) {
                sInstance.shutDown();
                sInstance = null;
            }
        });
    }

    public static void setMetadata(final String title, final String subtitle, final String author,
                                   final String narrator, final long durationMs,
                                   final int chapterIndex, final int chapterCount,
                                   int[] coverPixels, int coverWidth, int coverHeight)
    {
        final Bitmap cover = coverPixels != null && coverWidth > COVER_NONE
                && coverHeight > COVER_NONE
            ? Bitmap.createBitmap(coverPixels, coverWidth, coverHeight, Bitmap.Config.ARGB_8888)
            : null;
        sMain.post(() -> {
            if (sInstance != null)
                sInstance.applyMetadata(title, subtitle, author, narrator, durationMs,
                                        chapterIndex, chapterCount, cover);
        });
    }

    public static void setState(final boolean playing, final boolean buffering,
                                final long positionMs, final double speed,
                                final boolean streaming)
    {
        sMain.post(() -> {
            if (sInstance != null)
                sInstance.applyState(playing, buffering, positionMs, speed, streaming);
        });
    }

    public static void clear()
    {
        sMain.post(() -> {
            if (sInstance != null)
                sInstance.applyClear();
        });
    }

    /** The live bridge, for PlaybackService. Main thread only. */
    static MediaBridge instance()
    {
        return sInstance;
    }

    // ---- State (main thread) ---------------------------------------------

    private final Context mContext;
    private final WeakReference<Activity> mActivity;
    private final MediaSession mSession;
    private final AudioManager mAudio;
    private final AudioFocusRequest mFocusRequest;
    private final NotificationManager mNotifications;
    private final PowerManager.WakeLock mWakeLock;
    private final WifiManager.WifiLock mWifiLock;
    private final PendingIntent mContentIntent;
    private final String mCommandAction;
    private final String mToken = UUID.randomUUID().toString();

    private boolean mPlaying;
    private boolean mBuffering;
    private boolean mHasState;
    private long mPositionMs;
    private float mSpeed = 1f;
    private String mTitle = "";
    private String mSubtitle = "";
    private String mAuthor = "";
    private Bitmap mCover;

    private boolean mHasFocus;
    /** Another app took focus for a while and the player paused (or ducked)
     *  for it: keep the focus request so that AUDIOFOCUS_GAIN arrives. */
    private boolean mInterrupted;
    private boolean mNoisyRegistered;
    private PlaybackService mService;
    private boolean mServiceRequested;
    private boolean mNotificationPosted;
    private boolean mAskedThisRun;
    private int mButtonPresses;

    private final Runnable mLeaveForeground = () -> leaveForeground(false);
    private final Runnable mButtonGesture = this::finishButtonGesture;

    private final BroadcastReceiver mNoisyReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent)
        {
            if (!AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction()))
                return;
            Log.i(TAG, "audio becoming noisy");
            mInterrupted = false; // an unplug is never undone automatically (LR-INT-4)
            send(CMD_BECOMING_NOISY, 0, 0);
        }
    };

    private final BroadcastReceiver mCommandReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent)
        {
            if (mToken.equals(intent.getStringExtra(EXTRA_TOKEN)))
                send(intent.getIntExtra(EXTRA_COMMAND, 0), 0, 0);
        }
    };

    @SuppressWarnings("deprecation") // WIFI_MODE_FULL_HIGH_PERF: no-op from API 34, needed below
    private MediaBridge(Context context)
    {
        mContext = context.getApplicationContext();
        mActivity = new WeakReference<>(context instanceof Activity ? (Activity) context : null);
        mAudio = mContext.getSystemService(AudioManager.class);
        mNotifications = mContext.getSystemService(NotificationManager.class);
        mCommandAction = mContext.getPackageName() + ".MEDIA_COMMAND";

        final AudioAttributes attributes = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
                .build();
        mFocusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(attributes)
                .setWillPauseWhenDucked(true) // spoken word: pause, never duck (LR-INT-2)
                .setAcceptsDelayedFocusGain(false)
                .setOnAudioFocusChangeListener(this::onAudioFocusChange, sMain)
                .build();

        final PowerManager power = mContext.getSystemService(PowerManager.class);
        mWakeLock = power.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "Dogear:playback");
        mWakeLock.setReferenceCounted(false);
        final WifiManager wifi = mContext.getSystemService(WifiManager.class);
        mWifiLock = wifi == null ? null
                                 : wifi.createWifiLock(WifiManager.WIFI_MODE_FULL_HIGH_PERF,
                                                       "Dogear:streaming");
        if (mWifiLock != null)
            mWifiLock.setReferenceCounted(false);

        mContentIntent = contentIntent();
        mSession = new MediaSession(mContext, "Dogear");
        mSession.setCallback(new SessionCallback(), sMain);
        mSession.setPlaybackToLocal(attributes);
        if (mContentIntent != null)
            mSession.setSessionActivity(mContentIntent);
        mSession.setPlaybackState(buildState());

        createChannel();
        final IntentFilter commands = new IntentFilter(mCommandAction);
        if (Build.VERSION.SDK_INT >= 33)
            mContext.registerReceiver(mCommandReceiver, commands, Context.RECEIVER_NOT_EXPORTED);
        else
            mContext.registerReceiver(mCommandReceiver, commands);
        Log.i(TAG, "media session ready");
    }

    private void shutDown()
    {
        applyClear();
        mContext.unregisterReceiver(mCommandReceiver);
        mSession.release();
    }

    private void applyMetadata(String title, String subtitle, String author, String narrator,
                               long durationMs, int chapterIndex, int chapterCount, Bitmap cover)
    {
        mTitle = orEmpty(title);
        mSubtitle = orEmpty(subtitle);
        mAuthor = orEmpty(author);
        mCover = cover;
        final MediaMetadata.Builder metadata = new MediaMetadata.Builder()
                .putString(MediaMetadata.METADATA_KEY_TITLE, title)
                .putString(MediaMetadata.METADATA_KEY_DISPLAY_TITLE, title)
                .putString(MediaMetadata.METADATA_KEY_ALBUM, title)
                // Android 13+ media controls show title and artist only.
                .putString(MediaMetadata.METADATA_KEY_ARTIST, subtitleLine())
                .putString(MediaMetadata.METADATA_KEY_AUTHOR, author)
                .putString(MediaMetadata.METADATA_KEY_DISPLAY_SUBTITLE, subtitle)
                .putString(MediaMetadata.METADATA_KEY_DISPLAY_DESCRIPTION, narrator)
                .putLong(MediaMetadata.METADATA_KEY_DURATION, durationMs);
        if (chapterIndex >= 0 && chapterCount > 0) {
            metadata.putLong(MediaMetadata.METADATA_KEY_TRACK_NUMBER, chapterIndex + 1);
            metadata.putLong(MediaMetadata.METADATA_KEY_NUM_TRACKS, chapterCount);
        }
        if (cover != null)
            metadata.putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, cover);
        mSession.setMetadata(metadata.build());
        if (!mSession.isActive())
            mSession.setActive(true);
        refreshNotification();
    }

    private void applyState(boolean playing, boolean buffering, long positionMs, double speed,
                            boolean streaming)
    {
        final boolean started = playing && !mPlaying;
        mPlaying = playing;
        mBuffering = buffering;
        mPositionMs = positionMs;
        mSpeed = (float) speed;
        mHasState = true;
        mSession.setPlaybackState(buildState());
        Log.i(TAG, String.format(Locale.ROOT, "state=%s position=%d speed=%.2f", stateName(),
                                 positionMs, speed));
        if (!playing) {
            releaseLocks();
            if (!mInterrupted) {
                unregisterNoisyReceiver();
                abandonFocus();
            }
            if (mService != null)
                scheduleLeaveForeground();
            refreshNotification();
            return;
        }
        if (started)
            mInterrupted = false; // the listener (or the end of an interruption) resumed
        if (!mSession.isActive())
            mSession.setActive(true);
        if (!mHasFocus && !mInterrupted && !requestFocus()) {
            Log.i(TAG, "audio focus refused; pausing");
            send(CMD_PAUSE, 0, 0);
            return;
        }
        registerNoisyReceiver();
        holdLocks(streaming);
        if (started)
            askForNotificationsOnce();
        enterForeground();
    }

    private void applyClear()
    {
        mPlaying = false;
        mHasState = false;
        mInterrupted = false;
        releaseLocks();
        unregisterNoisyReceiver();
        abandonFocus();
        leaveForeground(true);
        mSession.setPlaybackState(buildState());
        mSession.setActive(false);
    }

    // ---- Audio focus, becoming noisy, locks ------------------------------

    private boolean requestFocus()
    {
        mHasFocus = mAudio.requestAudioFocus(mFocusRequest)
                == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
        return mHasFocus;
    }

    private void abandonFocus()
    {
        mAudio.abandonAudioFocusRequest(mFocusRequest);
        mHasFocus = false;
    }

    private void onAudioFocusChange(int change)
    {
        Log.i(TAG, "audio focus change " + change);
        switch (change) {
        case AudioManager.AUDIOFOCUS_GAIN:
            mHasFocus = true;
            if (mInterrupted) {
                mInterrupted = false;
                send(CMD_INTERRUPTION_ENDED, 1, 0); // resumes only if the loss paused us
            }
            break;
        case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
        case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK:
            mHasFocus = false;
            if (mPlaying && !mInterrupted) {
                mInterrupted = true;
                send(CMD_INTERRUPTION_BEGAN,
                     change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK ? 1 : 0, 0);
            }
            break;
        case AudioManager.AUDIOFOCUS_LOSS:
            abandonFocus();
            if (mInterrupted) {
                mInterrupted = false;
                send(CMD_INTERRUPTION_ENDED, 0, 0); // stays paused
                if (!mPlaying)
                    unregisterNoisyReceiver();
            } else if (mPlaying) {
                send(CMD_PAUSE, 0, 0);
            }
            break;
        default:
            break;
        }
    }

    private void registerNoisyReceiver()
    {
        if (mNoisyRegistered)
            return;
        final IntentFilter filter = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        // A protected system broadcast: only the system can send it.
        if (Build.VERSION.SDK_INT >= 33)
            mContext.registerReceiver(mNoisyReceiver, filter, Context.RECEIVER_EXPORTED);
        else
            mContext.registerReceiver(mNoisyReceiver, filter);
        mNoisyRegistered = true;
    }

    private void unregisterNoisyReceiver()
    {
        if (!mNoisyRegistered)
            return;
        mContext.unregisterReceiver(mNoisyReceiver);
        mNoisyRegistered = false;
    }

    private void holdLocks(boolean streaming)
    {
        if (!mWakeLock.isHeld())
            mWakeLock.acquire();
        if (mWifiLock == null)
            return;
        if (streaming && !mWifiLock.isHeld())
            mWifiLock.acquire();
        else if (!streaming && mWifiLock.isHeld())
            mWifiLock.release();
    }

    private void releaseLocks()
    {
        if (mWakeLock.isHeld())
            mWakeLock.release();
        if (mWifiLock != null && mWifiLock.isHeld())
            mWifiLock.release();
    }

    /** POST_NOTIFICATIONS once, at the first play, while Dogear is on screen
     *  (AR-11). Media notifications do not need it; download notices do. */
    private void askForNotificationsOnce()
    {
        if (Build.VERSION.SDK_INT < 33 || mAskedThisRun)
            return;
        if (mContext.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                == PackageManager.PERMISSION_GRANTED)
            return;
        final SharedPreferences preferences =
                mContext.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE);
        if (preferences.getBoolean(ASKED_FOR_NOTIFICATIONS, false))
            return;
        final Activity activity = mActivity.get();
        if (activity == null || activity.isFinishing() || !activity.hasWindowFocus())
            return;
        mAskedThisRun = true;
        preferences.edit().putBoolean(ASKED_FOR_NOTIFICATIONS, true).apply();
        Log.i(TAG, "asking for POST_NOTIFICATIONS at the first play");
        activity.requestPermissions(new String[] { Manifest.permission.POST_NOTIFICATIONS },
                                    NOTIFICATION_PERMISSION_REQUEST);
    }

    // ---- Foreground service and notification -----------------------------

    private void enterForeground()
    {
        sMain.removeCallbacks(mLeaveForeground);
        if (mService != null) {
            mService.goForeground(buildNotification());
            mNotificationPosted = true;
            return;
        }
        if (mServiceRequested)
            return;
        try {
            mContext.startForegroundService(new Intent(mContext, PlaybackService.class));
            mServiceRequested = true;
        } catch (RuntimeException e) {
            // ForegroundServiceStartNotAllowedException (API 31+) when Android
            // does not consider this start user-initiated. Playback goes on
            // while the process lives; the notification still shows it.
            Log.w(TAG, "cannot start the playback service now: " + e);
            postNotification();
        }
    }

    void onServiceStarted(PlaybackService service)
    {
        mService = service;
        mServiceRequested = false;
        mNotificationPosted = true;
        Log.i(TAG, "foreground service started");
        if (!mPlaying)
            scheduleLeaveForeground();
    }

    void onServiceDestroyed(PlaybackService service)
    {
        if (mService == service)
            mService = null;
    }

    private void scheduleLeaveForeground()
    {
        sMain.removeCallbacks(mLeaveForeground);
        sMain.postDelayed(mLeaveForeground, PAUSED_FOREGROUND_GRACE_MS);
    }

    private void leaveForeground(boolean removeNotification)
    {
        sMain.removeCallbacks(mLeaveForeground);
        if (mService != null) {
            mService.stop(removeNotification);
            mService = null;
            Log.i(TAG, "foreground service stopped");
        }
        if (removeNotification) {
            mNotifications.cancel(NOTIFICATION_ID);
            mNotificationPosted = false;
        } else if (mNotificationPosted) {
            postNotification(); // now detached: the listener may dismiss it
        }
    }

    private void refreshNotification()
    {
        if (mNotificationPosted || mService != null)
            postNotification();
    }

    private void postNotification()
    {
        try {
            mNotifications.notify(NOTIFICATION_ID, buildNotification());
            mNotificationPosted = true;
        } catch (RuntimeException e) {
            Log.w(TAG, "notification not shown: " + e);
        }
    }

    Notification buildNotification()
    {
        final Notification.Builder builder = new Notification.Builder(mContext, CHANNEL_ID)
                .setSmallIcon(drawable("ic_stat_dogear", android.R.drawable.ic_media_play))
                .setContentTitle(mTitle)
                .setContentText(subtitleLine())
                .setLargeIcon(mCover)
                .setVisibility(Notification.VISIBILITY_PUBLIC)
                .setCategory(Notification.CATEGORY_TRANSPORT)
                .setOnlyAlertOnce(true)
                .setShowWhen(false)
                .setOngoing(mPlaying)
                .addAction(action(android.R.drawable.ic_media_rew, "dogear_skip_back",
                                  CMD_SKIP_BACKWARD))
                .addAction(mPlaying
                        ? action(android.R.drawable.ic_media_pause, "dogear_pause", CMD_PAUSE)
                        : action(android.R.drawable.ic_media_play, "dogear_play", CMD_PLAY))
                .addAction(action(android.R.drawable.ic_media_ff, "dogear_skip_forward",
                                  CMD_SKIP_FORWARD))
                .setStyle(new Notification.MediaStyle()
                                  .setMediaSession(mSession.getSessionToken())
                                  .setShowActionsInCompactView(0, 1, 2));
        if (mContentIntent != null)
            builder.setContentIntent(mContentIntent);
        if (Build.VERSION.SDK_INT >= 31)
            builder.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE);
        return builder.build();
    }

    /** For a service started without a bridge (cannot normally happen). */
    static Notification placeholderNotification(Context context)
    {
        createChannel(context);
        return new Notification.Builder(context, CHANNEL_ID)
                .setSmallIcon(android.R.drawable.ic_media_play)
                .build();
    }

    private Notification.Action action(int icon, String label, int command)
    {
        final Intent intent = new Intent(mCommandAction)
                .setPackage(mContext.getPackageName())
                .putExtra(EXTRA_COMMAND, command)
                .putExtra(EXTRA_TOKEN, mToken);
        final PendingIntent pending = PendingIntent.getBroadcast(
                mContext, command, intent,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        return new Notification.Action.Builder(Icon.createWithResource(mContext, icon),
                                               string(label), pending)
                .build();
    }

    private PendingIntent contentIntent()
    {
        final Intent launch =
                mContext.getPackageManager().getLaunchIntentForPackage(mContext.getPackageName());
        if (launch == null)
            return null;
        launch.addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(mContext, 0, launch, PendingIntent.FLAG_IMMUTABLE);
    }

    private void createChannel()
    {
        createChannel(mContext);
    }

    private static void createChannel(Context context)
    {
        final NotificationManager manager = context.getSystemService(NotificationManager.class);
        final int nameId = context.getResources().getIdentifier("dogear_playback_channel",
                                                                "string", context.getPackageName());
        final NotificationChannel channel = new NotificationChannel(
                CHANNEL_ID, nameId != 0 ? context.getString(nameId) : "Playback",
                NotificationManager.IMPORTANCE_LOW);
        channel.setShowBadge(false);
        channel.setLockscreenVisibility(Notification.VISIBILITY_PUBLIC);
        manager.createNotificationChannel(channel);
    }

    // ---- Session -----------------------------------------------------------

    private PlaybackState buildState()
    {
        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE
                | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP
                | PlaybackState.ACTION_SEEK_TO | PlaybackState.ACTION_FAST_FORWARD
                | PlaybackState.ACTION_REWIND | PlaybackState.ACTION_SKIP_TO_NEXT
                | PlaybackState.ACTION_SKIP_TO_PREVIOUS;
        if (Build.VERSION.SDK_INT >= 29)
            actions |= PlaybackState.ACTION_SET_PLAYBACK_SPEED;
        final int state = sessionState();
        return new PlaybackState.Builder()
                .setActions(actions)
                .setState(state, mPositionMs, state == PlaybackState.STATE_PLAYING ? mSpeed : 0f,
                          SystemClock.elapsedRealtime())
                .build();
    }

    private int sessionState()
    {
        if (!mHasState)
            return PlaybackState.STATE_NONE;
        if (!mPlaying)
            return PlaybackState.STATE_PAUSED;
        return mBuffering ? PlaybackState.STATE_BUFFERING : PlaybackState.STATE_PLAYING;
    }

    private String stateName()
    {
        switch (sessionState()) {
        case PlaybackState.STATE_PLAYING:
            return "playing";
        case PlaybackState.STATE_BUFFERING:
            return "buffering";
        case PlaybackState.STATE_PAUSED:
            return "paused";
        default:
            return "none";
        }
    }

    private void finishButtonGesture()
    {
        final int presses = mButtonPresses;
        mButtonPresses = 0;
        // LR-INT-6: one press play/pause, two skip forward, three skip back.
        if (presses == 1)
            send(CMD_TOGGLE, 0, 0);
        else if (presses == 2)
            send(CMD_SKIP_FORWARD, 0, 0);
        else if (presses >= 3)
            send(CMD_SKIP_BACKWARD, 0, 0);
    }

    private final class SessionCallback extends MediaSession.Callback
    {
        @Override
        public boolean onMediaButtonEvent(Intent intent)
        {
            final KeyEvent event = keyEventOf(intent);
            if (event != null && event.getAction() == KeyEvent.ACTION_DOWN)
                Log.i(TAG, "media button " + KeyEvent.keyCodeToString(event.getKeyCode()));
            if (event == null || (event.getKeyCode() != KeyEvent.KEYCODE_HEADSETHOOK
                                  && event.getKeyCode() != KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE))
                return super.onMediaButtonEvent(intent); // play, pause, next… below
            if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                ++mButtonPresses;
                sMain.removeCallbacks(mButtonGesture);
                sMain.postDelayed(mButtonGesture, MULTI_PRESS_WINDOW_MS);
            }
            return true;
        }

        @Override public void onPlay() { send(CMD_PLAY, 0, 0); }
        @Override public void onPause() { send(CMD_PAUSE, 0, 0); }
        @Override public void onStop() { send(CMD_STOP, 0, 0); }
        @Override public void onSkipToNext() { send(CMD_NEXT, 0, 0); }
        @Override public void onSkipToPrevious() { send(CMD_PREVIOUS, 0, 0); }
        @Override public void onFastForward() { send(CMD_SKIP_FORWARD, 0, 0); }
        @Override public void onRewind() { send(CMD_SKIP_BACKWARD, 0, 0); }
        @Override public void onSeekTo(long positionMs) { send(CMD_SEEK, positionMs, 0); }
        @Override public void onSetPlaybackSpeed(float speed) { send(CMD_SPEED, 0, speed); }
    }

    // ---- Helpers -----------------------------------------------------------

    @SuppressWarnings("deprecation") // the typed getParcelableExtra is API 33+
    private static KeyEvent keyEventOf(Intent intent)
    {
        if (Build.VERSION.SDK_INT >= 33)
            return intent.getParcelableExtra(Intent.EXTRA_KEY_EVENT, KeyEvent.class);
        return intent.getParcelableExtra(Intent.EXTRA_KEY_EVENT);
    }

    private static void send(int command, long value, double number)
    {
        Log.i(TAG, "command=" + command);
        try {
            nativeCommand(command, value, number);
        } catch (UnsatisfiedLinkError e) {
            Log.e(TAG, "the native side is not registered", e);
        }
    }

    private static String orEmpty(String text)
    {
        return text == null ? "" : text;
    }

    private String subtitleLine()
    {
        if (mAuthor.isEmpty())
            return mSubtitle;
        return mSubtitle.isEmpty() ? mAuthor : mAuthor + " · " + mSubtitle;
    }

    private int drawable(String name, int fallback)
    {
        final int id = mContext.getResources().getIdentifier(name, "drawable",
                                                             mContext.getPackageName());
        return id != 0 ? id : fallback;
    }

    private String string(String name)
    {
        final int id = mContext.getResources().getIdentifier(name, "string",
                                                             mContext.getPackageName());
        return id != 0 ? mContext.getString(id) : name;
    }
}
