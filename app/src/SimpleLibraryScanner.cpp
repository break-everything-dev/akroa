// SPDX-License-Identifier: GPL-3.0-or-later
#include "SimpleLibraryScanner.h"

#include "Logging.h"

#include <dogear/containers/ArchiveFormat.h>
#include <dogear/containers/ArchiveReader.h>
#include <dogear/core/Metadata.h>
#include <dogear/core/Text.h>
#include <dogear/core/ports/Clock.h>
#include <dogear/core/ports/FileAccess.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/LibraryRootRepository.h>

#include <QCryptographicHash>
#include <QSet>
#include <QThread>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

constexpr qint64 SampleBytes = 64 * 1024;
constexpr int MaxDepth = 16;
constexpr double PathTitleConfidence = 0.3;
constexpr QLatin1StringView FingerprintPrefix{"app1:"};

bool isAudio(const QString &name)
{
    static const QSet<QString> suffixes = {u"mp3"_s, u"m4a"_s,  u"m4b"_s,  u"aac"_s, u"ogg"_s,
                                           u"oga"_s, u"opus"_s, u"flac"_s, u"wav"_s, u"wma"_s,
                                           u"mka"_s, u"aiff"_s, u"spx"_s};
    const qsizetype dot = name.lastIndexOf(u'.');
    return dot > 0 && suffixes.contains(name.mid(dot + 1).toLower());
}

QString fileTitle(const QString &path)
{
    QString name = path.section(u'/', -1);
    const qsizetype dot = name.lastIndexOf(u'.');
    return dot > 0 ? name.left(dot) : name;
}

QString archiveTitle(const QString &fileName)
{
    static const QStringList suffixes = {u".tar.gz"_s,  u".tar.bz2"_s, u".tar.xz"_s,
                                         u".tar.zst"_s, u".tgz"_s,     u".zip"_s,
                                         u".7z"_s,      u".rar"_s,     u".tar"_s};
    for (const QString &suffix : suffixes) {
        if (fileName.endsWith(suffix, Qt::CaseInsensitive))
            return fileName.chopped(suffix.size());
    }
    return fileTitle(fileName);
}

Result<QString> sampleFingerprint(QIODevice &device, qint64 sizeHint)
{
    const qint64 size = device.size() > 0 ? device.size() : sizeHint;
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(QByteArray::number(size));
    hash.addData(QByteArrayView(":"));
    hash.addData(device.read(SampleBytes));
    if (size > SampleBytes) {
        if (!device.seek(size - SampleBytes))
            return makeError(ErrorCode::Io, u"cannot seek for the fingerprint"_s);
        hash.addData(device.read(SampleBytes));
    }
    return QString::fromLatin1(hash.result().toHex());
}

void logIfFailed(const Result<void> &result, const char *what)
{
    if (!result)
        qCWarning(lcScan) << what << "failed:" << result.error();
}

} // namespace

/// One scan, executed on the worker thread. Talks to the scanner only
/// through queued calls.
class SimpleLibraryScanner::Run
{
public:
    Run(SimpleLibraryScanner *scanner, std::shared_ptr<std::atomic_bool> cancel)
        : m_scanner(scanner)
        , m_files(scanner->m_files)
        , m_books(scanner->m_database)
        , m_roots(scanner->m_database)
        , m_clock(scanner->m_clock)
        , m_config(scanner->m_archiveConfig)
        , m_cancel(std::move(cancel))
    {
    }

    void exec()
    {
        m_now = m_clock.nowUtc();
        const auto roots = m_roots.list();
        if (!roots)
            qCWarning(lcScan) << "Cannot list library roots:" << roots.error();
        QList<LibraryRootId> walked;
        for (const LibraryRoot &root : roots.valueOr({})) {
            if (!root.enabled || cancelled())
                continue;
            const auto status = m_files.stat(root.url);
            const bool reachable = status && status.value().isDirectory;
            logIfFailed(m_roots.setReachable(root.id, reachable, m_now), "setReachable");
            if (!reachable) {
                ++m_summary.rootsOffline;
                continue;
            }
            walk(root.url, root.id, 0);
            if (!cancelled())
                walked.append(root.id);
        }
        reconcile();
        if (!cancelled()) {
            markMissing(walked);
            for (LibraryRootId id : std::as_const(walked))
                logIfFailed(m_roots.setLastScanAt(id, m_now), "setLastScanAt");
        }
        m_summary.rootsScanned = static_cast<int>(walked.size());
        m_summary.cancelled = cancelled();
        post([summary = m_summary](SimpleLibraryScanner *s) { s->m_lastSummary = summary; });
    }

private:
    struct Candidate {
        BookSourceKind kind = BookSourceKind::Folder;
        QUrl rootUrl;
        LibraryRootId rootId;
        QString title;
        QList<Track> tracks;
        QString fingerprint;
    };

