// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Ui

// One calm, dismissible report of what the last scan could not add, with
// each name and reason (QA-8, LR-FRU-5). Nothing was changed or lost.
Card {
    id: banner

    readonly property var failures: UiState.scanFailures
    readonly property int shownCount: 4

    visible: failures.length > 0
    interactive: false
    color: Theme.surfaceAlt
    Accessible.role: Accessible.AlertMessage
    Accessible.name: title.text

    contentItem: RowLayout {
        spacing: Theme.spaceM
        Icon {
            Layout.alignment: Qt.AlignTop
            name: "error"
            color: Theme.warning
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs
            UiText {
                id: title
                Layout.fillWidth: true
                text: Format.plural(banner.failures.length, qsTr("%1 item could not be added"), qsTr("%1 items could not be added"))
                role: "bodyStrong"
                wrapMode: Text.Wrap
            }
            Repeater {
                model: banner.failures.slice(0, banner.shownCount)
                delegate: UiText {
                    required property var modelData
                    Layout.fillWidth: true
                    text: qsTr("%1: %2").arg(modelData.name).arg(modelData.reason)
                    role: "bodySmall"
                    wrapMode: Text.Wrap
                }
            }
            UiText {
                visible: banner.failures.length > banner.shownCount
                Layout.fillWidth: true
                text: qsTr("and %1 more").arg(banner.failures.length - banner.shownCount)
                role: "bodySmall"
                muted: true
            }
            UiText {
                Layout.fillWidth: true
                text: qsTr("Your other books and your listening history are unaffected.")
                role: "bodySmall"
                muted: true
                wrapMode: Text.Wrap
            }
        }
        IconButton {
            Layout.alignment: Qt.AlignTop
            iconName: "close"
            text: qsTr("Dismiss")
            onClicked: UiState.dismissScanFailures()
        }
    }
}
