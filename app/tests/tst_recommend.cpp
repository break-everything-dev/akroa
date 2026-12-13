// SPDX-License-Identifier: GPL-3.0-or-later
//
// Series navigation, recommendations, remove-but-keep-history and the
// "a saved place means started" rule, on fixture books placed in one series
// by the listener's own edits. No network: a FakeHttpClient counts requests.

#include "AppBackend.h"
#include "AppContext.h"
#include "BookDetails.h"
#include "BookListModel.h"
#include "Enums.h"
#include "FacetModel.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"
#include "PersonDetails.h"
#include "PlayerBackend.h"
#include "RecommendationModels.h"
#include "RecommendationService.h"
#include "SettingsStore.h"

#include <dogear/catalog/FakeHttpClient.h>
#include <dogear/playback/PlayerController.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/ProgressRepository.h>

#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace dogear;
using dogear::app::AppContext;

namespace {

constexpr int TimeoutMs = 30'000;
const QString Fixtures = QStringLiteral(DOGEAR_FIXTURES_DIR "/media");

} // namespace

class RecommendTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppContext> m_context;
    catalog::FakeHttpClient *m_http = nullptr;
    int m_first = 0, m_second = 0, m_fourth = 0;

    int bookIdAt(const QString &name)
    {
        for (const storage::LibraryEntry &e : m_context->books().list({}).valueOr({})) {
            if (e.book.rootUrl.toString().contains(name))
                return int(e.book.id.value());
        }
        return 0;
    }

    void inSeries(int bookId, const QString &sequence)
    {
        m_context->libraryBackend()->updateBook(
            bookId, {{u"seriesName"_s, u"Test Series"_s}, {u"seriesSequence"_s, sequence}});
    }

    static int idOf(const QVariant &reference)
    {
        return reference.toMap().value(u"bookId"_s).toInt();
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString media = m_dir.filePath(u"media"_s);
        const QString pride = u"/Jane Austen - Pride and Prejudice"_s;
        QVERIFY(QDir().mkpath(media + pride) && QDir().mkpath(media + u"/The Time Machine"_s));
        for (const QString &name :
             QDir(Fixtures + u"/folder-book"_s + pride).entryList(QDir::Files))
            QVERIFY(QFile::copy(Fixtures + u"/folder-book"_s + pride + u'/' + name,
                                media + pride + u'/' + name));
        QVERIFY(QFile::copy(Fixtures + u"/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s,
                            media + u"/librivox.zip"_s));
        QVERIFY(QFile::copy(Fixtures + u"/single/The Time Machine.m4b"_s,
                            media + u"/The Time Machine/The Time Machine.m4b"_s));

        AppContext::Options options;
        options.dataDirectory = m_dir.filePath(u"data"_s);
        options.settings =
            std::make_unique<QSettings>(m_dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        auto http = std::make_unique<catalog::FakeHttpClient>();
        m_http = http.get();
        options.http = std::move(http);
        auto created = AppContext::create(std::move(options));
        QVERIFY(created);
        m_context = std::move(created).value();
        QSignalSpy finished(&m_context->scanner(), &app::LibraryScanner::finished);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(media));
        QVERIFY(finished.wait(TimeoutMs));
        m_first = bookIdAt(pride);
        m_second = bookIdAt(u"librivox.zip"_s);
        m_fourth = bookIdAt(u"The Time Machine"_s);
        QVERIFY(m_first && m_second && m_fourth);
        inSeries(m_first, u"1"_s);
        inSeries(m_second, u"2"_s);
        inSeries(m_fourth, u"4"_s); // book 3 is not in the library
    }

    void cleanupTestCase() { m_context.reset(); }

    void seriesPagesAndThePlayerKnowTheOrder()
    {
        QVERIFY(m_context->playerBackend()->loadBook(BookId(m_first)));
        QCOMPARE(idOf(m_context->playerBackend()->nextInSeries()), m_second);

        app::BookDetails second;
        second.setBookId(m_second);
        second.refresh();
        QCOMPARE(idOf(second.property("previousInSeries")), m_first);
        QCOMPARE(idOf(second.property("nextInSeries")), m_fourth);

        app::SeriesDetails series;
        series.setProperty("seriesId", second.property("seriesId"));
        QCOMPARE(series.property("name").toString(), u"Test Series"_s);
        QCOMPARE(series.books()->count(), 3);
        QCOMPARE(series.books()->get(0).value(u"bookId"_s).toInt(), m_first);
        QCOMPARE(series.property("totalCount").toInt(), 4);
        const QVariantList gaps = series.property("gaps").toList();
        QCOMPARE(gaps.size(), 1);
        QCOMPARE(gaps.first().toMap().value(u"sequence"_s).toInt(), 3);
    }

    void theEndOfABookOffersOrPlaysTheNextOne()
    {
        app::RecommendationService &service = m_context->recommendations();
        recommend::EndOfBookState state;
        QCOMPARE(service.series(BookId(m_first), state)->navigation.endOfBookAction,
                 recommend::EndOfBookAction::OfferNext); // autoplay is off by default
        QVERIFY(m_context->settings().setValue(u"series/autoplayNext"_s, true));
        QCOMPARE(service.series(BookId(m_first), state)->navigation.endOfBookAction,
                 recommend::EndOfBookAction::AutoplayNext);
        state.sleepTimerActive = true; // ADR-021: never under a sleep timer
        QCOMPARE(service.series(BookId(m_first), state)->navigation.endOfBookAction,
                 recommend::EndOfBookAction::OfferNext);

        // The player acts on it when the controller reports the end.
        app::PlayerBackend *player = m_context->playerBackend();
        QSignalSpy finished(player, &app::PlayerBackend::bookFinished);
        Q_EMIT m_context->player().bookFinished(BookId(m_first));
        QCOMPARE(finished.count(), 1);
        QTRY_COMPARE(player->bookId(), m_second);
        player->pause();

        QVERIFY(m_context->settings().setValue(u"series/autoplayNext"_s, false));
        QVERIFY(player->loadBook(BookId(m_first)));
        const int notices = m_context->appBackend()->notices()->count();
        Q_EMIT m_context->player().bookFinished(BookId(m_first));
        QCOMPARE(m_context->appBackend()->notices()->count(), notices + 1);
        const QVariantMap offer = m_context->appBackend()->notices()->get(
            m_context->appBackend()->notices()->count() - 1);
        QCOMPARE(offer.value(u"actionLabel"_s).toString(), u"Play"_s);
        QCOMPARE(player->bookId(), m_first); // offered, not started
    }

    void recommendationsFollowWhatWasHeard()
    {
        m_context->libraryBackend()->markFinished(m_first);
        app::RecommendationsBackend *recommendations = m_context->recommendationsBackend();
        recommendations->refresh();
        QTRY_VERIFY_WITH_TIMEOUT(recommendations->forYou()->count() > 0, TimeoutMs);
        QVERIFY(recommendations->personalised());
        const QVariantMap first = recommendations->forYou()->get(0);
        QCOMPARE(first.value(u"bookId"_s).toInt(), m_second); // the started series goes on
        QVERIFY(!first.value(u"reasonText"_s).toString().isEmpty());
        QTRY_VERIFY(recommendations->upNextInSeries()->count() > 0);
        QCOMPARE(recommendations->upNextInSeries()->get(0).value(u"bookId"_s).toInt(), m_second);

        app::SimilarBooks similar;
        similar.setProperty("bookId", m_first);
        QVERIFY(similar.count() > 0);

        recommendations->dismiss({}, first.value(u"bookKey"_s).toString());
        for (const QVariantMap &row : recommendations->forYou()->rows())
            QVERIFY(row.value(u"bookId"_s).toInt() != m_second);
    }

    void aSampledBookKeepsItsPlaceButStaysNotStarted()
    {
        // LR-RES-8: under ten seconds heard the book is not started (and not
        // on Continue listening), but its place is kept and offered.
        Progress p;
        p.bookId = BookId(m_fourth);
        p.positionMs = 1500; // a seek, less than ten seconds heard
        QVERIFY(m_context->progress().save(p));
        QCOMPARE(m_context->progress().load(BookId(m_fourth)).value()->status,
                 ReadingStatus::NotStarted);
        app::BookDetails details;
        details.setBookId(m_fourth);
        details.refresh();
        QCOMPARE(details.property("readingStatus").toInt(),
                 int(app::qmlenums::ReadingStatus::NotStarted));
        QCOMPARE(details.property("positionMs").toDouble(), 1500.0);
    }

    void removedBooksKeepTheirHistory()
    {
        app::BookListModel books;
        books.rebuildNow();
        QCOMPARE(books.count(), 3);
        m_context->libraryBackend()->removeBook(m_fourth, false);
        books.rebuildNow();
        QCOMPARE(books.count(), 2);
        QCOMPARE(m_context->books().listBinned().value().size(), 1);
        QCOMPARE(m_context->progress().load(BookId(m_fourth)).value()->positionMs, qint64(1500));

        app::AppBackend *app = m_context->appBackend();
        const QVariantMap notice = app->notices()->get(app->notices()->count() - 1);
        QCOMPARE(notice.value(u"actionLabel"_s).toString(), u"Undo"_s);
        app->triggerNoticeAction(notice.value(u"noticeId"_s).toInt());
        books.rebuildNow();
        QCOMPARE(books.count(), 3);
    }

    void peopleAndFacetsListTheLibrary()
    {
        namespace Facet = app::qmlenums::FacetKind;
        auto facetRow = [](app::RoleListModel &model, const QString &name) {
            for (const QVariantMap &row : model.rows()) {
                if (row.value(u"name"_s).toString() == name)
                    return row;
            }
            return QVariantMap();
        };
        // QA-5: facets for every kind, with counts.
        app::FacetModel authors;
        authors.setProperty("kind", int(Facet::Authors));
        const QVariantMap austen = facetRow(authors, u"Jane Austen"_s);
        QVERIFY(austen.value(u"bookCount"_s).toInt() >= 1);
        app::FacetModel narrators;
        narrators.setProperty("kind", int(Facet::Narrators));
        const QVariantMap savage = facetRow(narrators, u"Karen Savage"_s);
        QVERIFY(savage.value(u"bookCount"_s).toInt() >= 1);
        app::FacetModel series;
        series.setProperty("kind", int(Facet::Series));
        QCOMPARE(facetRow(series, u"Test Series"_s).value(u"bookCount"_s).toInt(), 3);

        // QA-4: the person page lists the person's books.
        app::PersonDetails person;
        person.setPersonId(austen.value(u"facetId"_s).toInt());
        QCOMPARE(person.property("name").toString(), u"Jane Austen"_s);
        QCOMPARE(person.written()->count(), austen.value(u"bookCount"_s).toInt());
        app::PersonDetails reader;
        reader.setPersonId(savage.value(u"facetId"_s).toInt());
        QCOMPARE(reader.narrated()->count(), savage.value(u"bookCount"_s).toInt());

        // Facet and source filters narrow the list; count is the filtered count (QA-21).
        app::BookListModel books;
        books.setProperty("facetKind", int(Facet::Authors));
        books.setProperty("facetValue", u"Jane Austen"_s);
        books.rebuildNow();
        QCOMPARE(books.property("count").toInt(), austen.value(u"bookCount"_s).toInt());
        books.setProperty("facetKind", int(Facet::Series));
        books.setProperty("facetValue", u"Test Series"_s);
        books.rebuildNow();
        QCOMPARE(books.property("count").toInt(), 3);
        books.setProperty("facetKind", -1);
        books.setProperty("sourceFilter", 1);
        books.rebuildNow();
        QCOMPARE(books.property("count").toInt(), 0); // nothing downloaded
        books.setProperty("sourceFilter", 0);
        books.rebuildNow();
        QCOMPARE(books.property("count").toInt(), 3);
        books.setProperty("sourceFilter", -1);
        books.setProperty("filterText", u"savage"_s);
        books.rebuildNow();
        QCOMPARE(books.property("count").toInt(), savage.value(u"bookCount"_s).toInt());
    }

    void catalogueRequestsWaitForTheListener()
    {
        // A fresh install opening Home, playing and ranking asked nothing (ADR-018)…
        QCOMPARE(m_http->requests().size(), 0);
        QVERIFY(!m_context->recommendations().catalogueAllowed());
        // …and opening the catalogue allows candidates from it.
        m_context->recommendations().allowCatalogue();
        QTRY_VERIFY_WITH_TIMEOUT(m_http->requests().size() > 0, TimeoutMs);
    }
};

QTEST_MAIN(RecommendTest)
#include "tst_recommend.moc"
