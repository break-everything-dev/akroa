# Metadata identification and enrichment

Research for OB-1, OB-11, OB-12, OB-16, OB-17, OB-20, OB-21, OB-22. Written for
engineers: every rule here is meant to be coded against, and the fixtures in
`tests/fixtures/metadata/` exercise the parsers described.

**Verification markers.** Research was done through a search/fetch tool with no raw
network access, and several hosts (GitHub source trees, Wikidata, Wikipedia,
`archive.org/metadata`) refused the fetcher. Every claim therefore carries one of:

- **[V]** verified in this research session against the source listed in section 8.
- **[U]** **unverified**: from the researcher's prior knowledge, or inferred. Confirm
  against the primary source before relying on it. Where an unverified fact is
  load-bearing, the text says how to verify it cheaply.

Standing constraints: Dogear never writes to audio files, archives or their folders
(OB-14). All metadata lives in the app database. A field the user edited is locked and
no automation may overwrite it. Online lookups are optional, off-by-default-capable,
cached, and rate-limited.

---

## 1. Local evidence sources, ranked

Ranking is by how much an implementer should trust the source for *identity* (which
book is this) when nothing else is known. Section 6 turns this into per-field weights.

| Rank | Source | Reliably yields | Main failure modes |
|---|---|---|---|
| 1 | Content hash matched against a catalogue file list (IA `_files.xml`, IA metadata API) | Exact item, per-file section mapping | Needs the XML or a network call; re-encoded files never match |
| 2 | Sidecar written by a library tool: Audiobookshelf `metadata.json`, Calibre/ABS OPF | Everything, curated | Stale after a re-tag; may describe an *ebook* edition; one sidecar in a folder of several books |
| 3 | Dedicated embedded keys: `SERIES`, `SERIES-PART`, `NARRATOR`/`©nrt`, `ASIN`, `ISBN`, `MVNM`/`MVIN` | Series, position, narrator, identifiers | Only present in deliberately tagged files |
| 4 | Generic embedded keys: album, album artist, artist, composer, date, genre, comment | Title, author, sometimes narrator | Role confusion (artist = author or narrator), "(Unabridged)" noise, CD-database junk, per-disc album names |
| 5 | NFO, `desc.txt`, `reader.txt` | Description, narrator, sometimes full record | Free-form; NFO may be scene boilerplate |
| 6 | Folder path in a recognised layout | Author, series, sequence, title, year, narrator | Ambiguous "A - B"; generic container folders; sort prefixes mistaken for sequence |
| 7 | File names | Order, part numbers, LibriVox slug | Rarely carries the author; numbers are ambiguous |
| 8 | Cue sheets, playlists, chapter text files | Order, chapter titles, sometimes title/performer | Describe structure, not identity |

### 1.1 Embedded tags

#### TagLib access notes

- Use TagLib **2.3.1 or later**. MP4 chapter support (Nero and QuickTime) arrived in
  2.3 and a destructor/assignment fix for `MP4::Chapter` in 2.3.1; Matroska/WebM
  support arrived in 2.2; Vorbis comments in multiplexed Ogg streams and extra MP4
  codecs in 2.3.2; TagLib 2.x requires C++17 **[V]**.
- `File::properties()` gives a uniform `PropertyMap`, but it does **not** expose every
  atom an audiobook needs. Read these directly:
  - ID3v2: iterate `frameList("TXXX")` and match the description case-insensitively;
    `ChapterFrame` / `TableOfContentsFrame` for `CHAP`/`CTOC`; `AttachedPictureFrame`
    for `APIC` with its picture type.
  - MP4: `MP4::Tag::item("©nrt")`, `"©pub"`, `"ldes"`, `"stik"`, `"rtng"`, `"shwm"` and
    free-form items named `----:com.apple.iTunes:NAME`. These are absent from the
    property mapping **[V: absent from the cross-format table]**; whether unknown
    four-character atoms are parsed as text by default is **[U]** (believed yes). If
    not, subclass `MP4::ItemFactory` and add them in `nameHandlerMap()`, which the API
    documents as the extension point **[V]**.
  - Pictures: `complexProperties("PICTURE")` (TagLib 2.0 unified interface **[V]**).
- Property keys that differ from the frame name (TagLib 2.x): `TPE2`→`ALBUMARTIST`,
  `TPUB`→`LABEL`, `TIT1`→`WORK`, `©wrk`→`WORK`, `©mvn`→`MOVEMENTNAME`,
  `©mvi`→`MOVEMENTNUMBER`, `©grp`→`GROUPING`, `desc`→`PODCASTDESC`, `TDES`→`PODCASTDESC`
  **[V]**; `GRP1`→`GROUPING`, `MVNM`→`MOVEMENTNAME`, `MVIN`→`MOVEMENTNUMBER`,
  `TXXX:<DESC>`→`<DESC>` upper-cased **[U]**. TagLib 1.x mapped `TIT1` to
  `CONTENTGROUP` **[U]**. To stay independent of these renames, the tables below name
  raw frames/atoms; write one adapter per container that returns raw key → values.
- ID3v1 is a last resort: 30-character truncated fields. Never let an ID3v1 value
  replace an ID3v2 value of which it is a prefix.

#### Field → ordered tag keys

Try keys left to right; the first non-empty, non-placeholder value wins *within the
embedded-tag source*. "parse" means apply the series parser of section 6.4.

| Logical field | ID3v2 (MP3, also WAV/AIFF/DSF chunks) | MP4 (M4B/M4A/MP4) | Vorbis comments (FLAC/Ogg/Opus) |
|---|---|---|---|
| Book title | `TALB` → `TIT2` (single-file book only) | `©alb` → `©nam` (single-file only) | `ALBUM` → `TITLE` (single-file only) |
| Section/chapter title | `TIT2` | `©nam` | `TITLE` |
| Subtitle | `TIT3` → `TXXX:SUBTITLE` | `----:com.apple.iTunes:SUBTITLE` → `©st3` [U] | `SUBTITLE` |
| Authors | `TPE2` → `TPE1` → `TXXX:AUTHOR` [U] | `aART` → `©ART` → `----:…:AUTHOR` [U] | `ALBUMARTIST` → `ALBUM ARTIST` → `AUTHOR` → `ARTIST` |
| Narrators | `TXXX:NARRATOR` → `TXXX:NARRATEDBY` → `TXXX:READER` → `TCOM` → `TPE3` [U] → split from `TPE1` | `©nrt` → `----:…:NARRATOR` → `©wrt` → split from `©ART` | `NARRATOR` → `NARRATEDBY` → `READER` → `COMPOSER` → `PERFORMER` |
| Series name | `TXXX:SERIES` → `MVNM` → `TIT1` (parse) → `GRP1` (parse) → `TSOA` (parse, weak) | `----:…:SERIES` → `©mvn` → `©grp` (parse) → `tvsh` [U] → `soal` (parse, weak) | `SERIES` → `MOVEMENTNAME` → `GROUPING` (parse) → `CONTENTGROUP` (parse) → `ALBUMSORT` (parse, weak) |
| Series position | `TXXX:SERIES-PART` → `MVIN` → `TXXX:SERIESPART` [U] → from `TIT1`/`GRP1`/`TSOA` parse | `----:…:SERIES-PART` → `©mvi` → from `©grp`/`soal` parse → `tves` [U] | `SERIES-PART` → `SERIESPART` → `MOVEMENT` → `MOVEMENTNUMBER` → `PART` → `VOLUME` [U] |
| Genres | `TCON` | `©gen` → `gnre` | `GENRE` (repeatable) |
| Date / year | `TDRC` → `TYER`; audio release `TDRL`; original `TDOR`/`TORY` | `©day` | `DATE` → `YEAR`; `ORIGINALDATE`/`ORIGINALYEAR` |
| Publisher | `TPUB` | `©pub` → `----:…:PUBLISHER` → `----:…:LABEL` | `PUBLISHER` → `LABEL` → `ORGANIZATION` |
| Description | `COMM` (empty descriptor) → `TXXX:DESCRIPTION` → `TDES` → `USLT` [U] | `ldes` → `desc` → `©des` [U] → `©cmt` | `DESCRIPTION` → `COMMENT` → `SYNOPSIS` [U] |
| Language | `TLAN` → `TXXX:LANGUAGE` | `----:…:LANGUAGE` | `LANGUAGE` |
| ISBN | `TXXX:ISBN` | `----:…:ISBN` | `ISBN` |
| ASIN | `TXXX:ASIN` → `TXXX:AUDIBLE_ASIN` → ASIN in `WOAF` URL | `----:…:ASIN` → `----:…:AUDIBLE_ASIN` → `CDEK` [U] | `ASIN` → `AUDIBLE_ASIN` |
| Track number | `TRCK` (`n` or `n/total`) | `trkn` | `TRACKNUMBER` (may be `n/total`), `TRACKTOTAL` |
| Disc number | `TPOS` | `disk` | `DISCNUMBER`, `DISCTOTAL` |
| Chapter marks | `CHAP` + `CTOC` → `TXXX:OverDrive MediaMarkers` | QuickTime chapter text track → Nero `chpl` | `CHAPTERxxx` + `CHAPTERxxxNAME`; FLAC `CUESHEET` block [U] |
| Cover | `APIC` type 3 → type 0 → first | `covr[0]` | FLAC `PICTURE` / `METADATA_BLOCK_PICTURE` type 3 → type 0 → first; legacy `COVERART` [U] |
| Abridged / format | `TXXX:FORMAT` | `----:…:FORMAT` | `FORMAT` |
| Media-kind hint | `TCON` ∈ {Audiobook, Speech, Spoken Word…}; `TXXX:ITUNESMEDIATYPE` | `stik` = 2 [U], `.m4b` extension | `GENRE` |
| Sort keys | `TSOA`, `TSOP`, `TSO2`, `TSOT` | `soal`, `soar`, `soaa`, `sonm` | `ALBUMSORT`, `ARTISTSORT`, `ALBUMARTISTSORT`, `TITLESORT` |

Other containers TagLib reads:

| Container | Keys to map (same logical order as above) |
|---|---|
| APEv2 (APE, Musepack, WavPack, some MP3) | `Album`, `Title`, `Album Artist`, `Artist`, `Composer`, `Narrator`, `Series`, `Genre`, `Year`, `Track`, `Disc`, `Publisher`, `Comment`, `Language`, `ISBN`; cover in binary item `Cover Art (Front)` [U] |
| ASF/WMA | `WM/AlbumTitle`, `Title`, `WM/AlbumArtist`, `Author`, `WM/Composer`, `WM/Genre`, `WM/Year`, `WM/Publisher`, `WM/TrackNumber`, `WM/PartOfSet`, `WM/SubTitle`, `WM/ContentGroupDescription`, `WM/Language`, `Description`, `WM/Picture` [U] |
| RIFF INFO (WAV) | `IPRD` album, `INAM` title, `IART` artist, `ICRD` date, `IGNR` genre, `ICMT` comment, `ITRK` track, `ICOP` copyright **[V]**. WAV files may also carry a full ID3v2 chunk; prefer it. |
| Matroska (MKA/WebM) | Simple tags `TITLE`, `ARTIST`, `ALBUM`…; native chapters; cover as attachment [U] |

Notes that affect code:

- **Custom fields.** Names such as `SERIES`, `SERIES-PART`, `ASIN`, `ISBN`, `NARRATOR`
  are stored as `TXXX` frames in ID3v2, as `----:com.apple.iTunes:NAME` free-form
  atoms in MP4, and as plain field names in Vorbis/APE [U, standard tagger behaviour].
  Match descriptions case-insensitively and treat `-`, `_` and space as equivalent
  (`SERIES-PART` = `SERIES_PART` = `SERIESPART`).
- **`©mvi` is an integer atom.** It cannot hold `1.5`. When both `SERIES-PART` and
  `©mvi`/`MVIN` exist, prefer `SERIES-PART`.
- **`shwm` = 1** signals that the movement fields are meant to be displayed; the
  Mp3tag Audible sources set it only for series titles **[V]**, so it raises
  confidence that `©mvn`/`©mvi` are series data rather than classical-music leftovers.
