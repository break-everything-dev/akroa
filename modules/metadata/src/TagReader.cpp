// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/metadata/TagReader.h>

#include "Logging.h"
#include "Mp4Chapters.h"
#include "QIODeviceStream.h"

#include <dogear/metadata/Normalize.h>
#include <dogear/metadata/SidecarParser.h>

#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

#include <aifffile.h>
#include <apefile.h>
#include <apeitem.h>
#include <apetag.h>
#include <asfattribute.h>
#include <asffile.h>
#include <asfpicture.h>
#include <asftag.h>
#include <attachedpictureframe.h>
#include <chapterframe.h>
#include <commentsframe.h>
#include <flacfile.h>
#include <flacpicture.h>
#include <id3v1genres.h>
#include <id3v1tag.h>
#include <id3v2frame.h>
#include <id3v2header.h>
#include <id3v2tag.h>
#include <infotag.h>
#include <mp4coverart.h>
#include <mp4file.h>
#include <mp4item.h>
#include <mp4tag.h>
#include <mpcfile.h>
#include <mpegfile.h>
#include <oggflacfile.h>
#include <opusfile.h>
#include <speexfile.h>
#include <textidentificationframe.h>
#include <tpropertymap.h>
#include <unsynchronizedlyricsframe.h>
#include <urllinkframe.h>
#include <vorbisfile.h>
#include <wavfile.h>
#include <wavpackfile.h>
#include <xiphcomment.h>

#if TAGLIB_MAJOR_VERSION > 2 || (TAGLIB_MAJOR_VERSION == 2 && TAGLIB_MINOR_VERSION >= 2)
#define DOGEAR_TAGLIB_HAS_MATROSKA 1
#include <matroskafile.h>
#else
#define DOGEAR_TAGLIB_HAS_MATROSKA 0
#endif

#include <algorithm>
#include <memory>
#include <tuple>
#include <utility>

using namespace Qt::StringLiterals;

namespace dogear::metadata {

namespace {

using Keys = QList<QLatin1StringView>;
using ReadStyle = TagLib::AudioProperties::ReadStyle;
constexpr ReadStyle PropertiesStyle = TagLib::AudioProperties::Average;
constexpr quint32 NoChapterTime = 0xFFFFFFFF;
constexpr int Mp4AudiobookStik = 2;

/// Tag conventions: which raw keys hold which logical field.
enum class Family { Id3, Mp4, Xiph };

QString toQString(const TagLib::String &s)
{
    return QString::fromUtf8(s.toCString(true));
}

QByteArray toBytes(const TagLib::ByteVector &v)
{
    return QByteArray(v.data(), qsizetype(v.size()));
}

/// Custom field names compare case-insensitively with `-`, `_` and space
/// treated as equal (SERIES-PART = SERIES_PART = SERIESPART).
QString normKey(const QString &key)
{
    QString out = key.toUpper();
    out.remove(u'-');
    out.remove(u'_');
    out.remove(u' ');
    return out;
}

/// Raw key/values of one file, with a normalised key for lookups.
class Collector
{
public:
    void add(const QString &key, const QString &norm, const QString &value)
    {
        const QString v = value.trimmed();
        if (v.isEmpty())
            return;
        m_raw.append(RawTag{key, v});
        m_norm.append({norm, v});
    }

    void addIfMissing(const QString &key, const QString &value)
    {
        if (values(key).isEmpty())
            add(key, key, value);
    }

    [[nodiscard]] QStringList values(const QString &norm) const
    {
        QStringList out;
        for (const auto &[key, value] : m_norm) {
            if (key == norm)
                out.append(value);
        }
        return out;
    }

