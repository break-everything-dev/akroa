// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// The folders Dogear reads: add, remove (never deletes files), rescan one
// or all, and see which are offline (QA-2, LR-LIB-2, LR-MIS-1/9).
FocusScope {
    id: page

    function pathOf(location) {
        const s = String(location)
        return s.startsWith("file://") ? decodeURIComponent(s.substring(7)) : s
    }
    function scannedText(when) {
        const d = when instanceof Date ? when : new Date(when)
        if (isNaN(d.getTime()) || d.getTime() <= 0)
            return qsTr("Not scanned yet")
        return qsTr("checked %1").arg(d.toLocaleDateString(Qt.locale(), Locale.ShortFormat))
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: qsTr("Library folders")
            onBackClicked: Router.back()
        }
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: column.implicitHeight + Theme.spaceHuge
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: column
                width: Math.min(flick.width, 760) - 2 * Adaptive.pageMargin
                x: (flick.width - width) / 2
                spacing: Theme.spaceL

                UiText {
                    Layout.fillWidth: true
                    text: qsTr("Dogear looks for audiobooks in these folders. It only reads them and never changes, moves or deletes your files.")
                    muted: true
                    wrapMode: Text.Wrap
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.spaceS
                    Button {
                        kind: "filled"
                        iconName: "folder-add"
                        text: qsTr("Add a folder")
                        onClicked: App.pickFolder("library")
                    }
                    Button {
                        kind: "tonal"
                        iconName: "restart"
                        text: qsTr("Rescan all")
                        enabled: !Library.scanning && Library.roots.count > 0
                        onClicked: Library.rescan()
                    }
                }
                RowLayout {
                    visible: Library.scanning
                    Layout.fillWidth: true
                    spacing: Theme.spaceM
                    LinearProgress {
                        Layout.preferredWidth: 96
                        indeterminate: Library.scanProgress < 0
                        value: Math.max(0, Library.scanProgress)
                    }
                    UiText {
                        Layout.fillWidth: true
                        text: Library.scanStatusText
                        role: "bodySmall"
                        muted: true
                        wrapMode: Text.Wrap
                    }
                }

                Card {
                    visible: Library.roots.count > 0
                    Layout.fillWidth: true
                    interactive: false
                    padding: 0
                    contentItem: ColumnLayout {
                        spacing: 0
                        Repeater {
                            model: Library.roots
                            delegate: Item {
                                id: root
                                required property int index
                                required property int rootId
                                required property url url
                                required property string displayName
                                required property int bookCount
                                required property var lastScanAt
                                required property bool isDownloads
                                required property bool offline
                                Layout.fillWidth: true
                                implicitHeight: rowLayout.implicitHeight + 2 * Theme.spaceM
                                Accessible.role: Accessible.ListItem
                                Accessible.name: root.displayName + (root.offline ? ", " + qsTr("offline") : "")

                                Rectangle {
                                    visible: root.index > 0
                                    x: Theme.spaceL
                                    width: parent.width - 2 * Theme.spaceL
                                    height: 1
                                    color: Theme.outline
                                }
                                RowLayout {
                                    id: rowLayout
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.leftMargin: Theme.spaceL
                                    anchors.rightMargin: Theme.spaceS
                                    spacing: Theme.spaceM
                                    Icon {
                                        Layout.alignment: Qt.AlignTop
                                        name: root.isDownloads ? "downloads" : (root.offline ? "offline" : "folder")
                                        color: Theme.textMuted
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.spaceS
                                            UiText {
                                                Layout.fillWidth: true
                                                text: root.displayName
                                                role: "bodyStrong"
                                                wrapMode: Text.Wrap
                                            }
                                            Rectangle {
                                                visible: root.offline
                                                implicitWidth: offlineText.implicitWidth + Theme.spaceM
                                                implicitHeight: offlineText.implicitHeight + Theme.spaceXs
                                                radius: height / 2
                                                color: Theme.surfaceAlt
                                                border.width: 1
                                                border.color: Theme.outlineStrong
                                                UiText {
                                                    id: offlineText
                                                    anchors.centerIn: parent
                                                    text: qsTr("Offline")
                                                    role: "caption"
                                                }
                                            }
                                        }
                                        UiText {
                                            Layout.fillWidth: true
                                            text: page.pathOf(root.url)
                                            role: "bodySmall"
                                            muted: true
                                            wrapMode: Text.WrapAnywhere
                                        }
                                        UiText {
                                            Layout.fillWidth: true
                                            text: root.offline ? qsTr("Not reachable. Its %1 books keep their place and come back when it does.").arg(root.bookCount)
                                                               : Format.plural(root.bookCount, qsTr("%1 book"), qsTr("%1 books")) + ", " + page.scannedText(root.lastScanAt)
                                            role: "bodySmall"
                                            muted: true
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                    IconButton {
                                        iconName: "restart"
                                        text: qsTr("Rescan %1").arg(root.displayName)
                                        enabled: !Library.scanning
                                        onClicked: Library.rescanRoot(root.rootId)
                                    }
                                    IconButton {
                                        visible: !root.isDownloads
                                        iconName: "delete"
                                        text: qsTr("Remove %1").arg(root.displayName)
                                        onClicked: Router.openSheet("confirm", {
                                            title: qsTr("Stop using “%1”?").arg(root.displayName),
                                            message: qsTr("Dogear stops looking in this folder and its books leave your library. Your files are not touched, and the listening history is kept in case you add the folder again."),
                                            confirmText: qsTr("Remove folder"),
                                            danger: true,
                                            action: function () { Library.removeRoot(root.rootId) }
                                        })
                                    }
                                }
                            }
                        }
                    }
                }
                EmptyState {
                    visible: Library.roots.count === 0
                    Layout.fillWidth: true
                    iconName: "folder-add"
                    title: qsTr("No folders yet")
                    message: qsTr("Add the folder where you keep your audiobooks.")
                }
            }
        }
    }
}
