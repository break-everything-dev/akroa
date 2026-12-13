// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/FakeHttpClient.h>
#include <dogear/catalog/HtmlText.h>
#include <dogear/catalog/LibriVoxProvider.h>

#include "Parse.h"

#include <QFile>
#include <QTest>
#include <QUrlQuery>

#include <optional>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

QByteArray fixture(const char *name)
{
    QFile file(QString::fromUtf8(DOGEAR_FIXTURES_DIR "/catalog/") + QString::fromUtf8(name));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("missing fixture %s", name);
    return file.readAll();
}

FakeResponse answer(const QByteArray &body, int status = 200)
{
    FakeResponse r;
    r.statusCode = status;
    r.body = body;
    return r;
}

template <typename T>
struct Capture {
    std::optional<Result<T>> value;
    std::function<void(const Result<T> &)> callback()
    {
        return [this](const Result<T> &r) { value = r; };
    }
};

QString queryValue(const QUrl &url, const QString &key)
{
    return QUrlQuery(url).queryItemValue(key, QUrl::FullyDecoded);
}

const QUrl AudiobooksUrl(u"https://librivox.org/api/feed/audiobooks"_s);

} // namespace

class TestLibriVox : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesExtendedSingleBook()
    {
        const Result<CatalogPage> page = LibriVoxProvider::parseBooksPage(
            fixture("librivox_audiobook_single_extended.json"), 200, 0, 50);
        QVERIFY(page.ok());
        QCOMPARE(page->books.size(), 1);
        QVERIFY(!page->hasMore);
        const CatalogBook &book = page->books.first();
        QCOMPARE(book.provider, u"librivox"_s);
        QCOMPARE(book.id, u"52"_s);
        QCOMPARE(book.title, u"Letters of Two Brides"_s);
        QCOMPARE(book.durationMs, 32960LL * 1000);
        QCOMPARE(book.copyrightYear, u"1902"_s);
        QCOMPARE(book.archiveIdentifier, u"letters_brides_0709_librivox"_s);
        QVERIFY(!book.description.contains(u'<'));
        QVERIFY(book.description.contains(u"\n\n"_s));
        QCOMPARE(book.authors.size(), 1);
        QCOMPARE(book.authors.first().firstName, u"Honoré de"_s);
        QCOMPARE(book.authors.first().displayName(), u"Honoré de Balzac"_s);
        QCOMPARE(book.authors.first().links.first().url, QUrl(u"https://librivox.org/author/86"_s));
        QCOMPARE(book.translators.first().deathText, u"fl.1899"_s);
        QCOMPARE(book.genres, QStringList{u"Epistolary Fiction"_s});
        QCOMPARE(book.sectionCount, 3);
        QCOMPARE(book.sections.at(0).index, 0);
        QCOMPARE(book.sections.at(0).number, 1);
        QCOMPARE(book.sections.at(0).durationMs, 1764LL * 1000);
        QCOMPARE(book.sections.at(0).fileName, u"letters_of_two_brides_01_debalzac_64kb.mp3"_s);
        QCOMPARE(book.sections.at(0).streamUrl.host(), u"www.archive.org"_s);
        QCOMPARE(book.sections.at(0).readers.first().displayName,
                 u"Example Reader One (1900-2000)"_s);
        QCOMPARE(book.wholeBookZipUrl.toString(QUrl::FullyEncoded),
                 u"https://archive.org/compress/letters_brides_0709_librivox/"
                 "formats=64KBPS%20MP3&file=/letters_brides_0709_librivox.zip"_s);
        QCOMPARE(
            book.coverUrl.toString(),
            u"https://www.archive.org/download/LibrivoxCdCoverArt12/Letters_Two_Brides_1110.jpg"_s);
        QCOMPARE(book.externalIds.value(u"librivox"_s), u"52"_s);
        QCOMPARE(book.externalIds.value(u"ia"_s), u"letters_brides_0709_librivox"_s);
        QCOMPARE(book.externalIds.value(u"gutenberg"_s), u"1941"_s);

        // url_project is empty here: no Wikipedia link.
        QCOMPARE(book.links.size(), 3);
        QCOMPARE(book.links.at(0).kind, LinkKind::LibriVox);
        QCOMPARE(book.links.at(1).kind, LinkKind::InternetArchive);
        QCOMPARE(book.links.at(1).url,
                 QUrl(u"https://archive.org/details/letters_brides_0709_librivox"_s));
        QCOMPARE(book.links.at(2).kind, LinkKind::TextSource);
        QCOMPARE(book.links.at(2).label, u"Project Gutenberg"_s);
    }

    void sortsSectionsByNumberAndCountsThem()
    {
        const QByteArray json =
            R"({"books":[{"id":47,"title":"T","url_librivox":"https://librivox.org/t/",)"
            R"("url_zip_file":"https://archive.org/compress/t_librivox/formats=64KBPS MP3&file=/t_librivox.zip",)"
            R"("totaltime":"03:46:36","totaltimesecs":"0","sections":[)"
            R"({"id":"9","section_number":"2","title":"Two ","listen_url":"https://www.archive.org/download/t_librivox/b_64kb.mp3","playtime":"0"},)"
            R"({"id":"8","section_number":"0","title":"Preface","listen_url":"https://www.archive.org/download/t_librivox/a_64kb.mp3","playtime":"60"}]}]})";
        const Result<CatalogPage> page = LibriVoxProvider::parseBooksPage(json, 200, 0, 50);
        QVERIFY(page.ok());
        QCOMPARE(page->books.size(), 1);
        const CatalogBook &book = page->books.first();
        QCOMPARE(book.id, u"47"_s);                                    // numeric id accepted
        QCOMPARE(book.durationMs, ((3 * 60 + 46) * 60 + 36) * 1000LL); // from totaltime
        QCOMPARE(book.sections.at(0).number, 0);
        QCOMPARE(book.sections.at(0).title, u"Preface"_s);
        QCOMPARE(book.sections.at(1).title, u"Two"_s);
        QCOMPARE(book.sections.at(1).durationMs, -1);
        QCOMPARE(book.archiveIdentifier, u"t_librivox"_s); // recovered from the ZIP URL
    }

    void parsesSearchPageAndSignalsTheEnd()
    {
        const QByteArray json = fixture("librivox_audiobooks_search.json");
        const Result<CatalogPage> last = LibriVoxProvider::parseBooksPage(json, 200, 0, 50);
        QVERIFY(last.ok());
        QCOMPARE(last->books.size(), 3);
        QVERIFY(!last->hasMore);
        QVERIFY(last->nextCursor.isEmpty());

        const Result<CatalogPage> full = LibriVoxProvider::parseBooksPage(json, 200, 6, 3);
        QVERIFY(full->hasMore);
        QCOMPARE(full->nextCursor, u"9"_s);

        const CatalogBook &various = last->books.at(0);
        QCOMPARE(various.authors.first().lastName, u"Various"_s);
        QVERIFY(various.authors.first().links.isEmpty());
        QCOMPARE(various.durationMs, 38000LL * 1000);
        QCOMPARE(various.sectionCount, 23);
        QVERIFY(various.sections.isEmpty());
        QCOMPARE(various.description,
                 u"In this collection of Russian stories, editor and compiler Thomas Seltzer "
                 "selects from a range of the best examples of[TRIMMED]"_s);
        const CatalogBook &bestMan = last->books.at(2);
        QVERIFY(std::none_of(bestMan.links.cbegin(), bestMan.links.cend(),
                             [](const Link &l) { return l.kind == LinkKind::TextSource; }));
        // Cover falls back to the IA thumbnail service without coverart fields.
        QCOMPARE(bestMan.coverThumbnailUrl,
                 QUrl(u"https://archive.org/services/img/best_man_1009_librivox"_s));
    }

    void noResultsIsAnEmptyLastPage()
    {
        const Result<CatalogPage> page =
            LibriVoxProvider::parseBooksPage(fixture("librivox_no_results.json"), 404, 100, 50);
        QVERIFY(page.ok());
        QVERIFY(page->books.isEmpty());
        QVERIFY(!page->hasMore);
    }

    void reportsOtherFailures()
    {
        QCOMPARE(LibriVoxProvider::parseBooksPage("<html>gone</html>", 404, 0, 50).error().code,
                 ErrorCode::Network);
        QCOMPARE(LibriVoxProvider::parseBooksPage(R"({"error":"Too many records requested."})", 400,
                                                  0, 600)
                     .error()
                     .code,
                 ErrorCode::InvalidArgument);
        QCOMPARE(LibriVoxProvider::parseBooksPage("{not json", 200, 0, 50).error().code,
                 ErrorCode::Parse);
    }

    void filtersUnfinishedProjectsButPagesOnRawCount()
    {
        const QByteArray json =
            R"({"books":[)"
            R"({"id":"1","title":"Done","url_librivox":"https://librivox.org/a/","url_zip_file":"https://archive.org/compress/a/x.zip","totaltimesecs":100},)"
            R"({"id":"2","title":"In progress","url_librivox":"","url_zip_file":"","totaltimesecs":0},)"
            R"({"id":"3","title":"No audio yet","url_librivox":"https://librivox.org/c/","url_zip_file":"https://archive.org/compress/c/x.zip","totaltimesecs":50,"sections":[{"id":"1","section_number":"1","listen_url":""}]}]})";
        const Result<CatalogPage> page = LibriVoxProvider::parseBooksPage(json, 200, 0, 3);
        QVERIFY(page.ok());
        QCOMPARE(page->books.size(), 1);
        QCOMPARE(page->books.first().id, u"1"_s);
        QVERIFY(page->hasMore); // three raw results filled the page
        QCOMPARE(page->nextCursor, u"3"_s);
    }

    void labelsUrlProjectByHost()
    {
        const QByteArray json =
            R"({"books":[)"
            R"({"id":"47","url_project":"https://en.wikipedia.org/wiki/Count_of_Monte_Cristo","url_librivox":"https://librivox.org/x/","url_zip_file":"https://archive.org/compress/c/x.zip","totaltimesecs":1},)"
            R"({"id":"48","url_project":"https://forum.librivox.org/viewtopic.php?t=1","url_librivox":"https://librivox.org/y/","url_zip_file":"https://archive.org/compress/d/x.zip","totaltimesecs":1}]})";
        const Result<CatalogPage> page = LibriVoxProvider::parseBooksPage(json, 200, 0, 50);
        QCOMPARE(page->books.at(0).links.first().kind, LinkKind::Wikipedia);
        QCOMPARE(page->books.at(0).links.first().url.path(), u"/wiki/Count_of_Monte_Cristo"_s);
        QCOMPARE(page->books.at(1).links.first().kind, LinkKind::Other);
    }

    void parsesAuthors()
    {
        const Result<QList<CatalogAuthor>> authors =
            LibriVoxProvider::parseAuthors(fixture("librivox_authors.json"), 200);
        QVERIFY(authors.ok());
        QCOMPARE(authors->size(), 1);
        QCOMPARE(authors->first().id, u"155"_s);
        QCOMPARE(authors->first().displayName(), u"Jane Austen"_s);
        QCOMPARE(authors->first().birthText, u"1775"_s);
        QCOMPARE(authors->first().externalIds.value(u"librivox"_s), u"155"_s);
    }

    void buildsQueryUrls()
    {
        const LibriVoxConfig config;
        CatalogQuery title;
        title.text = u" best "_s;
        const QUrl t = LibriVoxProvider::searchUrl(config, title, 100, 50).value();
        QCOMPARE(t.adjusted(QUrl::RemoveQuery), AudiobooksUrl);
        QCOMPARE(queryValue(t, u"title"_s), u"^best"_s);
        QCOMPARE(queryValue(t, u"format"_s), u"json"_s);
        QCOMPARE(queryValue(t, u"limit"_s), u"50"_s);
        QCOMPARE(queryValue(t, u"offset"_s), u"100"_s);

        CatalogQuery genre;
        genre.kind = CatalogQuery::Kind::Genre;
        genre.text = u"Action & Adventure Fiction"_s;
        const QUrl g = LibriVoxProvider::searchUrl(config, genre, 0, 9999).value();
        QVERIFY(g.toString(QUrl::FullyEncoded).contains(u"Action%20%26%20Adventure%20Fiction"_s));
        QCOMPARE(queryValue(g, u"genre"_s), u"Action & Adventure Fiction"_s);
        QCOMPARE(queryValue(g, u"limit"_s), u"500"_s);

        CatalogQuery author;
        author.kind = CatalogQuery::Kind::Author;
        author.text = u"Austen"_s;
        QCOMPARE(
            queryValue(LibriVoxProvider::searchUrl(config, author, 0, 10).value(), u"author"_s),
            u"Austen"_s);

        CatalogQuery newest;
        newest.kind = CatalogQuery::Kind::Newest;
        QCOMPARE(
            queryValue(LibriVoxProvider::searchUrl(config, newest, 0, 10).value(), u"sort_order"_s),
            u"desc"_s);

        CatalogQuery language;
        language.kind = CatalogQuery::Kind::Language;
        language.text = u"French"_s;
        QCOMPARE(LibriVoxProvider::searchUrl(config, language, 0, 10).error().code,
                 ErrorCode::Unsupported);
        CatalogQuery empty;
        QCOMPARE(LibriVoxProvider::searchUrl(config, empty, 0, 10).error().code,
                 ErrorCode::InvalidArgument);

        const QUrl detail = LibriVoxProvider::detailUrl(config, u"52"_s);
        QCOMPARE(queryValue(detail, u"id"_s), u"52"_s);
        QCOMPARE(queryValue(detail, u"extended"_s), u"1"_s);
    }

    void convertsHtmlToText()
    {
        QCOMPARE(
            htmlToPlainText(u"<p>Letters &amp; <i>brides</i></p><p>Second&nbsp;para&#233;&#x41;</p>"
                            "line<br/>break <a href=\"x\">link</a> &bogus; a&b"_s),
            u"Letters & brides\n\nSecond paraéA\nline\nbreak link &bogus; a&b"_s);
        QCOMPARE(htmlToPlainText(u"x<script>alert(1)</script>y<style>p{}</style>  z"_s), u"xy z"_s);
        QCOMPARE(htmlToPlainText(u"  <br /><br />only<br /><br /><br />  "_s), u"only"_s);
        QCOMPARE(htmlToPlainText(u"broken <b"_s), u"broken"_s);
    }

    void parsesDurations()
    {
        QCOMPARE(parse::durationTextToMs(u"9:09:20"_s), 32960LL * 1000);
        QCOMPARE(parse::durationTextToMs(u"0:15:30"_s), 930LL * 1000);
        QCOMPARE(parse::durationTextToMs(u"29:24"_s), 1764LL * 1000);
        QCOMPARE(parse::durationTextToMs(u"1764.5"_s), 1764500LL);
        QCOMPARE(parse::durationTextToMs(QString()), -1LL);
        QCOMPARE(parse::durationTextToMs(u"abc"_s), -1LL);
    }

    void searchesThroughTheHttpSeam()
    {
        FakeHttpClient http;
        http.setResponse(AudiobooksUrl, answer(fixture("librivox_audiobooks_search.json")));
        LibriVoxConfig config;
        config.minRequestIntervalMs = 0;
        LibriVoxProvider provider(http, config);
        QVERIFY(provider.capabilities().testFlag(CatalogCapability::TitlePrefixSearch));
        QVERIFY(!provider.capabilities().testFlag(CatalogCapability::BrowseLanguage));

        CatalogQuery query;
        query.text = u"best"_s;
        query.pageSize = 3;
        Capture<CatalogPage> page;
        provider.search(query, this, page.callback());
        QVERIFY(!page.value); // never synchronous
        QTRY_VERIFY(page.value.has_value());
        QVERIFY(page.value->ok());
        QCOMPARE(page.value->value().books.size(), 3);
        QVERIFY(page.value->value().hasMore);

        http.setResponse(AudiobooksUrl, answer(fixture("librivox_no_results.json"), 404));
        query.cursor = page.value->value().nextCursor;
        Capture<CatalogPage> next;
        provider.search(query, this, next.callback());
        QTRY_VERIFY(next.value.has_value());
        QVERIFY(next.value->ok());
        QVERIFY(next.value->value().books.isEmpty());
        QVERIFY(!next.value->value().hasMore);
        QCOMPARE(queryValue(http.requests().last().url, u"offset"_s), u"3"_s);
        QCOMPARE(http.requests().size(), 2);
    }

    void detailAndArtefactsPreferTheStoredZip()
    {
        FakeHttpClient http;
        http.setResponse(AudiobooksUrl, answer(fixture("librivox_audiobook_single_extended.json")));
        http.setResponse(QUrl(u"https://archive.org/metadata/letters_brides_0709_librivox"_s),
                         answer(fixture("ia_metadata_item.json")));
        LibriVoxConfig config;
        config.minRequestIntervalMs = 0;
        LibriVoxProvider provider(http, config);

        Capture<CatalogBook> detail;
        provider.bookDetail(u"52"_s, this, detail.callback());
        QTRY_VERIFY(detail.value.has_value());
        QVERIFY(detail.value->ok());
        const CatalogBook book = detail.value->value();
        QCOMPARE(book.sections.size(), 3);

        Capture<QList<CatalogArtefact>> artefacts;
        provider.downloadArtefacts(book, this, artefacts.callback());
        QTRY_VERIFY(artefacts.value.has_value());
        QVERIFY(artefacts.value->ok());
        const QList<CatalogArtefact> list = artefacts.value->value();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).sizeBytes, 263949903);
        QCOMPARE(list.at(0).md5, QByteArray("d5dda17b95a7b6e84c94ff5d1bf636b8"));
        QCOMPARE(list.at(1).url, book.wholeBookZipUrl);
        QCOMPARE(list.at(1).estimatedSizeBytes,
                 32960LL * LibriVoxProvider::ZipBytesPerSecondOfAudio);
    }

    void artefactsFallBackWhenArchiveIsUnreachable()
    {
        FakeHttpClient http; // no route for the IA metadata: transport error
        LibriVoxConfig config;
        config.minRequestIntervalMs = 0;
        LibriVoxProvider provider(http, config);
        const CatalogBook book =
            LibriVoxProvider::parseBooksPage(fixture("librivox_audiobooks_search.json"), 200, 0, 50)
                ->books.first();
        Capture<QList<CatalogArtefact>> artefacts;
        provider.downloadArtefacts(book, this, artefacts.callback());
        QTRY_VERIFY(artefacts.value.has_value());
        QCOMPARE(artefacts.value->value().size(), 1);
        QCOMPARE(artefacts.value->value().first().resumable, Knowledge::Unknown);
        QVERIFY(artefacts.value->value().first().md5.isEmpty());
    }

    void cancelReportsCancelled()
    {
        FakeHttpClient http;
        FakeResponse hang = answer(fixture("librivox_audiobooks_search.json"));
        hang.stallAfterBytes = 10;
        http.setResponse(AudiobooksUrl, hang);
        LibriVoxConfig config;
        config.minRequestIntervalMs = 0;
        LibriVoxProvider provider(http, config);
        CatalogQuery query;
        query.text = u"best"_s;
        Capture<CatalogPage> page;
        const RequestId id = provider.search(query, this, page.callback());
        QVERIFY(id != 0);
        provider.cancel(id);
        QTRY_VERIFY(page.value.has_value());
        QCOMPARE(page.value->error().code, ErrorCode::Cancelled);
    }

    void honoursTooManyRequests()
    {
        FakeHttpClient http;
        FakeResponse limited = answer(QByteArray(), 429);
        limited.headers.emplaceBack("Retry-After", "120");
        http.setResponse(AudiobooksUrl, limited);
        LibriVoxConfig config;
        config.minRequestIntervalMs = 0;
        LibriVoxProvider provider(http, config);
        CatalogQuery query;
        query.text = u"best"_s;
        Capture<CatalogPage> first;
        provider.search(query, this, first.callback());
        QTRY_VERIFY(first.value.has_value());
        QCOMPARE(first.value->error().code, ErrorCode::Network);
        QVERIFY(first.value->error().message.contains(u"120"_s));

        Capture<CatalogPage> second; // held back by Retry-After: no new request goes out
        provider.search(query, this, second.callback());
        QCoreApplication::processEvents();
        QCOMPARE(http.requests().size(), 1);
        QVERIFY(!second.value.has_value());
    }
};

QTEST_GUILESS_MAIN(TestLibriVox)
#include "tst_librivox.moc"
