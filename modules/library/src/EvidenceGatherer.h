// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Walker.h"

#include <dogear/core/Book.h>
#include <dogear/library/LibraryConfig.h>
#include <dogear/metadata/Evidence.h>
#include <dogear/metadata/FileTags.h>

#include <QByteArray>
#include <QList>

#include <atomic>

namespace dogear::library::detail {

/// A cover image ready to be stored, best first.
struct CoverImage {
    CoverSource source = CoverSource::None;
    QByteArray bytes;
};

/// What the metadata module says about one candidate book.
struct Analysis {
    QList<int> playOrder;           ///< Indices into Candidate::audio.
    QList<metadata::FileTags> tags; ///< Play order; pictures only for the first files.
    QList<metadata::Evidence> evidence;
    QList<Chapter> fileChapters; ///< chaptersFromFiles() over all tracks.
    qint64 durationMs = 0;
    QList<CoverImage> covers; ///< At most a few candidates, best first.
    int tagReads = 0;
    bool cancelled = false;
};

/// Reads tags (every file's duration and chapters; book-level evidence from
/// a representative subset), sidecars, the path, the LibriVox recogniser and
/// a download manifest, orders the tracks and ranks cover candidates.
/// Read-only; thread-safe.
[[nodiscard]] Analysis analyse(const Candidate &candidate, const BookSource &source,
                               const LibraryConfig &config, const std::atomic_bool &cancel);

} // namespace dogear::library::detail
