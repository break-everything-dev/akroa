# Handoff: `dogear::containers`

Read-only access to user files and to the inside of archives, without unpacking (OB-13, OB-14).
Public headers: `modules/containers/include/dogear/containers/`. Tests: `modules/containers/tests/`.

## API

| Class / function | Purpose |
|---|---|
| `LocalFileAccess` | `FileAccess` for `file://`: list (hidden files off by default, links followed, loops and dangling links skipped), stat, read-only `QFile`. |
| `CompositeFileAccess` | Dispatches by `canHandle()`; `platform` adds the Android `content://` backend here. |
| `looksLikeArchive(name)`, `formatFromFileName(name)` | Cheap name check for the scanner. |
| `detectFormat(QIODevice&, hint)` | Authoritative, by content; a single `x.mp3.gz` is *not* a container. |
| `isFormatSupported(f)`, `supportedFormats()` | What this build can read (runtime answer). |
| `ArchiveReader` | `open(device, config, name)` → `entries()`, `entry(path)`, `openEntry(path)`; `attach()` reuses a parsed directory. |
| `ArchiveEntryDevice` | What `openEntry()` returns: read-only, seekable, `Unbuffered`; `lastError()`, `diagnostics()`. |
| `ContainerMediaOpener` | `MediaOpener`: `directUrl()` for file/http(s) (schemes in `Config`), `open()` for files and archive entries; LRU cache of parsed directories keyed by (URL, size, mtime). |
| `Config` | Memory budget, re-decode limit, deflate index span, bomb and entry-count limits, cache size. The module reads no settings. |

```cpp
LocalFileAccess files;                      // or a CompositeFileAccess
ContainerMediaOpener opener(files, config); // owned by app; thread-safe
const MediaLocator track = MediaLocator::archiveEntry(zipUrl, u"Book/01.mp3"_s);
if (auto url = opener.directUrl(track)) player.setSource(*url);
else if (auto dev = opener.open(track)) player.setSourceDevice(dev.value().get()); // keep dev alive
else report(dev.error());                   // Corrupt / Unsupported / PermissionDenied / NotFound / Io

auto reader = ArchiveReader::open(std::move(file), config, u"book.zip"_s);   // scanner
for (const ArchiveEntry &e : reader->entries()) { /* path, sizeBytes, crc32, modified, … */ }
```

## Format support

| Format | List | Read | Cheap seek | Needs libarchive |
|---|---|---|---|---|
| ZIP stored (LibriVox, IA) | central directory only | direct offset | yes, O(1), no buffering | no |
| ZIP deflated | yes | inflate | yes after first pass (access points) | no (zlib) |
| ZIP other methods (bzip2, lzma, zstd, …) | yes | **no** → `Unsupported` | – | – |
| ZIP64, UTF-8 flag / CP437, Info-ZIP Unicode path, prepended data | yes | yes | – | no |
| 7z (incl. solid), RAR4/5 | yes (headers) | sequential decode | within memory budget, else re-decode | yes |
| tar | yes (seeks past data) | sequential | within budget; back to entry start is free | yes |
| tar.gz / .bz2 / .xz / .zst | decodes stream once to list | sequential | within budget, else re-decode | yes (+ codec lib) |

Without libarchive (`-DDOGEAR_WITH_LIBARCHIVE=OFF` or not found) only ZIP is readable; other formats fail
with `Unsupported` and one warning per format is logged. Verified in `build/agent-containers-nola`.
Filters that libarchive would run as external programs are treated as unsupported.

## Memory and disk
- Stored ZIP: nothing buffered. Each device shares one `ByteSource` (the archive file, mutex-serialised reads).
- Deflated ZIP (`DeflateDevice`, zran technique): one 32 KiB window per access point, a point every
  `max(deflateIndexSpanBytes (1 MiB), size / (memoryBudgetBytes / 32 KiB))` of output, so the index stays
  within `memoryBudgetBytes`; plus ~192 KiB working memory. A seek decodes ≤ ~1 span once the index exists;
  the first visit to a position decodes up to it. Budget 0 still works (restart from the entry start).
