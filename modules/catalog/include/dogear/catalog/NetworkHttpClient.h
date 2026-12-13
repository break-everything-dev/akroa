// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/HttpClient.h>

#include <QByteArray>

#include <memory>

class QNetworkAccessManager;

namespace dogear::catalog {

struct HttpClientConfig {
    /// Sent with every request (LibriVox, IA and Wikimedia all ask for a
    /// descriptive one). Empty selects NetworkHttpClient::defaultUserAgent().
    QByteArray userAgent;
    int maxRedirects = 10;
};

/// HttpClient over QNetworkAccessManager. Follows redirects that do not
/// downgrade from https, never ignores TLS errors, applies the per-request
/// inactivity timeout. Thread-confined to the thread that created it.
class NetworkHttpClient final : public HttpClient
{
public:
    /// @p manager is used when given (not owned; must outlive this object),
    /// otherwise an own manager is created.
    explicit NetworkHttpClient(HttpClientConfig config = {},
                               QNetworkAccessManager *manager = nullptr);
    ~NetworkHttpClient() override;
    NetworkHttpClient(const NetworkHttpClient &) = delete;
    NetworkHttpClient &operator=(const NetworkHttpClient &) = delete;

    [[nodiscard]] std::unique_ptr<HttpReply> get(const HttpRequest &request) override;

    /// "Dogear/<application version> (open-source audiobook reader)".
    [[nodiscard]] static QByteArray defaultUserAgent();

private:
    HttpClientConfig m_config;
    std::unique_ptr<QNetworkAccessManager> m_ownedManager;
    QNetworkAccessManager *m_manager = nullptr;
};

} // namespace dogear::catalog