    [[nodiscard]] const QList<RawTag> &raw() const { return m_raw; }

private:
    QList<RawTag> m_raw;
    QList<QPair<QString, QString>> m_norm;
};

struct KeyTable {
    Keys album, title, subtitle, albumArtist, artist, author, composer, narrator;
    Keys series, seriesPart, movementName, movementNumber, grouping, albumSort;
    Keys genre, year, publisher, description, language, isbn, asin, asinUrl;
    Keys track, trackTotal, disc, discTotal, mediaType, showMovement, mediaKind;
};

const KeyTable &id3Keys()
{
    static const KeyTable t = [] {
        KeyTable k;
        k.album = {"TALB"_L1};
        k.title = {"TIT2"_L1};
        k.subtitle = {"TIT3"_L1, "TXXX:SUBTITLE"_L1};
        k.albumArtist = {"TPE2"_L1};
        k.artist = {"TPE1"_L1};
        k.author = {"TXXX:AUTHOR"_L1};
        k.composer = {"TCOM"_L1, "TPE3"_L1};
        k.narrator = {"TXXX:NARRATOR"_L1, "TXXX:NARRATEDBY"_L1, "TXXX:READER"_L1};
        k.series = {"TXXX:SERIES"_L1};
        k.seriesPart = {"TXXX:SERIESPART"_L1};
        k.movementName = {"MVNM"_L1};
        k.movementNumber = {"MVIN"_L1};
        k.grouping = {"TIT1"_L1, "GRP1"_L1};
        k.albumSort = {"TSOA"_L1};
        k.genre = {"TCON"_L1};
        k.year = {"TDRC"_L1, "TYER"_L1, "TDRL"_L1, "TDOR"_L1, "TORY"_L1};
        k.publisher = {"TPUB"_L1};
        k.description = {"COMM"_L1, "TXXX:DESCRIPTION"_L1, "TDES"_L1, "TXXX:COMMENT"_L1, "USLT"_L1};
        k.language = {"TLAN"_L1, "TXXX:LANGUAGE"_L1};
        k.isbn = {"TXXX:ISBN"_L1};
        k.asin = {"TXXX:ASIN"_L1, "TXXX:AUDIBLEASIN"_L1};
        k.asinUrl = {"WOAF"_L1, "WXXX"_L1};
        k.track = {"TRCK"_L1};
        k.disc = {"TPOS"_L1};
        k.mediaType = {"TXXX:ITUNESMEDIATYPE"_L1};
        k.showMovement = {"TXXX:SHOWMOVEMENT"_L1};
        return k;
    }();
    return t;
}

const KeyTable &mp4Keys()
{
    static const KeyTable t = [] {
        KeyTable k;
        k.album = {"\251alb"_L1};
        k.title = {"\251nam"_L1};
        k.subtitle = {"----:SUBTITLE"_L1, "\251st3"_L1};
        k.albumArtist = {"aART"_L1};
        k.artist = {"\251ART"_L1};
        k.author = {"----:AUTHOR"_L1};
        k.composer = {"\251wrt"_L1};
        k.narrator = {"\251nrt"_L1, "----:NARRATOR"_L1, "----:NARRATEDBY"_L1, "----:READER"_L1};
        k.series = {"----:SERIES"_L1};
        k.seriesPart = {"----:SERIESPART"_L1};
        k.movementName = {"\251mvn"_L1};
        k.movementNumber = {"\251mvi"_L1, "tves"_L1};
        k.grouping = {"\251grp"_L1, "tvsh"_L1};
        k.albumSort = {"soal"_L1};
        k.genre = {"\251gen"_L1, "gnre"_L1};
        k.year = {"\251day"_L1};
        k.publisher = {"\251pub"_L1, "----:PUBLISHER"_L1, "----:LABEL"_L1};
        k.description = {"ldes"_L1, "desc"_L1, "\251des"_L1, "\251cmt"_L1};
        k.language = {"----:LANGUAGE"_L1};
        k.isbn = {"----:ISBN"_L1};
        k.asin = {"----:ASIN"_L1, "----:AUDIBLEASIN"_L1, "CDEK"_L1};
        k.track = {"trkn"_L1};
        k.disc = {"disk"_L1};
        k.mediaType = {"----:ITUNESMEDIATYPE"_L1};
        k.showMovement = {"shwm"_L1};
        k.mediaKind = {"stik"_L1};
        return k;
    }();
    return t;
}

const KeyTable &xiphKeys()
{
    static const KeyTable t = [] {
        KeyTable k;
        k.album = {"ALBUM"_L1};
        k.title = {"TITLE"_L1};
        k.subtitle = {"SUBTITLE"_L1};
        k.albumArtist = {"ALBUMARTIST"_L1};
        k.artist = {"ARTIST"_L1};
        k.author = {"AUTHOR"_L1};
        k.composer = {"COMPOSER"_L1, "PERFORMER"_L1};
        k.narrator = {"NARRATOR"_L1, "NARRATEDBY"_L1, "READER"_L1};
        k.series = {"SERIES"_L1};
        k.seriesPart = {"SERIESPART"_L1};
        k.movementName = {"MOVEMENTNAME"_L1};
        k.movementNumber = {"MOVEMENT"_L1, "MOVEMENTNUMBER"_L1};
        k.grouping = {"GROUPING"_L1, "CONTENTGROUP"_L1};
        k.albumSort = {"ALBUMSORT"_L1};
        k.genre = {"GENRE"_L1};
        k.year = {"DATE"_L1, "YEAR"_L1, "ORIGINALDATE"_L1, "ORIGINALYEAR"_L1};
        k.publisher = {"PUBLISHER"_L1, "LABEL"_L1, "ORGANIZATION"_L1};
        k.description = {"DESCRIPTION"_L1, "COMMENT"_L1, "SYNOPSIS"_L1};
        k.language = {"LANGUAGE"_L1};
        k.isbn = {"ISBN"_L1};
        k.asin = {"ASIN"_L1, "AUDIBLEASIN"_L1};
        k.track = {"TRACKNUMBER"_L1, "TRACK"_L1};
        k.trackTotal = {"TRACKTOTAL"_L1, "TOTALTRACKS"_L1};
        k.disc = {"DISCNUMBER"_L1, "DISC"_L1};
        k.discTotal = {"DISCTOTAL"_L1, "TOTALDISCS"_L1};
        k.mediaType = {"ITUNESMEDIATYPE"_L1, "MEDIATYPE"_L1};
        k.showMovement = {"SHOWMOVEMENT"_L1};
        return k;
    }();
    return t;
}

const KeyTable &keysFor(Family family)
{
    switch (family) {
    case Family::Id3:
        return id3Keys();
    case Family::Mp4:
        return mp4Keys();
    case Family::Xiph:
        break;
    }
    return xiphKeys();
}

/// What one container yielded before interpretation.
struct Extracted {
    Collector tags;
    Family family = Family::Xiph;
    QStringList formats;
    int id3Version = 0;
    QList<EmbeddedPicture> pictures;
    QList<Chapter> chapters;
    ChapterKind chapterKind = ChapterKind::None;
};

QString sniffMime(const QByteArray &data, const QString &declared)
{
    if (data.startsWith("\xFF\xD8"))
        return u"image/jpeg"_s;
    if (data.startsWith("\x89PNG"))
        return u"image/png"_s;
    if (data.startsWith("GIF8"))
        return u"image/gif"_s;
    if (data.startsWith("RIFF") && data.mid(8, 4) == "WEBP")
        return u"image/webp"_s;
    return declared;
}

void addPicture(Extracted &x, const TagLib::ByteVector &data, const QString &mime, int type,
                const QString &description, const TagReader::Options &options)
{
    if (!options.readPictures || data.isEmpty() || qint64(data.size()) > options.maxPictureBytes)
        return;
    EmbeddedPicture picture;
    picture.data = toBytes(data);
    picture.mimeType = sniffMime(picture.data, mime);
    picture.pictureType = type;
    picture.description = description;
    QBuffer buffer(&picture.data);
    if (buffer.open(QIODevice::ReadOnly)) {
        QImageReader reader(&buffer);
        const QSize size = reader.size();
        if (size.isValid()) {
            picture.widthPx = size.width();
            picture.heightPx = size.height();
        }
    }
    x.pictures.append(picture);
}

void extractId3v2(TagLib::ID3v2::Tag &tag, Extracted &x, const TagReader::Options &options)
{
    x.family = Family::Id3;
    x.id3Version = int(tag.header()->majorVersion());
    x.formats.append(u"ID3v2.%1"_s.arg(x.id3Version));
    for (TagLib::ID3v2::Frame *frame : tag.frameList()) {
        const QString id = QString::fromLatin1(toBytes(frame->frameID()));
        if (auto *txxx = dynamic_cast<TagLib::ID3v2::UserTextIdentificationFrame *>(frame)) {
            const QString description = toQString(txxx->description());
            bool first = true;
            for (const TagLib::String &field : txxx->fieldList()) {
                if (!std::exchange(first, false))
                    x.tags.add(u"TXXX:"_s + description, u"TXXX:"_s + normKey(description),
                               toQString(field));
            }
        } else if (auto *text = dynamic_cast<TagLib::ID3v2::TextIdentificationFrame *>(frame)) {
            for (const TagLib::String &field : text->fieldList())
                x.tags.add(id, id, toQString(field));
        } else if (auto *comment = dynamic_cast<TagLib::ID3v2::CommentsFrame *>(frame)) {
            const QString description = toQString(comment->description());
            if (description.isEmpty())
                x.tags.add(id, id, toQString(comment->text()));
            else
                x.tags.add(id + u':' + description, id + u':' + normKey(description),
                           toQString(comment->text()));
        } else if (auto *lyrics = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame *>(frame)) {
            x.tags.add(id, id, toQString(lyrics->text()));
        } else if (auto *url = dynamic_cast<TagLib::ID3v2::UrlLinkFrame *>(frame)) {
            x.tags.add(id, id, toQString(url->url()));
        } else if (auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame)) {
            addPicture(x, picture->picture(), toQString(picture->mimeType()), int(picture->type()),
                       toQString(picture->description()), options);
        } else if (auto *chapter = dynamic_cast<TagLib::ID3v2::ChapterFrame *>(frame)) {
            Chapter c;
            const TagLib::ID3v2::FrameList titles = chapter->embeddedFrameList("TIT2");
            if (!titles.isEmpty())
                c.title = toQString(titles.front()->toString()).trimmed();
            c.startMs = chapter->startTime() == NoChapterTime ? 0 : chapter->startTime();
            c.endMs = chapter->endTime() == NoChapterTime ? c.startMs : chapter->endTime();
            c.source = ChapterSource::Embedded;
            x.chapters.append(c);
        }
    }
    if (!x.chapters.isEmpty())
        x.chapterKind = ChapterKind::Id3Chap;
}

void extractId3v1(TagLib::ID3v1::Tag &tag, Extracted &x)
{
    x.formats.append(u"ID3v1"_s);
    x.tags.addIfMissing(u"TIT2"_s, toQString(tag.title()));
    x.tags.addIfMissing(u"TPE1"_s, toQString(tag.artist()));
    x.tags.addIfMissing(u"TALB"_s, toQString(tag.album()));
    x.tags.addIfMissing(u"COMM"_s, toQString(tag.comment()));
    x.tags.addIfMissing(u"TCON"_s, toQString(tag.genre()));
    if (tag.year() > 0)
        x.tags.addIfMissing(u"TDRC"_s, QString::number(tag.year()));
    if (tag.track() > 0)
        x.tags.addIfMissing(u"TRCK"_s, QString::number(tag.track()));
}

void extractApe(TagLib::APE::Tag &tag, Extracted &x, const TagReader::Options &options)
{
    x.formats.append(u"APE"_s);
    const TagLib::APE::ItemListMap &items = tag.itemListMap();
    for (auto it = items.begin(); it != items.end(); ++it) {
        const QString key = toQString(it->first);
        const TagLib::APE::Item &item = it->second;
        if (item.type() == TagLib::APE::Item::Binary) {
            if (key.startsWith(u"COVER ART"_s, Qt::CaseInsensitive)) {
                const QByteArray bytes = toBytes(item.binaryData());
                const qsizetype nul = bytes.indexOf('\0');
                const QByteArray image = nul >= 0 ? bytes.mid(nul + 1) : bytes;
                const int type = key.contains(u"FRONT"_s, Qt::CaseInsensitive)
                    ? EmbeddedPicture::FrontCover
                    : EmbeddedPicture::Other;
                addPicture(x, TagLib::ByteVector(image.constData(), uint(image.size())), {}, type,
                           {}, options);
            }
            continue;
        }
        for (const TagLib::String &value : item.values())
            x.tags.add(key, normKey(key), toQString(value));
    }
}

void extractXiph(TagLib::Ogg::XiphComment &xiph, Extracted &x, const TagReader::Options &options)
{
    x.formats.append(u"Xiph"_s);
    static const QRegularExpression chapterTime(uR"(^CHAPTER(\d{1,3})$)"_s);
    static const QRegularExpression chapterName(uR"(^CHAPTER(\d{1,3})NAME$)"_s);
    QMap<int, Chapter> chapters;
    const TagLib::Ogg::FieldListMap &fields = xiph.fieldListMap();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QString key = toQString(it->first);
        const QString norm = normKey(key);
        for (const TagLib::String &v : it->second) {
            const QString value = toQString(v);
            x.tags.add(key, norm, value);
            if (const auto m = chapterTime.match(norm); m.hasMatch()) {
                const qint64 ms = normalize::parseClockMs(value);
                if (ms >= 0)
                    chapters[m.captured(1).toInt()].startMs = ms;
                else
                    chapters[m.captured(1).toInt()].startMs = -1;
            } else if (const auto n = chapterName.match(norm); n.hasMatch()) {
                chapters[n.captured(1).toInt()].title = value.trimmed();
            }
        }
    }
    for (TagLib::FLAC::Picture *picture : xiph.pictureList()) {
        addPicture(x, picture->data(), toQString(picture->mimeType()), int(picture->type()),
                   toQString(picture->description()), options);
    }
    qint64 previous = -1;
    for (const Chapter &chapter : std::as_const(chapters)) {
        // Times must not decrease; a broken list is ignored as a whole.
        if (chapter.startMs < previous) {
            x.chapters.clear();
            return;
        }
        previous = chapter.startMs;
        Chapter c = chapter;
        c.source = ChapterSource::Embedded;
        x.chapters.append(c);
    }
    if (!x.chapters.isEmpty())
        x.chapterKind = ChapterKind::VorbisComments;
}

