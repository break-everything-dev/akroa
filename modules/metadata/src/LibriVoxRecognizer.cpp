// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/LibriVoxRecognizer.h>

#include <dogear/metadata/Normalize.h>

#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

// Research §4 signal confidences.
constexpr double HashMatch = 1.0;           // S1
constexpr double MetaCollection = 0.98;     // S2
constexpr double IdentifierName = 0.85;     // S3
constexpr double IdentifierAndNames = 0.95; // S3 + S4
constexpr double FileNames = 0.6;           // S4
constexpr double TagShape = 0.3;            // S5
constexpr double TagMentionsLibriVox = 0.5; // S5 with a "LibriVox" comment
constexpr double CapWithoutHashes = 0.99;
constexpr double Threshold = 0.5;
constexpr int Id3v23 = 3;

QString findLibriVoxUrl(const QStringList &texts)
{
    static const QRegularExpression url(uR"(https?://(?:www\.)?librivox\.org/[^\s"'<>]+)"_s,
                                        QRegularExpression::CaseInsensitiveOption);
    for (const QString &text : texts) {
        if (const auto m = url.match(text); m.hasMatch())
            return m.captured(0);
    }
    return {};
}

bool hasHashMatch(const LibriVoxInput &input)
{
    if (!input.iaFiles || input.md5ByFileName.isEmpty())
        return false;
    int matched = 0;
    for (auto it = input.md5ByFileName.cbegin(); it != input.md5ByFileName.cend(); ++it) {
        const auto file = std::find_if(input.iaFiles->files.cbegin(), input.iaFiles->files.cend(),
                                       [&](const IaFile &f) { return f.name == it.key(); });
        if (file == input.iaFiles->files.cend()
            || file->md5.compare(it.value(), Qt::CaseInsensitive) != 0)
            return false;
        ++matched;
    }
    return matched > 0;
}

/// S5: LibriVox's cataloguing software tags genre "speech", ID3v2.3, no
/// narrator; many files also say "LibriVox" in a comment.
double tagSignal(const QList<FileTags> &tags)
{
    if (tags.isEmpty())
        return 0.0;
    int shaped = 0;
    int mentions = 0;
    for (const FileTags &t : tags) {
        const bool speech = std::any_of(t.genres.cbegin(), t.genres.cend(), [](const QString &g) {
            return g.compare(u"speech"_s, Qt::CaseInsensitive) == 0;
        });
        if (speech && t.id3v2MajorVersion == Id3v23 && t.narrators.isEmpty())
            ++shaped;
        if (t.description.contains(u"librivox"_s, Qt::CaseInsensitive))
            ++mentions;
    }
    if (mentions * 2 > tags.size())
        return TagMentionsLibriVox;
    return shaped * 2 > tags.size() ? TagShape : 0.0;
}

} // namespace

std::optional<LibriVoxFileName> LibriVoxRecognizer::parseFileName(const QString &name)
{
    static const QRegularExpression file(
        uR"(^(?<slug>.+?)_(?<sec>\d{1,3}(?:_\d{1,3})?)_(?<author>[a-z]+(?:_[a-z]+)?)(?:_(?<kbps>\d{2,3})kb)?\.mp3$)"_s,
        QRegularExpression::CaseInsensitiveOption);
    const auto m = file.match(QFileInfo(name).fileName());
    if (!m.hasMatch())
        return std::nullopt;
    LibriVoxFileName out;
    out.slug = m.captured(u"slug");
    const QStringList section = m.captured(u"sec").split(u'_');
    out.section = section.first().toInt();
    out.subSection = section.size() > 1 ? section.at(1).toInt() : 0;
    out.authorToken = m.captured(u"author");
    out.bitrateKbps = m.captured(u"kbps").toInt();
    return out;
}

QString LibriVoxRecognizer::iaIdentifierFromName(const QString &name)
{
    QString n = QFileInfo(name).fileName();
    if (n.endsWith(u".zip"_s, Qt::CaseInsensitive))
        n.chop(4);
    static const QRegularExpression id(
        uR"(^(?<stem>[a-z0-9_]+?)(?:_(?<yymm>\d{4}))?_librivox(?:_64kb_mp3)?$)"_s,
        QRegularExpression::CaseInsensitiveOption);
    const auto m = id.match(n);
    if (!m.hasMatch())
        return {};
    QString out = m.captured(u"stem");
    if (!m.captured(u"yymm").isEmpty())
        out += u'_' + m.captured(u"yymm");
    return out + u"_librivox"_s;
}

LibriVoxMatch LibriVoxRecognizer::recognize(const LibriVoxInput &input)
{
    LibriVoxMatch match;
    QList<double> independent;

    const bool s1 = hasHashMatch(input);
    if (s1) {
        match.matchedSignals.append(u"S1"_s);
        match.iaIdentifier = input.iaFiles->identifier;
    }

    if (input.iaMeta) {
        const QStringList collections = input.iaMeta->rawValues(u"collection"_s);
        if (std::any_of(collections.cbegin(), collections.cend(), [](const QString &c) {
                return c.compare(u"librivoxaudio"_s, Qt::CaseInsensitive) == 0;
            })) {
            match.matchedSignals.append(u"S2"_s);
            independent.append(MetaCollection);
            if (match.iaIdentifier.isEmpty())
                match.iaIdentifier =
                    input.iaMeta->externalIds.value(QString(externalid::InternetArchive));
        }
        match.librivoxUrl = findLibriVoxUrl(input.iaMeta->rawValues(u"description"_s));
    }

    // S4: every audio file follows LIBRIVOX_FILE with one slug and author.
    bool s4 = !input.audioFileNames.isEmpty();
    for (const QString &name : input.audioFileNames) {
        const auto parsed = parseFileName(name);
        if (!parsed
            || (!match.slug.isEmpty()
                && (parsed->slug.compare(match.slug, Qt::CaseInsensitive) != 0
                    || parsed->authorToken.compare(match.authorToken, Qt::CaseInsensitive) != 0))) {
            s4 = false;
            match.sections.append(parsed ? parsed->section : 0);
            continue;
        }
        if (match.slug.isEmpty()) {
            match.slug = parsed->slug;
            match.authorToken = parsed->authorToken;
        }
        match.sections.append(parsed->section);
    }
    if (!s4) {
        match.slug.clear();
        match.authorToken.clear();
    }

    const QString idFromName = iaIdentifierFromName(input.containerName);
    if (!idFromName.isEmpty()) {
        match.matchedSignals.append(u"S3"_s);
        independent.append(s4 ? IdentifierAndNames : IdentifierName);
        if (match.iaIdentifier.isEmpty())
            match.iaIdentifier = idFromName;
    } else if (s4) {
        independent.append(FileNames);
    }
    if (s4)
        match.matchedSignals.append(u"S4"_s);

    if (const double tags = tagSignal(input.tags); tags > 0.0) {
        match.matchedSignals.append(u"S5"_s);
        independent.append(tags);
    }
    if (match.librivoxUrl.isEmpty()) {
        QStringList texts;
        for (const FileTags &t : input.tags)
            texts.append(t.description);
        match.librivoxUrl = findLibriVoxUrl(texts);
    }

    double miss = 1.0;
    for (const double c : std::as_const(independent))
        miss *= 1.0 - c;
    match.confidence = s1 ? HashMatch : std::min(1.0 - miss, CapWithoutHashes);
    match.isLibriVox = match.confidence >= Threshold;
    match.matchedSignals.sort();
    return match;
}

} // namespace dogear::metadata
