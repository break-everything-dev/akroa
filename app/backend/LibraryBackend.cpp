// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibraryBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "LibraryScanner.h"
#include "Logging.h"
#include "PlayerBackend.h"

#include <dogear/core/Metadata.h>
#include <dogear/core/Text.h>
#include <dogear/playback/PlayerController.h>
#include <dogear/playback/ProgressTracker.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/LibraryRootRepository.h>
#include <dogear/storage/ProgressRepository.h>
#include <dogear/storage/ProvenanceRepository.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

constexpr int ContinueLimit = 30;
constexpr int RecentlyAddedLimit = 12;
constexpr int RecentlyFinishedLimit = 30;
constexpr qint64 MaxCoverBytes = 20 * 1024 * 1024;
constexpr int CoverHashChars = 12;
constexpr double UserConfidence = 1.0;
namespace Notice = qmlenums::NoticeKind;

QString plural(qsizetype n, const QString &one, const QString &many)
{
    return n == 1 ? one : many.arg(n);
}

std::optional<TagKind> tagKindFrom(const QVariant &kind)
{
    const QString name = kind.toString().toLower();
    if (name == "genre"_L1 || name == "genres"_L1)
        return TagKind::Genre;
    if (name == "topic"_L1 || name == "topics"_L1)
        return TagKind::Topic;
    if (name == "agegroup"_L1)
        return TagKind::AgeGroup;
    if (name == "era"_L1)
        return TagKind::Era;
    if (name == "custom"_L1 || name == "tag"_L1 || name == "tags"_L1)
        return TagKind::Custom;
    bool ok = false;
    const int n = kind.toInt(&ok);
    if (ok && n >= static_cast<int>(TagKind::Genre) && n <= static_cast<int>(TagKind::Custom))
        return static_cast<TagKind>(n);
    return std::nullopt;
}

void replaceTags(Book &book, TagKind kind, const QStringList &names)
{
    book.tags.removeIf([kind](const Tag &t) { return t.kind == kind; });
    for (const QString &name : names) {
        if (!name.trimmed().isEmpty())
            book.tags.append(Tag{TagId{}, kind, name.trimmed()});
    }
}

void replaceContributors(Book &book, ContributorRole role, const QStringList &names)
{
    book.contributors.removeIf([role](const Contributor &c) { return c.role == role; });
    for (const QString &name : names) {
        if (!name.trimmed().isEmpty())
            book.contributors.append(Contributor{PersonId{}, name.trimmed(), role});
    }
}

} // namespace

LibraryBackend::LibraryBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_roots(new RoleListModel(
          {"rootId", "url", "displayName", "bookCount", "lastScanAt", "isDownloads", "reachable"},
          this))
    , m_continue(new RoleListModel(bookRoleNames(), this))
    , m_recentlyAdded(new RoleListModel(bookRoleNames(), this))
    , m_recentlyFinished(new RoleListModel(bookRoleNames(), this))
    , m_missing(new RoleListModel(bookRoleNames(), this))
{
    connect(&context, &AppContext::libraryChanged, this, &LibraryBackend::refresh);
    LibraryScanner &scanner = context.scanner();
    connect(&scanner, &LibraryScanner::started, this, [this]() {
        m_scanning = true;
        Q_EMIT scanChanged();
    });
    connect(&scanner, &LibraryScanner::progressed, this, &LibraryBackend::onScanProgress);
    connect(&scanner, &LibraryScanner::finished, this, &LibraryBackend::onScanFinished);
    refresh();
}

LibraryBackend *LibraryBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    LibraryBackend *self = context ? context->libraryBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