QString mp4ImageMime(TagLib::MP4::CoverArt::Format format)
{
    switch (format) {
    case TagLib::MP4::CoverArt::JPEG:
        return u"image/jpeg"_s;
    case TagLib::MP4::CoverArt::PNG:
        return u"image/png"_s;
    case TagLib::MP4::CoverArt::BMP:
        return u"image/bmp"_s;
    case TagLib::MP4::CoverArt::GIF:
        return u"image/gif"_s;
    default:
        return {};
    }
}

void extractMp4(const TagLib::MP4::Tag &tag, Extracted &x, const TagReader::Options &options)
{
    x.family = Family::Mp4;
    x.formats.append(u"MP4"_s);
    // TagLib 1.x has no Item::type(); these atoms are known not to be text.
    static const QStringList pairKeys{u"trkn"_s, u"disk"_s};
    static const QStringList boolKeys{u"cpil"_s, u"pgap"_s, u"pcst"_s, u"hdvd"_s, u"shwm"_s};
    static const QStringList intKeys{u"tmpo"_s, u"©mvi"_s, u"©mvc"_s};
    static const QStringList byteKeys{u"rtng"_s, u"stik"_s, u"akID"_s};
    static const QStringList uintKeys{u"tvsn"_s, u"tves"_s, u"cnID"_s, u"sfID"_s,
                                      u"atID"_s, u"geID"_s, u"cmID"_s};
    static const QStringList skipKeys{u"plID"_s};

    const TagLib::MP4::ItemMap &items = tag.itemMap();
    for (auto it = items.begin(); it != items.end(); ++it) {
        const QString key = toQString(it->first);
        const TagLib::MP4::Item &item = it->second;
        if (key == u"covr"_s) {
            for (const TagLib::MP4::CoverArt &art : item.toCoverArtList()) {
                addPicture(x, art.data(), mp4ImageMime(art.format()), EmbeddedPicture::Untyped, {},
                           options);
            }
        } else if (pairKeys.contains(key)) {
            const TagLib::MP4::Item::IntPair pair = item.toIntPair();
            x.tags.add(key, key,
                       pair.second > 0 ? u"%1/%2"_s.arg(pair.first).arg(pair.second)
                                       : QString::number(pair.first));
        } else if (boolKeys.contains(key)) {
            x.tags.add(key, key, item.toBool() ? u"1"_s : u"0"_s);
        } else if (intKeys.contains(key)) {
            x.tags.add(key, key, QString::number(item.toInt()));
        } else if (byteKeys.contains(key)) {
            x.tags.add(key, key, QString::number(item.toByte()));
        } else if (uintKeys.contains(key)) {
            x.tags.add(key, key, QString::number(item.toUInt()));
        } else if (!skipKeys.contains(key)) {
            QString norm = key;
            if (key.startsWith(u"----:"_s))
                norm = u"----:"_s + normKey(key.mid(key.lastIndexOf(u':') + 1));
            for (const TagLib::String &value : item.toStringList())
                x.tags.add(key, norm, toQString(value));
        }
    }
}

