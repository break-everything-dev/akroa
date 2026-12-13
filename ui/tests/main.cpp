// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs the QML tests in this directory with Dogear.Ui and the mock
// Dogear.Backend linked in statically. Any QML warning fails the run.

#include <QQmlEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QtQuickTest>

#include <cstdio>

Q_IMPORT_QML_PLUGIN(Dogear_UiPlugin)
Q_IMPORT_QML_PLUGIN(Dogear_BackendPlugin)
Q_IMPORT_QML_PLUGIN(Dogear_MockSupportPlugin)

namespace {

int g_warnings = 0;
QtMessageHandler g_previousHandler = nullptr;

void countingHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        ++g_warnings;
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

} // namespace

class Setup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImportPath(QStringLiteral("qrc:/qt/qml"));
        if (!m_installed) {
            g_previousHandler = qInstallMessageHandler(countingHandler);
            m_installed = true;
        }
    }

private:
    bool m_installed = false;
};

int main(int argc, char **argv)
{
    QTEST_SET_MAIN_SOURCE_PATH
    Setup setup;
    const int result =
        quick_test_main_with_setup(argc, argv, "dogear_ui", QUICK_TEST_SOURCE_DIR, &setup);
    if (g_warnings > 0) {
        std::fprintf(stderr, "FAIL: %d QML warning(s) were logged during the tests\n", g_warnings);
        return result == 0 ? 1 : result;
    }
    return result;
}

#include "main.moc"
