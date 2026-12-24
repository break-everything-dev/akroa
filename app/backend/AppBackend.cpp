// SPDX-License-Identifier: MIT
#include "AppBackend.h"

#include "AppContext.h"
#include "Licences.h"
#include "Logging.h"
#include "SettingsStore.h"

#include <QAccessible>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QInputDevice>
#include <QJSEngine>
#include <QPalette>
#include <QStandardPaths>
#include <QStyleHints>
#include <QWindow>

#include <akroa/platform/FolderPicker.h>
#include <akroa/platform/Platform.h>
#include <akroa/platform/SystemPreferences.h>

#include <utility>

#if AKROA_HAS_WIDGETS
#include <QApplication>
#include <QFileDialog>
#endif

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr QLatin1StringView FirstRunDone{"firstRunCompleted"};
constexpr QLatin1StringView WindowStateKey{"windowState"};
/// Window colours darker than this lightness (0..255) mean a dark scheme.
constexpr int DarkLightness = 128;

#if AKROA_HAS_WIDGETS
bool hasWidgets()
{
    return qobject_cast<QApplication *>(QCoreApplication::instance()) != nullptr;
}
#endif

} // namespace

AppBackend::AppBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_notices(new RoleListModel({"noticeId", "kind", "text", "actionLabel"}, this))
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->installEventFilter(this);
    connect(&context.systemPreferences(), &platform::SystemPreferences::changed, this,
            &AppBackend::systemChanged);
    if (platform::FolderPicker *picker = context.folderPicker()) {
        connect(picker, &platform::FolderPicker::picked, this, &AppBackend::onPicked);
        connect(picker, &platform::FolderPicker::cancelled, this,
                [this]() { m_context.releaseUnusedAccess(); });
    }
}

AppBackend::~AppBackend()
{
    if (QCoreApplication::instance())
        QCoreApplication::instance()->removeEventFilter(this);
}

AppBackend *AppBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    AppBackend *self = context ? context->appBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

QString AppBackend::name() const
{
    return QString::fromUtf8(AKROA_APP_NAME);
}

QString AppBackend::version() const
{
    return QString::fromUtf8(AKROA_VERSION);
}

QString AppBackend::dataDirectory() const
{
    return QDir::toNativeSeparators(m_context.dataDirectory());
}

QString AppBackend::platform() const
{
#if defined(Q_OS_ANDROID)
    return u"android"_s;
#elif defined(Q_OS_LINUX)
    return u"linux"_s;
#elif defined(Q_OS_WIN)
    return u"windows"_s;
#else
    return u"other"_s;
#endif
}

bool AppBackend::canPickFolders() const
{
    if (m_context.folderPicker()) // Android: the SAF picker (ADR-027)
        return true;
#if AKROA_HAS_WIDGETS
    return hasWidgets();
#else
    return false;
#endif
}

bool AppBackend::hasSystemMediaControls() const
{
    return platform::hasSystemMediaControls();
}

void AppBackend::trackSafeArea(QWindow *window)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (!window)
        return;
    const auto update = [this](const QMargins &margins) {
        if (margins == m_insets)
            return;
        m_insets = margins;
        qCInfo(lcApp) << "Safe area (dp): top" << margins.top() << "bottom" << margins.bottom()
                      << "left" << margins.left() << "right" << margins.right();
        Q_EMIT insetsChanged();
    };
    // ApplicationWindow pads its content by the same margins (since Qt 6.9);
    // the UI places every part itself, so the space would be there twice.
    for (const char *padding : {"topPadding", "leftPadding", "rightPadding", "bottomPadding"})
        window->setProperty(padding, 0.0);
    connect(window, &QWindow::safeAreaMarginsChanged, this, update);
    m_insets = window->safeAreaMargins();
    qCInfo(lcApp) << "Safe area (dp) at start: top" << m_insets.top() << "bottom"
                  << m_insets.bottom() << "left" << m_insets.left() << "right" << m_insets.right();
    Q_EMIT insetsChanged();
#else
    Q_UNUSED(window) // Qt < 6.9 reports no safe area; Android builds use 6.12 (ADR-023)
#endif
}

bool AppBackend::firstRun() const
{
    return !m_context.settings().uiState(FirstRunDone, false).toBool();
}

QString AppBackend::systemColorScheme() const
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return u"unknown"_s;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    switch (QGuiApplication::styleHints()->colorScheme()) {
    case Qt::ColorScheme::Dark:
        return u"dark"_s;
    case Qt::ColorScheme::Light:
        return u"light"_s;
    default:
        break;
    }
#endif
    const int lightness = QGuiApplication::palette().color(QPalette::Window).lightness();
    return lightness < DarkLightness ? u"dark"_s : u"light"_s;
}

