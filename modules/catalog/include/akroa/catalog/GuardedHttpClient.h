// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/catalog/HttpClient.h>
#include <akroa/catalog/NetworkPolicy.h>

#include <memory>

namespace akroa::catalog {

/// An HttpClient that asks the NetworkPolicy before every request. An http
/// address of a served host is upgraded to https. A refused request never
/// reaches the wrapped client; its reply fails with the policy's error,
/// asynchronously like any other failure.
///
/// @p policy must outlive this object. Thread-confined like the wrapped client.
class GuardedHttpClient final : public HttpClient
{
public:
    GuardedHttpClient(std::unique_ptr<HttpClient> client, const NetworkPolicy &policy);
    ~GuardedHttpClient() override;

    [[nodiscard]] std::unique_ptr<HttpReply> get(const HttpRequest &request) override;

private:
    std::unique_ptr<HttpClient> m_client;
    const NetworkPolicy &m_policy;
};

} // namespace akroa::catalog
