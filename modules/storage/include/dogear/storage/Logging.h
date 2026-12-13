// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLoggingCategory>

namespace dogear::storage {

/// Logging category `dogear.storage`. Slow queries are reported at debug
/// level; nothing personal (titles, paths, positions) is ever logged.
Q_DECLARE_LOGGING_CATEGORY(lcStorage)

} // namespace dogear::storage
