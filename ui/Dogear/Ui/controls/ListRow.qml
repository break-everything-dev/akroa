// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Ui

// A list row: optional leading icon or number, title and subtitle that
// wrap, an optional value, trailing component and chevron.
T.ItemDelegate {
    id: control

    property string iconName: ""
    property string leadingText: ""
    property string subtitle: ""
    property string valueText: ""
    property bool chevron: false
    property Component trailing: null
    property real radius: Theme.radiusMedium

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(Theme.touchTarget + Theme.spaceS, implicitContentHeight + topPadding + bottomPadding)
    leftPadding: Theme.spaceL
    rightPadding: Theme.spaceL
    topPadding: Theme.spaceM
    bottomPadding: Theme.spaceM
    spacing: Theme.spaceL
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.5
    Accessible.name: text
    Accessible.description: subtitle !== "" ? subtitle + (valueText !== "" ? ", " + valueText : "") : valueText

    contentItem: RowLayout {
        spacing: control.spacing
        UiText {
            visible: control.leadingText !== ""
            text: control.leadingText
            role: "bodySmall"
            muted: !control.highlighted
            color: control.highlighted ? Theme.textOnAccentSoft : Theme.textMuted
            Layout.preferredWidth: Theme.sp(28)
            horizontalAlignment: Text.AlignRight
        }
        Icon {
            visible: control.iconName !== ""
            name: control.iconName
            color: control.highlighted ? Theme.textOnAccentSoft : Theme.textMuted
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            UiText {
                Layout.fillWidth: true
                text: control.text
                role: control.highlighted ? "bodyStrong" : "body"
                color: control.highlighted ? Theme.textOnAccentSoft : Theme.text
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            UiText {
                Layout.fillWidth: true
                visible: control.subtitle !== ""
                text: control.subtitle
                role: "bodySmall"
                color: control.highlighted ? Theme.textOnAccentSoft : Theme.textMuted
                wrapMode: Text.Wrap
            }
        }
        UiText {
            visible: control.valueText !== ""
            text: control.valueText
            role: "bodySmall"
            color: control.highlighted ? Theme.textOnAccentSoft : Theme.textMuted
            horizontalAlignment: Text.AlignRight
        }
        Loader {
            active: control.trailing !== null
            visible: active
            sourceComponent: control.trailing
        }
        Icon {
            visible: control.chevron
            name: "chevron-right"
            size: Theme.iconSmall
            color: Theme.textMuted
        }
    }

    background: Rectangle {
        radius: control.radius
        color: control.highlighted ? Theme.accentSoft : "transparent"
        StateLayer {
            radius: parent.radius
            hovered: control.hovered
            pressed: control.down
        }
        FocusRing {
            radius: parent.radius + 3
            shown: control.visualFocus
        }
    }
}
