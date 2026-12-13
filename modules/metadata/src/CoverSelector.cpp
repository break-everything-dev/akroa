// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/CoverSelector.h>

#include <dogear/core/Text.h>
#include <dogear/metadata/PathParser.h>

#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

constexpr int MinSidePx = 100;
constexpr qint64 MinBytes = 4096;
constexpr int SmallSidecarPx = 300;
constexpr int LargeEmbeddedPx = 500;
constexpr int PrefixRank = 20;
constexpr int OnlyImageRank = 30;
constexpr int RemainingRank = 40;
constexpr int UnknownExtensionRank = 99;

enum Step { PerFileSidecar = 2, FolderSidecar = 3, Embedded = 4, ElsewhereSidecar = 5 };

struct Ranked {
    CoverCandidate candidate;
    int subrank = 0;
    double quality = 0.0;
    qint64 area = 0;
    int extensionRank = UnknownExtensionRank;
    int minSide = 0; ///< 0 = unknown
};

QString dirOf(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(u'/');
    return slash < 0 ? QString() : path.left(slash);
}

QString stemOf(const QString &path)
{
    return QFileInfo(path.mid(path.lastIndexOf(u'/') + 1)).completeBaseName().toCaseFolded();
}

int extensionRank(const QString &path)
{
    static const QStringList order{u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s,
                                   u"gif"_s, u"bmp"_s,  u"tbn"_s};
    const qsizetype i = order.indexOf(QFileInfo(path).suffix().toLower());
    return i < 0 ? UnknownExtensionRank : int(i);
}

bool isUsable(const ImageFile &image)
{
    if (image.widthPx > 0 && image.heightPx > 0)
        return std::min(image.widthPx, image.heightPx) >= MinSidePx;
    return image.sizeBytes < 0 || image.sizeBytes >= MinBytes;
}

/// "Prefer square and larger" (research §3).
double qualityOf(int width, int height)
{
    if (width <= 0 || height <= 0)
        return 0.0;
    const double ratio = double(width) / double(height);
    double factor = 0.0;
    if (ratio >= 0.9 && ratio <= 1.1)
        factor = 1.0;
    else if (ratio >= 0.6 && ratio < 0.9)
        factor = 0.9;
    else if (ratio >= 0.5 && ratio <= 2.0)
        factor = 0.5;
    return double(std::min(width, height)) * factor;
}

bool isExcludedStem(const QString &stem)
{
    static const QStringList words{u"back"_s,   u"spine"_s,    u"disc"_s, u"inlay"_s,
                                   u"inside"_s, u"booklet"_s,  u"tray"_s, u"banner"_s,
                                   u"fanart"_s, u"backdrop"_s, u"logo"_s, u"landscape"_s};
    static const QRegularExpression cd(uR"((?:^|[^a-z])cd(?:[^a-z]|$))"_s);
    return cd.match(stem).hasMatch()
        || std::any_of(words.cbegin(), words.cend(),
                       [&](const QString &w) { return stem.contains(w); });
}

Ranked rankedImage(const ImageFile &image, int step, int subrank, const QString &reason)
{
    Ranked r;
    r.candidate.kind = CoverCandidate::Kind::SidecarFile;
    r.candidate.relativePath = image.relativePath;
    r.candidate.step = step;
    r.candidate.reason = reason;
    r.subrank = subrank;
    r.quality = qualityOf(image.widthPx, image.heightPx);
    r.area = qint64(image.widthPx) * image.heightPx;
    r.extensionRank = extensionRank(image.relativePath);
    r.minSide = std::min(image.widthPx, image.heightPx);
    return r;
}

