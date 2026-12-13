// SPDX-License-Identifier: MIT
#pragma once

#include <QLoggingCategory>

namespace akroa::app {

/// `akroa.app`: composition root, settings, QML backend.
Q_DECLARE_LOGGING_CATEGORY(lcApp)
/// `akroa.app.scan`: the interim library scanner.
Q_DECLARE_LOGGING_CATEGORY(lcScan)

} // namespace akroa::app
