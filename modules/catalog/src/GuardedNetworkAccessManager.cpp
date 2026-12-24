// SPDX-License-Identifier: MIT
#include <akroa/catalog/GuardedNetworkAccessManager.h>

#include <akroa/catalog/NetworkHttpClient.h>

#include <QNetworkReply>
#include <QNetworkRequest>

namespace akroa::catalog {

namespace {

/// A reply that fails without a connection.
class RefusedNetworkReply final : public QNetworkReply
{
public:
    RefusedNetworkReply(QNetworkAccessManager::Operation operation, const QNetworkRequest &request,
                        const QString &reason, QObject *parent)
        : QNetworkReply(parent)
    {
        setOperation(operation);
        setRequest(request);
        setUrl(request.url());
        setError(ContentAccessDenied, reason);
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        setFinished(true);
        QMetaObject::invokeMethod(
            this,
            [this]() {
                Q_EMIT errorOccurred(error());
                Q_EMIT finished();
            },
            Qt::QueuedConnection);
    }

    void abort() override { }

protected:
    qint64 readData(char *, qint64) override { return -1; }
};

} // namespace

GuardedNetworkAccessManager::GuardedNetworkAccessManager(const NetworkPolicy &policy,
                                                         QObject *parent)
    : QNetworkAccessManager(parent)
    , m_policy(policy)
{
}

QNetworkReply *GuardedNetworkAccessManager::createRequest(Operation operation,
                                                          const QNetworkRequest &request,
                                                          QIODevice *outgoingData)
{
    QNetworkRequest checked(request);
    if (const QUrl secured = m_policy.secured(request.url()); !secured.isEmpty())
        checked.setUrl(secured);
    if (const Result<void> allowed = m_policy.check(checked.url()); !allowed)
        return new RefusedNetworkReply(operation, checked, allowed.error().message, this);

    // Every redirect is checked too: the target comes from the server.
    checked.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::UserVerifiedRedirectPolicy);
    if (!checked.header(QNetworkRequest::UserAgentHeader).isValid())
        checked.setHeader(QNetworkRequest::UserAgentHeader, NetworkHttpClient::defaultUserAgent());
    QNetworkReply *reply = QNetworkAccessManager::createRequest(operation, checked, outgoingData);
    connect(reply, &QNetworkReply::redirected, this, [this, reply](const QUrl &target) {
        if (m_policy.check(target))
            Q_EMIT reply->redirectAllowed();
        else
            reply->abort();
    });
    return reply;
}

} // namespace akroa::catalog
