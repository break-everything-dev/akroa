// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/FakeHttpClient.h>
#include <dogear/catalog/LinkResolver.h>

#include <QTest>
#include <QUrlQuery>

#include <optional>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

// A synthetic entity in the shape of Special:EntityData/{QID}.json.
const QByteArray EntityJson =
    R"({"entities":{"Q9711":{"id":"Q9711",)"
    R"("labels":{"en":{"language":"en","value":"Honoré de Balzac"}},)"
    R"("sitelinks":{)"
    R"("enwiki":{"site":"enwiki","title":"Honoré de Balzac","url":"https://en.wikipedia.org/wiki/Honor%C3%A9_de_Balzac"},)"
    R"("frwiki":{"site":"frwiki","title":"Honoré de Balzac"},)"
    R"("commonswiki":{"site":"commonswiki","title":"Category:Honoré de Balzac"}},)"
    R"("claims":{)"
    R"("P856":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"https://example.org/balzac","type":"string"}},"rank":"normal"}],)"
    R"("P2002":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"old_handle","type":"string"}},"rank":"deprecated"},)"
    R"({"mainsnak":{"snaktype":"value","datavalue":{"value":"balzac_x","type":"string"}},"rank":"normal"}],)"
    R"("P2013":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"closed.page","type":"string"}},"rank":"normal",)"
    R"("qualifiers":{"P582":[{"snaktype":"value"}]}}],)"
    R"("P2003":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"balzac.ig","type":"string"}},"rank":"normal"}],)"
    R"("P2397":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"UCabc123","type":"string"}},"rank":"normal"}],)"
    R"("P4033":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"balzac@mastodon.example","type":"string"}},"rank":"normal"}],)"
    R"("P2963":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"9097","type":"string"}},"rank":"normal"}],)"
    R"("P648":[{"mainsnak":{"snaktype":"novalue"},"rank":"normal"},)"
    R"({"mainsnak":{"snaktype":"value","datavalue":{"value":"OL1A","type":"string"}},"rank":"normal"},)"
    R"({"mainsnak":{"snaktype":"value","datavalue":{"value":"OL26303A","type":"string"}},"rank":"preferred"}],)"
    R"("P1899":[{"mainsnak":{"snaktype":"value","datavalue":{"value":"86","type":"string"}},"rank":"normal"}])"
    R"(}}}})";

const QByteArray OneHit =
    R"({"batchcomplete":"","query":{"searchinfo":{"totalhits":1},"search":[{"ns":0,"title":"Q9711","pageid":1}]}})";
const QByteArray TwoHits = R"({"query":{"search":[{"ns":0,"title":"Q1"},{"ns":0,"title":"Q2"}]}})";

QString url(const EntityLinks &links, LinkKind kind)
{
    for (const Link &l : links.links) {
        if (l.kind == kind)
            return l.url.toString(QUrl::FullyEncoded);
    }
    return {};
}

FakeResponse answer(const QByteArray &body)
{
    FakeResponse r;
    r.body = body;
    return r;
}

LinkResolverConfig allowed()
{
    LinkResolverConfig config;
    config.thirdPartyLookupsAllowed = true;
    return config;
}

} // namespace

