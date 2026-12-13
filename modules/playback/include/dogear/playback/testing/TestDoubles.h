// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Test doubles for the ports the playback module uses. Header-only so that
// the app's and other modules' tests can reuse them.

#include <dogear/core/ports/Clock.h>
#include <dogear/core/ports/MediaOpener.h>
#include <dogear/core/ports/ProgressStore.h>

#include <QFile>
#include <QHash>
#include <QList>
#include <QTimeZone>

namespace dogear::playback::testing {

/// A clock that only moves when the test moves it.
class ManualClock final : public Clock
{
public:
    /// Starts at 2026-01-01T12:00:00Z.
    ManualClock()
        : m_now(QDateTime::fromMSecsSinceEpoch(StartMsSinceEpoch, QTimeZone::utc()))
    {
    }

    [[nodiscard]] QDateTime nowUtc() const override { return m_now; }
    void advanceMs(qint64 milliseconds) { m_now = m_now.addMSecs(milliseconds); }

private:
    static constexpr qint64 StartMsSinceEpoch = 1'767'268'800'000LL;
    QDateTime m_now;
};

/// ProgressStore that keeps everything in memory and can be told to fail.
class InMemoryProgressStore final : public ProgressStore
{
public:
    [[nodiscard]] Result<std::optional<Progress>> load(BookId bookId) const override
    {
        if (failLoads)
            return makeError(ErrorCode::Database, QStringLiteral("load failed (test)"));
        const auto found = m_progress.constFind(bookId.value());
        if (found == m_progress.cend())
            return std::optional<Progress>{};
        return std::optional<Progress>{*found};
    }

    [[nodiscard]] Result<void> save(const Progress &progress) override
    {
        ++saveAttempts;
        if (failSaves)
            return makeError(ErrorCode::Database, QStringLiteral("save failed (test)"));
        m_progress.insert(progress.bookId.value(), progress);
        ++saveCount;
        return ok();
    }

    [[nodiscard]] Result<void> appendEvent(const ListeningEvent &event) override
    {
        if (failSaves)
            return makeError(ErrorCode::Database, QStringLiteral("append failed (test)"));
        events.append(event);
        return ok();
    }

    /// What a fresh process would read back.
    [[nodiscard]] std::optional<Progress> stored(BookId bookId) const
    {
        const auto found = m_progress.constFind(bookId.value());
        return found == m_progress.cend() ? std::optional<Progress>{}
                                          : std::optional<Progress>{*found};
    }
    void put(const Progress &progress) { m_progress.insert(progress.bookId.value(), progress); }

    [[nodiscard]] QList<ListeningEvent> eventsOfKind(ListeningEventKind kind) const
    {
        QList<ListeningEvent> matching;
        for (const ListeningEvent &event : events) {
            if (event.kind == kind)
                matching.append(event);
        }
        return matching;
    }

    bool failSaves = false;
    bool failLoads = false;
    int saveCount = 0;    ///< Successful saves.
    int saveAttempts = 0; ///< All saves, including failed ones.
    QList<ListeningEvent> events;

private:
    QHash<qint64, Progress> m_progress;
};

/// MediaOpener for plain local files. In DirectUrl mode the engine opens the
/// file itself; in Device mode every stream goes through open(), the way an
/// archive entry does.
class FileMediaOpener final : public MediaOpener
{
public:
    enum class Mode { DirectUrl, Device };

    explicit FileMediaOpener(Mode mode = Mode::DirectUrl)
        : m_mode(mode)
    {
    }

    [[nodiscard]] std::optional<QUrl> directUrl(const MediaLocator &locator) const override
    {
        if (m_mode == Mode::DirectUrl && !locator.isArchiveEntry())
            return locator.container;
        return std::nullopt;
    }

    [[nodiscard]] Result<std::unique_ptr<QIODevice>>
    open(const MediaLocator &locator) const override
    {
        ++openCount;
        // Test double only: production code never turns URLs into paths (ADR-006).
        auto file = std::make_unique<QFile>(locator.container.toLocalFile());
        if (!file->open(QIODevice::ReadOnly))
            return makeError(ErrorCode::NotFound, QStringLiteral("cannot open (test)"));
        return std::unique_ptr<QIODevice>(std::move(file));
    }

    mutable int openCount = 0;

private:
    Mode m_mode;
};

} // namespace dogear::playback::testing
