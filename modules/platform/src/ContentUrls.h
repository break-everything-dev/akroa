// SPDX-License-Identifier: MIT
#pragma once

#include <QString>
#include <QUrl>

namespace dogear::platform {

/// Android content:// URIs crossing between Java and Qt.
///
/// Document ids are percent-encoded inside the path ("primary%3ABooks%2F01.mp3");
/// a decoded %2F would split the id, so URIs travel fully encoded both ways.

/// True for content:// URLs.
[[nodiscard]] bool isContentUrl(const QUrl &url);

/// The string to hand to android.net.Uri.parse().
[[nodiscard]] QString toAndroidUri(const QUrl &url);

/// A URI string from Android (Uri.toString()) as a QUrl. Invalid input
/// gives an invalid QUrl.
[[nodiscard]] QUrl fromAndroidUri(const QString &uri);

} // namespace dogear::platform
