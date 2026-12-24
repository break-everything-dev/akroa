#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Android emulator smoke test (CI job "Android · emulator smoke test";
# docs/handoff/platform.md). Installs an APK built with AKROA_TEST_HOOKS,
# plays the book from make-smoke-media.sh and checks with adb + dumpsys:
#   a  it plays: media session PLAYING, a mediaPlayback foreground service
#   b  Home + screen off for 60 s: still PLAYING, the position advanced
#   c  media keys PAUSE -> PAUSED, PLAY -> PLAYING with the screen off (the
#      path headset/Bluetooth keys take) and as `input keyevent` with Akroa
#      in the background; a PLAY_PAUSE press toggles (LR-INT-6)
#   d  force-stop while playing, relaunch: the position is restored
#   e  no crash, fatal exception or ANR in logcat
#   f  the APK as it is released: it starts, it is not debuggable, it follows
#      the system's text size and motion, and what another app puts into the
#      intent neither moves its data nor stops it
# plus reported (not failing) observations: POST_NOTIFICATIONS asked at the
# first play (AR-11), safe-area insets, a forced Doze period.
#
# Usage: android-smoke-test.sh <test-apk> <release-apk> <media-dir> <output-dir>
# Leaves pictures of the app, logcat and dumpsys output in <output-dir>.

set -uo pipefail

apk="${1:?test apk}"
release="${2:?release apk}"
media="${3:?media dir}"
out="${4:?output dir}"
pkg=io.github.break_everything_dev.akroa
activity=org.qtproject.qt.android.bindings.QtActivity
mkdir -p "$out"
summary="$out/summary.txt"
: > "$summary"
failures=0

log() { echo "--- $*"; }
pass() { echo "PASS  $*" | tee -a "$summary"; }
fail() { echo "FAIL  $*" | tee -a "$summary"; echo "::error::$*"; failures=$((failures + 1)); }
note() { echo "NOTE  $*" | tee -a "$summary"; }
# A picture, only while Akroa (or Android's question about it) has the screen:
# the home screen and other apps have no place in the results.
shot() {
    local i focus
    for ((i = 0; i < 5; i++)); do
        focus="$(focused_window)"
        if grep -qE "$pkg/|GrantPermissionsActivity" <<< "$focus"; then
            adb exec-out screencap -p > "$out/$1.png" || true
            return
        fi
        adb shell am start -W -n "$pkg/$activity" > /dev/null
        sleep 3
    done
    note "no picture $1: Akroa is not on the screen (${focus//  /})"
}

# The PlaybackState line of Akroa's session in `dumpsys media_session`.
session_line() {
    adb shell dumpsys media_session | awk -v pkg="package=$pkg" '
        index($0, pkg) { found = 1 }
        found && /state=PlaybackState/ { print; exit }'
}
# PlaybackState number (3 playing, 2 paused, 6 buffering), or "none".
# Android prints "state=3" or "state=PLAYING(3)" depending on the version.
session_state() {
    local line value
    line="$(session_line)"
    [[ -n "$line" ]] || { echo none; return; }
    value="$(sed -E 's/.*\{state=([^,}]*).*/\1/' <<< "$line")"
    case "$value" in
        *PLAYING*) echo 3 ;;
        *PAUSED*) echo 2 ;;
        *BUFFERING*) echo 6 ;;
        *) tr -dc '0-9' <<< "$value" ;;
    esac
}
session_position() { session_line | sed -E 's/.*\{state=[^,]*, position=([0-9]+).*/\1/'; }
wait_state() { # wait_state <number> <seconds>
    local want="$1" i
    for ((i = 0; i < $2; i++)); do
        [[ "$(session_state)" == "$want" ]] && return 0
        sleep 1
    done
    return 1
}
# Last position MediaBridge logged for a state ("playing", "paused").
logged_position() {
    adb logcat -d -s AkroaPlayback:I | grep -E "state=$1 position=" | tail -n 1 \
        | sed -E 's/.*position=([0-9]+).*/\1/'
}
foreground_line() {
    adb shell dumpsys activity services "$pkg" | grep -E 'isForeground=true' | head -n 1
}
is_media_foreground() {
    local services
    services="$(adb shell dumpsys activity services "$pkg")"
    grep -q 'isForeground=true' <<< "$services" \
        && grep -qE '(types|foregroundServiceType)=0x0*2\b' <<< "$services"
}
focused_window() { adb shell dumpsys window | grep -m 1 -E 'mCurrentFocus' || true; }
unlock() {
    adb shell input keyevent KEYCODE_WAKEUP
    sleep 1
    adb shell wm dismiss-keyguard || true
    adb shell input keyevent KEYCODE_MENU || true
    sleep 1
}

