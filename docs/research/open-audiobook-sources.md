# Open audiobook sources — catalogue research

Research date: 2026-12-12/13. Author: catalogue researcher (agent). Audience: the
project manager (section 1) and the engineer writing the HTTP clients (sections 2–5).

## How to read the evidence tags

Every non-trivial claim carries one of these tags.

| Tag | Meaning |
|-----|---------|
| **[live]** | Seen in a live response on 2026-12-12. The research sandbox could only reach the web through a fetch tool that answers questions about a page (it does not hand back raw bytes), so "live" means "a real response was fetched and interrogated field by field", not "I diffed the bytes". |
| **[src]** | Read in the LibriVox catalogue source code (`github.com/LibriVox/librivox-catalog`, commit `fd33a43`, 2026-11-28) or the official Internet Archive Python client (`github.com/jjjake/internetarchive`, commit `df3c856`, 2026-12-03). Authoritative for behaviour, but the deployed server could differ. |
| **[doc]** | Stated in the provider's own documentation or blog. |
| **[unverified]** | From general knowledge, inference, or a third party. The implementer must check before relying on it. |

Requests that were blocked in the sandbox (so the corresponding facts are **[src]** or
**[unverified]** rather than **[live]**) are listed in section 6.

---

## 1. Answer to OB-15 — "is there any other open audiobook provider?"

