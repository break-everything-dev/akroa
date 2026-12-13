# Handoff: `modules/metadata` (dogear::metadata)

Offline evidence for one book: tags, sidecars, names → one merged `Book` with per-field
provenance. Depends on core + TagLib (private, pimpl-free: no TagLib in public headers).
Never writes: TagLib sees a read-only `IOStream` whose write methods are no-ops (OB-14).
Logging category `dogear.metadata` (debug only, no tag contents). All APIs pure/thread-safe.

## API

```cpp
QFile f(path); f.open(QIODevice::ReadOnly);            // or an archive-entry QIODevice / QBuffer
Result<FileTags> t = TagReader::read(f, u"01.mp3"_s);    // tags, roles, series, chapters, pictures, raw
QList<Evidence> ev = evidenceFromTags(filesInPlayOrder, fileNames);       // TagDedicated + TagGeneric
ev += PathParser::toEvidence(PathParser::parse(u"Author/Series/1 - Title"_s));
ev += SidecarParser::parse(SidecarParser::detect(name, head), bytes).value(); // json/opf/nfo/cue/...
MergeResult m = MetadataMerger::merge({ev, storedBook, storedProvenance, storedChapters, durationMs});
// m.book, m.chapters, m.provenance (sorted), m.people (sort names), m.conflicted, m.uncertain
TrackOrder o = TrackOrdering::order(tracks, cuePlaylist);   // indices + basis + needsReview
QList<BookCandidate> b = BookGrouping::group(listing, {.isArchive = true});  // rules G1–G8
QList<CoverCandidate> c = CoverSelector::rank(query);       // best first (§3 steps 2–5)
LibriVoxMatch lv = LibriVoxRecognizer::recognize(input);    // S1–S5, IA identifier, confidence
```
Helpers: `normalize::` (cleanTitle, titleKey, splitPeople, personKey, sortNameFor, parseSeries,
languageCode, isbn/asin, htmlToPlainText, finalizeChapters …), `SidecarParser::parseIaFiles`
(+`IaFileList::originalAudio`), `parseOverDriveMarkers`, `CoverSelector::embeddedCovers`.

## TagLib 1.13 vs 2.x
- Built and tested here against system TagLib **1.13.1** only. Version guards
  (`TAGLIB_MAJOR_VERSION`) cover the 2.x `IOStream` offset types and the MPEG/FLAC constructor
  order; they follow the 2.x headers but were **not compiled** against 2.x. CMake prefers an
  existing `TagLib::tag` target (FetchContent), then pkg-config, then `find_package(TagLib)`.
- MP4 chapters: 1.13 has none, so `src/Mp4Chapters.cpp` reads the QuickTime chapter text track
  (preferred) or Nero `chpl` itself, every offset bounds-checked. Used on 2.x too (deterministic).
- Matroska (`.mka`): 1.13 → `ErrorCode::Unsupported` (tested). ≥ 2.2 → tags via `properties()`.
- ID3 CHAP/CTOC, APIC, TXXX, COMM, WOAF; MP4 atoms incl. ©nrt/©mvn/©mvi/shwm/stik/freeform;
  Xiph (+CHAPTERxxx, pictures), FLAC pictures, ASF, APE, RIFF INFO; OverDrive markers.

## Field precedence implemented
Weights are the §6.5 table (`Evidence.cpp`, plus FfMetadata/IaFiles rows of my own). Per field:
equal normalised values form a group; each family (all tags / all path rows / each sidecar)
counts once with its max weight; confidence = 1 − Π(1 − w). Ranking: groups ≥ 0.70 before groups
below; then **stronger `MetadataSource`** (User > Sidecar > Catalog > EmbeddedTags > Path), then
confidence, then key. < 0.40 not accepted; 0.40–0.69 → `uncertain`; runner-up ≥ 80 % →
`conflicted` (never for descriptions). Locked provenance is never changed; an unlocked stored
value from a stronger source with confidence ≥ 0.70 is kept (core's "never overwritten by a weaker
source"). Tag conventions: album artist .80, AUTHOR .80, artist .65, "X read by Y" .70; narrator:
dedicated .90, composer .70 (.50 without audiobook hint), artist extras .50; series: dedicated
.90, movement .90/.60 (shwm/audiobook), grouping .60, album sort .40, title pattern .45; values
in < 60 % of files halved. §6.6 rules 2 (folder author ⊂ tag artists → rest are narrators),
3 (disc label / truncated album → folder title), 4, 5 (self-narration needs a dedicated
source) and 8 (majority across files) are implemented. Chapters: User > metadata.json > cue >
ffmetadata > embedded > file boundaries, rejected if they start past the audio (+2 s).

## Decisions / deviations
- `folder_name_cases.tsv`: **77/77** rows pass as specified; no row needed a judgement call.
  `Discworld/Terry Pratchett - Equal Rites` keeps the ABS reading and sets `ambiguous` (tested).
- AUTHOR is read before ARTIST in every tag family. File-name-equal titles are kept (an m4b
  titled like its file is right).
- Cover "ignore < 4 KB" applies only when pixel size is unknown: the fixture `cover.jpg` is
  1994 bytes at 240×240. Callers pass sidecar dimensions (QImageReader); embedded are measured.
- Grouping `needsReview` = structural ambiguity (G2/G3 split, G5, user root, conflicting album
  tags), not every 0.7 decision; `confidence` still follows G8.
- Track tags count only when unique per disc; complete (gap-free) to override file names.

## Not done yet
- TagLib 2.x build untested; Matroska chapters/attachments; FLAC CUESHEET; legacy COVERART;
  CTOC order (CHAP are sorted by time); APE tags in MP3 only when no ID3v2.
- Sidecars: `metadata.abs`, `.m3u/.m3u8`, OGM/Audacity chapter lists; multi-FILE cue sheets give
  play order only (no per-file chapter offsets).
- LibriVox: numeric id needs the catalogue index (S6/S7 belong to `catalog`); S1 needs caller md5s.
- Grouping: sibling disc archives, split archives, nested archives, track continuation across
  `Part N` folders (album corroboration only), folder-as-series evidence from G3.
- Merger: one series per book; edition note/abridged flag computed but not stored; "probable"
  person matches (A. Conan Doyle ~ Arthur Conan Doyle) not merged; online rule 7 not applicable.

## Core change requests
1. `ChapterSource::Sidecar` — metadata.json/ffmetadata chapters are reported as `CueSheet`.
2. `Book::audioReleaseYear` beside first-published `year` (§6.6 rule 6); `editionNote`, `abridged`.
3. A sort name on `Contributor` (merger returns `MergeResult::people` meanwhile; OPF file-as unused).
4. `externalid::Goodreads`, `externalid::Google` (OPF ids are stored under lower-case scheme names).
