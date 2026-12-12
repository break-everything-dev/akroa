# Contributing to Dogear

Whoever you are — the next maintainer, a drive-by fixer, or an agent picking
up a task — these are the rules the codebase is kept to. They are short on
purpose. When in doubt, optimise for the person reading the code a year from
now.

Start with [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Build, test, run

```sh
cmake --preset dev            # Debug, tests on, warnings are errors
cmake --build --preset dev
ctest --preset dev            # headless; network tests are excluded
```

One module on its own: `cmake -S . -B build-storage -DDOGEAR_MODULES="storage"`.
Sanitizers: `cmake --preset asan`.

## Definition of done

A change is done when all of these are true:

1. It builds with **zero warnings** under the `dev` preset.
2. New behaviour has tests; fixed bugs have a test that failed before the fix.
3. `ctest --preset dev` passes.
4. Public headers are documented (what, not how; units; ownership; threading).
5. No module boundary was crossed that `docs/ARCHITECTURE.md` does not allow.
6. Nothing writes to user media. Ever. (OB-14)
7. `clang-format` has been run on changed C++; `qmllint` is clean on changed QML.

## C++ rules

We follow the [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/)
and Qt's own conventions where they differ. The points that matter most here:

**Language and types**
- C++20. No compiler extensions. No exceptions across module boundaries:
  return `dogear::Result<T>` and check it.
- Everything lives in `namespace dogear` (sub-namespaces per module are fine:
  `dogear::storage`).
- Prefer value types and `const`. Mark single-argument constructors
  `explicit`, overrides `override`, results that must be checked
  `[[nodiscard]]`.
- No raw owning pointers. `std::unique_ptr` for ownership, `QObject` parents
  for object trees, references or raw pointers only for non-owning access.
- Time is `qint64` milliseconds with an `Ms` suffix, or `QDateTime` in UTC.
  Sizes are `qint64` bytes with a `Bytes` suffix.
- Locations are `QUrl`, never path strings (Android uses `content://`).
- Strings: `QStringLiteral("…")` or `u"…"_s`; `QLatin1StringView` for
  comparisons. Implicit conversions from `char*` are disabled project-wide.
  User-visible strings go through `tr()` / `qsTr()`.
- No magic numbers: name constants and say what unit they are in.

**Qt**
- `Q_SIGNALS` / `Q_SLOTS` / `Q_EMIT` spelling. Connect with member-function
  pointers, never string-based `SIGNAL()`/`SLOT()`.
- Do not block the GUI thread (see the threading rules in the architecture
  document).
- Classes exposed to QML are registered declaratively (`QML_ELEMENT`,
  `QML_SINGLETON`), not through context properties.
- Guard anything newer than Qt 6.4 with `QT_VERSION_CHECK` and provide the
  fallback.

**Structure**
- A module's public API is `modules/<m>/include/dogear/<m>/`. Everything
  else is private and may change freely.
- One class per header, header named after the class. Keep headers light:
  forward-declare, use the pimpl idiom when a public class would otherwise
  leak a third-party header (TagLib, libarchive, SQLite).
- Functions do one thing. If a function needs a comment to explain its
  sections, it wants to be several functions.
- Comments explain *why*. The code says *what*.

**Formatting and naming** (enforced by `.clang-format` / `.clang-tidy`)
- Types `PascalCase`; functions and variables `camelCase`; members `m_name`;
  constants `PascalCase`; enumerators `PascalCase` in `enum class`.
- Getters have no `get` prefix (`title()`, `setTitle()`), booleans read as
  questions (`isValid()`, `hasCover()`).
- 4 spaces, 100 columns.

## QML rules

- QML is presentation only. No business logic, no persistence, no network in
  QML or JavaScript; that belongs behind `Dogear.Backend`.
- Colours, spacing, radii, type sizes and durations come from the design
  tokens (`Theme`). No literals in screens.
- Components declare `required property` inputs and emit signals; they do
  not reach into parents or siblings by id.
- Layouts adapt through the size classes in the design system, never through
  `Qt.platform.os` checks.
- Every interactive control is reachable by keyboard, has an accessible name
  and a touch target of at least 48×48 dp.
- Must load on Qt 6.4 (see the architecture document, §7).

## Tests

- Qt Test. Name tests for the behaviour: `resumesInTheSameTrackAfterFilesWereMoved`.
- Tests are deterministic: inject `Clock`, use `QTemporaryDir`, never sleep
  for timing, never touch the network (tests that must are labelled `network`
  and excluded by default).
- Use the shared fixtures in `tests/fixtures`; regenerate audio with
  `tools/make-test-media.sh` rather than adding large binaries.

## Commits

- Small, focused commits with an imperative subject line of 72 characters or
  fewer ("Add sampled fingerprint for archive entries"). The body says why.
- Never commit secrets, personal media, machine-specific paths or anything
  that identifies a person or their computer.

## Dependencies

Adding a third-party dependency needs an entry in `docs/DECISIONS.md`:
what it is for, licence, why not Qt, and how it builds on Android, Linux and
Windows.
