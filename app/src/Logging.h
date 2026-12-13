// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLoggingCategory>

namespace dogear::app {

/// `dogear.app`: composition root, settings, QML backend.
Q_DECLARE_LOGGING_CATEGORY(lcApp)
/// `dogear.app.scan`: the interim library scanner.
Q_DECLARE_LOGGING_CATEGORY(lcScan)

} // namespace dogear::app
