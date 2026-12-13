// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// Mock only — not part of the contract and never used by Dogear.Ui.
// Selects the sample world: "default", "empty", "missing". Set with the
// startup argument --scenario=NAME, or by tests assigning `name`.
QtObject {
    property string name: {
        const args = Qt.application.arguments
        for (let i = 0; i < args.length; ++i) {
            if (args[i].startsWith("--scenario="))
                return args[i].substring(11)
        }
        return "default"
    }

    // Value of a --prefix=value startup argument, or the fallback.
    function argument(prefix: string, fallback: string): string {
        const args = Qt.application.arguments
        for (let i = 0; i < args.length; ++i) {
            if (args[i].startsWith(prefix))
                return args[i].substring(prefix.length)
        }
        return fallback
    }
}
