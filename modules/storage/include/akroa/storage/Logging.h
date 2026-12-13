// SPDX-License-Identifier: MIT
#pragma once

#include <QLoggingCategory>

namespace akroa::storage {

/// Logging category `akroa.storage`. Slow queries are reported at debug
/// level; nothing personal (titles, paths, positions) is ever logged.
Q_DECLARE_LOGGING_CATEGORY(lcStorage)

} // namespace akroa::storage
