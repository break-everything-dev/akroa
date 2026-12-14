// SPDX-License-Identifier: MIT
#pragma once

#include <dogear/platform/FolderPicker.h>

#include <QHash>

namespace dogear::platform::android {

/// FolderPicker on ACTION_OPEN_DOCUMENT_TREE (PickerActivity.java, a
/// translucent activity that shows the system picker, takes the persistable
/// grant and reports the tree URI). Uses no private Qt API. One instance
/// per process.
class AndroidFolderPicker final : public FolderPicker
{
    Q_OBJECT

public:
    explicit AndroidFolderPicker(QObject *parent = nullptr);
    ~AndroidFolderPicker() override;

    void pick(const QString &purpose, Access access) override;

    /// From PickerActivity, queued to the GUI thread. Empty @p uri: cancelled.
    void finish(int request, const QString &uri);

private:
    QHash<int, QString> m_pending; ///< request id -> purpose
    int m_nextRequest = 1;
};

} // namespace dogear::platform::android
