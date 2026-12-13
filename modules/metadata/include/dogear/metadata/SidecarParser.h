// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>
#include <dogear/metadata/Evidence.h>

#include <QByteArray>
#include <QList>
#include <QString>

namespace dogear::metadata {

/// Sidecar text files that describe a book (research §1.2).
enum class SidecarKind {
    Unknown,
    AbsJson,    ///< metadata.json (Audiobookshelf)
    Opf,        ///< *.opf
    Nfo,        ///< *.nfo
    DescTxt,    ///< desc.txt
    ReaderTxt,  ///< reader.txt
    CueSheet,   ///< *.cue
    FfMetadata, ///< ;FFMETADATA1 files
    IaMeta,     ///< *_meta.xml
    IaFiles,    ///< *_files.xml
};

/// One `<file>` of an Internet Archive `_files.xml`.
struct IaFile {
    QString name;
    QString source; ///< "original", "derivative", "metadata"
    QString format; ///< "64Kbps MP3", "Ogg Vorbis", ...
    QString original;
    QString md5; ///< Lower-case hex.
    QString sha1;
    qint64 sizeBytes = -1;
    qint64 lengthMs = 0;
    QString title;
    QString album;
    QString creator;
    QString genre;
    int track = 0;
};

struct IaFileList {
    QString identifier; ///< From the item's own *_meta.xml / *_files.xml entries.
    QList<IaFile> files;

    /// Original audio files, by track number then natural name order.
    [[nodiscard]] QList<IaFile> originalAudio() const;
};

/// Parsers for sidecar files. Input is the file's bytes; nothing is opened
/// here. All functions are pure and thread-safe; malformed input gives an
/// error (ErrorCode::Parse), never a crash.
class SidecarParser
{
public:
    /// Kind from the file name, or from the first bytes when the name is not
    /// conclusive (";FFMETADATA1").
    [[nodiscard]] static SidecarKind detect(const QString &fileName, const QByteArray &head = {});

    /// Dispatches to the parser for @p kind.
    [[nodiscard]] static Result<Evidence> parse(SidecarKind kind, const QByteArray &bytes,
                                                const QString &locator = {});

    [[nodiscard]] static Result<Evidence> parseAbsJson(const QByteArray &bytes);
    [[nodiscard]] static Result<Evidence> parseOpf(const QByteArray &bytes);
    /// Key/value NFO (Audiobookshelf style) or XML album.nfo. Rejects files
    /// with fewer than two recognised keys (scene boilerplate).
    [[nodiscard]] static Result<Evidence> parseNfo(const QByteArray &bytes);
    [[nodiscard]] static Result<Evidence> parseDescTxt(const QByteArray &bytes);
    [[nodiscard]] static Result<Evidence> parseReaderTxt(const QByteArray &bytes);
    /// Chapters are global only for a single-FILE sheet; with several FILE
    /// entries they become Evidence::fileOrder instead. The last chapter's
    /// end is left equal to its start (unknown) unless @p durationMs > 0.
    [[nodiscard]] static Result<Evidence> parseCue(const QByteArray &bytes, qint64 durationMs = 0);
    /// When a chapter has no TIMEBASE, the unit (ns or ms) whose last END is
    /// closest to @p durationMs is used; milliseconds when the duration is 0.
    [[nodiscard]] static Result<Evidence> parseFfMetadata(const QByteArray &bytes,
                                                          qint64 durationMs = 0);
    [[nodiscard]] static Result<Evidence> parseIaMeta(const QByteArray &bytes);
    [[nodiscard]] static Result<IaFileList> parseIaFiles(const QByteArray &bytes);
    [[nodiscard]] static Evidence evidenceFromIaFiles(const IaFileList &list);

    /// OverDrive MediaMarkers XML -> file-relative chapters. In-chapter
    /// position markers ("Chapter 1 (05:00)", "... continued") are dropped.
    [[nodiscard]] static Result<QList<Chapter>> parseOverDriveMarkers(const QString &xml);
};

} // namespace dogear::metadata
