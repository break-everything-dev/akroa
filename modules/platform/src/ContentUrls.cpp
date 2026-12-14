// SPDX-License-Identifier: MIT
#include "ContentUrls.h"

using namespace Qt::StringLiterals;

namespace dogear::platform {

bool isContentUrl(const QUrl &url)
{
    return url.scheme() == "content"_L1;
}

QString toAndroidUri(const QUrl &url)
{
    return url.toString(QUrl::FullyEncoded);
}

QUrl fromAndroidUri(const QString &uri)
{
    // StrictMode: Android's own URIs are already encoded; tolerant parsing
    // would re-encode a stray '%' and change the document id.
    QUrl url(uri, QUrl::StrictMode);
    return url.isValid() ? url : QUrl(uri, QUrl::TolerantMode);
}

} // namespace dogear::platform