bool AppBackend::systemHighContrast() const
{
    return m_context.systemPreferences().values().highContrast;
}

bool AppBackend::systemReducedMotion() const
{
    return m_context.systemPreferences().values().reducedMotion;
}

double AppBackend::systemTextScale() const
{
    return m_context.systemPreferences().values().textScale;
}

QVariantMap AppBackend::desktopPalette() const
{
    // Read straight from the application palette rather than through QML's
    // SystemPalette: on Qt 6.12 SystemPalette takes a new palette without
    // notifying its bindings, so the theme would never update.
    QVariantMap roles;
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return roles;
    const QPalette palette = QGuiApplication::palette();
    static constexpr std::pair<const char *, QPalette::ColorRole> Roles[] = {
        {"window", QPalette::Window},
        {"windowText", QPalette::WindowText},
        {"base", QPalette::Base},
        {"alternateBase", QPalette::AlternateBase},
        {"text", QPalette::Text},
        {"placeholderText", QPalette::PlaceholderText},
        {"button", QPalette::Button},
        {"buttonText", QPalette::ButtonText},
        {"highlight", QPalette::Highlight},
        {"highlightedText", QPalette::HighlightedText},
        {"light", QPalette::Light},
        {"midlight", QPalette::Midlight},
        {"mid", QPalette::Mid},
        {"dark", QPalette::Dark},
    };
    for (const auto &[name, role] : Roles)
        roles.insert(QString::fromLatin1(name), palette.color(QPalette::Active, role));
    return roles;
}

bool AppBackend::touchPrimary() const
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return false;
    bool touch = false;
    bool pointer = false;
    for (const QInputDevice *device : QInputDevice::devices()) {
        touch = touch || device->type() == QInputDevice::DeviceType::TouchScreen;
        pointer = pointer || device->type() == QInputDevice::DeviceType::Mouse
            || device->type() == QInputDevice::DeviceType::TouchPad;
    }
    return touch && !pointer;
}

QVariant AppBackend::windowState() const
{
    return m_context.settings().uiState(WindowStateKey, QVariantMap()).toMap();
}

int AppBackend::post(qmlenums::NoticeKind::Value kind, const QString &text,
                     const QString &actionLabel, std::function<void()> action)
{
    const int id = m_nextNotice++;
    m_notices->appendRow({{u"noticeId"_s, id},
                          {u"kind"_s, static_cast<int>(kind)},
                          {u"text"_s, text},
                          {u"actionLabel"_s, action ? actionLabel : QString()}});
    if (action)
        m_actions.insert(id, std::move(action));
    return id;
}

bool AppBackend::canAnnounce()
{
    return QT_VERSION >= QT_VERSION_CHECK(6, 8, 0);
}

void AppBackend::announce(const QString &text)
{
    if (text.isEmpty())
        return;
    Q_EMIT announced(text);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (QWindow *window = QGuiApplication::focusWindow()) {
        QAccessibleAnnouncementEvent event(window, text);
        QAccessible::updateAccessibility(&event);
    }
#endif
}

QVariantList AppBackend::licences() const
{
    return Licences::components(platform());
}

QStringList AppBackend::licenceText(const QString &fileName) const
{
    return Licences::text(fileName);
}

void AppBackend::openExternal(const QVariant &link)
{
    const QUrl url(link.toString());
    if (url.scheme() == "https"_L1 || url.scheme() == "http"_L1)
        QDesktopServices::openUrl(url);
}

