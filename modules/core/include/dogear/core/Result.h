// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDebug>
#include <QString>

#include <optional>
#include <utility>
#include <variant>

namespace dogear {

/// Broad failure categories. Callers branch on the code; the message is for
/// logs and, where it makes sense, for the user.
enum class ErrorCode {
    Unknown,
    NotFound,
    InvalidArgument,
    Io,
    PermissionDenied,
    Unsupported,
    Corrupt,
    Parse,
    Database,
    Network,
    Timeout,
    Cancelled,
    Conflict,
};

struct Error {
    ErrorCode code = ErrorCode::Unknown;
    QString message;

    friend bool operator==(const Error &, const Error &) = default;
};

[[nodiscard]] inline Error makeError(ErrorCode code, QString message)
{
    return Error{code, std::move(message)};
}

QDebug operator<<(QDebug debug, ErrorCode code);
QDebug operator<<(QDebug debug, const Error &error);

/// Value-or-error return type. Dogear does not throw across module
/// boundaries: every fallible operation returns a Result.
///
///     Result<Book> book = repository.find(id);
///     if (!book)
///         return book.error();
///     use(book.value());
template <typename T>
class [[nodiscard]] Result
{
public:
    // Implicit on purpose so `return value;` and `return error;` both work.
    Result(T value)
        : m_data(std::in_place_index<0>, std::move(value))
    {
    } // NOLINT(google-explicit-constructor)
    Result(Error error)
        : m_data(std::in_place_index<1>, std::move(error))
    {
    } // NOLINT(google-explicit-constructor)

    [[nodiscard]] bool ok() const noexcept { return m_data.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] T &value() &
    {
        Q_ASSERT(ok());
        return std::get<0>(m_data);
    }
    [[nodiscard]] const T &value() const &
    {
        Q_ASSERT(ok());
        return std::get<0>(m_data);
    }
    [[nodiscard]] T &&value() &&
    {
        Q_ASSERT(ok());
        return std::get<0>(std::move(m_data));
    }

    [[nodiscard]] T *operator->() { return &value(); }
    [[nodiscard]] const T *operator->() const { return &value(); }

    /// The value, or @p fallback when this holds an error.
    [[nodiscard]] T valueOr(T fallback) const &
    {
        return ok() ? std::get<0>(m_data) : std::move(fallback);
    }

    [[nodiscard]] const Error &error() const
    {
        Q_ASSERT(!ok());
        return std::get<1>(m_data);
    }

private:
    std::variant<T, Error> m_data;
};

template <>
class [[nodiscard]] Result<void>
{
public:
    Result() = default;
    Result(Error error)
        : m_error(std::move(error))
    {
    } // NOLINT(google-explicit-constructor)

    [[nodiscard]] bool ok() const noexcept { return !m_error.has_value(); }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] const Error &error() const
    {
        Q_ASSERT(!ok());
        return *m_error;
    }

private:
    std::optional<Error> m_error;
};

/// Success value for functions returning Result<void>.
[[nodiscard]] inline Result<void> ok()
{
    return {};
}

} // namespace dogear
