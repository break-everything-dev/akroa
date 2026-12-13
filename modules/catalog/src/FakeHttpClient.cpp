// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/FakeHttpClient.h>

#include "Parse.h"

#include <QTimer>

#include <algorithm>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

QString routeKey(const QUrl &url)
{
    return url.toString(QUrl::FullyEncoded);
}

class FakeReply final : public HttpReply
{
public:
    FakeReply(const FakeResponse &response, qint64 rangeStart)
        : m_chunkBytes(std::max<qint64>(response.chunkBytes, 1))
        , m_stallAfter(response.stallAfterBytes)
        , m_error(response.error)
    {
        int status = response.statusCode;
        HttpHeaders headers = response.headers;
        QByteArray body = response.body;
        if (response.acceptsRanges)
            headers.emplaceBack("Accept-Ranges", "bytes");
        if (response.acceptsRanges && rangeStart >= 0 && status == parse::http::Ok) {
            const qint64 total = body.size();
            if (rangeStart >= total) {
                status = parse::http::RangeNotSatisfiable;
                headers.emplaceBack("Content-Range", "bytes */" + QByteArray::number(total));
                body.clear();
            } else {
                status = parse::http::PartialContent;
                headers.emplaceBack("Content-Range",
                                    "bytes " + QByteArray::number(rangeStart) + '-'
                                        + QByteArray::number(total - 1) + '/'
                                        + QByteArray::number(total));
                body = body.mid(rangeStart);
            }
        }
        if (response.sendContentLength)
            headers.emplaceBack("Content-Length", QByteArray::number(body.size()));
        setMetaData(status, std::move(headers));
        m_body = std::move(body);
        QTimer::singleShot(0, this, [this] { step(); });
    }

protected:
    void abortTransfer() override { }

private:
    void step()
    {
        if (isAborted())
            return;
        const qint64 size = m_body.size();
        const qint64 limit = m_stallAfter >= 0 ? std::min(m_stallAfter, size) : size;
        if (m_offset < limit) {
            const qint64 count = std::min(m_chunkBytes, limit - m_offset);
            deliver(m_body.mid(m_offset, count));
            m_offset += count;
            QTimer::singleShot(0, this, [this] { step(); });
            return;
        }
        if (m_error) {
            finish(*m_error);
            return;
        }
        if (m_stallAfter >= 0 && m_stallAfter < size) {
            deliver(QByteArray()); // announce headers, then hang until aborted
            return;
        }
        finish(ok());
    }

    QByteArray m_body;
    qint64 m_offset = 0;
    qint64 m_chunkBytes;
    qint64 m_stallAfter;
    std::optional<Error> m_error;
};

} // namespace

FakeHttpClient::FakeHttpClient() = default;
FakeHttpClient::~FakeHttpClient() = default;

void FakeHttpClient::setResponse(const QUrl &url, FakeResponse response)
{
    m_routes.insert(routeKey(url), QList<FakeResponse>{std::move(response)});
}

void FakeHttpClient::addResponse(const QUrl &url, FakeResponse response)
{
    m_routes[routeKey(url)].append(std::move(response));
}

std::unique_ptr<HttpReply> FakeHttpClient::get(const HttpRequest &request)
{
    m_requests.append(request);
    auto route = m_routes.find(routeKey(request.url));
    if (route == m_routes.end())
        route = m_routes.find(routeKey(request.url.adjusted(QUrl::RemoveQuery)));
    FakeResponse response;
    if (route == m_routes.end() || route->isEmpty()) {
        response.statusCode = 0;
        response.error =
            makeError(ErrorCode::Network, u"no fake route for "_s + request.url.toString());
    } else {
        response = route->size() > 1 ? route->takeFirst() : route->first();
    }
    return std::make_unique<FakeReply>(response, request.rangeStartBytes);
}

} // namespace dogear::catalog
