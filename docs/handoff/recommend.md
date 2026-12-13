# Handoff: `modules/recommend` (OB-17, OB-18, OB-19)

Pure logic on values; depends on `dogear::core` only. No I/O, settings, clock or threads; same input → same output, including order.

## The model in plain language
- **Signals per book** (`TasteProfileBuilder`): started in earnest 0.2 + 0.6 × how far · finished 1.0 · each re-listen +0.5 (max 3) · abandoned early −0.5 (≤ 15 % and idle 30 days) · sampled < 2 min = nothing. Influence halves every 180 days but keeps ≥ 20 %.
- **Affinity** per value of author, narrator, series, genre, topic, language, era (half-century or era tag), length (short < 3 h < medium < 10 h < long < 20 h < epic) = recency-weighted mean reaction, shrunk towards 0 by 2 pseudo-books. One book is a hint and several a pattern; 30 Dickens books do not drown 2 Austens. A book with n genres gives each 1/√n.
- **Scoring** (`ContentBasedRecommender`): weights author 1.0, genre 0.7, series 0.6, narrator 0.5, topic 0.5, era 0.2, length 0.15. Author predicts best; narration matters in audio; era and length are weak hints. Liked values combine as 1−∏(1−w), disliked ones subtract; plus 5 % catalogue popularity.
- **Rules for every strategy** (`RankingConfig`, private `RankingPipeline`): dismissed, started or finished books are excluded, matched by key or alias. A local copy hides its catalogue twin; another recording of a heard work scores ×0.1. Language is near-absolute: only languages with positive affinity (fallback: device languages), and an unknown language is fine. Series: an unstarted series offers book ≤ 1 only; a started one offers its next book **pinned first** (LR-SER-4) and hides later books; gaps stay allowed. MMR diversity is 0.3. Ties break by key.
- **Cold start** (empty profile): 0.5 popularity percentile + 0.3 starter pick + 0.2 already downloaded, in device languages, `personalised = false`.

## API (all in `dogear::recommend`)
```cpp
RecommendationContext ctx;                       // app assembles it
ctx.history = records;                           // makeListeningRecord(book, progress, listenedMs, now)
ctx.profile = buildTasteProfile(ctx.history, now);
ctx.candidates = unstartedLocal + catalogue;     // candidateFromBook(book) / mapped CatalogBook
ctx.dismissedKeys = notInterested;  ctx.preferredLanguages = deviceLanguages;  ctx.limit = 10;
ContentBasedRecommender content;
auto forYou = content.recommend(ctx);            // Recommendation{key, score, reasons, personalised, pinned}
for (auto &seed : ContentBasedRecommender::shelfSeeds(ctx.history, 2))
    shelves << content.becauseYouListenedTo(seed, ctx);
auto similar = content.moreLikeThis(book.features, book.key, ctx);
auto nav = SeriesNavigator(cfg).navigate(seriesBook(current), known, {sleepTimerOn, perSeriesAutoplay});
// nav[0]: nextKey, previousKey, position/highestNumber ("Book 3 of 7"), endOfBookAction + reason
auto plan = planAutoDownloads(settings, state);  // plan.toStart, plan.decisions (for and against)
auto queries = suggestCatalogQueries(ctx.profile, deviceLanguages);   // search intents for catalogue
```
Reasons are structured (`ReasonKind`, value, count, relatedKey, strength); the UI writes the sentence ("Because you finished 3 books by Jane Austen").

## How the app should feed and cache it
- Build records from `Progress` + `ListeningEvent`s on a worker thread. Rebuild the profile after a book finishes or on start, and cache `TasteProfile::toJson()` (versioned; `fromJson` returns `Unsupported` for other versions).
- Gather candidates from unstarted local books and the results of `suggestCatalogQueries`, run through `catalog`. Map `CatalogBook.language` ("English") to BCP 47 ("en"); this module does not.
- Persist dismissed keys and declined automatic downloads; pass them in every time. Results are cheap to recompute, so cache only the lists on screen.
- `SeriesNavigator` follows ADR-021: it offers the next book, autoplay defaults off and never runs under a sleep timer, and an estimated order is never autoplayed. The app decides and acts.
- `planAutoDownloads` follows ADR-018: off by default, unmetered only (unknown counts as metered), 2 books / 1 GB, keeps 500 MB free, never fetches unknown sizes or declined keys, and the plan is idempotent once executed. The app enqueues `toStart`.

## How to add an AI-based recommender
1. **Write a `Scorer`** (`score(candidates, context)` → relevance + reasons, using `ReasonKind::Model` when nothing structured fits). Wrap it with `ScorerRecommender` and the rules come free. Blend it with `CompositeRecommender::add(…, weight)`. To re-rank, write a `Recommender` that wraps another. No existing class changes; `tests/tst_composite.cpp` has a working example (`EmbeddingScorer`).
2. **Data it receives:** the context (history records, the profile, candidates' metadata). There are no file paths, device ids or account data.
3. **Privacy (ADR-018):** off until the listener opts in, in plain words. Prefer on-device models. If a service is used, send only `TasteProfile::toJson()` (aggregated affinities), or a minimal per-book feature list if needed, never raw listening times. Say what leaves the device.
4. **Async:** the interface stays synchronous and pure. The app's worker fetches embeddings or service answers first, passes them to the scorer's constructor, runs `recommend()` off the GUI thread, and falls back to `ContentBasedRecommender` on timeout or offline.
5. **Evaluation:** `evaluateHoldOut(recommender, history, catalogue, {heldOut, k})` gives hit-rate@k and MRR@k. A new strategy ships only if it beats the content baseline on the same histories.

## Performance
Ranking 20,000 candidates takes 0.8 s in a Debug build and 4.2 s under ASan/UBSan; the 300-record profile builds in 4 ms (`tst_recommend_scale`, label `slow`, 15 s bound). Not profiled; feature normalisation per candidate is the likely cost.

## Not done yet / known limitations
- No curated starter list exists; `Candidate::starterPick` must come from somewhere (catalog or app). Popularity is compared within one provider only.
- "Not interested" works per book only, not per author or series. The blend in `CompositeRecommender` is not re-diversified.
- Series are matched by normalised name, so two different series with the same name merge. Textual positions ("Prequel") stay unplaced. Kids mode (LR-SER-5) is only "stop after N books".
- The abandonment thresholds and all weights are reasoned defaults, not tuned; evaluation has run on synthetic data only.
- No release-build timing; no caching of `FeatureSet` across calls.

## Requests
- **core:** none required.
- **app:** map catalogue language names to BCP 47; supply download sizes (unknown sizes are never auto-downloaded); persist dismissed and declined keys; add settings-schema entries for `AutoDownloadSettings`, `SeriesNavigatorConfig` and per-series autoplay.
