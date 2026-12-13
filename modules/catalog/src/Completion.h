// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QMetaObject>
#include <QObject>
#include <QPointer>

#include <functional>
#include <utility>

namespace dogear::catalog {

/// Delivers a result to a caller's callback: always through the event loop
/// of the context's thread, never once the context is gone.
template <typename T>
class Completion
{
public:
    using Callback = std::function<void(const Result<T> &)>;

    Completion(QObject *context, Callback callback)
        : m_context(context)
        , m_callback(std::move(callback))
    {
    }

    void operator()(Result<T> result) const
    {
        if (!m_context || !m_callback)
            return;
        QMetaObject::invokeMethod(
            m_context.data(),
            [callback = m_callback, value = std::move(result)] { callback(value); },
            Qt::QueuedConnection);
    }

private:
    QPointer<QObject> m_context;
    Callback m_callback;
};

} // namespace dogear::catalog