- **Content group vs grouping.** `TIT1` (content group) and `GRP1` (grouping, an
  Apple addition) are different frames. Audible-sourced tags put
  "series name and book number" in `TIT1` **[V]**; the exact string format varies
  [U], so always parse (section 6.4).
- **Multi-value separators.** ID3v2.4 uses NUL between values; ID3v2.3 conventionally
  uses `/`. In practice also `;`, ` & `, `, `, ` and `. Audiobookshelf splits genres on
  `/`, `//` and `;` **[V]**. Use the people-splitting rules of section 6.3 for names.
- **Dates.** `©day` may be `2012`, `2012-05-01` or a full ISO timestamp. An audiobook
  "year" is often the *audio release* year, not first publication; Audible's original
  publication year is unreliable according to the tagging guide that scrapes it
  **[V]**. Store `audio_release_date` and `first_published_year` as separate fields.
- **Placeholders to discard** before use: empty, `Unknown`, `Unknown Artist`,
  `Unknown Album`, `Various`, `Various Artists`, `Track NN`, `Audiotrack NN`, `Title`,
  `Artist`, `Album`, the file name itself, and a publisher/producer name in an author
  slot (`LibriVox`, `Audible Studios`, `Recorded Books`, `BBC Audio`, …).

#### Role inference (author vs narrator)

No single mapping is safe, because two conventions coexist:

- *Audible convention* (Mp3tag Audible sources, Audiobookshelf): album artist =
  author, composer = narrator, artist = author **or** "author, narrator" **[V]**.
- *MusicBrainz convention* (CD rips tagged with Picard): artist credit is
  "Author read by Narrator" (or "narrated by"), the narrator alone if they are also
  the author **[V]**; narrators are attached as "spoken vocals" performers **[V]**.

Algorithm:

1. `A` = values of the author keys, `N` = values of dedicated narrator keys
   (`NARRATOR`, `©nrt`, `READER`…), `C` = composer values, `R` = artist values.
2. If the artist string matches
   `(?i)^(.+?)\s+(?:read|narrated|performed|told)\s+by\s+(.+)$` (also `gelesen von`,
   `lu par`, `leído por`, `letto da`), the first group is authors, the second narrators.
3. If `N` is non-empty, narrators = `N`.
4. Else if `C` is non-empty and `C ∩ A = ∅`, narrators = `C` (confidence 0.7; 0.5 when
   nothing marks the file as an audiobook, because composer can be a real composer).
5. Else if `R ⊋ A` (artist lists the album artist plus more names), narrators = `R \ A`.
6. If album artist is missing and artist equals composer, treat the value as author
   and leave the narrator empty.
7. After a catalogue match (section 6), re-label: any name equal to a catalogue
   author is an author; a remaining name in artist/composer is a narrator candidate.

#### Chapter marks

| Format | Layout | Notes |
|---|---|---|
| ID3v2 `CHAP` | element ID (NUL-terminated), start ms (4 bytes), end ms (4), start byte offset (4), end byte offset (4), then sub-frames such as `TIT2`/`TIT3` **[V]** | Offsets of `0xFFFFFFFF` mean "use the times" **[V]**. Chapters may overlap or leave gaps **[V]**; sort by start time and clamp. |
| ID3v2 `CTOC` | element ID, flags byte (top-level bit, ordered bit), entry count (1 byte), child element IDs, sub-frames **[V]** | Use the top-level ordered `CTOC` for order when present; otherwise order `CHAP` by start time. `CHAP` frames need not be referenced by any `CTOC` **[V]**. |
| MP4 QuickTime chapters | A text track referenced from the audio track by a `chap` track reference; durations from the sample table; each title is a 16-bit length plus UTF-8 **[V]** | The only kind Apple players read **[V]**. Prefer it when both kinds exist. |
| MP4 Nero `chpl` | `moov.udta.chpl`: per chapter a start time in 100-ns units and a UTF-8 name, no end time **[V]** | Reverse-engineered, no official spec; one reader documents a 255-chapter limit in VLC **[V]**. Let TagLib parse it. End = next start. |
| Vorbis comments | `CHAPTERxxx=HH:MM:SS.mmm`, `CHAPTERxxxNAME=…`, optional `CHAPTERxxxURL`; `xxx` is three digits **[V]** | A proposal, not a standard **[V]**; numbering may start at 000 or 001; sort by number, then validate times are non-decreasing. |
| OverDrive | `TXXX` frame with description `OverDrive MediaMarkers`; payload is XML `<Markers><Marker><Name>…</Name><Time>…</Time></Marker>…</Markers>` **[V]** | `Time` is `SS.mmm`, `M:SS.mmm` or `H:MM:SS.mmm` (split on `:`, parse from the right) **[V]**. Times are relative to *that file*; add the durations of earlier files **[V]**. Audiobookshelf drops markers whose name matches `\(\d` or `[Cc]ontinued` (in-chapter position markers) **[V]**. Fixture: `overdrive_mediamarkers.txt`. |

For a multi-file book with no embedded chapters, each file is one chapter titled from
its `TIT2`/`©nam` (after stripping the book title and track prefix) or its file name.

#### How common producers tag

| Producer | What to expect |
|---|---|
| Mp3tag with an Audible web source **[V]** | `ALBUM` = title; `SUBTITLE`; `ALBUMARTIST` = author; `ARTIST` = author and narrator; `COMPOSER` = narrator; `SERIES` / `SERIES-PART`; `MOVEMENTNAME` / `MOVEMENT` (series, number); `CONTENTGROUP` = series and book number; `ALBUMSORT` built from series+number or title; summary in `COMMENT` (MP3) or `DESCRIPTION` (M4B); `PUBLISHER`; `YEAR`; `RELEASETIME`; `ASIN`; `ISBN`; `LANGUAGE`; `FORMAT` (e.g. unabridged); `GENRE` (joined); `RATING`; `WWWAUDIOFILE` = Audible URL; M4B also `ITUNESMEDIATYPE` = Audiobook, `ITUNESGAPLESS` = 1, `SHOWMOVEMENT` = 1 for series. `TITLE` is left as the chapter name. Temporary `TMP_GENRE1/2` fields may remain: ignore them. |
| Audible-derived files from converters (Libation, OpenAudible, AAXtoMP3, inAudible) [U] | M4B: `©nam` and `©alb` = title, frequently with "(Unabridged)"; `©ART`/`aART` = authors; narrator in `©nrt` and/or `©wrt`; `©pub`; `©day`; description in `©cmt`/`desc`/`ldes`; `©gen` = Audiobook; `covr`; QuickTime chapters. MP3 output carries the same values through ffmpeg's generic keys (artist, album_artist, album, composer, date, genre, comment). Series and ASIN are often missing; a user report says OpenAudible's M4B export lacks the series/ASIN tags its MP3 export has **[V: report exists]**. |
| OverDrive MP3 | Several large MP3 "parts" per book, each with an `OverDrive MediaMarkers` frame **[V]**; album = title, artist = author, title = "Title - Part N", publisher in `TPUB` [U]. |
| LibriVox | The cataloguing software writes Title, Artist, Album and Genre = `speech`, overwriting whatever the reader entered **[V]**; ID3v2.3 **[V]**. Album = book title, Artist = author, Title = section title [U]. No narrator, series or identifier tags [U]. |
| CD rips (freedb / MusicBrainz) | Artist "Author read by Narrator"; track titles "Chapter X: …", "Part N" **[V: MusicBrainz guideline]**. freedb-era rips: artist = author *or* narrator, album may include "(Disc 2)", titles "Track 01" [U]. |
| Audiobookshelf (as a reader of tags) **[V]** | artist / album-artist → author; album / title → title; subtitle; publisher; year; composer → narrator; description; genre; series / `mvnm` → series; series-part / `mvin` → sequence; language / lang; isbn; asin / audible_asin; OverDrive markers → chapters when enabled. Track from `track`/`trck`/`trk`, disc from `discnumber`/`disc`/`disk`/`tpos`. |

### 1.2 Sidecar files

Audiobookshelf's default precedence, highest first, is: its own metadata file, OPF,
`desc.txt`/`reader.txt`, NFO, audio file tags, folder structure **[V]**. Dogear keeps
the same relative order but decides per field (section 6).

