// SPDX-License-Identifier: MIT
//
// The catalogue wiring on the catalog module's FakeHttpClient (no network):
// search, book details, a streamed book as a library record, a download that
// continues that same record, and export.

#include "AppContext.h"
#include "CatalogBackend.h"
#include "CatalogBooks.h"
#include "CatalogModels.h"
#include "DownloadsBackend.h"
#include "Enums.h"
#include "LibraryScanner.h"
#include "PlayerBackend.h"
#include "SettingsStore.h"

#include <akroa/catalog/FakeHttpClient.h>
#include <akroa/catalog/InternetArchiveResolver.h>
#include <akroa/catalog/LibriVoxProvider.h>
#include <akroa/catalog/NetworkPolicy.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/ProgressRepository.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace akroa;
using akroa::app::AppContext;

namespace {

constexpr int NetworkTimeoutMs = 20'000;
constexpr int DownloadTimeoutMs = 90'000;
const QString Fixtures = QStringLiteral(AKROA_FIXTURES_DIR);
const QString BookKey = u"1005"_s;

QString https(const QString &rest)
{
    return u"https://"_s + rest;
}
const QString Identifier = u"prideandprejudice_1005_librivox"_s;
const QUrl ZipUrl(https(u"archive.org/compress/"_s + Identifier + u'/' + Identifier + u".zip"_s));

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

catalog::FakeResponse response(QByteArray body, int status = 200)
{
    catalog::FakeResponse r;
    r.statusCode = status;
    r.body = std::move(body);
    return r;
}

// A LibriVox "extended" answer for the book in the fixture ZIP (2 sections).
// Built as JSON objects: Qt 6.4's moc skips files with "//" in raw strings.
QByteArray detailJson()
{
    const QString download = https(u"www.archive.org/download/"_s + Identifier + u'/');
    auto section = [&download](const QString &id, int number, int seconds) {
        return QJsonObject{{u"id"_s, id},
                           {u"section_number"_s, QString::number(number)},
                           {u"title"_s, u"Chapter %1"_s.arg(number)},
                           {u"language"_s, u"English"_s},
                           {u"listen_url"_s,
                            QString(download
                                    + u"prideandprejudice_%1_austen_64kb.mp3"_s.arg(
                                        number, 2, 10, QLatin1Char('0')))},
                           {u"playtime"_s, QString::number(seconds)},
                           {u"readers"_s,
                            QJsonArray{QJsonObject{{u"reader_id"_s, u"9"_s},
                                                   {u"display_name"_s, u"Karen Sinely"_s}}}}};
    };
    const QJsonObject book{
        {u"id"_s, BookKey},
        {u"title"_s, u"Pride and Prejudice"_s},
        {u"description"_s, u"Austen's novel of manners."_s},
        {u"language"_s, u"English"_s},
        {u"copyright_year"_s, u"1813"_s},
        {u"num_sections"_s, u"2"_s},
        {u"url_zip_file"_s, ZipUrl.toString()},
        {u"url_librivox"_s, https(u"librivox.org/pride-and-prejudice-by-jane-austen/"_s)},
        {u"url_iarchive"_s, https(u"www.archive.org/details/"_s + Identifier)},
        {u"url_text_source"_s, https(u"www.gutenberg.org/etext/1342"_s)},
        {u"totaltime"_s, u"0:00:05"_s},
        {u"totaltimesecs"_s, 5},
        {u"authors"_s,
         QJsonArray{QJsonObject{{u"id"_s, u"1"_s},
                                {u"first_name"_s, u"Jane"_s},
                                {u"last_name"_s, u"Austen"_s},
                                {u"dob"_s, u"1775"_s},
                                {u"dod"_s, u"1817"_s}}}},
        {u"genres"_s, QJsonArray{QJsonObject{{u"id"_s, u"1"_s}, {u"name"_s, u"Romance"_s}}}},
        {u"translators"_s, QJsonArray{}},
        {u"sections"_s, QJsonArray{section(u"501"_s, 1, 2), section(u"502"_s, 2, 3)}}};
    return QJsonDocument(QJsonObject{{u"books"_s, QJsonArray{book}}})
        .toJson(QJsonDocument::Compact);
}

} // namespace

class CatalogTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    catalog::FakeHttpClient *m_http = nullptr;
    std::unique_ptr<AppContext> m_context;
    int m_bookId = 0;
    QString m_downloadId;

    std::optional<catalog::CatalogBook> fetch()
    {
        std::optional<Result<catalog::CatalogBook>> answer;
        m_context->catalogBackend()->fetchBook(
            u"librivox"_s, BookKey, this,
            [&answer](const Result<catalog::CatalogBook> &book) { answer = book; });
        if (!QTest::qWaitFor([&answer]() { return answer.has_value(); }, NetworkTimeoutMs)
            || !answer->ok())
            return std::nullopt;
        return answer->value();
    }

private Q_SLOTS:
    void initTestCase()
    {
        auto http = std::make_unique<catalog::FakeHttpClient>();
        m_http = http.get();
        const catalog::LibriVoxConfig config;
        catalog::CatalogQuery title;
        title.kind = catalog::CatalogQuery::Kind::Title;
        title.text = u"pride"_s;
        http->setResponse(
            catalog::LibriVoxProvider::searchUrl(config, title, 0, config.pageSize).value(),
            response(readFile(Fixtures + u"/catalog/librivox_audiobooks_search.json"_s)));
        http->setResponse(catalog::LibriVoxProvider::detailUrl(config, BookKey),
                          response(detailJson()));
        http->setResponse(catalog::LibriVoxProvider::detailUrl(config, u"4045"_s),
                          response(detailJson()));
        http->setResponse(
            catalog::InternetArchiveResolver::metadataUrl(config.archiveBase, Identifier),
            response("{}", 404));
        http->setResponse(
            ZipUrl,
            response(readFile(
                Fixtures + u"/media/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s)));

        AppContext::Options options;
        options.dataDirectory = m_dir.filePath(u"data"_s);
        options.settings =
            std::make_unique<QSettings>(m_dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        options.http = std::move(http);
        options.libriVoxRequestIntervalMs = 0;
        auto created = AppContext::create(std::move(options));
        QVERIFY(created);
        m_context = std::move(created).value();
        QVERIFY(m_context->downloadsRoot().isValid());
    }

    void cleanupTestCase() { m_context.reset(); }

    void searchListsCatalogueBooks()
    {
        app::CatalogSearch search;
        QCOMPARE(search.status(), int(app::qmlenums::LoadStatus::Idle));
        search.setProperty("query", u"pride"_s);
        QTRY_COMPARE_WITH_TIMEOUT(search.status(), int(app::qmlenums::LoadStatus::Ready),
                                  NetworkTimeoutMs);
        QCOMPARE(search.count(), 3);
        QVERIFY(!search.get(0).value(u"title"_s).toString().isEmpty());
        QCOMPARE(search.get(0).value(u"providerId"_s).toString(), u"librivox"_s);
        QCOMPARE(search.get(0).value(u"inLibrary"_s).toBool(), false);
    }

    void bookDetailsComeWithoutDownloading()
    {
        app::CatalogBookDetails details;
        details.setProviderId(u"librivox"_s);
        details.setBookKey(BookKey);
        QTRY_COMPARE_WITH_TIMEOUT(details.property("status").toInt(),
                                  int(app::qmlenums::LoadStatus::Ready), NetworkTimeoutMs);
        QCOMPARE(details.property("title").toString(), u"Pride and Prejudice"_s);
        QCOMPARE(details.sections()->count(), 2);
        QCOMPARE(details.property("readers").toStringList(), QStringList{u"Karen Sinely"_s});
        QVERIFY(details.links()->count() > 0); // LibriVox page, IA item, text source
        QCOMPARE(details.authorsModel()->get(0).value(u"name"_s).toString(), u"Jane Austen"_s);
        QCOMPARE(details.property("inLibrary").toBool(), false);
        QCOMPARE(details.property("sizeBytes").toDouble(), -1.0); // QA-11: unknown, not 0 MB
    }

    void offlineDetailsReportAnErrorAndCanBeRetried()
    {
        QVERIFY(m_context->settings().setValue(u"privacy/offlineMode"_s, true));
        app::CatalogBookDetails details;
        details.setProviderId(u"librivox"_s);
        details.setBookKey(u"4045"_s);
        QTRY_COMPARE(details.property("status").toInt(), int(app::qmlenums::LoadStatus::Error));
        QVERIFY(!details.property("errorText").toString().isEmpty());
        QVERIFY(m_context->settings().setValue(u"privacy/offlineMode"_s, false));
        details.retry();
        QTRY_COMPARE_WITH_TIMEOUT(details.property("status").toInt(),
                                  int(app::qmlenums::LoadStatus::Ready), NetworkTimeoutMs);
    }

    void catalogueResultsHonourTheLanguage()
    {
        // QA-15: LibriVox cannot filter by language; the app filters its results.
        app::CatalogSearch search;
        search.setProperty("query", u"pride"_s);
        search.setProperty("language", u"fr"_s);
        QTRY_COMPARE_WITH_TIMEOUT(search.status(), int(app::qmlenums::LoadStatus::Empty),
                                  NetworkTimeoutMs);
        search.setProperty("language", u"*"_s);
        QTRY_COMPARE_WITH_TIMEOUT(search.status(), int(app::qmlenums::LoadStatus::Ready),
                                  NetworkTimeoutMs);
        QCOMPARE(search.count(), 3);
    }

    void aStreamedBookIsAnOrdinaryRecord()
    {
        const auto book = fetch();
        QVERIFY(book);
        const auto id = app::ensureStreamBook(*m_context, *book);
        QVERIFY(id);
        m_bookId = int(id.value().value());
        QCOMPARE(app::ensureStreamBook(*m_context, *book).value(), id.value()); // idempotent
        const auto record = m_context->books().load(id.value());
        QVERIFY(record);
        QCOMPARE(record.value().book.sourceKind, BookSourceKind::Stream);
        QCOMPARE(record.value().tracks.size(), 2);
        QCOMPARE(record.value().tracks.at(0).url.scheme(), u"https"_s);
        QCOMPARE(record.value().book.durationMs, qint64(5000));

        // Listening to the stream stores progress like for any book.
        Progress progress;
        progress.bookId = id.value();
        progress.positionMs = 3000;
        progress.trackIndex = 1;
        progress.trackPositionMs = 1000;
        progress.trackFingerprint = record.value().tracks.at(1).fingerprint;
        progress.status = ReadingStatus::InProgress;
        progress.lastPlayedAt = QDateTime::currentDateTimeUtc();
        QVERIFY(m_context->progress().save(progress));
    }

    void aStreamWaitsForPlayAndForTheNetwork()
    {
        // Choosing a streamed book (or starting with one) requests nothing.
        app::PlayerBackend *player = m_context->playerBackend();
        QVERIFY(player->loadBook(BookId(m_bookId)));
        QVERIFY(player->isStream());
        QVERIFY(!player->loading() && !m_context->player().hasError());
        QCOMPARE(player->positionMs(), 3000.0);

        // In offline mode the player is told why, and never sees the address.
        QVERIFY(m_context->settings().setValue(u"privacy/offlineMode"_s, true));
        const qsizetype asked = m_http->requests().size();
        player->play();
        QTRY_VERIFY(m_context->player().hasError());
        QVERIFY(!player->playing());
        QVERIFY2(player->property("errorText").toString().contains(u"offline mode"_s),
                 qPrintable(player->property("errorText").toString()));
        QVERIFY(!player->errorCanSkip());
        QCOMPARE(player->positionMs(), 3000.0);
        QCOMPARE(m_http->requests().size(), asked);
        QVERIFY(!m_context->networkPolicy().isOnline());
        QVERIFY(m_context->settings().setValue(u"privacy/offlineMode"_s, false));
        QVERIFY(m_context->networkPolicy().isOnline());
        player->unloadBook();
    }

    void aFinishedDownloadContinuesTheStreamedRecord()
    {
        app::CatalogBookDetails details;
        details.setProviderId(u"librivox"_s);
        details.setBookKey(BookKey);
        QTRY_COMPARE_WITH_TIMEOUT(details.property("status").toInt(),
                                  int(app::qmlenums::LoadStatus::Ready), NetworkTimeoutMs);
        QCOMPARE(details.property("inLibrary").toBool(), true);
        QCOMPARE(details.property("libraryBookId").toInt(), m_bookId);
        details.download();

        const BookId id(m_bookId);
        QTRY_VERIFY_WITH_TIMEOUT(m_context->books().find(id)
                                     && m_context->books().find(id).value().sourceKind
                                         == BookSourceKind::Archive,
                                 DownloadTimeoutMs);
        const auto book = m_context->books().find(id).value();
        QCOMPARE(book.libraryRootId, m_context->downloadsRoot());
        QVERIFY(book.rootUrl.toLocalFile().startsWith(m_context->downloadsDirectory()));
        QCOMPARE(m_context->books().count({}).value(), 1); // no second record
        QCOMPARE(m_context->progress().load(id).value()->positionMs, qint64(3000));
        QCOMPARE(app::catalogBookRecord(*m_context, u"librivox"_s, BookKey).value(), id);

        app::DownloadsBackend *downloads = m_context->downloadsBackend();
        QCOMPARE(downloads->items()->count(), 1);
        QCOMPARE(downloads->items()->get(0).value(u"state"_s).toInt(),
                 int(app::qmlenums::DownloadState::Completed));
        m_downloadId = downloads->items()->get(0).value(u"downloadId"_s).toString();
        QTRY_COMPARE(details.property("downloadState").toInt(),
                     int(app::qmlenums::DownloadState::Completed));

        // ADR-018: no third-party lookups without consent.
        for (const catalog::HttpRequest &request : m_http->requests())
            QVERIFY2(!request.url.host().contains(u"wikidata"_s),
                     qPrintable(request.url.toString()));
    }

    void exportMakesAByteIdenticalCopy()
    {
        app::DownloadsBackend *downloads = m_context->downloadsBackend();
        const QString target = m_dir.filePath(u"export"_s);
        QVERIFY(QDir().mkpath(target));
        QSignalSpy finished(downloads, &app::DownloadsBackend::exportFinished);
        downloads->exportTo(m_downloadId, QUrl::fromLocalFile(target));
        QVERIFY(finished.wait(NetworkTimeoutMs));
        QVERIFY2(finished.first().at(1).toBool(), qPrintable(finished.first().at(2).toString()));
        const QStringList copied = QDir(target).entryList(QDir::Files);
        QCOMPARE(copied.size(), 1);
        QCOMPARE(
            readFile(QDir(target).filePath(copied.first())),
            readFile(Fixtures + u"/media/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s));
    }

    void removingADownloadKeepsTheBookAndItsHistory()
    {
        app::DownloadsBackend *downloads = m_context->downloadsBackend();
        const BookId id(m_bookId);
        const QString file = m_context->books().find(id).value().rootUrl.toLocalFile();
        QVERIFY(QFile::exists(file));
        QSignalSpy scanned(&m_context->scanner(), &app::LibraryScanner::finished);
        downloads->remove(m_downloadId);
        QVERIFY(!QFile::exists(file));
        QVERIFY(!QFile::exists(file + u".akroa.json"_s));
        QCOMPARE(downloads->items()->count(), 0);
        QVERIFY(scanned.wait(NetworkTimeoutMs));
        QCOMPARE(m_context->books().find(id).value().availability, Availability::Missing);
        QCOMPARE(m_context->progress().load(id).value()->positionMs, qint64(3000));
    }
};

QTEST_MAIN(CatalogTest)
#include "tst_catalog.moc"
