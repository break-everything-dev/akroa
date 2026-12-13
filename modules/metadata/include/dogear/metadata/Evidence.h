// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Metadata.h>
#include <dogear/metadata/FileTags.h>

#include <QLatin1StringView>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>

namespace dogear::metadata {

/// Which extractor produced a piece of evidence. Decides the base weights
/// (research §6.5) and which evidence counts as one "family" when values
/// are combined (all tag rows of a book count once, all path rows count once).
enum class EvidenceKind {
    User,
    AbsJson,      ///< Audiobookshelf metadata.json
    Opf,          ///< metadata.opf / content.opf
    Nfo,          ///< *.nfo
    DescTxt,      ///< desc.txt
    ReaderTxt,    ///< reader.txt
    CueSheet,     ///< *.cue
    FfMetadata,   ///< ;FFMETADATA1 chapter files
    IaMeta,       ///< <identifier>_meta.xml
    IaFiles,      ///< <identifier>_files.xml
    TagDedicated, ///< NARRATOR, SERIES, ASIN ... and embedded chapters
    TagGeneric,   ///< album, artist, composer, genre ...
    PathLayout,   ///< Author/Series/Title folder layout
    PathPattern,  ///< Patterns inside one folder or file name
    FileName,     ///< Per-file names (LibriVox names, track names)
    LibriVox,     ///< A matched LibriVox catalogue record
};

/// Field name used only for weights: the position within a series.
inline constexpr QLatin1StringView SequenceWeightField{"sequence"};

/// What one source says about a book. Every member is optional: empty means
/// "this source says nothing". People lists hold one person per entry, as
/// written ("Austen, Jane" is fine; the merger normalises).
struct Evidence {
    EvidenceKind kind = EvidenceKind::PathPattern;
    MetadataSource source = MetadataSource::Inferred; ///< Set by makeEvidence() from the kind.
    /// Multiplies the base weights, e.g. a catalogue match score, or < 1 when
    /// the extractor flagged the value as ambiguous. 0..1.
    double confidence = 1.0;
    QString locator; ///< Which file / key this came from; for logs and review.

    QString title;
    QString subtitle;
    QString description;
    QString language;
    QString publisher;
    int year = 0;
    QStringList authors;
    QStringList narrators;
    QStringList translators;
    QList<SeriesMembership> series;
    QStringList genres;
    QStringList topics;
    ExternalIds externalIds;
    QList<Chapter> chapters; ///< On the book's global timeline.
    QStringList fileOrder;   ///< Play order by file name (cue sheets, IA lists).
    QString coverPath;       ///< Cover file named by the source (OPF guide), relative.
    std::optional<bool> abridged;

    /// Per-field base weights replacing the §6.5 table for this evidence,
    /// keyed by dogear::field names or SequenceWeightField.
    QMap<QString, double> fieldWeights;
    /// Keys and values as found, for debugging and recognisers.
    QList<RawTag> raw;

    [[nodiscard]] QStringList rawValues(const QString &key) const;
};

/// A new Evidence with kind, source and locator set.
[[nodiscard]] Evidence makeEvidence(EvidenceKind kind, const QString &locator = {});

/// The core MetadataSource an evidence kind reports as.
[[nodiscard]] MetadataSource sourceFor(EvidenceKind kind);

/// Evidence kinds that count once when combining (tags, path, ...).
[[nodiscard]] int familyOf(EvidenceKind kind);

/// Base weight of §6.5 for @p field (a dogear::field name or
/// SequenceWeightField); 0 when the kind does not provide the field.
[[nodiscard]] double baseWeight(EvidenceKind kind, const QString &field);

/// Effective weight: the evidence's override or the base weight, times its
/// confidence.
[[nodiscard]] double weightOf(const Evidence &evidence, const QString &field);

/// Book-level evidence from the tags of all audio files of one book, in play
/// order (§1.1, §6.5, §6.6 rule 8): majority values across files, weights by
/// tag convention, halved for values present in fewer than 60 % of files.
/// Returns up to two items: TagDedicated and TagGeneric.
[[nodiscard]] QList<Evidence> evidenceFromTags(const QList<FileTags> &filesInPlayOrder,
                                               const QStringList &fileNames = {});

/// Chapters on the global timeline: each file's embedded chapters shifted by
/// the durations before it, or one chapter per file named from its title tag
/// or file name.
[[nodiscard]] QList<Chapter> chaptersFromFiles(const QList<FileTags> &filesInPlayOrder,
                                               const QStringList &fileNames = {});

} // namespace dogear::metadata
