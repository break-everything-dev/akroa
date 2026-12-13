// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/DownloadManager.h>
#include <dogear/catalog/Exporter.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 PayloadBytes = 3 * 1024 * 1024 + 123; // more than one copy chunk

QByteArray payload()
{
    QByteArray bytes(PayloadBytes, Qt::Uninitialized);
    for (qint64 i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 7 + 3) % 253);
    return bytes;
}

struct Fingerprint {
    qint64 size = -1;
    QDateTime modified;
    QByteArray sha256;
    friend bool operator==(const Fingerprint &, const Fingerprint &) = default;
};

Fingerprint fingerprint(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QFileInfo info(path);
    return {info.size(), info.lastModified(),
            QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256)};
}

void writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
}

} // namespace

class TestExporter : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QByteArray m_body = payload();
    QString m_source;

    void writeManifest(const QByteArray &catalogueMd5)
    {
        const QJsonObject manifest{{u"md5"_s, QString::fromLatin1(catalogueMd5)},
                                   {u"catalogueMd5"_s, QString::fromLatin1(catalogueMd5)}};
        writeFile(m_source + DownloadManager::ManifestSuffix, QJsonDocument(manifest).toJson());
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_dir.isValid());
        m_source = m_dir.filePath(u"book_64kb_mp3.zip"_s);
        writeFile(m_source, m_body);
        writeManifest(QCryptographicHash::hash(m_body, QCryptographicHash::Md5).toHex());
    }

    void cleanup() { QFile::remove(m_dir.filePath(u"export.zip"_s)); }

    void exportsAByteIdenticalFileAndLeavesTheSourceAlone()
    {
        const Fingerprint before = fingerprint(m_source);
        const QString target = m_dir.filePath(u"export.zip"_s);
        qint64 lastProgress = 0;
        ExportOptions options;
        options.progress = [&](qint64 done, qint64) { lastProgress = done; };
        const Result<ExportOutcome> outcome = Exporter::exportToFile(
            QUrl::fromLocalFile(m_source), QUrl::fromLocalFile(target), options);
        QVERIFY(outcome.ok());
        QCOMPARE(outcome->bytes, PayloadBytes);
        QVERIFY(outcome->matchedExpectedMd5);
        QVERIFY(outcome->readBackVerified);
        QCOMPARE(lastProgress, PayloadBytes);
        QCOMPARE(fingerprint(target).sha256, before.sha256);
        QVERIFY(fingerprint(m_source) == before);
    }

    void exportsToADevice()
    {
        const Fingerprint before = fingerprint(m_source);
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        const Result<ExportOutcome> outcome =
            Exporter::exportToDevice(QUrl::fromLocalFile(m_source), buffer);
        QVERIFY(outcome.ok());
        QVERIFY(outcome->readBackVerified);
        QCOMPARE(buffer.data(), m_body);
        QVERIFY(fingerprint(m_source) == before);
    }

    void refusesACopyThatDoesNotMatchTheCatalogue()
    {
        writeManifest(QByteArray(32, 'a'));
        const QString target = m_dir.filePath(u"export.zip"_s);
        const Result<ExportOutcome> outcome =
            Exporter::exportToFile(QUrl::fromLocalFile(m_source), QUrl::fromLocalFile(target));
        QVERIFY(!outcome.ok());
        QCOMPARE(outcome.error().code, ErrorCode::Corrupt);
        QVERIFY(!QFile::exists(target));
    }

    void doesNotOverwriteUnlessAsked()
    {
        const QString target = m_dir.filePath(u"export.zip"_s);
        writeFile(target, "keep me");
        const QUrl from = QUrl::fromLocalFile(m_source);
        QCOMPARE(Exporter::exportToFile(from, QUrl::fromLocalFile(target)).error().code,
                 ErrorCode::Conflict);
        QCOMPARE(fingerprint(target).size, 7);
        QCOMPARE(Exporter::exportToFile(from, from).error().code, ErrorCode::InvalidArgument);
        ExportOptions overwrite;
        overwrite.overwrite = true;
        QVERIFY(Exporter::exportToFile(from, QUrl::fromLocalFile(target), overwrite).ok());
        QCOMPARE(fingerprint(target).size, PayloadBytes);
    }
};

QTEST_GUILESS_MAIN(TestExporter)
#include "tst_exporter.moc"