/// Picture of the first file (play order) that has any: front cover, else
/// "other"/untyped, else the first.
const EmbeddedCover *firstEmbedded(const QList<EmbeddedCover> &embedded)
{
    if (embedded.isEmpty())
        return nullptr;
    const int file = std::min_element(embedded.cbegin(), embedded.cend(),
                                      [](const EmbeddedCover &a, const EmbeddedCover &b) {
                                          return a.fileIndex < b.fileIndex;
                                      })
                         ->fileIndex;
    const EmbeddedCover *best = nullptr;
    const auto score = [](const EmbeddedCover &e) {
        if (e.pictureType == EmbeddedPicture::FrontCover)
            return 0;
        if (e.pictureType == EmbeddedPicture::Other || e.pictureType == EmbeddedPicture::Untyped)
            return 1;
        return 2;
    };
    for (const EmbeddedCover &e : embedded) {
        if (e.fileIndex == file && (!best || score(e) < score(*best)))
            best = &e;
    }
    return best;
}

} // namespace

QList<CoverCandidate> CoverSelector::rank(const CoverQuery &query)
{
    QList<ImageFile> images;
    for (const ImageFile &image : query.images) {
        if (isImageFileName(image.relativePath) && isUsable(image))
            images.append(image);
    }
    const bool onlyImage = images.size() == 1;
    const QStringList stems{
        u"cover"_s,    u"folder"_s, u"front"_s,  u"poster"_s,  query.folderName.toCaseFolded(),
        u"albumart"_s, u"album"_s,  u"jacket"_s, u"default"_s, u"thumb"_s};
    static const QStringList prefixes{u"cover"_s, u"front"_s, u"folder"_s, u"albumart"_s};
    const auto namedRank = [&](const QString &stem) {
        for (qsizetype i = 0; i < stems.size(); ++i) {
            if (!stems.at(i).isEmpty() && stem == stems.at(i))
                return int(i);
        }
        for (qsizetype i = 0; i < prefixes.size(); ++i) {
            if (stem.startsWith(prefixes.at(i)))
                return PrefixRank + int(i);
        }
        return -1;
    };

    QList<Ranked> ranked;
    for (const ImageFile &image : std::as_const(images)) {
        if (!query.declaredCover.isEmpty()
            && image.relativePath.compare(query.declaredCover, Qt::CaseInsensitive) == 0)
            ranked.append(rankedImage(image, FolderSidecar, -1, u"declared by sidecar"_s));
    }

    if (query.sharedFolder) {
        for (const QString &audio : query.audioFiles) {
            const QString base = stemOf(audio);
            const QString suffixes[] = {base, base + u"-cover"_s, base + u"-poster"_s};
            for (const ImageFile &image : std::as_const(images)) {
                if (dirOf(image.relativePath) != dirOf(audio))
                    continue;
                const QString stem = stemOf(image.relativePath);
                for (int i = 0; i < 3; ++i) {
                    if (stem == suffixes[i])
                        ranked.append(rankedImage(image, PerFileSidecar, i, u"per-file sidecar"_s));
                }
            }
        }
    } else {
        QList<ImageFile> direct;
        for (const ImageFile &image : std::as_const(images)) {
            if (dirOf(image.relativePath).isEmpty())
                direct.append(image);
        }
        for (const ImageFile &image : std::as_const(direct)) {
            const QString stem = stemOf(image.relativePath);
            if (isExcludedStem(stem) && !onlyImage)
                continue;
            const int named = namedRank(stem);
            if (named >= 0)
                ranked.append(rankedImage(image, FolderSidecar, named, u"folder image: "_s + stem));
            else if (direct.size() == 1)
                ranked.append(rankedImage(image, FolderSidecar, OnlyImageRank, u"only image"_s));
            else
                ranked.append(rankedImage(image, FolderSidecar, RemainingRank, u"best image"_s));
        }

        // Step 5: the first disc folder, then artwork folders.
        QStringList discDirs;
        for (const ImageFile &image : std::as_const(images)) {
            const QString dir = dirOf(image.relativePath);
            if (!dir.isEmpty() && !dir.contains(u'/') && PathParser::discNumber(dir) > 0
                && !discDirs.contains(dir))
                discDirs.append(dir);
        }
        text::naturalSort(discDirs);
        static const QStringList artDirs{u"scans"_s, u"artwork"_s, u"covers"_s, u"art"_s};
        for (const ImageFile &image : std::as_const(images)) {
            const QString dir = dirOf(image.relativePath);
            const QString leafDir = dir.mid(dir.lastIndexOf(u'/') + 1).toCaseFolded();
            const bool inFirstDisc = !discDirs.isEmpty() && dir == discDirs.first();
            if (dir.isEmpty() || (!inFirstDisc && !artDirs.contains(leafDir)))
                continue;
            const QString stem = stemOf(image.relativePath);
            if (isExcludedStem(stem) && !onlyImage)
                continue;
            const int named = namedRank(stem);
            const int base = inFirstDisc ? 0 : 100;
            ranked.append(rankedImage(image, ElsewhereSidecar,
                                      base + (named >= 0 ? named : RemainingRank),
                                      u"image in "_s + dir));
        }
    }

    if (const EmbeddedCover *e = firstEmbedded(query.embedded)) {
        Ranked r;
        r.candidate.kind = CoverCandidate::Kind::Embedded;
        r.candidate.fileIndex = e->fileIndex;
        r.candidate.pictureIndex = e->pictureIndex;
        r.candidate.step = Embedded;
        r.candidate.reason = u"embedded picture"_s;
        r.minSide = std::min(e->widthPx, e->heightPx);
        ranked.append(r);
    }

    std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        if (a.candidate.step != b.candidate.step)
            return a.candidate.step < b.candidate.step;
        if (a.subrank != b.subrank)
            return a.subrank < b.subrank;
        if (a.quality != b.quality)
            return a.quality > b.quality;
        if (a.area != b.area)
            return a.area > b.area;
        if (a.extensionRank != b.extensionRank)
            return a.extensionRank < b.extensionRank;
        return a.candidate.relativePath < b.candidate.relativePath;
    });

    // Size override: a small sidecar loses to a large embedded front cover.
    if (!ranked.isEmpty() && ranked.first().candidate.step <= FolderSidecar
        && ranked.first().minSide > 0 && ranked.first().minSide < SmallSidecarPx) {
        const auto it = std::find_if(ranked.begin(), ranked.end(), [&](const Ranked &r) {
            if (r.candidate.kind != CoverCandidate::Kind::Embedded || r.minSide < LargeEmbeddedPx)
                return false;
            const auto source = std::find_if(query.embedded.cbegin(), query.embedded.cend(),
                                             [&](const EmbeddedCover &e) {
                                                 return e.fileIndex == r.candidate.fileIndex
                                                     && e.pictureIndex == r.candidate.pictureIndex;
                                             });
            return source != query.embedded.cend()
                && source->pictureType == EmbeddedPicture::FrontCover;
        });
        if (it != ranked.end()) {
            Ranked embedded = *it;
            embedded.candidate.reason = u"embedded front cover larger than small sidecar"_s;
            ranked.erase(it);
            ranked.prepend(embedded);
        }
    }

    QList<CoverCandidate> out;
    QSet<QString> seen;
    for (const Ranked &r : std::as_const(ranked)) {
        const QString key = r.candidate.kind == CoverCandidate::Kind::Embedded
            ? u"%1:%2"_s.arg(r.candidate.fileIndex).arg(r.candidate.pictureIndex)
            : r.candidate.relativePath;
        if (!seen.contains(key)) {
            seen.insert(key);
            out.append(r.candidate);
        }
    }
    return out;
}

QList<EmbeddedCover> CoverSelector::embeddedCovers(const QList<FileTags> &files)
{
    QList<EmbeddedCover> out;
    for (qsizetype i = 0; i < files.size(); ++i) {
        const QList<EmbeddedPicture> &pictures = files.at(i).pictures;
        for (qsizetype j = 0; j < pictures.size(); ++j) {
            const EmbeddedPicture &p = pictures.at(j);
            out.append(EmbeddedCover{int(i), int(j), p.pictureType, p.widthPx, p.heightPx,
                                     qint64(p.data.size())});
        }
    }
    return out;
}

bool CoverSelector::isImageFileName(const QString &name)
{
    return extensionRank(name) != UnknownExtensionRank;
}

} // namespace dogear::metadata
