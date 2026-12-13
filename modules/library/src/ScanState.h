// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>

#include <QString>

namespace dogear::library::detail {

/// AppStateRepository key under which the scanner keeps a book's scan
/// signature (sizes and mtimes of its files when it was last read). Removing
/// it makes the next scan re-read the book.
[[nodiscard]] inline QString scanSignatureKey(BookId book)
{
    return QStringLiteral("library.scanSignature.") + QString::number(book.value());
}

} // namespace dogear::library::detail
