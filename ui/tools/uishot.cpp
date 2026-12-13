// SPDX-License-Identifier: GPL-3.0-or-later
//
// uishot — renders Dogear's real Main.qml against the mock backend and saves
// a PNG. Exits non-zero if any QML warning or error was logged.
//
//   uishot --size 412x915 --theme dark --route player --out shot.png
//   uishot --theme systemColors --palette tools/palettes/breeze-dark.json --out shot.png
//
// Without --out the window stays open (a quick way to try the UI).
// Run under xvfb-run for headless use; the offscreen platform does not
// render layer effects.

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QtQml/QQmlExtensionPlugin>

#include "MockPalette.h"

#include <cstdio>
#include <vector>

Q_IMPORT_QML_PLUGIN(Dogear_UiPlugin)
Q_IMPORT_QML_PLUGIN(Dogear_BackendPlugin)
Q_IMPORT_QML_PLUGIN(Dogear_MockSupportPlugin)

namespace {

int g_problems = 0;
QtMessageHandler g_previousHandler = nullptr;

void countingHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        ++g_problems;
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

struct Options {
    int width = 1440;
    int height = 900;
    QString route = QStringLiteral("home");
    QString out;
    QString paletteFile; // JSON role → "#rrggbb", applied as the desktop's palette
    int settleMs = 900;
    bool rtl = false;
    QStringList mockArguments; // passed to the mock backend through argv
};

// Parses uishot's own options and translates them into mock-backend
// arguments, before the application object exists.
bool parseOptions(const QStringList &arguments, Options &options, QString &error)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Renders Dogear's UI with the mock backend."));
    parser.addHelpOption();
    const QCommandLineOption size(QStringLiteral("size"), QStringLiteral("Window size WxH in dp."),
                                  QStringLiteral("WxH"));
    const QCommandLineOption theme(
        QStringLiteral("theme"),
        QStringLiteral("system|light|dark|black|sepia|highContrast|systemColors"),
        QStringLiteral("name"));
    const QCommandLineOption accent(QStringLiteral("accent"),
                                    QStringLiteral("binding|oxblood|ink|plum"),
                                    QStringLiteral("name"));
    const QCommandLineOption textScale(QStringLiteral("text-scale"),
                                       QStringLiteral("Text scale, 1 to 2."),
                                       QStringLiteral("factor"));
    const QCommandLineOption scenario(QStringLiteral("scenario"),
                                      QStringLiteral("default|empty|missing"),
                                      QStringLiteral("name"));
    const QCommandLineOption rtl(QStringLiteral("rtl"), QStringLiteral("Right-to-left layout."));
    const QCommandLineOption route(QStringLiteral("route"),
                                   QStringLiteral("Screen or sheet to show (see Main.openRoute)."),
                                   QStringLiteral("route"));
    const QCommandLineOption out(QStringLiteral("out"), QStringLiteral("PNG file to write."),
                                 QStringLiteral("file"));
    const QCommandLineOption input(QStringLiteral("input"), QStringLiteral("touch|pointer"),
                                   QStringLiteral("kind"));
    const QCommandLineOption platform(QStringLiteral("platform"),
                                      QStringLiteral("android|linux|windows"),
                                      QStringLiteral("name"));
    const QCommandLineOption systemScheme(QStringLiteral("system-scheme"),
                                          QStringLiteral("light|dark"), QStringLiteral("scheme"));
    const QCommandLineOption settle(QStringLiteral("settle"),
                                    QStringLiteral("Milliseconds to wait before grabbing."),
                                    QStringLiteral("ms"));
    const QCommandLineOption playing(QStringLiteral("playing"),
                                     QStringLiteral("Start playback before grabbing."));
    const QCommandLineOption metered(QStringLiteral("metered"),
                                     QStringLiteral("Simulate mobile data."));
    const QCommandLineOption offline(QStringLiteral("offline"),
                                     QStringLiteral("Simulate no network."));
    const QCommandLineOption motion(QStringLiteral("motion"),
                                    QStringLiteral("Keep animations (default: reduced motion)."));
    const QCommandLineOption palette(
        QStringLiteral("palette"),
        QStringLiteral("JSON file of palette role -> \"#rrggbb\" to use as the desktop's colours "
                       "(see tools/palettes/)."),
        QStringLiteral("file"));
    parser.addOptions({size, theme, accent, textScale, scenario, rtl, route, out, input, platform,
                       systemScheme, settle, playing, motion, metered, offline, palette});
    if (!parser.parse(arguments)) {
        error = parser.errorText();
        return false;
    }
    if (parser.isSet(QStringLiteral("help"))) {
        error = parser.helpText();
        return false;
    }
    if (parser.isSet(size)) {
        const QStringList parts = parser.value(size).split(QLatin1Char('x'));
        if (parts.size() != 2 || parts[0].toInt() <= 0 || parts[1].toInt() <= 0) {
            error = QStringLiteral("--size expects WxH, e.g. 412x915");
            return false;
        }
        options.width = parts[0].toInt();
        options.height = parts[1].toInt();
    }
    if (parser.isSet(route))
        options.route = parser.value(route);
    options.out = parser.value(out);
    options.paletteFile = parser.value(palette);
    options.rtl = parser.isSet(rtl);
    if (parser.isSet(settle))
        options.settleMs = parser.value(settle).toInt();

