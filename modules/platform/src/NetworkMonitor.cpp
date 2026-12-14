// SPDX-License-Identifier: MIT
#include <dogear/platform/NetworkMonitor.h>

namespace dogear::platform {

NetworkMonitor::~NetworkMonitor() = default;

void NetworkMonitor::setMetered(bool metered)
{
    if (metered == m_metered)
        return;
    m_metered = metered;
    Q_EMIT meteredChanged(metered);
}

} // namespace dogear::platform
