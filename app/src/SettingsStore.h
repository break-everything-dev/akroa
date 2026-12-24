// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Result.h>

#include <QHash>
#include <QObject>
#include <QVariant>

#include <memory>

class QSettings;

namespace akroa::app {

/// The user's settings (ADR-015): the tree, types, ranges and defaults come
/// from `app/settings/settings-schema.json`; values are kept in a QSettings.
///
/// Every write is validated against the schema (type, range, choices,
/// length). Values read back from storage are converted to the schema type,
/// so an INI file's strings come back as numbers and booleans. A stored
/// value that no longer validates (schema changed, file edited) reads as the
/// default. A value equal to the default is not stored, so isDefault() means
/// "follows the default".
///
/// Also keeps a few values that are not user settings but belong in the same
/// file (window geometry, first run): uiState() / setUiState().
///
/// Thread-confined (GUI thread).
class SettingsStore : public QObject
{
    Q_OBJECT

public:
    /// @p schemaJson is the schema document; @p storage keeps the values.
    /// `Parse` when the schema is not valid JSON or has no categories.
    [[nodiscard]] static Result<std::unique_ptr<SettingsStore>>
    create(const QByteArray &schemaJson, std::unique_ptr<QSettings> storage,
           QObject *parent = nullptr);
    /// The schema compiled into the application (resource).
    [[nodiscard]] static QByteArray bundledSchema();

    ~SettingsStore() override;

    /// The parsed schema tree (categories → groups → settings), for the UI.
    [[nodiscard]] const QVariantMap &schema() const { return m_schema; }
    /// Keys of every setting that stores a value (actions excluded).
    [[nodiscard]] QStringList keys() const;
    [[nodiscard]] bool contains(const QString &key) const;
    /// The schema entry of @p key, or an empty map.
    [[nodiscard]] QVariantMap meta(const QString &key) const;

    /// Current value, typed as the schema says; invalid QVariant for unknown keys.
    [[nodiscard]] QVariant value(const QString &key) const;
    [[nodiscard]] QVariant defaultValue(const QString &key) const;
    [[nodiscard]] bool isDefault(const QString &key) const;
    /// Key → value of every setting that does not follow its default.
    [[nodiscard]] QVariantMap changedValues() const;

    /// Validates and stores. `NotFound` for an unknown key, `InvalidArgument`
    /// for a value the schema does not allow; nothing changes then.
    [[nodiscard]] Result<void> setValue(const QString &key, const QVariant &value);
    void reset(const QString &key);
    void resetAll();

    /// @p value converted to the schema type of @p key, or the reason it is refused.
    [[nodiscard]] Result<QVariant> validate(const QString &key, const QVariant &value) const;

    [[nodiscard]] QVariant uiState(const QString &name, const QVariant &fallback = {}) const;
    void setUiState(const QString &name, const QVariant &value);

    /// Writes pending changes to disk.
    void sync();

Q_SIGNALS:
    /// @p value is the new effective value (the default after a reset).
    void changed(const QString &key, const QVariant &value);

private:
    SettingsStore(std::unique_ptr<QSettings> storage, QObject *parent);
    void indexCategory(const QVariantMap &category);
    [[nodiscard]] QString storageKey(const QString &key) const;

    std::unique_ptr<QSettings> m_storage;
    QVariantMap m_schema;
    QHash<QString, QVariantMap> m_index;
    QStringList m_order;
};

} // namespace akroa::app