    [[nodiscard]] bool cancelled() const { return m_cancel->load(); }

    template <typename F>
    void post(F &&f)
    {
        QMetaObject::invokeMethod(
            m_scanner, [scanner = m_scanner, f = std::forward<F>(f)]() { f(scanner); },
            Qt::QueuedConnection);
    }

    void progress(double fraction, const QString &text)
    {
        post([fraction, text](SimpleLibraryScanner *s) { Q_EMIT s->progressed(fraction, text); });
    }

    void walk(const QUrl &directory, LibraryRootId rootId, int depth)
    {
        auto listed = m_files.list(directory);
        if (!listed) {
            ++m_summary.unreadable;
            return;
        }
        QList<FileEntry> entries = std::move(listed).value();
        std::sort(entries.begin(), entries.end(), [](const FileEntry &a, const FileEntry &b) {
            return text::naturalCompare(a.name, b.name) < 0;
        });
        QList<FileEntry> audio;
        for (const FileEntry &entry : std::as_const(entries)) {
            if (!entry.isDirectory && isAudio(entry.name))
                audio.append(entry);
        }
        if (!audio.isEmpty())
            addFolder(directory, rootId, audio);
        for (const FileEntry &entry : std::as_const(entries)) {
            if (cancelled())
                return;
            if (entry.isDirectory && depth + 1 < MaxDepth)
                walk(entry.url, rootId, depth + 1);
            else if (!entry.isDirectory && containers::looksLikeArchive(entry.name))
                addArchive(entry, rootId);
        }
    }

    void addFolder(const QUrl &directory, LibraryRootId rootId, const QList<FileEntry> &audio)
    {
        Candidate c;
        c.kind = BookSourceKind::Folder;
        c.rootUrl = directory;
        c.rootId = rootId;
        c.title = directory.adjusted(QUrl::StripTrailingSlash).fileName();
        if (c.title.isEmpty())
            c.title = directory.toDisplayString(QUrl::PreferLocalFile);
        for (const FileEntry &file : audio) {
            auto device = m_files.openRead(file.url);
            auto fingerprint = device ? sampleFingerprint(*device.value(), file.sizeBytes)
                                      : Result<QString>(device.error());
            if (!fingerprint) {
                ++m_summary.unreadable;
                return;
            }
            Track t;
            t.relativePath = file.name;
            t.url = file.url;
            t.title = fileTitle(file.name);
            t.sizeBytes = file.sizeBytes;
            t.fingerprint = fingerprint.value();
            c.tracks.append(t);
        }
        add(std::move(c));
    }

