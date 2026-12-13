// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/catalog/HttpClient.h>

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <deque>
#include <functional>
#include <map>
#include <memory>

namespace dogear::catalog {

/// A complete, buffered HTTP response.
struct HttpResponse {
    int statusCode = 0;
    HttpHeaders headers;
    QByteArray body;
};

/// Aborts a reply, cuts its connections and deletes it later (safe from
/// inside one of its own slots).
void disposeReply(std::unique_ptr<HttpReply> &reply);

/// Runs small buffered GETs (API calls) with a minimum spacing between
/// starts, honours 429 / Retry-After, and cancels by id. Handlers run on this
/// object's thread and never after its destruction. A handler may enqueue a
/// follow-up request under the same id, so one public request can span
/// several HTTP calls and still be cancelled as one.
class FetchQueue final : public QObject
{
public:
    using Handler = std::function<void(Result<HttpResponse>)>;
    static constexpr qint64 MaxBodyBytes = 16 * 1024 * 1024;
    static constexpr qint64 DefaultRetryAfterMs = 60'000;
    static constexpr qint64 MaxRetryAfterMs = 3'600'000;

    FetchQueue(HttpClient &http, qint64 minIntervalMs, QObject *parent = nullptr);
    ~FetchQueue() override;

    /// A new process-wide unique request id.
    [[nodiscard]] static RequestId nextId();
    void enqueue(RequestId id, const HttpRequest &request, Handler handler);
    /// Calls the handler with ErrorCode::Cancelled. False for unknown ids.
    bool cancel(RequestId id);

private:
    struct Pending {
        HttpRequest request;
        Handler handler;
        std::unique_ptr<HttpReply> reply;
        QByteArray body;
    };

    void pump();
    void launch(RequestId id);
    void onData(RequestId id, const QByteArray &chunk);
    void onFinished(RequestId id);
    qint64 backOff(const QByteArray &retryAfter);

    HttpClient &m_http;
    qint64 m_minIntervalMs;
    std::map<RequestId, Pending> m_pending;
    std::deque<RequestId> m_waiting;
    QElapsedTimer m_clock;
    qint64 m_lastStartMs = -1;
    qint64 m_blockedUntilMs = 0;
    QTimer m_timer;
};

} // namespace dogear::catalog