QString asfNorm(const QString &key)
{
    static const QMap<QString, QString> map{
        {u"Title"_s, u"TITLE"_s},
        {u"Author"_s, u"ARTIST"_s},
        {u"Description"_s, u"DESCRIPTION"_s},
        {u"WM/AlbumTitle"_s, u"ALBUM"_s},
        {u"WM/AlbumArtist"_s, u"ALBUMARTIST"_s},
        {u"WM/Composer"_s, u"COMPOSER"_s},
        {u"WM/Genre"_s, u"GENRE"_s},
        {u"WM/Year"_s, u"YEAR"_s},
        {u"WM/Publisher"_s, u"PUBLISHER"_s},
        {u"WM/TrackNumber"_s, u"TRACKNUMBER"_s},
        {u"WM/PartOfSet"_s, u"DISCNUMBER"_s},
        {u"WM/SubTitle"_s, u"SUBTITLE"_s},
        {u"WM/ContentGroupDescription"_s, u"CONTENTGROUP"_s},
        {u"WM/Language"_s, u"LANGUAGE"_s},
        {u"WM/AlbumSortOrder"_s, u"ALBUMSORT"_s},
        {u"WM/OriginalReleaseYear"_s, u"ORIGINALYEAR"_s},
    };
    const auto it = map.constFind(key);
    if (it != map.constEnd())
        return *it;
    return normKey(key.startsWith(u"WM/"_s) ? key.mid(3) : key);
}

void extractAsf(const TagLib::ASF::Tag &tag, Extracted &x, const TagReader::Options &options)
{
    x.formats.append(u"ASF"_s);
    x.tags.add(u"Title"_s, u"TITLE"_s, toQString(tag.title()));
    x.tags.add(u"Author"_s, u"ARTIST"_s, toQString(tag.artist()));
    x.tags.add(u"Description"_s, u"DESCRIPTION"_s, toQString(tag.comment()));
    const TagLib::ASF::AttributeListMap &attributes = tag.attributeListMap();
    for (auto it = attributes.begin(); it != attributes.end(); ++it) {
        const QString key = toQString(it->first);
        for (const TagLib::ASF::Attribute &attribute : it->second) {
            if (key == u"WM/Picture"_s) {
                const TagLib::ASF::Picture picture = attribute.toPicture();
                if (picture.isValid()) {
                    addPicture(x, picture.picture(), toQString(picture.mimeType()),
                               int(picture.type()), toQString(picture.description()), options);
                }
                continue;
            }
            QString value;
            switch (attribute.type()) {
            case TagLib::ASF::Attribute::UnicodeType:
                value = toQString(attribute.toString());
                break;
            case TagLib::ASF::Attribute::DWordType:
                value = QString::number(attribute.toUInt());
                break;
            case TagLib::ASF::Attribute::QWordType:
                value = QString::number(attribute.toULongLong());
                break;
            case TagLib::ASF::Attribute::WordType:
                value = QString::number(attribute.toUShort());
                break;
            case TagLib::ASF::Attribute::BoolType:
                value = attribute.toBool() ? u"1"_s : u"0"_s;
                break;
            default:
                continue;
            }
            x.tags.add(key, asfNorm(key), value);
        }
    }
}

