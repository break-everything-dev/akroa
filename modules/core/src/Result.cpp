// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Result.h>

namespace dogear {

namespace {

const char *codeName(ErrorCode code)
{
    switch (code) {
    case ErrorCode::Unknown:
        return "Unknown";
    case ErrorCode::NotFound:
        return "NotFound";
    case ErrorCode::InvalidArgument:
        return "InvalidArgument";
    case ErrorCode::Io:
        return "Io";
    case ErrorCode::PermissionDenied:
        return "PermissionDenied";
    case ErrorCode::Unsupported:
        return "Unsupported";
    case ErrorCode::Corrupt:
        return "Corrupt";
    case ErrorCode::Parse:
        return "Parse";
    case ErrorCode::Database:
        return "Database";
    case ErrorCode::Network:
        return "Network";
    case ErrorCode::Timeout:
        return "Timeout";
    case ErrorCode::Cancelled:
        return "Cancelled";
    case ErrorCode::Conflict:
        return "Conflict";
    }
    return "Unknown";
}

} // namespace

QDebug operator<<(QDebug debug, ErrorCode code)
{
    return debug << codeName(code);
}

QDebug operator<<(QDebug debug, const Error &error)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "Error(" << codeName(error.code) << ": " << error.message << ')';
    return debug;
}

} // namespace dogear
