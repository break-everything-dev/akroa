// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>
#include <QString>

namespace dogear {

/// Where a piece of metadata came from, strongest first. A value from a
/// stronger source is never overwritten by a weaker one, and nothing ever
/// overwrites the user (OB-16).
enum class MetadataSource {
    User,         ///< Typed or chosen by the user. Always wins.
    Sidecar,      ///< metadata.json, .opf, .nfo ... next to the audio.
    Catalog,      ///< The catalogue the book was downloaded/streamed from.
    EmbeddedTags, ///< ID3, MP4 atoms, Vorbis comments ...
    OnlineLookup, ///< Open Library, Wikidata ... matched by search.
    Path,         ///< Parsed from folder and file names.
    Inferred,     ///< Heuristics of last resort.
};

/// How strongly a source's value is trusted: higher replaces lower, equal may
/// replace equal (OB-16). User is the strongest, Inferred the weakest. The one
/// definition shared by `metadata` and `storage`.
[[nodiscard]] constexpr int strength(MetadataSource source) noexcept
{
    switch (source) {
    case MetadataSource::User:
        return 7;
    case MetadataSource::Sidecar:
        return 6;
    case MetadataSource::Catalog:
        return 5;
    case MetadataSource::EmbeddedTags:
        return 4;
    case MetadataSource::OnlineLookup:
        return 3;
    case MetadataSource::Path:
        return 2;
    case MetadataSource::Inferred:
        return 1;
    }
    return 0;
}

/// Names of the metadata fields that carry provenance. Keep in sync with the
/// storage schema and the metadata merger.
namespace field {
inline constexpr QLatin1StringView Title{"title"};
inline constexpr QLatin1StringView Subtitle{"subtitle"};
inline constexpr QLatin1StringView Description{"description"};
inline constexpr QLatin1StringView Language{"language"};
inline constexpr QLatin1StringView Publisher{"publisher"};
inline constexpr QLatin1StringView Year{"year"};
inline constexpr QLatin1StringView Authors{"authors"};
inline constexpr QLatin1StringView Narrators{"narrators"};
inline constexpr QLatin1StringView Translators{"translators"};
inline constexpr QLatin1StringView Series{"series"};
inline constexpr QLatin1StringView Genres{"genres"};
inline constexpr QLatin1StringView Topics{"topics"};
inline constexpr QLatin1StringView AgeGroup{"ageGroup"};
inline constexpr QLatin1StringView Cover{"cover"};
inline constexpr QLatin1StringView Chapters{"chapters"};
inline constexpr QLatin1StringView ExternalIds{"externalIds"};
inline constexpr QLatin1StringView Links{"links"};
} // namespace field

/// Records which source supplied a book's field and how sure we are.
struct FieldProvenance {
    QString field;
    MetadataSource source = MetadataSource::Inferred;
    double confidence = 0.0; ///< 0..1
    bool locked = false;     ///< Set when the user edited the field.

    friend bool operator==(const FieldProvenance &, const FieldProvenance &) = default;
};

} // namespace dogear
