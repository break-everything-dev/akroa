// SPDX-License-Identifier: GPL-3.0-or-later
// Exercises the real QNetworkAccessManager client against a tiny HTTP/1.1
// server on localhost. No outside network is touched.
#include <dogear/catalog/NetworkHttpClient.h>

#include <QHash>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace dogear;
using namespace dogear::catalog;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 PayloadBytes = 200'000;

/// Serves /file (with Range), /redirect (302 to /file) and 404 otherwise.
class TinyServer : public QObject
{
public:
    explicit TinyServer(QByteArray payload)
        : m_payload(std::move(payload))
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection())
                serve(socket);
        });
        m_server.listen(QHostAddress::LocalHost);
    }

    QUrl url(const QString &path) const
    {
        return QUrl(u"http://127.0.0.1:%1%2"_s.arg(m_server.serverPort()).arg(path));
    }

    QByteArray lastUserAgent;

private:
    void serve(QTcpSocket *socket)
    {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            QByteArray &buffer = m_buffers[socket];
            buffer += socket->readAll();
            const qsizetype end = buffer.indexOf("\r\n\r\n");
            if (end >= 0)
                respond(socket, buffer.left(end));
        });
    }

    void respond(QTcpSocket *socket, const QByteArray &head)
    {
        const QList<QByteArray> lines = head.split('\n');
        const QByteArray path = lines.value(0).split(' ').value(1);
        QByteArray range;
        for (const QByteArray &line : lines) {
            const QByteArray lower = line.toLower();
            if (lower.startsWith("range:"))
                range = line.mid(line.indexOf(':') + 1).trimmed();
            if (lower.startsWith("user-agent:"))
                lastUserAgent = line.mid(line.indexOf(':') + 1).trimmed();
        }
        QByteArray status = "404 Not Found";
        QByteArray body = R"({"error":"Audiobooks could not be found"})";
        QByteArray headers;
        if (path == "/file") {
            headers += "Accept-Ranges: bytes\r\n";
            status = "200 OK";
            body = m_payload;
            if (range.startsWith("bytes=")) {
                const qint64 from = range.mid(6, range.indexOf('-') - 6).toLongLong();
                status = "206 Partial Content";
                body = m_payload.mid(from);
                headers += "Content-Range: bytes " + QByteArray::number(from) + '-'
                    + QByteArray::number(m_payload.size() - 1) + '/'
                    + QByteArray::number(m_payload.size()) + "\r\n";
            }
        } else if (path == "/redirect") {
            status = "302 Found";
            body.clear();
            headers += "Location: /file\r\n";
        }
        const QByteArray response = "HTTP/1.1 " + status
            + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n"
            + headers + "\r\n" + body;
        socket->write(response);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
    QByteArray m_payload;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};

QByteArray payload()
{
    QByteArray bytes(PayloadBytes, Qt::Uninitialized);
    for (qint64 i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>(i % 241);
    return bytes;
}

struct Fetched {
    std::unique_ptr<HttpReply> reply;
    QByteArray body;
};

std::unique_ptr<Fetched> fetch(NetworkHttpClient &client, const QUrl &url, qint64 rangeStart = -1)
{
    auto fetched = std::make_unique<Fetched>();
    HttpRequest request;
    request.url = url;
    request.rangeStartBytes = rangeStart;
    fetched->reply = client.get(request);
    QObject::connect(fetched->reply.get(), &HttpReply::dataReceived, fetched->reply.get(),
                     [raw = fetched.get()](const QByteArray &chunk) { raw->body += chunk; });
    return fetched;
}

} // namespace

class TestNetworkHttpClient : public QObject
{
    Q_OBJECT

private:
    QByteArray m_payload = payload();

private Q_SLOTS:
    void initTestCase()
    {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    }

    void downloadsWithAUserAgent()
    {
        TinyServer server(m_payload);
        NetworkHttpClient client;
        const auto fetched = fetch(client, server.url(u"/file"_s));
        QTRY_VERIFY(fetched->reply->isFinished());
        QVERIFY(fetched->reply->result().ok());
        QCOMPARE(fetched->reply->statusCode(), 200);
        QCOMPARE(fetched->reply->header("accept-ranges"), QByteArray("bytes"));
        QCOMPARE(fetched->body, m_payload);
        QVERIFY(server.lastUserAgent.startsWith("Dogear/"));
    }

    void resumesWithRange()
    {
        TinyServer server(m_payload);
        NetworkHttpClient client;
        const auto fetched = fetch(client, server.url(u"/file"_s), 150'000);
        QTRY_VERIFY(fetched->reply->isFinished());
        QCOMPARE(fetched->reply->statusCode(), 206);
        QCOMPARE(fetched->body, m_payload.mid(150'000));
    }

    void followsRedirects()
    {
        TinyServer server(m_payload);
        NetworkHttpClient client;
        const auto fetched = fetch(client, server.url(u"/redirect"_s));
        QTRY_VERIFY(fetched->reply->isFinished());
        QCOMPARE(fetched->reply->statusCode(), 200);
        QCOMPARE(fetched->body.size(), PayloadBytes);
    }

    void httpErrorsAreResponsesNotTransportFailures()
    {
        TinyServer server(m_payload);
        NetworkHttpClient client;
        const auto fetched = fetch(client, server.url(u"/missing"_s));
        QTRY_VERIFY(fetched->reply->isFinished());
        QVERIFY(fetched->reply->result().ok());
        QCOMPARE(fetched->reply->statusCode(), 404);
        QCOMPARE(fetched->body, QByteArray(R"({"error":"Audiobooks could not be found"})"));
    }

    void reportsRefusedConnections()
    {
        quint16 port = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost));
            port = probe.serverPort();
        }
        NetworkHttpClient client;
        const auto fetched = fetch(client, QUrl(u"http://127.0.0.1:%1/"_s.arg(port)));
        QTRY_VERIFY(fetched->reply->isFinished());
        QCOMPARE(fetched->reply->result().error().code, ErrorCode::Network);
    }
};

QTEST_GUILESS_MAIN(TestNetworkHttpClient)
#include "tst_networkhttpclient.moc"
