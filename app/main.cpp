// SPDX-License-Identifier: MIT
//
// Akroa's entry point: application identity, media backend (ADR-024), the
// composition root, and Main.qml from Akroa.Ui on the real Akroa.Backend.
//
// Debug options (documented in docs/handoff/app.md):
//   --data-dir <dir>        database/covers location instead of AppLocalDataLocation
//   --add-root <path|url>   add a library folder (scans it)
//   --scan                  rescan every library folder at start-up
//   --load-book <id|first>  load a book into the player, paused, after the scan
//   --seek <ms>             then move to this position on the book's timeline
//   --route <route>         open a route (home, library, player, book:<id>, settings…)
//   --size <WxH>            window size in dp
//   --screenshot <file>     save a PNG after the scan, load and route, then quit;
//                           exit code 1 if any warning was logged
//   --settle <ms>           wait before the screenshot (default 1500)
//   --play                  start playing after --load-book; only in builds
//                           configured with AKROA_TEST_HOOKS (CI device tests)
//
// On Android, Qt passes the "applicationArguments" intent extra as arguments
// only when the APK is debuggable.

#include "AppBackend.h"
#include "AppContext.h"
#include "ImageNetwork.h"
#include "LibraryBackend.h"
#include "LibraryScanner.h"
#include "Logging.h"
#include "PlayerBackend.h"
#include "SettingsStore.h"

#include <akroa/storage/BookRepository.h>
#include <akroa/storage/LibraryRootRepository.h>

#include <QCommandLineParser>
#include <QDir>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QtQml/QQmlExtensionPlugin>

#if AKROA_HAS_WIDGETS
#include <QApplication>
using Application = QApplication;
#else
#include <QGuiApplication>
using Application = QGuiApplication;
#endif

#include <cstdio>

Q_IMPORT_QML_PLUGIN(Akroa_UiPlugin)
Q_IMPORT_QML_PLUGIN(Akroa_BackendPlugin)

using namespace Qt::StringLiterals;
using akroa::app::AppContext;

namespace {

constexpr int DefaultSettleMs = 1500;
constexpr int SeekDelayMs = 1000;
int g_problems = 0;
QtMessageHandler g_previousHandler = nullptr;

void countingHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    // Missing audio devices (headless runs) are the environment, not the app.
    const QLatin1StringView category(context.category ? context.category : "");
    const bool audioEnvironment =
        category.startsWith("qt.multimedia"_L1) || message.startsWith("PulseAudioService"_L1);
    if ((type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) && !audioEnvironment)
        ++g_problems;
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

/// ADR-024: FFmpeg everywhere, unless the environment already chose (tests
/// and headless runs pick GStreamer: Qt 6.4's FFmpeg needs an audio device).
void selectMediaBackend()
{
    if (!qEnvironmentVariableIsSet("QT_MEDIA_BACKEND"))
        qputenv("QT_MEDIA_BACKEND", "ffmpeg");
}

struct DebugOptions {
    QString dataDir;
    QString addRoot;
    bool scan = false;
    QString loadBook;
    qint64 seekMs = -1;
    QString route;
    QSize size;
    QString screenshot;
    int settleMs = DefaultSettleMs;
    bool play = false; // AKROA_TEST_HOOKS only
};

DebugOptions parseOptions(const QCoreApplication &app)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate("main", "Audiobook reader"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption dataDir(u"data-dir"_s, u"Data directory (debug)."_s, u"dir"_s);
    const QCommandLineOption addRoot(u"add-root"_s, u"Add a library folder (debug)."_s, u"path"_s);
    const QCommandLineOption scan(u"scan"_s, u"Rescan the library at start-up (debug)."_s);
    const QCommandLineOption loadBook(u"load-book"_s, u"Load a book paused (debug)."_s, u"id"_s);
    const QCommandLineOption seek(u"seek"_s, u"Position after --load-book (debug)."_s, u"ms"_s);
    const QCommandLineOption route(u"route"_s, u"Open a route (debug)."_s, u"route"_s);
    const QCommandLineOption size(u"size"_s, u"Window size WxH (debug)."_s, u"WxH"_s);
    const QCommandLineOption shot(u"screenshot"_s, u"Save a PNG and quit (debug)."_s, u"file"_s);
    const QCommandLineOption settle(u"settle"_s, u"Wait before the screenshot."_s, u"ms"_s);
    parser.addOptions({dataDir, addRoot, scan, loadBook, seek, route, size, shot, settle});
#ifdef AKROA_TEST_HOOKS
    const QCommandLineOption play(u"play"_s, u"Play after --load-book (test hook)."_s);
    parser.addOption(play);
#endif
    parser.process(app);

    DebugOptions o;
    o.dataDir = parser.value(dataDir);
    o.addRoot = parser.value(addRoot);
    o.scan = parser.isSet(scan);
    o.loadBook = parser.value(loadBook);
    o.seekMs = parser.isSet(seek) ? parser.value(seek).toLongLong() : -1;
    o.route = parser.value(route);
    const QStringList wh = parser.value(size).split(u'x');
    if (wh.size() == 2)
        o.size = QSize(wh.at(0).toInt(), wh.at(1).toInt());
    o.screenshot = parser.value(shot);
    if (parser.isSet(settle))
        o.settleMs = parser.value(settle).toInt();
#ifdef AKROA_TEST_HOOKS
    o.play = parser.isSet(play);
#endif
    return o;
}

void loadDebugBook(AppContext &context, const QString &spec, qint64 seekMs, bool play)
{
    akroa::BookId id(spec.toLongLong());
    if (spec == "first"_L1) {
        akroa::storage::LibraryQuery query;
        query.limit = 1;
        const auto first = context.books().list(query);
        if (!first || first.value().isEmpty())
            return;
        id = first.value().first().book.id;
    }
    if (!context.playerBackend()->loadBook(id))
        return;
    if (play)
        context.playerBackend()->play();
    if (seekMs >= 0) {
        QTimer::singleShot(SeekDelayMs, context.playerBackend(),
                           [&context, seekMs]() { context.playerBackend()->seek(double(seekMs)); });
    }
}

void takeScreenshot(QQuickWindow *window, const QString &file)
{
    const QImage image = window->grabWindow();
    if (image.isNull() || !image.save(file)) {
        std::fprintf(stderr, "akroa: could not write %s\n", qPrintable(file));
        QCoreApplication::exit(3);
        return;
    }
    if (g_problems > 0) {
        std::fprintf(stderr, "akroa: %d warning(s) were logged\n", g_problems);
        QCoreApplication::exit(1);
        return;
    }
    QCoreApplication::exit(0);
}

} // namespace

