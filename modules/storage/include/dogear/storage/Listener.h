// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtGlobal>

namespace dogear::storage {

/// Who is listening (ADR-020). Progress, bookmarks and listening history are
/// recorded per listener so that profiles on a shared device can be added
/// without migrating history. There is no profile feature yet: everything
/// uses DefaultListener, and repositories take it as a defaulted argument.
using ListenerId = qint64;

inline constexpr ListenerId DefaultListener = 1;

} // namespace dogear::storage
