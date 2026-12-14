// SPDX-License-Identifier: MIT
#pragma once

/// Evaluates an expression yielding a Result and, when it holds an error,
/// returns that error from the enclosing function. Private to storage: it
/// keeps "do these five statements, stop at the first failure" readable.
#define AKROA_TRY(expression)                                                                      \
    do {                                                                                           \
        if (auto akroaTried = (expression); !akroaTried)                                           \
            return akroaTried.error();                                                             \
    } while (false)
