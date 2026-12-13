// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import Dogear.Backend
import Dogear.Ui

// The one combined "these books are gone" decision (OB-10). Keeping is the
// default and applies to all; it costs nothing.
Sheet {
    id: sheet

    title: qsTr("Books no longer found")

    UiText {
        width: sheet.innerWidth
        text: qsTr("These books are gone from their folders. If you keep their history and the files come back, they continue where you left off. Keeping takes no space.")
        wrapMode: Text.Wrap
    }
    Column {
        width: sheet.innerWidth
        spacing: Theme.spaceS
        Repeater {
            model: Library.missingBooks
            delegate: RowLayout {
                id: missingRow
                required property string title
                required property string authors
                required property url coverUrl
                required property string locationHint
                width: parent.width
                spacing: Theme.spaceM
                Cover {
                    Layout.preferredWidth: 44
                    Layout.preferredHeight: 44
                    source: missingRow.coverUrl
                    title: missingRow.title
                    matte: Theme.surface
                    decorative: true
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    UiText { Layout.fillWidth: true; text: title; role: "bodyStrong"; elide: Text.ElideRight }
                    UiText { Layout.fillWidth: true; text: authors; role: "bodySmall"; muted: true; elide: Text.ElideRight }
                    UiText {
                        Layout.fillWidth: true
                        visible: missingRow.locationHint !== ""
                        text: qsTr("Was in %1").arg(missingRow.locationHint)
                        role: "caption"
                        muted: true
                        elide: Text.ElideMiddle
                    }
                }
            }
        }
    }
    Flow {
        width: sheet.innerWidth
        layoutDirection: Theme.rtl ? Qt.LeftToRight : Qt.RightToLeft
        spacing: Theme.spaceS
        Button {
            kind: "filled"
            text: qsTr("Keep their history")
            focus: true
            onClicked: { Library.resolveMissing([], true); sheet.close() }
        }
        Button {
            kind: "text"
            contentColor: Theme.danger
            text: qsTr("Delete their history")
            onClicked: { Library.resolveMissing([], false); sheet.close() }
        }
    }
}
