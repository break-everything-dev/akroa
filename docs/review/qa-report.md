# Dogear: independent QA report

_Reviewer: independent QA (black-box, plus a few source lookups to pin findings). Date: 2026-12-13.
Build: `build/pm-full` (Debug + ASan/UBSan), Linux, Xvfb 1920×1200, GStreamer backend, PulseAudio null sink.
Every screenshot cited is under `build/qa-shots/`._

## Verdict

The engine does what matters most. Exact resume across files, zip, 7z, tar.gz and m4b chapters works; a
`kill -9` during playback lost about 3–4 s. Moving or renaming a book keeps its record (same id, position
and bookmark), even when six other books have byte-identical audio. Deleted books get one combined,
non-blocking "keep" prompt and come back automatically. Seventeen library files kept the same sha256 and
mtime through every scenario. The design is distinctive and consistent across phone, tablet and laptop and
all five themes. It is **not release-ready**. On Linux with Qt's own (non-native) folder dialog, the
first-run "Add my audiobooks" action adds nothing, and the only other place to manage folders shows "This
page is not built yet." A finished book that is reopened at launch is silently rewound to 0:00, so
"Mark as unfinished" no longer restores the position. Tapping an author opens a page that says they have
no books. The library can be filtered by status only. There are **0 P0, 5 P1, 10 P2 and 10 P3** findings.

## Findings (ranked)

