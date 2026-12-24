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

MIT. See [`LICENSE`](LICENSE). Release builds also contain third-party
components under their own licences (Qt, FFmpeg, TagLib, libarchive and
others); see [`NOTICE`](NOTICE).