log "device"
adb shell getprop ro.build.version.release
adb shell getprop ro.build.version.sdk
# A setup app of the google_apis image can raise an ANR dialog that takes the
# focus away from everything else; it plays no part in the test.
adb shell pm disable-user --user 0 com.google.android.googlesdksetup > /dev/null 2>&1 || true
# MediaSessionService drops media keys until setup is complete ("Not
# dispatching media key event because user setup is in progress"); a phone in
# use is set up.
adb shell settings put secure user_setup_complete 1
adb shell settings put global device_provisioned 1
unlock
adb shell input keyevent KEYCODE_HOME

log "install"
adb install -r "$apk" || { fail "install"; exit 1; }
adb shell pm revoke "$pkg" android.permission.POST_NOTIFICATIONS 2> /dev/null || true

media_files=$(find "$media" -type f | wc -l)
launch_with_hooks() { # launch_with_hooks <library root>
    adb logcat -c
    adb shell "am start -W -n $pkg/$activity --es applicationArguments '--add-root $1 --load-book first --play'"
}
# Files the app's start-up scan walked (0 until the scan is done).
scanned_files() {
    local i
    for ((i = 0; i < 40; i++)); do
        if adb logcat -d | grep -q 'akroa.library: scan done'; then
            adb logcat -d | grep -E 'akroa.library: walked [0-9]+ files' \
                | sed -E 's/.*walked ([0-9]+) files.*/\1/' | sort -n | tail -n 1
            return
        fi
        sleep 1
    done
    echo 0
}
# The app's internal files dir, through run-as (the APK is debuggable).
copy_fixtures_internal() {
    local attempt count=0
    adb shell rm -rf /data/local/tmp/akroa-media
    adb push "$media/." /data/local/tmp/akroa-media/ > /dev/null
    adb shell chmod -R a+rX /data/local/tmp/akroa-media
    for attempt in 1 2 3 4 5; do
        adb shell run-as "$pkg" sh -c "'mkdir -p files/fixtures && cp -r /data/local/tmp/akroa-media/. files/fixtures/'"
        count=$(adb shell run-as "$pkg" sh -c "'find files/fixtures -type f | wc -l'" | tr -dc '0-9')
        [[ "${count:-0}" -ge "$media_files" ]] && return 0
        echo "copy attempt $attempt: ${count:-0} of $media_files files"
        sleep 2
    done
    adb shell run-as "$pkg" ls -lR files
    return 1
}

log "fixtures into the app's external files dir"
root="/storage/emulated/0/Android/data/$pkg/files/fixtures"
adb shell mkdir -p "$root"
adb push "$media/." "$root/" > /dev/null
launch_with_hooks "$root"
walked=$(scanned_files)
if [[ "${walked:-0}" -ge "$media_files" ]]; then
    note "fixtures read from the external files dir ($walked files)"
else
    note "the app found ${walked:-0} of $media_files files in its external files dir; using its internal files dir"
    adb shell am force-stop "$pkg"
    adb shell pm clear "$pkg" > /dev/null # forget the root it could not read
    copy_fixtures_internal || { fail "fixtures could not be copied into the app"; exit 1; }
    root="/data/user/0/$pkg/files/fixtures"
    launch_with_hooks "$root"
    walked=$(scanned_files)
    if [[ "${walked:-0}" -lt "$media_files" ]]; then
        fail "the app found ${walked:-0} of $media_files files in $root"
        adb logcat -d | grep -E 'akroa\.' | tail -n 20
        exit 1
    fi
    note "fixtures read from $root ($walked files)"
