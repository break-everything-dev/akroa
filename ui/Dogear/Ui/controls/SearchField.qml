// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// Search field with a leading icon and a clear button. Esc clears it.
T.TextField {
    id: control

    property bool searchIcon: true

    implicitWidth: 280
    implicitHeight: Math.max(Theme.touchTarget, contentHeight + topPadding + bottomPadding)
    leftPadding: Theme.rtl ? endSpace : startSpace
    rightPadding: Theme.rtl ? startSpace : endSpace
    readonly property real startSpace: searchIcon ? 48 : Theme.spaceL
    readonly property real endSpace: text.length > 0 ? 48 : Theme.spaceL
    topPadding: Theme.spaceS
    bottomPadding: Theme.spaceS
    verticalAlignment: TextInput.AlignVCenter
    font: Theme.fonts.body
    color: Theme.text
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accentSoft
    selectedTextColor: Theme.textOnAccentSoft
    hoverEnabled: true
    selectByMouse: true
    Accessible.role: Accessible.EditableText
    Accessible.name: placeholderText
    Accessible.searchEdit: searchIcon

    Keys.onEscapePressed: (event) => {
        if (control.text.length > 0)
            control.clear()
        else
            event.accepted = false
    }

    background: Rectangle {
        radius: control.searchIcon ? height / 2 : Theme.radiusMedium
        color: Theme.surfaceAlt
        border.width: control.activeFocus ? 2 : (Theme.highContrast ? 1 : 0)
        border.color: control.activeFocus ? Theme.focusRing : Theme.outlineStrong
        StateLayer {
            radius: parent.radius
            hovered: control.hovered && !control.activeFocus
        }
    }

    UiText {
        x: control.leftPadding
        width: control.width - control.leftPadding - control.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        visible: control.text.length === 0 && control.preeditText.length === 0
        text: control.placeholderText
        color: control.placeholderTextColor
        font: control.font
        elide: Text.ElideRight
        Accessible.ignored: true
    }
    Icon {
        visible: control.searchIcon
        name: "search"
        size: Theme.iconSmall
        color: Theme.textMuted
        anchors.verticalCenter: parent.verticalCenter
        x: Theme.rtl ? control.width - width - 16 : 16
    }
    IconButton {
        visible: control.text.length > 0
        anchors.verticalCenter: parent.verticalCenter
        x: Theme.rtl ? 0 : control.width - width
        iconName: "close"
        iconSize: Theme.iconSmall
        text: qsTr("Clear")
        focusPolicy: Qt.NoFocus
        onClicked: {
            control.clear()
            control.forceActiveFocus()
        }
    }
}