void LibraryBackend::refresh()
{
    storage::BookRepository &books = m_context.books();
    const RowContext rc = m_context.rowContext();

    const int total = books.count({}).valueOr(0);
    if (total != m_bookCount) {
        m_bookCount = total;
        Q_EMIT countsChanged();
    }
    m_continue->setRows(bookRows(books.continueListening(ContinueLimit).valueOr({}), rc));
    m_recentlyAdded->setRows(bookRows(books.recentlyAdded(RecentlyAddedLimit).valueOr({}), rc));
    m_recentlyFinished->setRows(
        bookRows(books.recentlyFinished(RecentlyFinishedLimit).valueOr({}), rc));

    storage::LibraryQuery missing;
    missing.availability = Availability::Missing;
    QList<storage::LibraryEntry> gone = books.list(missing).valueOr({});
    gone.removeIf([](const storage::LibraryEntry &e) { return e.offline; });
    m_missing->setRows(bookRows(gone, rc));

    QList<QVariantMap> roots;
    for (const LibraryRoot &root : m_context.roots().list().valueOr({})) {
        storage::LibraryQuery inRoot;
        inRoot.libraryRoot = root.id;
        const auto status = m_context.roots().status(root.id);
        roots.append({{u"rootId"_s, static_cast<int>(root.id.value())},
                      {u"url"_s, root.url.toString()},
                      {u"displayName"_s, root.displayName},
                      {u"bookCount"_s, books.count(inRoot).valueOr(0)},
                      {u"lastScanAt"_s, jsDate(root.lastScanAt)},
                      {u"isDownloads"_s, root.managedDownloads},
                      {u"reachable"_s, status ? status.value().reachable : true}});
    }
    m_roots->setRows(roots);
}

void LibraryBackend::changed()
{
    m_context.notifyLibraryChanged();
}

void LibraryBackend::addRoot(const QUrl &location)
{
    if (!location.isValid() || location.isEmpty())
        return;
    LibraryRoot root;
    root.url = location.isLocalFile() ? QUrl::fromLocalFile(QDir::cleanPath(location.toLocalFile()))
                                      : location.adjusted(QUrl::StripTrailingSlash);
    root.displayName = root.url.fileName().isEmpty()
        ? root.url.toDisplayString(QUrl::PreferLocalFile)
        : root.url.fileName();
    auto added = m_context.roots().add(root);
    if (!added) {
        if (added.error().code == ErrorCode::Conflict) {
            m_context.appBackend()->post(Notice::Info,
                                         tr("This folder is already in your library."));
        } else {
            qCWarning(lcApp) << "Adding a library folder failed:" << added.error();
            m_context.appBackend()->post(Notice::Error, tr("This folder could not be added."));
        }
        return;
    }
    refresh();
    rescan();
}

void LibraryBackend::removeRoot(int rootId)
{
    if (auto removed = m_context.roots().remove(LibraryRootId(rootId)); !removed) {
        qCWarning(lcApp) << "Removing a library folder failed:" << removed.error();
        return;
    }
    m_context.appBackend()->post(
        Notice::Info,
        tr("The folder was removed. Its books and your history stay until you remove them."));
    changed();
}

void LibraryBackend::rescan()
{
    m_context.scanner().start();
}

void LibraryBackend::cancelScan()
{
    m_context.scanner().cancel();
}

void LibraryBackend::onScanProgress(double fraction, const QString &text)
{
    m_scanProgress = fraction;
    m_scanStatusText = text;
    Q_EMIT scanChanged();
}

void LibraryBackend::onScanFinished(const ScanSummary &summary)
{
    m_scanning = false;
    m_scanProgress = -1.0;
    m_scanStatusText.clear();
    Q_EMIT scanChanged();
    refresh();
    AppBackend *app = m_context.appBackend();
    if (summary.cancelled)
        app->post(Notice::Info, tr("Stopped looking for books."));
    else if (summary.added > 0)
        app->post(Notice::Success,
                  plural(summary.added, tr("Found 1 new book."), tr("Found %1 new books.")));
    else
        app->post(Notice::Success, tr("Your library is up to date."));
    if (summary.newlyMissing > 0)
        setMissingPrompt(true);
}

void LibraryBackend::setMissingPrompt(bool pending)
{
    if (pending == m_missingPromptPending)
        return;
    m_missingPromptPending = pending;
    Q_EMIT missingPromptChanged();
}

void LibraryBackend::resolveMissing(const QVariantList &bookIds, bool keepHistory)
{
    QList<BookId> ids;
    for (const QVariant &id : bookIds)
        ids.append(BookId(id.toLongLong()));
    if (ids.isEmpty()) {
        for (const Book &b : m_context.books().listMissing().valueOr({}))
            ids.append(b.id);
    }
    if (!keepHistory) {
        for (BookId id : std::as_const(ids)) {
            if (isLoaded(id))
                m_context.playerBackend()->unloadBook();
            if (auto removed = m_context.books().removeWithHistory(id); !removed)
                qCWarning(lcApp) << "Removing a missing book failed:" << removed.error();
        }
    }
    setMissingPrompt(false);
    m_context.appBackend()->post(
        Notice::Success,
        keepHistory ? plural(ids.size(), tr("Kept the listening history of 1 book."),
                             tr("Kept the listening history of %1 books."))
                    : plural(ids.size(), tr("Deleted the listening history of 1 book."),
                             tr("Deleted the listening history of %1 books.")));
    changed();
}