| File | Format and the keys that matter |
|---|---|
| `metadata.json` (Audiobookshelf) | JSON mirror of the server's record **[V]**. Keys [U, from memory of the format; fixture `abs_metadata.json`]: `title`, `subtitle`, `authors[]`, `narrators[]`, `series[]` (strings of the form `Name #Sequence`), `genres[]`, `tags[]`, `publishedYear` (string), `publishedDate`, `publisher`, `description`, `isbn`, `asin`, `language`, `explicit`, `abridged`, `chapters[]` with `id`, `start`, `end` (seconds, float), `title`. Parse defensively: every key optional, numbers may be strings. |
| `metadata.abs` (legacy Audiobookshelf) | Text file: header line `;ABMETADATA<version>`, `key=value` lines (`title`, `subtitle`, `authors`, `narrators`, `publishedYear`, `publisher`, `isbn`, `asin`, `language`, `genres`, `series`, `explicit`, `abridged`), then `[DESCRIPTION]` and repeated `[CHAPTER]` sections with `start`, `end`, `title` [U]. Its existence and `series=` key are **[V]**. Low priority: support read-only, same field mapping as `metadata.json`. |
| `*.opf` (`metadata.opf`, `content.opf`) | XML, Dublin Core in the OPF `<metadata>` block. Audiobookshelf reads: `dc:title`, `dc:creator` with `opf:role="aut"` (author) and `opf:role="nrt"` (narrator), `dc:publisher`, `dc:date`, `dc:language`, `dc:subject` (genre), `dc:description`, `dc:identifier` with `opf:scheme="ISBN"` / `"ASIN"`, subtitle, tags, and `<meta name="calibre:series">` / `<meta name="calibre:series_index">` **[V]**. Also handle [U]: `opf:file-as` ("Austen, Jane") for sort names; `calibre:series_index` as a float (`1.0`); `calibre:title_sort`; identifier schemes `AMAZON`, `MOBI-ASIN`, `GOODREADS`, `GOOGLE`, `uuid`, `calibre`; EPUB 3 style `<meta property="belongs-to-collection">` with refining `collection-type` = `series` and `group-position`; `<meta name="cover" content="ID">` and `<guide><reference type="cover" href="…">` to locate the cover file. A creator with no role is an author. HTML in `dc:description` must be sanitised to plain text. Fixture: `metadata.opf`. |
| `*.nfo` | Two shapes. (a) Key/value text as Audiobookshelf reads it: `Title`, `Subtitle`, `Author`, `Read by`, `Series Name`, `Position in Series`, `Genre`, `Tags`, `Release Date`, `Publisher`, `ISBN`, `ASIN`, `Language`, and a `Book Description` block **[V]**. Parse lines with `^\s*([A-Za-z][A-Za-z '’]{1,30}?)\s*[:=]\s*(.+)$`, normalise the key (lower-case, strip non-letters) and map synonyms: `author|authors|writtenby`, `readby|narrator|narratedby|reader`, `seriesname|series`, `positioninseries|bookinseries|seriesnumber|volume|book`, `releasedate|published|year|date|copyright`, `genre|genres|category`. The description is the text after a heading matching `(?i)^(book )?description|publisher'?s summary|synopsis|overview` (ignoring underline rows of `=`/`-`) up to the next heading or end of file. (b) XML (Kodi/Emby/Jellyfin `album.nfo`): root `<album>` with `<title>`, `<artist>`/`<albumartist>`, `<genre>`, `<year>`, `<review>` [U]. Detect by a leading `<`. Reject NFOs that yield fewer than two recognised keys (scene boilerplate). Fixture: `book.nfo`. |
| `desc.txt` | Whole file is the description **[V]**. |
| `reader.txt` | Whole file is the narrator **[V]**; take the first non-empty line and split with the people rules. |
| `*.cue` | `REM GENRE`, `REM DATE`, `REM COMMENT`; top-level `PERFORMER` (author or narrator) and `TITLE` (book); `FILE "name" TYPE`; per `TRACK nn AUDIO`: `TITLE`, `PERFORMER`, `INDEX 01 mm:ss:ff` with 75 frames per second [U, standard cue sheet]. Minutes are not bounded at 99 in audiobook cues: accept any number of digits. One `FILE` with many tracks = chapters for that file; many `FILE` entries = play order plus chapter titles. `INDEX 00` is pre-gap: use `INDEX 01`. Encoding: try UTF-8 (with BOM), fall back to the locale code page. Fixture: `sample.cue`. |
| `*.m3u`, `*.m3u8` | One path or URL per line; `#EXTM3U` header; `#EXTINF:<seconds>,<display title>` precedes an entry; `#PLAYLIST:`, `#EXTALB:`, `#EXTART:` optional [U]. Use only for ordering: resolve each entry by base name against the files in the book (LibriVox/IA playlists contain absolute URLs). Trust it only when it covers every audio file exactly once. `.m3u8` is UTF-8; `.m3u` try UTF-8 then Latin-1. |
| ffmetadata (`*.ffmetadata`, `*.chapters.txt`, `metadata.txt`) | First line `;FFMETADATA1`; global `key=value` lines; sections `[CHAPTER]` and `[STREAM]`; a chapter has optional `TIMEBASE=num/den`, then `START=`, `END=`, and tags such as `title=`; lines starting `;` or `#` and blank lines are ignored; `=`, `;`, `#`, `\` and newline inside keys/values are backslash-escaped; whitespace around `=` is significant **[V]**. Default time base when `TIMEBASE` is missing: the documentation version read says milliseconds **[V]**, while current ffmpeg is believed to use nanoseconds [U]; so if `TIMEBASE` is absent, pick the unit (ns, then ms) under which the last `END` is closest to the audio duration. Fixture: `ffmetadata_chapters.txt`. |
| Simple chapter lists | (a) OGM style `CHAPTER01=00:00:00.000` / `CHAPTER01NAME=Title`; (b) one chapter per line `HH:MM:SS(.mmm) Title`; (c) Audacity labels `start<TAB>end<TAB>label` in seconds [U]. Detect by regex on the first non-empty line. |
| `<identifier>_meta.xml` (Internet Archive) | Root `<metadata>`, one child element per field, repeated elements for multi-valued fields. Fields: `identifier`, `mediatype`, `collection` (repeatable, primary first), `title`, `creator` (repeatable), `description` (may contain HTML), `date`, `subject` (repeatable), `language`, `licenseurl`, `runtime`, `publicdate`, `addeddate`, `uploader`, `external-identifier` (URNs such as `urn:asin:…`), `isbn` **[V: field definitions]**. `subject` may also be a single element with `;`-separated values [U]: split on `;`. Fixture: `ia_meta.xml`. |
| `<identifier>_files.xml` (Internet Archive) | Root `<files>`, one `<file name="…" source="original|derivative|metadata">` per file with children `format`, `mtime`, `size`, `md5`, `crc32`, `sha1` **[V: key names from the metadata API]**; audio entries also `length` (seconds), `title`, `creator`/`artist`, `album`, `track`, `genre`; derivatives carry `original` [U]. This is the hash list used in section 4. Fixture: `ia_files.xml`. |
| Cover images | See section 3. |

### 1.3 Folder and file naming

#### Conventions in the wild

**Audiobookshelf** **[V]**: a book is a folder; path shape `Author/Series/Title` or
`Author/Title`; a book folder may sit in the library root; a single audio file in the
root is a book. Author folders accept `First Last` or `Last, First`, and several
authors separated by `,`, `;`, `&` or `and`. Title folder rules:

- Sequence: case-insensitive, decimals allowed; at the start as `1 - `, `1. `,
  `Vol 1 - `, `Vol. 1 - `, `Volume 1 - `, `Book 1 - `; elsewhere it must be preceded by
  ` - ` and one of Vol / Vol. / Volume / Book (`1994 - Book 1 - Title`,
  `Title - Volume 1`).
- Year: four digits at the start, or right after the sequence, delimited by ` - `;
  parentheses allowed (`(1994) - Title`).
- Narrator in `{curly braces}`; ASIN in `[square brackets]`; subtitle after ` - `
  (opt-in server setting).
- Disc subfolders: `Disc`, `CD` or `Disk` plus a number, case-insensitive, optional
  space (`Disc 1`, `CD 2`, `Disc1`, `Disc 004`).
- Author names are compared literally: `J.R.R. Tolkien` and `J. R. R. Tolkien` become
  two authors. Dogear must not copy this (section 6.3).
- Known trap documented by the project: loose audio files beside book folders at the
  author level were swallowed into one wrong book.

**Emby** **[V]**: recommended `Author/Book Name/1- Chapter 1.mp3`; also
`Book Name/Chapter` and flat `1- Book Name - Chapter 1.mp3`; `Disc 1`/`Disc 2`
subfolders are allowed but the disc number is **not** read from the folder name, only
from tags. **Jellyfin** **[V]**: `Audiobooks/Author/Book/…` or `Audiobooks/Book/…`,
metadata from embedded tags, optional `content.opf` and `cover.jpg` in the folder.
**Plex** (music library used for audiobooks, with clients such as Prologue):
`Artist/Album/…` where album artist = author and album = book; tags take priority
over names; the widely used tagging guide's folder template is
`%albumartist%\%series%\%year% - %album%` **[V]**; Prologue's own tag mapping [U].

Other patterns seen constantly [U]: `Author - Title`, `Title - Author`,
`Title (Author)`, `Title by Author`, `Author - Series 03 - Title`,
`Author - [Series 03] - Title`, `Series 03 - Title`, `Title (Series #3)`,
`Title (Unabridged)`, `Title (1999)`, underscores for spaces, and the Internet Archive
identifier as folder or zip name (`…_librivox`, `…_librivox_64kb_mp3.zip`).

#### Dogear path parser (specification)

Input: a path relative to the scanned root, `/`-separated. Output: `author[]`,
`series`, `sequence`, `title`, `subtitle`, `year`, `narrator[]`, plus `asin`/`isbn` and
an `ambiguous` flag. The parser only *proposes* evidence; weights are in section 6.
Regexes are PCRE2 (`QRegularExpression`, case-insensitive where marked `(?i)`). The
fixture `folder_name_cases.tsv` is the conformance suite.

```
P0  book segment
    - If the last segment ends in a known audio or archive extension, strip it
      (including double extensions such as .tar.gz).
    - If the last segment matches DISC_DIR, drop it and use its parent.
P1  ancestor roles
    - Drop ancestors that are generic containers: audiobooks, audiobook, audio books,
      books, library, media, music, downloads, incoming, unsorted, new, misc, fiction,
      non-fiction, nonfiction, hörbücher, hörbuch, livres audio, audiolibros,
      librivox, and single letters / '#'.
    - 0 ancestors left: no author. 1 left: author. 2 or more: last = series,
      the one before it = author.
P2  author segment → people (section 6.3 rules, "Last, First" flipped).
P3  book segment, in this order (each step removes what it matched):
    a. If the segment has no spaces, replace '_' with ' '. Collapse whitespace.
    b. IDS       \s*\[(B0[0-9A-Z]{8}|97[89]\d{10}|\d{9}[\dXx])\]        → asin / isbn
    c. NARRATOR  \s*\{([^{}]+)\}                                         → narrator[]
    d. NOISE (?i) remove: \s*[\(\[](?:un)?abridged[\)\]]
                          \s*[\(\[]audio ?book[\)\]]   \s*[\(\[]mp3[\)\]]
                          \s*[\(\[]librivox[\)\]]      [ _](?:64|128)kb[ _]mp3$
                          (?:[ _]\d{4})?[ _]librivox$
       ("(Unabridged)"/"(Abridged)" also set the abridged flag.)
    e. YEAR_TRAIL \s*[\(\[]((?:1[0-9]|20)\d{2})[\)\]]\s*$                → year
    f. Split on " - " into parts.
    g. Author part:
       - author known from P1 and parts[0] equals it (normalised) → drop parts[0];
       - else if no author and ≥ 2 parts: if person(parts[0]) → author = parts[0];
         else if person(last part) → author = last part. If both sides look like
         people, the first wins and `ambiguous` is set.
    h. Consume from the left while the head part is one of the following. Except for
       SEQ_GLUED, a head part is consumed only if another part follows it: a lone
       remaining part is always the title (so a book called "1984" stays a title).
       YEAR_PART  ^\(?((?:1[0-9]|20)\d{2})\)?$   (only as the very first consumed
                  item, or directly after a sequence)                    → year
       SEQ_EXPL   (?i)^(?:vol(?:ume)?\.?|book|bk\.?|#)\s*(\d{1,3}(?:\.\d{1,2})?)$
                                                                         → sequence
       SEQ_BARE   ^(\d{1,3}(?:\.\d{1,2})?)$  → sequence if a series is known from
                  P1, otherwise discard (it is a sort prefix)
       SERIES_SEQ (?i)^\[?(.+?),?\s+(?:(?:vol(?:ume)?\.?|book|bk\.?)\s*|#)(\d{1,3}(?:\.\d{1,2})?)\]?$
                  or zero-padded ^\[?(.+?)\s+(0\d{1,2})\]?$
                  (only when another part follows)               → series, sequence
       SEQ_GLUED  (?i)^(?:(vol(?:ume)?\.?|book|bk\.?)\s*)?(\d{1,3}(?:\.\d{1,2})?)\.\s+(.+)$
                  → sequence (bare number: only with a known series); the rest
                  stays as the head part and consumption stops.
    i. Tail: if ≥ 2 parts remain, no sequence was found yet and the last part
       matches SEQ_EXPL → sequence; then if ≥ 2 parts remain, no year was found yet
       and the last part matches YEAR_PART → year.
    j. title = first remaining part; subtitle = the others joined with " - ".
    k. On the title, if nothing was found for the field yet:
       PAREN_SERIES (?i)^(.+?)\s*\(([^()]+?),?\s+(?:(?:vol(?:ume)?\.?|book|bk\.?)\s*|#)(\d{1,3}(?:\.\d{1,2})?)\)$
                    → title, series, sequence
       PAREN_ANY    ^(.+?)\s*\(([^()]+)\)$  with person(group 2)   → title, author
       BY           (?i)^(.+)\s+by\s+(.+)$  with person(group 2)   → title, author
    l. Sequence: strip leading zeros ("03" → "3"); keep decimals.

DISC_DIR  (?i)^(?:cd|dis[ck])\s*0*(\d{1,3})$

person(s): true when s (after flipping a single "Last, First") splits on " and " /
" & " into pieces that each have 2–5 tokens, contain no digits, do not start with an
article (the, a, an, der, die, das, le, la, les, el, los, il), contain none of the
words book, vol, volume, part, series, chapter, disc, disk, cd, unabridged, abridged,
audiobook, edition, collection, novel, stories, and whose tokens are each an initial
(^(?:\p{Lu}\.){1,3}$ or ^\p{Lu}\.?$), a lower-case particle (de, del, della, di, da,
du, van, von, der, den, le, la, of) or a capitalised word, with at least two
non-particle tokens.
```

Values are returned as written (no re-casing, no initial normalisation); canonical
forms are the normaliser's job. These rules were run as a throwaway reference
implementation against all 77 rows of `folder_name_cases.tsv` (0 mismatches), and the
two LibriVox patterns below against the example names quoted with them.

**Ambiguity warnings** (do not "fix" in the parser; let other evidence decide):

- `A - B` where both look like people (`Jane Eyre - Charlotte Bronte`,
  `Treasure Island - Robert Louis Stevenson`): the parser picks the first as author
  and sets `ambiguous`. Tags or a catalogue match must confirm.
- A bare number after a name is a sequence only when zero-padded or marked
  (`Barsoom 01 - …`, `Oz, Book 2 - …`, `Holmes #5 - …`). `Catch 22`,
  `Around the World in 80 Days` must stay titles.
- A leading four-digit number is a year, so a book titled with a year needs tags.
- A leading bare number without a series (`01 - Title`) is a sort prefix, not a
  sequence. Audiobookshelf would call it a sequence; we do not unless a series exists.
- `Author/Series/Title` versus `Genre/Author/Title`: indistinguishable from names.
  Only the listed generic names are dropped.
- A parent folder that is not the author while the book folder says
  `Author - Title` (`Discworld/Terry Pratchett - Equal Rites`): the parser keeps the
  Audiobookshelf-compatible reading (parent = author) and sets `ambiguous` when
  `person(parts[0])` is true and differs from the parent.
- "Book N" inside a single work (`War and Peace, Book 01`) is a volume of a
  multi-volume recording. Treat it as series = work title, sequence = N; that also
  gives OB-17 the right "next" behaviour.

#### LibriVox file names

Catalogued files are `<slug>_<section>_<author>_<bitrate>kb.mp3`, e.g.
`count_of_monte_cristo_001_dumas_64kb.mp3` **[V]**; pre-catalogue uploads lack the
bitrate (`omarresung_5_blanden.mp3`) **[V]**. The slug may contain underscores and some
projects use two numeric groups (book and chapter) [U].

```
LIBRIVOX_FILE (?i)^(?<slug>.+?)_(?<sec>\d{1,3}(?:_\d{1,3})?)_(?<author>[a-z]+(?:_[a-z]+)?)(?:_(?<kbps>\d{2,3})kb)?\.mp3$
```

`slug` is lazy, so the section is the *first* all-digit token that is followed only by
alphabetic author tokens. Yields: slug (weak title evidence after `_`→space), section
number (strong ordering evidence), author surname (weak), bitrate. Internet Archive
identifiers for LibriVox items look like `count_monte_cristo_0711_librivox` and
`letters_brides_0709_librivox` **[V]**; zip names are `<identifier>_64kb_mp3.zip`
**[V]** or `<identifier>.zip` **[V]**.

```
LIBRIVOX_IA_ID (?i)^(?<stem>[a-z0-9_]+?)(?:_(?<yymm>\d{4}))?_librivox(?:_64kb_mp3)?$
```

### 1.4 Ordering the files of a multi-file book

Order of authority:

1. A user-defined order (locked).
2. A playlist or cue sheet in the folder that references every audio file exactly once.
3. Disc + track tags, when *consistent* (below).
4. Natural sort of file names (disc subfolder first).

**Disc number** comes from, in order: the disc tag; a disc subfolder (`DISC_DIR`); a
file-name token `(?i)(?:cd|dis[ck])[\s._-]*(\d{1,3})`. Audiobookshelf likewise takes
disc from a "Disc"/"CD" number in the file name or from tags and orders by disc then
track **[V]**.

**Track tags are consistent** when every file has one, and within each disc they are
unique and strictly increasing in at least one of the two candidate orders. Compute
both the tag order and the natural file-name order:

- identical → done;
- tag order is a complete, duplicate-free sequence → use tags;
- tags have duplicates or gaps but file names give a clean numeric column → use names
  (typical: track numbers restart on each disc and disc tags are missing);
- neither is clean → natural sort, mark the book "order needs review".

Audiobookshelf also parses a track number from both file name and tags and keeps the
more plausible one; its file-name number is the first number left after removing
title, year, series, author and disc **[V]**. Dogear's variant: tokenise all file
names in the book, find the numeric token position whose values vary across files,
and use the left-most such "varying column" as the track; a constant number (a year,
"80 Days") is thereby ignored without having to know the title.

**Natural sort key**: NFKC, case-fold, drop the extension, treat `_ . -` runs as one
space, split into digit and non-digit runs, compare digit runs as integers (so
`Part 2` < `Part 10`), break ties by the shorter zero-padding, then by raw string.

Traps to test: mixed padding (`1`, `02`, `10`); `Part 10` sorting before `Part 2`;
`1-01`/`2-01` disc-track pairs; `01a`/`01b` split chapters; a lone unnumbered
`Introduction`/`Prologue`/`Credits` file among numbered ones (keep natural order, do
not special-case unless no numbers exist at all); Roman numerals (treat a column as
Roman only if every value is a valid numeral); multi-part M4B (`Title (Part 2 of 3)`).

---

## 2. Deciding what is one book (OB-1)

How servers do it: Audiobookshelf treats every folder containing audio as one book,
merges `CD n`/`Disc n` subfolders, and treats each audio file in the library root as
its own book **[V]**. Jellyfin and Emby use one folder per book **[V]**; Emby says
audiobooks behave like music, the book being the album and each file a track **[V]**.
Plex groups by the album-artist + album tags, ignoring folders [U].

Dogear combines both ideas: folders propose, tags confirm or veto.

Ignore before grouping: hidden files, `__MACOSX`, `@eaDir`, `.DS_Store`, `Thumbs.db`,
`desktop.ini`, partial downloads (`.part`, `.crdownload`, `.!qB`), files under 5 s.

**G1. Leaf rule.** A folder with audio files and no audio-bearing subfolders is one
candidate book.

**G2. Split test** (the folder is really several books). Split when the files
partition into two or more groups by *normalised album* (after removing disc/part
markers such as "(Disc 2)", "CD1", "Part 3 of 9") **and** each group is internally
coherent (one album artist, non-conflicting track numbers). Without usable album tags,
split when the files are *self-contained*: each is `.m4b`, or has ≥ 3 embedded
chapters, or is longer than 3 hours, **and** their name stems (numbers removed) are
dissimilar (token Jaccard < 0.5). Similar stems with a varying number
(`Title - Part 01.m4b`, `Part 02`) mean parts of one book.

**G3. A folder of M4B files.** Same album tag (or similar stems) → one multi-part
book. Different album tags or different title stems → one book per file; the folder
name is then series evidence if the files carry sequence numbers or series tags,
otherwise author/collection evidence.

**G4. Disc merge.** A folder whose audio-bearing subfolders *all* match `DISC_DIR` is
one book; subfolders give disc order. Subfolders named `Part N`, `Teil N`, `Volume N`,
`Book N` or bare numbers are merged only with corroboration: the same normalised album
across subfolders, or track numbers continuing across them (1–12, 13–25), or a
cue/playlist spanning them. Otherwise each subfolder is its own book and the parent
is a series or author container.

**G5. Mixed folder.** Direct audio files plus audio subfolders: disc subfolders plus
one or two loose files (intro, credits) → merge; otherwise the direct files form one
candidate (subject to G2) and each subfolder its own. This is the layout that broke
Audiobookshelf's grouping, so flag it for review.

**G6. Single files.** An audio file directly in a scanned root is a single-file book.
If the user explicitly opens a folder *as a book* (OB-1), the folder is one book
unless G2 fires with high confidence, in which case ask ("this looks like 3 books").

**G7. Archives (OB-13).** An archive is a virtual folder; run G1–G6 on its tree. A
single top-level directory inside it is transparent. One candidate → the archive is
one book; several → it is a container (series pack) and each candidate is a book
whose location is `archive!/inner/path`. Split archives (`.part1.rar`, `.r00`,
`.zip.001`, `.z01`) are one archive. Sibling archives named like discs
(`Title CD1.zip`, `Title CD2.zip`) follow G4. A zip of flat `LIBRIVOX_FILE` names is
always one book. Do not recurse into archives nested more than one level.

**G8. Confidence.** Each decision gets a score: structural rule alone 0.7; rule plus
agreeing tags 0.95; conflicting tags 0.4. Below 0.8 show "needs review"; a user
merge/split is stored against content fingerprints (OB-11) so it survives moves.

---

## 3. Cover art discovery (OB-12)

### What the servers do

| Server | Local file names for the primary image | Extensions | Embedded vs sidecar |
|---|---|---|---|
| Kodi (music) | Up to v18 the default list was `folder.jpg`, `cover.jpg`, `cover.jpeg`, `thumb.jpg` (each in several letter cases, case-sensitive, `folder.jpg` first) **[V]**. From v19 the list is the GUI setting "Thumbnail image files" with the common names pre-selected **[V]**; the defaults are not listed there. | `.jpg`/`.jpeg` in the old default **[V]** | Local files always win; embedded front cover is used when no local file exists; with "Prefer online album art" on, embedded art is consulted only after online art **[V]**. |
| Jellyfin | Music: `poster`, `folder`, `cover`, `default`, `jacket`. Books: `folder`, `poster`, `cover`. Names work alone or as a `-suffix` of another name **[V]**. | Examples show `.jpg`, `.png`, `.webp`; no closed list **[V]** | External images take precedence; otherwise the cover of the first track that has an embedded image **[V]**. |
| Emby | `folder`, `poster`, `cover`, `default`, checked in that order **[V]**. | `jpg`, `jpeg`, `png`, `tbn` **[V]** | Either; precedence not stated. Its documentation warns that taking the first embedded picture can select a back cover **[V]**. |
| Plex | Official "Local Media Assets" list (written for movies): `cover`, `default`, `folder`, `movie`, `poster`, plus `<media name>.ext` **[V]**. Music: forum users report `cover.jpg` / `folder.jpg` in the album folder; one user test observed `album.jpg`, `poster.jpg`, `folder.jpg`, then embedded, then any other image, and `.png` being ignored (community reports only) **[V as reports]**. | `jpg`, `jpeg`, `png`, `tbn` (movies) **[V]** | Local file, then embedded, then online, according to a community moderator's description **[V as report]**. |
| Audiobookshelf | An image file in the book folder; the embedded cover is extracted only when the folder has no image **[V]**. Prefers a file named `cover` when several exist [U]. | — | Sidecar first **[V]**. |
| MusicBrainz Picard (tagger) | Default pattern `^(?:cover|folder|albumart)(.*)\.(?:jpe?g|png|gif|tiff?)$`; the suffix after the stem selects the image type, no suffix = front **[V]**. | as in the pattern | — |

Also relevant [U]: Windows Media Player leaves hidden `Folder.jpg`,
`AlbumArtSmall.jpg` and `AlbumArt_{GUID}_Large.jpg` / `_Small.jpg`, typically
200×200 or smaller. They are the reason `folder` must not blindly win.

### Recommended precedence for Dogear

1. **User-selected image.** Copied into app storage, locked.
2. **Per-file sidecar** (single-file book, or any book sharing its folder with other
   books): `<audio base name>.<ext>`, then `<audio base name>-cover.<ext>`,
   `<audio base name>-poster.<ext>`. In a shared folder, folder-level names (step 3)
   are *not* used for individual books; they are the art of the container.
3. **Folder-level sidecar** in the book folder, stem matched case-insensitively, in
   this order: `cover`, `folder`, `front`, `poster`, `<folder name>`, `albumart`,
   `album`, `jacket`, `default`, `thumb`. Then stems that start with `cover`, `front`,
   `folder` or `albumart` (`cover-1`, `front_large`, `AlbumArt_{…}_Large`). Then, if
   the folder holds exactly one image, that image. Then the best remaining image by
   the quality score below.
4. **Embedded picture**, scanning files in play order until one has art: picture type
   3 (front cover); else type 0 (other) or an untyped picture; else the first picture.
   MP4: first `covr` entry.
5. **Sidecar elsewhere inside the book**: the same stems in the first disc folder,
   then in subfolders named `scans`, `artwork`, `covers`, `art`.
6. **Online, only if enabled**: LibriVox cover fields, Open Library cover by cover ID,
   then others. Cached in app storage, never written beside the audio.

Extensions accepted: `jpg`, `jpeg`, `png`, `webp`, then `gif`, `bmp`, `tbn` (sniff the
content; `tbn` is a renamed JPEG). Same stem, several extensions: larger pixel area
wins.

Quality rules ("prefer square and larger"):

- Score = `min(width, height)` × aspect factor, where the factor is 1.0 for aspect
  ratios 0.9–1.1 (audiobook covers are square), 0.9 for 0.6–0.9 (portrait book
  covers), 0.5 for anything else inside 0.5–2.0, and 0 outside that range (CD-case
  wrap-arounds, banners).
- Never auto-pick a stem containing `back`, `spine`, `disc`, `cd`, `inlay`, `inside`,
  `booklet`, `tray`, `banner`, `fanart`, `backdrop`, `logo`, `landscape` unless it is
  the only image.
- **Size override:** a step 2–3 sidecar whose shorter side is under 300 px loses to an
  embedded front cover whose shorter side is at least 500 px.
- Ignore images under 100 px or 4 KB.

Reasons for this order: every server examined puts a local file ahead of embedded art,
so users who curate `cover.jpg` get what they expect (OB-12 asks for exactly that
behaviour); a sidecar is cheap to read, which matters inside archives and on Android
storage; embedded art in multi-file books is often per-file and low resolution.
`cover` precedes `folder` because `cover.jpg` is what Audiobookshelf, Calibre and the
Plex community use deliberately, whereas `Folder.jpg` is frequently a tiny
auto-generated file; the size override handles the remaining bad cases. `front`,
`albumart`, `album` and `thumb` are included because Picard, Kodi and Plex users
produce them, placed after the names all servers share.

---

## 4. Recognising LibriVox / Internet Archive content locally

Goal: map local files to an IA identifier and a LibriVox book id with high
confidence, then attach catalogue data instead of guessing.

| # | Signal | Gives | Confidence |
|---|---|---|---|
| S1 | `<id>_files.xml` present and local files' MD5/SHA-1 equal its entries | IA identifier, per-file mapping | 1.0 |
| S2 | `<id>_meta.xml` present with `<collection>librivoxaudio</collection>` [U: collection name] | IA identifier | 0.98 |
| S3 | Folder or archive name matches `LIBRIVOX_IA_ID` | IA identifier candidate | 0.85; 0.95 with S4 |
| S4 | All audio file names match `LIBRIVOX_FILE` with one shared slug and author token | slug, author surname, section numbers | 0.6 |
| S5 | Tags: genre `speech` **[V]**, ID3v2.3 **[V]**, album = title, artist = author, no narrator | "probably LibriVox" | 0.3 |
| S6 | Section count and per-section durations equal the catalogue's `num_sections` and `sections[].playtime` (seconds) within ±2 s each | Confirms a specific project, separates "(version 2)" recordings | +0.3, cap 0.97 |
| S7 | Online: local hashes equal `files[].md5`/`sha1` from the IA metadata API | IA identifier, per-file mapping | 1.0 |

The whole-item XML files are present when the user fetched the complete IA item;
LibriVox's own "whole book" zip is built from the 64 kbps MP3 format only (its URL
names that format **[V]**), so expect S3/S4/S6 rather than S1/S2 for zips downloaded
through LibriVox or through Dogear (OB-14 keeps that zip byte-identical).

