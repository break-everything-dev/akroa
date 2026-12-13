// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingBinding.h"

#include "AppContext.h"
#include "Logging.h"
#include "SettingsStore.h"

namespace dogear::app {

SettingBinding::SettingBinding(QObject *parent)
    : QObject(parent)
{
    if (AppContext *context = AppContext::current()) {
        m_store = &context->settings();
        connect(m_store, &SettingsStore::changed, this, &SettingBinding::onChanged);
    }
}

void SettingBinding::setKey(const QString &key)
{
    if (key == m_key)
        return;
    m_key = key;
    Q_EMIT keyChanged();
    pull();
}

void SettingBinding::setValue(const QVariant &value)
{
    if (!m_store || m_key.isEmpty()) {
        if (value != m_value) {
            m_value = value;
            Q_EMIT valueChanged();
        }
        return;
    }
    if (auto result = m_store->setValue(m_key, value); !result) {
        qCWarning(lcApp) << "Setting: refused" << result.error().message;
        Q_EMIT valueChanged(); // the bound control snaps back to m_value
    }
}

QVariant SettingBinding::defaultValue() const
{
    return m_store && !m_key.isEmpty() ? m_store->defaultValue(m_key) : QVariant();
}

bool SettingBinding::isDefault() const
{
    return !m_store || m_key.isEmpty() || m_store->isDefault(m_key);
}

void SettingBinding::pull()
{
    const QVariant v = m_store && !m_key.isEmpty() ? m_store->value(m_key) : QVariant();
    if (v == m_value && v.typeId() == m_value.typeId())
        return;
    m_value = v;
    Q_EMIT valueChanged();
}

void SettingBinding::onChanged(const QString &key, const QVariant &)
{
    if (key == m_key)
        pull();
}

} // namespace dogear::app