void AppBackend::pickFolder(const QString &purpose)
{
    if (platform::FolderPicker *picker = m_context.folderPicker()) {
        // Library folders are only ever read (OB-14); exports add files.
        picker->pick(purpose,
                     purpose == "export"_L1 ? platform::FolderPicker::Access::ReadWrite
                                            : platform::FolderPicker::Access::Read);
        return;
    }
#if AKROA_HAS_WIDGETS
    if (hasWidgets()) {
        auto *dialog = new QFileDialog(nullptr, tr("Choose a folder"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setFileMode(QFileDialog::Directory);
        dialog->setOption(QFileDialog::ShowDirsOnly);
        dialog->setObjectName(u"akroaFolderDialog"_s);
        // QA-1: Qt's own (non-native) dialog does not emit urlSelected;
        // accepted + selectedUrls() works for both kinds.
        connect(dialog, &QDialog::accepted, this, [this, dialog, purpose]() {
            const QUrl url = dialog->selectedUrls().value(0);
            if (url.isValid() && !url.isEmpty())
                Q_EMIT folderPicked(purpose, url);
        });
        dialog->open();
        return;
    }
#endif
    Q_UNUSED(purpose)
    post(qmlenums::NoticeKind::Info, tr("Choosing a folder is not available here yet."));
}

void AppBackend::onPicked(const QString &purpose, const QUrl &location)
{
    if (m_filePurposes.contains(purpose))
        Q_EMIT filePicked(purpose, location);
    else
        Q_EMIT folderPicked(purpose, location);
}

void AppBackend::pickSaveLocation(const QString &purpose, const QString &suggestedName)
{
    if (platform::FolderPicker *picker = m_context.folderPicker()) {
        m_filePurposes.insert(purpose);
        picker->pick(purpose, platform::FolderPicker::Access::ReadWrite);
        return;
    }
#if AKROA_HAS_WIDGETS
    if (hasWidgets()) {
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        auto *dialog =
            new QFileDialog(nullptr, tr("Save as"), QDir(folder).filePath(suggestedName));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setAcceptMode(QFileDialog::AcceptSave);
        dialog->setFileMode(QFileDialog::AnyFile);
        dialog->setDefaultSuffix(QFileInfo(suggestedName).suffix());
        dialog->setObjectName(u"akroaSaveDialog"_s);
        connect(dialog, &QDialog::accepted, this, [this, dialog, purpose]() {
            const QUrl url = dialog->selectedUrls().value(0);
            if (url.isLocalFile())
                Q_EMIT filePicked(purpose, url);
        });
        dialog->open();
        return;
    }
#endif
    Q_UNUSED(suggestedName)
    post(qmlenums::NoticeKind::Info, tr("Choosing a file is not available here."));
}

void AppBackend::pickFile(const QString &purpose)
{
    if (platform::FolderPicker *picker = m_context.folderPicker()) {
        m_filePurposes.insert(purpose);
        picker->pickFile(purpose);
        return;
    }
#if AKROA_HAS_WIDGETS
    if (hasWidgets()) {
        auto *dialog = new QFileDialog(nullptr, tr("Choose a file"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setFileMode(QFileDialog::ExistingFile);
        dialog->setObjectName(u"akroaOpenDialog"_s);
        connect(dialog, &QDialog::accepted, this, [this, dialog, purpose]() {
            const QUrl url = dialog->selectedUrls().value(0);
            if (url.isValid() && !url.isEmpty())
                Q_EMIT filePicked(purpose, url);
        });
        dialog->open();
        return;
    }
#endif
    post(qmlenums::NoticeKind::Info, tr("Choosing a file is not available here."));
}

void AppBackend::pickImage()
{
#if AKROA_HAS_WIDGETS
    if (hasWidgets()) {
        auto *dialog = new QFileDialog(nullptr, tr("Choose a picture"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setFileMode(QFileDialog::ExistingFile);
        dialog->setNameFilter(tr("Pictures (*.jpg *.jpeg *.png *.webp)"));
        dialog->setObjectName(u"akroaImageDialog"_s);
        connect(dialog, &QDialog::accepted, this, [this, dialog]() {
            const QUrl url = dialog->selectedUrls().value(0);
            if (url.isValid() && !url.isEmpty())
                Q_EMIT imagePicked(url);
        });
        dialog->open();
        return;
    }
#endif
    post(qmlenums::NoticeKind::Info, tr("Choosing a picture is not available here yet."));
}

void AppBackend::dismissNotice(int noticeId)
{
    m_actions.remove(noticeId);
    for (int i = 0; i < m_notices->count(); ++i) {
        if (m_notices->rows().at(i).value(u"noticeId"_s).toInt() == noticeId) {
            m_notices->removeRowAt(i);
            return;
        }
    }
}

void AppBackend::triggerNoticeAction(int noticeId)
{
    const std::function<void()> action = m_actions.value(noticeId);
    dismissNotice(noticeId);
    if (action)
        action();
}

void AppBackend::completeFirstRun()
{
    if (!firstRun())
        return;
    m_context.settings().setUiState(FirstRunDone, true);
    Q_EMIT firstRunChanged();
}

void AppBackend::saveWindowState(const QVariant &state)
{
    m_context.settings().setUiState(WindowStateKey, state.toMap());
    m_context.settings().sync();
    Q_EMIT windowStateChanged();
}

void AppBackend::showInFileManager(const QVariant &location)
{
    const QUrl url = location.toUrl().isValid() && !location.toUrl().isEmpty()
        ? location.toUrl()
        : QUrl::fromUserInput(location.toString());
    if (!url.isLocalFile())
        return;
    const QFileInfo info(url.adjusted(QUrl::RemoveFragment).toLocalFile());
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
}

bool AppBackend::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == QCoreApplication::instance()
        && event->type() == QEvent::ApplicationPaletteChange)
        Q_EMIT systemChanged();
    return QObject::eventFilter(watched, event);
}

} // namespace akroa::app
