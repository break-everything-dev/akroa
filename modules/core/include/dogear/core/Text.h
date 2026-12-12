// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace dogear::text {

/// "1:02:03" / "2:03". Negative input is treated as zero.
[[nodiscard]] QString formatClock(qint64 milliseconds);

/// Title without a leading article and case-folded, for sorting:
/// "The Hobbit" -> "hobbit". English, French, German, Spanish and Italian
/// articles are recognised.
[[nodiscard]] QString sortKey(const QString &title);

/// Compares names the way people expect: "Part 2" before "Part 10".
/// Case-insensitive and independent of the process locale.
/// Returns <0, 0 or >0.
[[nodiscard]] int naturalCompare(const QString &left, const QString &right);

/// Sorts in place using naturalCompare().
void naturalSort(QStringList &names);

} // namespace dogear::text
