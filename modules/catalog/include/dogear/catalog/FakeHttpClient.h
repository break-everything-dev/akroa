// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/HttpClient.h>

#include <QHash>
#include <QList>
#include <QString>

#include <optional>

namespace dogear::catalog {

/// One scripted answer of FakeHttpClient.
struct FakeResponse {
    static constexpr qint64 DefaultChunkBytes = 16 * 1024;

    int statusCode = 200;
    HttpHeaders headers;
    QByteArray body;
    /// Answer "Range: bytes=N-" with 206 (or 416 past the end) and send
    /// "Accept-Ranges: bytes". When false, Range is ignored (200, full body).
    bool acceptsRanges = false;
    bool sendContentLength = true;
    /// Body bytes per dataReceived(); one chunk per event-loop turn.
    qint64 chunkBytes = DefaultChunkBytes;
    /// Deliver only this many body bytes, then hang until aborted.
    qint64 stallAfterBytes = -1;
    /// Finish with this transport error after the body (or the stall point).
    std::optional<Error> error;
};

/// Scriptable, offline HttpClient for tests and demos. Replies are delivered
/// asynchronously through the event loop, chunk by chunk.
class FakeHttpClient final : public HttpClient
{
public:
    FakeHttpClient();
    ~FakeHttpClient() override;

    /// Answers every request for @p url with @p response. A route without a
    /// query string also matches requests that carry one, unless a route for
    /// the exact URL exists. Unrouted requests fail with ErrorCode::Network.
    void setResponse(const QUrl &url, FakeResponse response);
    /// Queues @p response: each request takes the first queued answer; the
    /// last one is kept and answers all later requests.
    void addResponse(const QUrl &url, FakeResponse response);

    /// Every request made so far, oldest first.
    [[nodiscard]] const QList<HttpRequest> &requests() const noexcept { return m_requests; }

    [[nodiscard]] std::unique_ptr<HttpReply> get(const HttpRequest &request) override;

private:
    QHash<QString, QList<FakeResponse>> m_routes;
    QList<HttpRequest> m_requests;
};

} // namespace dogear::catalog
