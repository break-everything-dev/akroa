// SPDX-License-Identifier: MIT
#include <dogear/platform/Platform.h>

#include <dogear/core/ports/FileAccess.h>
#include <dogear/core/ports/MediaSession.h>
#include <dogear/platform/FolderPicker.h>
#include <dogear/platform/NetworkMonitor.h>

#if defined(Q_OS_ANDROID)
#include "android/AndroidFolderPicker.h"
#include "android/AndroidMediaSession.h"
#include "android/AndroidNetworkMonitor.h"
#include "android/ContentFileAccess.h"
#endif

namespace dogear::platform {

std::unique_ptr<MediaSession> createMediaSession(QObject *parent)
{
#if defined(Q_OS_ANDROID)
    return std::make_unique<android::AndroidMediaSession>(parent);
#else
    return std::make_unique<NullMediaSession>(parent);
#endif
}

bool hasSystemMediaControls()
{
#if defined(Q_OS_ANDROID)
    return true;
#else
    return false;
#endif
}

std::unique_ptr<FileAccess> createDocumentFileAccess()
{
#if defined(Q_OS_ANDROID)
    return std::make_unique<android::ContentFileAccess>();
#else
    return nullptr;
#endif
}

std::unique_ptr<FolderPicker> createFolderPicker(QObject *parent)
{
#if defined(Q_OS_ANDROID)
    return std::make_unique<android::AndroidFolderPicker>(parent);
#else
    Q_UNUSED(parent)
    return nullptr;
#endif
}

std::unique_ptr<NetworkMonitor> createNetworkMonitor(QObject *parent)
{
#if defined(Q_OS_ANDROID)
    return std::make_unique<android::AndroidNetworkMonitor>(parent);
#else
    return std::make_unique<NetworkMonitor>(parent);
#endif
}

} // namespace dogear::platform