fi

# (a) ------------------------------------------------------------------------
if wait_state 3 90; then
    pass "a: media session PLAYING after start ($(session_line | sed -E 's/^ +//'))"
else
    fail "a: media session not PLAYING within 90 s (state $(session_state))"
fi
sleep 3
if is_media_foreground; then
    pass "a: foreground service of type mediaPlayback ($(foreground_line | sed -E 's/^ +//' | cut -c1-160))"
else
    fail "a: no mediaPlayback foreground service"
fi
adb shell dumpsys activity services "$pkg" > "$out/dumpsys-services-playing.txt"

# AR-11: asked at the first play, while Akroa is on screen.
asked="$(adb logcat -d -s AkroaPlayback:I | grep -n -E 'state=playing|asking for POST_NOTIFICATIONS')"
first_play=$(grep -m 1 -E 'state=playing' <<< "$asked" | cut -d: -f1)
ask_line=$(grep -m 1 -E 'asking for POST' <<< "$asked" | cut -d: -f1)
focus="$(focused_window)"
if [[ -n "$ask_line" && -n "$first_play" && "$ask_line" -gt "$first_play" ]]; then
    note "AR-11: POST_NOTIFICATIONS requested after the first play (focus: ${focus//  /})"
else
    note "AR-11: no POST_NOTIFICATIONS request seen after the first play (focus: ${focus//  /})"
fi
shot 01-after-first-play
adb shell pm grant "$pkg" android.permission.POST_NOTIFICATIONS || true
if grep -qi 'permissioncontroller\|GrantPermissions' <<< "$focus"; then
    sleep 2 # answered: the dialog may be gone, and Back would then leave Akroa
    if grep -q 'GrantPermissions' <<< "$(focused_window)"; then
        adb shell input keyevent KEYCODE_BACK
    fi
fi
sleep 2
safe_area="$(adb logcat -d | grep -E 'Safe area' | sed -E 's/.*Safe area \(dp\)//' | tr -d '\r' | tr '\n' ';')"
note "insets (dp): ${safe_area:-no safe-area line logged}"
shot 02-app-playing
adb shell dumpsys notification --noredact | grep -A 60 "pkg=$pkg" > "$out/dumpsys-notification.txt" || true
if grep -q 'android.title=.*Smoke Test Book' "$out/dumpsys-notification.txt"; then
    pass "a: the notification names the book"
else
    fail "a: no notification that names the book"
fi

# (b) ------------------------------------------------------------------------
sleep 11 # let a periodic state refresh be logged
before=$(logged_position playing)
log "Home, screen off, 60 s (position before: ${before:-?})"
adb shell input keyevent KEYCODE_HOME
sleep 2
adb shell input keyevent KEYCODE_SLEEP
sleep 3
wakefulness="$(adb shell dumpsys power | grep -m 1 -E 'mWakefulness=' | tr -d ' \r')"
sleep 60
state_b=$(session_state)
after=$(logged_position playing)
if [[ "$state_b" == 3 && -n "$before" && -n "$after" && $((after - before)) -ge 40000 ]]; then
    pass "b: screen off ($wakefulness), app in background: PLAYING, position $before -> $after ms"
else
    fail "b: after 60 s screen off ($wakefulness): state $state_b, position ${before:-?} -> ${after:-?} ms"
fi
if is_media_foreground; then
    pass "b: foreground service still running with the screen off"
else
    fail "b: foreground service gone with the screen off"
fi

# (c) ------------------------------------------------------------------------
# With the screen off, a headset or Bluetooth key goes from the input policy
# straight to MediaSessionService; `cmd media_session dispatch` takes that
# path. `input keyevent` injects the key instead, and Android hands injected
# keys to the focused window, of which there is none with the screen off: it
# is reported here and checked below with the screen on.
dispatch() { adb shell cmd media_session dispatch "$1" > /dev/null; }
adb shell input keyevent KEYCODE_MEDIA_PAUSE
sleep 3
note "c: input keyevent KEYCODE_MEDIA_PAUSE with the screen off: state $(session_state) ($(focused_window | sed -E 's/^ +//'))"
if [[ "$(session_state)" == 2 ]]; then
    dispatch play
    wait_state 3 10
