# Dogear — listener requirements

Proposal from the listener panel to the PM. Extends `owner-brief.md` (OB-1..OB-22); items that refine an owner item cite its OB id instead of restating it.
**Panel:** COM commuter (Android phone; bus, walking, car Bluetooth; one hand, glances, interruptions) · BED bedtime listener · LVX LibriVox/public-domain fan on patchy mobile data · COL collector (~2,000 books on laptop/NAS: folders, single-file M4B, never-unpacked ZIP/RAR; reorganises) · PAR parent (children's series, shared tablet) · LOV low-vision listener (screen reader, large text, high contrast, keyboard).
**Conventions:** Must = not shippable without; Should = expected of a good player, schedule early; Could = valued, deferrable. *Content time* is position in the recording; *wall time* is real time (they differ when speed ≠ 1×). Status words match core: Not started / In progress / Finished. Budgets marked † are panel proposals to be validated on reference hardware chosen by the build team. `[Sn]` points to §10 Sources.

## 1. What the owner's list is missing (ranked)

1. **Background playback with lock-screen, notification and headset control that survives the OS** (COM, BED, LOV) — table stakes on Android and absent from the list; OS battery managers silently stop players. → LR-INT-6..8, LR-RES-21
2. **Interruption rules for spoken word** (COM) — pause, don't duck, under navigation prompts; calls; unplug/Bluetooth loss; never play uninvited. → LR-INT-1..5, 9
3. **Sleep timer with fade, extend-without-looking and next-day recovery** (BED, PAR) — the most-used control after play/pause, and the main way listeners lose their place. → LR-SLP-1..9
4. **Measurable position-safety guarantees** (all) — OB-5 says "super-robust" but not when position is written, how much may be lost on a kill, or that errors may never reset it. → LR-RES-1..3
5. **Smart auto-rewind after a pause, and undo for every jump** (COM, BED) — recap scaled to time away; one tap back after a pocket-scrub or a car's "next" button. → LR-RES-6, 7
6. **Chapters as a first-class concept** (all) — embedded M4B/MP3 chapters, file-per-chapter, number-aware ordering; the list never mentions chapters. → LR-CHB-1..4
7. **Exact "finished" semantics, Continue-listening shelf, set-aside, re-listen record** (all) — absolute-time threshold, never a percentage. → LR-RES-8..15, 17
8. **Accessibility beyond themes** (LOV) — screen reader, 200 % text, contrast, full keyboard, seeking without dragging. → LR-THM-2..9
9. **Offline storage is not deletion** (COL) — an unmounted NAS or removed SD card must not raise the OB-10 "gone" prompt for 1,500 books. → LR-MIS-1, 2, 9
10. **Book detection the user can correct; several and nested library folders** (COL) — split/merge when the folder heuristic is wrong. → LR-LIB-1, 2
11. **"Remove from library" never deletes files** (COL, PAR) — and no delete-from-disk action at all for the user's own files. → LR-LIB-3
12. **Backup/restore plus automatic internal safety copies** (all) — the listening record is the one thing that cannot be re-downloaded. → LR-REL-2, 3
13. **Download etiquette** (LVX) — unmetered by default, size shown first, resumable, play while downloading, storage visible. → LR-DSC-3..6
14. **Bookmarks with notes** (BED, LOV, COM) → LR-CHB-5, 6
15. **Large-library performance: non-blocking incremental scans, instant search** (COL) → LR-LIB-4, 6, 8; LR-MIS-6
16. **Per-book speed (pitch-preserved, to 4×) and volume boost/levelling** (LVX, LOV) — multi-reader recordings vary; screen-reader users listen fast. → LR-RES-16; LR-PLY-2, 7
17. **Metadata provenance** (COL) — user edits always win, narrator ≠ author, wrong matches reversible. → LR-MET-1..4
18. **Kids mode for shared tablets** (PAR) — locked, picture-led shelf; children cannot delete, download or reach settings. → LR-LIB-13, 14; LR-SER-5
19. **Archive practicality** (COL) — solid, split, nested and encrypted archives; seek-time budgets. OB-13 says "all kinds" but not what happens when random access is slow. → LR-REL-5
20. **Desktop integration** (COL, LOV) — media keys/MPRIS/SMTC, drag-and-drop, single instance, suspend handling. → LR-PLT-7..10
21. **Driving mode now, Android Auto later** (COM) → LR-INT-10, 11
22. **Stated privacy stance** (all) — no account, no telemetry, offline switch, opt-in lookups. → LR-PRV-1..4
23. **Honest first run, empty states and specific errors** (all) → LR-FRU-1..7

## 2. Evidence from existing players

| Pattern in reviews, trackers and feature lists (paraphrased) | Sources | Drives |
|---|---|---|
| Place lost after app kill/close; long books wrongly flagged complete; long files reset to start | S7 S14 S17 S19 | LR-RES-1..3, 9 |
| Multi-file books resume in the wrong track/time; finished books stuck in "continue" | S15 | LR-RES-5, 9, 15 |
| Sleep timer fails to stop; volume stays low after an extend; end-of-chapter ignores speed; auto timer fires outside its window | S19 S8 S9 | LR-SLP-2, 3, 6, 7 |
| Praised: fade, shake to extend, stop at chapter end, auto-rewind, return after an accidental jump, per-book progress and speed, started/finished shelves | S1 S3 S5 S6 S28 | LR-SLP-1..4; LR-RES-6, 7, 14, 16 |
| Ducking under navigation costs seconds per prompt; listeners ask for pause plus short rewind; platform guidance says speech apps should pause | S16 S17 S18 | LR-INT-2 |
| Playback starts by itself on car/headset connect; car screen restarts a book from zero | S19 S20 | LR-INT-5, 9; LR-RES-21 |
| Headset cannot resume after a short pause; skip gesture leaves playback paused; a separate utility exists only to rewind from a headset | S23 S26 S31 | LR-INT-6 |
| Vendor battery managers stop background audio | S7 S25 | LR-INT-8 |
| "Remove from library" deleted the files | S10 | LR-LIB-3 |
| Single-file books in one folder merged into one; sub-folder of an added folder cannot be added; two roots under one parent give wrong paths; rigid one-subfolder-per-book layout with manual update | S2 S12 S3 S4 | LR-LIB-1, 2, 4 |
| M4B/M4A chapters not shown; multi-part books load wrongly; a corrupt image blocks start-up; author and reader swapped | S11 S13 | LR-CHB-1; LR-MET-4, 6; LR-REL-4 |
| Settings sprawl (sleep options over a screen; chapter navigation hidden behind a setting) | S5 | LR-SET-1, 2 |
| Screen reader: unlabelled buttons, awkward list scrolling, focus traps. Good practice: labels everywhere, font-scale and contrast testing, custom actions, haptics | S21 S22 | LR-THM-4, 5, 9 |
| Wi-Fi-only download switch; offline listening; dependence on a single catalogue host | S24 S30 | LR-DSC-4, 8, 10 |
| Car mode, configurable skip intervals, chapter-versus-total progress are valued | S28 S29 | LR-INT-10; LR-PLY-1, 3 |

## 3. Requirements catalogue

### 3.1 Resume & progress (RES) — refines OB-5

- **LR-RES-1 · Must** — Position is written durably on every pause, stop, seek, chapter/track change, speed change, sleep-timer stop, audio-focus loss, output-device change, book switch, app backgrounding and quit, and at least every 5 s of wall time while playing.
  - Given a book playing at content position P, When the process is killed without warning (force stop, OS kill, battery death) and the app is relaunched, Then the book resumes at p with p ≤ P and P − p ≤ 5 s × speed.
  - Given any listed event, When it occurs, Then the stored position equals the position at the event within 1 s.
- **LR-RES-2 · Must** — Saving is atomic: an interrupted write leaves the previous or the new state, never a corrupt or empty one.
  - Given power is cut at an arbitrary byte of a save (fault injection), When the app restarts, Then the store opens without repair prompts and every book has its previous or its new position.
- **LR-RES-3 · Must** — An error never resets or loses a position; only an explicit Restart (LR-RES-12) sets it to 0:00.
  - Given a book at 3:12:40 whose files are unreadable (storage offline, permission lost, decode error), When the user tries to play it, Then a message explains, the saved position stays 3:12:40, and Continue resumes there once the files are readable.
- **LR-RES-4 · Must** — One action continues the last book: on launch the most recently played In-progress book is offered with a Continue control; the app never starts audio by itself.
  - Given the last session ended in book A, When the app is cold-started and Continue is activated, Then A's audio starts within 2 s† (local file), 4 s† (inside an archive, LR-REL-5) or 6 s† (network share) with no further input.
  - Given a cold start, When no control is activated, Then no audio plays.
- **LR-RES-5 · Must** — Resume lands in the right file of a multi-file book, found by track identity and offset, not list index.
  - Given a 40-file book paused in file 17 at 03:20, When the app is restarted and Continue is activated, Then playback is in file 17 at 03:20 minus auto-rewind and book elapsed = Σ durations(1..16) + offset.
  - Given files are then renamed, or a file is added or removed elsewhere in the book, When the book is next opened, Then playback resumes at the same audio content.
  - Given the file holding the position has gone, When the book is opened, Then playback is placed at the start of the next surviving file and a notice says which part is missing.
- **LR-RES-6 · Must** — Auto-rewind on resume, scaled by pause length (content time; default mode Smart): < 10 s → 0; 10 s–1 min → 3 s; 1–10 min → 10 s; 10 min–1 h → 20 s; 1 h–1 day → 30 s; > 1 day → 60 s. Applied when playback resumes, not when it pauses; crosses file and chapter boundaries; clamps at book start; skipped if the user seeked while paused; repeated resumes never walk backwards past the previous resume point. Modes: Smart / Fixed / Off.
  - Given a pause of 4 s, When resumed, Then playback starts at the pause position.
  - Given a pause of 30 min at P, When resumed, Then playback starts at P − 20 s.
  - Given a pause of 2 h at 0:05 into file 9, When resumed, Then playback starts 25 s before the end of file 8.
  - Given three resume/pause cycles each > 10 min apart with < 5 s heard in between, When resumed a fourth time, Then the start position is not earlier than the first resume's start position.
- **LR-RES-7 · Must** — Every jump is undoable. A scrub, chapter/track jump, bookmark jump, restart or burst of skip presses records its origin in a per-book position history (last 20, with wall-clock time) and shows "Back to h:mm:ss" for ≥ 10 s (until dismissed when a screen reader is running).
  - Given playback at 2:14:05, When the scrubber is dragged to 6:40:00 and released, Then an undo control naming 2:14:05 is shown, and activating it returns to exactly 2:14:05 with no auto-rewind.
  - Given the undo control has gone, When position history is opened, Then 2:14:05 is listed and selectable.
  - Given a seek made from the lock screen, notification, headset or car, When the app is opened, Then the same history entry exists.
- **LR-RES-8 · Must** — Status model: Not started → In progress after 10 s of cumulative playback; In progress → Finished per LR-RES-9; any status can be set by hand (LR-RES-10). Position is saved in every status.
  - Given a Not-started book, When it is played for 5 s and stopped, Then it stays Not started, does not join Continue listening, and its position is kept.
- **LR-RES-9 · Must** — A book is Finished when (a) playback runs to the end of the last track, or (b) playback is paused, stopped or switched away with ≤ 60 s of content left (finish threshold: absolute time, never a percentage). A seek alone never finishes a book. On finishing: finish date recorded, finish count +1 (once per listen-through), book leaves Continue listening; bookmarks and history are kept.
  - Given a 40 h book, When it is paused with 90 min left, Then it is In progress and resumes at that position.
  - Given end credits with 45 s left, When the listener pauses, later resumes and plays to the end, Then the book is Finished and the finish count has risen by exactly 1.
  - Given the user scrubs to 20 s before the end and immediately uses Undo, Then the status is unchanged.
- **LR-RES-10 · Must** — Mark finished / mark unfinished by hand, singly or for a multi-selection, both undoable. Marking finished keeps the last position so that marking unfinished restores it.
  - Given a book In progress at 4:10:00, When it is marked Finished and then Unfinished, Then it is In progress at 4:10:00 with its original finish count.
  - Given 300 selected Not-started books, When Mark finished is applied, Then all 300 are Finished with positions unchanged, and one Undo reverts all.
- **LR-RES-11 · Should** — Set aside: hides an In-progress book from Continue listening without changing its position or history; reversible; filterable.
  - Given a book set aside at 1:20:00, When it is later played from the library, Then it resumes at 1:20:00 minus auto-rewind and returns to Continue listening.
- **LR-RES-12 · Must** — Restart from the beginning keeps history: position → 0:00; finish count and dates, bookmarks, listening history and furthest point are retained; the pre-restart position goes to position history.
  - Given a book finished once with 3 bookmarks, When Restart is chosen, Then position is 0:00, finish count is 1, 3 bookmarks remain, and Undo restores the previous position and status.
  - Given a Finished book, When Play is activated, Then it starts from 0:00 as a re-listen and shows an Undo.
- **LR-RES-13 · Should** — Re-listen record: details show the started date, each finish date and "Finished n×".
  - Given a book finished twice, When its details are opened, Then both finish dates and "Finished 2×" are shown.
- **LR-RES-14 · Must** — Any number of books can be in progress, each with independent position, speed, bookmarks and history; switching saves the outgoing book and changes nothing in the others.
  - Given A at 1:00:00 (1.5×) and B at 0:20:00 (1.0×), When A is played for 4 min of wall time and the user switches to B, Then B resumes at 0:20:00 minus auto-rewind at 1.0× and A is stored at 1:06:00 ± 1 s.
- **LR-RES-15 · Must** — Continue listening shelf: In-progress books not set aside, most recently played first, where "played" means ≥ 10 s of playback (opening details or a stray tap does not reorder). Each entry shows cover, title, progress and time left at that book's speed. The launch-time Continue control (LR-RES-4) is the first entry.
  - Given A played yesterday, B today and C last week, Then the order is B, A, C.
  - Given that order, When A's details are opened and closed without playing, Then the order is unchanged.
  - Given B becomes Finished, Then B leaves the shelf (and LR-SER-4 applies if B has a successor).
- **LR-RES-16 · Must** — Speed is per book by default; new books start at the default speed (1.0×); an option makes speed global. Time-left displays use the effective speed.
  - Given default 1.0× and book A set to 1.4×, When never-played book B starts, Then B plays at 1.0×; When A is resumed, Then A plays at 1.4×.
- **LR-RES-17 · Must** — At the end of a book playback stops (no loop, no unrelated book), the book becomes Finished, any sleep timer is cleared and a next-in-series offer appears if one exists (OB-17, LR-SER-3). Autoplay of the next book is a separate opt-in and never fires while a sleep timer is running.
  - Given the last track ends with autoplay off, Then audio stops and the player and notification show the finished state with Restart and, if applicable, Play next.
  - Given autoplay on and a sleep timer running, When the book ends, Then nothing further plays.
- **LR-RES-18 · Must** — State follows a moved or renamed book (OB-11): position, status, speed, bookmarks, history and metadata edits survive with no user action.
  - Given a book at 2:00:00 with 2 bookmarks in /A/Unsorted/X, When the folder is moved to /A/Author/X and the library is rescanned, Then exactly one entry exists for it, at 2:00:00 with 2 bookmarks.
  - Given the same move, When Continue is activated before any rescan, Then the app looks for the book under the known library folders before reporting it missing.
- **LR-RES-19 · Should** — Furthest point: the furthest position reached by playback is kept; when the current position is > 5 min behind it, the player offers "Jump to furthest point".
  - Given furthest 7:02:11 and current 6:10:00, When the player is opened, Then a one-action, undoable jump to 7:02:11 is offered.
- **LR-RES-20 · Should** — Listening sessions per book are browsable (date, start and end positions, duration); choosing one jumps there (undoable).
  - Given listening on Tuesday night from 3:00:00 to 3:25:00, When history is opened on Thursday, Then that session is listed with both positions.
- **LR-RES-21 · Must** — Every entry point resumes identically — in-app Continue, notification, lock screen, headset button, Bluetooth/car play command, Android Auto, widget, desktop media key: same book, same saved position, same auto-rewind, even when the app process was not running.
  - Given the app process is not running and the last book is A at P, When a Bluetooth play command arrives, Then A plays from P minus auto-rewind within 3 s† — never from 0:00, never another book.

### 3.2 Player controls (PLY) — refines OB-2, OB-6

- **LR-PLY-1 · Must** — Transport: play/pause, skip back (default 15 s), skip forward (default 30 s), previous/next chapter. Controls respond within 100 ms; rapid presses accumulate.
  - Given playback, When skip back is pressed 3 times within 2 s, Then position moves back 45 s, audio continues and one position-history entry is created.
- **LR-PLY-2 · Must** — Speed 0.5×–4.0× in 0.05 steps, pitch-preserved, with editable quick presets; changing speed causes no gap > 200 ms and no position change.
  - Given 1.0×, When speed is set to 1.75×, Then the pitch of a reference tone stays within ±2 % and time-left displays update within 1 s.
- **LR-PLY-3 · Must** — Safe scrubbing: the scrubber covers the current chapter by default (whole-book progress shown separately); dragging previews target time and chapter; the seek happens on release; dragging away or Esc cancels.
  - Given a 30 h book with 60 chapters, When the scrubber is dragged end to end, Then the position stays within the current chapter.
  - Given a drag in progress, When it is cancelled, Then position and audio are unchanged.
- **LR-PLY-4 · Must** — Time display: elapsed and remaining for the chapter and for the book; remaining is speed-adjusted (switchable); long books show h:mm:ss.
  - Given 2 h of content left at 2.0×, Then time left reads 1:00:00, and 2:00:00 when speed adjustment is turned off.
- **LR-PLY-5 · Must** — Uncluttered player: cover, title, chapter name, scrubber, the five transport controls and four secondary actions (speed, sleep timer, chapters, bookmark). Everything else sits under one More menu.
  - Given the player on a 360×640 dp screen at 100 % text, Then all of the above are visible without scrolling and no other controls are shown.
- **LR-PLY-6 · Must** — Mini-player on every library, catalogue and settings screen: title, progress, play/pause, skip back; expands to the full player.
  - Given a book is loaded, When any non-player screen is shown, Then play/pause is reachable in one action.
- **LR-PLY-7 · Should** — Volume boost (per book, up to +12 dB, limited so it never clips) and optional loudness levelling across tracks for unevenly recorded books.
  - Given a book whose tracks differ by 10 LU, When levelling is on, Then successive tracks play within ±2 LU of each other.
- **LR-PLY-8 · Should** — Mono down-mix and left/right balance (one-earbud and asymmetric-hearing listeners).
  - Given a stereo file with speech only in the left channel, When mono is on, Then speech is equally loud in both channels.
- **LR-PLY-9 · Must** — Seamless file transitions in multi-file books: no click, gap ≤ 250 ms†, notification and lock screen update in place.
  - Given a sentence spanning two files, When playback crosses the boundary, Then inserted silence is ≤ 250 ms and the notification is not removed and re-posted.
- **LR-PLY-10 · Must** — Accurate seeking in long files (VBR MP3 without an index, 20 h M4B, Opus): audio heard matches the displayed position within ±2 s; seeks complete within 1 s† on local storage.
  - Given a 12 h VBR MP3, When the app seeks to 6:00:00, Then the audio matches reference position 6:00:00 ± 2 s, and still does after an app restart and resume.
- **LR-PLY-11 · Must** — Formats (refines OB-2): MP3, AAC in M4B/M4A/MP4, Opus, Ogg Vorbis, FLAC and WAV play on all three platforms; other formats play where the platform can decode them; a file that cannot be played is named as such (LR-FRU-7).
  - Given the format fixture set, When each file is opened on Android, Linux and Windows, Then every must-play format plays, seeks and reports the correct duration ± 1 s.
- **LR-PLY-12 · Could** — Skip silence; optional touch gestures (swipe or double-tap to skip), off by default.
  - Given gestures are off, When the cover is swiped or double-tapped, Then position does not change.

### 3.3 Sleep timer (SLP)

- **LR-SLP-1 · Must** — Set in ≤ 2 actions from the player: presets 5/10/15/30/45/60 min, custom, end of chapter; the last-used choice is offered first. The countdown measures playing time (it holds while paused) and is independent of speed.
  - Given the player at 1.5×, When Sleep → 30 min is chosen, Then playback pauses after 30 min ± 1 s of playing wall time and a countdown is visible in player and notification.
- **LR-SLP-2 · Must** — Fires reliably with the screen off, the app in the background and the device in power-saving idle.
  - Given a timer set and the device idle with the screen off throughout, When the timer expires, Then playback is paused within 2 s and the position is saved.
- **LR-SLP-3 · Must** — Fade-out over the last 30 s (0–60 s configurable); gain is always restored.
  - Given a fade in progress, When the timer is extended or cancelled, Then gain returns to 100 % within 1 s.
  - Given the timer fired after a fade, When playback is next started by any means, Then gain is 100 %.
- **LR-SLP-4 · Must** — Extend without looking: during the fade and for 2 min after it fires, a shake (on by default; armed only while a timer is running or just fired) or any play/media-button press restarts the timer for the same duration and resumes from where the fade began.
  - Given the timer fired 40 s ago, When the phone is shaken, Then playback resumes from the content position where the fade began, a new timer of the same length runs, and a short haptic confirms.
  - Given no timer is set or recently fired, When the phone is shaken, Then nothing happens.
- **LR-SLP-5 · Must** — Next-day recovery: when the timer stops playback the app records automatic sleep marks at (a) the stop position and (b) the position when the timer was last set or extended. On the next resume the player offers both as one-action jumps; plain Play resumes at the stop position with normal auto-rewind.
  - Given a 30 min timer set at 2:11:10 that fired at 2:41:10, When the player is next opened, Then "where it stopped (2:41:10)" and "when you set the timer (2:11:10)" are offered with chapter names, both appear among the bookmarks as sleep marks, and either jump is undoable.
- **LR-SLP-6 · Must** — End-of-chapter mode honours real chapter boundaries (embedded or per-file) and speed, leaving the position at the first moment of the next chapter.
  - Given 9 min of chapter content left at 1.5×, When End of chapter is set, Then playback pauses about 6 min later at the boundary ± 0.5 s.
  - Given a book without chapters, Then the option is disabled with a one-line reason.
- **LR-SLP-7 · Should** — Bedtime timer: if playback is started inside a user-set window (off by default; e.g. 22:00–06:00) the default timer starts by itself; "Not tonight" disables it until the next day; it never starts outside the window.
  - Given a 22:00–06:00 window, When playback starts at 21:30 and runs past 22:00, Then no timer starts until playback is next started inside the window.
- **LR-SLP-8 · Must** — Visible and cancellable: remaining time in player and notification, cancel in one action, state exposed to screen readers ("Sleep timer, 12 minutes left").
  - Given a running timer, When Cancel is activated, Then the timer is cleared, gain is 100 % and playback continues.
- **LR-SLP-9 · Should** — Night look: while a timer runs the player can dim to a near-black screen with two large targets (extend, pause); no bright surface appears in any dark theme.
  - Given a dark theme and a running timer, When any dialog or sheet opens, Then its background stays within the theme's dark range.
- **LR-SLP-10 · Could** — Stop after N chapters; motion-based "still awake?" auto-pause.
  - Given "after 2 chapters", When the second chapter boundary is reached, Then playback pauses as in LR-SLP-6.

### 3.4 Chapters & bookmarks (CHB)

- **LR-CHB-1 · Must** — Chapters come from embedded chapter tables (MP4/M4B chapter lists and chapter tracks, ID3v2 chapter frames, Vorbis/Opus/FLAC chapter comments), cue sheets beside the audio, and otherwise one chapter per file (title tag, else a cleaned filename). Files that themselves hold chapters are flattened into one list.
  - Given an M4B with 42 embedded chapters, When opened, Then 42 chapters are listed with names and start times within ±1 s of the file's table.
  - Given a 30-file MP3 folder with no chapter tags, Then 30 chapters are listed in playing order.
- **LR-CHB-2 · Must** — Playing order for multi-file books: complete, unique disc/track tags win; otherwise number-aware filename order, with disc subfolders (CD1, Disc 2 …) in number-aware order. The user can reorder; the order is stored by the app, not in the files.
  - Given untagged files 1.mp3 … 12.mp3, Then the order is 1, 2, …, 12 (not 1, 10, 11, 12, 2).
  - Given a manual reorder, When the library is rescanned or the book moved, Then the manual order persists.
- **LR-CHB-3 · Must** — Chapter list in one action from the player: current chapter highlighted and in view, each with duration and played state; choosing one jumps there (undoable).
  - Given chapter 31 of 60 is playing, When the list is opened, Then chapter 31 is visible and marked current without scrolling.
- **LR-CHB-4 · Must** — Previous-chapter goes to the start of the current chapter if more than 3 s in, otherwise to the previous chapter; next-chapter goes to the next start; both undoable (LR-RES-7).
  - Given 5:00 into chapter 7, When previous-chapter is pressed, Then position is 0:00 of chapter 7; pressed again within 3 s, Then 0:00 of chapter 6.
- **LR-CHB-5 · Must** — Bookmarks: one action adds a bookmark at the current position with no dialog; a note can be added later. The list shows position, chapter, date and note; jump (undoable), edit, delete (undoable).
  - Given playback at 1:02:03, When Bookmark is pressed, Then a bookmark at 1:02:03 ± 1 s exists and playback was not interrupted.
- **LR-CHB-6 · Should** — Bookmarks survive move/rename, restart, finish and backup/restore, and can be exported as text or CSV to a user-chosen place.
  - Given 3 bookmarks, When the book is relocated and rescanned, Then the same 3 bookmarks exist at the same positions.
- **LR-CHB-7 · Should** — Multi-reader recordings show the reader per chapter where the source provides it.
  - Given a collaborative recording with per-section readers in its catalogue data, Then each chapter row names its reader.
- **LR-CHB-8 · Could** — Long files without chapters can get generated markers at a fixed interval, labelled as generated.
  - Given a 12 h single file without chapters and markers every 30 min, Then 24 generated entries are listed.

### 3.5 Library & navigation (LIB) — refines OB-1, OB-16

- **LR-LIB-1 · Must** — Book detection (OB-1) with correction. Defaults: a folder of audio files is one book; disc subfolders merge into their parent; a folder holding only subfolders is a grouping; an archive behaves as a folder (OB-13); several single-file books in one folder (e.g. several M4Bs, or files with different album tags) are several books. The user can Split, Merge or "Treat as one book"; corrections persist across rescans and moves.
  - Given Author/Book1.m4b, Book2.m4b, Book3.m4b, When scanned, Then three books are listed, not one book with three chapters.
  - Given a wrongly merged book, When Split is applied, Then separate books exist, each keeping any position that fell inside its files, and a rescan does not re-merge them.
- **LR-LIB-2 · Must** — Several library folders; folders may nest or overlap without creating duplicates; a single book (folder, file or archive) can be added or just played without adding its parent ("Open with", drag-and-drop).
  - Given library folders /A and /A/Kids, When scanned, Then each book appears once.
- **LR-LIB-3 · Must** — Remove from library never touches files (OB-14): it hides the book (ignore list, reversible) and asks whether to keep its listening record (default keep, OB-10). The app has no action that deletes the user's own files; only app-downloaded books can be deleted, explicitly, with the size shown.
  - Given a local book, When it is removed, Then its files are present and byte-identical, and it stays hidden through rescans until un-ignored.
- **LR-LIB-4 · Must** — Scanning is incremental, in the background and cancellable; it never blocks browsing or playback; unchanged files are not re-read.
  - Given a scan in progress, When Continue is activated, Then the LR-RES-4 budgets still hold.
  - Given an unchanged 2,000-book local library, When rescanned, Then the scan completes in ≤ 60 s† and reads < 1 %† of library bytes.
- **LR-LIB-5 · Must** — Home shows Continue listening first, then Recently added; the full library offers sort (title, author, recently played, recently added, duration, progress) and filters (status, author, narrator, series, genre, tag, language, age group, local/downloaded, missing), as grid or list; choices are remembered.
  - Given filter "Not started" and sort "Recently added", When the app is restarted, Then the same filter and sort are active.
- **LR-LIB-6 · Must** — Search-as-you-type over title, author, narrator, series, tags and path; case- and diacritic-insensitive.
  - Given 2,000 books, When "bronte" is typed, Then books by "Brontë" are listed within 200 ms† of the last keystroke.
- **LR-LIB-7 · Should** — Folder view: browse by on-disk structure as an alternative to metadata views.
  - Given Author/Series/Book folders, When Folder view is opened, Then the same hierarchy is navigable and books show their status.
- **LR-LIB-8 · Must** — Scale: 2,000+ books without degraded interaction; covers are thumbnailed and loaded lazily.
  - Given a 2,000-book library, Then cold start to an interactive Home takes ≤ 3 s† on the reference phone and scrolling the grid drops < 5 %† of frames.
- **LR-LIB-9 · Should** — Multi-select with bulk actions: mark finished/unfinished, set author/series/tags, add to shelf, remove from library.
  - Given 12 selected books, When a series is assigned, Then all 12 show it and one Undo reverts all.
- **LR-LIB-10 · Should** — Shelves: user-made lists; a shelf can be pinned to Home.
  - Given shelf "Road trip" is pinned, Then it appears on Home below Continue listening.
- **LR-LIB-11 · Must** — Book details: cover, title, author, narrator, series and number, duration, progress and status, description, chapters, bookmarks, source, format, and where it lives (path or archive; "Show in file manager" on desktop).
  - Given any book, When its details are opened, Then its on-disk location is shown as copyable text.
- **LR-LIB-12 · Should** — Duplicates: identical copies in two places appear as one book with both locations; playback uses whichever is available.
  - Given the same book on the laptop and on a NAS, When the NAS is offline, Then the book plays from the local copy at the shared position.
- **LR-LIB-13 · Should** — Kids mode: a locked view of one shelf or age group with large covers and tap-to-continue; no settings, catalogue, downloads, editing, removal or status changes; leaving needs a parent gate (press-and-hold plus a sum, or a PIN); it persists across app restarts.
  - Given kids mode is on, When the app is force-stopped and reopened, Then it opens in kids mode and no route reaches the full library without the gate.
- **LR-LIB-14 · Should** — Kids-mode listening does not reorder the adult Continue shelf or feed recommendations; a parent-set sleep timer and optional volume limit apply.
  - Given a book is played in kids mode, When kids mode is left, Then the adult Continue shelf order is unchanged.
- **LR-LIB-15 · Should** — Excluded folders and patterns (music, podcasts, samples) are skipped by scans.
  - Given /A/Music is excluded, When scanned, Then nothing under it is listed.

### 3.6 Discovery & downloads (DSC) — refines OB-9, OB-15, OB-18..22

- **LR-DSC-1 · Must** — Catalogue search and browse without downloading (OB-22) by title, author, reader, genre and language; results show title, author, reader(s) or "group", language, total duration and download size. The language filter defaults to the device languages.
  - Given a connection, When "Austen" is searched, Then results show duration and size and no audio has been fetched.
- **LR-DSC-2 · Must** — Catalogue book page: description, chapters with durations (and readers), total duration, size, source and licence; separate recordings of one work appear as versions of a single title.
  - Given a work with three recordings, Then one result groups three versions, each with its reader(s) and duration.
- **LR-DSC-3 · Must** — Download control and honesty: states queued / downloading (percentage, MB, estimate) / paused / failed (reason) / complete; pause, resume, cancel; survives network loss and app restart without starting over; verified on completion; a partial file is never presented as a complete book.
  - Given a 300 MB download at 60 %, When connectivity drops for 10 min and returns, Then it continues from ≥ 60 % within 30 s and total bytes fetched are ≤ 105 % of the file size.
  - Given the app is killed mid-download, When relaunched, Then the download resumes or is shown paused with its progress kept.
- **LR-DSC-4 · Must** — Data etiquette: downloads use unmetered connections by default. On a metered connection a user-started download asks first with the size shown, "Queue for Wi-Fi" being the default answer. Automatic downloads (OB-18) never use metered data unless that is separately enabled.
  - Given a metered connection and default settings, When Download is activated, Then no audio bytes are fetched until the user confirms, and "Queue for Wi-Fi" starts the download within 60 s of joining an unmetered network.
- **LR-DSC-5 · Must** — Play while downloading (reconciles OB-9 "download it and play it" with OB-14): listening can begin once the first chapter's bytes are present; the finished file is still the provider's original archive.
  - Given a 1 Mbit/s connection and a 300 MB book, When "Download and play" is chosen, Then audio starts within 20 s† and the download continues.
  - Given the download completes, Then the stored archive's SHA-256 equals that of the provider's file.
  - Given the connection is slower than playback, When the buffer runs out, Then playback pauses in a "waiting for download" state with the position saved, and resumes by itself when ≥ 30 s is buffered.
- **LR-DSC-6 · Must** — Storage: per-book and total download size and free space are shown; a download that would leave < 500 MB free warns first; deleting a download is explicit, shows the size and keeps the listening record (OB-10). Downloads live where the OS will not evict them (§9 Q5).
  - Given a downloaded book at 3:00:00, When its download is deleted and later fetched again, Then it resumes at 3:00:00.
- **LR-DSC-7 · Must** — Export (OB-14): one action copies the original archive(s) to a user-chosen location with progress; works for a multi-selection.
  - Given a downloaded book, When exported, Then the exported file's SHA-256 equals the stored archive's.
- **LR-DSC-8 · Must** — Offline: downloaded and local books are fully usable; catalogue screens show a clear offline state with Retry, never an endless spinner or blank page.
  - Given aeroplane mode, When the catalogue is opened, Then an offline message with Retry appears within 3 s and the library remains usable.
- **LR-DSC-9 · Should** — "Listen later" list for catalogue titles (no download) and a visible download queue; a "Listen to a sample" action streams a book's opening without downloading it.
  - Given a title is added to Listen later, Then it is listed with a Download action and uses no storage beyond its catalogue details.
- **LR-DSC-10 · Should** — Other open providers (OB-15) appear as sources with the same search, page and download behaviour; each can be switched off.
  - Given a second source is enabled, When searching, Then results are labelled with their source.
- **LR-DSC-11 · Should** — Recommendations (OB-19) are computed on the device, each says why ("same narrator as …"), "Not interested" is permanent, and they sit below the user's own shelves.
  - Given a recommendation is dismissed, When recommendations refresh, Then that title does not reappear.
- **LR-DSC-12 · Should** — Automatic downloads (OB-18) are off by default and bounded: unmetered only, limits on count and size (default 2 books / 1 GB), each announced with a one-action Remove.
  - Given auto-download of next-in-series is on and the limit is reached, When another would trigger, Then it is not fetched and the series page says why.
- **LR-DSC-13 · Should** — Author and book links (OB-20, OB-21) open in the system browser on activation only; they are shown only when they come from the catalogue or another identified record, never guessed from a name; a wrong link can be hidden.
  - Given an author with no identified record, Then no social or wiki link is shown rather than a search-based guess.

### 3.7 Series (SER) — refines OB-17, OB-18

- **LR-SER-1 · Must** — A book may belong to a series with a position (decimals such as 2.5 allowed). Sources in order: user edit, tags (series/grouping fields, "Series, Book 3" patterns), folder layout (Author/Series/03 - Title), catalogue data. User edits win and persist.
  - Given folders Series/01 - A, 02 - B, 03 - C with no series tags, When scanned, Then one series lists A, B, C in that order.
- **LR-SER-2 · Must** — The series page lists books in order with each one's status, highlights the next unfinished book and marks known gaps.
  - Given books 1, 2 and 4 are in the library, Then a gap is shown at 3 (with a catalogue link if a free source has it, OB-18).
- **LR-SER-3 · Must** — On finishing a book with a successor, "Play next: ‹title› (Book n)" is offered in player and notification (OB-17) and starts in one action; autoplay is a separate setting, default off, overridable per series.
  - Given book 2 ends with autoplay off, Then playback stops and Play next for book 3 is shown; When it is activated, Then book 3 starts from its own saved position or 0:00.
- **LR-SER-4 · Should** — When the last-finished book has an unstarted successor in the library, Continue listening shows it as "Up next in ‹series›".
  - Given book 2 Finished and book 3 Not started, Then book 3 is on the shelf labelled Up next until played or dismissed.
- **LR-SER-5 · Should** — Per-series continuous play for short children's books, bounded by the sleep timer or "stop after N books".
  - Given continuous play with "stop after 3 books", When the third book ends, Then playback stops.

### 3.8 Metadata & art (MET) — refines OB-12, OB-16

- **LR-MET-1 · Must** — Precedence and provenance: user edit > embedded tags > sidecar files in the folder or archive (description, reader and metadata files) > folder and file names > online match. Each field remembers its source; rescans and matches never overwrite a user edit.
  - Given the user corrects a title, When the library is rescanned and an online match runs, Then the corrected title is unchanged and its source reads "edited by you".
- **LR-MET-2 · Must** — All edits (text, cover, order, series) are stored by the app; audio files, tags, sidecars and archives are never written, and nothing is added to library folders (OB-14).
  - Given any edit, Then every library file's SHA-256 and modification time are unchanged and no file has been added to a library folder.
- **LR-MET-3 · Must** — Identification (OB-16) is confident or silent: automatic matches apply only above a confidence threshold, are labelled "Matched to …", and can be rejected in one action (reverting every field the match set) or swapped for another candidate; below the threshold they are suggestions only.
  - Given a matched book, When "Wrong match" is chosen, Then every field the match set reverts to its previous source.
- **LR-MET-4 · Must** — Narrator is distinct from author; inconsistent tag usage (artist / album artist / composer) is handled by heuristics plus a per-book and bulk "Swap author and narrator".
  - Given 40 selected books with author and narrator reversed, When Swap is applied, Then all 40 are corrected and stay corrected after a rescan.
- **LR-MET-5 · Must** — Cover choice (OB-12): user-selected > embedded > image file in the book's folder or archive (cover, folder, front or book-named; else the largest) > catalogue cover > generated placeholder with title and author. A cover is never blank, stretched or cropped to fit.
  - Given a book with no art anywhere, Then a placeholder with readable title text is shown in grid, player and notification.
- **LR-MET-6 · Should** — Cover robustness: thumbnails are cached; oversized or corrupt images are skipped without delaying start-up; the user can pick among candidates or remove a wrong cover.
  - Given a book with a corrupt 40 MB embedded image, When the app starts, Then start-up stays within LR-LIB-8 and the placeholder is used.
- **LR-MET-7 · Must** — Text robustness: non-Latin scripts and right-to-left titles display correctly; legacy tag encodings are detected or fixable per book and in bulk ("Fix text encoding"); sorting can ignore leading articles and sort authors by surname.
  - Given tags in a legacy Cyrillic code page, When "Fix text encoding" is applied with the right encoding, Then title and author display correctly and the files are unchanged.
- **LR-MET-8 · Should** — Edit screen for title, authors, narrators, series and number, genre, tags, language, age group, year and description; bulk edit; autocomplete from existing values; merging of variant names ("J. R. R." / "J.R.R.").
  - Given two author spellings are merged, Then filtering by that author lists books from both, and later scans map both spellings to the merged name.

### 3.9 Missing & relocated books (MIS) — refines OB-10, OB-11

- **LR-MIS-1 · Must** — Offline is not deleted: when a whole library folder is unavailable (NAS or USB unmounted, SD card removed, folder permission revoked) its books show "Storage offline"; nothing is flagged missing, the OB-10 prompt is not raised, and the books return to normal when the folder does.
  - Given a NAS folder with 1,500 books, When the NAS is off and a scan runs, Then 0 books are marked missing, no OB-10 prompt appears, one banner names the offline folder and all positions are intact.
- **LR-MIS-2 · Must** — The OB-10 prompt is raised only for books absent from an online folder on a completed scan. It is one combined, non-blocking notice that never interrupts playback, lists the books and treats dismissal as "keep".
  - Given 3 books were deleted, When a scan completes during playback, Then audio is uninterrupted, one notice lists the 3, and ignoring it keeps all 3 records.
- **LR-MIS-3 · Must** — Missing books stay visible (badge, filter) with their record; trying to play one explains what is missing and offers Locate…, Keep record, Delete record. Locate checks the chosen folder or file by fingerprint and relinks; a mismatch can be overridden knowingly.
  - Given a missing book at 5:00:00, When Locate points to its new folder, Then it is playable at 5:00:00 with its bookmarks.
- **LR-MIS-4 · Must** — Return is automatic: when identical files reappear under any library folder, or the book is downloaded again, the record is reattached without a prompt.
  - Given a kept record at 5:00:00, When the same files are restored under a different path and scanned, Then one In-progress book at 5:00:00 exists.
- **LR-MIS-5 · Should** — Deleting a record is explicit, itemised and recoverable for 30 days from a records bin.
  - Given a record deleted yesterday, When it is restored from the bin, Then position, bookmarks and history are back.
- **LR-MIS-6 · Must** — Affordable identity (OB-11): first-time identification does not require reading every byte; a cheap fingerprint is taken on first sight and stronger checks run later or on demand.
  - Given 2,000 books (300 GB) on a 100 Mbit/s share, When first added, Then books are browsable and playable as they are found and the scan completes in ≤ 45 min†.
- **LR-MIS-7 · Should** — Partly missing books are "Incomplete": available parts play, missing parts are skipped with a notice, the position is kept; when the parts return the book is whole again.
  - Given files 5 and 6 of 12 are missing, When playback reaches the end of file 4, Then a notice names the missing parts and playback continues at file 7.
- **LR-MIS-8 · Should** — Identity survives re-tagging and re-packing: a book whose tags were edited elsewhere, or that was extracted from or packed into an archive, is recognised as the same book (§9 Q6).
  - Given a book at 2:00:00 whose files are re-tagged in another tool, When rescanned, Then it is the same entry at 2:00:00.
- **LR-MIS-9 · Must** — Lost folder permission (Android) is reported on the folder as "Access needed" with a one-step re-grant, not as missing books.
  - Given a folder whose permission was revoked, When the app starts, Then the folder shows Access needed and, after re-granting, all books and positions are as before.

### 3.10 Settings (SET) — refines OB-8; the tree itself is §5

- **LR-SET-1 · Must** — Zero configuration: every setting has a working default; adding books, playing, sleep timer, bookmarks and downloading never require opening Settings.
  - Given a fresh install, When the §6 scripts are followed, Then Settings is never opened.
- **LR-SET-2 · Must** — At most three levels (category → page → setting); a page shows ≤ 8 settings before an Advanced expander; one global "Show advanced" switch.
  - Given "Show advanced" is off, Then every page lists only the settings marked B in §5.
- **LR-SET-3 · Must** — Settings search finds settings by name, synonym and description and shows their path.
  - Given "rewind" is typed, Then Auto-rewind and Skip back appear with their paths and open when chosen.
- **LR-SET-4 · Must** — Each setting has a plain label, a one-line explanation, a visible default, and Reset per setting and per page; changes apply immediately.
  - Given skip back is changed to 10 s, When the player is shown, Then the button label and behaviour are 10 s without a restart.
- **LR-SET-5 · Should** — Contextual routes: long-press or right-click on a control opens its setting (skip buttons → intervals; sleep sheet → sleep settings).
  - Given the player, When skip forward is long-pressed, Then the skip-interval setting opens and Back returns to the player.
- **LR-SET-6 · Should** — Per-book overrides for speed, volume boost, levelling and skip intervals, set from the player, with "Reset this book to defaults".
  - Given book A has boost on, Then other books are unaffected and A's details list its overrides.
- **LR-SET-7 · Must** — No setting can cause user files to be modified and none is destructive without confirmation; settings are part of backup/restore (LR-REL-3).
  - Given a backup is restored on another device, Then all settings match the source except device-specific ones (folders, Bluetooth devices), which are listed for review.

### 3.11 Themes & accessibility (THM) — refines OB-3, OB-7

- **LR-THM-1 · Must** — Themes: System (default, follows the OS), Light, Dark, Black, High-contrast light and dark; switching is immediate; no white flash at launch or between pages in dark themes.
  - Given OS dark mode at first launch, Then every screen, including splash and dialogs, is dark.
- **LR-THM-2 · Must** — Contrast: text and essential icons ≥ 4.5:1 (large text and control boundaries ≥ 3:1) in every theme, ≥ 7:1 in high-contrast themes; text over cover art sits on a scrim meeting the same ratios; status is never conveyed by colour alone.
  - Given each theme, When every screen is checked with a contrast tool, Then no text or control fails its ratio.
- **LR-THM-3 · Must** — Text scaling to 200 % (OS font scale plus an in-app override) with reflow: nothing essential is clipped, overlapped or unreachable at 360×640 dp; titles wrap rather than truncate in details and player.
  - Given 200 % text on a 360×640 dp screen, Then every LR-PLY-5 control is reachable (scrolling allowed) and no label is cut off.
- **LR-THM-4 · Must** — Screen readers (TalkBack; Orca; NVDA and Narrator): every control has a name, role and state; focus order follows reading order; no focus traps; dialogs take and return focus; list items announce their position; covers are named by book title and decorative images are hidden.
  - Given a screen-reader audit of every screen, Then there are zero unnamed controls and zero traps, and every function is operable.
- **LR-THM-5 · Must** — Seeking without dragging: the scrubber exposes its value as spoken time and supports increment/decrement actions; "Go to time…" and "Go to chapter…" give exact, non-gesture seeking; every gesture has a button equivalent.
  - Given screen-reader focus on the scrubber, Then it reads e.g. "2 hours 14 minutes of 9 hours 2 minutes, chapter 12" and the adjust gesture moves by the skip interval.
- **LR-THM-6 · Must** — Quiet by design: position is not announced continuously; confirmations (bookmark added, timer set) are brief; chapter-change announcements are optional and off by default, because speech competes with the book.
  - Given 10 min of playback with a screen reader on and no interaction, Then the app triggers no announcements.
- **LR-THM-7 · Must** — Full keyboard operation on desktop (and with a keyboard on Android): visible focus ring (≥ 2 px, ≥ 3:1); default shortcuts Space play/pause, ←/→ skip, Ctrl+←/→ chapter, [ and ] speed, B bookmark, T sleep timer, Ctrl+F search, Ctrl+Z undo jump, Esc back; a shortcut sheet on F1 or ?.
  - Given no pointer, When a user adds a folder, starts a book, sets a sleep timer, adds a bookmark and changes theme, Then all succeed by keyboard alone.
- **LR-THM-8 · Must** — Touch targets ≥ 48×48 dp with ≥ 8 dp spacing; play/pause ≥ 64 dp; primary controls sit in the lower half in portrait for one-handed use.
  - Given the phone player in portrait, Then play/pause, skip back and skip forward lie within the bottom 50 % of the screen.
- **LR-THM-9 · Should** — Honour the OS "reduce motion" setting; nothing is conveyed by animation alone; durations are exposed in words to assistive technology ("2 hours 5 minutes"); optional haptic or tone confirmation for eyes-free actions.
  - Given reduce motion is on, Then no transition animates for longer than 150 ms.
- **LR-THM-10 · Should** — Localisable throughout: no hard-coded strings, right-to-left mirroring, locale dates and plural rules.
  - Given a pseudo-locale with strings 40 % longer, Then no screen clips text.
- **LR-THM-11 · Could** — Accent colour drawn from the current cover (off by default; disabled in high-contrast themes).
  - Given a high-contrast theme, Then cover-derived colours are not used.

### 3.12 Platform behaviour (PLT) — refines OB-3, OB-4; Android interruptions are §4

- **LR-PLT-1 · Must** — Android: folder access through the system picker with persisted grants; no all-files permission; internal storage, SD cards and USB drives work.
  - Given a folder on an SD card is granted, When the device reboots, Then the library is accessible without a new prompt.
- **LR-PLT-2 · Must** — Android: minimal permissions, asked in context with a one-line reason — folder grants, notifications, background media playback, network. No location, contacts, microphone, phone state or accounts. Declining notifications does not stop playback.
  - Given the notification permission is declined, Then background playback and headset buttons still work.
- **LR-PLT-3 · Should** — Android: "Open with" and share — an audio file, folder or archive opened from a file manager plays in Dogear, with a choice to add it to the library.
  - Given a ZIP in Downloads, When opened with Dogear, Then it is playable as a book within the LR-RES-4 archive budget.
- **LR-PLT-4 · Should** — Android: Back from the player collapses it to the mini-player; Back at the top level leaves the UI while playback continues.
  - Given playback in the full player, When Back is pressed until the app leaves the screen, Then audio continues.
- **LR-PLT-5 · Should** — Adaptive layout (OB-3): one pane with a bottom mini-player below 600 dp wide; two panes (library + player) from 840 dp; touch-first at every size.
  - Given a tablet in landscape, Then library and player are visible together and all targets meet LR-THM-8.
- **LR-PLT-6 · Could** — Android: home-screen widget with cover, play/pause and skip back.
  - Given the widget, When Play is pressed with the app not running, Then LR-RES-21 holds.
- **LR-PLT-7 · Must** — Desktop: OS media integration — MPRIS on Linux, System Media Transport Controls on Windows; hardware media keys and headset buttons work when the window is unfocused or minimised; title, chapter and cover are published.
  - Given the window is minimised, When the keyboard's play/pause key is pressed, Then playback toggles.
- **LR-PLT-8 · Must** — Desktop: window size, position and layout are remembered; closing the window while playing asks once (keep playing in the background / quit) and remembers; a second launch or "Open with" hands over to the running instance.
  - Given the app is running, When an M4B is opened from the file manager, Then no second window or process appears and the book opens in the existing one.
- **LR-PLT-9 · Must** — Desktop (OB-3): hover and focus states, right-click menus mirroring long-press, tooltips showing shortcuts, drag-and-drop of folders, files and archives to add. Nothing requires hover or right-click, so touch laptops and tablets lose no function.
  - Given a folder is dragged onto the window, Then it is added as a book or library folder after one confirmation.
- **LR-PLT-10 · Must** — Desktop: suspend or lid-close pauses and saves; wake does not resume; removing the output device pauses (as LR-INT-4); system sleep is inhibited only while playing.
  - Given playback on USB headphones, When they are unplugged, Then playback pauses and does not continue on the laptop speakers.
- **LR-PLT-11 · Should** — Network shares: all file I/O is off the UI thread (UI responds within 100 ms regardless); read-ahead rides out a 10 s network stall; a lost mount follows LR-MIS-1.
  - Given a book on a network share, When the network drops for 8 s, Then audio continues uninterrupted.
- **LR-PLT-12 · Should** — Desktop good citizen: data and settings in the OS-standard per-user locations; crisp at fractional scaling and on mixed-DPI monitors; sandboxed packages obtain folders through the system's portals; uninstalling never touches the library.
  - Given 150 % display scaling, Then text and icons are sharp and no layout clips.

### 3.13 First run & empty states (FRU)

- **LR-FRU-1 · Must** — First launch shows one screen with two choices — "Add my audiobooks" and "Find a free audiobook" — and a way to skip. No account, no carousel, no up-front permission requests.
  - Given first launch, Then at most one screen precedes the choice and no permission dialog has appeared.
- **LR-FRU-2 · Must** — Time to first audio: ≤ 60 s† from first launch for a local folder; ≤ 2 min† for a LibriVox title on a 5 Mbit/s connection.
  - Given the §6 scripts, When timed with a new user, Then both budgets are met.
- **LR-FRU-3 · Must** — The first scan is progressive: books appear as found and are playable immediately; progress reads "Found n books so far"; the user can leave the screen.
  - Given a 2,000-book folder is added, When the first book appears, Then it can be played while the scan continues.
- **LR-FRU-4 · Must** — Every empty state says why it is empty and offers the next step: empty library, no search results (offer to search the catalogue), nothing in progress, no bookmarks, no chapters, no downloads, offline catalogue.
  - Given an empty library, Then Home shows the two first-launch choices, not a blank grid.
- **LR-FRU-5 · Must** — Errors are specific: which book or file, what happened in plain words, what is safe ("your place is saved"), and a next step; technical detail is available but collapsed.
  - Given a corrupt file mid-book, Then the message names the file and offers Skip and Details.
- **LR-FRU-6 · Should** — At most three one-time, dismissible hints in total (undo after the first scrub, sleep timer, long-press for options); no rating prompts and no "what's new" pop-ups (the change log lives in About).
  - Given 30 days of use, Then no more than three hints have ever been shown.
- **LR-FRU-7 · Must** — Unsupported content is named: if a chosen folder has no playable audio, or holds DRM-protected files, the app says so and lists what it can play.
  - Given a folder of DRM-protected files, Then the message says they are protected and cannot be played, and nothing is added as a broken book.

### 3.14 Reliability & data safety (REL) — refines OB-13, OB-14

- **LR-REL-1 · Must** — The read-only guarantee is tested (OB-14): library folders and archives are opened read-only, and an automated run of scan, play, seek, edit, set cover, bookmark, remove and relink leaves a fixture library byte-identical, with unchanged modification times and no added files.
  - Given the fixture library's manifest of hashes and modification times, When the suite completes, Then the manifest is identical.
- **LR-REL-2 · Must** — The listening database protects itself: transactional writes; automatic internal backups (daily, last 7); automatic restore of the newest good backup when corruption is detected, with a notice; a backup before every schema upgrade; updates never lose progress.
  - Given a database overwritten with random bytes, When the app starts, Then it starts normally, restores the latest backup, says so, and no position is older than that backup.
  - Given an upgrade from each released schema version, Then all positions, bookmarks and statuses are preserved.
- **LR-REL-3 · Must** — User backup and restore: one file at a user-chosen location holding progress, statuses, history, bookmarks, metadata edits, chosen covers, series, shelves and settings; restorable on any supported platform, relinking books by fingerprint; books not present appear as records without files. Scheduled backup to a chosen folder is a Should.
  - Given a backup from Android is restored on Linux with the same books under different paths, Then each book resumes at its Android position.
- **LR-REL-4 · Must** — Hostile and messy input never crashes, hangs or stops a scan: corrupt, truncated or zero-length audio; wrong extensions; huge embedded images; very long tags; deep nesting; long paths; odd characters; link loops; 50,000 files in one folder; corrupt, encrypted or malicious archives (expansion bombs, path-traversal names). Skipped items are listed with reasons in a scan report.
  - Given the bad-input corpus, When scanned, Then the scan finishes, the app stays responsive, and each bad item appears once in the report.
- **LR-REL-5 · Must** — Archives are practical, not merely possible (OB-13): archives whose members are individually addressable (ZIP, TAR, non-solid RAR/7z) open and seek within the LR-RES-4 archive budget. For solid or stream-compressed archives the app says once that random access is slow and offers user-approved temporary extraction into app storage (size shown, cleaned up automatically, never into the library). Split (multi-volume) and nested archives are read as one book or reported clearly; encrypted archives are reported as such.
  - Given a 600 MB ZIP book at 7:00:00, When Continue is activated, Then audio starts within 4 s†.
  - Given a solid RAR, When opened, Then the user is told why it is slow and either plays it after the stated preparation or declines; the archive is unchanged either way.
- **LR-REL-6 · Must** — Playback errors: an unreadable track produces a notice naming it and playback moves to the next playable track; errors never mark a book Finished, never loop, and leave the saved position at the last good point if nothing further can play.
  - Given track 5 of 10 is corrupt, When playback reaches it, Then a notice names track 5, playback continues at track 6 and the book is In progress.
- **LR-REL-7 · Must** — Endurance: 12 h of continuous playback across ≥ 100 file transitions with stable memory (growth ≤ 20 MB†), displayed position within 1 s of true position, and a responsive UI.
  - Given the endurance run, Then all three hold at the end.
- **LR-REL-8 · Must** — Clock robustness: times are stored in UTC and durations use a monotonic clock; changing the device clock, time zone or daylight-saving state does not break the sleep timer, auto-rewind scaling or shelf order.
  - Given a running 30 min sleep timer, When the clock is set forward 2 h, Then the timer still fires after 30 min of playing time.
- **LR-REL-9 · Should** — If progress cannot be saved (storage full or read-only), a persistent warning appears at once, playback continues and saving retries.
  - Given app storage is full, When playback runs for 1 min, Then a warning is visible and, once space is freed, the current position is saved within 5 s.
- **LR-REL-10 · Should** — Diagnostics on request: "Export diagnostic log" writes a local file (paths optionally redacted); nothing is sent automatically.
  - Given the export, Then a file is written to the chosen place and no network request is made.

### 3.15 Privacy (PRV)

- **LR-PRV-1 · Must** — No account, sign-in or registration exists; every feature works without one.
  - Given a fresh install, Then no screen asks for an e-mail address, name or login.
- **LR-PRV-2 · Must** — No telemetry, analytics, advertising or third-party tracking code; crash details leave the device only if the user exports and sends them.
  - Given a fresh install used for an hour with local books only, When network traffic is captured, Then the app has made zero connections.
- **LR-PRV-3 · Must** — Network use is purposeful and listed: connections happen only for catalogue use the user starts, opted-in metadata and cover lookups, and opted-in automatic downloads. Settings lists each network feature with its switch and the hosts it contacts; an Offline mode switch blocks everything.
  - Given Offline mode is on, When any screen is used, Then zero connections are made and catalogue screens show the offline state.
- **LR-PRV-4 · Must** — The listening record stays on the device; nothing about the user's library or habits is sent to providers beyond the requests needed to fetch what was asked for.
  - Given a metadata lookup for one book, Then the request contains only that book's title, author or identifier text.
- **LR-PRV-5 · Should** — History controls: clear listening history for one book or for everything (confirmed), separately from positions; option to hide title and cover on the lock screen.
  - Given history is cleared for a book, Then its sessions list is empty and its position and bookmarks are unchanged.
- **LR-PRV-6 · Must** — External links (OB-20, OB-21) open in the user's browser on activation with no prefetch; no embedded web content; metadata and covers are fetched only from configured sources over HTTPS.
  - Given an author page is opened, Then no request is made to any link target until a link is activated.
- **LR-PRV-7 · Should** — The source and licence of each downloaded book are shown on its details page; the app's own open-source licences are in About.
  - Given a LibriVox download, Then its details name the source and its public-domain status.

## 4. Interruption & device behaviour (INT) — Android first; desktop equivalents in LR-PLT-7..10

- **LR-INT-1 · Must** — Calls (phone or internet): pause at once. When the call ends, resume automatically only if the book was playing when it began (setting, default on) and the call lasted under 30 min, with auto-rewind by call length; never resume if the user had paused.
  - Given playback, When a 3 min call is taken and ended, Then playback resumes within 2 s, 10 s before the interruption point.
  - Given the user paused before the call, When the call ends, Then playback stays paused.
- **LR-INT-2 · Must** — Short interruptions that would normally duck (navigation prompts, notification sounds, assistant replies): the default is to pause, not duck — words spoken under a prompt are lost — then resume with at least a 3 s rewind. Options: Pause / Lower volume / Keep playing.
  - Given playback while a navigation app speaks for 4 s, Then book audio is silent during the prompt and resumes within 0.5 s of its end, 3 s before the interruption point.
- **LR-INT-3 · Must** — When another app takes over audio (music, video): pause, save, and do not resume when it stops.
  - Given playback, When a video app plays for 5 min and is closed, Then the book stays paused at the saved position.
- **LR-INT-4 · Must** — Output loss (headphones unplugged, Bluetooth device off or out of range): pause before the book is heard on the built-in speaker; never resume on a different output unasked.
  - Given Bluetooth playback, When the headset powers off, Then ≤ 0.5 s† of book audio comes from the phone speaker and the state is paused and saved.
- **LR-INT-5 · Should** — Resume-on-reconnect is off by default; it can be enabled per device and then applies only if that device's disconnection caused the pause.
  - Given defaults, When the car's Bluetooth connects, Then no audio starts until a play command is given.
- **LR-INT-6 · Must** — Headset and media buttons: single press play/pause; double skip forward; triple skip back; "next/previous" commands from earbuds, car or steering wheel map to skip forward/back by default (configurable to chapter or bookmark). They work with the screen off, the app in the background and the app process not running (LR-RES-21); a skip never leaves playback paused.
  - Given a multi-file book playing in a car, When the steering-wheel "next" is pressed, Then position advances 30 s and playback continues; it does not jump to the next file.
  - Given the phone locked and paused for 2 h, When the headset button is pressed once, Then playback resumes within 3 s†.
- **LR-INT-7 · Must** — Notification and lock screen: cover, title, chapter, play/pause, skip back and skip forward with the app's intervals; progress matches the in-app scrubber scope; any seek made there is undoable in the app; the notification can be dismissed only when paused; activating it opens the player.
  - Given playback with the screen locked, When skip back is pressed on the lock screen, Then position moves back by the configured interval.
- **LR-INT-8 · Must** — Background survival: playback continues with the screen off, in power-saving idle and with the app removed from recents while playing, for ≥ 8 h. If the OS kills the app anyway, the loss is bounded by LR-RES-1 and on next launch the app explains once how to exempt it from battery restrictions on this device (dismissal is final for that cause).
  - Given 8 h of playback with the screen off on each reference phone, Then audio never stops other than at the end of the book.
  - Given playback was ended by an OS kill, When the app is opened, Then one explanatory card with a route to the system setting is shown, and never again after dismissal.
- **LR-INT-9 · Must** — No surprise audio: the app never starts playing at launch, at boot, on device connection (unless LR-INT-5 is enabled) or after an interruption that followed a manual pause; it never changes the system volume.
  - Given the user paused manually, When a notification sound comes and goes, Then playback stays paused.
- **LR-INT-10 · Should** — Driving mode: a full-screen layout with only play/pause, skip back, skip forward and bookmark; targets ≥ 96 dp, high contrast, no scrubber; started by hand or automatically for chosen Bluetooth devices (opt-in); portrait and landscape.
  - Given driving mode, Then every target is ≥ 96 dp and title and time left are shown at ≥ 24 sp.
- **LR-INT-11 · Could** — Android Auto: Continue listening, recent books and series are browsable; playback resumes at the saved position; skip back/forward and bookmark actions are offered.
  - Given a book at 4:00:00, When it is started from the car screen, Then it plays from 4:00:00 minus auto-rewind.
- **LR-INT-12 · Must** — Rotation and other configuration changes (fold/unfold, resize, theme, font scale, language) during playback cause no audio gap, no position change and no loss of screen state.
  - Given playback with the chapter list scrolled to chapter 30 and a bookmark note half-typed, When the device is rotated, Then audio is continuous, the list is still at chapter 30 and the text is intact.
- **LR-INT-13 · Must** — Split-screen and small windows: usable down to 320×320 dp with transport controls visible; losing window focus does not pause playback.
  - Given split-screen with another app focused, Then the book keeps playing and play/pause stays visible and operable.
- **LR-INT-14 · Should** — Alarms and timers: pause while they sound and resume after dismissal if the book was playing; a sleep-timer stop is never undone by an alarm ending.
  - Given the sleep timer stopped playback overnight, When a morning alarm is dismissed, Then the book does not start.

## 5. Proposed settings tree (OB-8)

Category → page → setting. **B** = basic (visible by default); **A** = advanced (behind "Show advanced", LR-SET-2). No setting needs touching for normal use (LR-SET-1). Mono, balance and text size are also reachable from Accessibility as shortcuts to the same setting.

**5.1 Playback**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Speed › Default speed for new books | 1.0× | B | Neutral start; narrators differ |
| Speed › Speed applies to | This book | B | A slow narrator should not speed up every book (LR-RES-16) |
| Speed › Quick presets | 1.0 / 1.25 / 1.5 / 2.0 | A | One-tap favourites |
| Speed › Step size | 0.05× | A | Fine control at high speeds |
| Skipping › Skip back | 15 s | B | "What did they say?" |
| Skipping › Skip forward | 30 s | B | Passing intros and credits |
| Skipping › Previous chapter restarts the current one first | On (after 3 s) | A | Familiar media behaviour |
| Auto-rewind › Mode | Smart | B | Longer away, longer recap (LR-RES-6) |
| Auto-rewind › Smart scale / fixed amount | 0–60 s table / 10 s | A | Tunable without cluttering the basics |
| Auto-rewind › After interruptions | 3 s | A | Recovers the cut-off sentence |
| Sound › Volume boost | Off (per book) | B | Quiet recordings in noisy places |
| Sound › Level out loudness between chapters | Off | B | Multi-reader recordings |
| Sound › Mono | Off | B | One-earbud listening |
| Sound › Balance | Centre | A | Asymmetric hearing |
| Sound › Skip silence | Off | A | Alters the reader's pacing; opt-in |
| Finishing › At the end of a book | Stop and offer next | B | Never surprise the listener (LR-RES-17) |
| Finishing › Count as finished within | 60 s of the end | A | Credits; absolute, not a percentage (LR-RES-9) |
| Display › Scrubber covers | Current chapter | B | Safe on long books |
| Display › Time left reflects speed | On | A | Real time to finish |

**5.2 Sleep timer**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Timer › Default duration | Last used (30 min at first) | B | One-tap habit |
| Timer › Fade out | 30 s | B | Gentle stop and a cue to extend |
| Timer › Shake to extend | On | B | No screen needed in bed |
| Timer › Extend by | Same duration | A | Predictable |
| Timer › Shake sensitivity | Medium | A | Mattress versus hand |
| Timer › Play button extends after it fires | On, for 2 min | A | Headset users |
| Bedtime › Start automatically at night | Off (22:00–06:00) | B | Opt-in habit |
| Bedtime › Offer "when you set the timer" on resume | On | A | Finds the place again (LR-SLP-5) |
| Bedtime › Dim player while a timer runs | On | A | No glare |

**5.3 Library**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Folders › Library folders (add, remove, status) | None | B | Also offered at first run |
| Folders › Excluded folders and patterns | None | A | Keep music and podcasts out |
| Folders › Rescan | On launch; on change (desktop) | A | Fresh without battery cost |
| Books › Merge disc subfolders | On | A | CD1/CD2 are one book |
| Books › Separate single-file books sharing a folder | Automatic | A | LR-LIB-1 |
| Books › Look inside archives | On | A | OB-13 |
| Books › Archives inside archives | On | A | Collectors' downloads |
| Books › Slow archives: prepare a temporary copy | Ask | A | Never silent disk use (LR-REL-5) |
| Display › View | Grid | B | Covers first |
| Display › Sort | Recently played | B | What I was doing |
| Display › Home sections | Continue, Recently added, Shelves, Suggestions | A | Reorder or hide |
| Display › Ignore leading articles; authors by surname | On; Off | A | Sorting taste |
| Missing books › When books disappear | Keep records, tell me once | B | OB-10 |
| Missing books › Show missing books | On | A | Record stays visible |
| Missing books › Keep deleted records for | 30 days | A | Safety net (LR-MIS-5) |

**5.4 Downloads & sources**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Sources › LibriVox | On | B | OB-9 |
| Sources › Other open libraries | On, per source | A | OB-15 |
| Sources › Catalogue languages | Device languages | B | Relevant results first |
| Network › Download using | Wi-Fi / unmetered only | B | No surprise data (LR-DSC-4) |
| Network › On mobile data | Ask; default "Queue for Wi-Fi" | B | The user decides each time |
| Network › Play while downloading | On | A | LR-DSC-5 |
| Network › Simultaneous downloads | 2 | A | Patchy links |
| Storage › Storage used and free | (view) | B | Visibility |
| Storage › Download location | App storage | A | SD card or another drive |
| Storage › Warn when free space is below | 500 MB | A | Avoid a full device |
| Storage › After finishing a downloaded book | Ask; keep by default | B | Space versus re-listening |
| Automatic › Download next in series | Off | B | OB-18; opt-in |
| Automatic › Download suggested titles | Off | A | OB-18 |
| Automatic › Limits | 2 books / 1 GB; unmetered only | A | LR-DSC-12 |

**5.5 Series & suggestions**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Series › Offer the next book at the end | On | B | OB-17 |
| Series › Play the next book automatically | Off | B | Not at 2 a.m.; per-series override |
| Series › Detect series from folder names | On | A | LR-SER-1 |
| Suggestions › Show on Home | On, below own shelves | B | OB-19 without clutter |
| Suggestions › Based on | Author, narrator, genre, series | A | Tunable |
| Suggestions › Reset "Not interested" | (action) | A | Recoverable |

**5.6 Appearance**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Theme › Theme | System | B | Matches the device (OB-7) |
| Theme › Dark style | Dark (or Black) | B | OLED and bedside |
| Theme › High contrast | Follow system | B | LR-THM-2 |
| Theme › Colour from cover | Off | A | Decoration, not a default |
| Text & layout › Text size | Follow system (100–200 %) | B | LR-THM-3 |
| Text & layout › Density | Comfortable | A | Compact for big desktop libraries |
| Text & layout › Language | System | B | Expected |

**5.7 Accessibility**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Vision › Larger player controls | Off | B | Bigger targets on demand |
| Vision › Reduce motion | Follow system | B | LR-THM-9 |
| Screen reader › Keep undo prompts until dismissed | Automatic | A | LR-RES-7 |
| Screen reader › Announce chapter changes | Off | A | Speech collides with the book |
| Feedback › Haptic / tone confirmation | Haptic on, tone off | A | Eyes-free confirmation |

**5.8 Controls & devices**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Headset & car buttons › Double press | Skip forward | B | Common convention |
| Headset & car buttons › Triple press | Skip back | B | Common convention |
| Headset & car buttons › Next / Previous commands | Skip forward / back | B | A whole-chapter jump is rarely wanted |
| Interruptions › Navigation prompts and notifications | Pause | B | LR-INT-2 |
| Interruptions › Resume after calls | On | B | LR-INT-1 |
| Interruptions › Do not resume after longer than | 30 min | A | The moment has passed |
| Bluetooth & headphones › Resume when a device connects | Off; per device | A | LR-INT-5 |
| Bluetooth & headphones › Ignore play commands just after connecting | Off | A | Cars that send Play by themselves |
| Lock screen & notification › Seek bar in notification | On | A | Turn off to stop pocket scrubs |
| Lock screen & notification › Hide title and cover on lock screen | Off | A | Shared devices |
| Driving mode › Start with these Bluetooth devices | None | B | LR-INT-10 |
| Driving mode › Keep screen on | While charging | A | Dashboard use |
| Touch gestures › Swipe / double-tap to skip | Off | A | Accident-prone |
| Keyboard (desktop) › Shortcuts | Defaults (LR-THM-7) | A | Remappable |
| Window (desktop) › When closing while playing | Ask | B | LR-PLT-8 |
| Background playback (Android) › Battery restriction check | Shown only when a problem was detected | B | LR-INT-8 |

**5.9 Kids mode** (if §9 Q1 is accepted)

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Kids mode › Shelf or age group shown | "Kids" shelf | B | The parent chooses the books |
| Kids mode › Exit gate | Hold + sum (PIN optional) | B | Keeps small children in |
| Kids mode › Sleep timer the child cannot extend | Off | A | Bedtime rules |
| Kids mode › Volume limit | Off | A | Hearing safety |

**5.10 Privacy & network**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Offline mode | Off | B | One switch stops all network use |
| Online lookups for missing details and covers | Ask the first time | B | §9 Q7 |
| Network activity (features, hosts, switches) | (view) | A | LR-PRV-3 |
| Show author and book links | On | A | OB-20, OB-21 |
| Clear listening history… | (action) | A | LR-PRV-5 |

**5.11 Data & backup**

| Page › Setting | Default | Lvl | Why |
|---|---|---|---|
| Back up now / Restore | (action) | B | LR-REL-3 |
| Scheduled backup to a folder | Off | B | For the careful |
| Internal safety copies | Daily, keep 7 | A | LR-REL-2 |
| Export bookmarks | (action) | A | LR-CHB-6 |
| Storage used (database, covers, downloads, temporary) | (view; clears thumbnails and temporary files only) | B | Nothing here deletes listening data |
| Reset settings (keeps listening data) | (action) | A | Safe way back |
| Export diagnostic log | (action) | A | LR-REL-10 |

**5.12 About** — version, change log, licences, help, shortcut sheet. No settings.

## 6. First five minutes

**(a) "I have audiobook files" — Android phone** (desktop differences in brackets)

| Time | The user sees | The user does |
|---|---|---|
| 0:00 | Launch in the system's light/dark theme. One screen: a single sentence ("Plays your audiobooks and remembers your place"), two buttons, "Not now". No permission dialogs. | Taps **Add my audiobooks** |
| 0:05 | Choice: "A folder of books" (highlighted) or "One book (file or archive)"; one line: "Dogear only reads your files. It never changes them." | Taps the folder option [desktop: or drags a folder onto the window] |
| 0:08 | The system folder picker. | Picks "Audiobooks", confirms access |
| 0:20 | Library grid filling in as books are found; "Found 14 books so far…"; covers or titled placeholders. | Taps a cover |
| 0:25 | Book page: cover, title, author, duration, chapter count, one large **Play**. | Taps Play [Space] |
| 0:28 | Audio. Full player (LR-PLY-5). Only now, and only once: the notification request with its reason ("Shows playback controls on your lock screen"); either answer works. | Listens; locks the phone |
| 1:30 | Lock screen shows cover, chapter, play/pause and skip. | Pauses from the headset; resumes — a few words are replayed |
| 3:00 | After an accidental scrub: "Back to 0:02:41" (first time, with a one-line hint). | Taps it |
| 4:00 | App swiped away and reopened: Home with **Continue** on the same book; the scan finished meanwhile without a dialog. | Taps Continue; audio within 2 s |

If the chosen folder holds nothing playable, the app says so, names what it can play, and offers "Choose another folder" (LR-FRU-7).

**(b) "I have nothing — I'd like a free book"**

| Time | The user sees | The user does |
|---|---|---|
| 0:00 | The same first screen. | Taps **Find a free audiobook** |
| 0:05 | Catalogue: focused search box ("Title, author or reader"); "Free public-domain audiobooks from LibriVox"; language chip preset to the device language; a few browse rows. | Types "pride and prej" |
| 0:20 | Results with title, author, reader or "group", duration and size. | Taps one |
| 0:30 | Book page: description, versions, chapters, and **Download and play (312 MB)**. | Taps it |
| 0:32 | On Wi-Fi it starts. On mobile data, first: "312 MB on mobile data?" with **Queue for Wi-Fi** (default) and "Use mobile data this once". | Chooses |
| 0:50 | Audio starts while the download continues ("Downloading 8 % — playing as it arrives"). The notification request appears as in (a). | Listens |
| 3:00 | If the signal drops: "Waiting for download — your place is saved", and playback resumes by itself. | Nothing |
| 5:00 | Quiet indicator: "Saved for offline listening". The book is in the library with a Downloaded badge; Home shows Continue. | — |

## 7. Anti-requirements (what listeners do not want)

- **AR-1** Accounts, sign-in, or any feature that needs a server of ours.
- **AR-2** Ads, upsell, rating prompts, "what's new" pop-ups, recurring tips, streaks or other gamified nagging.
- **AR-3** Telemetry or any network use the user did not ask for.
- **AR-4** Surprise mobile-data or storage use: automatic downloads, cover or metadata fetches on metered connections without consent.
- **AR-5** Destructive actions: delete-from-disk for the user's files, tag writing, renaming/moving/"organising" the library, files dropped into library folders, clean-ups that remove records automatically.
- **AR-6** Surprise audio: autoplay on launch, boot or connection; moving on to an unrelated book; resuming after a manual pause.
- **AR-7** Music-player baggage: shuffle, repeat, track queues, visualisers, an equaliser up front; "album/artist/track" wording instead of book/author/narrator/chapter.
- **AR-8** Percentage-based "finished", or any silent status change that removes a book from Continue listening.
- **AR-9** Modal dialogs for background events (scan results, missing books, finished downloads) or anything that interrupts audio to tell the user something.
- **AR-10** A mandatory folder layout or a manual "update library" step for basic use.
- **AR-11** Forced onboarding: carousels, tutorials, settings wizards, up-front permission requests.
- **AR-12** A flat list of dozens of settings; settings needed for core behaviour; settings that require a restart.
- **AR-13** A whole-book scrubber as the only way to seek; gestures as the only way to do anything.
- **AR-14** Bright flashes or sounds at night: white splash or dialogs in dark themes, a tone when the sleep timer fires.
- **AR-15** Guesses presented as fact: unconfirmed metadata matches, wrong-person author links, cover art applied from a loose web search.
- **AR-16** Silent degradation: an unsaved position, a skipped file or a stalled download must always be visible.
- **AR-17** Changing system volume, other apps' audio or screen-on behaviour without being asked.
- **AR-18** Catalogue or recommended titles mixed into, or placed above, the user's own shelves.
- **AR-19** DRM circumvention, or pretending protected files might play.

## 8. Where the owner's list needs tightening

- **OB-2** names no must-play set and no behaviour for unplayable or protected files → LR-PLY-11, LR-FRU-7.
- **OB-3 / OB-6 / OB-7** leave open the speed range and pitch, skip intervals, System/Black/High-contrast themes, and that "non-touch" means full keyboard operation → LR-PLY-1, 2; LR-THM-1, 7.
- **OB-5** gives no measurable guarantee and does not define "complete" → LR-RES-1..3, 9.
- **OB-9 with OB-14**: "download it and play it" conflicts with whole-archive downloads on slow links → LR-DSC-5. "App cache" is unsafe wording on Android, where caches can be cleared by the system or the user → §9 Q5.
- **OB-10** does not separate offline storage from deletion, nor say when the prompt may appear → LR-MIS-1, 2.
- **OB-11**: whole-file checksums are too slow for a NAS library and break when tags are edited → LR-MIS-6, 8; §9 Q6.
- **OB-13**: "all kinds of archives" hides the cases where seeking is inherently slow or impossible (solid, encrypted, split, nested) → LR-REL-5.
- **OB-14** should also forbid adding files to library folders and define "remove" → LR-MET-2, LR-LIB-3, LR-REL-1.
- **OB-16**: a wrong automatic match is worse than none; needs provenance, reversibility and consent for online lookups → LR-MET-1, 3; §9 Q7.
- **OB-17 / OB-18**: autoplay of the next book at night, and automatic downloads on mobile data or without storage limits, are hazards → LR-RES-17, LR-SER-3, LR-DSC-4, 12.
- **OB-19**: recommendations must be local, explained, dismissible and below the user's own shelves → LR-DSC-11.
- **OB-20**: social-profile links have low listener value and a high risk of wrong-person or stale links (many public-domain authors died long ago); prefer catalogue and encyclopaedia links, and show social links only from an identified record → LR-DSC-13.

## 9. Open questions for the PM (with recommended answers)

1. **Profiles or kids mode for shared devices?** Recommend: v1 ships Kids mode only (LR-LIB-13, 14); store a listener id with every progress, bookmark and history row from day one so full profiles can follow without a migration.
2. **What makes a book "finished"?** Recommend: accept LR-RES-9 — playing to the end, or stopping within an absolute 60 s of it (configurable 0–10 min); never a percentage; always undoable.
3. **Play while downloading, or whole archive first (OB-9 vs OB-14)?** Recommend: download the provider's original archive sequentially and play from the partial file (LR-DSC-5). Where a provider's archive cannot be read progressively, fall back to download-then-play with an honest estimate; do not switch to per-chapter files, which would break byte-identical export.
4. **Default at the end of a book in a series (OB-17)?** Recommend: offer on, autoplay off, per-series override for children's series, never autoplay while a sleep timer runs.
5. **Where do downloads and the listening database live (OB-14 says "app cache")?** Recommend: app-private persistent storage that the OS does not evict, with an optional user-chosen download location; export remains the way to keep copies beyond an uninstall.
6. **What is a book's identity for OB-11?** Recommend: a fingerprint of the audio content that ignores tag blocks and packaging, so re-tagging and archive↔folder keep state; computed cheaply first (sampled audio, durations, sizes) and strengthened lazily; ambiguous matches ask "same book?" rather than merging silently.
7. **Are online lookups for identification and covers (OB-16) on by default?** Recommend: local sources always; third-party lookups only after one plain-language consent the first time they would help; books downloaded from a catalogue use that catalogue's details without asking.
8. **Continuity between phone and laptop?** Recommend: v1 offers the manual backup/restore file only (LR-REL-3) and no accounts or servers, ever; later, an optional "sync folder" that merges the append-only listening log through the user's own file-sync tool. Keep the store mergeable now (event log, UTC times).

## 10. Sources

Fetched December 2026; findings paraphrased, no review text copied. The BookPlayer and Voice issue trackers could not be fetched, so those apps are represented by their public feature lists and one discussion thread.

- S1 Voice — feature listing: https://f-droid.org/en/packages/de.ph1b.audiobook/
- S2 Voice — discussion on grouping and folder detection: https://github.com/PaulWoitaschek/Voice/discussions/1314
- S3 Smart AudioBook Player — feature listing: https://www.bluestacks.com/campaign/ak.alizandro.smartaudiobookplayer/ms/
- S4 Smart AudioBook Player — review digest: https://grand-screen.com/apps/smart-audiobook-player/reviews/
- S5 Listen Audiobook Player — review: https://www.ghacks.net/2014/05/25/listen-audiobook-player-android/
- S6 BookPlayer — README: https://github.com/TortugaPower/BookPlayer
- S7 Audiobookshelf app — progress wrong for a downloaded book: https://github.com/advplyr/audiobookshelf-app/issues/808
- S8 Audiobookshelf app — volume not restored after sleep-timer reset: https://github.com/advplyr/audiobookshelf-app/issues/626
- S9 Audiobookshelf app — release notes v0.9.79: https://newreleases.io/project/github/advplyr/audiobookshelf-app/release/v0.9.79-beta
- S10 Cozy — removing a book deleted its files: https://www.github.com/geigi/cozy/issues/912
- S11 Cozy — open issues list: https://www.github.com/geigi/cozy/issues
- S12 Cozy — wrong paths with two library directories: https://bugzilla.redhat.com/show_bug.cgi?id=2290882
- S13 Cozy — review: https://itsfoss.com/news/cozy/
- S14 Emby — position lost and long books marked complete: https://emby.media/community/topic/140962-position-not-saved-for-the-last-hour-of-audiobooks
- S15 Emby — multi-file resume and "continue" list: https://emby.media/community/topic/109403-audiobook-tracks-not-marked-as-played-and-no-resume
- S16 Emby — pause during navigation prompts: https://emby.media/community/topic/129467-pausing-audiobook-playback-when-google-maps-is-speaking
- S17 VLC forum — forgotten position, ducking in the car: https://forum.videolan.org/viewtopic.php?p=537168
- S18 Android developer guide — audio focus: https://developer.android.com/media/optimize/audio-focus
- S19 Audible — analysis of store reviews: https://unstar.app/blog/audible-app-loses-your-place-player-frozen-reviews-2026
- S20 Plex forum — audiobooks on Android Auto: https://forums.plex.tv/t/request-audiobooks-on-android-auto/289983
- S21 Plex forum — screen-reader problems: https://forums.plex.tv/t/accessibility-for-impaired-users/665970
- S22 Libro.fm — accessibility-first design: https://blog.libro.fm/designing-libro-fm-with-an-accessibility-first-approach/
- S23 LibriVox app — headset cannot resume after a pause: https://forums.androidcentral.com/threads/librivox-app-keeps-losing-audio-focus-is-there-a-way-i-can-fix-this-myself.991547/latest
- S24 Libre LibriVox listener — feature listing: https://f-droid.org/en/packages/io.gitlab.libre_librivox_listener/
- S25 Pocket Casts — playback stopping with the screen locked: https://support.pocketcasts.com/article/playback-pausing-randomly-or-when-screen-is-locked/
- S26 Pocket Casts forum — earbud skip pauses playback: https://forums.pocketcasts.com/forums/topic/skip-and-rewind-using-sony-xm5-earbuds-pause-playback-on-android/
- S28 Audible — listening settings overview: https://www.androidauthority.com/audible-listening-settings-3667303/
- S29 Prologue — review: https://9to5mac.com/2020/09/06/plex-audiobooks/
- S30 Sirin Audiobook Player — feature listing: https://appgoblin.info/apps/com.sirin.android
- S31 Headset Rewind — utility listing: https://f-droid.org/en/packages/org.headsetrewind/
