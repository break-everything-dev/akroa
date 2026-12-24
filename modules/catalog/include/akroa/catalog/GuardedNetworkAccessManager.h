// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/catalog/NetworkPolicy.h>

#include <QNetworkAccessManager>

namespace akroa::catalog {

/// A QNetworkAccessManager that asks the NetworkPolicy before every request
/// and before following every redirect. The app gives it to NetworkHttpClient
/// and to QML (cover images). http addresses of a served host are upgraded to
/// https; everything else that the policy refuses fails without a connection.
///
/// @p policy must outlive this object. Thread-confined, as its base class.
class GuardedNetworkAccessManager : public QNetworkAccessManager
{
    Q_OBJECT

public:
    explicit GuardedNetworkAccessManager(const NetworkPolicy &policy, QObject *parent = nullptr);

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request,
                                 QIODevice *outgoingData) override;

private:
    const NetworkPolicy &m_policy;
};

} // namespace akroa::catalog