class TestLinkResolver : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void buildsLinksFromAnIdentifiedEntity()
    {
        const Result<EntityLinks> links =
            LinkResolver::linksFromEntityJson(EntityJson, u"Q9711"_s, {u"fr-CA"_s});
        QVERIFY(links.ok());
        QCOMPARE(links->qid, u"Q9711"_s);
        QCOMPARE(links->label, u"Honoré de Balzac"_s);
        QList<LinkKind> kinds;
        for (const Link &l : links->links)
            kinds.append(l.kind);
        const QList<LinkKind> expected{
            LinkKind::Wikipedia,   LinkKind::Wikidata,  LinkKind::Website, LinkKind::LibriVox,
            LinkKind::OpenLibrary, LinkKind::Goodreads, LinkKind::X,       LinkKind::Instagram,
            LinkKind::YouTube,     LinkKind::Mastodon};
        QCOMPARE(kinds, expected); // encyclopaedia and catalogues first; no Facebook (ended)
        QCOMPARE(url(links.value(), LinkKind::Wikipedia),
                 u"https://fr.wikipedia.org/wiki/Honor%C3%A9_de_Balzac"_s);
        QCOMPARE(url(links.value(), LinkKind::Wikidata), u"https://www.wikidata.org/wiki/Q9711"_s);
        QCOMPARE(url(links.value(), LinkKind::Website), u"https://example.org/balzac"_s);
        QCOMPARE(url(links.value(), LinkKind::LibriVox), u"https://librivox.org/author/86"_s);
        QCOMPARE(url(links.value(), LinkKind::OpenLibrary),
                 u"https://openlibrary.org/authors/OL26303A"_s);
        QCOMPARE(url(links.value(), LinkKind::Goodreads),
                 u"https://www.goodreads.com/author/show/9097"_s);
        QCOMPARE(url(links.value(), LinkKind::X),
                 u"https://x.com/balzac_x"_s); // deprecated one skipped
        QCOMPARE(url(links.value(), LinkKind::Instagram),
                 u"https://www.instagram.com/balzac.ig/"_s);
        QCOMPARE(url(links.value(), LinkKind::YouTube),
                 u"https://www.youtube.com/channel/UCabc123"_s);
        QCOMPARE(url(links.value(), LinkKind::Mastodon), u"https://mastodon.example/@balzac"_s);
        QCOMPARE(links->externalIds.value(u"wikidata"_s), u"Q9711"_s);
        QCOMPARE(links->externalIds.value(u"librivox"_s), u"86"_s);
        QCOMPARE(links->externalIds.value(u"openlibrary"_s), u"OL26303A"_s);
    }

    void fallsBackToEnglishWikipedia()
    {
        const Result<EntityLinks> links =
            LinkResolver::linksFromEntityJson(EntityJson, u"Q9711"_s, {u"de"_s});
        QCOMPARE(url(links.value(), LinkKind::Wikipedia),
                 u"https://en.wikipedia.org/wiki/Honor%C3%A9_de_Balzac"_s);
        const Result<EntityLinks> none = LinkResolver::linksFromEntityJson(
            R"({"entities":{"Q1":{"id":"Q1","sitelinks":{"commonswiki":{"title":"x"}}}}})", u"Q1"_s,
            {u"de"_s});
        QCOMPARE(url(none.value(), LinkKind::Wikipedia), QString());
        QCOMPARE(LinkResolver::linksFromEntityJson(
                     R"({"entities":{"Q5":{"id":"Q5","missing":""}}})", u"Q5"_s, {})
                     .error()
                     .code,
                 ErrorCode::NotFound);
    }

    void refusesWithoutOptIn()
    {
        FakeHttpClient http;
        LinkResolver resolver(http); // default: third-party lookups off (ADR-018)
        std::optional<Result<EntityLinks>> result;
        resolver.linksForEntity(u"Q9711"_s, this,
                                [&](const Result<EntityLinks> &r) { result = r; });
        QTRY_VERIFY(result.has_value());
        QCOMPARE(result->error().code, ErrorCode::PermissionDenied);
        std::optional<Result<EntityLinks>> viaAuthor;
        resolver.linksForLibriVoxAuthor(u"86"_s, this,
                                        [&](const Result<EntityLinks> &r) { viaAuthor = r; });
        QTRY_VERIFY(viaAuthor.has_value());
        QCOMPARE(viaAuthor->error().code, ErrorCode::PermissionDenied);
        QVERIFY(http.requests().isEmpty());
    }

    void rejectsMalformedIds()
    {
        FakeHttpClient http;
        LinkResolver resolver(http, allowed());
        std::optional<Result<EntityLinks>> result;
        resolver.linksForEntity(u"Q12 OR 1"_s, this,
                                [&](const Result<EntityLinks> &r) { result = r; });
        QTRY_VERIFY(result.has_value());
        QCOMPARE(result->error().code, ErrorCode::InvalidArgument);
        QVERIFY(http.requests().isEmpty());
    }

    void resolvesALibriVoxAuthorThroughP1899()
    {
        FakeHttpClient http;
        http.setResponse(QUrl(u"https://www.wikidata.org/w/api.php"_s), answer(OneHit));
        http.setResponse(QUrl(u"https://www.wikidata.org/wiki/Special:EntityData/Q9711.json"_s),
                         answer(EntityJson));
        LinkResolver resolver(http, allowed());
        std::optional<Result<EntityLinks>> result;
        resolver.linksForLibriVoxAuthor(u"86"_s, this,
                                        [&](const Result<EntityLinks> &r) { result = r; });
        QTRY_VERIFY(result.has_value());
        QVERIFY(result->ok());
        QCOMPARE(url(result->value(), LinkKind::Wikipedia),
                 u"https://en.wikipedia.org/wiki/Honor%C3%A9_de_Balzac"_s);
        QCOMPARE(http.requests().size(), 2);
        QCOMPARE(QUrlQuery(http.requests().first().url)
                     .queryItemValue(u"srsearch"_s, QUrl::FullyDecoded),
                 u"haswbstatement:P1899=86"_s);
    }

    void ambiguousIdentifiersGiveNoLinks()
    {
        FakeHttpClient http;
        http.setResponse(QUrl(u"https://www.wikidata.org/w/api.php"_s), answer(TwoHits));
        LinkResolver resolver(http, allowed());
        std::optional<Result<EntityLinks>> result;
        resolver.linksForGutenbergEbook(u"1941"_s, this,
                                        [&](const Result<EntityLinks> &r) { result = r; });
        QTRY_VERIFY(result.has_value());
        QCOMPARE(result->error().code, ErrorCode::Conflict);
        QCOMPARE(http.requests().size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestLinkResolver)
#include "tst_linkresolver.moc"
