// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Persistent mini-player above the navigation: what is playing, progress,
// skip back and play/pause. Tapping it opens Now Playing.
Rectangle {
    id: root

    implicitHeight: Math.max(Theme.miniPlayerHeight, texts.implicitHeight + Theme.spaceL)
    color: Theme.surface

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.outline
    }
    Rectangle {
        width: parent.width * Player.progress
        x: Theme.rtl ? parent.width - width : 0
        height: 2
        color: Theme.accent
    }

    T.AbstractButton {
        id: open
        anchors.fill: parent
        text: qsTr("Open Now Playing: %1").arg(Player.title)
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        onClicked: Router.openPlayer()
        Accessible.name: text
        background: Item {
            StateLayer {
                hovered: open.hovered
                pressed: open.down
            }
            FocusRing {
                anchors.margins: 3
                shown: open.visualFocus
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spaceM
        anchors.rightMargin: Theme.spaceS
        spacing: Theme.spaceM
        Cover {
            Layout.preferredWidth: 48
            Layout.preferredHeight: 48
            source: Player.coverUrl
            title: Player.title
            author: Player.authors
            matte: Theme.surface
            decorative: true
        }
        ColumnLayout {
            id: texts
            Layout.fillWidth: true
            spacing: 0
            UiText {
                Layout.fillWidth: true
                text: Player.title
                role: "label"
                elide: Text.ElideRight
            }
            UiText {
                Layout.fillWidth: true
                text: Player.sleepMode !== SleepMode.Off && Player.sleepMode === SleepMode.Duration
                      ? qsTr("Sleep in %1").arg(Format.clock(Player.sleepRemainingMs))
                      : (Player.chapterCount > 1 ? Player.chapterTitle : Player.authors)
                role: "bodySmall"
                muted: true
                elide: Text.ElideRight
            }
        }
        IconButton {
            iconName: "skip-back"
            badge: Format.seconds(Player.skipBackMs)
            iconSize: 28
            text: qsTr("Back %1 seconds").arg(Format.seconds(Player.skipBackMs))
            shortcutHint: "←"
            onClicked: Player.skipBack()
        }
        IconButton {
            kind: "filled"
            iconName: Player.playing ? "pause" : "play"
            filledIcon: true
            text: Player.playing ? qsTr("Pause") : qsTr("Play")
            shortcutHint: qsTr("Space")
            onClicked: Player.toggle()
        }
    }
}
