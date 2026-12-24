# Handoff: `modules/playback`

Builds and tests alone: `-DAKROA_MODULES=playback`; real-audio tests carry the label `multimedia`.

## Public API (`include/akroa/playback/`)
| Class | Role |
|-------|------|
| `AudioEngine` | Seam (ADR-009): plays **one stream**; load/play/pause/stop/seek/rate/volume, state, buffering, end-of-stream, `akroa::Error`, `capabilities()` (rate range, `PitchHandling`, device input, `prepareNext`). |
| `QtMultimediaEngine` | `AudioEngine` on `QMediaPlayer`; URL via `MediaOpener::directUrl()`, else `open()` + `setSourceDevice()`. Hides the backend quirks listed below. |
| `PlayerController` | One book = one global timeline: resume, track advance, finish-once, seek/skip/chapters, undo, speed, sleep timer, interruptions, `NowPlaying`/`PlaybackSnapshot`. |
| `ProgressTracker` | The only writer of `Progress`/`ListeningEvent`: cadence + immediate saves, retry, stale-tick rejection. |
| `PlaybackConfig` | Every tunable; the module reads no settings. `testing/` (lib `akroa::playback_testing`): fake engine, `ManualClock`, `InMemoryProgressStore`, `FileMediaOpener`. |

## Wiring (app composition root, GUI thread)
```cpp
auto engine  = std::make_unique<QtMultimediaEngine>(*mediaOpener);          // containers
auto tracker = std::make_unique<ProgressTracker>(*progressStore, *clock);     // storage
auto player  = std::make_unique<PlayerController>(*engine, *tracker, *clock); // destroy first
player->setConfig(playbackConfigFromSettings());
connect(player, &PlayerController::nowPlayingChanged, session, &MediaSession::setNowPlaying);
connect(player, &PlayerController::snapshotChanged,  session, &MediaSession::setPlaybackState);
connect(session, &MediaSession::togglePlayPauseRequested, player, &PlayerController::toggle); // play/pause/stop alike
connect(session, &MediaSession::nextRequested,     player, &PlayerController::skipForward);  // LR-INT-6 default
connect(session, &MediaSession::previousRequested, player, &PlayerController::skipBack);
connect(session, &MediaSession::seekRequested,  player, &PlayerController::seek);
connect(session, &MediaSession::speedRequested, player, &PlayerController::setSpeed);
connect(session, &MediaSession::interruptionBegan, player, &PlayerController::beginInterruption);
connect(session, &MediaSession::interruptionEnded, player, &PlayerController::endInterruption);
connect(session, &MediaSession::becomingNoisy,     player, &PlayerController::audioBecomingNoisy);
connect(player, &PlayerController::sleepTimerFired, …store the SleepTimer bookmarks…);
connect(player, &PlayerController::trackDurationLearned, …persist Track::durationMs…);
connect(tracker, &ProgressTracker::saveFailed, …one notice…);  // also: bookFinished → OB-17 prompt
// Android onPause / aboutToQuit: player->flush();   Mark (un)finished for the loaded book: tracker->markFinished(false)
```

Remote tracks (`MediaLocator::isRemote()`) are not given to the engine before `play()`: loading a book, seeking and
changing chapters while paused only move the position.

