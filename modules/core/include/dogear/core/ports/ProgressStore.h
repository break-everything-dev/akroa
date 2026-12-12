// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Progress.h>
#include <dogear/core/Result.h>

#include <optional>

namespace dogear {

/// Durable storage for listening progress and history.
///
/// save() must be durable when it returns: after a crash, a kill or the
/// battery dying, the last saved position is what the listener resumes from
/// (OB-5). Implementations must be cheap enough to call every few seconds.
class ProgressStore
{
public:
    virtual ~ProgressStore() = default;

    /// Progress for @p bookId, or nullopt when the book was never opened.
    [[nodiscard]] virtual Result<std::optional<Progress>> load(BookId bookId) const = 0;

    [[nodiscard]] virtual Result<void> save(const Progress &progress) = 0;

    [[nodiscard]] virtual Result<void> appendEvent(const ListeningEvent &event) = 0;
};

} // namespace dogear
