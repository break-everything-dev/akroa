// SPDX-License-Identifier: MIT
#include "ConfigMapping.h"

#include "SettingsStore.h"

#include <QLocale>

#include <limits>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr qint64 MsPerSecond = 1000;
constexpr qint64 Never = std::numeric_limits<qint64>::max() / 4;

qint64 secondsMs(const SettingsStore &s, const QString &key)
{
    return s.value(key).toLongLong() * MsPerSecond;
}

} // namespace

playback::PlaybackConfig playbackConfigFrom(const SettingsStore &s)
{
    playback::PlaybackConfig c;
    c.skipForwardMs = secondsMs(s, u"playback/skipForwardSeconds"_s);
    c.skipBackMs = secondsMs(s, u"playback/skipBackSeconds"_s);
    // A finished book opens where it was (QA-3); PlayerBackend starts the
    // re-listen from 0:00 only when the listener presses play.
    c.finishedBookReopensAtStart = false;
    if (!s.value(u"playback/previousChapterRestarts"_s).toBool())
        c.previousChapterRestartThresholdMs = Never;

    c.defaultSpeed = s.value(u"playback/defaultSpeed"_s).toDouble();
    c.perBookSpeed = s.value(u"playback/speedScope"_s).toString() == "book"_L1;

    const QString rewind = s.value(u"playback/autoRewind"_s).toString();
    c.rewindMode = rewind == "off"_L1 ? playback::RewindMode::Off
        : rewind == "fixed"_L1        ? playback::RewindMode::Fixed
                                      : playback::RewindMode::Smart;
    c.fixedRewindMs = secondsMs(s, u"playback/fixedRewindSeconds"_s);
    c.minInterruptionRewindMs = secondsMs(s, u"playback/rewindAfterInterruptionSeconds"_s);
    c.finishedThresholdMs = secondsMs(s, u"playback/finishedThresholdSeconds"_s);

    c.sleepFadeMs = secondsMs(s, u"sleep/fadeSeconds"_s);
    if (!s.value(u"sleep/playButtonExtends"_s).toBool())
        c.sleepRestartWindowMs = 0;

    c.resumeAfterInterruption = s.value(u"controls/resumeAfterCalls"_s).toBool();
    c.duckPolicy = s.value(u"controls/onNavigationPrompt"_s).toString() == "duck"_L1
        ? playback::DuckPolicy::LowerVolume
        : playback::DuckPolicy::Pause;

    if (s.value(u"accessibility/keepUndoUntilDismissed"_s).toBool()) {
        c.undoOfferWallMs = Never;
        c.undoOfferPlayedMs = Never;
    }
    return c;
}

qint64 downloadBudgetBytes(const SettingsStore &s)
{
    constexpr qint64 BytesPerGigabyte = 1'000'000'000;
    return s.value(u"downloads/storageBudgetGb"_s).toLongLong() * BytesPerGigabyte;
}

int downloadConcurrency(const SettingsStore &s)
{
    return s.value(u"downloads/simultaneous"_s).toInt();
}

bool downloadsAllowedNow(const SettingsStore &s, bool onMeteredNetwork)
{
    if (s.value(u"privacy/offlineMode"_s).toBool())
        return false;
    // ADR-018: "Wi-Fi only" holds downloads while the network is metered.
    return !(onMeteredNetwork && s.value(u"downloads/wifiOnly"_s).toBool());
}

catalog::LinkResolverConfig linkResolverConfigFrom(const SettingsStore &s)
{
    catalog::LinkResolverConfig c;
    c.thirdPartyLookupsAllowed =
        s.value(u"privacy/authorLinks"_s).toBool() && !s.value(u"privacy/offlineMode"_s).toBool();
    const QString language = QLocale().name().section(u'_', 0, 0);
    c.languages = language.isEmpty() || language == "en"_L1 ? QStringList{u"en"_s}
                                                            : QStringList{language, u"en"_s};
    return c;
}

recommend::AutoDownloadSettings autoDownloadSettingsFrom(const SettingsStore &s)
{
    recommend::AutoDownloadSettings a;
    a.recommended = s.value(u"downloads/autoSuggestions"_s).toBool();
    a.recommendedCount = s.value(u"downloads/autoSuggestionCount"_s).toInt();
    a.unmeteredOnly = s.value(u"downloads/wifiOnly"_s).toBool();
    a.budgetBytes = s.value(u"downloads/autoBudgetGb"_s).toLongLong() * recommend::BytesPerGigabyte;
    return a;
}

recommend::SeriesNavigatorConfig seriesNavigatorConfigFrom(const SettingsStore &s)
{
    recommend::SeriesNavigatorConfig c;
    c.offerNextBook = s.value(u"series/offerNext"_s).toBool();
    c.autoplayNextBook = s.value(u"series/autoplayNext"_s).toBool();
    c.autoplayStopAfterBooks = s.value(u"series/autoplayStopAfter"_s).toInt();
    c.includeNovellas = s.value(u"series/includeNovellas"_s).toBool();
    return c;
}

QStringList excludedFolderNames(const SettingsStore &s)
{
    QStringList names;
    for (const QString &name :
         s.value(u"library/excludedPatterns"_s).toString().split(u',', Qt::SkipEmptyParts)) {
        if (!name.trimmed().isEmpty())
            names.append(name.trimmed());
    }
    return names;
}

bool affectsScanning(const QString &key)
{
    return key == "library/excludedPatterns"_L1 || key == "library/lookInsideArchives"_L1;
}

bool isBedtime(const SettingsStore &s, const QTime &now)
{
    if (!s.value(u"sleep/bedtimeAuto"_s).toBool())
        return false;
    const QTime from = QTime::fromString(s.value(u"sleep/bedtimeStart"_s).toString(), u"H:mm"_s);
    const QTime to = QTime::fromString(s.value(u"sleep/bedtimeEnd"_s).toString(), u"H:mm"_s);
    if (from <= to)
        return now >= from && now < to;
    return now >= from || now < to; // across midnight
}

bool affectsCatalog(const QString &key)
{
    return key.startsWith("downloads/"_L1) || key.startsWith("privacy/"_L1);
}

bool affectsPlayback(const QString &key)
{
    return key.startsWith("playback/"_L1) || key.startsWith("sleep/"_L1)
        || key.startsWith("controls/"_L1) || key == "accessibility/keepUndoUntilDismissed"_L1;
}

} // namespace akroa::app
