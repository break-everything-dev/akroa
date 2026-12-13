// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/TrackOrdering.h>

#include <dogear/core/Text.h>
#include <dogear/metadata/PathParser.h>

#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <limits>
#include <numeric>
#include <optional>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

constexpr int MaxNumberDigits = 9;

QString fileNameOf(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(u'/');
    return slash < 0 ? path : path.mid(slash + 1);
}

QList<int> identity(qsizetype n)
{
    QList<int> out(n);
    std::iota(out.begin(), out.end(), 0);
    return out;
}

QList<qint64> numbersIn(const QString &name)
{
    static const QRegularExpression number(uR"(\d+)"_s);
    QList<qint64> out;
    auto it = number.globalMatch(QFileInfo(name).completeBaseName());
    while (it.hasNext())
        out.append(it.next().captured(0).right(MaxNumberDigits).toLongLong());
    return out;
}

std::optional<QList<int>> playlistOrder(const QList<TrackInput> &tracks,
                                        const QStringList &playlist)
{
    if (playlist.size() != tracks.size())
        return std::nullopt;
    QHash<QString, int> byName;
    for (qsizetype i = 0; i < tracks.size(); ++i)
        byName.insert(fileNameOf(tracks.at(i).relativePath).toCaseFolded(), int(i));
    if (byName.size() != tracks.size())
        return std::nullopt;
    QList<int> order;
    QSet<int> used;
    for (const QString &entry : playlist) {
        QString name = entry;
        name.replace(u'\\', u'/');
        const auto it = byName.constFind(fileNameOf(name).toCaseFolded());
        if (it == byName.constEnd() || used.contains(*it))
            return std::nullopt;
        used.insert(*it);
        order.append(*it);
    }
    return order;
}

/// Tag order when every file has a track number and, per disc, the numbers
/// are unique (and, with @p requireComplete, gap-free).
std::optional<QList<int>> tagOrder(const QList<TrackInput> &tracks, const QList<int> &discs,
                                   const QList<int> &naturalRank, bool requireComplete)
{
    for (const TrackInput &t : tracks) {
        if (t.trackNumber <= 0)
            return std::nullopt;
    }
    QList<int> order = identity(tracks.size());
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (discs.at(a) != discs.at(b))
            return discs.at(a) < discs.at(b);
        if (tracks.at(a).trackNumber != tracks.at(b).trackNumber)
            return tracks.at(a).trackNumber < tracks.at(b).trackNumber;
        return naturalRank.at(a) < naturalRank.at(b);
    });
    for (qsizetype i = 1; i < order.size(); ++i) {
        const int previous = order.at(i - 1);
        const int current = order.at(i);
        if (discs.at(previous) != discs.at(current))
            continue;
        const int step = tracks.at(current).trackNumber - tracks.at(previous).trackNumber;
        if (step == 0 || (requireComplete && step != 1))
            return std::nullopt;
    }
    return order;
}

/// Order by the left-most numeric column of the file names whose values vary
/// (a constant year or "80 Days" is ignored); keys must be unique per disc.
std::optional<QList<int>> fileNameOrder(const QList<TrackInput> &tracks, const QList<int> &discs,
                                        const QList<int> &naturalRank)
{
    QList<QList<qint64>> numbers;
    qsizetype minColumns = std::numeric_limits<qsizetype>::max();
    for (const TrackInput &t : tracks) {
        numbers.append(numbersIn(fileNameOf(t.relativePath)));
        minColumns = std::min(minColumns, numbers.last().size());
    }
    qsizetype column = -1;
    for (qsizetype c = 0; c < minColumns && column < 0; ++c) {
        for (const QList<qint64> &n : std::as_const(numbers)) {
            if (n.at(c) != numbers.first().at(c)) {
                column = c;
                break;
            }
        }
    }
    if (column < 0)
        return std::nullopt;
    QList<int> order = identity(tracks.size());
    const auto key = [&](int i) { return numbers.at(i).mid(column); };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (discs.at(a) != discs.at(b))
            return discs.at(a) < discs.at(b);
        const QList<qint64> ka = key(a);
        const QList<qint64> kb = key(b);
        if (ka != kb)
            return std::lexicographical_compare(ka.cbegin(), ka.cend(), kb.cbegin(), kb.cend());
        return naturalRank.at(a) < naturalRank.at(b);
    });
    for (qsizetype i = 1; i < order.size(); ++i) {
        if (discs.at(order.at(i)) == discs.at(order.at(i - 1))
            && key(order.at(i)) == key(order.at(i - 1)))
            return std::nullopt;
    }
    return order;
}

} // namespace

TrackOrder TrackOrdering::order(const QList<TrackInput> &tracks, const QStringList &playlist)
{
    TrackOrder result;
    QList<int> pathDiscs;
    for (const TrackInput &t : tracks)
        pathDiscs.append(discFromPath(t.relativePath));

    QList<int> natural = identity(tracks.size());
    std::stable_sort(natural.begin(), natural.end(), [&](int a, int b) {
        if (pathDiscs.at(a) != pathDiscs.at(b))
            return pathDiscs.at(a) < pathDiscs.at(b);
        return text::naturalCompare(tracks.at(a).relativePath, tracks.at(b).relativePath) < 0;
    });
    QList<int> naturalRank(tracks.size());
    for (qsizetype i = 0; i < natural.size(); ++i)
        naturalRank[natural.at(i)] = int(i);
    result.order = natural;
    if (tracks.size() <= 1)
        return result;

    if (const auto order = playlistOrder(tracks, playlist)) {
        result.order = *order;
        result.basis = OrderBasis::Playlist;
        return result;
    }

    QList<int> tagDiscs;
    for (qsizetype i = 0; i < tracks.size(); ++i)
        tagDiscs.append(tracks.at(i).discNumber > 0 ? tracks.at(i).discNumber : pathDiscs.at(i));
    if (const auto order = tagOrder(tracks, tagDiscs, naturalRank, false);
        order && *order == natural) {
        result.basis = OrderBasis::Tags;
        return result;
    }
    if (const auto order = tagOrder(tracks, tagDiscs, naturalRank, true)) {
        result.order = *order;
        result.basis = OrderBasis::Tags;
        return result;
    }
    if (const auto order = fileNameOrder(tracks, pathDiscs, naturalRank)) {
        result.order = *order;
        result.basis = OrderBasis::FileNameNumbers;
        return result;
    }
    result.needsReview = true;
    return result;
}

int TrackOrdering::discFromPath(const QString &relativePath)
{
    const QStringList segments = relativePath.split(u'/', Qt::SkipEmptyParts);
    for (qsizetype i = segments.size() - 2; i >= 0; --i) {
        if (const int disc = PathParser::discNumber(segments.at(i)); disc > 0)
            return disc;
    }
    if (segments.isEmpty())
        return 0;
    static const QRegularExpression token(uR"((?:^|[^a-z])(?:cd|dis[ck])[\s._-]*(\d{1,3})(?!\d))"_s,
                                          QRegularExpression::CaseInsensitiveOption);
    const auto m = token.match(QFileInfo(segments.last()).completeBaseName());
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

} // namespace dogear::metadata
