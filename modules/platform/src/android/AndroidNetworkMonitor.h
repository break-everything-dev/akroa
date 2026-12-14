// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/platform/NetworkMonitor.h>

namespace dogear::platform::android {

/// NetworkMonitor on ConnectivityManager (Connectivity.java): the default
/// network's NOT_METERED capability, followed through a network callback.
/// One instance per process.
class AndroidNetworkMonitor final : public NetworkMonitor
{
    Q_OBJECT

public:
    explicit AndroidNetworkMonitor(QObject *parent = nullptr);
    ~AndroidNetworkMonitor() override;

    /// From the callback, queued to the GUI thread.
    void report(bool metered) { setMetered(metered); }
};

} // namespace dogear::platform::android
