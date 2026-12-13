// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/metadata/FileTags.h>

#include <QIODevice>
#include <QList>

namespace akroa::metadata::detail {

struct Mp4Chapters {
    QList<Chapter> chapters; ///< File-relative, finalised.
    ChapterKind kind = ChapterKind::None;
};

/// Reads MP4 chapter marks without TagLib (TagLib < 2.3 has no MP4 chapter
/// API): the QuickTime chapter text track (preferred, what Apple players
/// read), else the Nero `chpl` atom. Every size and offset is bounds-checked
/// against the device; malformed input yields no chapters.
[[nodiscard]] Mp4Chapters readMp4Chapters(QIODevice &device, qint64 durationMs);

} // namespace akroa::metadata::detail
