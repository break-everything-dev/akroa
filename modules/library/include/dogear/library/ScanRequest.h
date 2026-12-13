// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>

#include <QList>
#include <QMetaType>
#include <QString>

namespace dogear::library {

/// What a scan should cover.
struct ScanRequest {
    /// Library roots to scan; empty = every enabled root.
    QList<LibraryRootId> roots;
    /// Re-read every book even when its files look unchanged (sizes and
    /// mtimes). User-locked fields and user covers still win.
    bool force = false;

    friend bool operator==(const ScanRequest &, const ScanRequest &) = default;
};

/// Where a running scan is. Sent as a value through queued signals.
struct ScanProgress {
    int rootsDone = 0;
    int rootsTotal = 0;
    int itemsDone = 0;  ///< Books and archives of the current root.
    int itemsTotal = 0; ///< 0 while the root is being walked.
    QString rootName;   ///< Display name of the current root.

    /// 0..1 over all roots, or −1 while nothing can be estimated.
    [[nodiscard]] double fraction() const
    {
        if (rootsTotal <= 0)
            return -1.0;
        const double inRoot = itemsTotal > 0 ? double(itemsDone) / itemsTotal : 0.0;
        return (rootsDone + inRoot) / rootsTotal;
    }

    friend bool operator==(const ScanProgress &, const ScanProgress &) = default;
};

} // namespace dogear::library

Q_DECLARE_METATYPE(dogear::library::ScanRequest)
Q_DECLARE_METATYPE(dogear::library::ScanProgress)
