// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/DownloadManager.h>
#include <dogear/catalog/FakeHttpClient.h>
#include <dogear/core/ports/Clock.h>

#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 PayloadBytes = 300'000;
constexpr qint64 StallBytes = 100'000;
const QUrl SourceUrl(u"https://archive.org/download/book_librivox/book_librivox_64kb_mp3.zip"_s);
const QString FileName = u"book_librivox_64kb_mp3.zip"_s;

class FixedClock final : public Clock
{
public:
    [[nodiscard]] QDateTime nowUtc() const override
    {
        return QDateTime::fromString(u"2026-12-13T12:00:00Z"_s, Qt::ISODate);
    }
};

QByteArray payload()
{
    QByteArray bytes(PayloadBytes, Qt::Uninitialized);
    for (qint64 i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 31 + 7) % 251);
    return bytes;
}

QByteArray md5(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Md5).toHex();
}

FakeResponse serve(const QByteArray &body, bool ranges = true, qint64 stallAfter = -1)
{
    FakeResponse r;
    r.body = body;
    r.acceptsRanges = ranges;
    r.stallAfterBytes = stallAfter;
    return r;
}

DownloadRequest request(const QByteArray &body, QByteArray checksum)
{
    DownloadRequest r;
    r.provider = u"librivox"_s;
    r.bookId = u"52"_s;
    r.artefact.url = SourceUrl;
    r.artefact.fileName = FileName;
    r.artefact.sizeBytes = body.size();
    r.artefact.md5 = std::move(checksum);
    r.artefact.resumable = Knowledge::Yes;
    r.book.provider = u"librivox"_s;
    r.book.id = u"52"_s;
    r.book.title = u"Letters of Two Brides"_s;
    return r;
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TestDownloadManager : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_root;
    QString m_dir;
    FixedClock m_clock;
    const QByteArray m_body = payload();

    DownloadConfig config() const
    {
        DownloadConfig c;
        c.directory = QUrl::fromLocalFile(m_dir);
        return c;
    }
    QString finalPath() const { return m_dir + QLatin1Char('/') + FileName; }
    QString partPath() const { return finalPath() + DownloadManager::PartSuffix; }
    static DownloadState state(const DownloadManager &m, const QString &id)
    {
        return m.download(id) ? m.download(id)->state : DownloadState::Cancelled;
    }
    static qint64 received(const DownloadManager &m, const QString &id)
    {
        return m.download(id) ? m.download(id)->receivedBytes : -1;
    }
    int queuedEntries() const
    {
        QFile file(m_dir + QLatin1Char('/') + DownloadManager::QueueFileName);
        if (!file.open(QIODevice::ReadOnly))
            return 0;
        return static_cast<int>(QJsonDocument::fromJson(file.readAll())
                                    .object()
                                    .value(u"downloads"_s)
                                    .toArray()
                                    .size());
    }

private Q_SLOTS:
    void init()
    {
        m_root = std::make_unique<QTemporaryDir>();
        QVERIFY(m_root->isValid());
        m_dir = m_root->path() + u"/downloads"_s;
    }

    void downloadsVerifiesAndWritesAManifest()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body));
        DownloadManager manager(http, m_clock, config());
        QSignalSpy finished(&manager, &DownloadManager::finished);
        const Result<QString> id = manager.enqueue(request(m_body, md5(m_body)));
        QVERIFY(id.ok());
        QTRY_COMPARE(state(manager, id.value()), DownloadState::Finished);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(readFile(finalPath()), m_body);
        QVERIFY(!QFile::exists(partPath()));
        QCOMPARE(http.requests().first().rangeStartBytes, -1);
        QCOMPARE(queuedEntries(), 0);

        const DownloadInfo info = *manager.download(id.value());
        QCOMPARE(info.fileUrl, QUrl::fromLocalFile(finalPath()));
        const Result<QJsonObject> manifest = DownloadManager::readManifest(info.fileUrl);
        QVERIFY(manifest.ok());
        QCOMPARE(manifest->value(u"provider"_s).toString(), u"librivox"_s);
        QCOMPARE(manifest->value(u"bookId"_s).toString(), u"52"_s);
        QCOMPARE(manifest->value(u"sourceUrl"_s).toString(), SourceUrl.toString());
        QCOMPARE(manifest->value(u"sizeBytes"_s).toInteger(), PayloadBytes);
        QCOMPARE(manifest->value(u"md5"_s).toString().toLatin1(), md5(m_body));
        QVERIFY(manifest->value(u"verified"_s).toBool());
        QCOMPARE(manifest->value(u"finishedAt"_s).toString(), u"2026-12-13T12:00:00.000Z"_s);
        QCOMPARE(manifest->value(u"book"_s).toObject().value(u"title"_s).toString(),
                 u"Letters of Two Brides"_s);
    }

    void removeDeletesOnlyTheFinishedFileAndItsManifest()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body));
        DownloadManager manager(http, m_clock, config());
        const QString id = manager.enqueue(request(m_body, md5(m_body))).value();
        QTRY_COMPARE(state(manager, id), DownloadState::Finished);
        const QString neighbour = m_dir + u"/not-ours.zip"_s;
        {
            QFile other(neighbour);
            QVERIFY(other.open(QIODevice::WriteOnly));
            other.write("keep me");
        }
        QCOMPARE(manager.removeFinishedFile(QUrl::fromLocalFile(neighbour)).error().code,
                 ErrorCode::PermissionDenied); // no manifest: not ours
        QVERIFY(manager.remove(id).ok());
        QVERIFY(!QFile::exists(finalPath()));
        QVERIFY(!QFile::exists(finalPath() + DownloadManager::ManifestSuffix));
        QVERIFY(QFile::exists(neighbour));
        QVERIFY(!manager.download(id).has_value());
        QCOMPARE(manager.remove(id).error().code, ErrorCode::NotFound);
    }

    void checksumMismatchDeletesThePartialFile()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body));
        DownloadManager manager(http, m_clock, config());
        const QString id = manager.enqueue(request(m_body, QByteArray(32, '0'))).value();
        QTRY_COMPARE(state(manager, id), DownloadState::Failed);
        QCOMPARE(manager.download(id)->error->code, ErrorCode::Corrupt);
        QVERIFY(!QFile::exists(partPath()));
        QVERIFY(!QFile::exists(finalPath()));
    }

    void resumesWithRange()
    {
        FakeHttpClient http;
        http.addResponse(SourceUrl, serve(m_body, true, StallBytes));
        http.addResponse(SourceUrl, serve(m_body, true));
        DownloadManager manager(http, m_clock, config());
        const QString id = manager.enqueue(request(m_body, md5(m_body))).value();
        QTRY_COMPARE(received(manager, id), StallBytes);
        manager.pause(id);
        QCOMPARE(state(manager, id), DownloadState::Paused);
        QCOMPARE(QFileInfo(partPath()).size(), StallBytes);
        manager.resume(id);
        QTRY_COMPARE(state(manager, id), DownloadState::Finished);
        QCOMPARE(http.requests().size(), 2);
        QCOMPARE(http.requests().at(1).rangeStartBytes, StallBytes);
        QCOMPARE(readFile(finalPath()), m_body);
    }

    void restartsWhenTheServerIgnoresRange()
    {
        FakeHttpClient http;
        http.addResponse(SourceUrl, serve(m_body, false, StallBytes));
        http.addResponse(SourceUrl, serve(m_body, false)); // answers 200 with the whole file
        DownloadManager manager(http, m_clock, config());
        const QString id = manager.enqueue(request(m_body, md5(m_body))).value();
        QTRY_COMPARE(received(manager, id), StallBytes);
        manager.pause(id);
        manager.resume(id);
        QTRY_COMPARE(state(manager, id), DownloadState::Finished);
        QCOMPARE(http.requests().at(1).rangeStartBytes, StallBytes);
        QCOMPARE(readFile(finalPath()), m_body);
    }

    void cancelMidwayRemovesEverything()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body, true, StallBytes));
        DownloadManager manager(http, m_clock, config());
        const QString id = manager.enqueue(request(m_body, md5(m_body))).value();
        QTRY_COMPARE(received(manager, id), StallBytes);
        manager.cancel(id);
        QCOMPARE(state(manager, id), DownloadState::Cancelled);
        QVERIFY(!QFile::exists(partPath()));
        QVERIFY(!QFile::exists(finalPath()));
        QCOMPARE(queuedEntries(), 0);
    }

    void refusesWhatDoesNotFitTheBudget()
    {
        FakeHttpClient http;
        DownloadConfig c = config();
        c.budgetBytes = PayloadBytes - 1;
        DownloadManager manager(http, m_clock, c);
        const Result<QString> id = manager.enqueue(request(m_body, md5(m_body)));
        QVERIFY(!id.ok());
        QCOMPARE(id.error().code, ErrorCode::PermissionDenied);
        QVERIFY(http.requests().isEmpty());
    }

    void waitsForTheNetworkPolicy()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body));
        bool allowed = false;
        DownloadConfig c = config();
        c.allowedNow = [&allowed] { return allowed; };
        DownloadManager manager(http, m_clock, c);
        const QString id = manager.enqueue(request(m_body, md5(m_body))).value();
        QCoreApplication::processEvents();
        QCOMPARE(state(manager, id), DownloadState::Queued);
        QVERIFY(http.requests().isEmpty());
        allowed = true;
        manager.reschedule();
        QTRY_COMPARE(state(manager, id), DownloadState::Finished);
    }

    void resumesAfterTheAppWasKilled()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body, true, StallBytes));
        QString id;
        {
            DownloadManager first(http, m_clock, config());
            id = first.enqueue(request(m_body, md5(m_body))).value();
            QTRY_COMPARE(received(first, id), StallBytes);
        } // killed mid-download
        QCOMPARE(QFileInfo(partPath()).size(), StallBytes);
        QCOMPARE(queuedEntries(), 1);

        http.setResponse(SourceUrl, serve(m_body, true));
        DownloadManager second(http, m_clock, config());
        QVERIFY(second.restore().ok());
        QCOMPARE(second.downloads().size(), 1);
        QCOMPARE(second.downloads().first().id, id);
        QTRY_COMPARE(state(second, id), DownloadState::Finished);
        QCOMPARE(http.requests().last().rangeStartBytes, StallBytes);
        QCOMPARE(readFile(finalPath()), m_body);
        QCOMPARE(queuedEntries(), 0);
    }

    void neverWritesOutsideItsDirectory()
    {
        FakeHttpClient http;
        http.setResponse(SourceUrl, serve(m_body));
        DownloadManager manager(http, m_clock, config());
        DownloadRequest evil = request(m_body, md5(m_body));
        evil.artefact.fileName = u"../../escape.zip"_s;
        const QString id = manager.enqueue(evil).value();
        QTRY_COMPARE(state(manager, id), DownloadState::Finished);
        QCOMPARE(manager.download(id)->fileName, u"escape.zip"_s);

        QDirIterator it(m_root->path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        int files = 0;
        while (it.hasNext()) {
            const QString path = it.next();
            QVERIFY2(path.startsWith(m_dir + QLatin1Char('/')), qPrintable(path));
            ++files;
        }
        QCOMPARE(files, 3); // the download, its manifest and the queue file
        QVERIFY(!QFile::exists(QFileInfo(m_root->path()).absolutePath() + u"/escape.zip"_s));

        DownloadRequest dots = request(m_body, md5(m_body));
        dots.artefact.fileName = u".."_s;
        QCOMPARE(manager.enqueue(dots).error().code, ErrorCode::InvalidArgument);
    }
};

QTEST_GUILESS_MAIN(TestDownloadManager)
#include "tst_downloadmanager.moc"
