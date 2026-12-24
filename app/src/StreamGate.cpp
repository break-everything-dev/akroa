// SPDX-License-Identifier: MIT
#include "StreamGate.h"

namespace akroa::app {

StreamGate::StreamGate(const MediaOpener &opener, const catalog::NetworkPolicy &policy)
    : m_opener(opener)
    , m_policy(policy)
{
}

std::optional<QUrl> StreamGate::directUrl(const MediaLocator &locator) const
{
    const std::optional<QUrl> url = m_opener.directUrl(locator);
    if (!url || !locator.isRemote())
        return url;
    const QUrl secured = m_policy.secured(*url);
    if (!m_policy.check(secured))
        return std::nullopt;
    return secured;
}

Result<std::unique_ptr<QIODevice>> StreamGate::open(const MediaLocator &locator) const
{
    if (locator.isRemote()) {
        if (const Result<void> allowed = m_policy.check(m_policy.secured(locator.container));
            !allowed)
            return allowed.error();
    }
    return m_opener.open(locator);
}

} // namespace akroa::app
