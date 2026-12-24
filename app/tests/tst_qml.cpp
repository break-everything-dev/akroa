// SPDX-License-Identifier: MIT
//
// Loads Akroa.Ui's Main.qml on the real Akroa.Backend with a scanned
// library and visits every route at two window sizes. Any QML warning fails:
// this is what catches type or name differences between the mock the UI was
// built against and the C++ backend.

#include "AppBackend.h"
#include "AppContext.h"
#include "BookListModel.h"
#include "DownloadsBackend.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"
#include "SettingsStore.h"

#include <akroa/catalog/DownloadManager.h>
#include <akroa/catalog/FakeHttpClient.h>
#include <akroa/platform/SystemPreferences.h>

#include <QDir>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(Akroa_UiPlugin)
Q_IMPORT_QML_PLUGIN(Akroa_BackendPlugin)

using namespace Qt::StringLiterals;
using akroa::app::AppContext;

namespace {

QStringList g_warnings;
QtMessageHandler g_previousHandler = nullptr;

void recordingHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QLatin1StringView category(context.category ? context.category : "");
    const bool ours = !category.startsWith("qt.multimedia"_L1) && !category.startsWith("akroa."_L1);
    if ((type == QtWarningMsg || type == QtCriticalMsg) && ours)
        g_warnings.append(message);
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

constexpr int SettleMs = 250;

/// A system whose accessibility settings the test changes.
class TestPreferences : public akroa::platform::SystemPreferences
{
public:
    using SystemPreferences::publish;
};

/// By objectName through the visual tree: views do not own their delegates.
QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name)
        return root;
    for (QQuickItem *child : root->childItems()) {
        if (QQuickItem *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

} // namespace

class QmlTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppContext> m_context;
    akroa::catalog::FakeHttpClient *m_http = nullptr;
    TestPreferences *m_preferences = nullptr;
    int m_bookId = 0;

private Q_SLOTS:
    void initTestCase()
    {
        const QString book = u"Jane Austen - Pride and Prejudice"_s;
        const QString from = QStringLiteral(AKROA_FIXTURES_DIR "/media/folder-book/") + book;
        const QString to = QDir(m_dir.filePath(u"media"_s)).filePath(book);
        QVERIFY(QDir().mkpath(to));
        for (const QString &name : QDir(from).entryList(QDir::Files))
            QVERIFY(QFile::copy(QDir(from).filePath(name), QDir(to).filePath(name)));

        AppContext::Options options;
        options.dataDirectory = m_dir.filePath(u"data"_s);
        options.settings =
            std::make_unique<QSettings>(m_dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        auto http = std::make_unique<akroa::catalog::FakeHttpClient>(); // never the network
        m_http = http.get();
        options.http = std::move(http);
        auto preferences = std::make_unique<TestPreferences>();
        m_preferences = preferences.get();
        options.systemPreferences = std::move(preferences);
        auto created = AppContext::create(std::move(options));
        QVERIFY(created);
        m_context = std::move(created).value();
        QSignalSpy finished(&m_context->scanner(), &akroa::app::LibraryScanner::finished);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(m_dir.filePath(u"media"_s)));
        QVERIFY(finished.wait(60'000));
        akroa::app::BookListModel books;
        books.rebuildNow();
        QCOMPARE(books.count(), 1);
        m_bookId = books.get(0).value(u"bookId"_s).toInt();
        g_previousHandler = qInstallMessageHandler(recordingHandler);
    }

    void cleanupTestCase()
    {
        qInstallMessageHandler(g_previousHandler);
        m_context.reset();
    }

    void localScreensMakeNoCatalogueRequests()
    {
        // ADR-018: the network is used only for what the listener asked for.
        QCOMPARE(m_http->requests().size(), 0); // start-up and scan
        QQmlApplicationEngine engine;
        engine.addImportPath(u"qrc:/qt/qml"_s);
        engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().constFirst();
        for (const QString &route :
             {u"home"_s, u"network"_s, u"licences"_s, u"licences:qt-third-party.txt"_s,
              u"library"_s, u"book:%1"_s.arg(m_bookId), u"player"_s, u"settings"_s}) {
            QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, route));
            QTest::qWait(SettleMs);
        }
        QCOMPARE(m_http->requests().size(), 0);
    }

    void matchTheDeviceFollowsTheSystem()
    {
        QQmlApplicationEngine engine;
        engine.addImportPath(u"qrc:/qt/qml"_s);
        engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
        QVERIFY(!engine.rootObjects().isEmpty());
        QQmlComponent component(&engine);
        component.setData("import QtQuick\nimport Akroa.Ui\n"
                          "QtObject { property bool contrast: Theme.highContrast; "
                          "property bool still: Theme.reducedMotion; "
                          "property real scale: Theme.textScale }",
                          QUrl());
        const std::unique_ptr<QObject> theme(component.create());
        QVERIFY2(theme, qPrintable(component.errorString()));
        QCOMPARE(theme->property("contrast").toBool(), false);
        QCOMPARE(theme->property("still").toBool(), false);
        QCOMPARE(theme->property("scale").toDouble(), 1.0);

        // Changed while the app runs, no restart.
        m_preferences->publish({true, true, 1.3});
        QCOMPARE(theme->property("contrast").toBool(), true);
        QCOMPARE(theme->property("still").toBool(), true);
        QCOMPARE(theme->property("scale").toDouble(), 1.3);

        // The listener's own choice goes first.
        QVERIFY(m_context->settings().setValue(u"appearance/theme"_s, u"dark"_s));
        QVERIFY(m_context->settings().setValue(u"accessibility/reduceMotion"_s, u"off"_s));
        QVERIFY(m_context->settings().setValue(u"appearance/textScale"_s, 1));
        QCOMPARE(theme->property("contrast").toBool(), false);
        QCOMPARE(theme->property("still").toBool(), false);
        QCOMPARE(theme->property("scale").toDouble(), 1.0);
        m_context->settings().resetAll();
        m_preferences->publish({});
        QCOMPARE(theme->property("contrast").toBool(), false);
    }

    void theDownloadsPageActsOnRealDownloads()
    {
        // The queue's ids are text; the page once took them for numbers, which
        // only shows with a real download on it.
        namespace catalog = akroa::catalog;
        catalog::DownloadRequest request;
        request.provider = u"librivox"_s;
        request.bookId = u"1005"_s;
        request.book.provider = request.provider;
        request.book.id = request.bookId;
        request.book.title = u"Pride and Prejudice"_s;
        request.artefact.url = QUrl(QStringLiteral("https:") + u"//archive.org/compress/a/a.zip"_s);
        request.artefact.fileName = u"a.zip"_s;
        const auto queued = m_context->downloadManager().enqueue(request);
        QVERIFY(queued);
        g_warnings.clear();
        {
            QQmlApplicationEngine engine;
            engine.addImportPath(u"qrc:/qt/qml"_s);
            engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            QVERIFY(window);
            QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, u"downloads"_s));
            QTRY_VERIFY(findItem(window->contentItem(), u"downloadRow"_s));
            auto *row = findItem(window->contentItem(), u"downloadRow"_s);
            QCOMPARE(row->property("downloadId").toString(), queued.value());
            QTest::qWait(SettleMs);

            // Export goes through the page; here it is refused, in words.
            auto *page = findItem(window->contentItem(), u"downloadsPage"_s);
            QVERIFY(page && page->setProperty("exportingId", queued.value()));
            const int notices = m_context->appBackend()->notices()->count();
            Q_EMIT m_context->appBackend()->folderPicked(u"export"_s,
                                                         QUrl::fromLocalFile(m_dir.path()));
            QCOMPARE(m_context->appBackend()->notices()->count(), notices + 1);
        }
        QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(u"\n"_s)));
        m_context->downloadsBackend()->remove(queued.value());
        QCOMPARE(m_context->downloadsBackend()->items()->count(), 0);
    }

    void systemColoursFollowALivePaletteChange()
    {
        // The desktop colour scheme can change while the app runs (System
        // Settings on KDE). On Qt 6.12, QML's SystemPalette did not notify
        // its bindings; the theme now reads App.desktopPalette instead.
        const QPalette original = QGuiApplication::palette();
        QVERIFY(m_context->settings().setValue(u"appearance/theme"_s, u"systemColors"_s));
        {
            QQmlApplicationEngine engine;
            engine.addImportPath(u"qrc:/qt/qml"_s);
            engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
            QVERIFY(!engine.rootObjects().isEmpty());
            QQmlComponent probeComponent(&engine);
            probeComponent.setData("import QtQuick\nimport Akroa.Ui\n"
                                   "QtObject { property color bg: Theme.bg; "
                                   "property color text: Theme.text }",
                                   QUrl());
            const std::unique_ptr<QObject> probe(probeComponent.create());
            QVERIFY2(probe, qPrintable(probeComponent.errorString()));

            const auto applyScheme = [&](const char *window, const char *windowText) {
                QPalette palette = original;
                palette.setColor(QPalette::Window, QColor::fromString(QLatin1StringView(window)));
                palette.setColor(QPalette::WindowText,
                                 QColor::fromString(QLatin1StringView(windowText)));
                QGuiApplication::setPalette(palette);
            };
            applyScheme("#1d2b3a", "#e8eef4");
            QTRY_COMPARE(probe->property("bg").value<QColor>(), QColor(u"#1d2b3a"_s));
            QCOMPARE(probe->property("text").value<QColor>(), QColor(u"#e8eef4"_s));
            applyScheme("#f4efe6", "#2a2620");
            QTRY_COMPARE(probe->property("bg").value<QColor>(), QColor(u"#f4efe6"_s));
            QCOMPARE(probe->property("text").value<QColor>(), QColor(u"#2a2620"_s));
        }
        QGuiApplication::setPalette(original);
        m_context->settings().reset(u"appearance/theme"_s);
    }

    void mainLoadsAndEveryRouteOpensWithoutWarnings()
    {
        g_warnings.clear();
        {
            QQmlApplicationEngine engine;
            engine.addImportPath(u"qrc:/qt/qml"_s);
            engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            QVERIFY(window);
            const QStringList routes = {
                u"home"_s,        u"library"_s,        u"book:%1"_s.arg(m_bookId),
                u"player"_s,      u"sheet:chapters"_s, u"sheet:sleep"_s,
                u"sheet:speed"_s, u"settings"_s,       u"settings:playback"_s,
                u"discover"_s,    u"downloads"_s,      u"person"_s,
                u"series"_s};
            for (const QSize size : {QSize(1440, 900), QSize(412, 915)}) {
                window->resize(size);
                for (const QString &route : routes) {
                    QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, route));
                    QTest::qWait(SettleMs);
                }
                QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, u"home"_s));
            }
            QTest::qWait(SettleMs);
        }
        QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(u"\n"_s)));
    }
};

QTEST_MAIN(QmlTest)
#include "tst_qml.moc"