**Short answer: yes, but only two are worth integrating, and both are reachable through
infrastructure we need anyway.** LibriVox is by far the largest genuinely open
catalogue. Its audio is hosted on the Internet Archive, and the Internet Archive also
hosts the only other large, legally clean, machine-readable collection (Project
Gutenberg's synthetic-voice audiobooks). Wolne Lektury (Polish) is the one independent
provider with a real API and open licences. Everything else is a repackaging of
LibriVox, a link list, or free-to-listen-but-not-open.

| Provider | What it is | Legal status of audio | Size (approx.) | Languages | Machine access | Stream / download URLs | Verdict |
|---|---|---|---|---|---|---|---|
| **LibriVox** | Volunteer-read public-domain books | Public domain dedication; texts are PD **in the USA** (users elsewhere must check) [live, doc] | >21,000 completed projects (Sep 2026) [doc] | ~90 % English, 90+ languages in total [unverified, Wikipedia] | Official JSON/XML API; per-book RSS [live] | Per-chapter MP3 URL in API; whole-book ZIP URL in API [live] | **Integrate now** — OB-9 requires it |
| **Internet Archive — `librivoxaudio`** | The storage behind LibriVox: one IA item per LibriVox book | Same as LibriVox | Same items as LibriVox | Same | Search, scrape, metadata APIs; RSS [live, doc] | Direct file URLs with MD5/SHA-1/CRC-32 per file [src, doc] | **Integrate now, as LibriVox's companion** — it supplies checksums, file sizes, 128 kbps/M4B variants, covers and resume |
| **Internet Archive — Project Gutenberg Open Audiobook Collection** (`gutenberg-audiobooks`) | ~5,000 Gutenberg texts read by neural text-to-speech (Gutenberg + Microsoft + MIT, 2023) | Rights field points to the Project Gutenberg licence; described by its makers as free and open [live] | ~5,000 titles [doc] | English [live, one item] | Same IA APIs | VBR MP3 per chapter; no 64 kbps derivative on the item checked [live] | **Integrate later** — free once the IA provider exists; must be labelled "computer-generated voice" |
| **Internet Archive — `audio_bookspoetry` and community audio** | Catch-all collection for user-uploaded audiobooks and poetry (LibriVox and Gutenberg items are also filed under it) | **Mixed and per item**: public domain, Creative Commons, unclear, and some infringing uploads | Size [unverified] | Many | Same IA APIs | Yes | **Integrate later, filtered** — only items whose `licenseurl` is a recognised open licence; never the whole collection |
| **Project Gutenberg audio** | Two legacy categories: "Audio Book, human-read" (576 items, 527 English) and "Audio Book, computer-generated" (~400, old robotic TTS) [live] | Gutenberg licence / public domain | ~1,000 | Mostly English | Catalogue feeds exist; no audio-specific API [unverified] | MP3/OGG files on gutenberg.org [unverified] | **Skip** — the human-read set largely duplicates early LibriVox [unverified]; the old TTS set is poor |
| **Wolne Lektury** (Poland) | Foundation-run library of school reading and classics with professionally read audiobooks | Public domain or free licences (CC BY-SA 4.0 / Free Art Licence); attribution of reader and director required [live] | Audiobook list is ~1 MB of JSON, order of 2,000 entries (many are single poems) [live size, count unverified] | Polish | Official JSON API, no key [live] | Direct MP3 and OGG URLs per part [live] | **Integrate later** — best second provider; proves the abstraction with a non-IA backend |
| **Legamus** | LibriVox sibling for texts that are PD in Europe (life+70) but **not** in the USA | Legal only where life+70 applies; no explicit recording licence stated [live] | Small; about one new title a year lately (latest June 2025) [live] | English plus several European languages | WordPress blog + RSS only [live] | Files on its own host | **Link out only** — jurisdiction-dependent legality, tiny, no API |
| **Loyal Books** (ex "Books Should Be Free") | Polished front end over public-domain audiobooks, overwhelmingly LibriVox recordings | Same recordings; site itself is © | Claims 7,000+ [live] | Several | No API; podcast feeds [unverified] | Yes | **Skip** — adds no content, only a middleman |
| **Lit2Go** (Univ. of South Florida) | Classroom-oriented readings with PDFs | **Not open**: © USF; max 25 files per non-commercial educational project; commercial use forbidden [live] | A few hundred works [unverified] | English | None | MP3 per passage | **Link out only** |
| **Open Culture "1,000 free audio books"** | Hand-curated link list | Mixed; "free to hear", not "open"; includes affiliate links [live] | ~1,000 links | English | None | Links to Spotify, YouTube, Apple, LibriVox, IA… | **Link out only** |
| **Storynory** | Original children's stories | All rights reserved; licences by arrangement [live] | Hundreds of episodes [unverified] | English | Podcast RSS [live] | MP3 via feed | **Link out only** (or ask them for a licence) |
| **litteratureaudio.com** (French) | Volunteer readers, 10,000+ titles [live, site title] | Recordings belong to each reader; reuse needs consent; some under CC BY-NC variants [live] | 10,000+ | French | RSS/podcast; no API; parts of the site disallow robots [live] | MP3 / ZIP per book | **Link out only** — largest non-English volunteer library, but not open by default |
| **audiocite.net** (French) | Volunteer readings incl. contemporary texts | Per-item CC / Free Art licences; files hosted on IA [live, licences per item unverified] | [unverified] | French | Podcast RSS; no API [live] | MP3 | **Integrate later (maybe)** via the IA provider with licence filter; otherwise link out |
| **vorleser.net** (German) | Publisher-produced free audiobooks | Free for private use only [live] | [unverified] | German | None | MP3 / ZIP | **Link out only** |
| **Mind Webs** (IA item `MindWebs_201410`) | 1970s–90s radio readings of SF short stories | Uploader licence CC BY-NC-ND and a request to link rather than redistribute; the underlying stories are mostly still in copyright [live] | ~190 shows | English | IA APIs | Yes | **Link out only** |
| **Old-time radio on IA** (`oldtimeradio`) | Vintage radio drama | Contested: the main collector group believes it is PD but its own page concedes scripts and source works may still be protected [live] | Thousands of items [unverified] | English | IA APIs | Yes | **Skip for now** — not audiobooks, unclear rights |
| **Scribl / Podiobooks** | Author-released serial audiobooks | Free podcast distribution; no open licence stated [live] | [unverified] | English | None found | Podcast outlets | **Skip** |
| **Standard Ebooks** | Carefully produced public-domain ebooks | n/a | n/a | English | Ebook feeds | **No audio at all** (home page offers only ebooks; the single audio mention is a sponsor link) [live] | **Skip** |
| **Open Library** | Bibliographic catalogue (an IA project) | n/a — metadata only | n/a | n/a | JSON APIs [unverified here] | It lists LibriVox recordings as "Digital Audio" editions carrying the LibriVox project id, and links back to LibriVox/IA [live] | **Use later as a metadata bridge** (work grouping, other editions), not as an audio source |
| **Public OPDS audiobook feeds** | — | — | — | — | LibriVox announced an OPDS catalogue in 2011, but no OPDS route exists in today's catalogue source [doc, src]. No other open audiobook OPDS feed was found. | — | **None exists to integrate** |

Not assessed in depth (each is small or known to be free-but-not-open; treat as
**[unverified]**): Liber Liber "Libro parlato" (Italian), AlbaLearning (Spanish),
ThoughtAudio, Free Classic Audiobooks, Spoken Wikipedia/Wikisource recordings.

**Consequences for the roadmap**

1. Build two clients, not one: a **LibriVox client** (catalogue, search, descriptions,
   readers, genres, Wikipedia link) and an **Internet Archive client** (files, sizes,
   checksums, covers, resume). OB-14's "byte-identical" promise can only be *proven*
   with the IA checksums; LibriVox publishes none.
2. The same IA client later unlocks the Gutenberg synthetic-voice collection and
   licence-filtered community audio at near-zero cost.
3. Wolne Lektury is the right third provider when internationalisation matters.
4. Two findings need a PM decision — see "Decisions needed" at the end of section 3.

---

## 2. LibriVox API reference for implementers

### 2.1 Base URLs and endpoints

| Purpose | URL | Status |
|---|---|---|
| Human documentation | `https://librivox.org/api/info` | [live] |
| Books | `https://librivox.org/api/feed/audiobooks` | [live] |
| Tracks ("sections") | `https://librivox.org/api/feed/audiotracks` | [src]; not fetched live |
| Authors | `https://librivox.org/api/feed/authors` | [src]; not fetched live |
| Ten newest completed books (undocumented) | `https://librivox.org/api/feed/latest_releases` | [src]; not fetched live |
| Site statistics (undocumented) | `https://librivox.org/api/feed/statistics` | [src]; shape unknown |
| Per-book podcast feed | `https://librivox.org/rss/{id}` | [live URL value; template src] |
| Newest releases feed | `https://librivox.org/rss/latest_releases` | [src] |
| Catalogue page by numeric id | `https://librivox.org/{id}` (also by slug, as in `url_librivox`) | [src]; Open Library links use this form [live] |

All are plain `GET`, no key, no authentication [src: keys, auth and limits are disabled
in the REST config].

Parameters may be written as a query string or as path segments; these are equivalent
[doc, live for the first form]:

```
https://librivox.org/api/feed/audiobooks/?id=52&format=json
https://librivox.org/api/feed/audiobooks/id/52/format/json
```

Use the query-string form. It avoids escaping problems with `^`, spaces and `&` in
path segments.

### 2.2 Output format

- Default is **XML**. Always send `format=json` [live]. Other values: `jsonp` (with
  `callback=`), `serialized`, `php` [doc]. The format can also be picked by an
  `Accept` header or a `.json` suffix [src] — do not rely on those.
- JSON arrives on **one line**, with `/` escaped as `\/` and non-ASCII characters as
  `\uXXXX` escapes (PHP defaults) [live]. Any conforming parser handles this; a
  hand-rolled string compare will not.
- XML root is `<xml>` → `<books>` → `<book>` → `<authors>` → `<author>` [live].

### 2.3 `audiobooks` — query parameters

| Parameter | Behaviour | Evidence |
|---|---|---|
| `id` | Numeric project id. Still returns `{"books":[…]}` with one element. | [live] |
| `title` | **Exact** match on the stored title, or **prefix** match when the value starts with `^` (`title=^best`). Case-insensitive. Matches the title *without* its leading article (see 2.5). No substring search. | [live] `^best`; [src] |
| `author` | **Exact** match on the author's **last name** only (`author=Austen`). With `^` the source builds `LIKE '%term'` — a *suffix* match — although the documentation says "anchor the beginning". Treat `^` on `author` as unreliable. First names are not searchable. | [src]; `^` semantics unverified live |
| `genre` | Exact match on a genre **name** (`Literary Fiction`), or case-insensitive prefix with `^`. Genre ids are not accepted. A value matching no genre produces an SQL `IN ()` error instead of an empty result (reported 2013 and 2019; the code path is unchanged). URL-encode `&` in names such as `Action & Adventure Fiction`. | [src]; error unverified live |
| `since` | UNIX timestamp. Keeps projects whose **catalogue date** (a date, server-local) is on or after it. LibriVox asks callers to use midnight-UTC timestamps and not to poll exactly at midnight. Results stay ordered by id, and the catalogue date itself is **not returned**. | [src, doc] |
| `extended` | `1` adds `url_iarchive`, `sections` (with `readers`), `genres`, `translators`. | [live] |
| `coverart` | `1` adds `coverart_jpg`, `coverart_pdf`, `coverart_thumbnail` (each a URL or `null`). | [src]; values seen only in a third-party capture |
| `fields` | Whitelist of top-level keys: `fields={id,title,authors}` or `fields[]=id&fields[]=title`. Sub-groups (`authors`, `sections`, `genres`, `translators`) can be selected, their inner keys cannot. An empty `fields=` is ignored. Percent-encode the braces (`%7B`, `%7D`). | [doc, src]; empty value [live] |
| `limit` | Default **50**, maximum **500** (since about 2026-09-26). | [doc, src] |
| `offset` | SQL-style skip, default 0. | [doc, live `offset=3`] |
| `sort_order` | `asc` (default) or `desc`, always by **project id**. No other sort key exists (`sort_field` accepts only `id`). | [src, doc] |
| `format` | See 2.2. | [live] |

**What is not searchable** [src, and confirmed in forum replies by LibriVox volunteers]:

- no full-text or substring search (searching "Juliet" does not find *Romeo and Juliet*);
- no language filter (`language=` is silently ignored);
- no search by reader, keyword, description, year or first name;
- no "completed only" filter and no total-count field;
- no sort by date, title or popularity.

The practical design is therefore: **mirror the catalogue into a local database**
(page through it once with `limit=500`, then keep it fresh with `since`), and run all
search, filtering and sorting locally. Section 3 gives an Internet Archive query that
covers online full-text-ish search if a local mirror is not wanted.

### 2.4 Response shape

Top level is always an object with one key, `books`, holding an array [live].

```
{"books":[ {book}, {book}, … ]}
```

Book object, keys in the order the server emits them:

| Key | JSON type | Notes |
|---|---|---|
| `id` | **string** (`"47"`) | [live] |
| `title` | string | Leading article stripped: `"Count of Monte Cristo"` [live] |
| `description` | string, **HTML** | Contains tags such as `<i>`, `<br />`, `<p>`, `<a>` and HTML entities. Sanitise before display. [live] |
| `url_text_source` | string | Usually a Gutenberg URL; may be `""` [live] |
| `language` | string | English display name: `"English"`, `"French"`, `"Multilingual"` [live, src] |
| `copyright_year` | **string** (`"1844"`) | May be `""` or `"0"` [live; empty case from LibriVox's own tests] |
| `num_sections` | **string** (`"128"`) | Can disagree with the real section count; count `sections` instead [live value; mismatch reported on the forum] |
| `url_rss` | string | `https://librivox.org/rss/{id}` [live] |
| `url_zip_file` | string | See 2.7. **Contains a literal space.** [live] |
| `url_project` | string | **In practice the book's Wikipedia URL**, or `""` — see 2.8 [live] |
| `url_librivox` | string | Catalogue page [live] |
| `url_other` | string | `""` in every response seen [live] |
| `totaltime` | string | `"49:43:15"`, `"9:09:20"`, `"0:15:30"`; newer projects are zero-padded (`"03:46:36"`). May be short forms or empty. [live, src] |
| `totaltimesecs` | **number** (`178995`) | The only numeric field. Derived from `totaltime`; `0` when that is empty. [live, src] |
| `authors` | array of author objects | [live] |
| `coverart_jpg`, `coverart_pdf`, `coverart_thumbnail` | string or **null** | Only with `coverart=1`; emitted here, between `authors` and `url_iarchive` [src] |
| `url_iarchive` | string | Only with `extended=1`. `https://www.archive.org/details/{identifier}` on older projects, `https://archive.org/details/{identifier}` on newer ones [live; newer form from LibriVox's tests] |
| `sections` | array of section objects | Only with `extended=1` [live] |
| `genres` | array of `{"id":"20","name":"Literary Fiction"}` | Only with `extended=1`; both values strings [live] |
| `translators` | array of author objects, often `[]` | Only with `extended=1` [live] |

Author / translator object [live]:

```
{"id":"431","first_name":"Alexandre","last_name":"Dumas","dob":"1802","dod":"1870"}
```

All five values are strings. `dob` and `dod` are **free text**, not years: observed
`""` and `"fl.1909"`. `first_name` can carry stray whitespace (`"A. W. "`). Collections
use the pseudo-author `{"id":"18","first_name":"","last_name":"Various","dob":"","dod":""}`.

Section object, keys in emitted order [live]:

| Key | JSON type | Notes |
|---|---|---|
| `id` | string | Section id; **not** ordered like `section_number` |
| `section_number` | string | `"1"`, `"2"` … Some books start at `"0"` (a preface or cast list) [live on a catalogue page] |
| `title` | string | May have trailing spaces and `\u` escapes |
| `listen_url` | string | Direct 64 kbps MP3, see 2.6 |
| `language` | string | Per-section language (matters for multilingual collections); defaults to `"English"` |
| `playtime` | **string**, seconds (`"1179"`) | `"0"` when unknown |
| `file_name` | **null** in every section seen | Do not use |
| `readers` | array of `{"reader_id":"14","display_name":"…"}` | One or many (seven on one section seen); can be empty. `display_name` is free text and may include dates in brackets. |

The server query for sections has **no ORDER BY** [src]. Sort client-side by
`section_number` parsed as an integer.

### 2.5 Title quirks

- The stored title omits a leading "The/A/An"; the article lives in a separate column
  that the API does not expose [src]. The catalogue page and RSS feed show the full
  form. Sort and search on the API title as-is; for display either accept the
  article-less title or take the full title from the page `<h1>`/RSS.
- Alternative recordings of the same work are distinguished only by a title suffix,
  `(version 2)`, `(Version 3)`, `(dramatic reading)` [live]. That is **not** a volume
  or sequel marker (see section 5).

### 2.6 Streaming without downloading (`listen_url`)

`listen_url` is a plain HTTPS URL to a 64 kbps MP3 on the Internet Archive [live]:

```
https://www.archive.org/download/count_monte_cristo_0711_librivox/count_of_monte_cristo_001_dumas_64kb.mp3
```

- It can be handed straight to a media player; no token, cookie or referer is needed
  [live: the same URLs are the "Play" links on the public catalogue page].
- The request is answered by a **redirect** to a storage node
  (`https://ia…​.us.archive.org/…` or `https://dn…​.us.archive.org/…`) [live: node URLs
  visible on IA pages]. The player's HTTP stack must follow redirects, and the node URL
  must not be cached — IA moves items between nodes [doc].
- Seeking relies on HTTP `Range`. IA's own client resumes downloads with
  `Range: bytes=N-`, so the file servers honour it [src]. Not tested from this sandbox.
- Never derive a URL from the section number: file numbering and section numbering can
  diverge (book 47 has 128 sections; its last file is numbered 117) [live].
- A 128 kbps variant usually exists beside it (`…_128kb.mp3` on newer projects, an
  un-suffixed VBR `.mp3` on older ones) [live on catalogue and IA pages]. The API does
  not list it; get it from the IA metadata (section 3).
- For projects that are not finished, `listen_url` can be empty [forum report].

### 2.7 Whole-book ZIP (`url_zip_file`)

Current form, for every project [live for ids 47, 52, 55, 4045, 4099, 4180, 21806]:

```
https://archive.org/compress/{identifier}/formats=64KBPS MP3&file=/{identifier}.zip
```

- The value contains a **literal space** and an `&` that is part of the *path*, not a
  query string. Percent-encode the space (`%20`) and do not split on `&`.
- This is the Internet Archive's **on-the-fly** archive service: the ZIP is assembled
  per request from every file of the named format [doc]. LibriVox switched all its
  links to this form on 2025-05-13; before that they pointed at a stored file
  `https://www.archive.org/download/{identifier}/{identifier}_64kb_mp3.zip` [src:
  migration; third-party capture shows the old values].
- **Contents:** only the 64 kbps MP3 files — no cover image, no text, no metadata
  [doc: the format filter selects files by format]. Cover art must therefore come from
  the API/IA, not from the ZIP.
- **Entry names** are the MP3 file names as stored in the item, e.g.
  `count_of_monte_cristo_001_dumas_64kb.mp3`, `whisperinthedark_1_alcott_64kb.mp3`,
  `hamlet_0_shakespeare_64kb.mp3`, `joel_01-03_asv_64kb.mp3` [live file names]. The
  pattern is roughly `{short title}_{number}_{author}_64kb.mp3` but is a human
  convention: numbers are **not always zero-padded**, so plain alphabetical order can
  be wrong (`_10_` before `_2_`). Order tracks by matching each entry name to the
  basename of a section's `listen_url`.
- **Stored or deflated:** could not be determined from the sandbox **[unverified]**.
  Expect stored (MP3 does not compress); check with `unzip -v` on a real download.
- **Size:** not available from the LibriVox API. It is about 8,000 bytes per second of
  audio [src comment], i.e. ≈ 0.48 MB per minute: from under 1 MB (a poem) to about
  1.4 GB (book 47, 49 h 43 m). The "Zip file size" shown on catalogue pages
  (e.g. "106MB") is the sum of the MP3 sizes, not a measured archive size [src].
- **No checksum** is published for the on-the-fly ZIP, and its support for
  `Content-Length` and `Range` is **[unverified]** — assume neither.
- Older items *also* still hold the stored ZIP (`{identifier}_64kb_mp3.zip`, sometimes
  split into `…_chapters1-39_64kb_mp3.zip` parts) [live on the IA page of book 47]; a
  2023 item has none [live]. A stored ZIP is an ordinary file with size and checksums
  in the IA metadata.

### 2.8 Wikipedia and other links (OB-20, OB-21, OB-22)

| Link | In the API? | Where it actually is |
|---|---|---|
| Book's Wikipedia page | **Yes** — `url_project`. The API help text calls this field the forum-thread URL, but the catalogue page renders it under the label "Wikipedia – {title}" [src] and live values are Wikipedia URLs (`https://en.wikipedia.org/wiki/Count_of_Monte_Cristo`). Empty for many books (id 52). Check the host before labelling it "Wikipedia". | API [live] |
| Author's Wikipedia page | **No.** The authors endpoint and the nested author objects carry only id, names and dates [src, live]. | Catalogue HTML: book page sidebar ("Wikipedia – {author}") and `https://librivox.org/author/{id}` ("Wiki – {author}", plus a short biography) [live] |
| Author's Facebook / X / other profiles | **No**, and not on the website either. | Needs another source — Wikidata, section 5 |
| Extra project links (e.g. "M4B Audiobook") | No | Catalogue page sidebar only [live] |
| Series / "Group" | No | Catalogue page only, section 5 |
| Internet Archive page | Yes — `url_iarchive` (with `extended=1`) | API [live] |
| Source text | Yes — `url_text_source` | API [live] |

None of this requires downloading audio, so OB-22 holds. Getting the *author* link
without scraping needs Wikidata (property P1899 maps a LibriVox author id to a Wikidata
entity, whose sitelinks give the Wikipedia article in any language).

### 2.9 Pagination, empty results and errors

There is **no total and no "next" marker**. The end of a result set is signalled in one
of two ways [src; the 404 behaviour is also described by API users on the forum]:

1. a page comes back with fewer than `limit` books; or
2. the request matches nothing — including an `offset` at or past the end — and the
   server answers **HTTP 404** with a body in the requested format:

```
{"error":"Audiobooks could not be found"}
```

So a 404 with that body means "empty page", not "endpoint missing". Do not surface it
as a network failure.

| Situation | HTTP status | Body | Evidence |
|---|---|---|---|
| Nothing matched | 404 | `{"error":"Audiobooks could not be found"}` | [src]; not fetched live |
| `limit` above 500 | 400 | `{"error":"Too many records requested.  Please reduce your \"limit\" parameter.  See https://librivox.org/api/info for details."}` | [src, doc]; not fetched live |
| Unknown genre name | 500-class database error page (not JSON) | — | [src inference, forum reports] |
| Future rate limiting | 429 | — | [doc: announced as possible, not active] |

Ids are sparse: the first ten books by id are 47, 52, 53, 54, 55, 56, 57, 59, 64, 65
[live]. Never iterate by id; page with `offset`.

### 2.10 Unfinished projects leak through

The books query has no status filter [src], so in-progress, abandoned and placeholder
projects are returned too. Volunteers confirmed this on the forum. Recognise a
playable book by **all** of: non-empty `url_zip_file`, non-empty `url_librivox`,
`totaltimesecs > 0`, and (when extended) at least one section with a non-empty
`listen_url`. `since=1` probably excludes never-catalogued projects as a side effect
of the date comparison [src inference, unverified].

### 2.11 Other endpoints

**`audiotracks`** [src; not fetched live]

- `?project_id={id}` → `{"sections":[ … ]}` with the same section keys as above but
  **without `readers`**.
- `?id={section id}` → `{"sections":{ … }}` — a single **object**, not an array.
- Neither parameter → 404 `{"error":"Audiotracks could not be found"}`.
- Prefer `audiobooks?id=…&extended=1`: one call, and it includes readers.

**`authors`** [src; not fetched live]

- `?id={id}` or `?last_name={exact}` → `{"authors":[{"id","first_name","last_name","dob","dod"}]}`.
- No parameters → **every** author in one response (`limit`/`offset` are read but not
  applied).
- No match most likely yields `{"authors":[]}` with HTTP 200 rather than a 404
  [src inference, unverified].

**`latest_releases`** [src; not fetched live] — a bare array (no `books` wrapper) of
the ten most recently catalogued completed projects with `id`, `title_prefix`, `title`,
`url_librivox`, `description`, `project_type`, `coverart_thumbnail`, `date_catalog`,
`language_code`, `language`, `authors[{author,id,dob,dod}]`. It is the only API output
that exposes the catalogue date and the title prefix.

**Per-book RSS** (`url_rss`) [src] — one `<item>` per section with
`<enclosure url="…_64kb.mp3" length="0" type="audio/mpeg"/>`, `<itunes:duration>`,
`<itunes:episode>` (section number) and a channel `<itunes:image>` (cover). A feed for
a placeholder project redirects to a "project not available" page [forum report].

**Website search endpoints** (unofficial, HTML fragments wrapped in JSON, 25 per page)
[src; not fetched live]: `https://librivox.org/advanced_search?…&search_form=advanced`
accepts `title`, `author`, `reader`, `keywords`, `genre_id`, `status`, `project_type`,
`recorded_language`, `sort_order` (`catalog_date` or `alpha`), `search_page`, or a
single `q`. These are the only server-side substring/language/reader searches. They are
scrape-only and can change without notice; do not build core features on them.

### 2.12 Cover art

With `coverart=1` [src; values from LibriVox's own tests and a third-party capture]:

```
coverart_jpg        https://archive.org/download/{identifier}/{name}.jpg
coverart_pdf        https://archive.org/download/{identifier}/{name}.pdf      (printable CD insert)
coverart_thumbnail  https://archive.org/download/{identifier}/{name}_thumb.jpg
```

- Each may be `null`.
- On older books the files live in a **different** IA item (for example
  `https://www.archive.org/download/LibrivoxCdCoverArt12/Count_Monte_Cristo_1110.pdf`),
  so do not assume the cover is inside the book's own item.
- Independent fallback that needs no API field: `https://archive.org/services/img/{identifier}`
  (section 3).

### 2.13 Rate limiting, etiquette, User-Agent

- No key and no enforced rate limit today. LibriVox is run by volunteers on a shared
  server and asked in September 2026 that bulk clients **wait several seconds between
  requests**, page in batches of at most 500, and use `since` for updates [doc].
- They reserve the right to answer **429** to frequent or large requests [doc]. Handle
  429 and `Retry-After` now.
- No User-Agent requirement is documented [doc]. Send a descriptive one anyway
  (`Dogear/<version> (+<project URL>)`); a reader of that announcement reported
  Cloudflare 522/525 errors, so the site sits behind a CDN that may challenge generic
  or empty agents **[unverified]**.
- `extended=1` is expensive server-side (one query per book and per section [src]) and
  large: ten extended books were ~179 KB [live]. Use it for single-book detail or very
  small pages, never for the full-catalogue sync.

### 2.14 Known quirks and outages

- April 2021: a site upgrade broke every API call for about a day (PHP notice about
  `url_other`) [forum]. Expect occasional breakage after LibriVox deployments and
  degrade gracefully to the local mirror.
- LibriVox volunteers have said the API is maintained on spare time and that the
  catalogue is built for LibriVox's own needs first [forum]. Breaking changes are rare
  but support is thin; the September 2026 limit cap is the first in years.
- Typing is uniform-string except `totaltimesecs`; a future driver change could turn
  ids into numbers. Parse ids and counts leniently (accept string or number).
- `num_sections` of `"0"` on real books and section/num mismatches have occurred
  [forum, fixed case by case].

---

## 3. Internet Archive reference for implementers

Host: `https://archive.org`. No key is needed for anything below.

### 3.1 How a LibriVox book maps to an IA item, and back

**LibriVox → IA** [live]: take the last path segment of `url_iarchive`
(`https://www.archive.org/details/count_monte_cristo_0711_librivox` →
`count_monte_cristo_0711_librivox`). The same identifier is the path segment after
`/download/` in every `listen_url` and after `/compress/` in `url_zip_file`, so it can
be recovered even without `extended=1`.

**IA → LibriVox**:

1. Item metadata field **`call_number`** holds the LibriVox project id. LibriVox has
   written it on upload since April 2023 [src]; it is also present on a 2007 item
   ("Call number: 47") and a 2023 item (19047) [live], so older items appear to have
   been back-filled. Coverage of the whole collection is **[unverified]**.
2. Fallback: the item description ends with a link to the LibriVox catalogue page
   [live on a 2023 item; format on old items is inconsistent per LibriVox's own commit
   note].

Other invariants of LibriVox items [src: upload code; live on item pages]: collection
`librivoxaudio` (also listed under `audio_bookspoetry`), `mediatype` `audio`, uploader
account "librivoxbooks", subject string beginning `librivox; audiobooks;`, licence URL
`http://creativecommons.org/publicdomain/mark/1.0/`, language as a three-letter code
on newer uploads. Identifiers usually look like `{slug}_{YYMM}_librivox` but not always
(`this_side_paradise_librivox`), so never construct them.

### 3.2 Search: `advancedsearch.php`

```
https://archive.org/advancedsearch.php?q={lucene}&fl[]=identifier&fl[]=title&fl[]=creator
    &sort[]=downloads+desc&rows=50&page=1&output=json
```

- `q` is Lucene-style: `field:value`, phrases in quotes, grouping with parentheses,
  `AND` (default) / `OR` / `NOT`, ranges `publicdate:[2026-01-01 TO null]`, wildcards
  `title:monte*`, fuzzy `~` [live: IA's search form page].
- `fl[]` repeats per field; `identifier` is always worth requesting. `sort[]` is
  `field asc|desc`. `rows` and `page` paginate (page is 1-based). `output=json`
  (also `xml`, `csv`, `rss`); `callback=` for JSONP.
- **Hard cap: sorted, paged results stop at 10,000** [doc]. Beyond that use the scrape
  API.
- Response shape [src: response captured in IA's own client tests]:

```
{"responseHeader":{"status":0,"QTime":216,"params":{…}},
 "response":{"numFound":50,"start":0,"docs":[ {…}, … ]}}
```

  `numFound` and `start` are numbers. Inside a doc: `identifier`, `title`,
  `description`, `mediatype`, `publicdate` (`"2010-06-30T19:35:59Z"`) are strings;
  `downloads`, `week`, `month`, `year`, `item_size` are numbers; `collection`,
  `format`, `creator`, `subject` arrive as **arrays** in that capture — but IA fields
  are single-or-multi valued, so accept *string or array* for every text field.
  Missing fields are simply absent.
- Fields useful for audiobooks (all offered by the search form [live]): `identifier`,
  `title`, `creator`, `description`, `subject`, `language`, `collection`, `mediatype`,
  `date`, `year`, `publicdate`, `downloads`, `week`, `month`, `avg_rating`,
  `num_reviews`, `item_size`, `format`, `licenseurl`, `call_number`, `btih`, `volume`.
  Sort keys include `downloads`, `week`, `publicdate`, `addeddate`, `title`, `creator`.

Queries we will need (**syntax is standard; each exact query is [unverified]** because
live search calls were blocked in the sandbox):

| Need | `q` |
|---|---|
| All LibriVox books | `collection:librivoxaudio` |
| Free-text search inside LibriVox | `collection:librivoxaudio AND (juliet)` |
| Title / author search | `collection:librivoxaudio AND title:(monte cristo)` · `… AND creator:(dumas)` |
| By language | `collection:librivoxaudio AND language:(fre OR French)` — both code and name occur |
| By topic | `collection:librivoxaudio AND subject:"adventure"` |
| Newest | `collection:librivoxaudio`, `sort[]=publicdate desc` |
| Most popular | same, `sort[]=downloads desc` (or `week desc`) |
| LibriVox id → item | `collection:librivoxaudio AND call_number:47` |
| Gutenberg synthetic voices | `collection:gutenberg-audiobooks` |
| Openly licensed community audiobooks | `collection:audio_bookspoetry AND licenseurl:(*creativecommons.org*)` |

This gives the app the substring search, language filter and popularity sort that the
LibriVox API lacks, joined back to LibriVox through `call_number`.

### 3.3 Search: scrape API (deep paging)

```
https://archive.org/services/search/v1/scrape?q={lucene}&fields=identifier,title&count=1000&cursor={cursor}
```

- `fields` and `sorts` are comma-separated; if `identifier` is a sort key it must be
  last; `count` minimum is **100**; `total_only=true` returns just the count [doc].
- Response [live, on IA's documented example query]:

```
{"items":[{"title":"…","identifier":"…"}, …],"count":5000,"cursor":"W3si…fV0=","total":208899}
```

  `count` and `total` are numbers, `cursor` a string. `identifier` is always included.
  With `count` omitted the server returned 5,000 items (≈413 KB) [live] — always set it.
- **End of results:** the response has no `cursor` key [doc, src].
- Results may shift during a long scrape as items are added or removed [doc].

### 3.4 Item metadata: `https://archive.org/metadata/{identifier}`

Top-level keys [doc; types from a response captured in IA's client tests]:

| Key | Type | Meaning |
|---|---|---|
| `created` | number | Epoch of this metadata *record* — not the item's date |
| `d1`, `d2` | string | Primary / backup storage node |
| `dir` | string | Item path on the node |
| `files` | array | One object per file — see below |
| `files_count` | number | |
| `item_last_updated` | number | Epoch |
| `item_size` | number | Bytes, all files |
| `metadata` | object | The item's descriptive metadata |
| `server` | string | Preferred node |
| `uniq` | number | Internal |
| `workable_servers` | array of strings | |
| `reviews` | array | Optional |
| `is_dark`, `nodownload`, `servers_unavailable`, `tasks`, … | optional flags | Treat `is_dark`/`nodownload` as "not available" |

- A **non-existent identifier returns an empty array** with HTTP 200 [doc]. Test for
  "no `metadata` key" rather than for an HTTP error.
- Sub-reads: `/metadata/{id}/metadata`, `/metadata/{id}/files`, `/metadata/{id}/files/0`
  return `{"result": …}`; `?start=&count=` slices arrays [doc]. For a book with
  hundreds of files, fetch the whole document once and cache it.
- Inside `metadata`, a field is a **string when it has one value and an array when it
  has several** (`"collection":"movies"` versus `"collection":["librivoxaudio","audio_bookspoetry"]`)
  [src capture]. Always normalise to a list. Expect on LibriVox items: `identifier`,
  `title`, `creator`, `description` (HTML), `subject`, `language`, `collection`,
  `mediatype`, `licenseurl`, `call_number`, `date`, `publicdate`, `addeddate`,
  `uploader`, `runtime` (shown as "Run time 49:43:15" on the item page) [live fields on
  item pages; exact JSON key spellings other than those in the capture are unverified].

**File object.** Verified keys and typing [src capture — every value is a string]:

```
{"name":"globe_west_540.jpg","source":"original","format":"JPEG",
 "mtime":"1245274910","size":"66065",
 "md5":"9366a4b09386bf673c447e33d806d904","crc32":"2283b5fd",
 "sha1":"3e20a009994405f535cdf07cdc2974cef2fce8f2"}
```

| Key | Notes |
|---|---|
| `name` | Path relative to the item; may contain subdirectories |
| `source` | `original` (uploaded), `derivative` (made by IA), `metadata` (IA bookkeeping) |
| `format` | Human-readable format name; see table below |
| `size` | Bytes, **as a string** |
| `mtime` | Epoch seconds, as a string |
| `md5`, `sha1`, `crc32` | Lower-case hex strings. **These are what OB-14 verification should use.** |
| `original` | On derivatives: name of the file it was made from [unverified here] |
| `length` | Audio duration, a string — seconds with decimals on current items, `mm:ss` on some old ones [unverified here] |
| `title`, `album`, `artist`/`creator`, `track`, `genre`, `bitrate` | Copied from the MP3's ID3 tags when present; all optional strings [unverified here] |
| `btih` | Torrent info-hash, on the `_archive.torrent` entry [src capture] |
| `private` | `"true"` on files that are not downloadable [unverified here] |

Quirk [src capture]: the entry for `{identifier}_files.xml` (the file list describing
itself) has **only** `name`, `source`, `format`, `md5` — no `size`, `sha1`, `crc32` or
`mtime`. Every key except `name` must be treated as optional.

Formats seen on LibriVox items [live on item pages and listings; the exact
capitalisation of the `format` string is as shown in IA's RSS feed for the two MP3
kinds and otherwise **[unverified]**]:

| Format | Typical file | Present on |
|---|---|---|
| `64Kbps MP3` | `…_64kb.mp3` | all |
| `128Kbps MP3` | `…_128kb.mp3` | newer projects |
| `VBR MP3` | `….mp3` (no suffix) | older projects; Gutenberg synthetic items |
| `Ogg Vorbis` | `….ogg` | older projects only |
| M4B audiobook | `…_librivox.m4b`, sometimes split in parts | many, not all |
| `64Kbps M3U`, `VBR M3U` | `{identifier}_64kb.m3u`, `{identifier}_vbr.m3u` | all |
| ZIP (stored) | `{identifier}_64kb_mp3.zip` | **older projects only** |
| JPEG / JPEG Thumb / PDF | cover `{Name}_{YYMM}.jpg`, `…_thumb.jpg`, CD insert `.pdf` | most |
| Item Tile | `__ia_thumb.jpg` | all |
| Archive BitTorrent | `{identifier}_archive.torrent` | all |
| Metadata | `{identifier}_meta.xml`, `{identifier}_files.xml`, `{identifier}_reviews.xml` | all |
| PNG / spectrogram / waveform JSON | `….png`, `…_spectrogram.png`, `…_esslow.json.gz` | some |

To list a book's tracks from IA alone: take files with `format` = `64Kbps MP3`, order
by `track` if present, otherwise by natural (numeric-aware) filename order.

### 3.5 Download URLs

```
https://archive.org/download/{identifier}/{file name, percent-encoded}
```

- Answers with a redirect to the current storage node; follow it, never store it, and
  never build a URL from `server`/`dir` (IA's documentation says items migrate) [doc].
- `www.archive.org` (used in LibriVox `listen_url` values) and `archive.org` are both
  in use [live].
- **Resume:** send `Range: bytes={have}-`; a range past the end yields HTTP 416, which
  IA's own client treats as permanent, not retryable [src].
- **Verification:** compare MD5 (what IA's client does [src]) or SHA-1 with the
  metadata. For a partially downloaded file, resume first, then hash the whole file.
- Appending `?cnt=0` keeps automated downloads out of the public view counter, as IA's
  own client does by default [doc]. Use it for background re-verification, not for
  user-initiated listening.
- A torrent with web seeds exists per item: `{identifier}_archive.torrent` [live].

### 3.6 On-the-fly ZIP ("compress") versus the stored ZIP

| | On-the-fly `…/compress/{id}/formats=64KBPS MP3&file=/{id}.zip` | Stored `…/download/{id}/{id}_64kb_mp3.zip` |
|---|---|---|
| Exists for | every item [doc] | older LibriVox items only [live] |
| What LibriVox links to | **this**, since May 2025 [src, live] | formerly |
| Built | per request, from all files of the listed formats (comma-separated; names are case-insensitive in LibriVox's links) [doc, live] | once, by LibriVox |
| Size known beforehand | **[unverified]** — assume no `Content-Length` | yes, in metadata |
| Resume (`Range`) | **[unverified]** — assume not supported | yes (ordinary file) |
| Published checksum | **none** | MD5 / SHA-1 / CRC-32 in metadata |
| Byte-identical between two downloads | **[unverified]** — not promised anywhere | yes |
| Entries stored vs deflated | **[unverified]** | **[unverified]** |

`…/compress/{id}` with no `formats=` zips the whole item [doc]. Other format filters
seen on item pages: `formats=128KBPS MP3`, `formats=VBR MP3`, `formats=OGG VORBIS` [live].

**A way to verify an on-the-fly ZIP without a ZIP checksum** [design suggestion]: the
ZIP central directory records a CRC-32 and size for every entry, and IA's metadata
publishes `crc32` and `size` for every file. Matching the two (and hashing entries
against `md5`/`sha1` when a stronger check is wanted) proves that each track inside the
archive is the authentic file, without unpacking and without modifying the archive.

**Decisions needed from the PM (OB-14)**

1. *What does "byte-identical to downloading from the LibriVox site" mean now that the
   site's link is an on-the-fly archive with no checksum?* Options: (a) keep the ZIP
   exactly as received and verify its entries against IA checksums as above — this
   honours the requirement literally but downloads cannot be resumed and two downloads
   may not be bit-equal; (b) download the individual MP3s (resumable, each one
   checksum-verified) and treat *those* as the canonical artefacts, offering ZIP export
   as a convenience; (c) both, preferring the stored ZIP where one exists.
2. *Is the 64 kbps MP3 the only quality we offer?* 128 kbps and M4B exist for many
   books but only through the IA metadata.

### 3.7 Cover image service

- `https://archive.org/services/img/{identifier}` — the item's thumbnail (a JPEG; the
  same picture as the item's `__ia_thumb.jpg`) [live: used in item page metadata].
- Larger renditions use an IIIF-style path, as referenced by item pages [live]:
  `https://archive.org/services/img/{identifier}/full/pct:500/0/default.jpg`.
- Best quality is the real cover file from the metadata (`format` JPEG, not the
  `_thumb` one) or LibriVox's `coverart_jpg`.

### 3.8 Feeds

`https://archive.org/services/collection-rss.php?collection=librivoxaudio` lists the
newest items (newest first, ~50) with link `https://archive.org/details/{identifier}`
and publication time [live]. Its enclosure lengths are placeholders; use it only as a
cheap "anything new?" probe.

### 3.9 Rate limits and etiquette

IA's guidance for automated clients [doc]:

- send a **descriptive User-Agent** naming the tool and version;
- space out bulk requests, honour **429** and **`Retry-After`**, back off exponentially
  on errors (its example is at most 4 parallel downloads, 1 s apart);
- cache responses, verify by checksum instead of re-downloading, and prefer one bulk
  query over many per-item calls.

No numeric limits are published for search or metadata. Budget one metadata call per
book the user opens, cached with `item_last_updated`.

---

## 4. Recommended provider abstraction (data-model sketch)

Goal: LibriVox, Internet Archive and a later provider (Wolne Lektury) fit behind one
`CatalogProvider` without the UI knowing which is which. This is a model, not code.

### 4.1 Identity

- `ProviderId` — short stable string: `librivox`, `archive`, `wolnelektury`.
- `BookRef` = `{provider, providerBookId}` — opaque string id (LibriVox ids arrive as
  strings; IA ids *are* strings; Wolne Lektury uses slugs).
- `CrossRefs` — optional known identities of the same recording elsewhere:
  `librivoxId`, `archiveIdentifier`, `gutenbergEbookId`, `wikidataQid`,
  `openLibraryEdition`. De-duplication across providers keys on these (a LibriVox book
  and its IA item must collapse into one library entry).

### 4.2 Capabilities (queried, never assumed)

| Flag | LibriVox | Internet Archive | Wolne Lektury |
|---|---|---|---|
| `searchFreeText` | no (prefix title / exact surname only) | yes | no (browse lists) [unverified] |
| `filterByLanguage` | no | yes | n/a (single language) |
| `browseByGenre` | by exact genre name | by subject | yes |
| `browseByAuthor` | exact surname | yes | yes |
| `browseNewest` | weak (id order, 10-item feed) | yes | [unverified] |
| `sortByPopularity` | no | yes | no |
| `totalCount` | no | yes | implicit (one list) |
| `incrementalSync` (changes since T) | yes (`since`) | yes (date range) | no |
| `trackDurations` | yes | yes | total only [live] |
| `readersPerTrack` | yes | sometimes (ID3 artist) | per file (artist + director) |
| `fileChecksums` | **no** | **yes** (MD5, SHA-1, CRC-32) | no [unverified] |
| `fileSizes` | no | yes | no [unverified] |
| `resumableDownload` | inherits IA | yes for files, unknown for on-the-fly ZIP | [unverified] |
| `wholeBookArchive` | yes (on-the-fly ZIP) | yes | no (per-part files; DAISY ZIP) |
| `bookReferenceLink` | sometimes (Wikipedia) | no | own page |
| `requiresAttribution` | no | per item | **yes** |

A LibriVox book is best served by a **composite**: LibriVox for description, readers,
genres and links; IA for files, checksums, covers.

### 4.3 Operations

1. `search(query, filters, page)` → `Page<BookSummary>`
   - `query`: free text and/or `title`, `author`.
   - `filters`: `language`, `genre`, `licenceClass`, `voiceKind` (human / synthetic).
   - `page`: opaque cursor in, opaque cursor out. Implementations hide offset+limit
     (LibriVox), page+rows (IA search), cursor (IA scrape) or "everything at once"
     (Wolne Lektury).
   - `Page` carries `items`, `nextCursor` (absent = end), `total` (optional).
   - An empty page is a normal result (LibriVox's 404 must be translated here).
2. `browse(kind, key, sort, page)` — `kind` ∈ genre, author, language, newest, popular.
3. `listFacets(kind)` — genres / languages / authors the provider can enumerate.
4. `bookDetail(bookRef)` → `BookDetail` (includes the track list).
5. `downloadArtefacts(bookRef)` → list of `Artefact` (may need a second network call).
6. `changesSince(timestamp, page)` — only when `incrementalSync`.

### 4.4 Records

**BookSummary** — `ref`, `title`, `titleSortKey` (provider may strip articles),
`authors[]`, `language` (normalise to BCP-47; keep the raw string), `durationSeconds?`,
`coverThumbUrl?`, `trackCount?`, `voiceKind`, `licenceClass`.

**BookDetail** = summary plus: `descriptionHtml` (untrusted HTML), `translators[]`,
`genres[]`, `subjects[]`, `year?` (free text allowed), `coverUrl?`, `tracks[]`,
`links` (`providerPage`, `textSource`, `reference`/Wikipedia, `feed`, `archivePage`),
`crossRefs`, `series?` (section 5), `licence` (`url`, `label`, `attributionText?`),
`completeness` (complete / in progress / unknown).

**Person** — `providerPersonId?`, `displayName`, `sortName?`, `lifeDatesText?` (free
text such as "fl.1909"), `role` (author, translator, reader, director), `links?`.

**Track** — `index` (0-based play order decided by the provider), `number?` (the
provider's own label, may start at 0), `title`, `durationSeconds?`, `readers[]`,
`language?`, `streamUrl` (must be directly playable and support redirects),
`alternateStreams[]?` (`{quality, mime, url}`), `fileName?` (basename, used to match
ZIP entries), `size?`, `checksums?`.

**Artefact** — `kind` (whole-book ZIP, single track, M4B, cover, torrent), `url`,
`mime`, `quality?`, `size?` (unknown allowed), `checksums?` (`md5`, `sha1`, `crc32`,
any subset), `resumable` (yes / no / unknown), `deterministic` (yes / no / unknown — is
a second download guaranteed bit-equal?), `entries?` (for archives: expected inner file
names with their own size/checksums, enabling the CRC check of 3.6).

### 4.5 Rules the interface should enforce

- All ids and counts are parsed leniently (string or number).
- Text fields that may be one value or a list are normalised to lists at the boundary.
- Providers return URLs exactly once encoded; the LibriVox ZIP URL needs its space
  encoded before it leaves the provider.
- Every provider declares a polite minimum interval and honours 429 / `Retry-After`.
- Network results are cacheable; `bookDetail` for a downloaded book must work offline
  from the cache.

---

## 5. Series and "next book" signals (OB-17, OB-18)

No catalogue offers a clean, machine-readable series field. Signals, best first:

| Signal | Where | How to read it | Reliability |
|---|---|---|---|
| **LibriVox "Group"** | Database tables linking projects to a named group [src]. Shown on the catalogue **HTML** page as a "Group:" line linking to `https://librivox.org/group/{id}`, only when the project is in exactly one group [src]. **Not in the API.** | Scrape the book page for the line; the group page lists members (loaded by an internal JSON-wrapped-HTML call, 25 per page, **ordered by title, not by reading order**) | High precision when present (curated by LibriVox admins); coverage is partial and **[unverified]** — the one page checked had none; gives membership, not order |
| **Title patterns** | `title` (LibriVox), `title` (IA) | Regex for `Vol(ume)?\.? N`, `Book N`, `Part N`, `Tome N`, `Band N`, Roman numerals, trailing ordinals; group by the title stem + same author | Medium for multi-volume works of one title (*Les Misérables Vol. 1…5*); useless for series whose books have distinct titles; false positives listed below |
| **Numbered LibriVox collections** | Titles like `Short Story Collection Vol. 053`, `Multilingual Short Works Collection 032 - Poetry & Prose` | Same regex; author is "Various" | High for "next in this numbered anthology"; these are not narrative series, so offer them as "next collection", not "next book" |
| **Wikidata** | `P179` part of the series (often with qualifier `P1545` series ordinal), `P155` follows, `P156` followed by | Resolve the book: LibriVox `url_project` (a Wikipedia URL) → Wikidata item via the article's sitelink; or search by title + author. Then read the three properties, and map the neighbour back to a catalogue entry by title + author | High precision where statements exist; coverage good for famous series, thin elsewhere; needs an extra service and a fuzzy title match on the way back. `url_project` is empty for many books. **[unverified in this session — Wikidata could not be fetched]** |
| **Open Library works** | A work groups editions, including LibriVox "Digital Audio" editions carrying the LibriVox id [live] | Use to find *other recordings of the same work* and the canonical title | Good for de-duplicating versions; has no dependable series ordering [unverified] |
| **Internet Archive metadata** | `volume` field exists in search [live form], `subject` | Rarely filled for audio | Low |
| **Gutenberg source id** | `url_text_source` | Multi-volume Gutenberg texts often have consecutive ebook numbers | Low; hint only |

False positives to exclude in the title heuristic:

- `(version 2)`, `(Version 3)`, `(dramatic reading)` — a different recording of the
  **same** book, never a sequel [live example: Hamlet "(version 4)"].
- `Part`/`Book` inside a real title (*Book of Joel*, *Bible (ASV) 29: Joel* — where the
  number is the canonical book order of a larger work, which *is* a usable sequence).
- Stored ZIP parts such as `…_chapters1-39_64kb_mp3.zip` — pieces of one book.

Recommended approach: compute a **series candidate** locally from title pattern +
same author + same language; raise confidence when a LibriVox Group or Wikidata
statement agrees; store the evidence source with the link so the UI can say why it
believes two books are consecutive. Auto-download of a "next book" (OB-18) should
require a high-confidence source (Group with numbered titles, numbered volume pattern,
or Wikidata `P156`), never the title heuristic alone.

**Author links for OB-20** follow the same route: Wikidata property `P1899` ("LibriVox
author ID", value = the numeric author id from the API) identifies the author's item;
its sitelinks give Wikipedia per language, and its statements give official website
and social-profile identifiers where they exist (rare for long-dead authors). Property
numbers other than P1899 and the query mechanics are **[unverified in this session]**.

---

## 6. Sources

LibriVox

- API help page: https://librivox.org/api/info
- API limit announcement (2026-09-16): https://librivox.org/2026/09/16/librivox-api-update/
- Live API calls inspected: https://librivox.org/api/feed/audiobooks/?id=52&format=json ·
  https://librivox.org/api/feed/audiobooks/?extended=1&fields=&format=json&limit=10 ·
  https://librivox.org/api/feed/audiobooks/title/^best?limit=3
- Catalogue source code (API controller and library, routes, upload code, migrations,
  tests, RSS template): https://github.com/LibriVox/librivox-catalog
- Catalogue and author pages inspected: https://librivox.org/hamlet-version-4-by-william-shakespeare/ ·
  https://librivox.org/author/15450
- API discussion thread (several pages): https://forum.librivox.org/viewtopic.php?t=44129
- 2011 OPDS announcement: https://librivox.org/2011/04/28/librivox-api-opds/
- Old wiki stub: https://wiki.librivox.org/index.php/LibriVoxAPI
- Background figures: https://en.wikipedia.org/wiki/LibriVox
- Third-party capture of API output (pre-May-2025 values): https://huggingface.co/datasets/mrfakename/librivox-catalog-full

Internet Archive

- Metadata API: https://archive.org/developers/md-read.html · https://archive.org/developers/md-record.html
- Search and scrape: https://archive.org/help/aboutsearch.htm · https://archive.org/advancedsearch.php
- Live scrape call inspected: https://archive.org/services/search/v1/scrape?fields=title&q=collection%3Anasa
- Automated-access guidance: https://archive.org/developers/bots.html
- Command-line client documentation: https://archive.org/developers/internetarchive/cli.html
- Official Python client (download, resume, checksum logic; captured sample responses): https://github.com/jjjake/internetarchive
- Format-filtered ZIP feature (2012): https://blog.archive.org/2012/10/30/getting-only-certain-formats-in-zip-files-from-items-new-feature/
- Item pages inspected: https://archive.org/details/count_monte_cristo_0711_librivox ·
  https://archive.org/details/whisperindark_2304_librivox · https://archive.org/download/joel_asv_ss_librivox
- Collection feed: https://archive.org/services/collection-rss.php?collection=librivoxaudio

Other providers

- Wolne Lektury: https://wolnelektury.pl/api/ · https://wolnelektury.pl/api/audiobooks/ ·
  https://wolnelektury.pl/api/books/abuzei-i-tair/ · https://wolnelektury.pl/info/zasady-wykorzystania/
- Project Gutenberg audio category: https://www.gutenberg.org/ebooks/results/?author=&title=&subject=&locc=&lang=en&category=1&filetype=&submit_search=Search&pageno=2 ·
  https://dev.gutenberg.org/browse/categories/2
- Gutenberg Open Audiobook Collection: https://marhamilresearch4.blob.core.windows.net/gutenberg-public/Website/index.html ·
  https://www.csail.mit.edu/news/ai-generates-thousands-free-audiobooks ·
  https://archive.org/details/synapseml_gutenberg_the_time_machine_by_h_g_wells
- Legamus: https://legamus.eu/blog/ · https://legamus.eu/blog/about
- Loyal Books: https://www.loyalbooks.com/
- Lit2Go licence: https://etc.usf.edu/lit2go/welcome/license/
- Open Culture: https://www.openculture.com/freeaudiobooks
- Storynory: https://www.storynory.com/licencing/
- litteratureaudio.com help: https://www.litteratureaudio.com/aide
- audiocite.net: https://www.audiocite.net/
- vorleser.net FAQ: https://www.vorleser.net/faq
- Mind Webs item: https://archive.org/details/MindWebs_201410
- Old-time radio rights discussion: https://www.otrr.org/OTRRLibrary/copyright.html
- Scribl / Podiobooks: https://scribl.com/info/podiobooks
- Standard Ebooks: https://standardebooks.org/
- Open Library LibriVox edition: https://openlibrary.org/works/OL102749W/Moby_Dick?edition=ia%3Amoby_dick_librivox
- Wikidata property P1899 (title seen in search results only): https://www.wikidata.org/wiki/Property:P1899

Requests that could not be made from the research sandbox (facts depending on them are
tagged [src] or [unverified] above)

- LibriVox: any `audiobooks` call with `coverart=1`; a single-id call with
  `extended=1`; `audiotracks`; `authors`; `latest_releases`; a no-match call (404
  body); an over-limit call (400 body); a `genre=` call.
- Internet Archive: `https://archive.org/metadata/{identifier}` for any LibriVox item;
  an item's `_files.xml`; any `advancedsearch.php` JSON call; any `/compress/` or
  `/download/` request (so ZIP internals, `Range` and redirect behaviour were not
  observed directly).
- Wikidata pages; one litteratureaudio.com licence page (robots exclusion).
