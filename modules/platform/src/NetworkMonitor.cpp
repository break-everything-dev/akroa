// SPDX-License-Identifier: MIT
#include <akroa/platform/NetworkMonitor.h>

namespace akroa::platform {

NetworkMonitor::~NetworkMonitor() = default;

void NetworkMonitor::setMetered(bool metered)
{
    if (metered == m_metered)
        return;
    m_metered = metered;
    Q_EMIT meteredChanged(metered);
}

} // namespace akroa::platform
