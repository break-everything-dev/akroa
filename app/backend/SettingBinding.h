// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

namespace dogear::app {

class SettingsStore;

/// Instantiable QML type `Setting { key: "playback/skipBackSeconds" }`:
/// one setting as bindable properties. Assigning `value` writes through
/// (validated); a refused value snaps back to the stored one.
class SettingBinding : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Setting)

    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QVariant defaultValue READ defaultValue NOTIFY keyChanged)
    Q_PROPERTY(bool isDefault READ isDefault NOTIFY valueChanged)

public:
    explicit SettingBinding(QObject *parent = nullptr);

    [[nodiscard]] QString key() const { return m_key; }
    void setKey(const QString &key);
    [[nodiscard]] QVariant value() const { return m_value; }
    void setValue(const QVariant &value);
    [[nodiscard]] QVariant defaultValue() const;
    [[nodiscard]] bool isDefault() const;

Q_SIGNALS:
    void keyChanged();
    void valueChanged();

private:
    void pull();
    void onChanged(const QString &key, const QVariant &value);

    QPointer<SettingsStore> m_store;
    QString m_key;
    QVariant m_value;
};

} // namespace dogear::app
