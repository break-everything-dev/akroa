// SPDX-License-Identifier: MIT
#include "ContentFileAccess.h"

#include "../ContentUrls.h"
#include "SafDocuments.h"

namespace dogear::platform::android {

bool ContentFileAccess::canHandle(const QUrl &url) const
{
    return isContentUrl(url);
}

Result<QList<FileEntry>> ContentFileAccess::list(const QUrl &directory) const
{
    return SafDocuments::list(directory);
}

Result<FileEntry> ContentFileAccess::stat(const QUrl &url) const
{
    return SafDocuments::stat(url);
}

Result<std::unique_ptr<QIODevice>> ContentFileAccess::openRead(const QUrl &file) const
{
    return SafDocuments::openRead(file);
}

} // namespace dogear::platform::android
