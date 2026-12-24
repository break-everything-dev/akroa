// SPDX-License-Identifier: MIT
// Offline mode, the list of servers and encryption are enforced for every
// request and every redirect. Only a server on localhost is contacted.
#include <akroa/catalog/FakeHttpClient.h>
#include <akroa/catalog/GuardedHttpClient.h>
#include <akroa/catalog/GuardedNetworkAccessManager.h>
#include <akroa/catalog/LibriVoxProvider.h>
#include <akroa/catalog/NetworkHttpClient.h>
#include <akroa/catalog/NetworkPolicy.h>

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace akroa;
using namespace akroa::catalog;
using namespace Qt::StringLiterals;

namespace {

/// Answers /ok with a body, /inside with a redirect to /ok on the same host
/// and /outside with a redirect to the same port under another host name.
class RedirectServer : public QObject
{
public:
    RedirectServer()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
            }
        });
        m_server.listen(QHostAddress::LocalHost);
    }

    [[nodiscard]] QString address(const QString &host) const
    {
        return u"http://%1:%2"_s.arg(host).arg(m_server.serverPort());
    }
    [[nodiscard]] QUrl url(const QString &path) const
    {
        return QUrl(address(u"127.0.0.1"_s) + path);
    }

    QByteArrayList requests; ///< "<host>/<path>" of every request, in order.
    QByteArray userAgent;

private:
    void answer(QTcpSocket *socket)
    {
        const QByteArray head = socket->readAll();
        const QByteArray path = head.split(' ').value(1);
        QByteArray host;
        for (const QByteArray &line : head.split('\n')) {
            if (line.toLower().startsWith("host:"))
                host = line.mid(5).trimmed().split(':').first();
            if (line.toLower().startsWith("user-agent:"))
                userAgent = line.mid(11).trimmed();
        }
        requests.append(host + path);
        QByteArray reply;
        if (path == "/ok") {
            reply = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
        } else {
            const QString to = path == "/inside" ? u"127.0.0.1"_s : u"localhost"_s;
            reply = "HTTP/1.1 302 Found\r\nLocation: " + address(to).toUtf8()
                + "/ok\r\nContent-Length: 0\r\n\r\n";
        }
        socket->write(reply);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
};

NetworkPolicy::Rules localRules()
{
    return {{u"127.0.0.1"_s}, false};
}

struct Fetched {
    int status = 0;
    Result<void> result = makeError(ErrorCode::Unknown, u"no answer"_s);
};

Fetched fetch(HttpClient &client, const QUrl &url)
{
    HttpRequest request;
    request.url = url;
    const std::unique_ptr<HttpReply> reply = client.get(request);
    QSignalSpy finished(reply.get(), &HttpReply::finished);
    if (!reply->isFinished())
        finished.wait(5'000);
    return {reply->statusCode(), reply->result()};
}

} // namespace

class NetworkPolicyTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    }

    void addressesAreSecured_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("expected"); // empty: refused
        const QString audio = u"https://www.archive.org/download/item/01.mp3"_s;
        QTest::newRow("https") << audio << audio;
        QTest::newRow("http is upgraded")
            << u"http://www.archive.org/download/item/01.mp3"_s << audio;
        QTest::newRow("http with its port")
            << u"http://www.archive.org:80/download/item/01.mp3"_s << audio;
        QTest::newRow("storage server") << u"https://ia800201.us.archive.org/1/items/a/01.mp3"_s
                                        << u"https://ia800201.us.archive.org/1/items/a/01.mp3"_s;
        QTest::newRow("catalogue") << u"https://librivox.org/api/feed/audiobooks"_s
                                   << u"https://librivox.org/api/feed/audiobooks"_s;
        QTest::newRow("links") << u"https://www.wikidata.org/w/api.php"_s
                               << u"https://www.wikidata.org/w/api.php"_s;
        QTest::newRow("another host") << u"https://example.org/01.mp3"_s << QString();
        QTest::newRow("look-alike host") << u"https://notarchive.org/01.mp3"_s << QString();
        QTest::newRow("host as a prefix")
            << u"https://archive.org.example.net/01.mp3"_s << QString();
        QTest::newRow("host as user name")
            << u"https://archive.org@example.net/01.mp3"_s << QString();
        QTest::newRow("credentials") << u"https://user@archive.org/01.mp3"_s << QString();
        QTest::newRow("local network") << u"http://192.168.0.1/admin"_s << QString();
        QTest::newRow("file") << u"file:///tmp/01.mp3"_s << QString();
        QTest::newRow("ftp") << u"ftp://archive.org/01.mp3"_s << QString();
        QTest::newRow("nothing") << QString() << QString();
    }

    void addressesAreSecured()
    {
        QFETCH(QString, input);
        QFETCH(QString, expected);
        QCOMPARE(servedUrl(QUrl(input)).toString(), expected);
        const NetworkPolicy policy;
        QCOMPARE(policy.check(QUrl(input)).ok(), !expected.isEmpty() && input == expected);
    }

    void offlineModeRefusesEverything()
    {
        NetworkPolicy policy;
        const QUrl url(u"https://librivox.org/api/feed/audiobooks"_s);
        QVERIFY(policy.check(url));
        policy.setOnline(false);
        QCOMPARE(policy.check(url).error().code, ErrorCode::Network);
        policy.setOnline(true);
        QVERIFY(policy.check(url));
    }

    void theClientNeverSeesARefusedRequest()
    {
        auto fake = std::make_unique<FakeHttpClient>();
        FakeHttpClient *seen = fake.get();
        const QUrl url(u"https://archive.org/metadata/item"_s);
        FakeResponse answer;
        answer.body = "{}";
        fake->setResponse(url, answer);
        NetworkPolicy policy;
        GuardedHttpClient client(std::move(fake), policy);

        QVERIFY(fetch(client, url).result);
        QCOMPARE(seen->requests().size(), 1);
        QVERIFY(fetch(client, QUrl(u"http://archive.org/metadata/item"_s)).result);
        QCOMPARE(seen->requests().last().url, url); // upgraded
        QCOMPARE(fetch(client, QUrl(u"https://example.org/x"_s)).result.error().code,
                 ErrorCode::PermissionDenied);
        policy.setOnline(false);
        QCOMPARE(fetch(client, url).result.error().code, ErrorCode::Network);
        QCOMPARE(seen->requests().size(), 2);
    }

    void aRefusedRequestCanBeAborted()
    {
        const NetworkPolicy policy;
        GuardedHttpClient client(std::make_unique<FakeHttpClient>(), policy);
        HttpRequest request;
        request.url = QUrl(u"https://example.org/x"_s);
        const std::unique_ptr<HttpReply> reply = client.get(request);
        QSignalSpy finished(reply.get(), &HttpReply::finished);
        reply->abort();
        QTest::qWait(20);
        QCOMPARE(finished.count(), 0);
    }

    void redirectsStayWithTheKnownServers()
    {
        RedirectServer server;
        NetworkPolicy policy(localRules());
        GuardedNetworkAccessManager manager(policy);
        NetworkHttpClient client({}, &manager);

        const Fetched inside = fetch(client, server.url(u"/inside"_s));
        QVERIFY(inside.result);
        QCOMPARE(inside.status, 200);
        QCOMPARE(server.requests, (QByteArrayList{"127.0.0.1/inside", "127.0.0.1/ok"}));

        server.requests.clear();
        QVERIFY(!fetch(client, server.url(u"/outside"_s)).result);
        QCOMPARE(server.requests, (QByteArrayList{"127.0.0.1/outside"}));
    }

    void imagesUseTheSameRules()
    {
        // QML loads cover images through a plain QNetworkAccessManager API.
        RedirectServer server;
        NetworkPolicy policy(localRules());
        GuardedNetworkAccessManager manager(policy);
        const auto get = [&manager](const QUrl &url) {
            std::unique_ptr<QNetworkReply> reply(manager.get(QNetworkRequest(url)));
            QSignalSpy finished(reply.get(), &QNetworkReply::finished);
            if (finished.isEmpty())
                finished.wait(5'000);
            return std::pair{reply->error(), reply->readAll()};
        };
        const auto ok = get(server.url(u"/ok"_s));
        QCOMPARE(ok.first, QNetworkReply::NoError);
        QCOMPARE(ok.second, QByteArray("ok"));
        QCOMPARE(server.userAgent, NetworkHttpClient::defaultUserAgent());

        server.requests.clear();
        QCOMPARE(get(QUrl(server.address(u"localhost"_s) + u"/ok"_s)).first,
                 QNetworkReply::ContentAccessDenied);
        policy.setOnline(false);
        QCOMPARE(get(server.url(u"/ok"_s)).first, QNetworkReply::ContentAccessDenied);
        QVERIFY(server.requests.isEmpty());
    }

    void theCatalogueKeepsOnlyAddressesItMayFetch()
    {
        const QJsonObject section{{u"id"_s, u"1"_s},
                                  {u"section_number"_s, u"1"_s},
                                  {u"title"_s, u"Chapter 1"_s},
                                  {u"playtime"_s, u"60"_s},
                                  {u"listen_url"_s, u"http://www.archive.org/download/a/01.mp3"_s}};
        QJsonObject elsewhere = section;
        elsewhere.insert(u"section_number"_s, u"2"_s);
        elsewhere.insert(u"listen_url"_s, u"https://example.org/02.mp3"_s);
        const CatalogBook book = LibriVoxProvider::parseBook(
            QJsonObject{{u"id"_s, u"1"_s},
                        {u"title"_s, u"A Book"_s},
                        {u"coverart_jpg"_s, u"http://192.168.0.1/cover.jpg"_s},
                        {u"coverart_thumbnail"_s, u"http://archive.org/services/img/a"_s},
                        {u"url_zip_file"_s, u"https://example.org/book.zip"_s},
                        {u"url_text_source"_s, u"https://www.gutenberg.org/ebooks/1342"_s},
                        {u"sections"_s, QJsonArray{section, elsewhere}}});
        QCOMPARE(book.sections.at(0).streamUrl,
                 QUrl(u"https://www.archive.org/download/a/01.mp3"_s));
        QVERIFY(book.sections.at(1).streamUrl.isEmpty());
        QCOMPARE(book.coverUrl.host(), u"archive.org"_s); // the archive's own cover instead
        QCOMPARE(book.coverThumbnailUrl, QUrl(u"https://archive.org/services/img/a"_s));
        QVERIFY(book.wholeBookZipUrl.isEmpty());
        QCOMPARE(book.externalIds.value(QString(externalid::Gutenberg)), u"1342"_s);
    }
};

QTEST_GUILESS_MAIN(NetworkPolicyTest)
#include "tst_networkpolicy.moc"
