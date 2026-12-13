// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/CompositeFileAccess.h>

namespace dogear::containers {

namespace {

Error noBackend(const QUrl &url)
{
    return makeError(ErrorCode::Unsupported,
                     QStringLiteral("No file access for URL scheme '%1'").arg(url.scheme()));
}

} // namespace

void CompositeFileAccess::add(const FileAccess &backend)
{
    m_backends.push_back(&backend);
}

void CompositeFileAccess::add(std::unique_ptr<FileAccess> backend)
{
    if (!backend)
        return;
    m_backends.push_back(backend.get());
    m_owned.push_back(std::move(backend));
}

const FileAccess *CompositeFileAccess::backendFor(const QUrl &url) const
{
    for (const FileAccess *backend : m_backends) {
        if (backend->canHandle(url))
            return backend;
    }
    return nullptr;
}

bool CompositeFileAccess::canHandle(const QUrl &url) const
{
    return backendFor(url) != nullptr;
}

Result<QList<FileEntry>> CompositeFileAccess::list(const QUrl &directory) const
{
    const FileAccess *backend = backendFor(directory);
    if (!backend)
        return noBackend(directory);
    return backend->list(directory);
}

Result<FileEntry> CompositeFileAccess::stat(const QUrl &url) const
{
    const FileAccess *backend = backendFor(url);
    if (!backend)
        return noBackend(url);
    return backend->stat(url);
}

Result<std::unique_ptr<QIODevice>> CompositeFileAccess::openRead(const QUrl &file) const
{
    const FileAccess *backend = backendFor(file);
    if (!backend)
        return noBackend(file);
    return backend->openRead(file);
}

} // namespace dogear::containers
