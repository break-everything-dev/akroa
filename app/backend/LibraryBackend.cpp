// SPDX-License-Identifier: MIT
#include "LibraryBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "LibraryScanner.h"
#include "Logging.h"
#include "PlayerBackend.h"

#include <akroa/core/Metadata.h>
#include <akroa/core/Text.h>
#include <akroa/library/CoverStore.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/playback/ProgressTracker.h>
#include <akroa/storage/AppStateRepository.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>
#include <akroa/storage/ProvenanceRepository.h>

#include <QDir>
#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr int ContinueLimit = 30;
constexpr int RecentlyAddedLimit = 12;
constexpr int RecentlyFinishedLimit = 30;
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
    , m_roots(new RoleListModel({"rootId", "url", "displayName", "bookCount", "lastScanAt",
                                 "isDownloads", "reachable", "offline"},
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
    connect(&scanner, &LibraryScanner::missingBooksFound, this, [this](const QList<BookId> &ids) {
        if (ids.isEmpty())
            return;
        refresh();
        setMissingPrompt(true);
    });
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
                      {u"reachable"_s, status ? status.value().reachable : true},
                      {u"offline"_s, status ? !status.value().reachable : false}});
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
        m_context.releaseUnusedAccess();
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
    m_context.appBackend()->post(Notice::Info,
                                 tr("Added “%1”. Looking for books…").arg(root.displayName));
    rescan();
}

void LibraryBackend::removeRoot(int rootId)
{
    if (auto removed = m_context.roots().remove(LibraryRootId(rootId)); !removed) {
        qCWarning(lcApp) << "Removing a library folder failed:" << removed.error();
        return;
    }
    m_context.releaseUnusedAccess();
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
    QVariantList failures;
    for (const auto &[name, reason] : summary.failures)
        failures.append(QVariantMap{{u"name"_s, name}, {u"reason"_s, reason}});
    m_lastScanSummary = {
        {u"newCount"_s, summary.added},           {u"updatedCount"_s, summary.updated},
        {u"relocatedCount"_s, summary.relocated}, {u"missingCount"_s, summary.newlyMissing},
        {u"failedCount"_s, summary.unreadable},   {u"failures"_s, failures}};
    Q_EMIT scanChanged();
    // Notices only for results that changed something or need attention (QA-9).
    AppBackend *app = m_context.appBackend();
    if (summary.cancelled)
        app->post(Notice::Info, tr("Stopped looking for books."));
    else if (summary.added > 0)
        app->post(Notice::Success,
                  plural(summary.added, tr("Found 1 new book."), tr("Found %1 new books.")));
    else if (summary.relocated + summary.updated > 0)
        app->post(Notice::Success,
                  plural(summary.relocated + summary.updated, tr("Updated 1 book."),
                         tr("Updated %1 books.")));
    if (!summary.cancelled)
        reportScanFailures(summary);
}

void LibraryBackend::reportScanFailures(const ScanSummary &summary)
{
    // Warn when the set of unreadable items changes, not on every scan: a
    // damaged file the listener already knows about must not nag at each
    // launch (AR-2). The banner data (lastScanSummary) is always current.
    QStringList names;
    for (const auto &[name, reason] : summary.failures)
        names.append(name);
    names.sort();
    const QString signature = names.join(QLatin1Char('\n'));
    const QString key = u"library/lastReportedScanFailures"_s;
    const auto previous = m_context.appState().value(key);
    const QString previousSignature =
        previous && previous.value() ? previous.value()->toString() : QString();
    if (signature == previousSignature)
        return;
    (void)m_context.appState().set(key, signature);
    if (summary.unreadable == 0)
        return;
    m_context.appBackend()->post(Notice::Warning,
                                 plural(summary.unreadable,
                                        tr("1 item in your folders could not be read."),
                                        tr("%1 items in your folders could not be read.")));
    Q_EMIT scanFailed(m_lastScanSummary);
}

void LibraryBackend::rescanRoot(int rootId)
{
    m_context.scanner().start({LibraryRootId(rootId)});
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
    const QString title = titleOf(id);
    if (isLoaded(id))
        m_context.playerBackend()->unloadBook();
    if (!deleteHistory) {
        // LR-MIS-5: hidden from the shelves with its history kept; back if
        // its files are found again, deleted after 30 days.
        if (auto binned = m_context.books().setBinned({id}, m_context.clock().nowUtc()); !binned) {
            qCWarning(lcApp) << "Removing a book failed:" << binned.error();
            return;
        }
        changed();
        m_context.appBackend()->post(
            Notice::Info, tr("Removed “%1”. Its files and your history are kept.").arg(title),
            tr("Undo"), [this, id]() {
                (void)m_context.books().setBinned({id}, {});
                changed();
            });
        return;
    }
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
    if (auto stored = m_context.covers().setUserCover(BookId(bookId), imageUrl); !stored) {
        qCInfo(lcApp) << "A cover was refused:" << stored.error().code;
        m_context.appBackend()->post(Notice::Error, tr("This picture cannot be used as a cover."));
        return;
    }
    changed();
}

void LibraryBackend::resetCover(int bookId)
{
    const BookId id(bookId);
    if (auto reset = m_context.covers().resetToAutomatic(id); !reset) {
        qCWarning(lcApp) << "Resetting the cover failed:" << reset.error();
        return;
    }
    changed();
    // The automatic cover comes from the book's files: re-read them.
    if (const auto book = m_context.books().find(id); book && book.value().libraryRootId.isValid())
        m_context.scanner().start({book.value().libraryRootId}, true);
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

} // namespace akroa::app