void extractRiffInfo(const TagLib::RIFF::Info::Tag &tag, Extracted &x)
{
    static const QMap<QString, QString> map{
        {u"IPRD"_s, u"ALBUM"_s},       {u"INAM"_s, u"TITLE"_s},     {u"IART"_s, u"ARTIST"_s},
        {u"ICRD"_s, u"DATE"_s},        {u"IGNR"_s, u"GENRE"_s},     {u"ICMT"_s, u"COMMENT"_s},
        {u"ITRK"_s, u"TRACKNUMBER"_s}, {u"ICOP"_s, u"COPYRIGHT"_s},
    };
    x.formats.append(u"RIFF INFO"_s);
    const TagLib::RIFF::Info::FieldListMap fields = tag.fieldListMap();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QString id = QString::fromLatin1(toBytes(it->first));
        x.tags.add(id, map.value(id, id), toQString(it->second));
    }
}

#if DOGEAR_TAGLIB_HAS_MATROSKA
void extractProperties(const TagLib::PropertyMap &properties, Extracted &x)
{
    x.formats.append(u"Matroska"_s);
    for (auto it = properties.begin(); it != properties.end(); ++it) {
        const QString key = toQString(it->first);
        for (const TagLib::String &value : it->second)
            x.tags.add(key, normKey(key), toQString(value));
    }
}
#endif

QStringList peopleKeys(const QStringList &names)
{
    QStringList keys;
    for (const QString &name : names)
        keys.append(normalize::personKey(name));
    return keys;
}

bool intersects(const QStringList &a, const QStringList &b)
{
    const QStringList keys = peopleKeys(b);
    return std::any_of(a.cbegin(), a.cend(), [&](const QString &name) {
        return keys.contains(normalize::personKey(name));
    });
}

/// Author vs narrator inference (research §1.1 "Role inference").
void inferRoles(FileTags &out, const QStringList &dedicatedAuthors,
                const QStringList &dedicatedNarrators)
{
    using normalize::peopleNames;
    static const QRegularExpression readBy(
        uR"(^(.+?)\s+(?:(?:read|narrated|performed|told)\s+by|gelesen von|lu par|leído por|letto da)\s+(.+)$)"_s,
        QRegularExpression::CaseInsensitiveOption);
    QStringList plainArtists;
    QStringList creditAuthors;
    QStringList creditNarrators;
    for (const QString &artist : std::as_const(out.artists)) {
        if (const auto m = readBy.match(artist); m.hasMatch()) {
            creditAuthors.append(m.captured(1));
            creditNarrators.append(m.captured(2));
        } else {
            plainArtists.append(artist);
        }
    }
    creditAuthors = peopleNames(creditAuthors);
    creditNarrators = peopleNames(creditNarrators);
    const QStringList artists = peopleNames(plainArtists);

    const QStringList albumArtists = peopleNames(out.albumArtists);
    const QStringList authors = peopleNames(dedicatedAuthors);
    if (!albumArtists.isEmpty()) {
        out.authors = albumArtists;
        out.authorBasis = AuthorBasis::AlbumArtist;
    } else if (!authors.isEmpty()) {
        out.authors = authors;
        out.authorBasis = AuthorBasis::Dedicated;
    } else if (!creditAuthors.isEmpty()) {
        out.authors = creditAuthors;
        out.authorBasis = AuthorBasis::ArtistCredit;
    } else if (!artists.isEmpty()) {
        out.authors = artists;
        out.authorBasis = AuthorBasis::Artist;
    }

    const QStringList narrators = peopleNames(dedicatedNarrators);
    const QStringList composers = peopleNames(out.composers);
    if (!narrators.isEmpty()) {
        out.narrators = narrators;
        out.narratorBasis = NarratorBasis::Dedicated;
    } else if (!creditNarrators.isEmpty()) {
        out.narrators = creditNarrators;
        out.narratorBasis = NarratorBasis::ArtistCredit;
    } else if (!composers.isEmpty() && !intersects(composers, out.authors)) {
        out.narrators = composers;
        out.narratorBasis = NarratorBasis::Composer;
    } else if (!out.authors.isEmpty()) {
        const QStringList authorKeys = peopleKeys(out.authors);
        const QStringList artistKeys = peopleKeys(artists);
        const bool containsAll =
            std::all_of(authorKeys.cbegin(), authorKeys.cend(),
                        [&](const QString &k) { return artistKeys.contains(k); });
        QStringList extra;
        for (const QString &artist : std::as_const(artists)) {
            if (!authorKeys.contains(normalize::personKey(artist)))
                extra.append(artist);
        }
        if (containsAll && !extra.isEmpty()) {
            out.narrators = extra;
            out.narratorBasis = NarratorBasis::ArtistExtra;
        }
    }
}

struct SeriesFields {
    QString series, part, movementName, movementNumber, grouping, albumSort;
};

void resolveSeries(FileTags &out, const SeriesFields &f)
{
    using normalize::normalizeSequence;
    using normalize::parseSeries;
    if (!f.series.isEmpty()) {
        QString name = f.series;
        QString sequence = f.part.isEmpty() ? f.movementNumber : f.part;
        if (sequence.isEmpty()) {
            if (const auto parsed = parseSeries(f.series)) {
                name = parsed->series;
                sequence = parsed->sequence;
            }
        }
        out.series = normalize::simplify(name);
        out.seriesSequence = normalizeSequence(sequence);
        out.seriesBasis = SeriesBasis::Dedicated;
        return;
    }
    if (!f.movementName.isEmpty()) {
        out.series = normalize::simplify(f.movementName);
        out.seriesSequence =
            normalizeSequence(f.movementNumber.isEmpty() ? f.part : f.movementNumber);
        out.seriesBasis = SeriesBasis::Movement;
        return;
    }
    const std::pair<QString, SeriesBasis> parsedSources[] = {{f.grouping, SeriesBasis::Grouping},
                                                             {f.albumSort, SeriesBasis::AlbumSort}};
    for (const auto &[text, basis] : parsedSources) {
        if (const auto parsed = parseSeries(text)) {
            out.series = parsed->series;
            out.seriesSequence = parsed->sequence;
            out.seriesBasis = basis;
            return;
        }
    }
}

