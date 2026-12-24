// SPDX-License-Identifier: MIT
#include "ConfigMapping.h"
#include "Licences.h"
#include "SettingsStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace Qt::StringLiterals;
using akroa::app::Licences;
using akroa::app::SettingsStore;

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

    /// Every setting of the schema file, whatever this Qt offers.
    static QList<QJsonObject> allSettings()
    {
        QFile file(QStringLiteral(AKROA_SOURCE_DIR "/app/settings/settings-schema.json"));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        QList<QJsonObject> result;
        const std::function<void(const QJsonArray &)> collect = [&](const QJsonArray &categories) {
            for (const QJsonValue &category : categories) {
                for (const QJsonValue &group : category[u"groups"_s].toArray()) {
                    for (const QJsonValue &setting : group[u"settings"_s].toArray())
                        result.append(setting.toObject());
                }
                collect(category[u"children"_s].toArray());
            }
        };
        collect(QJsonDocument::fromJson(file.readAll()).object().value(u"categories"_s).toArray());
        return result;
    }

    static QByteArray sourcesBelow(const QStringList &directories)
    {
        QByteArray text;
        for (const QString &directory : directories) {
            QDirIterator it(QStringLiteral(AKROA_SOURCE_DIR "/") + directory,
                            {u"*.cpp"_s, u"*.h"_s, u"*.qml"_s, u"*.java"_s}, QDir::Files,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QFile file(it.next());
                if (!file.fileName().contains(u"/tests/"_s) && file.open(QIODevice::ReadOnly))
                    text += file.readAll();
            }
        }
        return text;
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
        QCOMPARE(store.error().code, akroa::ErrorCode::Parse);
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
        QCOMPARE(store->value(u"sleep/playButtonExtends"_s), QVariant(true));
        QVERIFY(store->isDefault(u"playback/skipForwardSeconds"_s));
        QVERIFY(!store->value(u"no/suchKey"_s).isValid());
    }

    void refusesValuesTheSchemaDoesNotAllow_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<int>("code");
        const int invalid = int(akroa::ErrorCode::InvalidArgument);
        QTest::newRow("below min") << u"playback/skipForwardSeconds"_s << QVariant(1) << invalid;
        QTest::newRow("above max") << u"playback/skipForwardSeconds"_s << QVariant(999) << invalid;
        QTest::newRow("fraction for int")
            << u"playback/skipBackSeconds"_s << QVariant(10.5) << invalid;
        QTest::newRow("text for int")
            << u"playback/skipBackSeconds"_s << QVariant(u"ten"_s) << invalid;
        QTest::newRow("unknown choice") << u"appearance/theme"_s << QVariant(u"neon"_s) << invalid;
        QTest::newRow("number for bool")
            << u"sleep/playButtonExtends"_s << QVariant(u"maybe"_s) << invalid;
        QTest::newRow("real out of range")
            << u"playback/defaultSpeed"_s << QVariant(9.0) << invalid;
        QTest::newRow("no time of day")
            << u"sleep/bedtimeStart"_s << QVariant(u"25:00"_s) << invalid;
        QTest::newRow("time with more text")
            << u"sleep/bedtimeStart"_s << QVariant(u"9:00x"_s) << invalid;
        QTest::newRow("action") << u"library/rescan"_s << QVariant(true) << invalid;
        QTest::newRow("unknown key")
            << u"no/suchKey"_s << QVariant(1) << int(akroa::ErrorCode::NotFound);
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

    // ---- the schema itself ---------------------------------------------------

    void everySettingIsUsed()
    {
        // A switch nobody reads is worse than no switch.
        const QByteArray sources = sourcesBelow({u"app"_s, u"modules"_s, u"ui/Akroa"_s});
        const QByteArray runners = sourcesBelow({u"app/backend"_s, u"ui/Akroa"_s});
        QVERIFY(!sources.isEmpty() && !runners.isEmpty());
        const QList<QJsonObject> settings = allSettings();
        QVERIFY(settings.size() > 40);
        for (const QJsonObject &setting : settings) {
            const QString key = setting.value(u"key"_s).toString();
            if (setting.value(u"type"_s) == "action"_L1) {
                const QString id = setting.value(u"action"_s).toString();
                QVERIFY2(runners.contains(QByteArray('"' + id.toUtf8() + '"')),
                         qPrintable(u"nothing runs the action "_s + id));
            } else {
                QVERIFY2(sources.contains(QByteArray('"' + key.toUtf8() + '"')),
                         qPrintable(u"no code reads "_s + key));
            }
        }
    }

    void everySettingExplainsItself()
    {
        // Titles that say it all, or choices that do.
        const QStringList selfExplaining = {
            u"playback/speedScope"_s,  u"playback/scrubberScope"_s, u"library/view"_s,
            u"library/sort"_s,         u"appearance/theme"_s,       u"appearance/darkStyle"_s,
            u"appearance/textScale"_s, u"controls/shortcuts"_s,     u"about/shortcuts"_s};
        for (const QJsonObject &setting : allSettings()) {
            const QString type = setting.value(u"type"_s).toString();
            const QString key = setting.value(u"key"_s).toString();
            if (type != "bool"_L1 && type != "choice"_L1 && type != "string"_L1
                && type != "action"_L1)
                continue;
            QVERIFY2(!setting.value(u"description"_s).toString().isEmpty()
                         || selfExplaining.contains(key),
                     qPrintable(key + u" has no description"_s));
        }
    }

    // ---- licences ------------------------------------------------------------

    void theNoticesMatchTheBuild()
    {
        const auto fileText = [](const QString &path) {
            QFile file(QStringLiteral(AKROA_SOURCE_DIR "/") + path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        const QString notice = fileText(u"NOTICE"_s);
        QSet<QString> used = {u"MPL-2.0.txt"_s}; // named in qt-third-party.txt
        QSet<QString> everywhere;
        for (const QString &platform : {u"linux"_s, u"windows"_s, u"android"_s}) {
            const QVariantList components = Licences::components(platform);
            QVERIFY(components.size() > 10);
            for (const QVariant &entry : components) {
                const QVariantMap component = entry.toMap();
                const QString name = component.value(u"name"_s).toString();
                everywhere.insert(name);
                QVERIFY2(notice.contains(name), qPrintable(name + u" is not in NOTICE"_s));
                QVERIFY(!component.value(u"licence"_s).toString().isEmpty());
                QVERIFY(component.value(u"url"_s).toString().startsWith("https://"_L1));
                const QVariantList texts = component.value(u"texts"_s).toList();
                for (const QVariant &text : texts) {
                    const QString file = text.toMap().value(u"file"_s).toString();
                    QVERIFY2(!Licences::text(file).isEmpty(), qPrintable(file));
                    QVERIFY(!text.toMap().value(u"title"_s).toString().isEmpty());
                    used.insert(file);
                }
            }
        }
        QCOMPARE(everywhere.size(), Licences::components(u"linux"_s).size() + 3);
        const QStringList shipped = QDir(QStringLiteral(AKROA_SOURCE_DIR "/packaging/licences"))
                                        .entryList({u"*.txt"_s}, QDir::Files);
        for (const QString &file : shipped)
            QVERIFY2(used.contains(file) && !Licences::text(file).isEmpty(), qPrintable(file));

        // The versions named are the ones that are built.
        const QString pins = fileText(u"cmake/AkroaDependencies.cmake"_s);
        const QString workflow = fileText(u".github/workflows/ci.yml"_s);
        const auto version = [](const QString &text, const QString &pattern) {
            return QRegularExpression(pattern).match(text).captured(1);
        };
        const QString qt = version(workflow, u"QT_VERSION: '([0-9.]+)'"_s);
        QVERIFY(!qt.isEmpty());
        QVERIFY(notice.contains(u"Qt "_s + qt + u" ("_s));
        QCOMPARE(Licences::text(u"qt-third-party.txt"_s).constFirst(),
                 QString(u"Third-party code inside Qt "_s + qt));
        QVERIFY(notice.contains(u"TagLib "_s + version(pins, u"/taglib-([0-9.]+)\\.tar"_s)));
        QVERIFY(
            notice.contains(u"libarchive "_s + version(pins, u"/libarchive-([0-9.]+)\\.tar"_s)));
        QVERIFY(notice.contains(u"XZ Utils "_s + version(pins, u"/xz-([0-9.]+)\\.tar"_s)));
    }

    void licenceTextsFitNarrowScreens()
    {
        QVERIFY(Licences::text(u"nothing.txt"_s).isEmpty());
        QVERIFY(Licences::text(u"../app/settings-schema.json"_s).isEmpty());
        // Lines broken by the margin are joined; lists and short lines are not.
        QCOMPARE(
            Licences::joinLines(u"Redistributions of source code must retain the above copyright\n"
                                "   notice, this list of conditions."_s),
            u"Redistributions of source code must retain the above copyright notice, "
            "this list of conditions."_s);
        QCOMPARE(Licences::joinLines(u"Copyright (c) 2001 Somebody With A Rather Long Name Here\n"
                                     "Copyright (c) 2002 Somebody Else"_s)
                     .count(u'\n'),
                 1);
        QCOMPARE(Licences::joinLines(u"==============\nzlib\n=============="_s), u"zlib"_s);
        const QStringList mit = Licences::text(u"LICENSE"_s);
        QCOMPARE(mit.constFirst(), u"MIT License"_s);
        QCOMPARE(mit.size(), 5);
    }

    void bedtimeCrossesMidnight()
    {
        auto store = open();
        const auto at = [&store](int hour, int minute) {
            return akroa::app::isBedtime(*store, QTime(hour, minute));
        };
        QVERIFY(!at(23, 0)); // off by default
        QVERIFY(store->setValue(u"sleep/bedtimeAuto"_s, true));
        QVERIFY(at(22, 0) && at(23, 59) && at(0, 0) && at(5, 59));
        QVERIFY(!at(6, 0) && !at(12, 0) && !at(21, 59));
        QVERIFY(store->setValue(u"sleep/bedtimeStart"_s, u"0:30"_s));
        QVERIFY(at(0, 30) && at(5, 0));
        QVERIFY(!at(0, 29) && !at(23, 0));
    }

    void excludedFoldersAreAList()
    {
        auto store = open();
        QVERIFY(akroa::app::excludedFolderNames(*store).isEmpty());
        QVERIFY(store->setValue(u"library/excludedPatterns"_s, u" Music, ,Pod*casts ,"_s));
        QCOMPARE(akroa::app::excludedFolderNames(*store),
                 (QStringList{u"Music"_s, u"Pod*casts"_s}));
    }

    void settingsMapOntoThePlaybackConfig()
    {
        auto store = open();
        auto config = akroa::app::playbackConfigFrom(*store);
        QCOMPARE(config.skipForwardMs, qint64(30'000));
        QCOMPARE(config.skipBackMs, qint64(15'000));
        QCOMPARE(config.rewindMode, akroa::playback::RewindMode::Smart);
        QVERIFY(config.perBookSpeed);

        QVERIFY(store->setValue(u"playback/skipForwardSeconds"_s, 45));
        QVERIFY(store->setValue(u"playback/autoRewind"_s, u"off"_s));
        QVERIFY(store->setValue(u"playback/speedScope"_s, u"global"_s));
        QVERIFY(store->setValue(u"playback/defaultSpeed"_s, 1.5));
        QVERIFY(store->setValue(u"sleep/fadeSeconds"_s, 10));
        QVERIFY(store->setValue(u"playback/finishedThresholdSeconds"_s, 120));
        QVERIFY(store->setValue(u"controls/onNavigationPrompt"_s, u"duck"_s));
        config = akroa::app::playbackConfigFrom(*store);
        QCOMPARE(config.skipForwardMs, qint64(45'000));
        QCOMPARE(config.rewindMode, akroa::playback::RewindMode::Off);
        QVERIFY(!config.perBookSpeed);
        QCOMPARE(config.defaultSpeed, 1.5);
        QCOMPARE(config.sleepFadeMs, qint64(10'000));
        QCOMPARE(config.finishedThresholdMs, qint64(120'000));
        QCOMPARE(config.duckPolicy, akroa::playback::DuckPolicy::LowerVolume);
        QVERIFY(akroa::app::affectsPlayback(u"sleep/fadeSeconds"_s));
        QVERIFY(!akroa::app::affectsPlayback(u"appearance/theme"_s));
    }
};

QTEST_GUILESS_MAIN(SettingsTest)
#include "tst_settings.moc"
