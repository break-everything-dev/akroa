// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArrayView>
#include <QDate>
#include <QDateTime>
#include <QString>
#include <QStringView>
#include <QTime>

#include <optional>

namespace dogear::containers {

/// Longest entry path accepted, in UTF-16 code units. Longer ones are
/// skipped: no real audiobook needs them and it bounds memory per entry.
inline constexpr qsizetype MaxEntryPathLength = 4096;

/// Brings a path from an archive header into the form ArchiveEntry::path
/// documents: '/' separated, without leading or trailing '/' and without
/// empty or "." segments.
///
/// Returns nullopt for paths that must not be used: with a ".." segment,
/// with an embedded NUL, longer than MaxEntryPathLength, or empty after
/// normalisation (the archive's root).
[[nodiscard]] std::optional<QString> normalisedEntryPath(QStringView raw);

/// True when @p bytes is well-formed UTF-8 (no overlong forms, surrogates
/// or truncated sequences).
[[nodiscard]] bool isValidUtf8(QByteArrayView bytes);

/// IBM code page 437, the encoding of ZIP names without the UTF-8 flag.
[[nodiscard]] QString decodeCp437(QByteArrayView bytes);

/// For names whose encoding the archive does not declare: UTF-8 when the
/// bytes are valid UTF-8 (many tools write it without saying so), code page
/// 437 otherwise.
[[nodiscard]] QString decodeUndeclaredName(QByteArrayView bytes);

[[nodiscard]] QDateTime utcFromSecsSinceEpoch(qint64 secs);
[[nodiscard]] QDateTime utcDateTime(QDate date, QTime time);

} // namespace dogear::containers
