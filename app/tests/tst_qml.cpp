// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads Dogear.Ui's Main.qml on the real Dogear.Backend with a scanned
// library and visits every route at two window sizes. Any QML warning fails:
// this is what catches type or name differences between the mock the UI was
// built against and the C++ backend.

#include "AppContext.h"
#include "BookListModel.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"

#include <dogear/catalog/FakeHttpClient.h>

#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(Dogear_UiPlugin)
Q_IMPORT_QML_PLUGIN(Dogear_BackendPlugin)

using namespace Qt::StringLiterals;
using dogear::app::AppContext;

namespace {

QStringList g_warnings;
QtMessageHandler g_previousHandler = nullptr;

void recordingHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QLatin1StringView category(context.category ? context.category : "");
    const bool ours =
        !category.startsWith("qt.multimedia"_L1) && !category.startsWith("dogear."_L1);
    if ((type == QtWarningMsg || type == QtCriticalMsg) && ours)
        g_warnings.append(message);
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

constexpr int SettleMs = 250;

} // namespace

class QmlTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppContext> m_context;
    dogear::catalog::FakeHttpClient *m_http = nullptr;
    int m_bookId = 0;

private Q_SLOTS:
    void initTestCase()
    {
        const QString book = u"Jane Austen - Pride and Prejudice"_s;
        const QString from = QStringLiteral(DOGEAR_FIXTURES_DIR "/media/folder-book/") + book;
        const QString to = QDir(m_dir.filePath(u"media"_s)).filePath(book);
        QVERIFY(QDir().mkpath(to));
        for (const QString &name : QDir(from).entryList(QDir::Files))
            QVERIFY(QFile::copy(QDir(from).filePath(name), QDir(to).filePath(name)));

        AppContext::Options options;
        options.dataDirectory = m_dir.filePath(u"data"_s);
        options.settings =
            std::make_unique<QSettings>(m_dir.filePath(u"settings.ini"_s), QSettings::IniFormat);
        auto http = std::make_unique<dogear::catalog::FakeHttpClient>(); // never the network
        m_http = http.get();
        options.http = std::move(http);
        auto created = AppContext::create(std::move(options));
        QVERIFY(created);
        m_context = std::move(created).value();
        QSignalSpy finished(&m_context->scanner(), &dogear::app::LibraryScanner::finished);
        m_context->libraryBackend()->addRoot(QUrl::fromLocalFile(m_dir.filePath(u"media"_s)));
        QVERIFY(finished.wait(60'000));
        dogear::app::BookListModel books;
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
        engine.load(QUrl(u"qrc:/qt/qml/Dogear/Ui/Main.qml"_s));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().constFirst();
        for (const QString &route :
             {u"home"_s, u"library"_s, u"book:%1"_s.arg(m_bookId), u"player"_s, u"settings"_s}) {
            QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, route));
            QTest::qWait(SettleMs);
        }
        QCOMPARE(m_http->requests().size(), 0);
    }

    void mainLoadsAndEveryRouteOpensWithoutWarnings()
    {
        g_warnings.clear();
        {
            QQmlApplicationEngine engine;
            engine.addImportPath(u"qrc:/qt/qml"_s);
            engine.load(QUrl(u"qrc:/qt/qml/Dogear/Ui/Main.qml"_s));
            QVERIFY(!engine.rootObjects().isEmpty());
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            QVERIFY(window);
            const QStringList routes = {u"home"_s,
                                        u"library"_s,
                                        u"book:%1"_s.arg(m_bookId),
                                        u"player"_s,
                                        u"sheet:chapters"_s,
                                        u"sheet:sleep"_s,
                                        u"sheet:speed"_s,
                                        u"settings"_s,
                                        u"settings:playback"_s,
                                        u"discover"_s,
                                        u"downloads"_s,
                                        u"person"_s,
                                        u"series"_s,
                                        u"edit"_s};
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
