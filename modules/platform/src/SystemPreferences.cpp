// SPDX-License-Identifier: MIT
#include <akroa/platform/SystemPreferences.h>

#include "Logging.h"

#include <QGuiApplication>
#include <QStyleHints>

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
#include <QAccessibilityHints>
#endif
#if defined(Q_OS_ANDROID)
#include "android/Jni.h"
#elif defined(Q_OS_WIN)
#include <QSettings>
#elif AKROA_HAS_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace akroa::platform {

namespace {

/// Beyond this the layouts are not tested; the setting offers up to 200 %.
constexpr double SmallestTextScale = 0.85;
constexpr double LargestTextScale = 2.0;
/// Plasma has no text scale; its general font is 10 pt unless changed.
constexpr double PlasmaNormalPoints = 10.0;

const QString Appearance = QStringLiteral("org.freedesktop.appearance");
const QString GnomeInterface = QStringLiteral("org.gnome.desktop.interface");
const QString PlasmaGeneral = QStringLiteral("org.kde.kdeglobals.General");
const QString PlasmaKde = QStringLiteral("org.kde.kdeglobals.KDE");

double usableScale(double scale)
{
    if (!std::isfinite(scale) || scale <= 0.0)
        return 1.0;
    return std::clamp(scale, SmallestTextScale, LargestTextScale);
}

/// The text size where the system has one setting for it.
double systemTextScale()
{
#if defined(Q_OS_ANDROID)
    QJniEnvironment env;
    const QJniObject configuration =
        android::androidContext()
            .callObjectMethod("getResources", "()Landroid/content/res/Resources;")
            .callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;");
    const double scale =
        configuration.isValid() ? double(configuration.getField<jfloat>("fontScale")) : 1.0;
    return android::clearException(env, "fontScale") ? 1.0 : usableScale(scale);
#elif defined(Q_OS_WIN)
    // Settings › Accessibility › Text size, in per cent; absent at 100 %.
    const QSettings accessibility(u"HKEY_CURRENT_USER\\Software\\Microsoft\\Accessibility"_s,
                                  QSettings::NativeFormat);
    return usableScale(accessibility.value(u"TextScaleFactor"_s, 100).toDouble() / 100.0);
#else
    return 1.0;
#endif
}

} // namespace

SystemPreferences::SystemPreferences(QObject *parent)
    : QObject(parent)
{
    auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance());
    if (!app)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    const QAccessibilityHints *hints = QGuiApplication::styleHints()->accessibility();
    connect(hints, &QAccessibilityHints::contrastPreferenceChanged, this,
            &SystemPreferences::refresh);
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    connect(hints, &QAccessibilityHints::motionPreferenceChanged, this,
            &SystemPreferences::refresh);
#endif
#endif
    // Not every system announces a change; the listener made it in another
    // window and comes back from there.
    connect(app, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state == Qt::ApplicationActive) {
                    refresh();
                    askPortal();
                }
            });
#if AKROA_HAS_DBUS
    qDBusRegisterMetaType<QMap<QString, QVariantMap>>();
    QDBusConnection::sessionBus().connect(
        u"org.freedesktop.portal.Desktop"_s, u"/org/freedesktop/portal/desktop"_s,
        u"org.freedesktop.portal.Settings"_s, u"SettingChanged"_s, this, SLOT(askPortal()));
#endif
    refresh();
    askPortal();
}

SystemPreferences::~SystemPreferences() = default;

SystemPreferences::Values SystemPreferences::fromPortal(const QMap<QString, QVariantMap> &settings)
{
    const QVariantMap appearance = settings.value(Appearance);
    const QVariantMap plasma = settings.value(PlasmaKde);
    Values values;
    values.highContrast = appearance.value(u"contrast"_s).toUInt() == 1;
    // Plasma: "animation speed" at "instant" is a factor of 0.
    bool isFactor = false;
    const double factor = plasma.value(u"AnimationDurationFactor"_s).toString().toDouble(&isFactor);
    values.reducedMotion = appearance.value(u"reduced-motion"_s).toUInt() == 1
        || settings.value(GnomeInterface).value(u"enable-animations"_s, true) == QVariant(false)
        || (isFactor && factor <= 0.0);

    const QVariant gnomeScale = settings.value(GnomeInterface).value(u"text-scaling-factor"_s);
    // "Noto Sans,10,-1,5,…": the second field is the size in points.
    const double points =
        settings.value(PlasmaGeneral).value(u"font"_s).toString().section(u',', 1, 1).toDouble();
    if (points > 0.0)
        values.textScale = usableScale(points / PlasmaNormalPoints);
    else if (gnomeScale.isValid())
        values.textScale = usableScale(gnomeScale.toDouble());
    return values;
}

void SystemPreferences::refresh()
{
    Values values = m_portal;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    const QAccessibilityHints *hints = QGuiApplication::styleHints()->accessibility();
    values.highContrast =
        values.highContrast || hints->contrastPreference() == Qt::ContrastPreference::HighContrast;
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    values.reducedMotion =
        values.reducedMotion || hints->motionPreference() == Qt::MotionPreference::ReducedMotion;
#endif
#endif
    if (const double scale = systemTextScale(); scale != 1.0)
        values.textScale = scale;
    publish(values);
}

void SystemPreferences::askPortal()
{
#if AKROA_HAS_DBUS
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    QDBusMessage ask = QDBusMessage::createMethodCall(
        u"org.freedesktop.portal.Desktop"_s, u"/org/freedesktop/portal/desktop"_s,
        u"org.freedesktop.portal.Settings"_s, u"ReadAll"_s);
    ask << QStringList{Appearance, GnomeInterface, PlasmaGeneral, PlasmaKde};
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(ask), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *call) {
                call->deleteLater();
                const QDBusPendingReply<QMap<QString, QVariantMap>> reply = *call;
                if (reply.isError()) {
                    qCDebug(lcPlatform) << "No desktop settings portal:" << reply.error().name();
                    return;
                }
                m_portal = fromPortal(reply.value());
                refresh();
            });
#endif
}

void SystemPreferences::publish(const Values &values)
{
    if (values == m_values)
        return;
    m_values = values;
    qCInfo(lcPlatform) << "The system asks for: high contrast" << values.highContrast
                       << "reduced motion" << values.reducedMotion << "text scale"
                       << values.textScale;
    Q_EMIT changed();
}

} // namespace akroa::platform
