// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/FakeHttpClient.h>
#include <dogear/catalog/InternetArchiveResolver.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <optional>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

const QUrl ArchiveBase(u"https://archive.org/"_s);
const QString Identifier = u"letters_brides_0709_librivox"_s;

QByteArray metadataFixture()
{
    QFile file(QString::fromUtf8(DOGEAR_FIXTURES_DIR "/catalog/ia_metadata_item.json"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("missing fixture");
    return file.readAll();
}

QByteArray withoutStoredZip()
{
    QJsonObject root = QJsonDocument::fromJson(metadataFixture()).object();
    QJsonArray kept;
    const QJsonArray files = root.value(u"files"_s).toArray();
    for (const QJsonValue &file : files) {
        if (file.toObject().value(u"format"_s).toString() != u"ZIP"_s)
            kept.append(file);
    }
    root.insert(u"files"_s, kept);
    return QJsonDocument(root).toJson();
}

CatalogArtefact compressFallback()
{
    return InternetArchiveResolver::compressArtefact(ArchiveBase, Identifier, QUrl(), 1000);
}

} // namespace

class TestInternetArchive : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesItemMetadata()
    {
        const Result<ArchiveItem> item = InternetArchiveResolver::parseMetadata(metadataFixture());
        QVERIFY(item.ok());
        QCOMPARE(item->identifier, Identifier);
        QCOMPARE(item->title, u"Letters of Two Brides"_s);
        QCOMPARE(item->creators, QStringList{u"Honore de Balzac"_s});
        QVERIFY(item->subjects.contains(u"balzac"_s));
        QVERIFY(item->subjects.contains(u"librivox"_s));
        QCOMPARE(item->collections.size(), 2);
        QCOMPARE(item->callNumber, u"52"_s);
        QCOMPARE(item->lastUpdatedSecs, 1775175258);
        QVERIFY(item->isDownloadable);
        QCOMPARE(item->files.size(), 10);

        const auto byName = [&](const QString &name) {
            for (const ArchiveFile &f : item->files) {
                if (f.name == name)
                    return f;
            }
            return ArchiveFile{};
        };
        const ArchiveFile mp3 = byName(u"letters_of_two_brides_01_debalzac_64kb.mp3"_s);
        QCOMPARE(mp3.durationMs, (29 * 60 + 24) * 1000LL); // "mm:ss"
        QCOMPARE(mp3.sizeBytes, 14115653);
        QCOMPARE(mp3.crc32, QByteArray("74a80ebf"));
        QCOMPARE(byName(u"letters_of_two_brides_01_debalzac.mp3"_s).durationMs, 1764500); // decimal
        QCOMPARE(byName(u"letters_brides_0709_librivox_files.xml"_s).sizeBytes, -1);
    }

    void acceptsArraysAndRejectsMissingItems()
    {
        const QByteArray json =
            R"({"metadata":{"identifier":"x","creator":["A","B"],"subject":["one; two","three"],)"
            R"("collection":"librivoxaudio"},"files":[],"nodownload":true})";
        const Result<ArchiveItem> item = InternetArchiveResolver::parseMetadata(json);
        QVERIFY(item.ok());
        QCOMPARE(item->creators, (QStringList{u"A"_s, u"B"_s}));
        QCOMPARE(item->subjects, (QStringList{u"one"_s, u"two"_s, u"three"_s}));
        QCOMPARE(item->collections, QStringList{u"librivoxaudio"_s});
        QVERIFY(!item->isDownloadable);

        QCOMPARE(InternetArchiveResolver::parseMetadata("[]").error().code, ErrorCode::NotFound);
        QCOMPARE(InternetArchiveResolver::parseMetadata("{oops").error().code, ErrorCode::Parse);
    }

    void prefersTheStoredZip()
    {
        const ArchiveItem item = InternetArchiveResolver::parseMetadata(metadataFixture()).value();
        const QList<CatalogArtefact> list =
            InternetArchiveResolver::bookArtefacts(item, ArchiveBase, compressFallback());
        QCOMPARE(list.size(), 2);
        const CatalogArtefact &stored = list.first();
        QCOMPARE(stored.url.toString(),
                 u"https://archive.org/download/letters_brides_0709_librivox/"
                 "letters_brides_0709_librivox_64kb_mp3.zip"_s);
        QCOMPARE(stored.fileName, u"letters_brides_0709_librivox_64kb_mp3.zip"_s);
        QCOMPARE(stored.sizeBytes, 263949903);
        QCOMPARE(stored.md5, QByteArray("d5dda17b95a7b6e84c94ff5d1bf636b8"));
        QCOMPARE(stored.resumable, Knowledge::Yes);
        QCOMPARE(stored.deterministic, Knowledge::Yes);
    }

    void fallsBackToTheOnTheFlyZip()
    {
        const ArchiveItem item = InternetArchiveResolver::parseMetadata(withoutStoredZip()).value();
        const QList<CatalogArtefact> list =
            InternetArchiveResolver::bookArtefacts(item, ArchiveBase, compressFallback());
        QCOMPARE(list.size(), 1);
        const CatalogArtefact &zip = list.first();
        QCOMPARE(zip.url.toString(QUrl::FullyEncoded),
                 u"https://archive.org/compress/letters_brides_0709_librivox/"
                 "formats=64KBPS%20MP3&file=/letters_brides_0709_librivox.zip"_s);
        QCOMPARE(zip.sizeBytes, -1);
        QVERIFY(zip.md5.isEmpty());
        QCOMPARE(zip.resumable, Knowledge::Unknown);
        QCOMPARE(zip.estimatedSizeBytes, 1000);
    }

    void findsIdentifiersInUrls()
    {
        QCOMPARE(InternetArchiveResolver::identifierFromUrl(
                     QUrl(u"https://www.archive.org/details/count_monte_cristo_0711_librivox"_s)),
                 u"count_monte_cristo_0711_librivox"_s);
        QCOMPARE(InternetArchiveResolver::identifierFromUrl(
                     QUrl(u"https://www.archive.org/download/a_librivox/x_64kb.mp3"_s)),
                 u"a_librivox"_s);
        QCOMPARE(
            InternetArchiveResolver::identifierFromUrl(QUrl(u"https://example.org/details/a"_s)),
            QString());
    }

    void fetchesThroughTheHttpSeam()
    {
        FakeHttpClient http;
        FakeResponse response;
        response.body = metadataFixture();
        http.setResponse(InternetArchiveResolver::metadataUrl(ArchiveBase, Identifier), response);
        InternetArchiveResolver resolver(http);
        std::optional<Result<ArchiveItem>> result;
        resolver.fetchItem(Identifier, this, [&](const Result<ArchiveItem> &r) { result = r; });
        QTRY_VERIFY(result.has_value());
        QVERIFY(result->ok());
        QCOMPARE(result->value().callNumber, u"52"_s);
        QCOMPARE(http.requests().first().url.toString(),
                 u"https://archive.org/metadata/letters_brides_0709_librivox"_s);
    }
};

QTEST_GUILESS_MAIN(TestInternetArchive)
#include "tst_internetarchive.moc"
