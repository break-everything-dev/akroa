// SPDX-License-Identifier: GPL-3.0-or-later
#include "CatalogBackend.h"

#include "AppContext.h"
#include "SettingsStore.h"

#include <dogear/catalog/LibriVoxProvider.h>

#include <QJSEngine>
#include <QPointer>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace dogear::app {

CatalogBackend::CatalogBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_providers(new RoleListModel({"providerId", "name", "summary", "homepageUrl", "canSearch",
                                     "canStream", "canDownload", "searchHint"},
                                    this))
{
    using catalog::CatalogCapability;
    const auto caps = context.libriVox().capabilities();
    m_providers->setRows({{{u"providerId"_s, QString(catalog::providerid::LibriVox)},
                           {u"name"_s, u"LibriVox"_s},
                           {u"summary"_s, tr("Free public-domain audiobooks read by volunteers")},
                           {u"homepageUrl"_s, u"https://librivox.org/"_s},
                           {u"canSearch"_s, caps.testFlag(CatalogCapability::TitlePrefixSearch)},
                           {u"canStream"_s, caps.testFlag(CatalogCapability::Streaming)},
                           {u"canDownload"_s, caps.testFlag(CatalogCapability::WholeBookArchive)},
                           {u"searchHint"_s,
                            tr("LibriVox finds titles by their first words and "
                               "authors by surname.")}}});
    connect(&context.settings(), &SettingsStore::changed, this, [this](const QString &key) {
        if (key == "privacy/offlineMode"_L1)
            Q_EMIT onlineChanged();
    });
}

CatalogBackend *CatalogBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    CatalogBackend *self = context ? context->catalogBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

bool CatalogBackend::online() const
{
    return !m_context.settings().value(u"privacy/offlineMode"_s).toBool();
}

catalog::CatalogProvider *CatalogBackend::provider(const QString &id) const
{
    if (id.isEmpty() || id == catalog::providerid::LibriVox)
        return &m_context.libriVox();
    return nullptr;
}

void CatalogBackend::fetchBook(const QString &providerId, const QString &bookKey, QObject *context,
                               BookCallback done)
{
    const QString key = providerId + u'/' + bookKey;
    auto later = [context, done](Result<catalog::CatalogBook> result) {
        QTimer::singleShot(0, context, [done, result]() { done(result); });
    };
    if (const auto cached = m_details.constFind(key); cached != m_details.constEnd()) {
        later(*cached);
        return;
    }
    catalog::CatalogProvider *p = provider(providerId);
    if (!p || !online()) {
        later(makeError(p ? ErrorCode::Network : ErrorCode::NotFound, u"catalogue unavailable"_s));
        return;
    }
    p->bookDetail(bookKey, this,
                  [this, key, guard = QPointer<QObject>(context),
                   done](const Result<catalog::CatalogBook> &b) {
                      if (b)
                          m_details.insert(key, b.value());
                      if (guard)
                          done(b);
                  });
}

QString CatalogBackend::errorText(const Error &error)
{
    switch (error.code) {
    case ErrorCode::Network:
    case ErrorCode::Timeout:
        return tr("The catalogue cannot be reached. Check your connection.");
    case ErrorCode::Unsupported:
        return tr("This catalogue cannot search that way.");
    case ErrorCode::NotFound:
        return tr("The catalogue does not know this book.");
    case ErrorCode::Cancelled:
        return {};
    default:
        return tr("The catalogue answered with something Dogear did not understand.");
    }
}

} // namespace dogear::app
