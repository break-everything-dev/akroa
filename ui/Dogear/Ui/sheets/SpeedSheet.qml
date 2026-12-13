// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Playback speed: presets, fine steps, a slider, and what the change applies to.
Sheet {
    id: sheet

    title: qsTr("Playback speed")

    Setting { id: presetsSetting; key: "playback/speedPresets" }
    Setting { id: scopeSetting; key: "playback/speedScope" }
    Setting { id: defaultSpeed; key: "playback/defaultSpeed" }

    readonly property var presets: String(presetsSetting.value).split(",").map(Number)
                                   .filter(v => v >= Player.minSpeed && v <= Player.maxSpeed)

    function setSpeed(v) {
        Player.speed = Math.round(Math.max(Player.minSpeed, Math.min(Player.maxSpeed, v)) * 100) / 100
    }

    UiText {
        width: sheet.innerWidth
        text: Format.speed(Player.speed)
        role: "display"
        horizontalAlignment: Text.AlignHCenter
        Accessible.name: qsTr("Current speed %1").arg(Format.speed(Player.speed))
    }

    RowLayout {
        width: sheet.innerWidth
        spacing: Theme.spaceS
        IconButton {
            kind: "tonal"
            iconName: "remove"
            text: qsTr("Slower by 0.05")
            shortcutHint: "["
            autoRepeat: true
            enabled: Player.speed > Player.minSpeed
            onClicked: sheet.setSpeed(Player.speed - 0.05)
        }
        Slider {
            id: slider
            Layout.fillWidth: true
            from: Player.minSpeed
            to: Player.maxSpeed
            stepSize: 0.05
            snapMode: T.Slider.SnapAlways
            Accessible.name: qsTr("Speed")
            onMoved: sheet.setSpeed(value)
            Binding {
                target: slider
                property: "value"
                value: Player.speed
                when: !slider.pressed
                restoreMode: Binding.RestoreNone
            }
        }
        IconButton {
            kind: "tonal"
            iconName: "add"
            text: qsTr("Faster by 0.05")
            shortcutHint: "]"
            autoRepeat: true
            enabled: Player.speed < Player.maxSpeed
            onClicked: sheet.setSpeed(Player.speed + 0.05)
        }
    }

    Flow {
        width: sheet.innerWidth
        spacing: Theme.spaceS
        Repeater {
            model: sheet.presets
            delegate: Chip {
                required property real modelData
                text: Format.speed(modelData)
                checkable: false
                checked: Math.abs(Player.speed - modelData) < 0.001
                onClicked: sheet.setSpeed(modelData)
            }
        }
    }

    RowLayout {
        visible: !Player.pitchCorrected && Math.abs(Player.speed - 1) > 0.001
        width: sheet.innerWidth
        spacing: Theme.spaceM
        Icon {
            Layout.alignment: Qt.AlignTop
            name: "warning"
            color: Theme.warning
        }
        UiText {
            Layout.fillWidth: true
            text: qsTr("On this device, voices sound higher or lower when the speed changes.")
            role: "bodySmall"
            wrapMode: Text.Wrap
        }
    }

    UiText {
        width: sheet.innerWidth
        text: scopeSetting.value === "global"
              ? qsTr("Applies to every book.")
              : qsTr("Applies to this book only. Books you have not started play at %1.").arg(Format.speed(Number(defaultSpeed.value)))
        role: "bodySmall"
        muted: true
        wrapMode: Text.Wrap
    }

    Button {
        kind: "text"
        iconName: "undo"
        text: qsTr("Back to %1").arg(Format.speed(1))
        enabled: Math.abs(Player.speed - 1) > 0.001
        onClicked: sheet.setSpeed(1)
    }
}
