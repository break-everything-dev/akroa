// SPDX-License-Identifier: MIT
// The platform module's platform-independent parts: what the factories give
// on the desktop, the command mapping shared with MediaBridge.java, the
// policy that throttles state sent to the OS, and content:// URL handling.
// The Android code itself is exercised by CI's emulator smoke test.

#include "ContentUrls.h"
#include "MediaCommand.h"
#include "SessionStatePolicy.h"

#include <akroa/core/ports/FileAccess.h>
#include <akroa/core/ports/MediaSession.h>
#include <akroa/platform/DocumentExport.h>
#include <akroa/platform/FolderAccess.h>
#include <akroa/platform/FolderPicker.h>
#include <akroa/platform/NetworkMonitor.h>
#include <akroa/platform/Platform.h>
#include <akroa/platform/SystemPreferences.h>

#if AKROA_HAS_DBUS
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusVariant>
#endif
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace akroa;
using namespace akroa::platform;

#if AKROA_HAS_DBUS
/// The two parts of org.freedesktop.portal.Settings that are used.
class FakePortal : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Settings")

public:
    QMap<QString, QVariantMap> settings;

public Q_SLOTS:
    QMap<QString, QVariantMap> ReadAll(const QStringList &) const { return settings; }

Q_SIGNALS:
    void SettingChanged(const QString &space, const QString &key, const QDBusVariant &value);
};
#endif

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

    void desktopSettingsBecomePreferences()
    {
        using Values = SystemPreferences::Values;
        const QString appearance = u"org.freedesktop.appearance"_s;
        const QString gnome = u"org.gnome.desktop.interface"_s;
        const QString plasma = u"org.kde.kdeglobals.KDE"_s;
        const QString general = u"org.kde.kdeglobals.General"_s;
        const auto from = &SystemPreferences::fromPortal;

        QCOMPARE(from({}), Values());
        QCOMPARE(from({{appearance, {{u"contrast"_s, 0U}, {u"reduced-motion"_s, 0U}}},
                       {gnome, {{u"text-scaling-factor"_s, 1.0}, {u"enable-animations"_s, true}}},
                       {plasma, {{u"AnimationDurationFactor"_s, u"1"_s}}},
                       {general, {{u"font"_s, u"Noto Sans,10,-1,5,50,0,0,0,0,0"_s}}}}),
                 Values());

        QVERIFY(from({{appearance, {{u"contrast"_s, 1U}}}}).highContrast);
        QVERIFY(from({{appearance, {{u"reduced-motion"_s, 1U}}}}).reducedMotion);
        QVERIFY(from({{gnome, {{u"enable-animations"_s, false}}}}).reducedMotion);
        QVERIFY(from({{plasma, {{u"AnimationDurationFactor"_s, u"0"_s}}}}).reducedMotion);
        QVERIFY(!from({{plasma, {{u"AnimationDurationFactor"_s, u"0.5"_s}}}}).reducedMotion);

        QCOMPARE(from({{gnome, {{u"text-scaling-factor"_s, 1.25}}}}).textScale, 1.25);
        QCOMPARE(from({{general, {{u"font"_s, u"Noto Sans,13,-1,5,400,0"_s}}}}).textScale, 1.3);
        // Nonsense counts as no wish, extremes stay usable.
        QCOMPARE(from({{gnome, {{u"text-scaling-factor"_s, u"big"_s}}}}).textScale, 1.0);
        QCOMPARE(from({{general, {{u"font"_s, u"Noto Sans"_s}}}}).textScale, 1.0);
        QCOMPARE(from({{gnome, {{u"text-scaling-factor"_s, 5.0}}}}).textScale, 2.0);
    }

    void theDesktopPortalIsAskedAndFollowed()
    {
#if AKROA_HAS_DBUS
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected() || !bus.registerService(u"org.freedesktop.portal.Desktop"_s))
            QSKIP("Needs a session bus without a desktop: dbus-run-session -- ctest -R platform");
        FakePortal portal;
        portal.settings = {{ u"org.freedesktop.appearance"_s, { { u"contrast"_s, 1U } } }};
        qDBusRegisterMetaType<QMap<QString, QVariantMap>>();
        QVERIFY(bus.registerObject(u"/org/freedesktop/portal/desktop"_s, &portal,
                                   QDBusConnection::ExportAllSlots
                                       | QDBusConnection::ExportAllSignals));
        SystemPreferences preferences;
        QTRY_VERIFY(preferences.values().highContrast);
        QVERIFY(!preferences.values().reducedMotion);

        QSignalSpy changed(&preferences, &SystemPreferences::changed);
        portal.settings = {{ u"org.freedesktop.appearance"_s, { { u"reduced-motion"_s, 1U } } }};
        Q_EMIT portal.SettingChanged(u"org.freedesktop.appearance"_s, u"reduced-motion"_s,
                                     QDBusVariant(1U));
        QTRY_VERIFY(preferences.values().reducedMotion);
        QVERIFY(!preferences.values().highContrast);
        QCOMPARE(changed.count(), 1);
#else
        QSKIP("No desktop portal on this platform.");
#endif
    }

    void onlyTheAccessInUseIsKept()
    {
        const QString books =
            u"content://com.android.externalstorage.documents/tree/primary%3ABooks"_s;
        const QString card =
            u"content://com.android.externalstorage.documents/tree/1A2B%3AAudio%20books"_s;
        const QString file = u"content://com.example.docs/document/backup.sqlite"_s;
        const QList<FolderGrant> held{
            {books, true, false}, {card, true, true}, {file, true, false}};

        // The library reads one folder; an export writes into the other.
        QCOMPARE(surplusGrants(held, {fromAndroidUri(books)}, {fromAndroidUri(card)}),
                 (QList<FolderGrant>{{file, true, false}}));
        // The export is over: its folder goes completely…
        QCOMPARE(surplusGrants(held, {fromAndroidUri(books)}, {}),
                 (QList<FolderGrant>{{card, true, true}, {file, true, false}}));
        // …unless the library reads it too, then only writing goes.
        QCOMPARE(surplusGrants(held, {fromAndroidUri(books), fromAndroidUri(card)}, {}),
                 (QList<FolderGrant>{{card, false, true}, {file, true, false}}));
        // Without a library nothing is kept.
        QCOMPARE(surplusGrants(held, {}, {}).size(), 3);

        // How a URL is written does not matter: a trailing slash, or a round
        // trip through the database.
        const QUrl stored(QUrl(fromAndroidUri(card).toString()));
        QVERIFY(surplusGrants({{card, true, false}}, {stored}, {}).isEmpty());
        QVERIFY(surplusGrants({{books, true, false}}, {QUrl(books + u'/')}, {}).isEmpty());
        // A folder inside a library folder is a grant of its own.
        QCOMPARE(
            surplusGrants({{books + u"%2FNew"_s, true, false}}, {fromAndroidUri(books)}, {}).size(),
            1);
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

QTEST_MAIN(TestPlatform)
#include "tst_platform.moc"