fi
dispatch pause
if wait_state 2 10; then
    pass "c: media key PAUSE, screen off -> PAUSED at $(session_position) ms"
else
    fail "c: media key PAUSE with the screen off did not pause (state $(session_state))"
fi
sleep 2
dispatch play
if wait_state 3 10; then
    pass "c: media key PLAY, screen off -> PLAYING at $(session_position) ms"
else
    fail "c: media key PLAY with the screen off did not resume (state $(session_state))"
fi
sleep 2
dispatch play-pause # LR-INT-6: one press toggles
if wait_state 2 10; then
    dispatch play-pause
    if wait_state 3 10; then
        pass "c: PLAY_PAUSE single press, screen off: PAUSED, then PLAYING"
    else
        fail "c: second PLAY_PAUSE press did not resume (state $(session_state))"
    fi
else
    fail "c: PLAY_PAUSE single press did not pause (state $(session_state))"
fi
sleep 11
hook_before=$(logged_position playing)
adb shell "cmd media_session dispatch headsethook; cmd media_session dispatch headsethook" > /dev/null 2>&1
sleep 3
hook_after=$(session_position)
note "LR-INT-6 double press (two HEADSETHOOK dispatches): state $(session_state), position ${hook_before:-?} -> ${hook_after:-?} ms (skip forward expected: +30 s), log: $(adb logcat -d -s AkroaPlayback:I | grep -E 'media button|command=' | tail -n 3 | sed -E 's/.*AkroaPlayback: //' | tr '\n' ' ')"

# Doze (reported only): forced deep idle for 20 s.
doze_before=$(logged_position playing)
adb shell dumpsys battery unplug
doze="$(adb shell dumpsys deviceidle force-idle | tr -d '\r')"
sleep 22
doze_after=$(logged_position playing)
note "doze: '$doze'; state $(session_state); position ${doze_before:-?} -> ${doze_after:-?} ms"
adb shell dumpsys deviceidle unforce > /dev/null
adb shell dumpsys battery reset

# Screen on, Akroa behind the launcher: injected keys reach the focused app,
# which hands media keys it does not use to the media session.
unlock
adb shell input keyevent KEYCODE_HOME
sleep 2
adb shell input keyevent KEYCODE_MEDIA_PAUSE
if wait_state 2 10; then
    pass "c: input keyevent KEYCODE_MEDIA_PAUSE (background) -> PAUSED at $(session_position) ms"
else
    fail "c: input keyevent KEYCODE_MEDIA_PAUSE did not pause (state $(session_state); $(focused_window | sed -E 's/^ +//'))"
fi
sleep 2
adb shell input keyevent KEYCODE_MEDIA_PLAY
if wait_state 3 10; then
    pass "c: input keyevent KEYCODE_MEDIA_PLAY (background) -> PLAYING at $(session_position) ms"
else
    fail "c: input keyevent KEYCODE_MEDIA_PLAY did not resume (state $(session_state))"
fi

# (d) ------------------------------------------------------------------------
sleep 12 # a periodic save (every 4 s) and a logged refresh
killed_at=$(logged_position playing)
log "force-stop while playing at ${killed_at:-?} ms"
adb shell am force-stop "$pkg"
sleep 2
adb logcat -d > "$out/logcat-before-force-stop.txt"
adb logcat -d -b crash > "$out/logcat-crash-1.txt" || true
adb logcat -c
unlock
adb shell am start -W -n "$pkg/$activity"
for ((i = 0; i < 30; i++)); do
    [[ -n "$(logged_position paused)" ]] && break
    sleep 1
done
sleep 5 # the book loads, then settles on the saved place
restored=$(logged_position paused)
state_d=$(session_state)
if [[ -n "$restored" && -n "$killed_at" && "$restored" -ge $((killed_at - 5000)) \
      && "$restored" -le $((killed_at + 20000)) ]]; then
    pass "d: relaunched PAUSED (session state $state_d) at $restored ms; was playing at $killed_at ms"