- libarchive formats (`StreamDevice`): keeps the latest `memoryBudgetBytes` (min. one 64 KiB chunk) of
  decoded data. Forward seek = decode and discard. Backward seek beyond what is kept: decode again from the
  archive start if `precedingBytes + target ≤ maxRedecodeBytes` (plain tar: `target` only), else `seek()`
  returns false with `lastError()` = `Unsupported`. libarchive's own decoder state (e.g. LZMA dictionary)
  comes on top and is not bounded by us.
- **Solid 7z, backward seek**: within the kept window → memcpy. Beyond it → a new libarchive session
  re-decodes the solid block from its start, through every preceding entry, up to the target (counted in
  `diagnostics().decoderRestarts`); refused when that exceeds `maxRedecodeBytes` (default 256 MiB).
- Nothing is ever written to disk. `scratchDirectory`/`scratchCapBytes` are reserved (spill not built).

## Threading
- Devices: no thread affinity, timers or signals; use from any thread, one thread at a time. Several
  devices of one archive work concurrently (tested with two threads). Devices outlive their reader/opener.
- `ArchiveReader` is an immutable handle; `ContainerMediaOpener`, `LocalFileAccess` are thread-safe.
- libarchive calls run under a thread-local UTF-8 `LC_CTYPE` (restored after) so 7z names survive a
  process in the "C" locale.

## Security limits (all in `Config`)
Entry count (`maxEntryCount` 200k), central directory size (64 MiB), per-entry decoded size (16 GiB),
compression ratio (200:1 above 64 MiB; checked before decoding, and while listing compressed tar).
All ZIP offsets/sizes are bounds-checked against the file; sizes that lie produce `Corrupt` on read, never
over-allocation. `..`, NUL and >4096-char paths are dropped (`skippedEntryCount()`). Encrypted entries
(ZIP traditional/AES, 7z) → `PermissionDenied`; split ZIP → `Unsupported`. Source devices must be read-only.

## Tests (`ctest -R containers`, all pass, ×3; 70 cases in archivereader)
Fixture listing/byte-compare/seeded random seeks for stored/deflated/two-books/flat ZIP, LibriVox ZIP, 7z,
tar, tar.gz; end-first reads; device after reader destroyed; two threads; QIODevice contract; 6 MiB
deflated entry with index-size and memory bounds; budget-0 deflate; lying headers; truncated copies;
corrupt fixture; encrypted zip/7z/7z-with-encrypted-headers; non-ASCII names (tar, 7z) in the C locale;
opener cache hit/miss and invalidation by replacement and by mtime; non-destructive proof (size, mtime,
SHA-256 of the whole `tests/fixtures/media` tree, nothing added) in every test executable.

## Not done yet
- Scratch-file spill for large compressed entries (Config fields reserved; stale-file cleanup not needed yet).
- Generated tests for ZIP64 and the UTF-8 name flag / CP437 / Unicode-path field (code exists, untested).
- Nested archives (`ContainerMediaOpener` resolves `outer.zip` + `inner.zip/01.mp3`; untested).
- Multimedia playback test through `QMediaPlayer::setSourceDevice`; performance benchmarks (10k-entry
  listing, stored entry in a 1 GB archive); ASan/UBSan run (PM to run).
- RAR untested (no `rar` tool here). ZIP CRC-32 is not verified on read (random access).
- No mid-entry error recovery in libarchive formats: a truncated tar.gz fails as a whole (`Corrupt`).

## Requests
- Fixtures (optional): a small RAR5 archive; a ZIP64 archive and a UTF-8-flag ZIP made by real tools.
- Windows/Android builds: provide `ZLIB::ZLIB` and (optionally) `LibArchive::LibArchive` targets before
  `modules/containers` is added; a static libarchive needs `LIBARCHIVE_STATIC` defined.
