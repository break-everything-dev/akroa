// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDebug>
#include <QIODevice>
#include <QList>
#include <QString>
#include <QStringView>

namespace dogear::containers {

/// Archive formats that can hold a book. A single compressed file
/// (`track.mp3.gz`) is not a container and is never reported as one.
enum class ArchiveFormat {
    None, ///< Not an archive, or not one this module knows.
    Zip,  ///< Including ZIP64 and empty archives.
    SevenZip,
    Rar4,
    Rar5,
    Tar,
    TarGzip,  ///< .tar.gz, .tgz
    TarBzip2, ///< .tar.bz2, .tbz2
    TarXz,    ///< .tar.xz, .txz
    TarZstd,  ///< .tar.zst, .tzst
};

/// Cheap pre-filter for the library scanner: true when the file name has an
/// archive extension (.zip, .7z, .rar, .tar, .tar.gz, .tgz, .tar.bz2, .tbz2,
/// .tar.xz, .txz, .tar.zst, .tzst; case-insensitive). Looks at the name
/// only, and answers for formats this build cannot read as well — check
/// isFormatSupported(formatFromFileName(name)) for that.
[[nodiscard]] bool looksLikeArchive(QStringView fileName);

/// The format the extension promises; ArchiveFormat::None when it is not an
/// archive extension.
[[nodiscard]] ArchiveFormat formatFromFileName(QStringView fileName);

/// Authoritative detection. The content's signature decides; the name in
/// @p fileNameHint is consulted only where content cannot tell (an empty
/// tar archive, or a compressed stream this build cannot look into).
/// A file whose name says ".zip" but whose content is something else is
/// reported as what the content is, or None.
///
/// @p device must be open for reading and seekable. A few small reads; the
/// device's position is restored. Returns None on read errors.
[[nodiscard]] ArchiveFormat detectFormat(QIODevice &device, QStringView fileNameHint = {});

/// Whether this build can list and read @p format. ZIP always works; the
/// other formats need libarchive (and the matching compression library),
/// which is optional at build time.
[[nodiscard]] bool isFormatSupported(ArchiveFormat format);

/// All formats for which isFormatSupported() is true, in enum order.
[[nodiscard]] QList<ArchiveFormat> supportedFormats();

/// Short display name: "ZIP", "7z", "RAR", "tar.gz", …
[[nodiscard]] QString formatName(ArchiveFormat format);

QDebug operator<<(QDebug debug, ArchiveFormat format);

} // namespace dogear::containers
