// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/BookGrouping.h>

#include <dogear/core/Text.h>
#include <dogear/metadata/Normalize.h>
#include <dogear/metadata/PathParser.h>

#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

constexpr qint64 SelfContainedDurationMs = qint64(3) * 60 * 60 * 1000;
constexpr int SelfContainedChapters = 3;
constexpr double SimilarStems = 0.5;
constexpr double StructuralConfidence = 0.7;
constexpr double AgreeingTagsConfidence = 0.95;
constexpr double ConflictingTagsConfidence = 0.4;
constexpr int MaxLooseFilesBesideDiscs = 2;

QString parentOf(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(u'/');
    return slash < 0 ? QString() : path.left(slash);
}

QString nameOf(const QString &path)
{
    return path.mid(path.lastIndexOf(u'/') + 1);
}

bool isBelow(const QString &path, const QString &dir)
{
    return dir.isEmpty() || path.startsWith(dir + u'/');
}

QString cleanPath(QString path)
{
    path.replace(u'\\', u'/');
    while (path.startsWith(u"./"_s))
        path.remove(0, 2);
    while (path.startsWith(u'/'))
        path.remove(0, 1);
    while (path.endsWith(u'/'))
        path.chop(1);
    return path;
}

QSet<QString> stemTokens(const QString &path)
{
    QString stem = QFileInfo(nameOf(path)).completeBaseName().toCaseFolded();
    for (QChar &c : stem) {
        if (!c.isLetter())
            c = u' ';
    }
    const QStringList tokens = stem.split(u' ', Qt::SkipEmptyParts);
    return QSet<QString>(tokens.cbegin(), tokens.cend());
}

double jaccard(const QSet<QString> &a, const QSet<QString> &b)
{
    if (a.isEmpty() && b.isEmpty())
        return 1.0;
    const qsizetype common = QSet<QString>(a).intersect(b).size();
    const qsizetype all = QSet<QString>(a).unite(b).size();
    return double(common) / double(all);
}

class Grouper
{
public:
    Grouper(const QList<ListingEntry> &entries, const GroupingOptions &options)
        : m_options(options)
    {
        for (ListingEntry e : entries) {
            e.relativePath = cleanPath(e.relativePath);
            if (e.relativePath.isEmpty() || BookGrouping::isIgnored(e.relativePath))
                continue;
            for (QString dir = parentOf(e.relativePath); !dir.isEmpty(); dir = parentOf(dir))
                m_dirs.insert(dir);
            if (e.isDirectory) {
                m_dirs.insert(e.relativePath);
                continue;
            }
            if (e.isAudio && e.durationMs >= 0 && e.durationMs < options.minAudioDurationMs)
                continue;
            m_files.append(e);
        }
        std::sort(m_files.begin(), m_files.end(), [](const ListingEntry &a, const ListingEntry &b) {
            return text::naturalCompare(a.relativePath, b.relativePath) < 0;
        });
    }

    QList<BookCandidate> run()
    {
        if (m_options.rootIsBook)
            return {rootAsBook()};
        return process(QString());
    }

private:
    QList<ListingEntry> audioIn(const QString &dir, bool recursive) const
    {
        QList<ListingEntry> out;
        for (const ListingEntry &e : m_files) {
            if (e.isAudio
                && (recursive ? isBelow(e.relativePath, dir) : parentOf(e.relativePath) == dir))
                out.append(e);
        }
        return out;
    }

    QStringList othersIn(const QString &dir, bool recursive) const
    {
        QStringList out;
        for (const ListingEntry &e : m_files) {
            if (!e.isAudio
                && (recursive ? isBelow(e.relativePath, dir) : parentOf(e.relativePath) == dir))
                out.append(e.relativePath);
        }
        return out;
    }

    QStringList audioSubdirs(const QString &dir) const
    {
        QStringList out;
        for (const QString &d : m_dirs) {
            if (parentOf(d) == dir && !audioIn(d, true).isEmpty())
                out.append(d);
        }
        text::naturalSort(out);
        return out;
    }

    static QStringList paths(const QList<ListingEntry> &files)
    {
        QStringList out;
        for (const ListingEntry &e : files)
            out.append(e.relativePath);
        return out;
    }

    /// G8 confidence from album hints: agreeing, conflicting or unknown.
    static double tagConfidence(const QList<ListingEntry> &files)
    {
        QSet<QString> albums;
        for (const ListingEntry &e : files) {
            if (e.album.isEmpty())
                return StructuralConfidence;
            albums.insert(normalize::titleKey(e.album));
        }
        return albums.size() == 1 ? AgreeingTagsConfidence : ConflictingTagsConfidence;
    }

