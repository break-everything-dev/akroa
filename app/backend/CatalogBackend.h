// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Result.h>

#include <QHash>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QJSEngine;
class QQmlEngine;

namespace dogear::catalog {
class CatalogProvider;
}

namespace dogear::app {

class AppContext;

/// QML singleton `Catalog`: the catalogue providers (LibriVox today) and
/// whether the app may go online. Also the shared, session-cached access to
/// book details for the catalogue types and the player (streaming).
class CatalogBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Catalog)
    QML_SINGLETON
    Q_PROPERTY(QVariant providers READ providersVariant CONSTANT)
    Q_PROPERTY(bool online READ online NOTIFY onlineChanged)

public:
    using BookCallback = std::function<void(const Result<catalog::CatalogBook> &)>;

    explicit CatalogBackend(AppContext &context, QObject *parent = nullptr);
    static CatalogBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] RoleListModel *providers() const { return m_providers; }
    [[nodiscard]] QVariant providersVariant() const
    {
        return QVariant::fromValue<QObject *>(providers());
    }
    /// False in offline mode (privacy/offlineMode): nothing is requested then.
    [[nodiscard]] bool online() const;
    /// The provider with @p id; an empty id means the default provider.
    [[nodiscard]] catalog::CatalogProvider *provider(const QString &id) const;

    /// Full details of a book; answered from the cache when it is there.
    /// @p done runs later on @p context's thread, never synchronously.
    void fetchBook(const QString &providerId, const QString &bookKey, QObject *context,
                   BookCallback done);

    /// A user-presentable sentence for a catalogue error.
    [[nodiscard]] static QString errorText(const Error &error);

Q_SIGNALS:
    void onlineChanged();

private:
    AppContext &m_context;
    RoleListModel *m_providers;
    QHash<QString, catalog::CatalogBook> m_details;
};

} // namespace dogear::app
