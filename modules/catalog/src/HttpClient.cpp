// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/HttpClient.h>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

HttpReply::HttpReply(QObject *parent)
    : QObject(parent)
{
}

HttpReply::~HttpReply() = default;

QByteArray HttpReply::header(QByteArrayView name) const
{
    for (const auto &[key, value] : m_headers) {
        if (key.compare(name, Qt::CaseInsensitive) == 0)
            return value;
    }
    return {};
}

Result<void> HttpReply::result() const
{
    if (!m_result)
        return makeError(ErrorCode::Unknown, u"the request has not finished"_s);
    return *m_result;
}

void HttpReply::abort()
{
    if (m_aborted || m_result)
        return;
    m_aborted = true;
    abortTransfer();
}

void HttpReply::setMetaData(int status, HttpHeaders headerList)
{
    m_statusCode = status;
    m_headers = std::move(headerList);
    m_metaDataKnown = true;
}

bool HttpReply::announceMetaData()
{
    if (m_metaDataKnown && !m_metaDataSent) {
        m_metaDataSent = true;
        Q_EMIT metaDataReady();
    }
    return !m_aborted;
}

void HttpReply::deliver(const QByteArray &chunk)
{
    if (m_aborted || m_result || !announceMetaData())
        return;
    if (!chunk.isEmpty())
        Q_EMIT dataReceived(chunk);
}

void HttpReply::finish(Result<void> outcome)
{
    if (m_aborted || m_result)
        return;
    if (outcome.ok() && !announceMetaData())
        return;
    m_result = std::move(outcome);
    Q_EMIT finished();
}

} // namespace dogear::catalog
