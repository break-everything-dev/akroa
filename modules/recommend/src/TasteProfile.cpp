// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/TasteProfile.h>

#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>

namespace dogear::recommend {

namespace {

namespace member {
constexpr QLatin1StringView Version{"version"};
constexpr QLatin1StringView BuiltAt{"builtAt"};
constexpr QLatin1StringView EngagedBooks{"engagedBooks"};
constexpr QLatin1StringView Dimensions{"dimensions"};
constexpr QLatin1StringView Key{"key"};
constexpr QLatin1StringView Label{"label"};
constexpr QLatin1StringView Weight{"weight"};
constexpr QLatin1StringView Evidence{"evidence"};
constexpr QLatin1StringView Started{"started"};
constexpr QLatin1StringView Finished{"finished"};
constexpr QLatin1StringView Relistened{"relistened"};
constexpr QLatin1StringView Abandoned{"abandoned"};
} // namespace member

std::size_t slot(FeatureDimension dimension)
{
    return static_cast<std::size_t>(dimension);
}

bool strongerFirst(const Affinity &left, const Affinity &right)
{
    if (left.weight != right.weight)
        return left.weight > right.weight;
    if (left.evidence != right.evidence)
        return left.evidence > right.evidence;
    return left.key < right.key;
}

QJsonObject affinityToJson(const Affinity &affinity)
{
    QJsonObject object;
    object.insert(member::Key, affinity.key);
    object.insert(member::Label, affinity.label);
    object.insert(member::Weight, affinity.weight);
    object.insert(member::Evidence, affinity.evidence);
    object.insert(member::Started, affinity.booksStarted);
    object.insert(member::Finished, affinity.booksFinished);
    object.insert(member::Relistened, affinity.timesRelistened);
    object.insert(member::Abandoned, affinity.booksAbandoned);
    return object;
}

Result<Affinity> affinityFromJson(const QJsonValue &value)
{
    if (!value.isObject())
        return makeError(ErrorCode::Parse, QStringLiteral("Affinity is not an object"));
    const QJsonObject object = value.toObject();
    Affinity affinity;
    affinity.key = object.value(member::Key).toString();
    if (affinity.key.isEmpty())
        return makeError(ErrorCode::Parse, QStringLiteral("Affinity without a key"));
    affinity.label = object.value(member::Label).toString(affinity.key);
    affinity.weight = std::clamp(object.value(member::Weight).toDouble(), -1.0, 1.0);
    affinity.evidence = std::max(0.0, object.value(member::Evidence).toDouble());
    affinity.booksStarted = object.value(member::Started).toInt();
    affinity.booksFinished = object.value(member::Finished).toInt();
    affinity.timesRelistened = object.value(member::Relistened).toInt();
    affinity.booksAbandoned = object.value(member::Abandoned).toInt();
    return affinity;
}

} // namespace

const QList<Affinity> &TasteProfile::affinities(FeatureDimension dimension) const
{
    return m_affinities[slot(dimension)];
}

void TasteProfile::setAffinities(FeatureDimension dimension, QList<Affinity> affinities)
{
    std::sort(affinities.begin(), affinities.end(), strongerFirst);

    QList<Affinity> &stored = m_affinities[slot(dimension)];
    QHash<QString, qsizetype> &index = m_index[slot(dimension)];
    stored.clear();
    index.clear();
    stored.reserve(affinities.size());
    index.reserve(affinities.size());
    for (Affinity &affinity : affinities) {
        if (affinity.key.isEmpty() || index.contains(affinity.key))
            continue;
        index.insert(affinity.key, stored.size());
        stored.append(std::move(affinity));
    }
}

const Affinity *TasteProfile::find(FeatureDimension dimension, const QString &key) const
{
    const QHash<QString, qsizetype> &index = m_index[slot(dimension)];
    const auto it = index.constFind(key);
    if (it == index.cend())
        return nullptr;
    return &m_affinities[slot(dimension)].at(it.value());
}

double TasteProfile::weight(FeatureDimension dimension, const QString &key) const
{
    const Affinity *affinity = find(dimension, key);
    return affinity ? affinity->weight : 0.0;
}

QList<Affinity> TasteProfile::top(FeatureDimension dimension, int count) const
{
    QList<Affinity> strongest;
    for (const Affinity &affinity : affinities(dimension)) {
        if (strongest.size() >= count || affinity.weight <= 0.0)
            break;
        strongest.append(affinity);
    }
    return strongest;
}

QJsonObject TasteProfile::toJson() const
{
    QJsonObject dimensions;
    for (const FeatureDimension dimension : AllFeatureDimensions) {
        QJsonArray entries;
        for (const Affinity &affinity : affinities(dimension))
            entries.append(affinityToJson(affinity));
        dimensions.insert(dimensionName(dimension), entries);
    }

    QJsonObject root;
    root.insert(member::Version, FormatVersion);
    root.insert(member::BuiltAt, m_builtAt.toString(Qt::ISODateWithMs));
    root.insert(member::EngagedBooks, m_engagedBooks);
    root.insert(member::Dimensions, dimensions);
    return root;
}

Result<TasteProfile> TasteProfile::fromJson(const QJsonObject &json)
{
    const int version = json.value(member::Version).toInt(-1);
    if (version != FormatVersion) {
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("Taste profile format %1 is not supported").arg(version));
    }
    const QJsonValue dimensions = json.value(member::Dimensions);
    if (!dimensions.isObject())
        return makeError(ErrorCode::Parse, QStringLiteral("Taste profile has no dimensions"));

    TasteProfile profile;
    profile.m_engagedBooks = std::max(0, json.value(member::EngagedBooks).toInt());
    profile.m_builtAt =
        QDateTime::fromString(json.value(member::BuiltAt).toString(), Qt::ISODateWithMs).toUTC();

    const QJsonObject byName = dimensions.toObject();
    for (auto it = byName.constBegin(); it != byName.constEnd(); ++it) {
        const std::optional<FeatureDimension> dimension = dimensionFromName(it.key());
        if (!dimension)
            continue; // Written by a newer version; nothing we can score on.
        if (!it.value().isArray())
            return makeError(ErrorCode::Parse, QStringLiteral("Dimension is not an array"));

        QList<Affinity> affinities;
        const QJsonArray entries = it.value().toArray();
        for (const QJsonValue &entry : entries) {
            Result<Affinity> affinity = affinityFromJson(entry);
            if (!affinity)
                return affinity.error();
            affinities.append(std::move(affinity).value());
        }
        profile.setAffinities(*dimension, std::move(affinities));
    }
    return profile;
}

} // namespace dogear::recommend
