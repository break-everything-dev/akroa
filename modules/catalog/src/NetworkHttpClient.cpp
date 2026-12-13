// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/NetworkHttpClient.h>

#include "Logging.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

// QNetworkReply::NetworkError groups: 201-299 content errors and 401-499
// server errors are HTTP statuses (404, 500 ...), i.e. a complete response.
constexpr int FirstContentError = QNetworkReply::ContentAccessDenied;
constexpr int LastContentError = QNetworkReply::UnknownContentError;
constexpr int FirstServerError = QNetworkReply::InternalServerError;
constexpr int LastServerError = QNetworkReply::UnknownServerError;

bool isHttpStatus(QNetworkReply::NetworkError error)
{
    const int code = static_cast<int>(error);
    return (code >= FirstContentError && code <= LastContentError)
        || (code >= FirstServerError && code <= LastServerError);
}

class NetworkReply final : public HttpReply
{
public:
    explicit NetworkReply(QNetworkReply *reply)
        : m_reply(reply)
    {
        connect(reply, &QNetworkReply::readyRead, this, [this] { onReadyRead(); });
        connect(reply, &QNetworkReply::finished, this, [this] { onFinished(); });
    }

    ~NetworkReply() override
    {
        if (m_reply) {
            m_reply->disconnect(this);
            m_reply->abort();
            m_reply->deleteLater();
        }
    }

    NetworkReply(const NetworkReply &) = delete;
    NetworkReply &operator=(const NetworkReply &) = delete;

protected:
    void abortTransfer() override
    {
        if (!m_reply)
            return;
        m_reply->disconnect(this);
        m_reply->abort();
    }

private:
    void captureMetaData()
    {
        if (m_haveMetaData)
            return;
        const QVariant status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (!status.isValid())
            return;
        m_haveMetaData = true;
        setMetaData(status.toInt(), m_reply->rawHeaderPairs());
    }

    void onReadyRead()
    {
        captureMetaData();
        if (m_haveMetaData)
            deliver(m_reply->readAll());
    }

    void onFinished()
    {
        captureMetaData();
        const QNetworkReply::NetworkError error = m_reply->error();
        if (m_haveMetaData && (error == QNetworkReply::NoError || isHttpStatus(error))) {
            deliver(m_reply->readAll());
            finish(ok());
            return;
        }
        if (error == QNetworkReply::OperationCanceledError
            || error == QNetworkReply::TimeoutError) {
            finish(makeError(ErrorCode::Timeout, u"the server stopped answering"_s));
            return;
        }
        qCInfo(lcCatalog) << "request failed:" << error;
        finish(makeError(ErrorCode::Network, m_reply->errorString()));
    }

    QPointer<QNetworkReply> m_reply;
    bool m_haveMetaData = false;
};

} // namespace

NetworkHttpClient::NetworkHttpClient(HttpClientConfig config, QNetworkAccessManager *manager)
    : m_config(std::move(config))
    , m_manager(manager)
{
    if (m_config.userAgent.isEmpty())
        m_config.userAgent = defaultUserAgent();
    if (!m_manager) {
        m_ownedManager = std::make_unique<QNetworkAccessManager>();
        m_manager = m_ownedManager.get();
    }
}

NetworkHttpClient::~NetworkHttpClient() = default;

QByteArray NetworkHttpClient::defaultUserAgent()
{
    QString version = QCoreApplication::applicationVersion();
    if (version.isEmpty())
        version = u"dev"_s;
    const QString agent = u"Dogear/"_s + version + u" (open-source audiobook reader)"_s;
    return agent.toUtf8();
}

std::unique_ptr<HttpReply> NetworkHttpClient::get(const HttpRequest &request)
{
    QNetworkRequest networkRequest(request.url);
    networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                QNetworkRequest::NoLessSafeRedirectPolicy);
    networkRequest.setMaximumRedirectsAllowed(m_config.maxRedirects);
    networkRequest.setHeader(QNetworkRequest::UserAgentHeader, m_config.userAgent);
    if (request.timeoutMs > 0)
        networkRequest.setTransferTimeout(static_cast<int>(request.timeoutMs));
    for (const auto &[name, value] : request.headers)
        networkRequest.setRawHeader(name, value);
    if (request.rangeStartBytes >= 0) {
        const QByteArray range = "bytes=" + QByteArray::number(request.rangeStartBytes) + '-';
        networkRequest.setRawHeader("Range", range);
    }
    return std::make_unique<NetworkReply>(m_manager->get(networkRequest));
}

} // namespace dogear::catalog
