// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/containers/Config.h>

#include <QString>
#include <QStringList>

namespace akroa::library {

/// Which kinds of evidence the scanner gathers for new and changed books.
struct EvidenceSources {
    bool tags = true;              ///< Embedded tags (durations and chapters are always read).
    bool sidecars = true;          ///< metadata.json, .opf, .nfo, desc.txt, .cue, IA xml ...
    bool paths = true;             ///< Folder and file names.
    bool libriVox = true;          ///< LibriVox / Internet Archive recogniser.
    bool downloadManifests = true; ///< `<file>.akroa.json` next to downloads (ADR-011).
    bool covers = true;            ///< Embedded and sidecar cover images.

    friend bool operator==(const EvidenceSources &, const EvidenceSources &) = default;
};

/// Everything the library module needs to know; `app` maps settings onto it
/// (ARCHITECTURE §3, "Configuration"). The module reads no settings.
struct LibraryConfig {
    /// App-owned directory of the cover store (AppDataLocation/covers).
    /// Never a directory inside a library root (OB-14).
    QString coverDirectory;

    /// Bytes per fingerprint sample. Part of the persistent fingerprint
    /// format: changing it changes every identity, so keep the default
    /// outside of tests.
    qint64 fingerprintSampleBytes = 64 * 1024;

    /// Threads that analyse books in parallel (the scan thread included).
    int concurrency = 2;

    /// Files whose tags feed book-level evidence: the first n − 1 and the
    /// last in play order. Every file's duration and chapters are read.
    int richTagFiles = 5;

    /// Embedded pictures are read from this many files at the start of the
    /// book (cover candidates).
    int pictureFiles = 2;

    /// Partial matches (files added, removed or re-tagged): a stored book is
    /// the same book when the shared tracks are at least this fraction of
    /// the larger of the two track lists.
    double partialMatchThreshold = 0.5;

    /// Sidecar files larger than this are not parsed (bytes).
    qint64 maxSidecarBytes = 1024 * 1024;

    /// Cover images larger than this are ignored (bytes).
    qint64 maxCoverBytes = 32 * 1024 * 1024;

    /// Longest edge of cover thumbnails (pixels).
    int thumbnailMaxPx = 320;

    /// Cover files younger than this are never garbage collected, so a scan
    /// that just stored a cover and has not saved its book yet is safe (ms).
    qint64 coverGarbageGraceMs = 60 * 60 * 1000;

    /// Folders with one of these names are not entered (any depth, case
    /// ignored; `*` and `?` match as in a file name). Books already known
    /// below them are left as they are, not marked missing.
    QStringList excludedFolderNames;

    /// False: archives in the listener's folders are not opened. Books already
    /// known inside them stay, and Akroa's own downloads (which are archives)
    /// are always read.
    bool openArchives = true;

    EvidenceSources evidence;

    /// Limits for reading archives (memory budget, bomb protection ...).
    containers::Config archives;
};

} // namespace akroa::library
