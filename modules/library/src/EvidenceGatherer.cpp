// SPDX-License-Identifier: GPL-3.0-or-later
#include "EvidenceGatherer.h"

#include "Manifest.h"

#include <dogear/library/Logging.h>
#include <dogear/metadata/CoverSelector.h>
#include <dogear/metadata/LibriVoxRecognizer.h>
#include <dogear/metadata/PathParser.h>
#include <dogear/metadata/SidecarParser.h>
#include <dogear/metadata/TagReader.h>
#include <dogear/metadata/TrackOrdering.h>

#include <QImageReader>

using namespace Qt::StringLiterals;

namespace dogear::library::detail {

namespace {

using namespace dogear::metadata;

constexpr int MaxCoverCandidates = 3;
constexpr qint64 SidecarSniffBytes = 64;
constexpr qint64 MaxManifestBytes = 1024 * 1024;

bool mayBeSidecar(const QString &name)
{
    static const QStringList suffixes{u"json"_s, u"opf"_s,        u"nfo"_s,    u"txt"_s, u"cue"_s,
                                      u"xml"_s,  u"ffmetadata"_s, u"ffmeta"_s, u"meta"_s};
    return suffixes.contains(name.section(QLatin1Char('.'), -1).toLower());
}

struct Sidecars {
    QList<Evidence> evidence;
    std::optional<Evidence> iaMeta;
    std::optional<IaFileList> iaFiles;
};

QList<FileTags> readTags(const Candidate &c, const BookSource &source, const LibraryConfig &config,
                         const std::atomic_bool &cancel, Analysis &analysis)
{
    QList<FileTags> tags;
    for (qsizetype i = 0; i < c.audio.size(); ++i) {
        if (cancel.load()) {
            analysis.cancelled = true;
            return tags;
        }
        const CandidateFile &file = c.audio.at(i);
        auto device = source.open(file);
        if (!device) {
            tags.append(FileTags{});
            continue;
        }
        TagReader::Options options;
        options.readPictures = config.evidence.covers && i < config.pictureFiles;
        options.maxPictureBytes = config.maxCoverBytes;
        auto read = TagReader::read(*device.value(), file.name(), options);
        ++analysis.tagReads;
        if (!read)
            qCDebug(lcLibrary) << "tags unreadable:" << read.error().code;
        tags.append(read ? std::move(read).value() : FileTags{});
    }
    return tags;
}

Sidecars readSidecars(const Candidate &c, const BookSource &source, const LibraryConfig &config,
                      qint64 durationMs)
{
    Sidecars result;
    for (const CandidateFile &file : c.other) {
        if (!mayBeSidecar(file.name()))
            continue;
        auto bytes = source.read(file, config.maxSidecarBytes);
        if (!bytes)
            continue;
        const SidecarKind kind = SidecarParser::detect(file.name(), bytes->left(SidecarSniffBytes));
        Result<Evidence> evidence = makeError(ErrorCode::Unsupported, {});
        switch (kind) {
        case SidecarKind::Unknown:
            continue;
        case SidecarKind::CueSheet:
            evidence = SidecarParser::parseCue(bytes.value(), durationMs);
            break;
        case SidecarKind::FfMetadata:
            evidence = SidecarParser::parseFfMetadata(bytes.value(), durationMs);
            break;
        case SidecarKind::IaFiles:
            if (auto list = SidecarParser::parseIaFiles(bytes.value())) {
                evidence = SidecarParser::evidenceFromIaFiles(list.value());
                result.iaFiles = std::move(list).value();
            }
            break;
        default:
            evidence = SidecarParser::parse(kind, bytes.value(), file.path);
            break;
        }
        if (!evidence)
            continue;
        if (evidence->locator.isEmpty())
            evidence->locator = file.path;
        if (kind == SidecarKind::IaMeta)
            result.iaMeta = evidence.value();
        result.evidence.append(std::move(evidence).value());
    }
    return result;
}

QList<int> playOrder(const Candidate &c, const QList<FileTags> &tags, const QStringList &playlist)
{
    QList<TrackInput> inputs;
    for (qsizetype i = 0; i < c.audio.size(); ++i) {
        const FileTags &t = tags.at(i);
        inputs.append(
            TrackInput{c.relativeToBook(c.audio.at(i).path), t.discNumber, t.trackNumber});
    }
    QList<int> order = TrackOrdering::order(inputs, playlist).order;
    if (order.size() != c.audio.size()) {
        order.clear();
        for (int i = 0; i < c.audio.size(); ++i)
            order.append(i);
    }
    return order;
}

/// Indices (into play order) of the files whose tags feed book evidence.
QList<int> richSubset(qsizetype count, int richFiles)
{
    QList<int> subset;
    const int n = int(count);
    if (n <= richFiles || richFiles < 2) {
        for (int i = 0; i < n; ++i)
            subset.append(i);
        return subset;
    }
    for (int i = 0; i < richFiles - 1; ++i)
        subset.append(i);
    subset.append(n - 1);
    return subset;
}

std::optional<Evidence> libriVoxEvidence(const Candidate &c, const QStringList &audioNames,
                                         const QList<FileTags> &tags, const Sidecars &sidecars)
{
    LibriVoxInput input;
    input.containerName = c.containerName;
    input.audioFileNames = audioNames;
    input.tags = tags;
    input.iaMeta = sidecars.iaMeta;
    input.iaFiles = sidecars.iaFiles;
    const LibriVoxMatch match = LibriVoxRecognizer::recognize(input);
    if (!match.isLibriVox)
        return std::nullopt;
    Evidence ev = makeEvidence(EvidenceKind::LibriVox, u"librivox"_s);
    ev.confidence = match.confidence;
    if (!match.iaIdentifier.isEmpty())
        ev.externalIds.insert(QString(externalid::InternetArchive), match.iaIdentifier);
    if (!match.librivoxId.isEmpty())
        ev.externalIds.insert(QString(externalid::LibriVox), match.librivoxId);
    if (ev.externalIds.isEmpty())
        return std::nullopt;
    return ev;
}

std::optional<Evidence> manifestEvidence(const Candidate &c, const BookSource &source)
{
    if (!c.manifest)
        return std::nullopt;
    auto device = source.files().openRead(c.manifest->url);
    if (!device)
        return std::nullopt;
    const QByteArray bytes = device.value()->read(MaxManifestBytes);
    return parseDownloadManifest(bytes, c.manifest->name);
}

QList<CoverImage> coverImages(const Candidate &c, const BookSource &source,
                              const LibraryConfig &config, const QList<int> &order,
                              const QList<FileTags> &tags, const QList<Evidence> &evidence)
{
    CoverQuery query;
    query.folderName = c.containerName;
    query.sharedFolder = c.sharedFolder;
    for (const int index : order)
        query.audioFiles.append(c.relativeToBook(c.audio.at(index).path));
    QHash<QString, CandidateFile> images;
    for (const CandidateFile &file : c.other) {
        if (!CoverSelector::isImageFileName(file.name()) || file.sizeBytes > config.maxCoverBytes)
            continue;
        ImageFile image{c.relativeToBook(file.path), file.sizeBytes, 0, 0};
        if (auto device = source.open(file)) {
            QImageReader reader(device.value().get());
            image.widthPx = reader.size().width();
            image.heightPx = reader.size().height();
        }
        images.insert(image.relativePath, file);
        query.images.append(image);
    }
    query.embedded = CoverSelector::embeddedCovers(tags);
    for (const Evidence &ev : evidence) {
        if (!ev.coverPath.isEmpty()) {
            query.declaredCover = ev.coverPath;
            break;
        }
    }

    QList<CoverImage> result;
    for (const CoverCandidate &candidate : CoverSelector::rank(query)) {
        if (result.size() >= MaxCoverCandidates)
            break;
        if (candidate.kind == CoverCandidate::Kind::Embedded) {
            const FileTags &t = tags.value(candidate.fileIndex);
            if (candidate.pictureIndex >= 0 && candidate.pictureIndex < t.pictures.size())
                result.append(
                    CoverImage{CoverSource::Embedded, t.pictures.at(candidate.pictureIndex).data});
        } else if (images.contains(candidate.relativePath)) {
            if (auto bytes =
                    source.read(images.value(candidate.relativePath), config.maxCoverBytes))
                result.append(CoverImage{CoverSource::Sidecar, std::move(bytes).value()});
        }
    }
    return result;
}

} // namespace

Analysis analyse(const Candidate &c, const BookSource &source, const LibraryConfig &config,
                 const std::atomic_bool &cancel)
{
    Analysis a;
    const QList<FileTags> raw = readTags(c, source, config, cancel, a);
    if (a.cancelled)
        return a;
    for (const FileTags &t : raw)
        a.durationMs += t.durationMs;

    const Sidecars sidecars =
        config.evidence.sidecars ? readSidecars(c, source, config, a.durationMs) : Sidecars{};
    QStringList playlist;
    for (const Evidence &ev : sidecars.evidence) {
        if (!ev.fileOrder.isEmpty()) {
            playlist = ev.fileOrder;
            break;
        }
    }
    a.playOrder = playOrder(c, raw, playlist);
    QStringList names;
    for (const int index : std::as_const(a.playOrder)) {
        a.tags.append(raw.at(index));
        names.append(c.audio.at(index).name());
    }
    a.fileChapters = chaptersFromFiles(a.tags, names);

    QList<FileTags> subsetTags;
    QStringList subsetNames;
    for (const int i : richSubset(a.tags.size(), config.richTagFiles)) {
        subsetTags.append(a.tags.at(i));
        subsetNames.append(names.at(i));
    }
    if (config.evidence.tags) {
        // Book-level values from the subset; chapters from every file, so
        // that their offsets on the global timeline are right.
        for (Evidence ev : evidenceFromTags(subsetTags, subsetNames)) {
            ev.chapters.clear();
            a.evidence.append(std::move(ev));
        }
        const bool embeddedChapters =
            std::any_of(a.tags.cbegin(), a.tags.cend(),
                        [](const auto &t) { return t.chapterKind != ChapterKind::None; });
        if (embeddedChapters) {
            Evidence chapters = makeEvidence(EvidenceKind::TagDedicated, u"chapters"_s);
            chapters.chapters = a.fileChapters;
            a.evidence.append(std::move(chapters));
        }
    }
    a.evidence += sidecars.evidence;
    if (config.evidence.paths)
        a.evidence += PathParser::toEvidence(PathParser::parse(c.pathForParser), c.pathForParser);
    if (config.evidence.libriVox) {
        if (auto ev = libriVoxEvidence(c, names, subsetTags, sidecars))
            a.evidence.append(std::move(*ev));
    }
    if (config.evidence.downloadManifests) {
        if (auto ev = manifestEvidence(c, source))
            a.evidence.append(std::move(*ev));
    }
    if (config.evidence.covers)
        a.covers = coverImages(c, source, config, a.playOrder, a.tags, a.evidence);
    return a;
}

} // namespace dogear::library::detail