| ID | Sev | Req | What I did | What happened vs expected | Evidence |
|----|-----|-----|------------|---------------------------|----------|
| QA-1 | P1 | OB-1, LR-FRU-1/2, LR-LIB-2 | Fresh data dir, laptop. Clicked "Add my audiobooks", typed `/tmp/qa/lib` in Qt's folder dialog, clicked **Choose**. Repeated 3 times (also with Return). | Dialog closed; **no folder added, no scan, no message**. `library_roots` holds only `Downloads`, 0 books. Expected: folder added and a progressive scan. Probable cause (unverified): `AppBackend::pickFolder` connects to `QFileDialog::urlSelected` (`app/backend/AppBackend.cpp:166`), which the widget-based dialog may not emit. `pickImage` (manual cover, OB-12) uses the same pattern. No test covers `pickFolder`. | `01c-before-choose.png`, `01d-after-choose3.png` |
| QA-2 | P1 | LR-LIB-2, LR-MIS-1/9, OB-8 | Settings › Library › Library folders › **Manage**. | "This page is not built yet." The UI has no other way to list, add (besides first run), remove or rescan folders. With QA-1, a Linux user without a native dialog cannot add books at all. | `14-manage-folders-laptop.png`, `14-settings-library-laptop.png` |
| QA-3 | P1 | OB-5, LR-RES-3, LR-RES-10, AR-8 | Long book at 0:50 → Mark as finished → quit → relaunch (no action). Then Mark as unfinished. | At launch the player opens the finished book **at 0:00** (log: `opened book #3 at 0 ms`) and shows "Jumped from 0:50 · Go back" with no user action. Mark as unfinished then saves `position_ms=0` (was 46 299). Within a single session, unfinish restores correctly (50 000). Expected: only an explicit Restart sets 0:00. | `04b-relaunch-finished-book.png`, `04-finished-after-restart.png`, `04-unfinished.png`; DB `3\|0\|0\|0\|1\|1` after unfinish |
| QA-4 | P1 | OB-16, OB-20 | Book details of Pride and Prejudice → clicked author "Jane Austen". | Person page says **"No books by Jane Austen yet."**, but 7 Jane Austen books are in the library. No bio, no links. Via route the name is empty ("No books by  yet."). | `19b-author-click-laptop.png`, `19-real-person-6-phone.png` |
| QA-5 | P1 | LR-LIB-5, LR-MIS-3, OB-16 | Library: looked for filters; opened sort menu. | Only status chips (All / In progress / Not started / Finished). Missing: author, narrator, series, genre, tag, language, local/downloaded and **missing** filters. Sort has all 7 options (good). | `02-library-laptop.png`, `15-sort-menu.png` |
| QA-6 | P2 | LR-MIS-1 | Renamed the whole library root away and rescanned. | DB correct (nothing flagged missing, no OB-10 prompt; log "library root #2 is offline"). But **every tile shows "Missing / Files missing"** instead of "Storage offline". | `09-root-offline-library.png`, `09-root-offline-home.png` |
| QA-7 | P2 | LR-FRU-5, LR-MIS-3 | Same state; looked at Now Playing. | "This part of the book could not be played." It does not name the file, does not say the place is saved, and offers no Locate… / next step. | `09-root-offline-library.png` (player panel) |
| QA-8 | P2 | AR-16, LR-FRU-5/7 | First scan of the fixture library, which includes `corrupt.zip`. | Toast "Found 10 new books." Log says `1 failed` (Corrupt). The failure appears nowhere in the UI. Expected: named, calm report. | `02-home-after-scan-laptop.png`; log `scan done: 10 new … 1 failed` |
| QA-9 | P2 | AR-2, AR-9 (spirit), LR-SLP-8, LR-THM-8 | Normal launches, phone/tablet/laptop. | "Your library is up to date." toast on **every** launch, including first run with no folders. Toasts stack two high, **cover the phone player's Speed/Sleep/Chapters/Bookmark row** for ≥10 s, cover the Downloads empty-state button, and draw above modal scrims. | `01-firstrun-phone.png`, `11-nowplaying-phone.png`, `19-real-montage.png`, `22-tablet-library-800x1100.png`, `16-remove-dialog.png` |
| QA-10 | P2 | LR-PLY-10 | `--load-book 4 --seek N` (folder P&P; third MP3 is 4.075 s, CBR 16 kb/s), quit, read DB. | N=5500/6500 exact. **N=7000, 7500, 8000, 8500 all land at 6896 ms** (track offset 1.777 s). Same on the tar.gz copy. m4b and the 30 s files were exact. Root cause unverified. | command output (§ notes) |
| QA-11 | P2 | LR-DSC-8, LR-FRU-4 | Offline; `--route catalog:treasure-island`. | Empty shell: blank cover, no title/author, **enabled "Download (0 MB)"**, "< 1 min, 0 MB to download". Expected: offline state + Retry, as Discover does. Whether it is reachable offline from the UI is unverified. | `19-real-montage.png` (right), `17-real-discover-offline-phone.png` |
| QA-12 | P2 | LR-THM-7 | Pressed `?` and F1 on Now Playing. | Nothing; no shortcut sheet exists (no binding in `Main.qml`). Space, ←/→, Ctrl+←/→, Ctrl+Z, [ ], B, T, S, C, N, Ctrl+F, Ctrl+1…4, Ctrl+, all worked. The focus ring is visible and moves. | `11-f1-phone.png`, `21-focus-ring-tab1-vs-tab10.png` |
| QA-13 | P2 | LR-THM-3, LR-THM-8 | Text 200 %, 360×640, Now Playing. | The player scrolls and the transport row falls below the fold (play button half visible). At 412×915 it reflows well (secondary actions become 2×2). | `12b-text200-360-montage.png`, `12-text200-montage.png` |
| QA-14 | P2 | LR-LIB-11 | Book details (folder book, m4b). | No format/codec, no "Show in file manager", no total size. Location, narrator, provenance ("from file tags") are shown (good). | `04-book-details-laptop.png`, `16-book-details-pp.png` |
| QA-15 | P2 | LR-DSC-1 | Mock Discover screenshots. | Search covers title / author surname and genre chips only. **No language filter (should default to device languages) and no reader filter.** | `18-mock-catalog-montage1.png` |
| QA-16 | P3 | LR-RES-8 | P&P at 6.9 s of 9.2 s, chapters 1–2 "Played". | Book page says "Not started, < 1 min" next to a **Resume** button. Consistent with the 10 s rule, but confusing. | `16-book-details-pp.png` |
| QA-17 | P3 | LR-PLY-4 | Speed 1.2×, Now Playing. | Middle reads "1 min left at 1.2×", but chapter remaining "−0:20" is not speed-adjusted. | `11-player-after-keys-phone.png` |
| QA-18 | P3 | LR-MIS-2 | Review dialog for 2 missing books. | Several copies are all called "Pride and Prejudice · Jane Austen". No path or format, so you cannot tell which copy vanished. Same problem with identical tiles in Library. | `08-missing-review-laptop.png`, `02-library-laptop.png` |
| QA-19 | P3 | LR-THM-1 | Theme chooser. | A single "High contrast" choice. HC dark is reachable only when the OS is dark (`Theme.qml modeFor`). | `13-theme-chooser-laptop.png` |
| QA-20 | P3 | – | Library tiles. | Subtitle swaps the author for the status ("Finished", "Files missing"), so author info disappears. | `22-tablet-library-800x1100.png`, `09-root-offline-library.png` |
| QA-21 | P3 | – | Library search "savage" (6 hits). | Header still says "11 books". | `15-library-montage.png` |
| QA-22 | P3 | – | First run, laptop. | Headline wraps with a widow: "…where you left / off". | `01-firstrun-laptop.png` |
| QA-23 | P3 | LR-THM-3 | Phone at 200 %. | Bottom-bar label truncates to "Downlo…" (spec caps nav labels at 130 %). Home tiles truncate titles. | `12-text200-montage.png` |
| QA-24 | P3 | LR-THM-8 | Phone library. | Filter chips wrap so that "Finished" sits alone on a second row. Chips are about 36 px tall, under 48 dp (unverified in dp). | `02-library-phone.png` |
| QA-25 | P3 | – | Read `docs/STATUS.md`. | Says Discover/Downloads/Person/Series/Edit are "Not yet", but all exist in the app. Status is out of date. | – |