**From IA identifier to LibriVox id.** The LibriVox API has no documented lookup by
IA identifier **[V]**. Use, in order:

1. Dogear's local catalogue index (needed anyway for OB-9/OB-22): store, per LibriVox
   book, the identifier extracted from `url_iarchive` and `url_zip_file`. Both fields
   contain it **[V]**. The lookup is then local and offline.
2. Online fallback: query the API by anchored title and compare `url_iarchive`.

**What a match unlocks** (all **[V]** as API fields): per-section readers
(`sections[].readers[]` with `reader_id`, `display_name`), section titles and
`playtime`, `genres[]` (`id`, `name`), `language`, `authors[]` with `id`,
`first_name`, `last_name`, `dob`, `dod`, `translators[]`, `copyright_year`,
`url_text_source` (often a Project Gutenberg URL), `url_librivox`, `url_iarchive`,
`url_project` (sometimes a Wikipedia URL), `totaltimesecs`, cover fields. The author
`id`, the Gutenberg number in `url_text_source` and a Wikipedia `url_project` are
exact bridges to Wikidata (section 5), which is how OB-20/OB-21 work without
downloading anything (OB-22).

Caveats: LibriVox puts "(version 2)" and similar in the title rather than a separate
field **[V]**; store it as an edition note and strip it for matching. Names can hold
particles in `first_name` ("Honoré de" / "Balzac") **[V]**.

