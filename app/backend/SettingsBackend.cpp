// SPDX-License-Identifier: MIT
#include "SettingsBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "BackupService.h"
#include "LibraryBackend.h"
#include "Logging.h"
#include "PlayerBackend.h"
#include "RecommendationService.h"
#include "SettingsStore.h"

#include <akroa/storage/ProgressRepository.h>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {
constexpr QLatin1StringView ShowAdvancedKey{"showAdvanced"};
const QString BackupPurpose = QStringLiteral("backup");
const QString RestorePurpose = QStringLiteral("restore");
} // namespace

SettingsBackend::SettingsBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
{
    connect(&context.settings(), &SettingsStore::changed, this, &SettingsBackend::changed);
    connect(context.appBackend(), &AppBackend::filePicked, this, &SettingsBackend::onFilePicked);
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
        app->pickSaveLocation(BackupPurpose, m_context.backups().suggestedName());
    } else if (actionId == "data.restore"_L1) {
        app->pickFile(RestorePurpose);
    } else if (actionId == "data.openFolder"_L1) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_context.dataDirectory()));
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

void SettingsBackend::onFilePicked(const QString &purpose, const QUrl &location)
{
    if (purpose == BackupPurpose)
        backUpTo(location);
    else if (purpose == RestorePurpose)
        restoreFrom(location);
}

void SettingsBackend::backUpTo(const QUrl &location)
{
    m_context.startUsing(location);
    m_context.backups().writeTo(location, [this, location](const Result<QString> &written) {
        m_context.finishedWith(location);
        AppBackend *app = m_context.appBackend();
        if (!written) {
            qCWarning(lcApp) << "Backup failed:" << written.error();
            app->post(qmlenums::NoticeKind::Error,
                      written.error().code == ErrorCode::Conflict
                          ? tr("A backup is already being made. Try again in a moment.")
                          : tr("The backup could not be written there."));
            return;
        }
        app->post(
            qmlenums::NoticeKind::Success,
            tr("Backed up your library list, history and settings to %1.").arg(written.value()));
    });
}

void SettingsBackend::restoreFrom(const QUrl &location)
{
    m_context.startUsing(location);
    m_context.backups().stageRestore(location, [this, location](const Result<QString> &staged) {
        m_context.finishedWith(location);
        AppBackend *app = m_context.appBackend();
        if (!staged) {
            qCWarning(lcApp) << "Restoring failed:" << staged.error();
            app->post(qmlenums::NoticeKind::Error,
                      staged.error().code == ErrorCode::Unsupported
                          ? tr("This backup was made by a newer Akroa. Update Akroa first.")
                          : staged.error().code == ErrorCode::Corrupt
                          ? tr("This file is not an Akroa backup, or it is damaged. Nothing was "
                               "changed.")
                          : tr("The backup could not be read. Nothing was changed."));
            return;
        }
        app->post(qmlenums::NoticeKind::Success,
                  tr("The backup is ready. It takes effect the next time Akroa starts."),
                  tr("Close Akroa"), []() { QCoreApplication::quit(); });
    });
}

} // namespace akroa::app
