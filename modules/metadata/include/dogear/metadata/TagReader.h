// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>
#include <dogear/metadata/FileTags.h>

#include <QIODevice>
#include <QString>

namespace dogear::metadata {

/// Reads tags, audio properties, chapters and pictures of one audio file
/// through TagLib, from any random-access QIODevice (a local file, an archive
/// entry, a QBuffer). The device is only read and seeked: nothing is ever
/// written (OB-14). Malformed input yields an error, never a crash.
///
/// Thread-safe: every call uses its own TagLib objects. Blocking; call it on
/// a worker thread.
class TagReader
{
public:
    struct Options {
        bool readPictures = true;
        /// Pictures larger than this are skipped (bytes).
        qint64 maxPictureBytes = qint64(16) * 1024 * 1024;
    };

    /// @p device must be open for reading and not sequential. Its position is
    /// changed. @p fileNameHint (a name, not a path) helps format detection
    /// and placeholder filtering.
    /// Errors: InvalidArgument (device unusable), Unsupported (unknown or
    /// unsupported container), Corrupt (not parseable / no audio stream).
    [[nodiscard]] static Result<FileTags> read(QIODevice &device, const QString &fileNameHint);
    [[nodiscard]] static Result<FileTags> read(QIODevice &device, const QString &fileNameHint,
                                               const Options &options);

    /// Container from magic bytes, falling back to the name's extension.
    [[nodiscard]] static AudioContainer detectContainer(QIODevice &device,
                                                        const QString &fileNameHint);

    /// False with TagLib < 2.2, which cannot read Matroska.
    [[nodiscard]] static bool isMatroskaSupported();

    /// "1.13.1", the TagLib this build was compiled against.
    [[nodiscard]] static QString tagLibVersion();
};

} // namespace dogear::metadata