**Notes for QA-10:** `seek 5500 -> 5500|2|381`, `seek 6500 -> 6500|2|1381`, `seek 7500 -> 6896|2|1777`,
`seek 8500 -> 6896|2|1777`; tar.gz `seek 7000 -> 6896`.

**Verified OK (selected):** resume in multi-file folder (`3500 → track 1 @1437`), zip, 7z, tar.gz, m4b chapter
("The Machine"); 12 s of play into file 2 then quit → relaunch `opened book #3 at 45393 ms in track 1`, Continue
listening card with Resume (`03c-home-continue-laptop.png`); no autoplay at launch; Mark finished + Undo toast
(`04-mark-finished-laptop.png`); B adds a bookmark with no dialog; relocation (`1 relocated`, same id, position and
bookmark kept); missing → combined notice, keep default, `2 revived` on return (`08-*.png`); Remove from library
dialog says files are never deleted, keep history on by default (`16-remove-dialog.png`); end-of-chapter sleep
timer stopped at 30 067 ms = start of Part 2 (`20-sleep-eoc-montage.png`); per-book speed persisted; theme switch
is immediate (`13-after-dark-laptop.png`); search by narrator; empty-search state offers Discover.
**OB-14:** 17 files (fixtures + a generated 3×30 s MP3 book) had identical sha256 and mtime before and after all
scenarios. No files were added to library folders.

**Not tested here:** sleep fade/extend/next-day marks (LR-SLP-3..5; timing), audible gaps on file/speed changes,
screen readers, real touch, media keys/MPRIS, real LibriVox browse/stream/download/export (sandbox offline),
Android/Windows. The automated suite (`ctest`) was not re-run.

## Requirement coverage (owner brief)

