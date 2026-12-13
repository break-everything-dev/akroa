// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Dogear.Ui

// The audiobook scrubber. It covers a range of the book (normally the
// current chapter) with the whole book drawn underneath as a hint. Dragging
// previews the target time and seeks only on release; Esc while dragging
// cancels. Arrow keys step finely (Shift: coarse); never the only way to seek.
T.Slider {
    id: control

    property real rangeStartMs: 0
    property real rangeEndMs: 0
    property real positionMs: 0
    property real bookDurationMs: 0
    property var chapters: null        // model with a startMs role, for ticks
    property bool showBookHint: true
    property real fineStepMs: 5000
    property real coarseStepMs: 30000
    property string label: qsTr("Position in chapter")
    property real cancelDistance: 96     // dragging this far off the bar cancels
    property bool escCancelled: false
    property bool draggedAway: false
    readonly property bool cancelled: escCancelled || draggedAway
    readonly property real displayMs: pressed && !cancelled ? valueAt(position) : positionMs
    readonly property real span: Math.max(1, to - from)

    signal seekRequested(real positionMs)

    from: rangeStartMs
    to: Math.max(rangeStartMs + 1, rangeEndMs)
    live: false
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    implicitWidth: 280
    implicitHeight: Theme.touchTarget + (showBookHint ? 8 : 0)
    padding: 0

    Binding {
        target: control
        property: "value"
        value: control.positionMs
        when: !control.pressed
        restoreMode: Binding.RestoreNone
    }

    onPressedChanged: {
        if (pressed) {
            escCancelled = false
            draggedAway = false
            return
        }
        if (!cancelled)
            seekRequested(valueAt(position))
        escCancelled = false
        draggedAway = false
    }

    // Watches the pointer during a drag without taking it from the slider.
    PointHandler {
        target: null
        // Once dragged away the seek stays cancelled until the next press,
        // like Esc (the handler reports a reset point on release).
        onPointChanged: if (control.pressed && Math.abs(point.position.y - Theme.touchTarget / 2) > control.cancelDistance)
                            control.draggedAway = true
    }

    function step(delta) {
        seekRequested(Math.max(0, Math.min(bookDurationMs, positionMs + delta)))
    }

    Keys.onShortcutOverride: (event) => {
        event.accepted = event.key === Qt.Key_Left || event.key === Qt.Key_Right
                || event.key === Qt.Key_Home || event.key === Qt.Key_End
                || (event.key === Qt.Key_Escape && control.pressed)
    }
    Keys.onPressed: (event) => {
        const amount = (event.modifiers & Qt.ShiftModifier) ? control.coarseStepMs : control.fineStepMs
        const direction = control.mirrored ? -1 : 1
        event.accepted = true
        switch (event.key) {
        case Qt.Key_Left: control.step(-amount * direction); break
        case Qt.Key_Right: control.step(amount * direction); break
        case Qt.Key_Home: control.seekRequested(control.rangeStartMs); break
        case Qt.Key_End: control.seekRequested(Math.max(control.rangeStartMs, control.rangeEndMs - 1000)); break
        case Qt.Key_Escape:
            if (control.pressed)
                control.escCancelled = true
            else
                event.accepted = false
            break
        default:
            event.accepted = false
        }
    }

    Accessible.role: Accessible.Slider
    Accessible.name: label
    Accessible.description: qsTr("%1 of %2").arg(Format.spoken(positionMs - rangeStartMs)).arg(Format.spoken(rangeEndMs - rangeStartMs))
    Accessible.onIncreaseAction: step(fineStepMs)
    Accessible.onDecreaseAction: step(-fineStepMs)

    background: Item {
        id: bg
        readonly property real trackY: Theme.touchTarget / 2

        Rectangle {
            id: track
            y: bg.trackY - height / 2
            width: bg.width
            height: 6
            radius: 3
            color: Theme.surfaceAlt
            border.width: Theme.highContrast ? 1 : 0
            border.color: Theme.outlineStrong
        }
        Rectangle {
            y: track.y
            height: track.height
            radius: 3
            color: Theme.accent
            x: control.mirrored ? control.visualPosition * bg.width : 0
            width: control.mirrored ? bg.width - x : control.visualPosition * bg.width
        }
        // Chapter boundaries inside the range (when it covers more than one chapter).
        Repeater {
            model: control.showBookHint ? null : control.chapters
            delegate: Rectangle {
                required property real startMs
                readonly property real f: (startMs - control.from) / control.span
                visible: f > 0.002 && f < 0.998
                x: (control.mirrored ? 1 - f : f) * bg.width - 1
                y: track.y
                width: 2
                height: track.height
                color: Theme.bg
            }
        }
        // Whole-book hint: the book as a thin line, with the part the bar covers marked.
        Item {
            visible: control.showBookHint
            y: track.y + track.height + 12
            width: bg.width
            height: 3
            Rectangle {
                anchors.fill: parent
                radius: 1.5
                color: Theme.outline
            }
            Rectangle {
                readonly property real f: control.bookDurationMs > 0 ? control.positionMs / control.bookDurationMs : 0
                height: parent.height
                radius: 1.5
                color: Theme.textMuted
                x: control.mirrored ? parent.width * (1 - f) : 0
                width: parent.width * f
            }
            Rectangle {
                readonly property real a: control.bookDurationMs > 0 ? control.rangeStartMs / control.bookDurationMs : 0
                readonly property real b: control.bookDurationMs > 0 ? control.rangeEndMs / control.bookDurationMs : 0
                y: -1
                height: parent.height + 2
                radius: 2
                color: Theme.accent
                width: Math.max(3, parent.width * (b - a))
                x: control.mirrored ? parent.width * (1 - b) : parent.width * a
            }
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * control.availableWidth - width / 2
        y: Theme.touchTarget / 2 - height / 2
        width: control.pressed ? 26 : 20
        height: width
        radius: width / 2
        color: Theme.accent
        border.width: 3
        border.color: Theme.bg
        Behavior on width { NumberAnimation { duration: Theme.durationShort } }
        FocusRing {
            radius: parent.radius + 3
            shown: control.visualFocus
        }
        Rectangle {
            visible: control.pressed
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.top
            anchors.bottomMargin: Theme.spaceS
            width: bubble.implicitWidth + Theme.spaceL
            height: bubble.implicitHeight + Theme.spaceS
            radius: Theme.radiusSmall
            color: Theme.inverseSurface
            UiText {
                id: bubble
                anchors.centerIn: parent
                role: "label"
                color: Theme.inverseText
                text: control.draggedAway ? qsTr("Release to cancel")
                      : control.cancelled ? qsTr("Cancelled")
                                        : Format.clock(control.displayMs - control.rangeStartMs) + "  "
                                          + Format.signedClock(control.displayMs - control.positionMs)
            }
        }
    }
}
