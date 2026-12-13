// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace dogear::storage::detail {

/// Natural key for names and search text: accents removed, case folded,
/// white space simplified. "  Émile ZOLA " -> "emile zola". SQLite's NOCASE
/// only folds ASCII, so keys are computed here and stored.
[[nodiscard]] QString nameKey(const QString &text);

/// @p key with LIKE's wildcards made literal, for `LIKE ? ESCAPE '\'`.
[[nodiscard]] QString likeEscaped(const QString &key);

/// "?, ?, ?" with @p count placeholders.
[[nodiscard]] QString placeholders(qsizetype count);

} // namespace dogear::storage::detail