int main(int argc, char *argv[])
{
    selectMediaBackend();
    QCoreApplication::setApplicationName(QString::fromUtf8(AKROA_APP_NAME));
    QCoreApplication::setOrganizationName(QString::fromUtf8(AKROA_ORG_NAME));
    QCoreApplication::setOrganizationDomain(QString::fromUtf8(AKROA_ORG_DOMAIN));
    QCoreApplication::setApplicationVersion(QString::fromUtf8(AKROA_VERSION));
    QGuiApplication::setDesktopFileName(QString::fromUtf8(AKROA_APP_ID));

    Application app(argc, argv);
    const DebugOptions options = parseOptions(app);
    if (!options.screenshot.isEmpty())
        g_previousHandler = qInstallMessageHandler(countingHandler);

    AppContext::Options contextOptions;
    contextOptions.dataDirectory = options.dataDir;
    auto created = AppContext::create(std::move(contextOptions));
    if (!created) {
        qCCritical(akroa::app::lcApp) << "Akroa cannot start:" << created.error();
        return 1;
    }
    std::unique_ptr<AppContext> context = std::move(created).value();
    akroa::app::LibraryBackend *library = context->libraryBackend();
    if (!options.addRoot.isEmpty())
        library->addRoot(
            QUrl::fromUserInput(options.addRoot, QDir::currentPath(), QUrl::AssumeLocalFile));
    const bool hasRoots = !context->roots().list().valueOr({}).isEmpty();
    const bool rescanOnLaunch = context->settings().value(u"library/rescanOnLaunch"_s).toBool();
    if (!context->scanner().isRunning() && hasRoots && (options.scan || rescanOnLaunch))
        library->rescan();
    QObject::connect(&app, &QCoreApplication::aboutToQuit, context.get(),
                     [&context]() { (void)context->flush(); });
    // Android stops the activity when the screen goes off or another app comes
    // up, and may kill the process later without warning: save the place now
    // (OB-5). Desktop windows are not hidden or suspended this way.
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, context.get(),
                     [&context](Qt::ApplicationState state) {
                         if (state == Qt::ApplicationSuspended || state == Qt::ApplicationHidden)
                             (void)context->flush();
                     });

    // Declared after the context: destroyed first.
    akroa::app::ImageNetwork imageNetwork(context->networkPolicy());
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&imageNetwork);
    engine.addImportPath(u"qrc:/qt/qml"_s);
    engine.load(QUrl(u"qrc:/qt/qml/Akroa/Ui/Main.qml"_s));
    if (engine.rootObjects().isEmpty())
        return 2;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return 2;
    if (options.size.isValid())
        window->resize(options.size);
#if defined(Q_OS_ANDROID) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    // Edge to edge (enforced from Android 15): the window spans the system
    // bars and the UI keeps clear of them with App.inset* (safe area).
    window->setFlag(Qt::ExpandedClientAreaHint, true);
#endif
    context->appBackend()->trackSafeArea(window);

    auto afterStartup = [&]() {
        if (!options.loadBook.isEmpty())
            loadDebugBook(*context, options.loadBook, options.seekMs, options.play);
        if (!options.route.isEmpty())
            QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, options.route));
        if (!options.screenshot.isEmpty()) {
            const int wait = options.settleMs + (options.seekMs >= 0 ? SeekDelayMs : 0);
            QTimer::singleShot(
                wait, window, [window, &options]() { takeScreenshot(window, options.screenshot); });
        }
    };
    if (context->scanner().isRunning())
        QObject::connect(&context->scanner(), &akroa::app::LibraryScanner::finished, window,
                         afterStartup, Qt::SingleShotConnection);
    else
        QTimer::singleShot(0, window, afterStartup);

    return QCoreApplication::exec();
}
