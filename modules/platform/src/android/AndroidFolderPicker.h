// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/platform/FolderPicker.h>

#include <QHash>

namespace akroa::platform::android {

/// FolderPicker on ACTION_OPEN_DOCUMENT_TREE and ACTION_OPEN_DOCUMENT
/// (PickerActivity.java, a translucent activity that shows the system picker,
/// takes the persistable grant and reports the URI). Uses no private Qt API. One instance
/// per process.
class AndroidFolderPicker final : public FolderPicker
{
    Q_OBJECT

public:
    explicit AndroidFolderPicker(QObject *parent = nullptr);
    ~AndroidFolderPicker() override;

    void pick(const QString &purpose, Access access) override;
    void pickFile(const QString &purpose) override;
    [[nodiscard]] bool isBusy() const override { return !m_pending.isEmpty(); }

    /// From PickerActivity, queued to the GUI thread. Empty @p uri: cancelled.
    void finish(int request, const QString &uri);

private:
    void start(const QString &purpose, bool writable, bool file);

    QHash<int, QString> m_pending; ///< request id -> purpose
    int m_nextRequest = 1;
};

} // namespace akroa::platform::android
