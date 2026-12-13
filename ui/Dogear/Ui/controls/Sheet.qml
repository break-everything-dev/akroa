// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Adaptive sheet: a bottom sheet in compact windows, a centred dialog
// otherwise. Esc and the Android back key close it. Content goes into a
// scrolling column; children use `width: sheet.innerWidth`.
T.Popup {
    id: sheet

    property string title
    property real preferredHeight: -1
    readonly property bool bottomSheet: Adaptive.compact
    readonly property real innerWidth: column.width - column.leftPadding - column.rightPadding
    readonly property real bodyHeight: flick.height - column.topPadding - column.bottomPadding
    default property alias content: column.data
    readonly property real maxHeight: parent ? parent.height - (bottomSheet ? App.insetTop + Theme.spaceHuge : Theme.spaceHuge * 2) : 600

    parent: T.Overlay.overlay
    modal: true
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
    width: parent ? (bottomSheet ? parent.width : Math.min(parent.width - 2 * Theme.spaceXl, 560)) : 400
    height: Math.min(preferredHeight > 0 ? preferredHeight : implicitHeight, maxHeight)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (bottomSheet ? parent.height - height : (parent.height - height) / 2) : 0
    padding: 0
    bottomPadding: bottomSheet ? App.insetBottom : 0
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding

    T.Overlay.modal: Rectangle {
        color: Theme.scrim
        Behavior on opacity { NumberAnimation { duration: Theme.durationMedium } }
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationMedium; easing.type: Theme.easing }
        NumberAnimation { property: "scale"; from: sheet.bottomSheet ? 1 : 0.96; to: 1; duration: Theme.durationMedium; easing.type: Theme.easingEmphasized }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationShort }
    }

    background: Rectangle {
        color: Theme.surface
        radius: Theme.radiusSheet
        border.width: Theme.highContrast ? 1 : 0
        border.color: Theme.outline
        Rectangle {
            visible: sheet.bottomSheet
            anchors.bottom: parent.bottom
            width: parent.width
            height: parent.radius
            color: parent.color
        }
    }

    contentItem: ColumnLayout {
        spacing: 0
        LayoutMirroring.enabled: Theme.rtl
        LayoutMirroring.childrenInherit: true

        Rectangle {
            visible: sheet.bottomSheet
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Theme.spaceS
            implicitWidth: 36
            implicitHeight: 4
            radius: 2
            color: Theme.outlineStrong
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spaceXl
            Layout.rightMargin: Theme.spaceS
            Layout.topMargin: sheet.bottomSheet ? 0 : Theme.spaceS
            UiText {
                Layout.fillWidth: true
                text: sheet.title
                role: "title"
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }
            IconButton {
                iconName: "close"
                text: qsTr("Close")
                onClicked: sheet.close()
            }
        }
        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: column.implicitHeight
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            T.ScrollBar.vertical: ScrollBar {}

            Column {
                id: column
                width: flick.width
                leftPadding: Theme.spaceXl
                rightPadding: Theme.spaceXl
                topPadding: Theme.spaceS
                bottomPadding: Theme.spaceXl
                spacing: Theme.spaceL
            }
        }
    }
}