    auto mock = [&options](const QString &argument) { options.mockArguments << argument; };
    if (parser.isSet(theme))
        mock(QStringLiteral("--set=appearance/theme=") + parser.value(theme));
    if (parser.isSet(accent))
        mock(QStringLiteral("--set=appearance/accent=") + parser.value(accent));
    if (parser.isSet(textScale))
        mock(QStringLiteral("--set=appearance/textScale=") + parser.value(textScale));
    if (!parser.isSet(motion))
        mock(QStringLiteral("--set=accessibility/reduceMotion=on"));
    if (parser.isSet(scenario))
        mock(QStringLiteral("--scenario=") + parser.value(scenario));
    if (parser.isSet(input))
        mock(QStringLiteral("--input=") + parser.value(input));
    if (parser.isSet(platform))
        mock(QStringLiteral("--platform=") + parser.value(platform));
    if (parser.isSet(systemScheme))
        mock(QStringLiteral("--system-scheme=") + parser.value(systemScheme));
    if (parser.isSet(metered))
        mock(QStringLiteral("--metered"));
    if (parser.isSet(offline))
        mock(QStringLiteral("--offline"));
    if (parser.isSet(playing))
        mock(QStringLiteral("--playing"));
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);

    Options options;
    QString error;
    if (!parseOptions(arguments, options, error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return error.startsWith(QStringLiteral("Usage")) ? 0 : 64;
    }

    // The mock backend reads its configuration from the application's
    // arguments, so rebuild argv with the translated options.
    std::vector<QByteArray> storage;
    storage.push_back(QByteArray(argv[0]));
    for (const QString &a : std::as_const(options.mockArguments))
        storage.push_back(a.toLocal8Bit());
    std::vector<char *> appArgv;
    for (QByteArray &b : storage)
        appArgv.push_back(b.data());
    appArgv.push_back(nullptr);
    int appArgc = static_cast<int>(storage.size());

    g_previousHandler = qInstallMessageHandler(countingHandler);
    QGuiApplication app(appArgc, appArgv.data());
    QGuiApplication::setApplicationName(QStringLiteral("Dogear"));
    QGuiApplication::setOrganizationName(QStringLiteral("Dogear"));
    if (options.rtl)
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
    if (!options.paletteFile.isEmpty()) {
        const auto roles = dogear::mock::MockPalette::readRolesFile(options.paletteFile, error);
        const auto palette = roles
            ? dogear::mock::MockPalette::withRoles(QGuiApplication::palette(), *roles, error)
            : std::nullopt;
        if (!palette) {
            std::fprintf(stderr, "uishot: --palette: %s\n", qPrintable(error));
            return 64;
        }
        QGuiApplication::setPalette(*palette);
    }

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Dogear/Ui/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        std::fprintf(stderr, "uishot: Main.qml failed to load\n");
        return 2;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window) {
        std::fprintf(stderr, "uishot: the root object is not a window\n");
        return 2;
    }
    window->resize(options.width, options.height);

    // Let the mock settle (it loads the last book on the next event loop
    // turn), then open the route, then wait for images and layout.
    QTimer::singleShot(150, window, [&]() {
        QMetaObject::invokeMethod(window, "openRoute", Q_ARG(QVariant, options.route));
        if (options.out.isEmpty())
            return;
        QTimer::singleShot(options.settleMs, window, [&]() {
            const QImage image = window->grabWindow();
            if (image.isNull() || !image.save(options.out)) {
                std::fprintf(stderr, "uishot: could not write %s\n", qPrintable(options.out));
                QCoreApplication::exit(3);
                return;
            }
            if (g_problems > 0) {
                std::fprintf(stderr, "uishot: %d QML warning(s) or error(s) were logged\n",
                             g_problems);
                QCoreApplication::exit(1);
                return;
            }
            QCoreApplication::exit(0);
        });
    });
    return QGuiApplication::exec();
}
