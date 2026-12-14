// SPDX-License-Identifier: MIT
// The platform module's platform-independent parts: what the factories give
// on the desktop, the command mapping shared with MediaBridge.java, the
// policy that throttles state sent to the OS, and content:// URL handling.
// The Android code itself is exercised by CI's emulator smoke test.

#include "ContentUrls.h"
#include "MediaCommand.h"
#include "SessionStatePolicy.h"

#include <dogear/core/ports/FileAccess.h>
#include <dogear/core/ports/MediaSession.h>
#include <dogear/platform/DocumentExport.h>
#include <dogear/platform/FolderPicker.h>
#include <dogear/platform/NetworkMonitor.h>
#include <dogear/platform/Platform.h>

#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace dogear;
using namespace dogear::platform;

class TestPlatform : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void desktopFactoriesKeepTodaysBehaviour()
    {
        const std::unique_ptr<MediaSession> session = createMediaSession();
        QVERIFY(qobject_cast<NullMediaSession *>(session.get()));
        QVERIFY(!hasSystemMediaControls());
        QVERIFY(!createDocumentFileAccess());
        QVERIFY(!createFolderPicker());
        const std::unique_ptr<NetworkMonitor> network = createNetworkMonitor();
        QVERIFY(network);
        QVERIFY(!network->isMetered());
        QVERIFY(!DocumentExport::canExportTo(QUrl(u"content://x/tree/y"_s)));
        QCOMPARE(DocumentExport::create(QUrl(u"file:///tmp"_s), u"a.zip"_s, u"application/zip"_s)
                     .error()
                     .code,
                 ErrorCode::Unsupported);
    }

    void everyCommandEmitsItsSignal()
    {
        using Signal = void (MediaSession::*)();
        const QList<std::pair<MediaCommand, Signal>> cases = {
            {MediaCommand::Play, &MediaSession::playRequested},
            {MediaCommand::Pause, &MediaSession::pauseRequested},
            {MediaCommand::TogglePlayPause, &MediaSession::togglePlayPauseRequested},
            {MediaCommand::Stop, &MediaSession::stopRequested},
            {MediaCommand::Next, &MediaSession::nextRequested},
            {MediaCommand::Previous, &MediaSession::previousRequested},
            {MediaCommand::SkipForward, &MediaSession::skipForwardRequested},
            {MediaCommand::SkipBackward, &MediaSession::skipBackwardRequested},
            {MediaCommand::BecomingNoisy, &MediaSession::becomingNoisy},
        };
        for (const auto &[command, signal] : cases) {
            NullMediaSession session;
            QSignalSpy spy(&session, signal);
            QVERIFY(dispatchMediaCommand(session, int(command), 0, 0.0));
            QCOMPARE(spy.count(), 1);
        }
    }

    void commandsCarryTheirArguments()
    {
        NullMediaSession session;
        QSignalSpy seek(&session, &MediaSession::seekRequested);
        QSignalSpy speed(&session, &MediaSession::speedRequested);
        QSignalSpy began(&session, &MediaSession::interruptionBegan);
        QSignalSpy ended(&session, &MediaSession::interruptionEnded);
        QVERIFY(dispatchMediaCommand(session, int(MediaCommand::SeekTo), 123'456, 0.0));
        QVERIFY(dispatchMediaCommand(session, int(MediaCommand::SetSpeed), 0, 1.25));
        QVERIFY(dispatchMediaCommand(session, int(MediaCommand::InterruptionBegan), 1, 0.0));
        QVERIFY(dispatchMediaCommand(session, int(MediaCommand::InterruptionEnded), 0, 0.0));
        QCOMPARE(seek.value(0).value(0).toLongLong(), 123'456);
        QCOMPARE(speed.value(0).value(0).toDouble(), 1.25);
        QCOMPARE(began.value(0).value(0).toBool(), true);
        QCOMPARE(ended.value(0).value(0).toBool(), false);
    }

    void unknownCommandsAreIgnored()
    {
        NullMediaSession session;
        QSignalSpy toggle(&session, &MediaSession::togglePlayPauseRequested);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"Unknown media command"_s));
        QVERIFY(!dispatchMediaCommand(session, 99, 0, 0.0));
        QCOMPARE(toggle.count(), 0);
    }

    void stateIsPublishedOnChangesNotOnEveryTick()
    {
        SessionStatePolicy policy;
        PlaybackSnapshot s;
        s.playing = true;
        s.positionMs = 1'000;
        QVERIFY(policy.shouldPublish(s, 0)); // first state
        s.positionMs = 1'250;
        QVERIFY(!policy.shouldPublish(s, 250)); // a tick, as predicted
        s.positionMs = 31'250;
        QVERIFY(policy.shouldPublish(s, 500)); // a skip forward
        s.positionMs = 31'500;
        s.speed = 1.5;
        QVERIFY(policy.shouldPublish(s, 750)); // speed change
        s.playing = false;
        QVERIFY(policy.shouldPublish(s, 1'000));   // pause
        QVERIFY(!policy.shouldPublish(s, 60'000)); // nothing new while paused
        s.positionMs = 16'500;
        QVERIFY(policy.shouldPublish(s, 61'000)); // skip back while paused
    }

    void playingStateIsRefreshedPeriodically()
    {
        SessionStatePolicy policy;
        PlaybackSnapshot s;
        s.playing = true;
        QVERIFY(policy.shouldPublish(s, 0));
        s.positionMs = SessionStatePolicy::RefreshIntervalMs - 1;
        QVERIFY(!policy.shouldPublish(s, SessionStatePolicy::RefreshIntervalMs - 1));
        s.positionMs = SessionStatePolicy::RefreshIntervalMs;
        QVERIFY(policy.shouldPublish(s, SessionStatePolicy::RefreshIntervalMs));
        policy.reset();
        QVERIFY(policy.shouldPublish(s, SessionStatePolicy::RefreshIntervalMs + 1));
    }

    void contentUrisKeepTheirEncodedDocumentIds()
    {
        const QString uri = u"content://com.android.externalstorage.documents/tree/"
                            "primary%3AAudiobooks/document/primary%3AAudiobooks%2FBook%20One"
                            "%2F01%20Prologue.mp3"_s;
        const QUrl url = fromAndroidUri(uri);
        QVERIFY(url.isValid());
        QVERIFY(isContentUrl(url));
        QVERIFY(!isContentUrl(QUrl::fromLocalFile(u"/tmp/a.mp3"_s)));
        QCOMPARE(toAndroidUri(url), uri);
        // A stored URL (the database keeps QUrl::toString()) survives too.
        QCOMPARE(toAndroidUri(QUrl(url.toString())), uri);
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "tst_platform.moc"
