// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>

namespace dogear::platform {

/// Whether the default network costs the listener money per byte (ADR-018:
/// "Wi-Fi only" downloads and automatic downloads wait while it does).
///
/// This base class is the desktop behaviour: always unmetered. The Android
/// subclass follows ConnectivityManager. Thread-confined to the GUI thread;
/// meteredChanged() is delivered there.
class NetworkMonitor : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~NetworkMonitor() override;

    /// Mobile data, a metered hotspot, or no network at all (Android counts
    /// "none" as metered, which keeps automatic work from starting).
    [[nodiscard]] bool isMetered() const { return m_metered; }

Q_SIGNALS:
    void meteredChanged(bool metered);

protected:
    /// Updates the value; emits meteredChanged() when it differs.
    void setMetered(bool metered);

private:
    bool m_metered = false;
};

} // namespace dogear::platform
