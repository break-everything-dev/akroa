// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDebug>
#include <QMetaType>
#include <QString>
#include <QUrl>

namespace dogear {

/// Names one readable stream of audio bytes, wherever it lives:
///
///  - a plain file            container = file:///books/a/01.mp3      entry = ""
///  - a file inside an archive container = file:///books/a.zip         entry = "a/01.mp3"
///  - an Android SAF document container = content://...               entry = ""
///  - a remote stream          container = https://archive.org/...mp3  entry = ""
///
/// Locations are always URLs, never bare paths, so Android content URIs and
/// HTTP streams flow through the same code as local files.
struct MediaLocator {
    QUrl container;
    QString entryPath; ///< Path inside the archive, '/' separated. Empty otherwise.

    [[nodiscard]] static MediaLocator fromLocalFile(const QString &path);
    [[nodiscard]] static MediaLocator fromUrl(const QUrl &url);
    [[nodiscard]] static MediaLocator archiveEntry(const QUrl &archive, const QString &entry);

    [[nodiscard]] bool isValid() const { return container.isValid() && !container.isEmpty(); }
    [[nodiscard]] bool isArchiveEntry() const { return !entryPath.isEmpty(); }
    [[nodiscard]] bool isRemote() const;

    /// File name with extension, used for display and as a format hint
    /// ("01.mp3"). For archive entries this is the entry's file name.
    [[nodiscard]] QString fileName() const;

    /// Lower-case extension without the dot ("mp3"), or empty.
    [[nodiscard]] QString suffix() const;

    friend bool operator==(const MediaLocator &, const MediaLocator &) = default;
};

QDebug operator<<(QDebug debug, const MediaLocator &locator);

} // namespace dogear

Q_DECLARE_METATYPE(dogear::MediaLocator)
