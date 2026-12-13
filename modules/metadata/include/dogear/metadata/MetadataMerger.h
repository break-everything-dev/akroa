// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Metadata.h>
#include <dogear/metadata/Evidence.h>
#include <dogear/metadata/Normalize.h>

#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

struct MergeInput {
    QList<Evidence> evidence;
    /// The book as stored. Ids, locations, cover and non-metadata fields are
    /// carried over untouched; locked fields keep their values.
    Book current;
    /// Stored provenance. Entries with `locked` are never changed (OB-16).
    QList<FieldProvenance> currentProvenance;
    QList<Chapter> currentChapters;
    qint64 durationMs = 0; ///< Total book duration, to validate and close chapters.
};

struct MergeResult {
    Book book;
    QList<Chapter> chapters;
    QList<FieldProvenance> provenance;   ///< One per resolved field, sorted by field name.
    QList<normalize::PersonName> people; ///< Contributors with sort names, in book order.
    QStringList conflicted;              ///< Runner-up reached 80 % of the winner's confidence.
    QStringList uncertain;               ///< Accepted with confidence 0.40–0.69.
};

/// Combines evidence from several sources into one book with per-field
/// provenance (research §6.5–6.6, OB-16).
///
/// Per field, equal values (after normalisation) are grouped; each evidence
/// family counts once with its strongest weight; a group's confidence is
/// 1 − Π(1 − w). Groups at or above 0.70 beat groups below it; among those,
/// the stronger MetadataSource wins (a weaker source never overrides a
/// stronger one), then the higher confidence, then the value (deterministic).
/// Below 0.40 nothing is accepted.
///
/// Pure and deterministic: the same evidence in any order gives the same
/// result. Thread-safe.
class MetadataMerger
{
public:
    [[nodiscard]] static MergeResult merge(const MergeInput &input);
};

} // namespace dogear::metadata