std::pair<int, int> numberPair(const QString &value)
{
    static const QRegularExpression pair(uR"(^\s*(\d+)\s*(?:/\s*(\d+))?)"_s);
    const auto m = pair.match(value);
    if (!m.hasMatch())
        return {0, 0};
    return {m.captured(1).toInt(), m.captured(2).toInt()};
}

/// Interprets raw tags with the key table of their convention.
void resolve(const Collector &c, Family family, FileTags &out, const QString &fileName)
{
    const KeyTable &k = keysFor(family);
    const auto text = [&](const Keys &keys) -> QString {
        for (const QLatin1StringView key : keys) {
            for (const QString &v : c.values(key)) {
                if (!normalize::isPlaceholder(v))
                    return v.trimmed();
            }
        }
        return {};
    };
    const auto list = [&](const Keys &keys) -> QStringList {
        for (const QLatin1StringView key : keys) {
            QStringList values;
            for (const QString &v : c.values(key)) {
                if (!normalize::isPlaceholder(v))
                    values.append(normalize::simplify(v));
            }
            values.removeDuplicates();
            if (!values.isEmpty())
                return values;
        }
        return {};
    };

    out.title = normalize::simplify(text(k.title));
    out.album = normalize::simplify(text(k.album));
    out.subtitle = normalize::simplify(text(k.subtitle));
    out.albumArtists = list(k.albumArtist);
    out.artists = list(k.artist);
    out.composers = list(k.composer);
    inferRoles(out, list(k.author), list(k.narrator));
    resolveSeries(out,
                  {text(k.series), text(k.seriesPart), text(k.movementName), text(k.movementNumber),
                   text(k.grouping), text(k.albumSort)});

    static const QRegularExpression numericGenre(uR"(^\(?(\d{1,3})\)?$)"_s);
    for (const QString &value : list(k.genre)) {
        QString genre = value;
        if (const auto m = numericGenre.match(genre); m.hasMatch() && family != Family::Mp4)
            genre = toQString(TagLib::ID3v1::genre(m.captured(1).toInt()));
        for (const QString &g : normalize::splitGenres(genre)) {
            if (!out.genres.contains(g, Qt::CaseInsensitive))
                out.genres.append(g);
        }
    }
    out.year = normalize::parseYear(text(k.year));
    out.publisher = normalize::simplify(text(k.publisher));
    out.description = text(k.description);
    const QString language = text(k.language);
    const QString code = normalize::languageCode(language);
    out.language = code.isEmpty() ? language : code;
    out.isbn = normalize::isbn(text(k.isbn));
    for (const QLatin1StringView key : k.asin) {
        for (const QString &v : c.values(key)) {
            if (out.asin.isEmpty())
                out.asin = normalize::asin(v);
        }
    }
    static const QRegularExpression asinInUrl(uR"((?:/|asin=)(B0[0-9A-Z]{8})(?:[/?&#]|$))"_s);
    for (const QLatin1StringView key : k.asinUrl) {
        for (const QString &v : c.values(key)) {
            if (const auto m = asinInUrl.match(v); m.hasMatch() && out.asin.isEmpty())
                out.asin = m.captured(1);
        }
    }

    std::tie(out.trackNumber, out.trackTotal) = numberPair(text(k.track));
    if (out.trackTotal == 0)
        out.trackTotal = numberPair(text(k.trackTotal)).first;
    std::tie(out.discNumber, out.discTotal) = numberPair(text(k.disc));
    if (out.discTotal == 0)
        out.discTotal = numberPair(text(k.discTotal)).first;

    out.showMovement = text(k.showMovement) == u"1"_s;
    const bool mediaTypeSaysBook = text(k.mediaType).contains(u"audiobook"_s, Qt::CaseInsensitive);
    const bool stikSaysBook = text(k.mediaKind) == QString::number(Mp4AudiobookStik);
    const bool genreSaysBook =
        std::any_of(out.genres.cbegin(), out.genres.cend(), [](const QString &g) {
            return normalize::isMediaKindGenre(g)
                && g.compare(u"podcast"_s, Qt::CaseInsensitive) != 0;
        });
    out.audiobookHint = mediaTypeSaysBook || stikSaysBook || genreSaysBook
        || QFileInfo(fileName).suffix().compare(u"m4b"_s, Qt::CaseInsensitive) == 0;
}

AudioContainer containerFromExtension(const QString &extension)
{
    static const QMap<QString, AudioContainer> map{
        {u"mp3"_s, AudioContainer::Mpeg},      {u"mp2"_s, AudioContainer::Mpeg},
        {u"mpga"_s, AudioContainer::Mpeg},     {u"m4a"_s, AudioContainer::Mp4},
        {u"m4b"_s, AudioContainer::Mp4},       {u"mp4"_s, AudioContainer::Mp4},
        {u"m4p"_s, AudioContainer::Mp4},       {u"flac"_s, AudioContainer::Flac},
        {u"ogg"_s, AudioContainer::OggVorbis}, {u"oga"_s, AudioContainer::OggVorbis},
        {u"opus"_s, AudioContainer::OggOpus},  {u"spx"_s, AudioContainer::OggSpeex},
        {u"wav"_s, AudioContainer::Wav},       {u"aif"_s, AudioContainer::Aiff},
        {u"aiff"_s, AudioContainer::Aiff},     {u"wma"_s, AudioContainer::Asf},
        {u"asf"_s, AudioContainer::Asf},       {u"ape"_s, AudioContainer::Ape},
        {u"wv"_s, AudioContainer::WavPack},    {u"mpc"_s, AudioContainer::Musepack},
        {u"mka"_s, AudioContainer::Matroska},  {u"webm"_s, AudioContainer::Matroska},
    };
    return map.value(extension, AudioContainer::Unknown);
}

template <typename File>
Result<std::unique_ptr<TagLib::File>> validated(std::unique_ptr<File> file, const char *what)
{
    if (!file->isValid())
        return makeError(ErrorCode::Corrupt,
                         u"Not a readable %1 file"_s.arg(QLatin1StringView(what)));
    return std::unique_ptr<TagLib::File>(std::move(file));
}

