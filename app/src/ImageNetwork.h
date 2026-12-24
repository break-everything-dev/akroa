// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/catalog/GuardedNetworkAccessManager.h>

#include <QQmlNetworkAccessManagerFactory>

namespace akroa::app {

/// What QML loads by itself (cover images from the catalogue) goes through
/// the same NetworkPolicy as every other request. Install it on every engine
/// that shows Akroa's pages; it must outlive the engine. Called from QML's
/// threads.
class ImageNetwork final : public QQmlNetworkAccessManagerFactory
{
public:
    explicit ImageNetwork(const catalog::NetworkPolicy &policy)
        : m_policy(policy)
    {
    }

    QNetworkAccessManager *create(QObject *parent) override
    {
        return new catalog::GuardedNetworkAccessManager(m_policy, parent);
    }

private:
    const catalog::NetworkPolicy &m_policy;
};

} // namespace akroa::app