---

## 5. Online identification and enrichment sources

Common rules for every client: one shared HTTP layer with a per-host token bucket,
a descriptive User-Agent (`Dogear/<version> (<project URL>; <contact>)`), gzip,
on-disk response cache (30 days for entities, 24 hours for searches), honour
`Retry-After`, exponential back-off, and a global "offline / no lookups" switch.

### 5.1 LibriVox API — integrate now

- Base `https://librivox.org/api/feed/`. Endpoints: `audiobooks`, `audiotracks`
  (`id`, `project_id`), `authors` (`id`, `last_name` exact) **[V]**.
- `audiobooks` parameters: `id`, `since` (UNIX time), `author`, `title` (prefix `^` to
  anchor at the start), `genre`, `extended=1`, `coverart=1`, `fields={a,b}`,
  `format` (`xml` default, `json`, `jsonp`, …), `limit` (default 50, max 500),
  `offset`, `sort_order`; parameters may also be path segments **[V]**.
- Response `{"books":[…]}`; every value is a string except `totaltimesecs`; fields
  `id`, `title`, `description`, `url_text_source`, `language`, `copyright_year`,
  `num_sections`, `url_rss`, `url_zip_file`, `url_project`, `url_librivox`,
  `url_other`, `totaltime`, `totaltimesecs`, `authors[]`; with `extended=1` also
  `url_iarchive`, `sections[]`, `genres[]`, `translators[]`; with `coverart=1` the
  `coverart_jpg`, `coverart_pdf`, `coverart_thumbnail` fields **[V]**.
- No key. No documented rate limit; an administrator has stated the catalogue exists
  for LibriVox's own purposes rather than as a service for third parties **[V]**, so
  be conservative: ≤ 1 request/s, sync incrementally with `since`, cache hard.
- Licence: LibriVox recordings are public domain [U]; no explicit data licence found.
- Known limits reported by users: no multi-id fetch, no query by reader, genre
  filtering unreliable **[V]**.

### 5.2 Internet Archive — integrate now (small surface)

- `https://archive.org/metadata/{identifier}` returns JSON with `created`, `d1`, `d2`,
  `dir`, `files[]`, `files_count`, `item_last_updated`, `item_size`, `metadata{}`,
  `server`, `uniq`, `workable_servers` **[V]**; `files[]` entries have `name`,
  `source`, `format`, `mtime`, `size`, `md5`, `crc32`, `sha1` **[V]**. Sub-paths such
  as `/metadata/{id}/files` and `/metadata/{id}/metadata/title` return
  `{"result": …}` **[V]**. An unknown identifier returns an empty result **[V]**.
- Files: `https://archive.org/download/{identifier}/{filename}` (redirects to a
  storage node) **[V]**.
- Search (`advancedsearch.php`, e.g. `collection:librivoxaudio AND title:(…)`) [U].
- No key for reads; no documented rate limit **[V]**. Use for hash verification and
  for IA items that are not LibriVox. Per-item licence is in `licenseurl`.

### 5.3 Open Library — integrate now

- Search: `https://openlibrary.org/search.json` with `q` (Solr syntax), or `title=` /
  `author=`, `fields=` (comma list; `*` is expensive), `lang` (two-letter, boosts
  matching editions without filtering), `limit`, `offset` or `page`, `sort` **[V]**.
  Example doc fields: `key`, `title`, `author_name`, `author_key`,
  `first_publish_year`, `edition_count`, `cover_i`, `has_fulltext`, `ia` **[V]**.
  Further fields such as `subject`, `language`, `isbn`, `id_librivox`,
  `id_project_gutenberg`, `id_wikidata` [U]: request explicitly with `fields=` and
  tolerate absence. (The fetch tool was barred from `search.json` by robots rules, so
  the live shape is taken from the documentation.)
- Records: `/works/{OLID}W.json`, `/works/{OLID}W/editions.json`,
  `/books/{OLID}M.json`, `/isbn/{isbn}.json`, `/authors/{OLID}A.json`,
  `/authors/{OLID}A/works.json` (`limit`, `offset`; 50 by default),
  `/search/authors.json?q=` **[V]**.
- Work JSON seen live: `title`, `key`, `authors[].author.key`, `description` (string
  **or** `{type, value}` object), `covers[]` (integer cover IDs), `subjects[]`,
  `subject_places[]`, `subject_people[]`, `subject_times[]`, `type`, `created`,
  `last_modified` **[V]**. Edition JSON: `title`, `authors[].key`, `works[].key`,
  `publishers[]`, `publish_date` (free text), `isbn_10[]`, `isbn_13[]`,
  `identifiers{goodreads, librarything, …}`, `languages[].key` (`/languages/eng`),
  `covers[]`, `contributions[]` (free text like "Name (Illustrator)"), `ocaid`
  (IA identifier), `number_of_pages` **[V]**. Author JSON: `name`, `personal_name`,
  `alternate_names[]`, `birth_date` (free text), `bio`, `photos[]`,
  `links[]{title,url}`, and `remote_ids{}` with `wikidata`, `viaf`, `isni`,
  `goodreads`, `librarything`, `amazon`, `imdb`, `musicbrainz`, `lc_naf`,
  `storygraph` **[V]**.
- **Series:** neither the live work nor the live edition record carried a series key
  **[V]**; an optional free-text edition `series` field exists [U]. Do not rely on
  Open Library for series.
- Covers: `https://covers.openlibrary.org/b/{id|olid|isbn|oclc|lccn}/{value}-{S|M|L}.jpg`,
  author photos under `/a/`; a missing cover returns a blank image unless
  `?default=false` is added (then 404); JSON info by appending `.json` to a cover-ID
  URL **[V]**. Limit: 100 requests per IP per 5 minutes for lookups by keys other than
  cover ID and OLID, 403 beyond **[V]**; so always use `covers[0]` / `cover_i`.
- Rate limit: 1 request/s anonymous, 3 requests/s when the User-Agent names the app
  and a contact; bulk harvesting through the API is prohibited (use dumps) **[V]**.
- Licence: the Internet Archive states it claims no new rights over the database and
  names no specific licence **[V]**.
- Good for: resolving a title/author pair to a work, first publication year, subjects
  for topics, covers, and the author's Wikidata id.

### 5.4 Wikidata — integrate now (links, series, genre, audience)

- Access: entity JSON via `https://www.wikidata.org/wiki/Special:EntityData/{QID}.json`
  (preferred for single entities); Action API `https://www.wikidata.org/w/api.php`
  with `action=wbgetentities` (up to 50 ids per request) and
  `action=wbsearchentities` (`search`, `language`, `uselang`, `type=item`, `limit`,
  `continue`, `format=json`); SPARQL at the Wikidata Query Service **[V]** (endpoint
  URL `https://query.wikidata.org/sparql` [U]).
- Etiquette: follow the Wikimedia User-Agent policy, use `maxlag` on the Action API,
  do not parallelise heavily, stop on HTTP 429 and honour `Retry-After`, request gzip
  **[V]**. Numeric limits [U]. Data is CC0 **[V]**.
- Entity JSON: `labels`, `descriptions`, `aliases` keyed by language; `claims` keyed
  by property, each statement with `mainsnak.datavalue`, `rank`
  (`preferred`/`normal`/`deprecated`), `qualifiers`; `sitelinks` keyed by site id with
  `title` and optional `url`; entity ids in `datavalue.value.id` **[V]**.
- Resolving an external id to a QID without SPARQL: CirrusSearch
  `action=query&list=search&srsearch=haswbstatement:P1899=86` [U].
- The fetch tool could not open Wikidata pages or API URLs. Property *labels* marked
  [V] below were confirmed from Wikidata's own page titles in search results;
  everything else in the table, and every formatter URL, is [U]. Mitigation: ship
  the table as data, and add a CI check that reads each property's formatter URL
  (P1630 **[V]**) and compares.

