// SPDX-License-Identifier: MIT
#include <akroa/catalog/GuardedHttpClient.h>

#include "Logging.h"

namespace akroa::catalog {

namespace {

class RefusedReply final : public HttpReply
{
public:
    explicit RefusedReply(const Error &error)
    {
        QMetaObject::invokeMethod(this, [this, error]() { finish(error); }, Qt::QueuedConnection);
    }

protected:
    void abortTransfer() override { }
};

} // namespace

GuardedHttpClient::GuardedHttpClient(std::unique_ptr<HttpClient> client,
                                     const NetworkPolicy &policy)
    : m_client(std::move(client))
    , m_policy(policy)
{
}

GuardedHttpClient::~GuardedHttpClient() = default;

std::unique_ptr<HttpReply> GuardedHttpClient::get(const HttpRequest &request)
{
    HttpRequest checked = request;
    if (const QUrl secured = m_policy.secured(request.url); !secured.isEmpty())
        checked.url = secured;
    if (const Result<void> allowed = m_policy.check(checked.url); !allowed) {
        qCInfo(lcCatalog) << "request refused:" << allowed.error().message;
        return std::make_unique<RefusedReply>(allowed.error());
    }
    return m_client->get(checked);
}

} // namespace akroa::catalog
