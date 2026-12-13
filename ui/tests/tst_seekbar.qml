// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import Dogear.Ui

// The scrubber seeks only on release, never while dragging; Esc and dragging
// away from the bar cancel; arrow keys step from the current position.
TestCase {
    id: testCase
    name: "SeekBar"
    when: windowShown
    width: 400
    height: 400
    visible: true

    Component {
        id: seekComponent
        SeekBar {
            x: 50
            y: 150
            width: 300
            rangeStartMs: 0
            rangeEndMs: 100000
            bookDurationMs: 100000
            positionMs: 50000
            showBookHint: false
        }
    }
    SignalSpy { id: spy; signalName: "seekRequested" }

    function make() {
        const s = createTemporaryObject(seekComponent, testCase)
        spy.clear()
        spy.target = s
        return s
    }

    function test_seeksOnlyOnRelease() {
        const s = make()
        mousePress(s, 60, 24)
        mouseMove(s, 150, 24, -1, Qt.LeftButton)
        mouseMove(s, 240, 24, -1, Qt.LeftButton)
        compare(spy.count, 0, "no seek while dragging")
        mouseRelease(s, 240, 24)
        compare(spy.count, 1)
        fuzzyCompare(spy.signalArguments[0][0], 80000, 4000)
    }

    function test_draggingAwayCancels() {
        const s = make()
        mousePress(s, 60, 24)
        mouseMove(s, 240, 24, -1, Qt.LeftButton)
        mouseMove(s, 240, 24 + 200, -1, Qt.LeftButton)
        verify(s.cancelled)
        mouseRelease(s, 240, 24 + 200)
        compare(spy.count, 0)
    }

    function test_escapeCancels() {
        const s = make()
        mousePress(s, 60, 24)
        mouseMove(s, 240, 24, -1, Qt.LeftButton)
        keyClick(Qt.Key_Escape)
        mouseRelease(s, 240, 24)
        compare(spy.count, 0)
    }

    function test_arrowKeysStep() {
        const s = make()
        s.forceActiveFocus()
        keyClick(Qt.Key_Right)
        compare(spy.count, 1)
        compare(spy.signalArguments[0][0], 55000)
        keyClick(Qt.Key_Left, Qt.ShiftModifier)
        compare(spy.signalArguments[1][0], 20000)
    }
}