/// Opens @p stream as @p container and extracts its tags into @p x.
Result<std::unique_ptr<TagLib::File>> openAndExtract(AudioContainer container,
                                                     detail::QIODeviceStream &stream, Extracted &x,
                                                     const TagReader::Options &options)
{
    switch (container) {
    case AudioContainer::Mpeg: {
#if TAGLIB_MAJOR_VERSION >= 2
        auto file = std::make_unique<TagLib::MPEG::File>(&stream, true, PropertiesStyle);
#else
        auto file = std::make_unique<TagLib::MPEG::File>(
            &stream, TagLib::ID3v2::FrameFactory::instance(), true, PropertiesStyle);
#endif
        if (file->isValid()) {
            if (file->hasID3v2Tag())
                extractId3v2(*file->ID3v2Tag(), x, options);
            else if (file->hasAPETag())
                extractApe(*file->APETag(), x, options);
            if (file->hasID3v1Tag()) {
                if (x.formats.isEmpty())
                    x.family = Family::Id3;
                if (x.family == Family::Id3)
                    extractId3v1(*file->ID3v1Tag(), x);
            }
        }
        return validated(std::move(file), "MPEG");
    }
    case AudioContainer::Mp4: {
        auto file = std::make_unique<TagLib::MP4::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->hasMP4Tag())
            extractMp4(*file->tag(), x, options);
        x.family = Family::Mp4;
        return validated(std::move(file), "MP4");
    }
    case AudioContainer::Flac: {
#if TAGLIB_MAJOR_VERSION >= 2
        auto file = std::make_unique<TagLib::FLAC::File>(&stream, true, PropertiesStyle);
#else
        auto file = std::make_unique<TagLib::FLAC::File>(
            &stream, TagLib::ID3v2::FrameFactory::instance(), true, PropertiesStyle);
#endif
        if (file->isValid()) {
            if (file->hasXiphComment())
                extractXiph(*file->xiphComment(), x, options);
            for (TagLib::FLAC::Picture *picture : file->pictureList()) {
                addPicture(x, picture->data(), toQString(picture->mimeType()), int(picture->type()),
                           toQString(picture->description()), options);
            }
        }
        return validated(std::move(file), "FLAC");
    }
    case AudioContainer::OggVorbis: {
        auto file = std::make_unique<TagLib::Ogg::Vorbis::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->tag())
            extractXiph(*file->tag(), x, options);
        return validated(std::move(file), "Ogg Vorbis");
    }
    case AudioContainer::OggOpus: {
        auto file = std::make_unique<TagLib::Ogg::Opus::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->tag())
            extractXiph(*file->tag(), x, options);
        return validated(std::move(file), "Opus");
    }
    case AudioContainer::OggFlac: {
        auto file = std::make_unique<TagLib::Ogg::FLAC::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->tag())
            extractXiph(*file->tag(), x, options);
        return validated(std::move(file), "Ogg FLAC");
    }
    case AudioContainer::OggSpeex: {
        auto file = std::make_unique<TagLib::Ogg::Speex::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->tag())
            extractXiph(*file->tag(), x, options);
        return validated(std::move(file), "Speex");
    }
    case AudioContainer::Wav: {
        auto file = std::make_unique<TagLib::RIFF::WAV::File>(&stream, true, PropertiesStyle);
        if (file->isValid()) {
            if (file->hasID3v2Tag())
                extractId3v2(*file->ID3v2Tag(), x, options);
            else if (file->hasInfoTag())
                extractRiffInfo(*file->InfoTag(), x);
        }
        return validated(std::move(file), "WAV");
    }
    case AudioContainer::Aiff: {
        auto file = std::make_unique<TagLib::RIFF::AIFF::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->hasID3v2Tag())
            extractId3v2(*file->tag(), x, options);
        return validated(std::move(file), "AIFF");
    }
    case AudioContainer::Asf: {
        auto file = std::make_unique<TagLib::ASF::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->tag())
            extractAsf(*file->tag(), x, options);
        return validated(std::move(file), "ASF");
    }
    case AudioContainer::Ape: {
        auto file = std::make_unique<TagLib::APE::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->hasAPETag())
            extractApe(*file->APETag(), x, options);
        return validated(std::move(file), "APE");
    }
    case AudioContainer::WavPack: {
        auto file = std::make_unique<TagLib::WavPack::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->hasAPETag())
            extractApe(*file->APETag(), x, options);
        return validated(std::move(file), "WavPack");
    }
    case AudioContainer::Musepack: {
        auto file = std::make_unique<TagLib::MPC::File>(&stream, true, PropertiesStyle);
        if (file->isValid() && file->hasAPETag())
            extractApe(*file->APETag(), x, options);
        return validated(std::move(file), "Musepack");
    }
    case AudioContainer::Matroska:
#if DOGEAR_TAGLIB_HAS_MATROSKA
    {
        auto file = std::make_unique<TagLib::Matroska::File>(&stream, true, PropertiesStyle);
        if (file->isValid()) {
            TagLib::PropertyMap properties = file->properties();
            // TagLib 2.3 leaves the title FFmpeg and mkvmerge write out of
            // properties(); only tag()->title() reports it.
            if (!properties.contains("TITLE") && file->tag() && !file->tag()->title().isEmpty())
                properties.insert("TITLE", TagLib::StringList(file->tag()->title()));
            extractProperties(properties, x);
        }
        return validated(std::move(file), "Matroska");
    }
#else
        return makeError(ErrorCode::Unsupported,
                         u"Matroska needs TagLib 2.2 or later (built with %1)"_s.arg(
                             TagReader::tagLibVersion()));
#endif
    case AudioContainer::Unknown:
        break;
    }
    return makeError(ErrorCode::Unsupported, u"Unrecognised audio container"_s);
}

/// The stream claims far more audio than the file holds (bytes).
bool isTruncated(const FileTags &tags, qint64 sizeBytes)
{
    constexpr qint64 BitsPerByte = 8;
    constexpr qint64 MinExpectedBytes = 4096;
    constexpr qint64 PresentFraction = 4; // less than a quarter present = truncated
    const qint64 expectedBytes = qint64(tags.bitrateKbps) * tags.durationMs / BitsPerByte;
    return expectedBytes > MinExpectedBytes && sizeBytes * PresentFraction < expectedBytes;
}

} // namespace