## State machine
No book → `load()` → **paused** at the resolved position (engine *Loading* until the stream is ready) →
`play()` → **playing** (may be *buffering*/*loading* while a track opens; track ends chain to the next
track with the global position held monotonic) → `pause()`, interruption, sleep timer or **error**
(position kept; `skipFailedTrack()` or `play()` to retry) → paused. End of the last track → paused
**at the end**, finished once, sleep timer cleared; `play()` there = re-listen from 0:00 with undo.

## `PlaybackConfig` defaults (rationale: `listener-requirements.md` ids)
- Skip 30 s fwd / 15 s back (LR-PLY-1); previous-chapter restarts if > 3 s in; seeks never land in the last 5 s (≤ ¼ book) so a slip cannot end a book.
- Speed: default 1.0, per book in `Progress.speed` (LR-RES-16), 0.5–4.0 ∩ engine range, 0.05 grid (LR-PLY-2).
- Smart rewind (LR-RES-6): < 10 s → 0, ≥ 10 s → 3 s, ≥ 1 min → 10 s, ≥ 10 min → 20 s, ≥ 1 h → 30 s, ≥ 1 day → 60 s; applied on resume, never after a seek while paused, never past the previous resume point; crosses files; `rewindStaysInChapter=false`. Modes Off/Fixed(10 s)/Smart.
- Finished rule (LR-RES-9): end of last track **after ≥ 10 s heard since the last jump**, or pause/stop/leave with ≤ 60 s left (capped at 10 % of the book) after ≥ 10 s heard since a jump *and* since opening. Seek-then-undo never finishes.
- Finished books reopen at 0:00 as a re-listen with undo (LR-RES-12); status returns to InProgress after 10 s heard; a `Restarted` event is written.
- Undo (LR-RES-7): jumps ≥ 5 s; presses within 3 s are one jump; offer lapses after 60 s wall or 30 s heard; history of 20 (in memory).
- Saves every 4 s while playing (LR-RES-1 ≤ 5 s) and at once on pause/stop/seek/track/speed/sleep/finish/switch/`flush()`; failed saves retried every 1 s. "Started"/`lastPlayedAt` only after 10 s heard (LR-RES-8/15).
- Sleep: fade 30 s (LR-SLP-3); counts playing wall time, holds while paused/buffering; fires → pause, gain back to 100 %, bookmarks at stop + set positions (LR-SLP-5); Play within 2 min restarts the same timer from where the fade began (LR-SLP-4); extra rewind after sleep 0.
- Interruptions: resume only if the interruption paused us, the listener did not pause meanwhile and it lasted ≤ 30 min, rewinding ≥ 3 s (LR-INT-1/2); duck → **Pause** (LR-INT-2; LowerVolume = 0.25, KeepPlaying); becoming noisy pauses for good (LR-INT-4); an alarm never undoes a sleep stop.

## Backend differences measured (Qt 6.4.2, this sandbox, fixtures)
| | GStreamer (6.4 default) | FFmpeg (6.4 preview; ADR-024 target) |
|-|-|-|
| Rate set before load | ignored (4 s file took 4.1 s at "2×"); **also lost on every source change** while `playbackRate()` still says 2 | ignored (positions at 1×) |
| Fix in engine | re-apply after `LoadedMedia`, bouncing through 1.0 | same |
| Effective 2× after fix | 4075 ms file in 2058 ms; whole 9.2 s book in 4.96 s (1.85× incl. 3 opens) | audio really 2× (tone 660 → 1320 Hz) but reported position runs 1.1–1.4× then jumps at EndOfMedia; ~1 s stall at each track start; book in 6.84 s (1.34×) |
| Pitch | resampled (2× = 1324 Hz, 1.5× = 988, 0.75× = 496) | resampled, same figures |
| Position cadence | steady 100 ms | ~100 ms with 300–500 ms gaps |
| `setPosition` before ready | ignored → engine applies it when ready | works |
| Duration | decoder value at load (2063/3056/4075 vs tag 2/3/4 s; M4B 6000) | same |
| Missing file | `ResourceError` + `InvalidMedia` | `ResourceError` **then Loaded/Buffered statuses** |
| Text / JPEG | error / reaches EndOfMedia after 27 ms, no error | error / "loaded" forever, `hasAudio=false` |
| `setSourceDevice` (QFile, `akroa:///name.ext` hint) | mp3 ok | mp3, m4b ok (also without hint) |
| No audio device | plays (position advances) | **segfault** in its render thread |

The engine turns every failure row into one `errorOccurred` and on Qt < 6.5 refuses FFmpeg without an
output device. The FFmpeg ctest run skips itself without an audio device (9/9 with a PulseAudio null sink).
Pitch-preserving speed needs Qt ≥ 6.9 FFmpeg (6.10+: guarded `setPitchCompensation(true)`); `capabilities().pitch` tells the UI.

## Another engine / gapless
Subclass `AudioEngine`, honour the contract in its header (async-safe, monotonic position, 4 Hz
ticks, one error per stream, rate/volume survive `load()`), run `tst_playercontroller` against it by
swapping the fake. True gapless: implement `prepareNext()` (the controller already calls it after
every track load) to pre-open/decode the next stream and switch on end-of-stream within the engine,
then report the new stream through the normal signals; set `capabilities().preparesNext`.

## Not done yet (stated plainly)
- Gapless/pre-loading (`prepareNext` is a no-op); LR-PLY-9 ≤ 250 ms is **not met** on 6.4 FFmpeg (~1 s).
- Network streams: buffering is reported, but no stall timeout/backoff retry; a failed stream stops with an error.
- LR-RES-5 "file holding the position gone → next surviving file + notice" (needs core change 2).
- Position history is per session (Seeked events are stored); LR-RES-19 furthest-point offer is app/UI work (`furthestPositionMs` is kept).
- Only a short seeded property test (600 steps); no ASan run yet (PM); pitch unverified on release Qt.

## Requests for `core`
1. `BookTimeline::resolve()` loses the offset in tracks whose duration is unknown (0): return a `TrackPosition` (or keep the offset) so such books resume correctly.
2. Have `resolve()` report which rule matched (fingerprint / pair / global) so the player can tell the listener when it fell back.
3. `PlaybackSnapshot`: add sleep-timer remaining and chapter start/duration (LR-INT-7 scrubber scope on the lock screen).
