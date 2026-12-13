// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QString>
#include <QStringList>

class QIODevice;

namespace dogear::library {

/// The byte range of a file that holds audio, without leading and trailing
/// tags. [beginBytes, endBytes).
struct AudioRange {
    qint64 beginBytes = 0;
    qint64 endBytes = 0;
    /// Where the middle sample is aligned from: the end of the audio before
    /// trailing tags are removed (file size, or the end of MP4 `mdat`).
    qint64 spanEndBytes = 0;

    [[nodiscard]] qint64 lengthBytes() const { return endBytes - beginBytes; }
};

/// Sampled content fingerprints (ADR-007, OB-11). The format is persistent:
/// it is stored with every book and track.
///
/// **Track, format version 1** — `"t1-"` + the first 32 lower-case hex
/// digits of SHA-256 over:
///   1. `u32le(sampleBytes)`, `u64le(L)` where L is the audio range length;
///   2. if L ≤ 3·n: the whole audio range; otherwise three samples of n bytes
///      at `begin`, at `begin + alignDown((spanEnd − begin − n) / 2, 4096)`,
///      and at `end − n`.
///
/// The audio range skips ID3v2 (with footer) at the start, FLAC metadata
/// blocks, and ID3v1 / APEv2 at the end; for MP4 it is the payload of the
/// first top-level `mdat`. Other formats use the whole file. So re-tagging
/// MP3, FLAC and M4B files keeps the identity; re-tagging Ogg, Opus, WMA or
/// WAV changes it (the scanner then matches on partial track overlap).
///
/// **Book, version 1** — `"b1-"` + the first 32 hex digits of SHA-256 over
/// the track fingerprints **sorted** and joined with '\n'. Sorted, not in
/// play order: play order is decided later from tags and cue sheets and may
/// change on re-tagging; identity must not.
///
/// Reads go through the given device only (files and archive entries alike),
/// in increasing offset order where possible, so the same audio has the same
/// fingerprint loose, in a stored ZIP, a deflated ZIP, 7z or tar.
///
/// Thread-safe (no state besides the sample size).
class Fingerprinter
{
public:
    static constexpr int FormatVersion = 1;
    static constexpr qint64 DefaultSampleBytes = 64 * 1024;
    static constexpr qint64 MiddleAlignmentBytes = 4096;

    explicit Fingerprinter(qint64 sampleBytes = DefaultSampleBytes);

    /// Fingerprint of one track. @p device must be open for reading and
    /// random access; its position changes. @p sizeBytes < 0: device->size().
    /// Errors: Io (short read or failed seek), InvalidArgument (empty file).
    [[nodiscard]] Result<QString> track(QIODevice &device, qint64 sizeBytes = -1) const;

    /// Fingerprint of a book from its tracks' fingerprints (any order).
    [[nodiscard]] static QString book(const QStringList &trackFingerprints);

    /// The audio range of @p device (see above). Never fails: falls back to
    /// the whole file.
    [[nodiscard]] static AudioRange audioRange(QIODevice &device, qint64 sizeBytes);

    [[nodiscard]] qint64 sampleBytes() const { return m_sampleBytes; }

private:
    qint64 m_sampleBytes;
};

} // namespace dogear::library
