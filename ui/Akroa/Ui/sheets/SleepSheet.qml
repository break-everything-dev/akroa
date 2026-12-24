// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import Akroa.Backend
import Akroa.Ui

// Sleep timer: the usual duration first (one tap), other durations, end of
// chapter and a custom length; while running, a countdown with extend and cancel.
Sheet {
    id: sheet

    title: qsTr("Sleep timer")

    Setting { id: usualMinutes; key: "sleep/defaultMinutes" }
    Setting { id: restarts; key: "sleep/playButtonExtends" }

    readonly property bool running: Player.sleepMode !== SleepMode.Off
    readonly property bool hasChapters: Player.chapterCount > 1
    property int customMinutes: 20

    function otherDurations(usual) {
        const out = []
        for (const m of [5, 10, 15, 30, 45, 60]) {
            if (m !== usual)
                out.push(m)
        }
        return out
    }
    function start(minutes) {
        Player.startSleepTimer(minutes)
        sheet.close()
    }

    // ---- running ----
    UiText {
        visible: sheet.running
        width: sheet.innerWidth
        text: Player.sleepMode === SleepMode.EndOfChapter ? qsTr("At the end of the chapter")
                                                          : Format.clock(Player.sleepRemainingMs)
        role: Player.sleepMode === SleepMode.EndOfChapter ? "headline" : "display"
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        Accessible.name: qsTr("Sleep timer, %1 left").arg(Format.spoken(Player.sleepRemainingMs))
    }
    UiText {
        visible: sheet.running
        width: sheet.innerWidth
        text: Player.sleepMode === SleepMode.EndOfChapter
              ? qsTr("Pauses in about %1, when “%2” ends.").arg(Format.shortDuration(Player.sleepRemainingMs)).arg(Player.chapterTitle)
              : (restarts.value === true ? qsTr("Playback fades out and pauses. Press play within two minutes to start the timer again.")
                                          : qsTr("Playback fades out and pauses."))
        muted: true
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
    Flow {
        visible: sheet.running
        width: sheet.innerWidth
        spacing: Theme.spaceS
        Button { kind: "tonal"; iconName: "add"; text: qsTr("5 min"); Accessible.name: qsTr("Add 5 minutes"); onClicked: Player.extendSleepTimer(5) }
        Button { kind: "tonal"; iconName: "add"; text: qsTr("15 min"); Accessible.name: qsTr("Add 15 minutes"); onClicked: Player.extendSleepTimer(15) }
        Button { kind: "outlined"; text: qsTr("Cancel timer"); onClicked: Player.cancelSleepTimer() }
    }

    // ---- not running ----
    Button {
        visible: !sheet.running
        width: sheet.innerWidth
        kind: "filled"
        iconName: "sleep"
        text: qsTr("Sleep in %1 min").arg(Number(usualMinutes.value))
        onClicked: sheet.start(Number(usualMinutes.value))
    }
    Flow {
        visible: !sheet.running
        width: sheet.innerWidth
        spacing: Theme.spaceS
        Repeater {
            model: sheet.otherDurations(Number(usualMinutes.value))
            delegate: Chip {
                required property int modelData
                text: qsTr("%1 min").arg(modelData)
                checkable: false
                onClicked: sheet.start(modelData)
            }
        }
    }
    ListRow {
        visible: !sheet.running
        width: sheet.innerWidth
        iconName: "chapters"
        text: qsTr("At the end of this chapter")
        subtitle: sheet.hasChapters ? qsTr("About %1 from now").arg(Format.shortDuration((Player.chapterDurationMs - Player.chapterPositionMs) / Player.speed))
                                    : qsTr("This book has no chapters.")
        enabled: sheet.hasChapters
        onClicked: { Player.sleepAtEndOfChapter(); sheet.close() }
    }
    RowLayout {
        visible: !sheet.running
        width: sheet.innerWidth
        spacing: Theme.spaceM
        UiText {
            Layout.fillWidth: true
            text: qsTr("Other length")
            wrapMode: Text.Wrap
        }
        Stepper {
            value: sheet.customMinutes
            from: 1
            to: 240
            stepSize: 5
            valueText: qsTr("%1 min").arg(sheet.customMinutes)
            accessibleName: qsTr("Minutes")
            onValueModified: (v) => sheet.customMinutes = v
        }
        Button {
            kind: "tonal"
            text: qsTr("Start")
            onClicked: sheet.start(sheet.customMinutes)
        }
    }
    ListRow {
        width: sheet.innerWidth
        iconName: "settings"
        text: qsTr("Sleep timer settings")
        chevron: true
        onClicked: { sheet.close(); Router.openSettings("sleep") }
    }
}
