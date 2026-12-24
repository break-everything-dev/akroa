# Handoff: `modules/catalog` (`akroa::catalog`)

Depends on `core` + Qt Network. Logging category `akroa.catalog`. All tests are offline
(`FakeHttpClient`, plus one localhost `QTcpServer` test of the real client).

## API in four snippets
```cpp
NetworkHttpClient http;                       // or FakeHttpClient in tests; all traffic goes through HttpClient
LibriVoxProvider librivox(http);              // implements CatalogProvider
CatalogQuery q; q.kind = CatalogQuery::Kind::Title; q.text = u"best"_s;   // "^best" prefix search
librivox.search(q, this, [](const Result<CatalogPage> &p) { /* p->books, p->hasMore, p->nextCursor */ });
librivox.bookDetail(u"52"_s, this, [](const Result<CatalogBook> &b) {
    // b->sections[i].streamUrl -> play as BookSourceKind::Stream (OB-22), durationMs, readers
    // b->links (Wikipedia from url_project, LibriVox page, IA item, text source), b->externalIds
});
```
```cpp
DownloadManager downloads(http, clock, {.directory = QUrl::fromLocalFile(appDataDownloads),
                                        .budgetBytes = budget, .allowedNow = policy});
downloads.restore();                          // resume the queue an earlier (killed) instance left
librivox.downloadArtefacts(book, this, [&](const Result<QList<CatalogArtefact>> &a) {
    // a->first(): stored <id>_64kb_mp3.zip (size + md5, resumable) when IA lists it, else the on-the-fly ZIP
    Result<QString> id = downloads.enqueue({u"librivox"_s, book.id, a->first(), book});
});
// signals: stateChanged, progress(received,total,bytesPerSecond), finished(id, fileUrl), failed(id, Error)
Result<QJsonObject> m = DownloadManager::readManifest(fileUrl);  // <file>.akroa.json: provider, bookId,
                                              // sourceUrl, sizeBytes, md5, catalogueMd5, verified, finishedAt, book{…}
Exporter::exportToFile(fileUrl, userPickedUrl);   // or exportToDevice(fileUrl, safDevice); blocking: worker thread
```
```cpp
LinkResolver links(http, {.thirdPartyLookupsAllowed = userAgreed, .languages = {uiLanguage}});
links.linksForLibriVoxAuthor(author.id, this, cb);   // P1899 -> exactly one QID -> Wikipedia (UI lang, en fallback),
links.linksForGutenbergEbook(id, this, cb);          // Wikidata, website, LibriVox, Open Library, Goodreads, X, ...
links.linksForEntity(u"Q9711"_s, this, cb);          // Off -> PermissionDenied at once, no request (ADR-018)
```

## Async / threading model
- Everything is thread-confined to its creating thread (normally the GUI thread); nothing blocks except `Exporter`.
- Provider/resolver calls return a `RequestId` at once; the callback runs **exactly once, later**, queued to the
  `context` object's thread, and is dropped if `context` died. `cancel(id)` -> callback gets `ErrorCode::Cancelled`.
- LibriVox requests are spaced (default 1 s, `LibriVoxConfig::minRequestIntervalMs`); 429 + `Retry-After` blocks the queue.
- `DownloadManager` streams to `<name>.part` (QNAM async, small writes), MD5 runs on a private worker thread,
  then atomic rename + manifest. Queue persisted in `<dir>/.akroa-queue.json` after every state change.

## What the app must provide
- `DownloadConfig::directory`: app-private persistent storage (ADR-017), local path, also a library root (ADR-011).
  Nothing is written outside it (names are sanitised; `../` cannot escape).
- `budgetBytes` (counts finished + partial + still-expected bytes; unknown sizes use LibriVox's 8000 B/s estimate).
- `allowedNow` metered/Wi-Fi policy; call `reschedule()` when it changes (stops running ones, keeps partials).
- `LinkResolverConfig::thirdPartyLookupsAllowed` from the one-time consent; `languages` = UI language(s).
- `HttpClientConfig::userAgent` if the default `Akroa/<appVersion> (open-source audiobook reader)` is not wanted
  (adding the project URL is polite once it exists). `Clock` for manifest timestamps.
- Map `ErrorCode` to translated UI text; module error messages are English log text.

## Behaviour worth knowing
- LibriVox cannot search by language or free text: `capabilities()` says so and such queries fail `Unsupported`.
- Unfinished projects are filtered; paging uses the raw count (a short page = end; 404 + error body = empty page).
- On-the-fly ZIPs have no size/checksum; the manifest then records our own MD5 with `verified: false`.
- Server ignores Range (200) -> restart from zero; wrong 206 range or 416 -> one clean restart; size differing from
  the catalogue or MD5 mismatch -> our `.part` deleted, `Failed/Corrupt`. `retry()` re-queues.

- Addresses inside a server's answer (`listen_url`, covers, ZIP) are kept only when they pass `servedUrl()`: https
  (http is upgraded) on `librivox.org`, `archive.org` or `wikidata.org` (ADR-030). Outbound links are not filtered:
  they open in the browser, never in the app.
- `GuardedHttpClient` / `GuardedNetworkAccessManager` ask one `NetworkPolicy` before every request and redirect.

## Not done yet
- No local catalogue mirror / `since` sync, no IA `advancedsearch` provider (so no free-text/language search;
  `ia_advancedsearch.json` fixture unused), no HTTP response cache.
- Split stored ZIPs (`…_chapters1-39_64kb_mp3.zip`), per-track / 128 kbps / M4B artefacts: not offered.
- On-the-fly ZIP entries are not CRC-checked against IA `crc32` (research §3.6 idea); PM decision on OB-14
  "byte-identical" for that case is still open (implemented: prefer stored ZIP, else on-the-fly).
- No API to delete a finished download (only `catalog` may write there; the app will need `remove(fileUrl)`).
- No automatic download retry/back-off; LibriVox titles keep the API's dropped leading article.
- Wikidata URL templates are research-[U]; not yet checked against P1630. No author link scraping from LibriVox HTML.
- `CatalogBook` -> core `Book`/`Track` (Stream source) mapping is left to `app`.
- Gotcha for everyone: Qt 6.4 moc silently ignores a file with a multi-line raw string containing `//`
  (tests here use adjacent single-line `R"(...)"` literals).

## `core` change requests
1. `ErrorCode::QuotaExceeded` — budget refusals currently use `PermissionDenied` (also used for "opt-in off").
2. Optional `LinkKind` values for Bluesky/Threads/TikTok if those Wikidata properties get verified.
