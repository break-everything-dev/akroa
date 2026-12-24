// SPDX-License-Identifier: MIT
#include "ScanJob.h"

#include "ScanState.h"

#include <akroa/containers/ArchiveReader.h>
#include <akroa/core/Text.h>
#include <akroa/library/CoverStore.h>
#include <akroa/library/Logging.h>
#include <akroa/metadata/MetadataMerger.h>

#include <QElapsedTimer>
#include <QThread>

#include <algorithm>
#include <memory>
#include <vector>

using namespace Qt::StringLiterals;

namespace akroa::library::detail {

namespace {

constexpr int ExactMatchLimit = 64;   ///< Identical copies looked at.
constexpr int PartialMatchLimit = 10; ///< Overlapping books looked at.

double overlapScore(int matching, qsizetype bookTracks, qsizetype candidateTracks)
{
    const qsizetype larger = std::max(bookTracks, candidateTracks);
    return larger > 0 ? double(matching) / double(larger) : 0.0;
}

QString trackPath(const Candidate &c, const CandidateFile &file)
{
    switch (c.kind) {
    case BookSourceKind::Archive:
        return file.path;
    case BookSourceKind::SingleFile:
        return file.name();
    case BookSourceKind::Folder:
    case BookSourceKind::Stream:
        break;
    }
    return c.relativeToBook(file.path);
}

Track locatedTrack(const Candidate &c, const CandidateFile &file, const QString &fingerprint)
{
    Track t;
    t.relativePath = trackPath(c, file);
    t.url = c.kind == BookSourceKind::Archive ? QUrl() : file.url;
    t.sizeBytes = file.sizeBytes;
    t.fingerprint = fingerprint;
    return t;
}

QString fallbackTitle(const Candidate &c)
{
    QString name = c.containerName;
    if (c.kind == BookSourceKind::SingleFile || name.contains(QLatin1Char('.'))) {
        name = name.section(QLatin1Char('.'), 0, -2);
        if (name.endsWith(u".tar"_s, Qt::CaseInsensitive))
            name.chop(4);
    }
    return name.isEmpty() ? c.containerName : name;
}

bool isLocked(const QList<FieldProvenance> &provenance, QLatin1StringView field)
{
    return std::any_of(provenance.cbegin(), provenance.cend(),
                       [field](const FieldProvenance &p) { return p.locked && p.field == field; });
}

void replaceRole(Book &book, const Book &current, ContributorRole role)
{
    book.contributors.removeIf([role](const Contributor &c) { return c.role == role; });
    for (const Contributor &c : current.contributors) {
        if (c.role == role)
            book.contributors.append(c);
    }
}

void replaceTags(Book &book, const Book &current, TagKind kind)
{
    book.tags.removeIf([kind](const Tag &t) { return t.kind == kind; });
    for (const Tag &t : current.tags) {
        if (t.kind == kind)
            book.tags.append(t);
    }
}

/// Defence in depth for OB-16: whatever the merger returns, a field the user
/// locked keeps its stored value.
void restoreLocked(Book &book, const Book &current, const QList<FieldProvenance> &provenance)
{
    for (const FieldProvenance &p : provenance) {
        if (!p.locked)
            continue;
        const QString &f = p.field;
        if (f == field::Title)
            book.title = current.title;
        else if (f == field::Subtitle)
            book.subtitle = current.subtitle;
        else if (f == field::Description)
            book.description = current.description;
        else if (f == field::Language)
            book.language = current.language;
        else if (f == field::Publisher)
            book.publisher = current.publisher;
        else if (f == field::Year)
            book.year = current.year;
        else if (f == field::Authors)
            replaceRole(book, current, ContributorRole::Author);
        else if (f == field::Narrators)
            replaceRole(book, current, ContributorRole::Narrator);
        else if (f == field::Translators)
            replaceRole(book, current, ContributorRole::Translator);
        else if (f == field::Series)
            book.series = current.series;
        else if (f == field::Genres)
            replaceTags(book, current, TagKind::Genre);
        else if (f == field::Topics)
            replaceTags(book, current, TagKind::Topic);
        else if (f == field::AgeGroup)
            replaceTags(book, current, TagKind::AgeGroup);
        else if (f == field::ExternalIds)
            book.externalIds = current.externalIds;
        else if (f == field::Links)
            book.links = current.links;
        else if (f == field::Cover)
            book.cover = current.cover;
    }
}

} // namespace

struct ScanJob::Decision {
    enum class Action { Update, Relocate, Revive, New };
    Action action = Action::New;
    Book target;              ///< The stored record; invalid id for New.
    bool sameContent = false; ///< Exact fingerprint: the location changes, nothing else.
    bool wasMissing = false;
    bool duplicate = false; ///< New record identical to a book that is still elsewhere.
};

ScanJob::ScanJob(const FileAccess &files, storage::Database &database, const CoverStore &covers,
                 LibraryConfig config, const Clock &clock, const std::atomic_bool &cancel,
                 ProgressFn progress, ChangedFn changed)
    : m_files(files)
    , m_covers(covers)
    , m_config(std::move(config))
    , m_clock(clock)
    , m_cancel(cancel)
    , m_progressFn(std::move(progress))
    , m_changedFn(std::move(changed))
    , m_fingerprinter(m_config.fingerprintSampleBytes)
    , m_books(database)
    , m_appState(database)
    , m_roots(database)
    , m_provenance(database)
{
}

ScanSummary ScanJob::run(const ScanRequest &request)
{
    QElapsedTimer timer;
    timer.start();
    m_force = request.force;
    auto roots = m_roots.list();
    if (!roots) {
        addFailure(ScanFailure{{}, {}, roots.error().code, roots.error().message});
        return m_summary;
    }
    m_allRoots = roots.value();
    buildIndex();

    QList<LibraryRoot> targets;
    for (const LibraryRoot &root : std::as_const(m_allRoots)) {
        if (root.enabled && (request.roots.isEmpty() || request.roots.contains(root.id)))
            targets.append(root);
    }
    for (qsizetype i = 0; i < targets.size() && !m_cancel.load(); ++i) {
        {
            QMutexLocker lock(&m_mutex);
            m_progress = ScanProgress{int(i), int(targets.size()), 0, 0, targets.at(i).displayName};
        }
        if (m_progressFn)
            m_progressFn(m_progress);
        scanRoot(targets.at(i));
    }
    if (!m_cancel.load()) {
        markMissing();
        for (const LibraryRoot &root : std::as_const(m_scannedRoots)) {
            if (auto r = m_roots.setLastScanAt(root.id, m_clock.nowUtc()); !r)
                qCWarning(lcLibrary) << "cannot record scan time:" << r.error();
        }
    }
    m_summary.cancelled = m_cancel.load();
    m_summary.durationMs = timer.elapsed();
    qCInfo(lcLibrary) << "scan done:" << m_summary.newBooks << "new," << m_summary.updated
                      << "updated," << m_summary.relocated << "relocated," << m_summary.revived
                      << "revived," << m_summary.missing << "missing," << m_summary.unchanged
                      << "unchanged," << m_summary.failed << "failed in" << m_summary.durationMs
                      << "ms";
    return m_summary;
}

void ScanJob::buildIndex()
{
    for (const LibraryRoot &root : std::as_const(m_allRoots)) {
        auto books = m_books.listByLibraryRoot(root.id);
        if (!books)
            continue;
        for (const Book &book : std::as_const(books.value())) {
            if (book.sourceKind == BookSourceKind::Archive)
                m_byArchive.insert(locationKeyFor(book.rootUrl), book);
            else
                m_byKey.insert(locationKeyFor(book.rootUrl), book);
        }
    }
}

void ScanJob::scanRoot(const LibraryRoot &root)
{
    const auto status = m_files.stat(root.url);
    if (!status || !status->isDirectory) {
        if (auto r = m_roots.setReachable(root.id, false, m_clock.nowUtc()); !r)
            qCWarning(lcLibrary) << "cannot mark root offline:" << r.error();
        m_offlineRoots.insert(root.id);
        m_summary.offlineRoots.append(root.id);
        qCInfo(lcLibrary) << "library root" << root.id << "is offline";
        return;
    }
    if (auto r = m_roots.setReachable(root.id, true, m_clock.nowUtc()); !r)
        qCWarning(lcLibrary) << "cannot mark root reachable:" << r.error();

    QList<QUrl> nested;
    for (const LibraryRoot &other : std::as_const(m_allRoots)) {
        if (other.id != root.id && isUnder(other.url, root.url) && !isUnder(root.url, other.url))
            nested.append(other.url);
    }
    WalkOptions options;
    options.excluded = nested;
    if (!root.managedDownloads) {
        options.excludedNames = m_config.excludedFolderNames;
        options.openArchives = m_config.openArchives;
    }
    const WalkResult walk = walkRoot(m_files, root.url, options, m_cancel);
    for (const ScanFailure &failure : walk.failures)
        addFailure(failure);
    m_notMissingBelow.insert(root.id, walk.failedDirectories + walk.skipped + nested);
    if (m_cancel.load())
        return;

    QList<Item> items;
    for (const Candidate &candidate : walk.folderBooks)
        items.append(Item{candidate, std::nullopt});
    for (const ArchiveItem &archive : walk.archives)
        items.append(Item{std::nullopt, archive});
    {
        QMutexLocker lock(&m_mutex);
        m_progress.itemsTotal = int(items.size());
        m_rootChanged = false;
    }
    processItems(root, items);
    m_scannedRoots.append(root);
    m_summary.scannedRoots.append(root.id);
    if (m_rootChanged && m_changedFn)
        m_changedFn();
}

void ScanJob::processItems(const LibraryRoot &root, const QList<Item> &items)
{
    std::atomic<qsizetype> next{0};
    const auto work = [&] {
        for (;;) {
            const qsizetype i = next.fetch_add(1);
            if (i >= items.size() || m_cancel.load())
                return;
            const Item &item = items.at(i);
            if (item.candidate) {
                const auto found = m_byKey.constFind(item.candidate->locationKey);
                const std::optional<Book> atPlace =
                    found == m_byKey.cend() ? std::nullopt : std::optional<Book>(*found);
                processCandidate(root, *item.candidate, BookSource(m_files), atPlace);
            } else {
                processArchive(root, *item.archive);
            }
            reportItemDone();
        }
    };
    std::vector<std::unique_ptr<QThread>> helpers;
    const int threads =
        std::clamp(m_config.concurrency, 1, int(std::max<qsizetype>(1, items.size())));
    for (int i = 1; i < threads; ++i) {
        helpers.emplace_back(QThread::create(work));
        helpers.back()->start();
    }
    work();
    for (const auto &helper : helpers)
        helper->wait();
}

void ScanJob::processArchive(const LibraryRoot &root, const ArchiveItem &item)
{
    const QList<Book> stored = m_byArchive.values(locationKeyFor(item.entry.url));
    const QString signature = archiveSignature(item);
    const bool unchanged = std::all_of(stored.cbegin(), stored.cend(), [&](const Book &b) {
        return storedSignature(b.id) == signature;
    });
    if (!m_force && !stored.isEmpty() && unchanged) {
        for (const Book &book : stored)
            markUnchanged(book);
        return;
    }

    auto device = m_files.openRead(item.entry.url);
    Result<containers::ArchiveReader> reader = device
        ? containers::ArchiveReader::open(std::move(device).value(), m_config.archives,
                                          item.entry.name)
        : Result<containers::ArchiveReader>(device.error());
    if (!reader) {
        addFailure(ScanFailure{item.entry.url, {}, reader.error().code, reader.error().message});
        for (const Book &book : stored)
            claim(book.id); // Unreadable is not missing: keep what we know.
        return;
    }
    const auto archive =
        std::make_shared<const containers::ArchiveReader>(std::move(reader).value());
    const BookSource source(m_files, archive);

    QHash<QString, Book> storedByKey;
    for (const Book &book : stored) {
        if (auto tracks = m_books.tracks(book.id))
            storedByKey.insert(locationKeyFor(book, tracks.value()), book);
    }
    for (const Candidate &candidate : archiveCandidates(item, *archive)) {
        if (m_cancel.load())
            return;
        const auto found = storedByKey.constFind(candidate.locationKey);
        processCandidate(root, candidate, source,
                         found == storedByKey.cend() ? std::nullopt : std::optional<Book>(*found));
    }
}

void ScanJob::processCandidate(const LibraryRoot &root, const Candidate &c,
                               const BookSource &source, const std::optional<Book> &atPlace)
{
    if (atPlace && !m_force && storedSignature(atPlace->id) == c.signature) {
        markUnchanged(*atPlace);
        return;
    }
    QStringList fingerprints;
    for (const CandidateFile &file : c.audio) {
        if (m_cancel.load())
            return;
        auto device = source.open(file);
        const Result<QString> fp = device ? m_fingerprinter.track(*device.value(), file.sizeBytes)
                                          : Result<QString>(device.error());
        if (!fp) {
            addFailure(ScanFailure{c.kind == BookSourceKind::Archive ? c.rootUrl : file.url,
                                   c.kind == BookSourceKind::Archive ? file.path : QString(),
                                   fp.error().code,
                                   u"cannot fingerprint: "_s + fp.error().message});
            if (atPlace)
                claim(atPlace->id);
            return;
        }
        fingerprints.append(fp.value());
    }
    {
        QMutexLocker lock(&m_mutex);
        m_summary.fingerprintedFiles += int(fingerprints.size());
    }
    const QString bookFingerprint = Fingerprinter::book(fingerprints);

    Decision decision;
    {
        QMutexLocker lock(&m_mutex);
        decision = decideLocked(c, atPlace, bookFingerprint, fingerprints);
    }
    if (decision.sameContent && relocateExact(root, c, decision, fingerprints))
        return;
    saveAnalysed(root, c, source, decision, bookFingerprint, fingerprints);
}

ScanJob::Decision ScanJob::decideLocked(const Candidate &c, const std::optional<Book> &atPlace,
                                        const QString &bookFingerprint,
                                        const QStringList &fingerprints)
{
    Decision d;
    const auto take = [&](Decision::Action action, const Book &book, bool sameContent) {
        d.action = action;
        d.target = book;
        d.sameContent = sameContent;
        d.wasMissing = book.availability == Availability::Missing;
        m_seen.insert(book.id);
        return d;
    };

    // 1. Something is stored at this very place: refresh it, unless it is a
    //    different book now (no shared tracks and different file names).
    if (atPlace && !m_seen.contains(atPlace->id)) {
        bool same = atPlace->fingerprint == bookFingerprint;
        if (!same) {
            if (auto tracks = m_books.tracks(atPlace->id)) {
                QSet<QString> stored;
                QStringList storedPaths;
                for (const Track &t : std::as_const(tracks.value())) {
                    stored.insert(t.fingerprint);
                    storedPaths.append(t.relativePath);
                }
                int shared = 0;
                QStringList paths;
                for (qsizetype i = 0; i < c.audio.size(); ++i) {
                    shared += stored.contains(fingerprints.at(i)) ? 1 : 0;
                    paths.append(trackPath(c, c.audio.at(i)));
                }
                std::sort(storedPaths.begin(), storedPaths.end());
                std::sort(paths.begin(), paths.end());
                same = paths == storedPaths
                    || overlapScore(shared, tracks->size(), fingerprints.size())
                        >= m_config.partialMatchThreshold;
            }
        }
        if (same)
            return take(Decision::Action::Update, *atPlace, false);
    }

    // 2. Identical content elsewhere: revive a missing record, or relocate a
    //    record whose place is gone. Otherwise this is a separate copy.
    QList<Book> exact = exactMatches(bookFingerprint, fingerprints);
    std::sort(exact.begin(), exact.end(), [&c](const Book &a, const Book &b) {
        const bool aSame = a.sourceKind == c.kind;
        const bool bSame = b.sourceKind == c.kind;
        return aSame != bSame ? aSame : a.id < b.id;
    });
    for (const Book &book : std::as_const(exact)) {
        if (!m_seen.contains(book.id) && book.availability == Availability::Missing)
            return take(Decision::Action::Revive, book, true);
    }
    for (const Book &book : std::as_const(exact)) {
        if (!m_seen.contains(book.id) && locationGone(book))
            return take(Decision::Action::Relocate, book, true);
    }
    d.duplicate = !exact.isEmpty() || m_newFingerprints.contains(bookFingerprint);

    // 3. Partial overlap (files added, removed or re-tagged) with a record
    //    that is missing or whose place is gone.
    if (!d.duplicate) {
        auto overlaps = m_books.candidatesByTrackFingerprints(fingerprints, PartialMatchLimit);
        for (const storage::TrackOverlap &o : overlaps.valueOr({})) {
            if (m_seen.contains(o.bookId)
                || overlapScore(o.matchingTracks, o.bookTracks, fingerprints.size())
                    < m_config.partialMatchThreshold)
                continue;
            auto book = m_books.find(o.bookId);
            if (!book)
                continue;
            if (book->availability == Availability::Missing)
                return take(Decision::Action::Revive, book.value(), false);
            if (locationGone(book.value()))
                return take(Decision::Action::Relocate, book.value(), false);
        }
    }
    m_newFingerprints.insert(bookFingerprint);
    d.action = Decision::Action::New;
    return d;
}

QList<Book> ScanJob::exactMatches(const QString &bookFingerprint,
                                  const QStringList &fingerprints) const
{
    QList<Book> result;
    const QSet<QString> distinct(fingerprints.cbegin(), fingerprints.cend());
    auto overlaps = m_books.candidatesByTrackFingerprints(fingerprints, ExactMatchLimit);
    for (const storage::TrackOverlap &o : overlaps.valueOr({})) {
        if (o.matchingTracks < distinct.size())
            continue;
        if (auto book = m_books.find(o.bookId); book && book->fingerprint == bookFingerprint)
            result.append(book.value());
    }
    return result;
}

bool ScanJob::locationGone(const Book &book) const
{
    if (book.libraryRootId.isValid()) {
        if (m_offlineRoots.contains(book.libraryRootId))
            return false;
        const auto root =
            std::find_if(m_allRoots.cbegin(), m_allRoots.cend(),
                         [&](const LibraryRoot &r) { return r.id == book.libraryRootId; });
        if (root != m_allRoots.cend() && !m_files.stat(root->url))
            return false; // Offline storage is not deletion (ADR-019).
    }
    const auto status = m_files.stat(book.rootUrl);
    return !status && status.error().code == ErrorCode::NotFound;
}

bool ScanJob::relocateExact(const LibraryRoot &root, const Candidate &c, const Decision &d,
                            const QStringList &fingerprints)
{
    auto stored = m_books.tracks(d.target.id);
    if (!stored)
        return false;
    QMultiHash<QString, qsizetype> byFingerprint;
    for (qsizetype i = 0; i < c.audio.size(); ++i)
        byFingerprint.insert(fingerprints.at(i), i);
    QList<Track> tracks;
    for (const Track &old : std::as_const(stored.value())) {
        const auto found = byFingerprint.find(old.fingerprint);
        if (found == byFingerprint.end())
            return false;
        Track t = locatedTrack(c, c.audio.at(found.value()), old.fingerprint);
        t.bookId = d.target.id;
        t.title = old.title;
        t.durationMs = old.durationMs;
        tracks.append(t);
        byFingerprint.erase(found);
    }
    if (!byFingerprint.isEmpty())
        return false;
    const storage::BookLocation location{c.kind, c.rootUrl, root.id, tracks};
    if (auto moved = m_books.relocate(d.target.id, location); !moved) {
        addFailure(ScanFailure{c.rootUrl, {}, moved.error().code, moved.error().message});
        return true;
    }
    storeSignature(d.target.id, c.signature);
    count(d);
    return true;
}

void ScanJob::saveAnalysed(const LibraryRoot &root, const Candidate &c, const BookSource &source,
                           const Decision &d, const QString &bookFingerprint,
                           const QStringList &fingerprints)
{
    const Analysis a = analyse(c, source, m_config, m_cancel);
    {
        QMutexLocker lock(&m_mutex);
        m_summary.tagReads += a.tagReads;
    }
    if (a.cancelled)
        return;

    storage::BookRecord current;
    QList<FieldProvenance> provenance;
    if (d.target.id.isValid()) {
        if (auto loaded = m_books.load(d.target.id))
            current = std::move(loaded).value();
        provenance = m_provenance.list(d.target.id).valueOr({});
    }
    metadata::MergeInput input;
    input.evidence = a.evidence;
    input.current = current.book;
    input.currentProvenance = provenance;
    input.currentChapters = current.chapters;
    input.durationMs = a.durationMs;
    const metadata::MergeResult merged = metadata::MetadataMerger::merge(input);

    storage::BookRecord record;
    record.book = merged.book;
    restoreLocked(record.book, current.book, provenance);
    Book &book = record.book;
    book.id = current.book.id;
    book.sourceKind = c.kind;
    book.rootUrl = c.rootUrl;
    book.libraryRootId = root.id;
    book.availability = Availability::Present;
    book.fingerprint = bookFingerprint;
    book.durationMs = a.durationMs;
    book.addedAt = current.book.addedAt.isValid() ? current.book.addedAt : m_clock.nowUtc();
    if (book.title.trimmed().isEmpty())
        book.title = fallbackTitle(c);
    book.sortTitle = text::sortKey(book.title);
    book.cover = chooseCover(current.book.cover, isLocked(provenance, field::Cover), a.covers);

    for (qsizetype k = 0; k < a.playOrder.size(); ++k) {
        const qsizetype i = a.playOrder.at(k);
        Track t = locatedTrack(c, c.audio.at(i), fingerprints.at(i));
        const metadata::FileTags &tags = a.tags.at(k);
        t.title = tags.title.trimmed().isEmpty()
            ? c.audio.at(i).name().section(QLatin1Char('.'), 0, -2)
            : tags.title.trimmed();
        t.durationMs = tags.durationMs;
        record.tracks.append(t);
    }
    if (isLocked(provenance, field::Chapters))
        record.chapters = current.chapters;
    else
        record.chapters = merged.chapters.isEmpty() ? a.fileChapters : merged.chapters;
    record.provenance = merged.provenance;

    auto saved = m_books.save(record);
    if (!saved) {
        addFailure(ScanFailure{c.rootUrl, {}, saved.error().code, saved.error().message});
        return;
    }
    claim(saved->book.id);
    storeSignature(saved->book.id, c.signature);
    count(d);
}

CoverRef ScanJob::chooseCover(const CoverRef &current, bool locked,
                              const QList<CoverImage> &images) const
{
    if (current.source == CoverSource::User || locked || !m_config.evidence.covers)
        return current;
    for (const CoverImage &image : images) {
        if (auto stored = m_covers.store(image.bytes, image.source))
            return stored.value();
    }
    return CoverRef{};
}

void ScanJob::markUnchanged(const Book &book)
{
    bool revive = false;
    {
        QMutexLocker lock(&m_mutex);
        m_seen.insert(book.id);
        revive = book.availability == Availability::Missing;
        if (revive) {
            ++m_summary.revived;
            m_rootChanged = true;
        } else {
            ++m_summary.unchanged;
        }
    }
    if (revive) {
        if (auto r = m_books.setAvailability({book.id}, Availability::Present); !r)
            addFailure(ScanFailure{book.rootUrl, {}, r.error().code, r.error().message});
    }
}

void ScanJob::markMissing()
{
    QList<BookId> ids;
    QList<MissingBook> batch;
    for (const LibraryRoot &root : std::as_const(m_scannedRoots)) {
        auto books = m_books.listByLibraryRoot(root.id);
        if (!books) {
            addFailure(ScanFailure{root.url, {}, books.error().code, books.error().message});
            continue;
        }
        const QList<QUrl> spared = m_notMissingBelow.value(root.id);
        for (const Book &book : std::as_const(books.value())) {
            if (book.availability != Availability::Present || m_seen.contains(book.id))
                continue;
            if (std::any_of(spared.cbegin(), spared.cend(),
                            [&](const QUrl &dir) { return isUnder(book.rootUrl, dir); }))
                continue;
            ids.append(book.id);
            batch.append(MissingBook{book.id, book.title, book.rootUrl});
        }
    }
    if (ids.isEmpty())
        return;
    if (auto r = m_books.setAvailability(ids, Availability::Missing); !r) {
        addFailure(ScanFailure{{}, {}, r.error().code, r.error().message});
        return;
    }
    m_summary.missing = int(ids.size());
    m_summary.missingBooks = batch;
    if (m_changedFn)
        m_changedFn();
}

void ScanJob::claim(BookId id)
{
    QMutexLocker lock(&m_mutex);
    m_seen.insert(id);
}

void ScanJob::count(const Decision &d)
{
    QMutexLocker lock(&m_mutex);
    m_rootChanged = true;
    switch (d.action) {
    case Decision::Action::New:
        ++m_summary.newBooks;
        m_summary.duplicates += d.duplicate ? 1 : 0;
        break;
    case Decision::Action::Update:
        ++(d.wasMissing ? m_summary.revived : m_summary.updated);
        break;
    case Decision::Action::Relocate:
        ++m_summary.relocated;
        break;
    case Decision::Action::Revive:
        ++m_summary.revived;
        break;
    }
}

void ScanJob::addFailure(const ScanFailure &failure)
{
    qCWarning(lcLibrary) << "scan failure:" << failure.code << failure.reason;
    QMutexLocker lock(&m_mutex);
    ++m_summary.failed;
    m_summary.failures.append(failure);
}

QString ScanJob::storedSignature(BookId id) const
{
    auto value = m_appState.value(scanSignatureKey(id));
    return value && value->has_value() ? value->value().toString() : QString();
}

void ScanJob::storeSignature(BookId id, const QString &signature)
{
    if (auto r = m_appState.set(scanSignatureKey(id), signature); !r)
        qCWarning(lcLibrary) << "cannot store scan signature:" << r.error();
}

void ScanJob::reportItemDone()
{
    ScanProgress progress;
    {
        QMutexLocker lock(&m_mutex);
        ++m_progress.itemsDone;
        progress = m_progress;
    }
    if (m_progressFn)
        m_progressFn(progress);
}

} // namespace akroa::library::detail
