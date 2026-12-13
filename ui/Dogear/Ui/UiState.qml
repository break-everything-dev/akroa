// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.Backend

// Short-lived UI state that must outlive a page (pages are recreated when
// you navigate). Nothing here is persisted.
QtObject {
    id: state

    // Books the last scan could not add, until the user dismisses the
    // banner (QA-8). [{ name, reason }]
    property var scanFailures: []

    function dismissScanFailures() { scanFailures = [] }

    readonly property Connections _scan: Connections {
        target: Library
        function onScanFailed(summary) {
            state.scanFailures = summary && summary.failures ? summary.failures : []
        }
    }
}