Result<FileTags> TagReader::read(QIODevice &device, const QString &fileNameHint)
{
    return read(device, fileNameHint, Options{});
}

Result<FileTags> TagReader::read(QIODevice &device, const QString &fileNameHint,
                                 const Options &options)
{
    if (!device.isOpen() || !device.isReadable() || device.isSequential())
        return makeError(ErrorCode::InvalidArgument, u"Device must be open, readable, seekable"_s);
    if (device.size() <= 0)
        return makeError(ErrorCode::Corrupt, u"Empty file"_s);

    const AudioContainer container = detectContainer(device, fileNameHint);
    Extracted x;
    FileTags out;
    out.container = container;
    {
        detail::QIODeviceStream stream(device, fileNameHint);
        Result<std::unique_ptr<TagLib::File>> file = openAndExtract(container, stream, x, options);
        if (!file) {
            qCDebug(lcMetadata) << "Cannot read tags of" << fileNameHint << file.error();
            return file.error();
        }
        const TagLib::AudioProperties *properties = file.value()->audioProperties();
        if (properties) {
            out.durationMs = properties->lengthInMilliseconds();
            out.bitrateKbps = properties->bitrate();
            out.sampleRateHz = properties->sampleRate();
            out.channels = properties->channels();
        }
        // TagLib accepts some garbage (any bytes as MPEG, headers without
        // data); demand a plausible audio stream.
        if (out.sampleRateHz <= 0 || (container == AudioContainer::Mpeg && out.durationMs <= 0))
            return makeError(ErrorCode::Corrupt, u"No audio stream found"_s);
        if (isTruncated(out, device.size()))
            return makeError(ErrorCode::Corrupt, u"File is truncated"_s);
    }

    out.tagFormat = x.formats.join(u'+');
    out.id3v2MajorVersion = x.id3Version;
    out.raw = x.tags.raw();
    out.pictures = x.pictures;
    resolve(x.tags, x.family, out, fileNameHint);

    out.chapters = x.chapters;
    out.chapterKind = x.chapterKind;
    if (container == AudioContainer::Mp4) {
        const detail::Mp4Chapters mp4 = detail::readMp4Chapters(device, out.durationMs);
        out.chapters = mp4.chapters;
        out.chapterKind = mp4.kind;
    }
    if (out.chapters.isEmpty()) {
        const QStringList markers = x.tags.values(u"TXXX:OVERDRIVEMEDIAMARKERS"_s);
        if (!markers.isEmpty()) {
            const Result<QList<Chapter>> parsed =
                SidecarParser::parseOverDriveMarkers(markers.first());
            if (parsed && !parsed.value().isEmpty()) {
                out.chapters = parsed.value();
                out.chapterKind = ChapterKind::OverDrive;
            }
        }
    }
    normalize::finalizeChapters(out.chapters, out.durationMs);
    if (out.chapters.isEmpty())
        out.chapterKind = ChapterKind::None;
    return out;
}

AudioContainer TagReader::detectContainer(QIODevice &device, const QString &fileNameHint)
{
    const AudioContainer byExtension =
        containerFromExtension(QFileInfo(fileNameHint).suffix().toLower());
    QByteArray head;
    constexpr qint64 HeadBytes = 64;
    if (device.isOpen() && !device.isSequential() && device.seek(0)) {
        head = device.read(HeadBytes);
        device.seek(0);
    }
    if (head.startsWith("fLaC"))
        return AudioContainer::Flac;
    if (head.startsWith("OggS")) {
        const QByteArray codec = head.mid(28, 8);
        if (codec.startsWith("OpusHead"))
            return AudioContainer::OggOpus;
        if (codec.startsWith(QByteArray::fromHex("01766f72626973")))
            return AudioContainer::OggVorbis;
        if (codec.startsWith(QByteArray::fromHex("7f464c4143")))
            return AudioContainer::OggFlac;
        if (codec.startsWith("Speex"))
            return AudioContainer::OggSpeex;
        return byExtension == AudioContainer::Unknown ? AudioContainer::OggVorbis : byExtension;
    }
    if (head.size() >= 12 && head.mid(4, 4) == "ftyp")
        return AudioContainer::Mp4;
    if (head.startsWith("RIFF") && head.mid(8, 4) == "WAVE")
        return AudioContainer::Wav;
    if (head.startsWith("FORM") && (head.mid(8, 4) == "AIFF" || head.mid(8, 4) == "AIFC"))
        return AudioContainer::Aiff;
    if (head.startsWith(QByteArray::fromHex("3026b2758e66cf11")))
        return AudioContainer::Asf;
    if (head.startsWith("MAC "))
        return AudioContainer::Ape;
    if (head.startsWith("wvpk"))
        return AudioContainer::WavPack;
    if (head.startsWith("MPCK") || head.startsWith("MP+"))
        return AudioContainer::Musepack;
    if (head.startsWith(QByteArray::fromHex("1a45dfa3")))
        return AudioContainer::Matroska;
    if (head.startsWith("ID3")) {
        // ID3 may prefix other formats; trust the extension only for those.
        switch (byExtension) {
        case AudioContainer::Flac:
        case AudioContainer::Ape:
        case AudioContainer::WavPack:
        case AudioContainer::Musepack:
            return byExtension;
        default:
            return AudioContainer::Mpeg;
        }
    }
    if (byExtension != AudioContainer::Unknown)
        return byExtension;
    constexpr quint8 SyncByte = 0xFF;
    constexpr quint8 SyncMask = 0xE0;
    if (head.size() >= 2 && quint8(head.at(0)) == SyncByte
        && (quint8(head.at(1)) & SyncMask) == SyncMask)
        return AudioContainer::Mpeg;
    return AudioContainer::Unknown;
}

bool TagReader::isMatroskaSupported()
{
    return DOGEAR_TAGLIB_HAS_MATROSKA != 0;
}

QString TagReader::tagLibVersion()
{
    return u"%1.%2.%3"_s.arg(TAGLIB_MAJOR_VERSION)
        .arg(TAGLIB_MINOR_VERSION)
        .arg(TAGLIB_PATCH_VERSION);
}

} // namespace dogear::metadata