    void addArchive(const FileEntry &file, LibraryRootId rootId)
    {
        auto device = m_files.openRead(file.url);
        if (!device) {
            ++m_summary.unreadable;
            return;
        }
        auto reader =
            containers::ArchiveReader::open(std::move(device).value(), m_config, file.name);
        if (!reader) {
            qCInfo(lcScan) << "Skipping an unreadable archive:" << reader.error().code;
            ++m_summary.unreadable;
            return;
        }
        QList<containers::ArchiveEntry> entries;
        for (const containers::ArchiveEntry &e : reader.value().entries()) {
            if (!e.isDirectory && isAudio(e.path.section(u'/', -1)))
                entries.append(e);
        }
        if (entries.isEmpty())
            return;
        std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
            return text::naturalCompare(a.path, b.path) < 0;
        });
        Candidate c;
        c.kind = BookSourceKind::Archive;
        c.rootUrl = file.url;
        c.rootId = rootId;
        c.title = archiveTitle(file.name);
        for (const containers::ArchiveEntry &e : std::as_const(entries)) {
            auto entryDevice = reader.value().openEntry(e.path);
            auto fingerprint = entryDevice ? sampleFingerprint(*entryDevice.value(), e.sizeBytes)
                                           : Result<QString>(entryDevice.error());
            if (!fingerprint) {
                ++m_summary.unreadable;
                return;
            }
            Track t;
            t.relativePath = e.path;
            t.title = fileTitle(e.path);
            t.sizeBytes = e.sizeBytes;
            t.fingerprint = fingerprint.value();
            c.tracks.append(t);
        }
        add(std::move(c));
    }

    void add(Candidate c)
    {
        QCryptographicHash hash(QCryptographicHash::Sha1);
        for (const Track &t : std::as_const(c.tracks)) {
            hash.addData(t.fingerprint.toLatin1());
            hash.addData(QByteArrayView("\n"));
        }
        c.fingerprint = FingerprintPrefix + QString::fromLatin1(hash.result().toHex());
        m_candidates.append(std::move(c));
        const auto n = m_candidates.size();
        progress(-1.0, n == 1 ? tr("Found 1 book") : tr("Found %1 books").arg(n));
    }

    void reconcile()
    {
        QStringList order;
        QHash<QString, QList<qsizetype>> groups;
        for (qsizetype i = 0; i < m_candidates.size(); ++i) {
            const QString &fp = m_candidates.at(i).fingerprint;
            if (!groups.contains(fp))
                order.append(fp);
            groups[fp].append(i);
        }
        for (qsizetype i = 0; i < order.size() && !cancelled(); ++i) {
            const QList<qsizetype> &group = groups.value(order.at(i));
            m_summary.duplicates += static_cast<int>(group.size() - 1);
            ++m_summary.booksSeen;
            reconcileOne(group);
            progress(double(i + 1) / double(order.size()),
                     tr("Checking %1 of %2 books…").arg(i + 1).arg(order.size()));
        }
    }

    void reconcileOne(const QList<qsizetype> &group)
    {
        const Candidate *chosen = &m_candidates.at(group.first());
        auto known = m_books.findByFingerprint(chosen->fingerprint);
        if (!known) {
            qCWarning(lcScan) << "Lookup failed:" << known.error();
            return;
        }
        if (known.value()) {
            const Book &book = *known.value();
            for (qsizetype index : group) {
                if (m_candidates.at(index).rootUrl == book.rootUrl)
                    chosen = &m_candidates.at(index);
            }
            m_seen.insert(book.id);
            if (chosen->rootUrl == book.rootUrl && book.availability == Availability::Present
                && book.libraryRootId == chosen->rootId)
                return;
            relocate(book.id, *chosen);
            return;
        }
        auto atSamePlace = m_books.findByRootUrl(chosen->rootUrl);
        if (atSamePlace && atSamePlace.value())
            update(atSamePlace.value()->id, *chosen);
        else
            insert(*chosen);
    }

    QList<Track> withKnownDurations(BookId id, QList<Track> tracks) const
    {
        QHash<QString, qint64> durations;
        for (const Track &t : m_books.tracks(id).valueOr({}))
            durations.insert(t.fingerprint, t.durationMs);
        for (Track &t : tracks)
            t.durationMs = durations.value(t.fingerprint, 0);
        return tracks;
    }

    static qint64 totalMs(const QList<Track> &tracks)
    {
        qint64 total = 0;
        for (const Track &t : tracks)
            total += t.durationMs;
        return total;
    }

    void relocate(BookId id, const Candidate &c)
    {
        storage::BookLocation location;
        location.sourceKind = c.kind;
        location.rootUrl = c.rootUrl;
        location.libraryRootId = c.rootId;
        location.tracks = withKnownDurations(id, c.tracks);
        logIfFailed(m_books.relocate(id, location), "relocate");
        ++m_summary.relocated;
        changed();
    }

    void update(BookId id, const Candidate &c)
    {
        auto record = m_books.load(id);
        if (!record)
            return;
        storage::BookRecord r = std::move(record).value();
        r.tracks = withKnownDurations(id, c.tracks);
        r.book.fingerprint = c.fingerprint;
        r.book.availability = Availability::Present;
        r.book.durationMs = totalMs(r.tracks);
        r.chapters.clear();
        if (auto saved = m_books.save(r); !saved)
            qCWarning(lcScan) << "Update failed:" << saved.error();
        m_seen.insert(id);
        ++m_summary.updated;
        changed();
    }

    void insert(const Candidate &c)
    {
        storage::BookRecord r;
        r.book.title = c.title;
        r.book.sortTitle = text::sortKey(c.title);
        r.book.sourceKind = c.kind;
        r.book.rootUrl = c.rootUrl;
        r.book.libraryRootId = c.rootId;
        r.book.fingerprint = c.fingerprint;
        r.book.addedAt = m_now;
        r.tracks = c.tracks;
        r.provenance = {
            FieldProvenance{field::Title, MetadataSource::Path, PathTitleConfidence, false}};
        auto saved = m_books.save(r);
        if (!saved) {
            qCWarning(lcScan) << "Insert failed:" << saved.error();
            return;
        }
        m_seen.insert(saved.value().book.id);
        ++m_summary.added;
        changed();
    }

    void markMissing(const QList<LibraryRootId> &walked)
    {
        QList<BookId> gone;
        for (LibraryRootId root : walked) {
            for (const Book &b : m_books.listByLibraryRoot(root).valueOr({})) {
                if (b.availability == Availability::Present && !m_seen.contains(b.id))
                    gone.append(b.id);
            }
        }
        if (gone.isEmpty())
            return;
        logIfFailed(m_books.setAvailability(gone, Availability::Missing), "setAvailability");
        m_summary.newlyMissing = static_cast<int>(gone.size());
        changed();
    }

    void changed()
    {
        post([](SimpleLibraryScanner *s) { Q_EMIT s->libraryChanged(); });
    }

    SimpleLibraryScanner *m_scanner;
    const FileAccess &m_files;
    storage::BookRepository m_books;
    storage::LibraryRootRepository m_roots;
    const Clock &m_clock;
    containers::Config m_config;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QDateTime m_now;
    QList<Candidate> m_candidates;
    QSet<BookId> m_seen;
    ScanSummary m_summary;
};

