# Akroa

*A feature-rich audiobook player.*

**Akroa** (AK-roh-ah) comes from the ancient Greek *akróasis* (ἀκρόασις):
a listening, or a work read aloud to an audience. Aristotle's *Physics*
was originally titled *Phusikē akroasis*, often rendered "lectures on nature".

Akroa plays audiobooks from folders, single files and never-unpacked
archives, remembers exactly where you were in every one of them, and can
stream or download free public-domain books: the catalogue is LibriVox's, the
recordings are stored by the Internet Archive. It runs on Android, Linux and
Windows from one Qt 6 codebase, and it never modifies your files.

Akroa is an independent project. It is not affiliated with, endorsed by or
sponsored by LibriVox, the Internet Archive, Wikidata or any site it links to.

> Work in progress. See [`docs/STATUS.md`](docs/STATUS.md) for what works today.

## Install

There is no release yet. Every change to `main` is built, and the results can
be downloaded: open the latest green run of
[CI](https://github.com/break-everything-dev/akroa/actions/workflows/ci.yml?query=branch%3Amain+is%3Asuccess),
and under *Artifacts* take the one for your system. GitHub asks you to sign in
and packs each into a zip. The run's summary lists the SHA-256 of every file.

| System | Artifact | Then |
|---|---|---|
| **Linux**, 64-bit x86, as new as Ubuntu 24.04 (glibc 2.39) | `akroa-linux-x86_64-appimage` | Make `Akroa-x86_64.AppImage` executable (`chmod +x`) and start it. It adds no menu entry, file type or service |
| **Windows** 10 or 11, 64-bit | `akroa-windows-x64` | Unpack the folder anywhere and start `akroa.exe`. If Windows misses `VCRUNTIME140.dll`, run `vc_redist.x64.exe` from the same folder first. The program is not signed, so Windows may ask before the first start |
| **Android** 9 or newer, 64-bit ARM | `akroa-android-arm64-v8a-apk` | Open the APK on the phone and allow your browser or file manager to install it |

**Updating** keeps your library, positions and settings: replace the AppImage
or the Windows folder with the new one, or install the new APK over the old
one. The exception is an Android artifact whose name ends in
`-temporary-key`. It is the same app, but signed for that one build, and
Android installs it only after the one you have is removed, together with its
data. Save a backup outside the app first (*Settings › Backup & storage › Back
up now*).

## Your data

Akroa only reads your audiobooks. What it writes goes to these places and
nowhere else, and *Settings › Backup & storage* shows the folder:

| | Library, covers, downloads, weekly backups | Settings | Drawing cache |
|---|---|---|---|
| **Linux** | `~/.local/share/Akroa/Akroa/` | `~/.config/Akroa/Akroa.conf` | `~/.cache/Akroa/` |
| **Windows** | `%LOCALAPPDATA%\Akroa\Akroa\` | the registry key `HKEY_CURRENT_USER\Software\Akroa\Akroa` | `cache` in the same folder |
| **Android** | the app's private storage | the same | the same |

The library, `akroa.sqlite`, is personal: it holds which books you have, where
you are in them, your bookmarks and your listening history. `downloads` can be
large; how much it may take is a setting, 5 GB at first. The other files are
small.

To keep all of it in a folder of your choice, on another disk or next to the
program, start Akroa with `--data-dir <folder>` (Linux and Windows). That
folder then holds the settings too, and nothing is written elsewhere.

## Remove Akroa

Removing Akroa never touches your audiobooks, or books and backups you saved
outside it. Keep a backup if you may come back: *Settings › Backup & storage ›
Back up now*.

- **Linux**: delete the AppImage. Your data stays until you delete it too:
  `rm -r ~/.local/share/Akroa ~/.config/Akroa ~/.cache/Akroa`
- **Windows**: delete the program's folder. Your data stays until you delete
  the folder `%LOCALAPPDATA%\Akroa` and the registry key, for example with
  `reg delete HKCU\Software\Akroa /f` in a command prompt.
- **Android**: uninstalling deletes everything at once, **including
  downloaded books and the weekly backups**. Copy out what you want to keep
  first: *Export a copy…* for a downloaded book, *Back up now* for the rest.
- If you used `--data-dir`, delete that folder.

## Command line

Akroa is a graphical app; there is no way to use it without its window.
`akroa --help` lists its one option of its own, `--data-dir`. Builds made for
development have more, which open a page or save a picture of the window for
tests; they are not in the builds above and may change at any time.

## Network use and privacy

Playing your own books needs no network. Akroa has no account, no analytics,
no crash reports and no update check, and nothing is ever sent to this project.
It contacts only the services below, always over https, and only for the
reasons given:

| Service | When | What is sent |
|---|---|---|
| **LibriVox** (`librivox.org`), the catalogue. [About LibriVox](https://librivox.org/pages/about-librivox/) | You open *Discover*, search or browse there, open one of its books, or press *Look for free books on LibriVox* on an author's page. With *Include free books from LibriVox* switched on (off by default), also at each start | What you search for: a title, a genre, an author's name or a book's number. For suggestions, up to three authors or genres you listen to |
| **Internet Archive** (`archive.org`), which stores the recordings. [Terms and privacy](https://archive.org/about/terms) | Covers from the catalogue are on screen, you play a book without downloading it, or a book downloads | The address of the cover, recording or archive |
| **Wikidata** (`wikidata.org`), for links about an author. [Privacy policy](https://meta.wikimedia.org/wiki/Privacy_policy) | Only with *Find author links on Wikidata* switched on (off by default), when you open a LibriVox book or one of its authors | The author's LibriVox number |

Like any website, each of them also sees your IP address, and that the request
comes from Akroa and which version. Links to other sites open in your browser.

*Settings › Privacy › Offline mode* stops all of it. The app shows the same
list under *Settings › Privacy › What Akroa sends, and to whom*.

## Build

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Requires CMake ≥ 3.24, a C++20 compiler and Qt ≥ 6.4. Details per platform
are in [`docs/BUILDING.md`](docs/BUILDING.md).

## Find your way around

| | |
|---|---|
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | How the code is organised and the rules it follows |
| [`docs/DECISIONS.md`](docs/DECISIONS.md) | Why things are the way they are |
| [`docs/product/`](docs/product/) | What the app must do, and for whom |
| [`docs/research/`](docs/research/) | Facts the design is built on |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | Coding rules and the definition of done |

## Licence

MIT. See [`LICENSE`](LICENSE). The builds also contain third-party
components under their own licences (Qt, FFmpeg, TagLib, libarchive and
others): [`NOTICE`](NOTICE) lists them, and the texts come with every build
and are in the app under *Settings › About › Licences*.
