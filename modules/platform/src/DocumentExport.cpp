// SPDX-License-Identifier: MIT
#include <dogear/platform/DocumentExport.h>

#include "ContentUrls.h"

#if defined(Q_OS_ANDROID)
#include "android/SafDocuments.h"
#endif

using namespace Qt::StringLiterals;

namespace dogear::platform {

bool DocumentExport::canExportTo(const QUrl &folder)
{
#if defined(Q_OS_ANDROID)
    return isContentUrl(folder);
#else
    Q_UNUSED(folder)
    return false;
#endif
}

Result<DocumentExport::Created>
DocumentExport::create(const QUrl &folder, const QString &displayName, const QString &mimeType)
{
#if defined(Q_OS_ANDROID)
    if (!canExportTo(folder))
        return makeError(ErrorCode::Unsupported, u"not a document folder"_s);
    auto document = android::SafDocuments::create(folder, displayName, mimeType);
    if (!document)
        return document.error();
    auto device = android::SafDocuments::openWrite(document.value());
    if (!device) {
        (void)android::SafDocuments::remove(document.value());
        return device.error();
    }
    return Created{document.value(), std::move(device).value()};
#else
    Q_UNUSED(folder)
    Q_UNUSED(displayName)
    Q_UNUSED(mimeType)
    return makeError(ErrorCode::Unsupported, u"exports go to local folders on this platform"_s);
#endif
}

Result<void> DocumentExport::removeCreated(const QUrl &document)
{
#if defined(Q_OS_ANDROID)
    return android::SafDocuments::remove(document);
#else
    Q_UNUSED(document)
    return makeError(ErrorCode::Unsupported, u"no document provider on this platform"_s);
#endif
}

} // namespace dogear::platform
