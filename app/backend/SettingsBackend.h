// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace akroa::app {

class AppContext;

/// QML singleton `Settings`: the schema-driven settings (ADR-015) as the
/// contract describes them. Values live in SettingsStore; invalid writes are
/// refused with an `akroa.app` warning.
class SettingsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Settings)
    QML_SINGLETON

    Q_PROPERTY(QVariant schema READ schema CONSTANT)
    Q_PROPERTY(bool showAdvanced READ showAdvanced WRITE setShowAdvanced NOTIFY showAdvancedChanged)

public:
    explicit SettingsBackend(AppContext &context, QObject *parent = nullptr);
    static SettingsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] QVariant schema() const;
    [[nodiscard]] bool showAdvanced() const;
    void setShowAdvanced(bool show);

    Q_INVOKABLE QVariant value(const QString &key) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void reset(const QString &key);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE bool isDefault(const QString &key) const;
    Q_INVOKABLE QVariant defaultValue(const QString &key) const;
    /// Runs a schema action: `library.rescan`, `settings.resetAll` and
    /// `data.backup` work; the others post "not available yet".
    Q_INVOKABLE void runAction(const QString &actionId);

Q_SIGNALS:
    void showAdvancedChanged();
    void changed(const QString &key, const QVariant &value);

private:
    void clearHistory();
    void onFilePicked(const QString &purpose, const QUrl &location);
    void backUpTo(const QUrl &location);
    void restoreFrom(const QUrl &location);

    AppContext &m_context;
};

} // namespace akroa::app