| Property | Label | Use |
|---|---|---|
| P31 | instance of [U] | Type filter. Works: literary work Q7725634, written work Q47461344, book Q571, novel Q8261; edition Q3331189; series: book series Q277759, novel series Q1667921; audiobook Q106833; person: human Q5 (all QIDs [U]) |
| P50 | author [U] | Work → author item |
| P179 | part of the series **[V]** | Work → series item; qualifier P1545 gives the position |
| P1545 | series ordinal **[V]** | Position (string; may be `1`, `1.5`, `I`) |
| P155 / P156 | follows / followed by [U] | Fallback ordering; next book (OB-17) |
| P136 | genre [U] | Map to the taxonomy of section 7 |
| P921 | main subject [U] | Topics |
| P2360 | intended public [U] | Age group |
| P407 / P1476 / P577 | language of work, title, publication date [U] | Matching, first-published year |
| P629 / P747 | edition or translation of / has edition or translation [U] | Hop from an edition item to its work |
| P856 | official website [U] | Author / book link (value is a URL) |
| P2002 | X (Twitter) username **[V]** | Author link |
| P2013 | Facebook username **[V]** | Author link |
| P2003 | Instagram username **[V]** | Author link |
| P2397 | YouTube channel ID **[V]** | Author link |
| P4033 | Mastodon address **[V]** | Author link (`user@server`) |
| P2963 | Goodreads author ID **[V]** | Author link |
| P8383 | Goodreads work ID **[V]** | Book link |
| P1899 | LibriVox author ID **[V]** | Bridge from the LibriVox API author `id` |
| P648 | Open Library ID [U] | Bridge from Open Library (authors, works, editions) |
| P1938 | Project Gutenberg author ID **[V]** | Link / bridge |
| P2034 | Project Gutenberg ebook ID **[V]** | Bridge from LibriVox `url_text_source` |
| P214 | VIAF cluster ID **[V]** | Bridge from Open Library `remote_ids.viaf` |
| P213 | ISNI [U] | Bridge from `remote_ids.isni` |
| P212 / P957 | ISBN-13 / ISBN-10 **[V]** | Edition bridge |
| P724 | Internet Archive ID [U] | Bridge |
| P569 / P570 / P106 / P800 | date of birth, date of death, occupation, notable work [U] | Disambiguation |
| P742 | pseudonym [U] | Alias matching |
| P7085, P11892, P12361 | TikTok, Threads, Bluesky identifiers [U: numbers uncertain] | Optional extra links; verify before use |

