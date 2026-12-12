# Owner brief

This is the project owner's brief, lightly edited for readability. It is the
**minimum** scope, not the complete picture: the listener panel
(`listener-requirements.md`) extends it. Requirement IDs (`OB-n`) are referenced
from code reviews, tests and the traceability matrix.

The owner's stated goal: *"the best audiobook reader ever, including the code
being maintainable by whoever comes next."*

| ID | Requirement |
|----|-------------|
| OB-1 | Open audiobook **folders** seamlessly: a set of audio files (e.g. MP3s) in a folder is a single book. |
| OB-2 | Handle **as many file formats** as can be done seamlessly. |
| OB-3 | **Qt-based**, deployable at different screen sizes: widescreen (laptops) and portrait (phones), with decent support for both **touch and non-touch** devices even when widescreen (tablets vs laptops). |
| OB-4 | Cross-platform: **Android (highest priority)**, Linux and Windows. |
| OB-5 | The strength of an audiobook reader is its ability to **continue, mark complete and restart** books. The management system must be super-robust: it knows where the user left every book and continues on cue every time. |
| OB-6 | Standard audiobook controls (forwards, backwards, etc.) and **speed controls** in the player. Feature rich yet clutter free and intuitive for a new user. |
| OB-7 | **Themes**: dark, light, etc. |
| OB-8 | Modern UI that is super intuitive for a new user, with settings extensible enough for experienced users to customise as much as they like: **hierarchical settings**, not a flat list. |
| OB-9 | **Download** functionality linked to **LibriVox**: if the user wants something, download it and play it. |
| OB-10 | Something deleted from disk is **not automatically removed from history**. The user gets one **combined notification** ("we noticed X, Y and Z are gone from your local system — keep the record of their play, or delete it as well?"). **Keeping is the default**; it costs nothing and lets playback resume if identical files come back. |
| OB-11 | The library scan must be **relocation invariant** (checksums or similar): moving or renaming a book must not lose its state. |
| OB-12 | **Album art**: use art embedded in the file; automatically pick up image files the way media servers (Emby, Kodi) do; let the user add art by selecting an image manually. |
| OB-13 | Support **all kinds of archive files**: an archive that was downloaded and never unpacked is loaded exactly as a folder would be. |
| OB-14 | **Nothing may modify the audiobook files or archives.** The reader is non-destructive: zero risk to user data. Downloaded books live in an app cache; the user can **export** them, and the export is byte-identical to downloading from the LibriVox site. Downloads are not unzipped: the reader plays the zip as-is. |
| OB-15 | Question: *are there other open audiobook providers?* (Answered in `docs/research/open-audiobook-sources.md`.) |
| OB-16 | **Tagging**: authors, voice artists (narrators), book series, genre, topics, age group, etc., so navigating one's own library is easy. A smart, extensive system that works out *accurately* which audiobook this is, from MP3 tags, text files, or LibriVox, and keeps metadata very accurate. |
| OB-17 | **Next book in series** for multi-book titles, with a toggle to enable or disable it. |
| OB-18 | Optional **auto-download next book in series**, plus **download recommended titles** for taste-based downloads. |
| OB-19 | A very good **recommendation framework**: author/genre/etc. based for now, designed so it can later move to AI-based personalisation. |
| OB-20 | UI **links for authors**: wiki, Facebook, X and other profiles. |
| OB-21 | UI **link to the book's wiki page**. |
| OB-22 | OB-20 and OB-21 (and catalogue browsing in general) must **not require downloading** the audiobook in the case of LibriVox. |

## Working agreement

- The owner is in the back seat; the project manager makes the calls and
  records them in `docs/DECISIONS.md`.
- Programming best practices are not optional. See `CONTRIBUTING.md`.
