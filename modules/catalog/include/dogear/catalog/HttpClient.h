// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QObject>
#include <QUrl>

#include <memory>
#include <optional>
#include <utility>

namespace dogear::catalog {

/// Header name/value pairs as sent or received. Names compare
/// case-insensitively.
using HttpHeaders = QList<std::pair<QByteArray, QByteArray>>;

/// A GET request. Every network access of the catalogue module goes through
/// HttpClient, so tests can run fully offline.
struct HttpRequest {
    /// Inactivity timeout used unless a request sets its own.
    static constexpr qint64 DefaultTimeoutMs = 30'000;

    QUrl url;
    HttpHeaders headers;
    /// When >= 0, asks for the bytes from this offset on ("Range: bytes=N-").
    qint64 rangeStartBytes = -1;
    /// The transfer fails with ErrorCode::Timeout when nothing arrives for
    /// this long. 0 disables the timeout.
    qint64 timeoutMs = DefaultTimeoutMs;
};

/// One running GET, owned by whoever called HttpClient::get().
///
/// Signal order: metaDataReady() once (final status and headers known, after
/// redirects), dataReceived() per body chunk, then finished() exactly once.
/// Nothing is emitted from inside HttpClient::get(), and nothing after
/// abort(). Do not delete a reply from one of its own slots; use
/// deleteLater(). Thread-confined to the thread that created it.
class HttpReply : public QObject
{
    Q_OBJECT

public:
    ~HttpReply() override;

    /// HTTP status of the final response; 0 before metaDataReady().
    [[nodiscard]] int statusCode() const noexcept { return m_statusCode; }
    /// The first header called @p name (case-insensitive), or empty.
    [[nodiscard]] QByteArray header(QByteArrayView name) const;
    [[nodiscard]] const HttpHeaders &headers() const noexcept { return m_headers; }
    [[nodiscard]] bool isFinished() const noexcept { return m_result.has_value(); }
    /// Transport outcome, valid after finished(). Ok means a complete HTTP
    /// response arrived, whatever its status (a 404 is ok here: check
    /// statusCode()). Errors: Network, Timeout.
    [[nodiscard]] Result<void> result() const;
    /// Stops the transfer. No signal follows. Safe at any time, also from a
    /// slot connected to this reply.
    void abort();

Q_SIGNALS:
    void metaDataReady();
    void dataReceived(const QByteArray &chunk);
    void finished();

protected:
    explicit HttpReply(QObject *parent = nullptr);

    /// For implementations: records the final status and headers. They are
    /// announced (metaDataReady) just before the first data or the finish.
    void setMetaData(int status, HttpHeaders headerList);
    void deliver(const QByteArray &chunk);
    void finish(Result<void> outcome);
    [[nodiscard]] bool isAborted() const noexcept { return m_aborted; }
    /// Stops the underlying transfer; called once, by abort().
    virtual void abortTransfer() = 0;

private:
    bool announceMetaData();

    int m_statusCode = 0;
    HttpHeaders m_headers;
    bool m_metaDataKnown = false;
    bool m_metaDataSent = false;
    bool m_aborted = false;
    std::optional<Result<void>> m_result;
};

/// The HTTP seam. Implementations: NetworkHttpClient (Qt Network) and
/// FakeHttpClient (scripted, for tests).
class HttpClient
{
public:
    virtual ~HttpClient() = default;

    /// Starts @p request. Never returns null; failures arrive through the
    /// reply's finished(). Redirects are followed.
    [[nodiscard]] virtual std::unique_ptr<HttpReply> get(const HttpRequest &request) = 0;
};

} // namespace dogear::catalog
