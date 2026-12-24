// SPDX-License-Identifier: MIT
#include <akroa/catalog/NetworkPolicy.h>

#include <algorithm>

namespace akroa::catalog {

using namespace Qt::StringLiterals;

namespace {

bool isServedBy(const QString &host, const QString &domain)
{
    return host.compare(domain, Qt::CaseInsensitive) == 0
        || host.endsWith(u'.' + domain, Qt::CaseInsensitive);
}

} // namespace

QStringList NetworkPolicy::servedHosts()
{
    return {u"librivox.org"_s, u"archive.org"_s, u"wikidata.org"_s};
}

NetworkPolicy::NetworkPolicy()
    : NetworkPolicy(Rules{})
{
}

NetworkPolicy::NetworkPolicy(Rules rules)
    : m_rules(std::move(rules))
{
}

QUrl NetworkPolicy::secured(const QUrl &url) const
{
    const QString host = url.host();
    const bool known = std::any_of(m_rules.hosts.cbegin(), m_rules.hosts.cend(),
                                   [&host](const QString &domain) { //
                                       return isServedBy(host, domain);
                                   });
    if (!known || (url.scheme() != "https"_L1 && url.scheme() != "http"_L1)
        || !url.userInfo().isEmpty())
        return {};
    if (!m_rules.requireHttps || url.scheme() == "https"_L1)
        return url;
    QUrl upgraded = url;
    upgraded.setScheme(u"https"_s);
    if (upgraded.port() == 80)
        upgraded.setPort(-1);
    return upgraded;
}

Result<void> NetworkPolicy::check(const QUrl &url) const
{
    if (!isOnline())
        return makeError(ErrorCode::Network, u"offline mode is on"_s);
    if (secured(url) != url || url.isEmpty())
        return makeError(ErrorCode::PermissionDenied, u"this server is not used by the app"_s);
    return ok();
}

QUrl servedUrl(const QUrl &url)
{
    static const NetworkPolicy policy;
    return policy.secured(url);
}

} // namespace akroa::catalog
