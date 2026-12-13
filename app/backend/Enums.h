// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The enumerations of docs/ui-backend-contract.md, one QML-visible namespace
// each, so that QML writes `ReadingStatus.Finished` exactly as with the mock.
// Values and order match ui/mock/Dogear/Backend/*.qml.

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace dogear::app::qmlenums {

namespace LoadStatus {
Q_NAMESPACE
QML_NAMED_ELEMENT(LoadStatus)
enum Value { Idle, Loading, Ready, Empty, Error };
Q_ENUM_NS(Value)
} // namespace LoadStatus

namespace ReadingStatus {
Q_NAMESPACE
QML_NAMED_ELEMENT(ReadingStatus)
enum Value { NotStarted, InProgress, Finished };
Q_ENUM_NS(Value)
} // namespace ReadingStatus

namespace SourceKind {
Q_NAMESPACE
QML_NAMED_ELEMENT(SourceKind)
enum Value { Folder, Archive, SingleFile, Stream };
Q_ENUM_NS(Value)
} // namespace SourceKind

namespace SleepMode {
Q_NAMESPACE
QML_NAMED_ELEMENT(SleepMode)
enum Value { Off, Duration, EndOfChapter };
Q_ENUM_NS(Value)
} // namespace SleepMode

namespace DownloadState {
Q_NAMESPACE
QML_NAMED_ELEMENT(DownloadState)
enum Value { None, Queued, Downloading, Paused, Verifying, Completed, Failed };
Q_ENUM_NS(Value)
} // namespace DownloadState

namespace LinkKind {
Q_NAMESPACE
QML_NAMED_ELEMENT(LinkKind)
enum Value {
    Wikipedia,
    Wikidata,
    Website,
    X,
    Facebook,
    Instagram,
    YouTube,
    Mastodon,
    Goodreads,
    OpenLibrary,
    LibriVox,
    InternetArchive,
    ProjectGutenberg,
    TextSource,
    Other
};
Q_ENUM_NS(Value)
} // namespace LinkKind

namespace FacetKind {
Q_NAMESPACE
QML_NAMED_ELEMENT(FacetKind)
enum Value { Authors, Narrators, Series, Genres, Topics, AgeGroups, Languages, Tags };
Q_ENUM_NS(Value)
} // namespace FacetKind

namespace BookSort {
Q_NAMESPACE
QML_NAMED_ELEMENT(BookSort)
enum Value { Title, Author, DateAdded, LastPlayed, Duration, Progress, Series };
Q_ENUM_NS(Value)
} // namespace BookSort

namespace NoticeKind {
Q_NAMESPACE
QML_NAMED_ELEMENT(NoticeKind)
enum Value { Info, Success, Warning, Error };
Q_ENUM_NS(Value)
} // namespace NoticeKind

} // namespace dogear::app::qmlenums
