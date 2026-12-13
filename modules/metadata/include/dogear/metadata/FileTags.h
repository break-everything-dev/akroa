// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

/// Audio container recognised by TagReader.
enum class AudioContainer {
    Unknown,
    Mpeg, ///< MP3/MP2
    Mp4,  ///< M4B/M4A/MP4
    Flac,
    OggVorbis,
    OggOpus,
    OggFlac,
    OggSpeex,
    Wav,
    Aiff,
    Asf, ///< WMA
    Ape,
    WavPack,
    Musepack,
    Matroska, ///< MKA/WebM; needs TagLib >= 2.2
};

/// Where a file's chapter marks came from.
enum class ChapterKind {
    None,
    Id3Chap,        ///< ID3v2 CHAP (+ CTOC) frames.
    Mp4QuickTime,   ///< QuickTime chapter text track.
    Mp4Nero,        ///< Nero `chpl` atom.
    VorbisComments, ///< CHAPTERxxx / CHAPTERxxxNAME.
    OverDrive,      ///< TXXX "OverDrive MediaMarkers".
};

/// Which tag convention produced FileTags::narrators (research §1.1).
enum class NarratorBasis {
    None,
    Dedicated,    ///< NARRATOR, ©nrt, READER ...
    Composer,     ///< Composer (Audible convention); a weak signal.
    ArtistCredit, ///< "Author read by Narrator" in the artist.
    ArtistExtra,  ///< Names in the artist beyond the album artist.
};

enum class AuthorBasis {
    None,
    AlbumArtist,
    Dedicated, ///< AUTHOR
    ArtistCredit,
    Artist,
};

enum class SeriesBasis {
    None,
    Dedicated, ///< SERIES / SERIES-PART
    Movement,  ///< MVNM/MVIN, ©mvn/©mvi
    Grouping,  ///< Parsed from TIT1/GRP1/©grp/CONTENTGROUP
    AlbumSort, ///< Parsed from the album sort key (weak)
};

/// A picture stored in an audio file's tags.
struct EmbeddedPicture {
    static constexpr int FrontCover = 3; ///< ID3/FLAC picture type "front cover".
    static constexpr int Other = 0;
    static constexpr int Untyped = -1; ///< MP4 `covr`, APE, legacy fields.

    int pictureType = Untyped;
    QString mimeType;
    QString description;
    QByteArray data;
    int widthPx = 0; ///< 0 when the image header could not be read.
    int heightPx = 0;

    friend bool operator==(const EmbeddedPicture &, const EmbeddedPicture &) = default;
};

/// A raw key/value as found in the file, for debugging and for signals that
/// have no field of their own. Keys are as written ("TXXX:SERIES", "©nam").
struct RawTag {
    QString key;
    QString value;

    friend bool operator==(const RawTag &, const RawTag &) = default;
};

/// Everything TagReader learns about one audio file. Book-level fields are
/// the values this file claims; combining files is Evidence's job.
struct FileTags {
    AudioContainer container = AudioContainer::Unknown;
    QString tagFormat;         ///< "ID3v2.3", "MP4", "Xiph", "ASF", "APE", "RIFF INFO" ...
    int id3v2MajorVersion = 0; ///< 3 or 4 when an ID3v2 tag was read.

    QString title; ///< Track / section title.
    QString album; ///< Usually the book title.
    QString subtitle;
    QStringList artists;
    QStringList albumArtists;
    QStringList composers;

    QStringList authors; ///< After role inference.
    AuthorBasis authorBasis = AuthorBasis::None;
    QStringList narrators; ///< After role inference.
    NarratorBasis narratorBasis = NarratorBasis::None;

    QString series;
    QString seriesSequence; ///< Normalised ("3", "2.5").
    SeriesBasis seriesBasis = SeriesBasis::None;
    bool showMovement = false; ///< MP4 `shwm` / SHOWMOVEMENT = 1.

    QStringList genres; ///< Media-kind values ("Audiobook") are kept here.
    int year = 0;
    QString publisher;
    QString description;
    QString language; ///< BCP 47 when recognised, else as written.
    QString isbn;
    QString asin;
    int trackNumber = 0;
    int trackTotal = 0;
    int discNumber = 0;
    int discTotal = 0;
    bool audiobookHint = false; ///< Genre/media type/stik/extension say "audiobook".

    qint64 durationMs = 0;
    int bitrateKbps = 0;
    int sampleRateHz = 0;
    int channels = 0;

    QList<Chapter> chapters; ///< File-relative times, source Embedded.
    ChapterKind chapterKind = ChapterKind::None;
    QList<EmbeddedPicture> pictures;
    QList<RawTag> raw;

    /// Index of the picture to use as cover: front cover, else "other" or
    /// untyped, else the first; -1 when there are none.
    [[nodiscard]] int preferredPictureIndex() const;

    /// Raw values whose key equals @p key, case-insensitively.
    [[nodiscard]] QStringList rawValues(const QString &key) const;
};

} // namespace dogear::metadata
