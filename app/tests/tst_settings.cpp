// SPDX-License-Identifier: GPL-3.0-or-later
#include "ConfigMapping.h"
#include "SettingsStore.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using dogear::app::SettingsStore;

class SettingsTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    [[nodiscard]] QString iniPath() const { return m_dir.filePath(u"settings.ini"_s); }

    std::unique_ptr<SettingsStore> open()
    {
        auto store =
            SettingsStore::create(SettingsStore::bundledSchema(),
                                  std::make_unique<QSettings>(iniPath(), QSettings::IniFormat));
        return store ? std::move(store).value() : nullptr;
    }

private Q_SLOTS:
    void init() { QFile::remove(iniPath()); }

    void bundledSchemaLoads()
    {
        auto store = open();
        QVERIFY(store);
        QVERIFY(store->keys().contains(u"playback/skipForwardSeconds"_s));
        QVERIFY(!store->keys().contains(u"library/rescan"_s)); // actions store nothing
        QVERIFY(!store->schema().value(u"categories"_s).toList().isEmpty());
    }

    void malformedSchemaIsRefused()
    {
        auto store = SettingsStore::create(
            "{ not json", std::make_unique<QSettings>(iniPath(), QSettings::IniFormat));
        QVERIFY(!store);
        QCOMPARE(store.error().code, dogear::ErrorCode::Parse);
    }

    void everyDefaultPassesItsOwnValidation()
    {
        auto store = open();
        for (const QString &key : store->keys()) {
            const auto checked = store->validate(key, store->defaultValue(key));
            QVERIFY2(checked, qPrintable(key));
            QCOMPARE(checked.value(), store->defaultValue(key));
        }
    }

    void defaultsComeFromTheSchema()
    {
        auto store = open();
        QCOMPARE(store->value(u"playback/skipForwardSeconds"_s), QVariant(30));
        QCOMPARE(store->value(u"playback/autoRewind"_s), QVariant(u"smart"_s));
        QCOMPARE(store->value(u"sleep/shakeToExtend"_s), QVariant(true));
        QVERIFY(store->isDefault(u"playback/skipForwardSeconds"_s));
        QVERIFY(!store->value(u"no/suchKey"_s).isValid());
    }

    void refusesValuesTheSchemaDoesNotAllow_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<int>("code");
        const int invalid = int(dogear::ErrorCode::InvalidArgument);
        QTest::newRow("below min") << u"playback/skipForwardSeconds"_s << QVariant(1) << invalid;
        QTest::newRow("above max") << u"playback/skipForwardSeconds"_s << QVariant(999) << invalid;
        QTest::newRow("fraction for int")
            << u"playback/skipBackSeconds"_s << QVariant(10.5) << invalid;
        QTest::newRow("text for int")
            << u"playback/skipBackSeconds"_s << QVariant(u"ten"_s) << invalid;
        QTest::newRow("unknown choice") << u"appearance/theme"_s << QVariant(u"neon"_s) << invalid;
        QTest::newRow("number for bool")
            << u"sleep/shakeToExtend"_s << QVariant(u"maybe"_s) << invalid;
        QTest::newRow("real out of range")
            << u"playback/defaultSpeed"_s << QVariant(9.0) << invalid;
        QTest::newRow("action") << u"library/rescan"_s << QVariant(true) << invalid;
        QTest::newRow("unknown key")
            << u"no/suchKey"_s << QVariant(1) << int(dogear::ErrorCode::NotFound);
    }

    void refusesValuesTheSchemaDoesNotAllow()
    {
        QFETCH(QString, key);
        QFETCH(QVariant, value);
        QFETCH(int, code);
        auto store = open();
        QSignalSpy changed(store.get(), &SettingsStore::changed);
        const QVariant before = store->value(key);
        const auto result = store->setValue(key, value);
        QVERIFY(!result);
        QCOMPARE(int(result.error().code), code);
        QCOMPARE(store->value(key), before);
        QCOMPARE(changed.count(), 0);
    }

    void convertsAcceptableValuesToTheSchemaType_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<QVariant>("expected");
        QTest::newRow("int from text")
            << u"playback/skipForwardSeconds"_s << QVariant(u"45"_s) << QVariant(45);
        QTest::newRow("int from real")
            << u"playback/skipForwardSeconds"_s << QVariant(60.0) << QVariant(60);
        QTest::newRow("bool from text")
            << u"privacy/offlineMode"_s << QVariant(u"true"_s) << QVariant(true);
        QTest::newRow("numeric choice")
            << u"appearance/textScale"_s << QVariant(u"1.3"_s) << QVariant(1.3);
        QTest::newRow("text choice")
            << u"appearance/theme"_s << QVariant(u"dark"_s) << QVariant(u"dark"_s);
        QTest::newRow("real") << u"playback/defaultSpeed"_s << QVariant(1.25) << QVariant(1.25);
        QTest::newRow("duration") << u"playback/finishedThresholdSeconds"_s << QVariant(120)
                                  << QVariant(120);
    }

    void convertsAcceptableValuesToTheSchemaType()
    {
        QFETCH(QString, key);
        QFETCH(QVariant, value);
        QFETCH(QVariant, expected);
        auto store = open();
        QSignalSpy changed(store.get(), &SettingsStore::changed);
        QVERIFY(store->setValue(key, value));
        QCOMPARE(store->value(key), expected);
        QCOMPARE(store->value(key).typeId(), expected.typeId());
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(1), expected);
        QVERIFY(!store->isDefault(key));
    }

    void valuesSurviveARestartWithTheirTypes()
    {
        {
            auto store = open();
            QVERIFY(store->setValue(u"playback/skipBackSeconds"_s, 20));
            QVERIFY(store->setValue(u"sleep/bedtimeAuto"_s, true));
            QVERIFY(store->setValue(u"appearance/textScale"_s, 1.15));
            store->setUiState(u"showAdvanced"_s, true);
        }
        auto store = open();
        QCOMPARE(store->value(u"playback/skipBackSeconds"_s), QVariant(20));
        QCOMPARE(store->value(u"sleep/bedtimeAuto"_s), QVariant(true));
        QCOMPARE(store->value(u"appearance/textScale"_s), QVariant(1.15));
        QCOMPARE(store->uiState(u"showAdvanced"_s).toBool(), true);
    }

    void invalidStoredValueReadsAsTheDefault()
    {
        {
            QSettings raw(iniPath(), QSettings::IniFormat);
            raw.setValue(u"settings/playback/skipForwardSeconds"_s, u"lots"_s);
        }
        auto store = open();
        QCOMPARE(store->value(u"playback/skipForwardSeconds"_s), QVariant(30));
    }

    void settingTheDefaultValueFollowsTheDefault()
    {
        auto store = open();
        QVERIFY(store->setValue(u"playback/skipBackSeconds"_s, 20));
        QVERIFY(store->setValue(u"playback/skipBackSeconds"_s, 15));
        QVERIFY(store->isDefault(u"playback/skipBackSeconds"_s));
    }

    void resetRestoresTheDefaultAndNotifies()
    {
        auto store = open();
        QVERIFY(store->setValue(u"playback/skipBackSeconds"_s, 20));
        QSignalSpy changed(store.get(), &SettingsStore::changed);
        store->reset(u"playback/skipBackSeconds"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(1), QVariant(15));
        QVERIFY(store->isDefault(u"playback/skipBackSeconds"_s));
        store->reset(u"playback/skipBackSeconds"_s);
        QCOMPARE(changed.count(), 1);
    }

    void resetAllRestoresEveryDefault()
    {
        auto store = open();
        QVERIFY(store->setValue(u"playback/skipBackSeconds"_s, 20));
        QVERIFY(store->setValue(u"appearance/theme"_s, u"sepia"_s));
        store->setUiState(u"windowState"_s, QVariantMap{{u"width"_s, 800}});
        QSignalSpy changed(store.get(), &SettingsStore::changed);
        store->resetAll();
        QCOMPARE(changed.count(), 2);
        for (const QString &key : store->keys())
            QVERIFY2(store->isDefault(key), qPrintable(key));
        QVERIFY(store->uiState(u"windowState"_s).isValid()); // not a setting
    }

    void settingsMapOntoThePlaybackConfig()
    {
        auto store = open();
        auto config = dogear::app::playbackConfigFrom(*store);
        QCOMPARE(config.skipForwardMs, qint64(30'000));
        QCOMPARE(config.skipBackMs, qint64(15'000));
        QCOMPARE(config.rewindMode, dogear::playback::RewindMode::Smart);
        QVERIFY(config.perBookSpeed);

        QVERIFY(store->setValue(u"playback/skipForwardSeconds"_s, 45));
        QVERIFY(store->setValue(u"playback/autoRewind"_s, u"off"_s));
        QVERIFY(store->setValue(u"playback/speedScope"_s, u"global"_s));
        QVERIFY(store->setValue(u"playback/defaultSpeed"_s, 1.5));
        QVERIFY(store->setValue(u"sleep/fadeSeconds"_s, 10));
        QVERIFY(store->setValue(u"playback/finishedThresholdSeconds"_s, 120));
        QVERIFY(store->setValue(u"controls/onNavigationPrompt"_s, u"duck"_s));
        config = dogear::app::playbackConfigFrom(*store);
        QCOMPARE(config.skipForwardMs, qint64(45'000));
        QCOMPARE(config.rewindMode, dogear::playback::RewindMode::Off);
        QVERIFY(!config.perBookSpeed);
        QCOMPARE(config.defaultSpeed, 1.5);
        QCOMPARE(config.sleepFadeMs, qint64(10'000));
        QCOMPARE(config.finishedThresholdMs, qint64(120'000));
        QCOMPARE(config.duckPolicy, dogear::playback::DuckPolicy::LowerVolume);
        QVERIFY(dogear::app::affectsPlayback(u"sleep/fadeSeconds"_s));
        QVERIFY(!dogear::app::affectsPlayback(u"appearance/theme"_s));
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "tst_settings.moc"