bool LibraryBackend::isLoaded(BookId id) const
{
    return m_context.player().hasBook() && m_context.player().book().id == id;
}

QString LibraryBackend::titleOf(BookId id) const
{
    const auto book = m_context.books().find(id);
    return book ? book.value().title : QString();
}

void LibraryBackend::markFinishedSilently(BookId id, bool finished)
{
    if (isLoaded(id)) {
        if (finished)
            (void)m_context.tracker().markFinished(false);
        else
            m_context.tracker().markUnfinished();
        if (auto saved = m_context.tracker().flush(); !saved)
            qCWarning(lcApp) << "Saving the finished state failed:" << saved.error();
    } else {
        const QDateTime now = m_context.clock().nowUtc();
        const auto result = finished ? m_context.progress().markFinished({id}, now)
                                     : m_context.progress().markUnfinished({id}, now);
        if (!result)
            qCWarning(lcApp) << "Changing the finished state failed:" << result.error();
    }
    changed();
}

void LibraryBackend::markFinished(int bookId)
{
    const BookId id(bookId);
    markFinishedSilently(id, true);
    m_context.appBackend()->post(Notice::Success, tr("Marked “%1” as finished.").arg(titleOf(id)),
                                 tr("Undo"), [this, id]() { markFinishedSilently(id, false); });
}

void LibraryBackend::markUnfinished(int bookId)
{
    markFinishedSilently(BookId(bookId), false);
}

void LibraryBackend::restart(int bookId)
{
    const BookId id(bookId);
    std::function<void()> undo;
    if (isLoaded(id)) {
        m_context.player().restart();
        undo = [this]() {
            if (m_context.player().canUndoSeek())
                m_context.player().undoSeek();
        };
    } else {
        auto change = m_context.progress().restart(id, m_context.clock().nowUtc());
        if (!change) {
            qCWarning(lcApp) << "Restarting failed:" << change.error();
            return;
        }
        if (change.value().before == change.value().after)
            return;
        undo = [this, before = change.value().before]() {
            if (auto saved = m_context.progress().save(before); !saved)
                qCWarning(lcApp) << "Undoing a restart failed:" << saved.error();
            changed();
        };
    }
    changed();
    m_context.appBackend()->post(
        Notice::Info, tr("“%1” starts from the beginning.").arg(titleOf(id)), tr("Undo"), undo);
}

void LibraryBackend::removeBook(int bookId, bool deleteHistory)
{
    const BookId id(bookId);
    if (!deleteHistory) {
        // Needs a "binned" record state in storage (books.binned_at, LR-MIS-5).
        m_context.appBackend()->post(
            Notice::Info, tr("Removing a book but keeping its history is not available yet."));
        return;
    }
    const QString title = titleOf(id);
    if (isLoaded(id))
        m_context.playerBackend()->unloadBook();
    if (auto removed = m_context.books().removeWithHistory(id); !removed) {
        qCWarning(lcApp) << "Removing a book failed:" << removed.error();
        return;
    }
    m_context.appBackend()->post(
        Notice::Info, tr("Removed “%1” and its history. Its files are untouched.").arg(title));
    changed();
}

void LibraryBackend::setCover(int bookId, const QUrl &imageUrl)
{
    const BookId id(bookId);
    QFile file(imageUrl.toLocalFile());
    QByteArray bytes;
    if (imageUrl.isLocalFile() && file.open(QIODevice::ReadOnly) && file.size() <= MaxCoverBytes)
        bytes = file.readAll();
    auto record = m_context.books().load(id);
    if (bytes.isEmpty() || QImage::fromData(bytes).isNull() || !record) {
        m_context.appBackend()->post(Notice::Error, tr("This picture cannot be used as a cover."));
        return;
    }
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(CoverHashChars));
    const QString suffix = QFileInfo(file.fileName()).suffix().toLower();
    const QString key =
        u"user-%1-%2.%3"_s.arg(bookId).arg(hash, suffix.isEmpty() ? u"img"_s : suffix);
    const QDir covers(m_context.coversDirectory());
    QFile out(covers.filePath(key));
    if (!QDir().mkpath(covers.path()) || !out.open(QIODevice::WriteOnly) || out.write(bytes) < 0) {
        m_context.appBackend()->post(Notice::Error, tr("The cover could not be saved."));
        return;
    }
    out.close();
    storage::BookRecord r = std::move(record).value();
    r.book.cover = CoverRef{CoverSource::User, key};
    r.provenance = {FieldProvenance{field::Cover, MetadataSource::User, UserConfidence, true}};
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Saving the cover failed:" << saved.error();
    changed();
}

