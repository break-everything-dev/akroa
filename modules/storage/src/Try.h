// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/// Evaluates an expression yielding a Result and, when it holds an error,
/// returns that error from the enclosing function. Private to storage: it
/// keeps "do these five statements, stop at the first failure" readable.
#define DOGEAR_TRY(expression)                                                                     \
    do {                                                                                           \
        if (auto dogearTried = (expression); !dogearTried)                                         \
            return dogearTried.error();                                                            \
    } while (false)