**Sitelinks → Wikipedia URL.** Request `props=sitelinks/urls` with
`sitefilter=<lang>wiki|enwiki` and read `sitelinks.<lang>wiki.url`; or build
`https://<lang>.wikipedia.org/wiki/<title, spaces → underscores, percent-encoded>`.
Fallback chain: UI language → the user's other preferred languages → `enwiki` → none
(optionally the work's own language for a book page). Only site ids of the form
`<code>wiki` are Wikipedias; exclude `commonswiki`, `specieswiki`, `metawiki`,
`wikidatawiki`, `mediawikiwiki`, `sourceswiki`, and anything ending in `wikiquote`,
`wikisource`, `wikibooks`, `wikinews`, `wikiversity`, `wikivoyage`. Site ids use `_`
where host names use `-` (`zh_min_nanwiki` → `zh-min-nan.wikipedia.org`) [U].

**URL templates** (`{v}` = statement value; all [U] until checked against P1630):

| Link | Template |
|---|---|
| Wikipedia (author or book) | sitelink URL as above |
| Official website | value of P856 |
| X | `https://x.com/{v}` |
| Facebook | `https://www.facebook.com/{v}` |
| Instagram | `https://www.instagram.com/{v}/` |
| YouTube | `https://www.youtube.com/channel/{v}` |
| Mastodon | split `{v}` at `@` into user and server → `https://{server}/@{user}` |
| Goodreads author | `https://www.goodreads.com/author/show/{v}` |
| LibriVox author | `https://librivox.org/author/{v}` |
| Open Library | `https://openlibrary.org/authors/{v}` (`…A`), `/works/{v}` (`…W`), `/books/{v}` (`…M`) |
| Project Gutenberg | author `https://www.gutenberg.org/ebooks/author/{v}`; ebook `https://www.gutenberg.org/ebooks/{v}` |
| VIAF / ISNI | `https://viaf.org/viaf/{v}/` ; `https://isni.org/isni/{v without spaces}` |
| Wikidata item | `https://www.wikidata.org/wiki/{QID}` |

Statement selection: skip `deprecated` rank; prefer `preferred`; skip statements with
an end-time qualifier (closed accounts) [U: P582]; at most one link per network. Never
search a social network by name: a link exists only if it is on the author's own
Wikidata item.

**Finding the right item (wrong-person avoidance).** Resolve the *book first*:

1. Bridges, strongest first: Gutenberg ebook number parsed from LibriVox
   `url_text_source` → P2034; a Wikipedia URL in LibriVox `url_project` →
   `wbgetentities&sites=<lang>wiki&titles=<title>`; Open Library work id → P648;
   ISBN → P212/P957 → edition → P629 → work.
2. Then authors come from the work's P50 values. No name search is needed, and the
   person is right by construction.
3. Author-only bridges: Open Library `remote_ids.wikidata` **[V]**; LibriVox author
   id → P1899; VIAF/ISNI.
4. Last resort, name search (`wbsearchentities`), accepted only if exactly one
   candidate passes all of: P31 = human; label or alias equals the normalised name;
   an author-like occupation (writer, novelist, poet, playwright, essayist,
   children's writer…); and at least one of (a) birth/death year equals the
   catalogue's (`dob`/`dod` from LibriVox, `birth_date` from Open Library), (b) a
   work whose P50 is this person matches a title in the user's library or the
   catalogue. Two surviving candidates, or none, → no link, queue for review. A year
   mismatch is a hard reject.

Series via Wikidata: read P179 on the work, take the qualifier P1545 for the position,
fall back to walking P155/P156. For "next in series" list items with P179 = series
and sort by P1545 numerically.

### 5.5 Wikipedia REST — later (summary text); URL building now via sitelinks

`https://{lang}.wikipedia.org/api/rest_v1/page/summary/{title}` returns `titles`,
`pageid`, `extract`, `extract_html`, `thumbnail`, `originalimage`, `lang`, `dir`,
`timestamp`, `description`, `content_urls.desktop.page` **[V: via third-party
descriptions]**; `type` (`standard`, `disambiguation`, …) and `wikibase_item` [U].
Reject `type = disambiguation`. Text is CC BY-SA [U]: showing an extract requires
attribution and a link. Dogear's OB-20/OB-21 need only the URL, which comes from
Wikidata sitelinks without calling Wikipedia at all.

### 5.6 Google Books — later, optional, never a foundation

`GET https://www.googleapis.com/books/v1/volumes?q=…` with field keywords `intitle:`,
`inauthor:`, `inpublisher:`, `subject:`, `isbn:`, `lccn:`, `oclc:`; `langRestrict`,
`printType`, `projection`, `maxResults` (default 10, max 40), `startIndex`, `orderBy`,
`key`; response `totalItems`, `items[].volumeInfo` with `title`, `authors`,
`publisher`, `publishedDate`, `description`, `industryIdentifiers`, `categories`,
`language`, `imageLinks` **[V]**. The documentation says public requests should carry
an API key **[V]**; quota figures [U]. Proprietary data under Google's terms. In
October 2026 developers reported `intitle:`/`inauthor:` and ISBN queries returning
zero results with no acknowledgement from Google in the thread **[V]**. Offer it only
as a user-enabled provider with the user's own key.

### 5.7 MusicBrainz — later

Root `https://musicbrainz.org/ws/2/`, `fmt=json`; lookup, browse and search patterns;
`inc=` values include `artist-credits`, `recordings`, `release-groups`,
`artist-rels`, `work-rels`, `recording-level-rels`, `work-level-rels`, `genres`
**[V]**. Hard limit of 1 request/s per client and a mandatory User-Agent of the form
`Name/version ( contact )`; violations get HTTP 503 **[V]**. Audiobook guideline:
artist credit "Author read by Narrator", a separate release group per reading,
narrators linked to recordings as "spoken vocals", the written work linked with the
author as writer **[V]**. An "Audiobook" release-group secondary type and Lucene
search fields (`release:`, `artist:`, `secondarytype:audiobook`, `barcode:`) [U]. Core
data CC0 [U]. Coverage of audiobooks is thin; useful mainly for CD-published titles.

### 5.8 Narrator data

There is **no comprehensive open narrator database**. In order of usefulness:

1. LibriVox readers per section: complete for LibriVox, open **[V]**.
2. MusicBrainz "spoken vocals" relationships: open, sparse **[V: guideline]**.
3. Wikidata: sparse and inconsistently modelled [U].
4. Open Library edition `contributions`: free text, unreliable **[V: shape]**.
5. Audible's catalogue and aggregators built on it (Audnexus: base
   `https://api.audnex.us`, GPL-3 software, data licence unstated **[V]**): rich but
   not open data. Not integrated by default; leave a "custom provider" seam.

So narrators come mainly from local evidence (dedicated tags, composer, `reader.txt`,
NFO, `{braces}`) and from LibriVox.

### 5.9 Summary

| Source | Decision | Purpose |
|---|---|---|
| LibriVox API | now | Catalogue (OB-9), readers, genres, bridges |
| Internet Archive metadata | now | Hash verification, file lists |
| Open Library | now | Work identification, year, subjects, covers, author ids |
| Wikidata | now | Author/book links, series and order, genre, audience |
| Wikipedia REST | later | Optional summary text |
| MusicBrainz | later | CD audiobooks, narrator relationships |
| Google Books | later, opt-in | Extra descriptions/ISBNs with the user's key |
| Audible-derived | not by default | Provider seam only |

---

## 6. Proposed identification pipeline

```
S0 inventory → S1 evidence → S2 normalise → S3 local consensus
   → S4 candidates → S5 score → S6 decide → S7 merge with provenance → S8 persist
```

### 6.1 Evidence model

Every extracted fact is a row:
`{book_id, field, value_raw, value_norm, source, locator, weight, extracted_at}` where
`source` is an enum (`user`, `abs_json`, `opf`, `nfo`, `desc_txt`, `reader_txt`,
`tag_dedicated`, `tag_generic`, `cue`, `playlist`, `path_layout`, `path_pattern`,
`filename`, `ia_meta`, `librivox`, `openlibrary`, `wikidata`, `musicbrainz`,
`googlebooks`) and `locator` says exactly where (file + tag key, path segment, URL +
JSON pointer). Evidence is append-only and re-derivable; the *resolved* value per field
is a separate row holding `value`, `confidence`, `winning_evidence_ids`, `locked`.
`book_id` is the relocation-invariant identity (OB-11), never a path.

### 6.2 Title normalisation

Keep `value_raw`. Produce a *display* title and a *match key*.

Display cleaning, in order:

1. NFKC, trim, collapse whitespace; `_` → space when there are no spaces.
2. Remove and record as flags: `(Unabridged)`, `[Unabridged]`, `- Unabridged`,
   `(Abridged)` → `abridged`; `(Dramatized)`, `(Dramatic Reading)`,
   `(version N)` → `edition_note`.
3. Remove noise: `(LibriVox)`, `- LibriVox`, `(Audiobook)`, `[Audiobook]`,
   `Audio Book`, `[MP3]`, `(MP3 CD)`, `64kb`, `128kbps`, a trailing audio extension.
4. Move to their own fields: `[ASIN]`, `{narrator}`, `(YYYY)`,
   `read by X` / `narrated by X`, `by Author` at the end, disc/part markers
   (`Disc 2`, `CD 1`, `Part 03 of 12`), a leading track number.
5. Extract series markers (section 6.4) and remove them from the title.

Match key: display title → case-fold → strip diacritics → `&` → `and` → remove
punctuation → drop one leading article (the, a, an; language-specific lists for the
book's language) → collapse spaces. Keep a second key without the subtitle (text after
`: ` or ` - `). Compare with a token-set ratio; take the better of full-vs-full and
main-vs-main.

### 6.3 People normalisation

Splitting one string into names:

1. Split on `;`, ` & `, ` and ` (also `und`, `et`, `y`, `e` for the book's language),
   ` with `, `/`.
2. For each piece containing commas: exactly two chunks and the first is surname-like
   (one token, or particle + token such as `de Balzac`, `Le Guin`, `van Dyke`) →
   "Last, First", flip it. Otherwise the commas separate names. Audiobookshelf's own
   examples include `Kishimi, Ichiro & Koga, Fumitake` and
   `Ichiro Kishimi, Fumitake Koga` **[V]**; both must yield two people.
3. Strip role suffixes into a role field: `(Narrator)`, `(Translator)`, `(Editor)`,
   `- introduction`, `(Illustrator)`.

Match key for a person: case-fold, strip diacritics, remove dots, join adjacent single
letters (`J. R. R.` = `J.R.R.` = `JRR`), drop honorifics and suffixes (Sir, Dr, Mrs,
Jr, Sr, III), collapse spaces. Two names are the same person when keys are equal, or
surnames are equal and the given names are initial-compatible (`A. Conan Doyle` ~
`Arthur Conan Doyle`); the latter is "probable" and must not merge two tags without a
shared external id. `Various`, `Anonymous`, `Unknown` are special non-person values.

### 6.4 Series and sequence extraction

Apply to: dedicated tags (value used directly), `TIT1`/`GRP1`/`©grp`/grouping
strings, album-sort strings, titles, folder parts.

| Pattern (case-insensitive) | Example | Result |
|---|---|---|
| `^(.+?)\s*#\s*(N)$` | `Sherlock Holmes #3` | series, N |
| `^(.+?),?\s+(?:book|bk\.?|vol(?:ume)?\.?|part|no\.?)\s*(N)$` | `Oz, Book 2` | series, N |
| `^(.+?)\s*[;:,-]\s*(?:book|volume)\s+(N)(?:\s+of\s+\d+)?$` | `Barsoom - Book 1 of 11` | series, N |
| `^(.+?)\s*\((.+?),?\s+(?:book\s+|vol(?:ume)?\.?\s*|#)(N)\)$` | `Title (Oz #2)` | title, series, N |
| `^(?:book|volume)\s+(N)\s+(?:of|in)\s+(?:the\s+)?(.+?)(?:\s+series)?$` | `Book 3 of the Barsetshire series` | N, series |
| `^(.+?)\s+(0\d{1,2})\s+-\s+(.+)$` | `Barsoom 01 - A Princess of Mars` | series, N, title |

`N` = `\d{1,3}(?:\.\d{1,2})?`, also a range `\d+-\d+` (omnibus: store start and end),
Roman numerals I–XXX, and number words one–twenty. Store the sequence as a decimal
string plus a numeric sort value. A book may belong to several series. Equal numeric
values (`3`, `03`, `3.0`) are the same position.

### 6.5 Source × field weights

Base weight = probability the value is right *if this source asserts it*. `–` means
the source does not provide the field.

| Source | Title | Authors | Narrators | Series | Seq. | Year | Publisher | Descr. | Genres | Language | Ids |
|---|---|---|---|---|---|---|---|---|---|---|---|
| User edit | lock | lock | lock | lock | lock | lock | lock | lock | lock | lock | lock |
| `metadata.json` (ABS) | .95 | .95 | .95 | .95 | .95 | .90 | .90 | .90 | .90 | .90 | .95 |
| OPF | .90 | .90 | .85 | .90 | .90 | .80 | .85 | .85 | .70 | .85 | .90 |
| NFO | .80 | .80 | .80 | .80 | .80 | .70 | .80 | .80 | .60 | .70 | .85 |
| `reader.txt` / `desc.txt` | – | – | .85 | – | – | – | – | .85 | – | – | – |
| Tags, dedicated keys | – | – | .90 | .90 | .90 | – | – | – | – | – | .90 |
| Tags, generic keys | .80 | .80 album artist, .65 artist | .70 composer, .50 split | .60 parsed | .60 | .60 | .75 | .70 | .50 | .70 | – |
| Cue / playlist | .60 | .40 | – | – | – | .50 | – | – | .40 | – | – |
| Path, recognised layout | .70 | .70 | .75 braces | .70 | .75 | .60 | – | – | – | – | .85 |
| Path, single-name pattern | .55 | .45 | .70 | .50 | .60 | .60 | – | – | – | – | .85 |
| File names | .40 | .30 | – | .30 | .40 | – | – | – | – | – | – |
| IA `_meta.xml` | .90 | .85 | – | – | – | .50 | – | .80 | .50 | .85 | 1.0 |
| LibriVox (matched) | .95 | .97 | .97 | – | – | .80 | – | .90 | .90 | .95 | 1.0 |
| Open Library (matched) | .85 | .90 | – | – | – | .85 first publ. | .60 | .70 | .60 | .70 | .90 |
| Wikidata (matched) | .85 | .95 | – | .90 | .90 | .85 first publ. | – | – | .70 | .80 | .95 |
| MusicBrainz (matched) | .80 | .85 | .85 | – | – | .70 | .70 | – | .50 | .70 | .90 |
| Google Books (matched) | .75 | .80 | – | – | – | .60 | .75 | .75 | .50 | .80 | .85 |

Catalogue rows are multiplied by the candidate's match score (section 6.7).

**Combining.** Group evidence for a field by normalised value. Sources in the same
family (all tags of one book; all path-derived rows) count once, using their maximum.
Confidence of a value = `1 − Π(1 − wᵢ)` over the families supporting it. A value seen
in tags of fewer than 60 % of the book's files has its tag weight halved.

**Field thresholds.** ≥ 0.70 accepted; 0.40–0.69 stored and shown as *uncertain*;
< 0.40 kept as evidence only. If the runner-up value reaches 80 % of the winner's
confidence, mark the field *conflicted* and queue it for review.

### 6.6 Conflict rules

1. A locked (user-edited) field is never changed; new evidence is still recorded and
   may be offered as a suggestion.
2. **Album artist vs folder author.** Equal after normalisation → keep the tag's
   spelling. Folder is a "Last, First" or initials variant → same person. Tag is a
   placeholder or a publisher/producer → use the folder. Tag contains the folder
   author plus other names → author = folder author, the rest become narrator
   candidates. Genuinely different → keep the tag (0.80 vs 0.70), mark conflicted; a
   catalogue match that agrees with one side settles it.
3. **Album vs folder title.** Prefer the album unless it is generic, a disc label, or
   a truncated prefix of the folder title. When the folder title equals the album
   plus extra text after ` - ` or `: `, the extra is a subtitle candidate.
4. **Series.** Dedicated tag > series folder > parsed grouping > pattern in title.
   Positions that differ only in formatting are equal.
5. **Narrator/author swap.** If the same person is both the only author and the only
   narrator by different sources, keep both (self-narrated) only when a dedicated
   narrator key says so; otherwise drop the narrator.
6. **Years.** Tag and path years are `audio_release_date` candidates; catalogue first
   publication years are `first_published_year`. They do not conflict.
7. **Online vs local.** Catalogue data fills empty fields and canonicalises equal
   values (spelling, diacritics). It replaces a differing local value only when the
   match was auto-accepted **and** the local confidence is below 0.70.
8. **Per-file disagreement.** Use the majority value across files for book-level
   fields; per-file values that differ (title, sometimes narrator) stay section-level.

### 6.7 Candidates, scoring, thresholds

Candidate generation, cheapest first: (1) local catalogue index by IA identifier,
LibriVox slug, ISBN/ASIN; (2) local index by title key + author key; (3) online
LibriVox by anchored title; (4) Open Library search by title + author; (5) Wikidata
through bridges. Stop at the first stage that produces an auto-accept.

Match score:

```
hard identifiers:
  file hashes equal catalogue hashes                      → 1.00
  IA identifier (S2/S3) + sections/durations agree (S6)   → 0.97
  ISBN or ASIN equal                                      → 0.95
otherwise:
  score = 0.40·title_sim + 0.25·author_sim + 0.15·structure + 0.10·language
        + 0.05·year + 0.05·narrator
  title_sim, author_sim ∈ [0,1] (token-set ratio on match keys; best author pairing)
  structure: 1 if section count equal and total duration within 2 %;
             0.5 if total duration within 10 %; 0 otherwise; 0.5 if unknown
  language, year, narrator: 1 equal (year within ±1), 0 different, 0.5 unknown
caps:
  authors known on both sides and author_sim < 0.5        → score ≤ 0.50
  languages known and different                           → score ≤ 0.60
  series position present on both sides and different     → score ≤ 0.55
```

| Outcome | Condition |
|---|---|
| **Auto-accept** | score ≥ 0.85 **and** margin over the runner-up ≥ 0.10 |
| **Needs review** | 0.60 ≤ score < 0.85, or margin < 0.10 |
| **Ignore** | score < 0.60 |

Auto-accepted matches are still reversible (one tap "wrong book"), and a rejection is
remembered so the same candidate is not proposed again.

### 6.8 Age group and topics, derived honestly

Assign only from explicit evidence; otherwise leave `unspecified`.

- **Age group = children**: a LibriVox genre beginning "Children's"; an Open Library
  subject matching `(?i)\b(juvenile|children'?s)\b` (e.g. "Juvenile fiction",
  "Children's stories"); BISAC code prefix `JUV`/`JNF`; Wikidata P2360 naming children.
- **Young adult**: subject matching `(?i)\byoung adult\b|\bteen`; BISAC `YAF`/`YAN`;
  P2360 naming adolescents/young adults.
- **Adult**: only an explicit adult marker (LibriVox "Erotica" genre, P2360 naming
  adults). The absence of a children's marker is *not* evidence of "adult".
- The MP4 advisory atom and Mp3tag's `ITUNESADVISORY` (1 = explicit, 2 = clean
  **[V]**) set a separate `explicit` flag, not an age group.
- **Topics**: Open Library `subjects`, `subject_places`, `subject_people`,
  `subject_times`; Wikidata P921; IA `subject`. Drop housekeeping values
  ("Open Library Staff Picks" **[V]**, "Accessible book", "Protected DAISY",
  "In library", "Large type books", award and list markers, anything containing `:`
  namespace prefixes) and route genre-like values through section 7's map. Keep at
  most 12, ranked by number of agreeing sources.
- Every derived tag stores its provenance, and the UI can show "from Open Library
  subject 'Juvenile fiction'". Two sources that disagree → conflicted, no auto value.
- Never infer audience or topic from the title, cover, author's other books, or
  listening behaviour.

### 6.9 Re-identification

Re-run S1–S7 for a book when its file set or any sidecar changes, when the user asks,
or when a catalogue cache entry used by it is refreshed. Locked fields and rejected
candidates persist. Moving or renaming a book re-derives path evidence only; identity
and locks hang off the fingerprint-based `book_id`.

---

## 7. Controlled vocabulary

### Tag kinds

| Kind | Cardinality per book | Notes |
|---|---|---|
| `author` | 0..n, ordered | Person entity; external ids: wikidata, openlibrary, librivox, viaf, isni |
| `narrator` | 0..n, ordered; may also attach per section | Person entity (LibriVox `reader_id`) |
| `translator` | 0..n | Person entity |
| `series` | 0..n, each with `sequence` (decimal string) and sort value | External id: wikidata |
| `genre` | 0..n | Controlled list below; hierarchical |
| `topic` | 0..n | Free vocabulary with a subtype: `subject`, `place`, `person`, `time` |
| `age_group` | 0..1 | Controlled list below |
| `language` | 1..n | BCP 47 tag; store ISO 639-3 as received |
| `publisher` | 0..n | Audio publisher and text publisher are distinct roles |
| `era` | 0..1 | Period of first publication (below) |
| `custom` | 0..n | User-defined; never touched by automation |

Schema sketch: `tag(id, kind, name, sort_name, parent_id, external_ids)`,
`tag_alias(tag_id, alias, match_key)`,
`book_tag(book_id, tag_id, role, position, sequence, source, confidence, locked)`.
Tags merge only on an equal external id or an explicit user action, never on name
similarity alone.

### Starter genre taxonomy

Two levels; the id is stable, the label localisable. LibriVox names other than
"Literary Fiction" and "Published 1800 -1900" **[V]** are [U]: generate the definitive
mapping from the genre ids returned by the API. BISAC prefixes are [U], and the BISAC
list itself is BISG's licensed property: map codes that arrive in data, do not ship
the list. Unmapped inputs stay as `topic` tags so nothing is lost.

| Dogear id | Label | LibriVox genres | BISAC prefix | Open Library subject pattern |
|---|---|---|---|---|
| `fic.general` | General & Literary Fiction | General Fiction, Literary Fiction, Published … | FIC000, FIC019 | `^fiction$`, `literary` |
| `fic.classics` | Classics & Antiquity | Classics (Greek & Latin Antiquity), Ancient Texts | FIC004 | `classic` |
| `fic.adventure` | Action & Adventure | Action & Adventure Fiction | FIC002 | `adventure` |
| `fic.crime` | Crime & Mystery | Crime & Mystery Fiction, Detective Fiction | FIC022 | `mystery`, `detective`, `crime` |
| `fic.thriller` | Thriller & Suspense | Suspense, Espionage, Political & Thrillers | FIC031 | `thriller`, `suspense`, `spy` |
| `fic.scifi` | Science Fiction | Science Fiction | FIC028 | `science fiction` |
| `fic.fantasy` | Fantasy | Fantasy Fiction, Fantastic Fiction | FIC009 | `fantasy` |
| `fic.horror` | Horror & Gothic | Horror & Supernatural Fiction, Gothic Fiction | FIC015 | `horror`, `ghost`, `gothic` |
| `fic.historical` | Historical Fiction | Historical Fiction | FIC014 | `historical fiction` |
| `fic.romance` | Romance | Romance | FIC027 | `romance`, `love stories` |
| `fic.humour` | Humour & Satire | Humorous Fiction, Satire | FIC016, FIC052 | `humor`, `satire` |
| `fic.war` | War & Military Fiction | War & Military Fiction | FIC032 | `war stories` |
| `fic.western` | Westerns | Westerns | FIC033 | `western stories` |
| `fic.sea` | Nautical & Sea Stories | Nautical & Marine Fiction | FIC047 | `sea stories` |
| `fic.family` | Family & Domestic Life | Family Life, Culture & Heritage Fiction | FIC045 | `domestic fiction`, `families` |
| `fic.myth` | Myths, Legends & Fairy Tales | Myths, Legends & Fairy Tales, Sagas | FIC010 | `fairy tales`, `mythology`, `folklore` |
| `fic.short` | Short Stories | Short Stories, Anthologies | FIC029 | `short stories` |
| `fic.religious` | Religious Fiction | Religious Fiction, Christian Fiction | FIC042 | `christian fiction` |
| `fic.nature` | Nature & Animal Stories | Nature & Animal Fiction | FIC001 | `animals.*fiction` |
| `fic.erotica` | Erotica | Erotica | FIC005 | `erotic` |
| `drama` | Plays & Drama | Plays, Comedy, Tragedy | DRA | `drama`, `plays` |
| `poetry` | Poetry | Poetry and its subgenres | POE | `poetry` |
| `nf.biography` | Biography & Memoir | Biography & Autobiography, Memoirs | BIO | `biography`, `autobiograph` |
| `nf.history` | History | History and its periods | HIS | `history` |
| `nf.philosophy` | Philosophy | Philosophy | PHI | `philosophy` |
| `nf.religion` | Religion & Spirituality | Religion, Bibles, Christianity | REL, BIB | `religio`, `theology` |
| `nf.science` | Science & Nature | Science, Nature, Animals, Mathematics | SCI, NAT, MAT | `science`, `natural history` |
| `nf.technology` | Technology & Engineering | Technology & Engineering | TEC | `technology`, `engineering` |
| `nf.health` | Medicine, Health & Psychology | Medical, Health & Fitness, Psychology | MED, HEA, PSY | `medicine`, `health`, `psychology` |
| `nf.society` | Politics, Law & Social Science | Political Science, Law, Social Science | POL, LAW, SOC | `politic`, `law`, `sociology` |
| `nf.business` | Business & Economics | Business & Economics | BUS | `business`, `economics` |
| `nf.education` | Education & Language | Education, Language learning, Writing & Linguistics | EDU, LAN, FOR | `education`, `language` |
| `nf.arts` | Arts, Music & Performing Arts | Art, Design & Architecture, Music, Performing Arts | ART, ARC, MUS, PER | `art`, `music`, `theater` |
| `nf.travel` | Travel & Geography | Travel & Geography, Exploration | TRV | `travel`, `voyages` |
| `nf.truecrime` | True Crime | True Crime | TRU | `true crime` |
| `nf.selfhelp` | Self-Help & Relationships | Self-Help, Family & Relationships | SEL, FAM | `self-help`, `conduct of life` |
| `nf.home` | Home, Food & Hobbies | House & Home, Cooking, Gardening, Crafts & Hobbies | CKB, GAR, CRA, HOM | `cooking`, `gardening` |
| `nf.sports` | Sports & Recreation | Sports & Recreation, Games | SPO, GAM | `sports` |
| `nf.essays` | Essays & Letters | Essays & Short Works, Literary Collections, Letters | LCO | `essays`, `letters` |
| `nf.reference` | Reference | Reference | REF | `reference`, `dictionaries` |
| `nf.war` | Military History | War & Military (non-fiction) | HIS027 | `military history` |

Children's and young-adult categories ("Children's Fiction", "Children's Non-fiction",
BISAC `JUV*`, `JNF*`, `YAF*`, `YAN*`) map to the matching genre above **plus** the age
group; they are not genres of their own. "Dramatic Readings" maps to a format flag
(`dramatised`), not a genre. LibriVox's "Published before 1800 / 1800–1900 / 1900
onward" map to `era`.

