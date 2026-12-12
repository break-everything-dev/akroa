# Product brief

The **minimum** scope of Akroa, not the complete picture: the listener panel
(`listener-requirements.md`) extends it. Objective ids (`OB-n`) are referenced
from code reviews, tests and the traceability matrix.

Two goals sit above the list: an audiobook reader people can rely on, and code
that a new maintainer can pick up.

| ID | Objective |
|----|-----------|
| OB-1 | Open audiobook **folders** seamlessly: a set of audio files (e.g. MP3s) in a folder is a single book. |
| OB-2 | Handle **as many file formats** as can be done seamlessly. |
| OB-3 | **Qt-based**, deployable at different screen sizes: widescreen (laptops) and portrait (phones), with decent support for both **touch and non-touch** devices even when widescreen (tablets vs laptops). |
| OB-4 | Cross-platform: **Android**, **Linux** and **Windows** from one code base. |
| OB-5 | The strength of an audiobook reader is its ability to **continue, mark complete and restart** books. Progress management must be robust: it knows where the listener left every book and continues on cue every time. |
| OB-6 | Standard audiobook controls (forwards, backwards, etc.) and **speed controls** in the player. Feature rich yet clutter free and intuitive for a new user. |
| OB-7 | **Themes**: dark, light, etc. |
| OB-8 | A modern UI that is intuitive for a new user, with settings extensible enough for experienced users: **hierarchical settings**, not a flat list. |
| OB-9 | **Download** functionality linked to **LibriVox**: find a book, download it and play it. |
| OB-10 | Something deleted from disk is **not automatically removed from history**. The listener gets one **combined notification** that names the missing books and offers to keep or delete their record. **Keeping is the default**; it costs nothing and lets playback resume if identical files come back. |
| OB-11 | The library scan must be **relocation invariant** (checksums or similar): moving or renaming a book must not lose its state. |
| OB-12 | **Album art**: use art embedded in the file; automatically pick up image files next to the audio, following the conventions media servers use; let the listener choose an image by hand. |
| OB-13 | Support **all kinds of archive files**: an archive that was downloaded and never unpacked is loaded exactly as a folder would be. |
| OB-14 | **Nothing may modify the audiobook files or archives.** The reader is non-destructive: zero risk to the listener's data. Downloaded books live in an app cache; they can be **exported**, and the export is byte-identical to downloading from the LibriVox site. Downloads are not unzipped: the reader plays the zip as-is. |
| OB-15 | Survey other open audiobook providers. (See `docs/research/open-audiobook-sources.md`.) |
| OB-16 | **Tagging**: authors, voice artists (narrators), book series, genre, topics, age group, etc., so navigating a library is easy. The system works out *accurately* which audiobook this is, from MP3 tags, text files, or LibriVox, and keeps metadata accurate. |
| OB-17 | **Next book in series** for multi-book titles, with a toggle to enable or disable it. |
| OB-18 | Optional **auto-download next book in series**, plus **download recommended titles** for taste-based downloads. |
| OB-19 | A good **recommendation framework**: author/genre/etc. based for now, designed so other strategies can be added later. |
| OB-20 | UI **links for authors**: encyclopedia, social and other profiles. |
| OB-21 | UI **link to the book's encyclopedia page**. |
| OB-22 | OB-20 and OB-21 (and catalogue browsing in general) must **not require downloading** the audiobook in the case of LibriVox. |

## Working agreement

- Decisions are recorded in `docs/DECISIONS.md`.
- Programming best practices are not optional. See `CONTRIBUTING.md`.
