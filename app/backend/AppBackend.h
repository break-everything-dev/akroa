// SPDX-License-Identifier: MIT
#pragma once

#include "Enums.h"
#include "RoleListModel.h"

#include <QHash>
#include <QMargins>
#include <QObject>
#include <QSet>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QJSEngine;
class QWindow;
class QQmlEngine;

namespace akroa::app {

class AppContext;

/// QML singleton `App` (docs/ui-backend-contract.md): identity, platform,
/// notices, pickers, window state and the system's appearance preferences.
class AppBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(bool canPickFolders READ canPickFolders CONSTANT)
    Q_PROPERTY(bool hasSystemMediaControls READ hasSystemMediaControls CONSTANT)
    /// Where the database, covers, downloads and weekly backups are.
    Q_PROPERTY(QString dataDirectory READ dataDirectory CONSTANT)
    Q_PROPERTY(bool firstRun READ firstRun NOTIFY firstRunChanged)
    Q_PROPERTY(QVariant notices READ noticesVariant CONSTANT)
    Q_PROPERTY(QString systemColorScheme READ systemColorScheme NOTIFY systemChanged)
    Q_PROPERTY(bool systemHighContrast READ systemHighContrast NOTIFY systemChanged)
    Q_PROPERTY(bool systemReducedMotion READ systemReducedMotion NOTIFY systemChanged)
    Q_PROPERTY(double systemTextScale READ systemTextScale NOTIFY systemChanged)
    /// The desktop palette (KDE colour scheme, Windows colours) for the
    /// "System colours" theme: QPalette role names in camelCase -> colour.
    /// Notifies on every application palette change.
    Q_PROPERTY(QVariantMap desktopPalette READ desktopPalette NOTIFY systemChanged)
    Q_PROPERTY(bool touchPrimary READ touchPrimary CONSTANT)
    /// Safe-area insets in dp: system bars and display cutout (Android 15+
    /// draws edge-to-edge). 0 on the desktop.
    Q_PROPERTY(double insetTop READ insetTop NOTIFY insetsChanged)
    Q_PROPERTY(double insetBottom READ insetBottom NOTIFY insetsChanged)
    Q_PROPERTY(double insetLeft READ insetLeft NOTIFY insetsChanged)
    Q_PROPERTY(double insetRight READ insetRight NOTIFY insetsChanged)
    Q_PROPERTY(QVariant windowState READ windowState NOTIFY windowStateChanged)

public:
    explicit AppBackend(AppContext &context, QObject *parent = nullptr);
    ~AppBackend() override;
    static AppBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] QString name() const;
    [[nodiscard]] QString version() const;
    [[nodiscard]] QString platform() const;
    [[nodiscard]] bool canPickFolders() const;
    [[nodiscard]] bool hasSystemMediaControls() const;
    [[nodiscard]] QString dataDirectory() const;
    [[nodiscard]] bool firstRun() const;
    [[nodiscard]] RoleListModel *notices() const { return m_notices; }
    [[nodiscard]] QVariant noticesVariant() const
    {
        return QVariant::fromValue<QObject *>(notices());
    }
    [[nodiscard]] QString systemColorScheme() const;
    [[nodiscard]] QVariantMap desktopPalette() const;
    [[nodiscard]] bool systemHighContrast() const;
    [[nodiscard]] bool systemReducedMotion() const;
    [[nodiscard]] double systemTextScale() const;
    [[nodiscard]] bool touchPrimary() const;
    [[nodiscard]] double insetTop() const { return m_insets.top(); }
    [[nodiscard]] double insetBottom() const { return m_insets.bottom(); }
    [[nodiscard]] double insetLeft() const { return m_insets.left(); }
    [[nodiscard]] double insetRight() const { return m_insets.right(); }
    /// Follows @p window's safe-area margins (Qt >= 6.9; Qt reports Android's
    /// WindowInsets for system bars + display cutout). Call once the main
    /// window exists.
    void trackSafeArea(QWindow *window);
    [[nodiscard]] QVariant windowState() const;

    /// Shows a notice (snackbar); @p action runs when its button is pressed.
    /// Returns the notice id.
    int post(qmlenums::NoticeKind::Value kind, const QString &text, const QString &actionLabel = {},
             std::function<void()> action = {});

    /// Asks where to save a new file: on the desktop a file name, on Android a
    /// folder. Answered by filePicked() or not at all.
    void pickSaveLocation(const QString &purpose, const QString &suggestedName);
    /// Asks for one existing file. Answered by filePicked() or not at all.
    void pickFile(const QString &purpose);

    /// Has the screen reader say @p text (Qt >= 6.8; nothing before).
    void announce(const QString &text);
    /// Whether announce() can reach a screen reader with this Qt.
    [[nodiscard]] static bool canAnnounce();

    /// What this build contains: maps with name, licence, url, about, texts.
    Q_INVOKABLE [[nodiscard]] QVariantList licences() const;
    /// (each a title and a file). licenceText() gives a file's paragraphs.
    Q_INVOKABLE [[nodiscard]] QStringList licenceText(const QString &fileName) const;
    Q_INVOKABLE void openExternal(const QVariant &link);
    Q_INVOKABLE void pickFolder(const QString &purpose);
    Q_INVOKABLE void pickImage();
    Q_INVOKABLE void dismissNotice(int noticeId);
    Q_INVOKABLE void triggerNoticeAction(int noticeId);
    Q_INVOKABLE void completeFirstRun();
    Q_INVOKABLE void saveWindowState(const QVariant &state);
    /// Opens the folder holding @p location (a folder book: the folder itself)
    /// in the desktop's file manager. Local files only.
    Q_INVOKABLE void showInFileManager(const QVariant &location);

Q_SIGNALS:
    void firstRunChanged();
    void announced(const QString &text);
    void systemChanged();
    void insetsChanged();
    void windowStateChanged();
    void folderPicked(const QString &purpose, const QUrl &location);
    void imagePicked(const QUrl &location);
    void filePicked(const QString &purpose, const QUrl &location);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void onPicked(const QString &purpose, const QUrl &location);

    AppContext &m_context;
    RoleListModel *m_notices;
    QHash<int, std::function<void()>> m_actions;
    int m_nextNotice = 1;
    QSet<QString> m_filePurposes; ///< Purposes that filePicked() answers.
    QMargins m_insets;
};

} // namespace akroa::app
