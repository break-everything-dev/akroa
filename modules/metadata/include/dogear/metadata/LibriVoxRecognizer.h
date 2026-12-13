// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/metadata/Evidence.h>
#include <dogear/metadata/FileTags.h>
#include <dogear/metadata/SidecarParser.h>

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

namespace dogear::metadata {

/// Parts of a LibriVox file name `<slug>_<section>_<author>[_<kbps>kb].mp3`.
struct LibriVoxFileName {
    QString slug;
    int section = 0;
    int subSection = 0; ///< Second numeric group of two-level projects, else 0.
    QString authorToken;
    int bitrateKbps = 0;
};

struct LibriVoxInput {
    QString containerName;                ///< Book folder or archive file name, no path.
    QStringList audioFileNames;           ///< Base names of the audio files.
    QList<FileTags> tags;                 ///< Any subset of the files' tags.
    std::optional<Evidence> iaMeta;       ///< Parsed *_meta.xml.
    std::optional<IaFileList> iaFiles;    ///< Parsed *_files.xml.
    QMap<QString, QString> md5ByFileName; ///< Local hashes (lower-case hex), for S1.
};

struct LibriVoxMatch {
    bool isLibriVox = false; ///< confidence >= 0.5
    double confidence = 0.0;
    QString iaIdentifier;       ///< "count_monte_cristo_0711_librivox"
    QString librivoxId;         ///< Numeric id; offline only when a source states it.
    QString librivoxUrl;        ///< Catalogue page found in a description.
    QString slug;               ///< From the file names.
    QString authorToken;        ///< Author surname token from the file names.
    QList<int> sections;        ///< Section per audio file, in input order (0 = unknown).
    QStringList matchedSignals; ///< "S1" … "S5" of research §4.
};

/// Recognises LibriVox / Internet Archive downloads from local evidence only
/// (research §4, signals S1–S5). Pure and thread-safe.
class LibriVoxRecognizer
{
public:
    [[nodiscard]] static LibriVoxMatch recognize(const LibriVoxInput &input);

    [[nodiscard]] static std::optional<LibriVoxFileName> parseFileName(const QString &name);

    /// IA identifier from a folder/zip name ("x_0711_librivox_64kb_mp3.zip"
    /// -> "x_0711_librivox"); empty when the name does not match.
    [[nodiscard]] static QString iaIdentifierFromName(const QString &name);
};

} // namespace dogear::metadata