else
    fail "d: restored position ${restored:-none} vs ${killed_at:-?} ms before force-stop (state $state_d)"
fi
sleep 2
shot 03-after-relaunch

# (e) ------------------------------------------------------------------------
adb logcat -d > "$out/logcat-after-relaunch.txt"
adb logcat -d -b crash > "$out/logcat-crash-2.txt" || true
problems="$(cat "$out"/logcat-before-force-stop.txt "$out"/logcat-after-relaunch.txt \
               "$out"/logcat-crash-*.txt \
             | grep -E "ANR in $pkg|>>> $pkg <<<|Process: $pkg|$pkg.*(SIGSEGV|SIGABRT)" \
             | head -n 20)"
if [[ -z "$problems" ]]; then
    pass "e: no fatal exception, native crash or ANR in logcat"
else
    fail "e: logcat shows problems:"
    echo "$problems" | tee -a "$summary"
fi

adb shell dumpsys media_session > "$out/dumpsys-media-session.txt"

# (f) ------------------------------------------------------------------------
log "the released APK"
adb uninstall "$pkg" > /dev/null || true
adb logcat -c
if adb install "$release"; then
    data="/data/user/0/$pkg/files"
    adb shell "am start -W -n $pkg/$activity --es applicationArguments '--data-dir $data/elsewhere --route settings --screenshot $data/picture.png'"
    sleep 20
    if [[ -n "$(adb shell pidof "$pkg")" ]]; then
        pass "f: the released APK starts and keeps running"
    else
        fail "f: the released APK is not running 20 s after its start"
    fi
    shot 04-released-apk
    # Text size and motion follow the system (the job switches animations off).
    adb shell input keyevent KEYCODE_HOME
    adb shell settings put system font_scale 1.3
    sleep 2
    adb shell am start -W -n "$pkg/$activity" > /dev/null
    sleep 5
    asked="$(adb logcat -d | grep -E 'The system asks for' | tail -n 1 | sed -E 's/.*asks for: //')"
    if grep -q 'reduced motion true text scale 1.3' <<< "$asked"; then
        pass "f: follows the system: $asked"
    else
        fail "f: the system's text size or motion was not followed: ${asked:-nothing logged}"
    fi
    shot 05-larger-text
    adb shell settings put system font_scale 1.0
    if adb shell run-as "$pkg" true > /dev/null 2>&1; then
        fail "f: the released APK is debuggable (run-as works)"
    else
        pass "f: run-as is refused: not debuggable"
    fi
    adb root > /dev/null && adb wait-for-device # the emulator image allows it
    sleep 2
    files="$(adb shell ls "$data" | tr -d '\r' | tr '\n' ' ')"
    if grep -q 'akroa.sqlite' <<< "$files" && ! grep -qE 'elsewhere|picture' <<< "$files"; then
        pass "f: options in the intent are ignored (files: $files)"
    else
        fail "f: unexpected files in the app's folder: $files"
    fi
    adb logcat -d > "$out/logcat-released-apk.txt"
    if grep -qE "ANR in $pkg|>>> $pkg <<<|Process: $pkg|$pkg.*(SIGSEGV|SIGABRT)" "$out/logcat-released-apk.txt"; then
        fail "f: the released APK crashed or stopped responding"
    fi
else
    fail "f: the released APK cannot be installed"
fi
echo "--- Akroa's log lines (all of them are in the logcat artefacts)"
cat "$out"/logcat-before-force-stop.txt "$out"/logcat-after-relaunch.txt \
    | grep -E 'AkroaPlayback|AkroaStorage|Safe area|akroa\.|MediaSessionService|MediaSessionStack' \
    | cut -c1-220 | tail -n 80
grep -E 'Media button session|media button receiver|Sessions Stack' -A 1 "$out/dumpsys-media-session.txt" | head -n 8
echo
cat "$summary"
[[ "$failures" -eq 0 ]]
