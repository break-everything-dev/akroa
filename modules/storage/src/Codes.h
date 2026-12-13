// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Metadata.h>
#include <dogear/core/Progress.h>

#include <array>

// The integer codes under which core's enums are stored. They are part of
// the on-disk format: never renumber, only append. Enumerator order in core
// is free to change; the switches below are what pins the meaning.
//
// Adding an enumerator to core makes the matching toCode() fail to compile
// (-Wswitch). Give it the next free code and add it to the All... list next
// to it. A code this build does not know (written by a newer app) reads back
// as the fallback passed to the ...FromCode() function.
namespace dogear::storage::detail {

// Declared up front: decode() looks them up from its point of definition
// (the enums live in namespace dogear, so argument-dependent lookup cannot).
constexpr int toCode(LinkKind kind);
constexpr int toCode(TagKind kind);
constexpr int toCode(ContributorRole role);
constexpr int toCode(CoverSource source);
constexpr int toCode(BookSourceKind kind);
constexpr int toCode(Availability availability);
constexpr int toCode(ChapterSource source);
constexpr int toCode(MetadataSource source);
constexpr int toCode(ReadingStatus status);
constexpr int toCode(BookmarkKind kind);
constexpr int toCode(ListeningEventKind kind);

template <typename Enum, std::size_t Count>
[[nodiscard]] constexpr Enum decode(const std::array<Enum, Count> &all, int code, Enum fallback)
{
    for (const Enum candidate : all) {
        if (toCode(candidate) == code)
            return candidate;
    }
    return fallback;
}

[[nodiscard]] constexpr int toCode(LinkKind kind)
{
    switch (kind) {
    case LinkKind::Wikipedia:
        return 0;
    case LinkKind::Wikidata:
        return 1;
    case LinkKind::Website:
        return 2;
    case LinkKind::X:
        return 3;
    case LinkKind::Facebook:
        return 4;
    case LinkKind::Instagram:
        return 5;
    case LinkKind::YouTube:
        return 6;
    case LinkKind::Mastodon:
        return 7;
    case LinkKind::Goodreads:
        return 8;
    case LinkKind::OpenLibrary:
        return 9;
    case LinkKind::LibriVox:
        return 10;
    case LinkKind::InternetArchive:
        return 11;
    case LinkKind::ProjectGutenberg:
        return 12;
    case LinkKind::TextSource:
        return 13;
    case LinkKind::Other:
        return 14;
    }
    return 14;
}
inline constexpr std::array AllLinkKinds = {
    LinkKind::Wikipedia,
    LinkKind::Wikidata,
    LinkKind::Website,
    LinkKind::X,
    LinkKind::Facebook,
    LinkKind::Instagram,
    LinkKind::YouTube,
    LinkKind::Mastodon,
    LinkKind::Goodreads,
    LinkKind::OpenLibrary,
    LinkKind::LibriVox,
    LinkKind::InternetArchive,
    LinkKind::ProjectGutenberg,
    LinkKind::TextSource,
    LinkKind::Other,
};
[[nodiscard]] constexpr LinkKind linkKindFromCode(int code)
{
    return decode(AllLinkKinds, code, LinkKind::Other);
}

[[nodiscard]] constexpr int toCode(TagKind kind)
{
    switch (kind) {
    case TagKind::Genre:
        return 0;
    case TagKind::Topic:
        return 1;
    case TagKind::AgeGroup:
        return 2;
    case TagKind::Era:
        return 3;
    case TagKind::Custom:
        return 4;
    }
    return 4;
}
inline constexpr std::array AllTagKinds = {
    TagKind::Genre, TagKind::Topic, TagKind::AgeGroup, TagKind::Era, TagKind::Custom,
};
[[nodiscard]] constexpr TagKind tagKindFromCode(int code)
{
    return decode(AllTagKinds, code, TagKind::Custom);
}

[[nodiscard]] constexpr int toCode(ContributorRole role)
{
    switch (role) {
    case ContributorRole::Author:
        return 0;
    case ContributorRole::Narrator:
        return 1;
    case ContributorRole::Translator:
        return 2;
    case ContributorRole::Editor:
        return 3;
    case ContributorRole::Other:
        return 4;
    }
    return 4;
}
inline constexpr std::array AllContributorRoles = {
    ContributorRole::Author, ContributorRole::Narrator, ContributorRole::Translator,
    ContributorRole::Editor, ContributorRole::Other,
};
[[nodiscard]] constexpr ContributorRole contributorRoleFromCode(int code)
{
    return decode(AllContributorRoles, code, ContributorRole::Other);
}

[[nodiscard]] constexpr int toCode(CoverSource source)
{
    switch (source) {
    case CoverSource::None:
        return 0;
    case CoverSource::Embedded:
        return 1;
    case CoverSource::Sidecar:
        return 2;
    case CoverSource::Catalog:
        return 3;
    case CoverSource::User:
        return 4;
    }
    return 0;
}
inline constexpr std::array AllCoverSources = {
    CoverSource::None,    CoverSource::Embedded, CoverSource::Sidecar,
    CoverSource::Catalog, CoverSource::User,
};
[[nodiscard]] constexpr CoverSource coverSourceFromCode(int code)
{
    return decode(AllCoverSources, code, CoverSource::None);
}

[[nodiscard]] constexpr int toCode(BookSourceKind kind)
{
    switch (kind) {
    case BookSourceKind::Folder:
        return 0;
    case BookSourceKind::Archive:
        return 1;
    case BookSourceKind::SingleFile:
        return 2;
    case BookSourceKind::Stream:
        return 3;
    }
    return 0;
}
inline constexpr std::array AllBookSourceKinds = {
    BookSourceKind::Folder,
    BookSourceKind::Archive,
    BookSourceKind::SingleFile,
    BookSourceKind::Stream,
};
[[nodiscard]] constexpr BookSourceKind bookSourceKindFromCode(int code)
{
    return decode(AllBookSourceKinds, code, BookSourceKind::Folder);
}

[[nodiscard]] constexpr int toCode(Availability availability)
{
    switch (availability) {
    case Availability::Present:
        return 0;
    case Availability::Missing:
        return 1;
    }
    return 0;
}
inline constexpr std::array AllAvailabilities = {Availability::Present, Availability::Missing};
[[nodiscard]] constexpr Availability availabilityFromCode(int code)
{
    // An unknown state must not make a book look playable.
    return decode(AllAvailabilities, code, Availability::Missing);
}

[[nodiscard]] constexpr int toCode(ChapterSource source)
{
    switch (source) {
    case ChapterSource::Embedded:
        return 0;
    case ChapterSource::CueSheet:
        return 1;
    case ChapterSource::FileBoundary:
        return 2;
    case ChapterSource::Catalog:
        return 3;
    case ChapterSource::User:
        return 4;
    }
    return 2;
}
inline constexpr std::array AllChapterSources = {
    ChapterSource::Embedded, ChapterSource::CueSheet, ChapterSource::FileBoundary,
    ChapterSource::Catalog,  ChapterSource::User,
};
[[nodiscard]] constexpr ChapterSource chapterSourceFromCode(int code)
{
    return decode(AllChapterSources, code, ChapterSource::FileBoundary);
}

[[nodiscard]] constexpr int toCode(MetadataSource source)
{
    switch (source) {
    case MetadataSource::User:
        return 0;
    case MetadataSource::Sidecar:
        return 1;
    case MetadataSource::Catalog:
        return 2;
    case MetadataSource::EmbeddedTags:
        return 3;
    case MetadataSource::OnlineLookup:
        return 4;
    case MetadataSource::Path:
        return 5;
    case MetadataSource::Inferred:
        return 6;
    }
    return 6;
}
inline constexpr std::array AllMetadataSources = {
    MetadataSource::User,         MetadataSource::Sidecar,      MetadataSource::Catalog,
    MetadataSource::EmbeddedTags, MetadataSource::OnlineLookup, MetadataSource::Path,
    MetadataSource::Inferred,
};
[[nodiscard]] constexpr MetadataSource metadataSourceFromCode(int code)
{
    return decode(AllMetadataSources, code, MetadataSource::Inferred);
}

[[nodiscard]] constexpr int toCode(ReadingStatus status)
{
    switch (status) {
    case ReadingStatus::NotStarted:
        return 0;
    case ReadingStatus::InProgress:
        return 1;
    case ReadingStatus::Finished:
        return 2;
    }
    return 0;
}
inline constexpr std::array AllReadingStatuses = {
    ReadingStatus::NotStarted,
    ReadingStatus::InProgress,
    ReadingStatus::Finished,
};
[[nodiscard]] constexpr ReadingStatus readingStatusFromCode(int code)
{
    // An unknown status must not hide a position: treat the book as started.
    return decode(AllReadingStatuses, code, ReadingStatus::InProgress);
}

[[nodiscard]] constexpr int toCode(BookmarkKind kind)
{
    switch (kind) {
    case BookmarkKind::User:
        return 0;
    case BookmarkKind::SleepTimer:
        return 1;
    }
    return 0;
}
inline constexpr std::array AllBookmarkKinds = {BookmarkKind::User, BookmarkKind::SleepTimer};
[[nodiscard]] constexpr BookmarkKind bookmarkKindFromCode(int code)
{
    return decode(AllBookmarkKinds, code, BookmarkKind::User);
}

[[nodiscard]] constexpr int toCode(ListeningEventKind kind)
{
    switch (kind) {
    case ListeningEventKind::Played:
        return 0;
    case ListeningEventKind::Seeked:
        return 1;
    case ListeningEventKind::Finished:
        return 2;
    case ListeningEventKind::Restarted:
        return 3;
    case ListeningEventKind::MarkedFinished:
        return 4;
    case ListeningEventKind::MarkedUnfinished:
        return 5;
    }
    return 1;
}
inline constexpr std::array AllListeningEventKinds = {
    ListeningEventKind::Played,         ListeningEventKind::Seeked,
    ListeningEventKind::Finished,       ListeningEventKind::Restarted,
    ListeningEventKind::MarkedFinished, ListeningEventKind::MarkedUnfinished,
};
[[nodiscard]] constexpr ListeningEventKind listeningEventKindFromCode(int code)
{
    // Unknown kinds must not count as listening time or as a completion.
    return decode(AllListeningEventKinds, code, ListeningEventKind::Seeked);
}

} // namespace dogear::storage::detail