### Age-group values

| Id | Label | Typical range | Assigned from |
|---|---|---|---|
| `unspecified` | — | — | default; no evidence |
| `children` | Children | up to about 12 | section 6.8 |
| `young_adult` | Young adult | about 12–18 | section 6.8 |
| `adult` | Adult | 18+ | explicit marker only |

Optional refinements, assigned only from an explicit catalogue value:
`early_childhood` (to about 5) and `middle_grade` (8–12), both children of `children`.
`explicit` is a separate boolean.

### Era values

`antiquity` (before 500), `medieval` (500–1499), `early_modern` (1500–1799),
`c19` (1800–1899), `c20_early` (1900–1945), `c20_late` (1946–1999), `c21` (2000–).
Derived from `first_published_year` only.

---

## 8. Sources

Fetched and used in this session (basis of every **[V]**):

Audiobookshelf
- https://audiobookshelf.org/docs/documentation/libraries/book-library/directory-structure
- https://docs.audiobookshelf.org/docs/documentation/libraries/book-library/book-metadata
- https://www.audiobookshelf.org/guides/book-scanner/
- https://forgejo.mueller.network/mirror/audiobookshelf.audiobookshelf-web/raw/commit/d04130a2d3bcbadfaca2ab99ff3a54eff41a64fb/pages/docs.vue (older documentation source: tag table, track/disc tags)
- https://git.sudo.is/mirrors/audiobookshelf/src/branch/master/server/utils/parsers/parseOverdriveMediaMarkers.js
- https://github.com/advplyr/audiobookshelf/discussions/59

Other media servers and taggers
- https://jellyfin.org/docs/general/server/media/music
- https://jellyfin.org/docs/general/server/media/books
- https://git.sudo.is/mirrors/jellyfin/src/branch/master/MediaBrowser.Providers/MediaInfo/EmbeddedImageProvider.cs (video only; not used for audio rules)
- https://github.com/EmbySupport/Emby.Docs/blob/master/Audio-Book-Naming.md
- https://emby.media/learn/articles/metadata-discovery/artwork/cover-branding/Metadata-Embedded-Cover-Art.html
- https://emby.media/community/topic/137797-audio-book-tag-mapping/
- https://kodi.wiki/view/Artwork/Album
- https://kodi.wiki/view/Advanced_settings
- https://kodi.wiki/view/Settings/Media/Music
- https://forum.kodi.tv/printthread.php?tid=356250
- https://support.plex.tv/hc/en-us/articles/200220677
- https://forums.plex.tv/t/how-does-plex-pick-album-art-exactly/763474
- https://forums.plex.tv/t/what-logic-does-plex-use-for-displaying-local-album-artwork/409784
- https://forums.plex.tv/t/local-artwork-for-music-libraries/799464
- https://picard-docs.musicbrainz.org/en/config/options_local_files.html
- https://github.com/seanap/Plex-Audiobook-Guide
- https://community.mp3tag.de/t/ws-audible-via-api/64347
- https://www.github.com/openaudible/openaudible/discussions/1292

Tag and chapter formats
- https://www.github.com/taglib/taglib/blob/master/CHANGELOG.md
- https://mail.kde.org/pipermail/taglib-devel/2026-May/003109.html
- https://taglib.org/api/classTagLib_1_1MP4_1_1ItemFactory.html
- https://charleswiltgen.github.io/TagLib-Wasm/api/tag-constants (third-party table of TagLib mappings)
- https://mutagen-specs.readthedocs.io/en/latest/id3/id3v2-chapters-1.0.html
- https://wiki.xiph.org/Chapter_Extension
- https://github.com/Zeugma440/atldotnet/wiki/Focus-on-Chapter-metadata
- https://fuchsia.googlesource.com/third_party/ffmpeg/+/n3.3.7/doc/metadata.texi

LibriVox and Internet Archive
- http://librivox.org/api/info
- https://librivox.org/api/feed/audiobooks/?id=52&format=json (live)
- https://librivox.org/api/feed/audiobooks/id/52/format/xml (live)
- https://huggingface.co/datasets/mrfakename/librivox-catalog-full/viewer/default/train?p=0 (third-party copy; extended fields)
- https://forum.librivox.org/viewtopic.php?p=1929902
- https://wiki.librivox.org/index.php/What_is_ID3
- https://wiki.librivox.org/index.php/How_to_Add_or_Edit_ID3_Tags
- https://wiki.librivox.org/index.php/LibriVoxAPI
- https://archive.org/developers/metadata-schema/index.html
- https://archive.org/developers/md-read.html
- https://archive.org/services/docs/api/metadata.html
- https://blog.archive.org/2013/07/04/metadata-api/

Open Library
- https://openlibrary.org/developers/api
- https://openlibrary.org/dev/docs/api/search
- https://openlibrary.org/dev/docs/api/books
- https://openlibrary.org/dev/docs/api/authors
- https://openlibrary.org/dev/docs/api/covers
- https://openlibrary.org/developers/licensing
- https://openlibrary.org/works/OL45804W.json , https://openlibrary.org/books/OL7353617M.json , https://openlibrary.org/authors/OL23919A.json (live)

Wikidata, Wikipedia, MusicBrainz, Google Books, others
- https://www.wikidata.org/wiki/Wikidata:Data_access
- https://www.wikidata.org/wiki/Wikidata:Identifiers
- https://doc.wikimedia.org/Wikibase/master/php/docs_topics_json.html
- https://github.com/maxlath/wikibase-sdk/blob/main/docs/search_entities.md
- Property labels confirmed from search-result page titles only: https://www.wikidata.org/wiki/Property:P2002 , …/P2013 , …/P2003 , …/P2397 , …/P4033 , …/P2963 , …/P8383 , …/P1899 , …/P1938 , …/P2034 , …/P214 , …/P179 , …/P1545
- https://apis.io/json-structure/wikipedia/rest-v1-summary-structure/ and https://dev.to/0012303/wikipedia-has-a-secret-rest-api-get-clean-json-summaries-for-any-topic-4h33 (third-party descriptions of the summary endpoint)
- https://musicbrainz.org/doc/MusicBrainz_API
- https://musicbrainz.org/doc/MusicBrainz_API/Rate_Limiting
- https://mb.videolan.org/doc/Style/Specific_types_of_releases/Audiobook (mirror of the MusicBrainz guideline)
- https://developers.google.com/books/docs/v1/using
- https://discuss.google.dev/t/google-books-api-intitle-inauthor-queries-return-zero-results-while-plain-queries-succeed-october-2026/401929
- https://apis.io/providers/audnexus/

Could not be fetched (blocked, not found by the fetcher, or disallowed), so anything
depending on them is [U]:
- Audiobookshelf source: `raw.githubusercontent.com/advplyr/audiobookshelf/master/server/utils/scandir.js`, `…/server/scanner/AudioFileScanner.js`, `github.com/advplyr/audiobookshelf/tree/master/server`, `git.sudo.is/mirrors/audiobookshelf/src/tag/v2.19.2/server/utils/scandir.js`, `www.audiobookshelf.org/docs/`
- `openlibrary.org/search.json?…` (robots-disallowed for the fetcher)
- `www.wikidata.org/w/api.php?action=wbsearchentities…`, Wikidata property pages, `Special:EntityData`, `Wikidata:WikiProject_Books`, the property list reports
- `www.mediawiki.org` pages (Wikibase API, REST API reference, API access policy, summary spec)
- `en.wikipedia.org/api/rest_v1/page/summary/…`
- `archive.org/metadata/<librivox item>`, `archive.org/download/nasa/nasa_meta.xml` and `…_files.xml` (redirect target refused)
- `trac.ffmpeg.org/ticket/7184` (the default time base question in section 1.2)
- `docs.mp3tag.de/customization/options/tags/mapping/` (fetched, but the fixed mapping table is on a linked page that was not reached)
