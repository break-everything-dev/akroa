// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>
#include <dogear/recommend/Features.h>

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <array>

namespace dogear::recommend {

/// How much the listener likes one value of one dimension, with the evidence
/// behind it so the UI can explain ("you finished 3 books by Jane Austen").
struct Affinity {
    QString key;   ///< Normalised feature value.
    QString label; ///< Display form.
    /// -1 (avoids) .. 0 (no evidence) .. +1 (reliably enjoys).
    double weight = 0.0;
    /// Recency-weighted amount of listening behind the weight. Comparable
    /// within a dimension: evidence / total is the share of listening.
    double evidence = 0.0;
    int booksStarted = 0; ///< Books with this value the listener touched.
    int booksFinished = 0;
    int timesRelistened = 0; ///< Completions beyond the first, summed.
    int booksAbandoned = 0;

    friend bool operator==(const Affinity &, const Affinity &) = default;
};

/// The listener's taste: weighted affinities per feature dimension.
/// A plain value: inspectable, comparable and serialisable. Build one with
/// buildTasteProfile().
class TasteProfile
{
public:
    /// Version written by toJson() and required by fromJson().
    static constexpr int FormatVersion = 1;

    /// True when there is no positive evidence at all: recommendations fall
    /// back to the non-personalised cold-start path.
    [[nodiscard]] bool isEmpty() const { return m_engagedBooks <= 0; }

    /// Books that count in favour of something (started in earnest, finished).
    [[nodiscard]] int engagedBooks() const { return m_engagedBooks; }
    void setEngagedBooks(int count) { m_engagedBooks = count; }

    [[nodiscard]] QDateTime builtAt() const { return m_builtAt; } ///< UTC.
    void setBuiltAt(const QDateTime &when) { m_builtAt = when.toUTC(); }

    /// All affinities of a dimension, strongest first.
    [[nodiscard]] const QList<Affinity> &affinities(FeatureDimension dimension) const;
    /// Replaces a dimension. Entries are re-sorted (weight, evidence, key);
    /// entries with an empty or repeated key are dropped.
    void setAffinities(FeatureDimension dimension, QList<Affinity> affinities);

    /// The affinity for @p key, or nullptr. The pointer is valid until the
    /// profile is modified.
    [[nodiscard]] const Affinity *find(FeatureDimension dimension, const QString &key) const;
    /// Weight for @p key; 0 when the profile knows nothing about it.
    [[nodiscard]] double weight(FeatureDimension dimension, const QString &key) const;
    /// The strongest positive affinities of a dimension, at most @p count.
    [[nodiscard]] QList<Affinity> top(FeatureDimension dimension, int count) const;

    [[nodiscard]] QJsonObject toJson() const;
    /// ErrorCode::Unsupported for another format version, ErrorCode::Parse
    /// for a malformed document. Unknown members are ignored.
    [[nodiscard]] static Result<TasteProfile> fromJson(const QJsonObject &json);

    friend bool operator==(const TasteProfile &left, const TasteProfile &right)
    {
        return left.m_engagedBooks == right.m_engagedBooks && left.m_builtAt == right.m_builtAt
            && left.m_affinities == right.m_affinities;
    }

private:
    int m_engagedBooks = 0;
    QDateTime m_builtAt;
    std::array<QList<Affinity>, FeatureDimensionCount> m_affinities;
    /// key -> position in m_affinities, per dimension. Lookup only.
    std::array<QHash<QString, qsizetype>, FeatureDimensionCount> m_index;
};

} // namespace dogear::recommend
