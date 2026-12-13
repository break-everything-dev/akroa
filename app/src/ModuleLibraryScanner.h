// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "LibraryScanner.h"

#include <dogear/library/LibraryConfig.h>

#include <memory>

namespace dogear {
class Clock;
class FileAccess;
namespace storage {
class Database;
}
namespace library {
class CoverStore;
class LibraryScanner;
} // namespace library
} // namespace dogear

namespace dogear::app {

/// LibraryScanner on the `library` module (grouping, tags, sidecars, covers,
/// relocation-invariant identity; docs/handoff/library.md). Translates its
/// progress and summary into the app's terms. @p files, @p database,
/// @p covers and @p clock must outlive it; the destructor cancels and joins.
class ModuleLibraryScanner final : public LibraryScanner
{
    Q_OBJECT

public:
    ModuleLibraryScanner(const FileAccess &files, storage::Database &database,
                         library::CoverStore &covers, library::LibraryConfig config,
                         const Clock &clock, QObject *parent = nullptr);
    ~ModuleLibraryScanner() override;

    void start(const QList<LibraryRootId> &roots = {}, bool force = false) override;
    void cancel() override;
    [[nodiscard]] bool isRunning() const override;

private:
    std::unique_ptr<library::LibraryScanner> m_scanner;
};

} // namespace dogear::app
