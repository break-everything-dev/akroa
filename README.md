# Akroa

*A feature-rich audiobook player.*

**Akroa** (AK-roh-ah) comes from the ancient Greek *akróasis* (ἀκρόασις):
a listening, or a work read aloud to an audience. Aristotle's *Physics*
was originally titled *Phusikē akroasis*, often rendered "lectures on nature".

Akroa plays audiobooks from folders, single files and never-unpacked
archives, remembers exactly where you were in every one of them, and can
stream or download free books from LibriVox. It runs on Android, Linux and
Windows from one Qt 6 codebase, and it never modifies your files.

> Work in progress. See [`docs/STATUS.md`](docs/STATUS.md) for what works today.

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
