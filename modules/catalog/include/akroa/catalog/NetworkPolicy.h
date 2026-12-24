// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Result.h>

#include <QStringList>
#include <QUrl>

#include <atomic>

namespace akroa::catalog {

/// The one place that decides whether Akroa may open a network connection:
/// offline mode is off, the server is one of the services the app names, and
/// the connection is encrypted. Catalogue answers, cover images, downloads and
/// audio streams all ask here, so an address inside a server's answer cannot
/// send the app anywhere else.
///
/// **Thread-safe**: the hosts never change and the switch is atomic (cover
/// images are requested from QML's image threads).
class NetworkPolicy
{
public:
    struct Rules {
        /// Registrable domains; their sub-domains are included.
        QStringList hosts = servedHosts();
        /// False only in tests against a local server.
        bool requireHttps = true;
    };

    /// LibriVox (catalogue), the Internet Archive (audio, covers, downloads)
    /// and Wikidata (author links).
    [[nodiscard]] static QStringList servedHosts();

    NetworkPolicy();
    explicit NetworkPolicy(Rules rules);

    /// Offline mode (privacy/offlineMode) turns every request off.
    void setOnline(bool online) noexcept { m_online.store(online); }
    [[nodiscard]] bool isOnline() const noexcept { return m_online.load(); }

    /// ok() when @p url may be requested now. `Network` in offline mode,
    /// `PermissionDenied` for another server or an unencrypted address.
    [[nodiscard]] Result<void> check(const QUrl &url) const;

    /// @p url with http upgraded to https, or an empty URL when it points to
    /// a server outside the list. Independent of offline mode.
    [[nodiscard]] QUrl secured(const QUrl &url) const;

private:
    Rules m_rules;
    std::atomic_bool m_online{true};
};

/// NetworkPolicy::secured() with the default rules: what the catalogue stores
/// for an address found in a server's answer.
[[nodiscard]] QUrl servedUrl(const QUrl &url);

} // namespace akroa::catalog
