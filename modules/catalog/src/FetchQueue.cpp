// SPDX-License-Identifier: GPL-3.0-or-later
#include "FetchQueue.h"

#include "Logging.h"
#include "Parse.h"

#include <QDateTime>

#include <algorithm>
#include <atomic>
#include <climits>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

void disposeReply(std::unique_ptr<HttpReply> &reply)
{
    if (!reply)
        return;
    reply->abort();
    reply->disconnect();
    reply.release()->deleteLater();
}

FetchQueue::FetchQueue(HttpClient &http, qint64 minIntervalMs, QObject *parent)
    : QObject(parent)
    , m_http(http)
    , m_minIntervalMs(std::max<qint64>(minIntervalMs, 0))
{
    m_clock.start();
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] { pump(); });
}

FetchQueue::~FetchQueue()
{
    for (auto &[id, pending] : m_pending)
        disposeReply(pending.reply);
}

RequestId FetchQueue::nextId()
{
    static std::atomic<RequestId> counter{0};
    return ++counter;
}

void FetchQueue::enqueue(RequestId id, const HttpRequest &request, Handler handler)
{
    Pending pending;
    pending.request = request;
    pending.handler = std::move(handler);
    m_pending.insert_or_assign(id, std::move(pending));
    m_waiting.push_back(id);
    pump();
}

bool FetchQueue::cancel(RequestId id)
{
    const auto it = m_pending.find(id);
    if (it == m_pending.end())
        return false;
    Pending pending = std::move(it->second);
    m_pending.erase(it);
    std::erase(m_waiting, id);
    disposeReply(pending.reply);
    pending.handler(makeError(ErrorCode::Cancelled, u"cancelled"_s));
    return true;
}

void FetchQueue::pump()
{
    while (!m_waiting.empty()) {
        const qint64 now = m_clock.elapsed();
        qint64 waitMs = m_blockedUntilMs - now;
        if (m_lastStartMs >= 0)
            waitMs = std::max(waitMs, m_lastStartMs + m_minIntervalMs - now);
        if (waitMs > 0) {
            m_timer.start(static_cast<int>(std::min<qint64>(waitMs, INT_MAX)));
            return;
        }
        const RequestId id = m_waiting.front();
        m_waiting.pop_front();
        m_lastStartMs = now;
        launch(id);
    }
}

void FetchQueue::launch(RequestId id)
{
    const auto it = m_pending.find(id);
    if (it == m_pending.end())
        return;
    Pending &pending = it->second;
    pending.reply = m_http.get(pending.request);
    HttpReply *reply = pending.reply.get();
    connect(reply, &HttpReply::dataReceived, this,
            [this, id](const QByteArray &chunk) { onData(id, chunk); });
    connect(reply, &HttpReply::finished, this, [this, id] { onFinished(id); });
}

void FetchQueue::onData(RequestId id, const QByteArray &chunk)
{
    const auto it = m_pending.find(id);
    if (it == m_pending.end())
        return;
    it->second.body += chunk;
    if (it->second.body.size() <= MaxBodyBytes)
        return;
    Pending pending = std::move(it->second);
    m_pending.erase(it);
    disposeReply(pending.reply);
    pending.handler(makeError(ErrorCode::Parse, u"response too large"_s));
}

void FetchQueue::onFinished(RequestId id)
{
    const auto it = m_pending.find(id);
    if (it == m_pending.end())
        return;
    Pending pending = std::move(it->second);
    m_pending.erase(it);

    const Result<void> transport = pending.reply->result();
    HttpResponse response;
    response.statusCode = pending.reply->statusCode();
    response.headers = pending.reply->headers();
    response.body = std::move(pending.body);
    const QByteArray retryAfter = pending.reply->header("Retry-After");
    disposeReply(pending.reply);

    if (!transport) {
        pending.handler(transport.error());
        return;
    }
    if (response.statusCode == parse::http::TooManyRequests) {
        const qint64 waitMs = backOff(retryAfter);
        qCWarning(lcCatalog) << "rate limited by" << pending.request.url.host() << "for" << waitMs
                             << "ms";
        pending.handler(makeError(ErrorCode::Network,
                                  u"The catalogue asked to slow down; try again in %1 s"_s.arg(
                                      (waitMs + parse::MsPerSecond - 1) / parse::MsPerSecond)));
        return;
    }
    pending.handler(std::move(response));
}

qint64 FetchQueue::backOff(const QByteArray &retryAfter)
{
    qint64 waitMs = DefaultRetryAfterMs;
    bool isNumber = false;
    const qint64 seconds = retryAfter.trimmed().toLongLong(&isNumber);
    if (isNumber && seconds >= 0) {
        waitMs = seconds * parse::MsPerSecond;
    } else if (!retryAfter.isEmpty()) {
        const QDateTime when =
            QDateTime::fromString(QString::fromLatin1(retryAfter.trimmed()), Qt::RFC2822Date);
        if (when.isValid())
            waitMs = QDateTime::currentDateTimeUtc().msecsTo(when);
    }
    waitMs = std::clamp<qint64>(waitMs, 0, MaxRetryAfterMs);
    m_blockedUntilMs = std::max(m_blockedUntilMs, m_clock.elapsed() + waitMs);
    return waitMs;
}

} // namespace dogear::catalog