SimpleLibraryScanner::SimpleLibraryScanner(const FileAccess &files, storage::Database &database,
                                           const Clock &clock, containers::Config archiveConfig,
                                           QObject *parent)
    : LibraryScanner(parent)
    , m_files(files)
    , m_database(database)
    , m_clock(clock)
    , m_archiveConfig(std::move(archiveConfig))
{
    qRegisterMetaType<dogear::app::ScanSummary>();
}

SimpleLibraryScanner::~SimpleLibraryScanner()
{
    if (m_thread) {
        m_cancel->store(true);
        m_thread->wait();
        delete m_thread;
    }
}

void SimpleLibraryScanner::start()
{
    if (m_thread) {
        m_again = true;
        return;
    }
    m_again = false;
    m_lastSummary = {};
    m_cancel = std::make_shared<std::atomic_bool>(false);
    auto run = std::make_shared<Run>(this, m_cancel);
    m_thread = QThread::create([run]() { run->exec(); });
    m_thread->setObjectName(u"dogear-scan"_s);
    connect(m_thread, &QThread::finished, this, &SimpleLibraryScanner::onThreadFinished,
            Qt::QueuedConnection);
    Q_EMIT started();
    Q_EMIT progressed(-1.0, tr("Looking for books…"));
    m_thread->start(QThread::LowPriority);
}

void SimpleLibraryScanner::cancel()
{
    m_again = false;
    if (m_cancel)
        m_cancel->store(true);
}

void SimpleLibraryScanner::onThreadFinished()
{
    if (!m_thread)
        return;
    m_thread->wait();
    delete m_thread;
    m_thread = nullptr;
    qCInfo(lcScan) << "Scan finished:" << m_lastSummary.booksSeen << "books," << m_lastSummary.added
                   << "added," << m_lastSummary.relocated << "relocated,"
                   << m_lastSummary.newlyMissing << "missing";
    Q_EMIT finished(m_lastSummary);
    if (m_again)
        start();
}

} // namespace dogear::app