void LibraryBackend::resetCover(int bookId)
{
    const BookId id(bookId);
    auto record = m_context.books().load(id);
    if (!record)
        return;
    storage::BookRecord r = std::move(record).value();
    r.book.cover = CoverRef{};
    r.provenance.clear();
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Resetting the cover failed:" << saved.error();
    (void)m_context.provenance().release(id, field::Cover);
    changed();
}

void LibraryBackend::updateBook(int bookId, const QVariantMap &changes)
{
    auto record = m_context.books().load(BookId(bookId));
    if (!record)
        return;
    storage::BookRecord r = std::move(record).value();
    Book &b = r.book;
    QStringList fields;
    for (auto it = changes.constBegin(); it != changes.constEnd(); ++it) {
        const QString &k = it.key();
        const QVariant &v = it.value();
        if (k == "title"_L1)
            b.title = v.toString();
        else if (k == "subtitle"_L1)
            b.subtitle = v.toString();
        else if (k == "description"_L1)
            b.description = v.toString();
        else if (k == "language"_L1)
            b.language = v.toString();
        else if (k == "year"_L1)
            b.year = v.toInt();
        else if (k == "authors"_L1)
            replaceContributors(b, ContributorRole::Author, v.toStringList());
        else if (k == "narrators"_L1)
            replaceContributors(b, ContributorRole::Narrator, v.toStringList());
        else if (k == "genres"_L1)
            replaceTags(b, TagKind::Genre, v.toStringList());
        else if (k == "topics"_L1)
            replaceTags(b, TagKind::Topic, v.toStringList());
        else if (k == "ageGroup"_L1)
            replaceTags(b, TagKind::AgeGroup, {v.toString()});
        else if (k != "seriesName"_L1 && k != "seriesSequence"_L1)
            continue;
        fields.append(k.startsWith("series"_L1) ? QString(field::Series) : k);
    }
    if (changes.contains(u"seriesName"_s) || changes.contains(u"seriesSequence"_s)) {
        SeriesMembership series = b.series.value(0);
        series.name = changes.value(u"seriesName"_s, series.name).toString();
        series.sequence = changes.value(u"seriesSequence"_s, series.sequence).toString();
        series.seriesId = SeriesId{};
        b.series.clear();
        if (!series.name.trimmed().isEmpty())
            b.series.append(series);
    }
    if (b.title.trimmed().isEmpty())
        return; // a book always has a title
    b.sortTitle = text::sortKey(b.title);
    fields.removeDuplicates();
    r.provenance.clear();
    for (const QString &f : std::as_const(fields))
        r.provenance.append(FieldProvenance{f, MetadataSource::User, UserConfidence, true});
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Saving the book's details failed:" << saved.error();
    changed();
}

void LibraryBackend::addTag(int bookId, const QVariant &kind, const QString &name)
{
    const auto tagKind = tagKindFrom(kind);
    auto record = m_context.books().load(BookId(bookId));
    if (!tagKind || !record || name.trimmed().isEmpty())
        return;
    storage::BookRecord r = std::move(record).value();
    r.book.tags.append(Tag{TagId{}, *tagKind, name.trimmed()});
    r.provenance.clear();
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Adding a tag failed:" << saved.error();
    changed();
}

void LibraryBackend::removeTag(int bookId, int tagId)
{
    auto record = m_context.books().load(BookId(bookId));
    if (!record)
        return;
    storage::BookRecord r = std::move(record).value();
    r.book.tags.removeIf([tagId](const Tag &t) { return t.id.value() == tagId; });
    r.provenance.clear();
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Removing a tag failed:" << saved.error();
    changed();
}

} // namespace dogear::app