| ID | Status | Note |
|----|--------|------|
| OB-1 | Met | Folder of 3 MP3s → one book in filename order; disc/track order per tags. (Adding a folder from the UI: see QA-1.) |
| OB-2 | Partly | Exercised mp3 (CBR/chaptered), m4b/AAC, zip, 7z, tar.gz. Other codecs only per automated tests. Seek inaccuracy QA-10. |
| OB-3 | Partly | Phone/tablet/laptop layouts adapt well; keyboard works. Touch not testable; QA-13. |
| OB-4 | Not testable here | Linux only; Android/Windows known not done. |
| OB-5 | Partly | Exact resume everywhere tested, crash loss ≤ 5 s, finish/undo good; QA-3 breaks finish → reopen → unfinish. |
| OB-6 | Met | 5 transport + speed/sleep/chapters/bookmark, uncluttered; speed sheet 0.5–4× with presets. |
| OB-7 | Met | Light, Sepia, Dark, Black, High contrast; immediate. HC-dark caveat QA-19. |
| OB-8 | Met | 11 categories → groups → rows, search, "Show advanced settings", per-page reset. One page unbuilt (QA-2). |
| OB-9 | Not testable here | Offline sandbox. Mock shows listen-now, queue, metered confirm, Downloads states. |
| OB-10 | Met | One combined non-blocking notice, Review dialog, keep default, history kept, auto-revive. |
| OB-11 | Met | Move+rename → `relocated`, same id/position/bookmark, also with duplicate-content books. |
| OB-12 | Partly | Embedded art (m4b) and `cover.jpg` (folder + inside archives) used. "Choose a cover image…" exists but untested; likely affected by the QA-1 mechanism (unverified). |
| OB-13 | Met | Stored/deflated zip, 7z, tar.gz, LibriVox zip; two-book zip → 2 books; corrupt zip skipped (silently, QA-8). |
| OB-14 | Met | Hashes and mtimes unchanged; remove-from-library never deletes. Export not testable offline. |
| OB-15 | Met | Answered in `docs/research/open-audiobook-sources.md` (documentation only). |
| OB-16 | Partly | Author/narrator/year/description from tags, path and sidecar; narrator search works. Person page wrong (QA-4), no facet filters (QA-5). |
| OB-17 | Not testable here | No series fixtures. Setting "Stop and offer the next book in the series" exists; mock Series page. |
| OB-18 | Partly | Auto-download settings exist (off by default). Per `docs/handoff/app.md`, recommended LibriVox titles never qualify (size unknown). |
| OB-19 | Not testable here | No recommendation shelf appeared with a local-only, history-light library. |
| OB-20 | Partly | Mock Person page has Wikipedia/Wikidata/Gutenberg links. The real Person page has none (QA-4); no social profiles seen. |
| OB-21 | Partly | Mock catalogue page has a Wikipedia link. Real one not testable offline; no wiki link on local book pages. |
| OB-22 | Partly | Mock: catalogue page, links and "Listen now without downloading" need no download. Real flow untestable offline. |

## Visual review

**Five strongest**
1. **A real identity.** Literata titles over Atkinson Hyperlegible, a bookcloth-green/gilt palette and the accent
   dog-ear on in-progress covers. Generated cloth covers lettered with the title make an art-less library look
   intentional (`02-library-laptop.png`, `03c-home-continue-laptop.png`).
2. **Themes done properly.** Dark (green-black + gilt), true Black and Sepia are warm and coherent. Accent, dog-ear,
   sliders and play button all follow, and the switch is instant (`12-themes-player-montage.png`,
   `13-after-dark-laptop.png`).
3. **Now Playing hierarchy.** A large cover, then "Chapter 2 of 3" and the chapter title in serif, two progress
   bars, and a dominant 72 px play button flanked by labelled skips. Four labelled secondary actions reflow to
   2×2 at 200 % (`11-player-after-keys-phone.png`, `12-text200-montage.png`).
4. **Adaptive shell.** Bottom bar → icon rail → sidebar with a docked player, with consistent icons, labels and
   selection pills. The mini-player gives one-tap Continue on every screen (`22-tablet-library-800x1100.png`).
5. **Honest, calm copy and sheets.** The missing-books and remove dialogs, "Dogear only reads your files", the
   empty-search next step and the metered sheet defaulting to "Wait for Wi-Fi". The sleep sheet offers its last
   choice first, plus end of chapter (`08-missing-review-laptop.png`, `10-sleep-sheet-phone.png`).

**Five weakest**
1. **Toasts** are the noisiest element. They repeat every launch, stack, hide the player's secondary row and sit
   above scrims (QA-9).
2. **Unfinished surfaces leak into normal flows.** "This page is not built yet.", the empty Person page and the
   blank catalogue shell with "Download (0 MB)" (QA-2, QA-4, QA-11).
3. **Duplicates are indistinguishable.** Seven identical "Pride and Prejudice" tiles and dialog rows, with no
   format/source/path cue anywhere except deep in details (QA-18).
4. **Laptop space is wasted.** Home is one shelf on a mostly empty canvas, and the Continue card stretches to
   980 px with an empty right half. Meanwhile Settings squeezes four columns so the detail pane gets about
   430 px and "Show advanced settings" wraps word by word (`03c-home-continue-laptop.png`,
   `14-settings-cats-bottom-laptop.png`).
5. **Small craft slips.** Headline widow on first run, "15/30" numerals crammed into the skip arrows, filter chips
   wrapping a lone "Finished", "11 books" not following search, and a thin chapter-span bar that reads poorly as
   book progress (QA-21..24, `05-m4b-resume-chapter.png`).
