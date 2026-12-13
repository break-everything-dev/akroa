// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Result.h>

#include <QList>
#include <QString>

#include <functional>

class QObject;

namespace dogear::catalog {

/// A source of free audiobooks (research §4).
///
/// Asynchronous. Every call returns at once with a RequestId; its callback
/// runs exactly once, later, through the event loop of @p context's thread,
/// and never once @p context has been destroyed (so pass the object that
/// owns the callback's captures; it must not be null). cancel() makes the
/// callback run with ErrorCode::Cancelled. Providers are thread-confined.
class CatalogProvider
{
public:
    using PageCallback = std::function<void(const Result<CatalogPage> &)>;
    using BookCallback = std::function<void(const Result<CatalogBook> &)>;
    using ArtefactsCallback = std::function<void(const Result<QList<CatalogArtefact>> &)>;

    virtual ~CatalogProvider() = default;

    /// A providerid constant.
    [[nodiscard]] virtual QString id() const = 0;
    [[nodiscard]] virtual CatalogCapabilities capabilities() const = 0;

    /// Search or browse. A kind without its capability fails with
    /// ErrorCode::Unsupported. An empty page is a normal result.
    virtual RequestId search(const CatalogQuery &query, QObject *context, PageCallback done) = 0;
    /// The full record, sections with stream URLs included. Unknown or
    /// unfinished books fail with ErrorCode::NotFound.
    virtual RequestId bookDetail(const QString &bookId, QObject *context, BookCallback done) = 0;
    /// Downloadable artefacts of @p book (from search or detail), best
    /// first. May take a second network call.
    virtual RequestId downloadArtefacts(const CatalogBook &book, QObject *context,
                                        ArtefactsCallback done) = 0;
    /// Cancels a running request; unknown ids are ignored.
    virtual void cancel(RequestId request) = 0;
};

} // namespace dogear::catalog