    BookCandidate folderBook(const QString &dir, const QList<ListingEntry> &audio,
                             bool recursiveOthers, const QString &rule) const
    {
        BookCandidate c;
        c.rootPath = dir;
        c.audioFiles = paths(audio);
        c.otherFiles = othersIn(dir, recursiveOthers);
        c.confidence = tagConfidence(audio);
        c.needsReview = c.confidence < StructuralConfidence;
        c.rule = rule;
        return c;
    }

    BookCandidate singleFileBook(const ListingEntry &file, const QString &rule) const
    {
        BookCandidate c;
        c.rootPath = file.relativePath;
        c.isSingleFile = true;
        c.audioFiles = {file.relativePath};
        const QString base = QFileInfo(nameOf(file.relativePath)).completeBaseName().toCaseFolded();
        for (const QString &other : othersIn(parentOf(file.relativePath), false)) {
            if (QFileInfo(nameOf(other)).completeBaseName().toCaseFolded().startsWith(base))
                c.otherFiles.append(other);
        }
        c.confidence = file.album.isEmpty() ? StructuralConfidence : AgreeingTagsConfidence;
        c.rule = rule;
        return c;
    }

    static bool isSelfContained(const ListingEntry &e)
    {
        return e.relativePath.endsWith(u".m4b"_s, Qt::CaseInsensitive)
            || e.chapterCount >= SelfContainedChapters || e.durationMs > SelfContainedDurationMs;
    }

    /// G1 with the G2/G3 split test.
    QList<BookCandidate> leaf(const QString &dir, const QList<ListingEntry> &audio,
                              bool recursiveOthers, const QString &rule) const
    {
        if (audio.size() < 2)
            return {folderBook(dir, audio, recursiveOthers, rule)};
        const bool allAlbums = std::all_of(
            audio.cbegin(), audio.cend(), [](const ListingEntry &e) { return !e.album.isEmpty(); });
        if (allAlbums) {
            QMap<QString, QList<ListingEntry>> byAlbum;
            for (const ListingEntry &e : audio)
                byAlbum[normalize::titleKey(e.album)].append(e);
            if (byAlbum.size() < 2)
                return {folderBook(dir, audio, recursiveOthers, rule)};
            QList<BookCandidate> out;
            for (const QList<ListingEntry> &group : std::as_const(byAlbum)) {
                BookCandidate c = group.size() == 1 ? singleFileBook(group.first(), u"G2"_s)
                                                    : folderBook(dir, group, false, u"G2"_s);
                c.confidence = StructuralConfidence;
                c.needsReview = true;
                out.append(c);
            }
            return out;
        }
        if (std::all_of(audio.cbegin(), audio.cend(), isSelfContained)) {
            QList<QSet<QString>> stems;
            for (const ListingEntry &e : audio)
                stems.append(stemTokens(e.relativePath));
            bool similar = true;
            for (qsizetype i = 0; i < stems.size() && similar; ++i) {
                for (qsizetype j = i + 1; j < stems.size() && similar; ++j)
                    similar = jaccard(stems.at(i), stems.at(j)) >= SimilarStems;
            }
            if (!similar) {
                QList<BookCandidate> out;
                for (const ListingEntry &e : audio)
                    out.append(singleFileBook(e, u"G3"_s));
                return out;
            }
            return {folderBook(dir, audio, recursiveOthers, u"G3"_s)};
        }
        return {folderBook(dir, audio, recursiveOthers, rule)};
    }

    bool sameAlbumAcross(const QStringList &subdirs) const
    {
        QSet<QString> albums;
        for (const QString &d : subdirs) {
            for (const ListingEntry &e : audioIn(d, true)) {
                if (e.album.isEmpty())
                    return false;
                albums.insert(normalize::titleKey(normalize::cleanTitle(e.album).title));
            }
        }
        return albums.size() == 1;
    }

