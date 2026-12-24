// SPDX-License-Identifier: MIT
#include "SettingsBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "LibraryBackend.h"
#include "Logging.h"
#include "PlayerBackend.h"
#include "RecommendationService.h"
#include "SettingsStore.h"

#include <akroa/storage/Database.h>
#include <akroa/storage/ProgressRepository.h>

#include <QDir>
#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {
constexpr QLatin1StringView ShowAdvancedKey{"showAdvanced"};
}

SettingsBackend::SettingsBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
{
    connect(&context.settings(), &SettingsStore::changed, this, &SettingsBackend::changed);
}

SettingsBackend *SettingsBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    SettingsBackend *self = context ? context->settingsBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

QVariant SettingsBackend::schema() const
{
    return m_context.settings().schema();
}

bool SettingsBackend::showAdvanced() const
{
    return m_context.settings().uiState(ShowAdvancedKey, false).toBool();
}

void SettingsBackend::setShowAdvanced(bool show)
{
    if (show == showAdvanced())
        return;
    m_context.settings().setUiState(ShowAdvancedKey, show);
    Q_EMIT showAdvancedChanged();
}

QVariant SettingsBackend::value(const QString &key) const
{
    return m_context.settings().value(key);
}

void SettingsBackend::setValue(const QString &key, const QVariant &value)
{
    if (auto result = m_context.settings().setValue(key, value); !result)
        qCWarning(lcApp) << "Settings: refused" << result.error().message;
}

void SettingsBackend::reset(const QString &key)
{
    m_context.settings().reset(key);
}

void SettingsBackend::resetAll()
{
    m_context.settings().resetAll();
}

bool SettingsBackend::isDefault(const QString &key) const
{
    return m_context.settings().isDefault(key);
}

QVariant SettingsBackend::defaultValue(const QString &key) const
{
    return m_context.settings().defaultValue(key);
}

void SettingsBackend::runAction(const QString &actionId)
{
    AppBackend *app = m_context.appBackend();
    if (actionId == "library.rescan"_L1) {
        m_context.libraryBackend()->rescan();
    } else if (actionId == "settings.resetAll"_L1) {
        resetAll();
        app->post(qmlenums::NoticeKind::Success,
                  tr("Settings reset. Your library and history are unchanged."));
    } else if (actionId == "recommend.resetDismissed"_L1) {
        m_context.recommendations().resetDismissed();
        app->post(qmlenums::NoticeKind::Success, tr("Dismissed suggestions can appear again."));
    } else if (actionId == "privacy.clearHistory"_L1) {
        clearHistory();
    } else if (actionId == "data.backup"_L1) {
        backUp();
    } else {
        qCWarning(lcApp) << "Settings: no such action" << actionId;
    }
}

void SettingsBackend::clearHistory()
{
    AppBackend *app = m_context.appBackend();
    m_context.playerBackend()->unloadBook(); // or its next save brings a position back
    if (auto cleared = m_context.progress().clearAll(); !cleared) {
        qCWarning(lcApp) << "Clearing the history failed:" << cleared.error();
        app->post(qmlenums::NoticeKind::Error, tr("The listening history could not be cleared."));
        return;
    }
    m_context.notifyLibraryChanged();
    m_context.recommendations().refresh();
    app->post(qmlenums::NoticeKind::Success, tr("Your listening history is cleared."));
}

void SettingsBackend::backUp()
{
    const QDir directory(QDir(m_context.dataDirectory()).filePath(u"backups"_s));
    const QString stamp = m_context.clock().nowUtc().toString(u"yyyyMMdd-HHmmss"_s);
    const QString file = directory.filePath(u"akroa-%1.sqlite"_s.arg(stamp));
    AppBackend *app = m_context.appBackend();
    if (!QDir().mkpath(directory.path())) {
        app->post(qmlenums::NoticeKind::Error, tr("The backup could not be written."));
        return;
    }
    if (auto result = m_context.database().snapshotTo(file); !result) {
        qCWarning(lcApp) << "Backup failed:" << result.error();
        app->post(qmlenums::NoticeKind::Error, tr("The backup could not be written."));
        return;
    }
    app->post(qmlenums::NoticeKind::Success,
              tr("Backed up your library and history to %1.").arg(QDir::toNativeSeparators(file)));
}

} // namespace akroa::app