    QList<BookCandidate> process(const QString &dir) const
    {
        const QList<ListingEntry> direct = audioIn(dir, false);
        const QStringList subdirs = audioSubdirs(dir);
        const bool scannedRoot = dir.isEmpty() && !m_options.isArchive;

        if (subdirs.isEmpty()) {
            if (direct.isEmpty())
                return {};
            if (scannedRoot)
                return singles(direct);
            return leaf(dir, direct, true, dir.isEmpty() ? u"G7"_s : u"G1"_s);
        }

        static const QRegularExpression partDir(
            uR"(^(?:part|teil|volume|vol\.?|book)\s*\d{1,3}$|^\d{1,3}$)"_s,
            QRegularExpression::CaseInsensitiveOption);
        const bool allDiscs = std::all_of(subdirs.cbegin(), subdirs.cend(), [](const QString &d) {
            return PathParser::discNumber(nameOf(d)) > 0;
        });
        const bool allParts = std::all_of(subdirs.cbegin(), subdirs.cend(), [](const QString &d) {
            return partDir.match(nameOf(d)).hasMatch();
        });
        if (!scannedRoot && allDiscs && direct.size() <= MaxLooseFilesBesideDiscs) {
            QList<ListingEntry> audio = direct;
            for (const QString &d : subdirs)
                audio += audioIn(d, true);
            return {folderBook(dir, sortedByDisc(audio), true, u"G4"_s)};
        }
        if (!scannedRoot && allParts && direct.isEmpty() && sameAlbumAcross(subdirs))
            return {folderBook(dir, audioIn(dir, true), true, u"G4"_s)};

        QList<BookCandidate> out;
        if (!direct.isEmpty()) {
            if (scannedRoot) {
                out += singles(direct);
            } else {
                for (BookCandidate c : leaf(dir, direct, false, u"G5"_s)) {
                    c.needsReview = true;
                    c.rule = u"G5"_s;
                    out.append(c);
                }
            }
        }
        for (const QString &d : subdirs)
            out += process(d);
        return out;
    }

    QList<BookCandidate> singles(const QList<ListingEntry> &files) const
    {
        QList<BookCandidate> out;
        for (const ListingEntry &e : files)
            out.append(singleFileBook(e, u"G6"_s));
        return out;
    }

    static QList<ListingEntry> sortedByDisc(QList<ListingEntry> audio)
    {
        std::stable_sort(audio.begin(), audio.end(),
                         [](const ListingEntry &a, const ListingEntry &b) {
                             return text::naturalCompare(a.relativePath, b.relativePath) < 0;
                         });
        return audio;
    }

    BookCandidate rootAsBook() const
    {
        const QList<ListingEntry> audio = audioIn(QString(), true);
        BookCandidate c = folderBook(QString(), audio, true, u"G6"_s);
        // Ask when the split test would have found several books.
        const QList<BookCandidate> split =
            Grouper(m_files, GroupingOptions{true, false, 0}).process(QString());
        c.needsReview = c.needsReview || split.size() > 1;
        return c;
    }

    GroupingOptions m_options;
    QList<ListingEntry> m_files;
    QSet<QString> m_dirs;
};

} // namespace

QList<BookCandidate> BookGrouping::group(const QList<ListingEntry> &entries,
                                         const GroupingOptions &options)
{
    return Grouper(entries, options).run();
}

QList<BookCandidate> BookGrouping::group(const QList<ListingEntry> &entries)
{
    return group(entries, GroupingOptions{});
}

bool BookGrouping::isIgnored(const QString &relativePath)
{
    static const QStringList names{u"__macosx"_s, u"@eadir"_s, u".ds_store"_s, u"thumbs.db"_s,
                                   u"desktop.ini"_s};
    static const QStringList partials{u".part"_s, u".crdownload"_s, u".!qb"_s};
    for (const QString &segment : relativePath.split(u'/', Qt::SkipEmptyParts)) {
        if (segment.startsWith(u'.') || names.contains(segment.toCaseFolded()))
            return true;
    }
    const QString lower = relativePath.toCaseFolded();
    return std::any_of(partials.cbegin(), partials.cend(),
                       [&](const QString &suffix) { return lower.endsWith(suffix); });
}

bool BookGrouping::isAudioFileName(const QString &name)
{
    static const QStringList extensions{u"mp3"_s,  u"m4b"_s, u"m4a"_s, u"mp4"_s,  u"aac"_s,
                                        u"flac"_s, u"ogg"_s, u"oga"_s, u"opus"_s, u"wma"_s,
                                        u"wav"_s,  u"mka"_s, u"aif"_s, u"aiff"_s, u"ape"_s,
                                        u"wv"_s,   u"mpc"_s, u"spx"_s, u"mp2"_s};
    return extensions.contains(QFileInfo(name).suffix().toLower());
}

} // namespace dogear::metadata
