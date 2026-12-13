// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import Dogear.Ui

// Every text/background role pair in every theme and accent meets WCAG:
// 4.5:1 for text (7:1 in high contrast), 3:1 for control boundaries.
TestCase {
    name: "ThemeContrast"

    function channel(hex, offset) {
        const c = parseInt(hex.substr(1 + offset, 2), 16) / 255
        return c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)
    }
    function luminance(hex) {
        return 0.2126 * channel(hex, 0) + 0.7152 * channel(hex, 2) + 0.0722 * channel(hex, 4)
    }
    function ratio(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }

    function test_ratioOfBlackOnWhiteIs21() {
        fuzzyCompare(ratio("#000000", "#FFFFFF"), 21, 0.01)
    }

    function test_everyPairInEveryTheme_data() {
        const rows = []
        for (const mode of Theme.themeModes) {
            const accents = mode.startsWith("hc") ? ["binding"] : Theme.accentNames
            for (const accent of accents)
                rows.push({ tag: mode + "/" + accent, mode: mode, accent: accent })
        }
        return rows
    }
    function test_everyPairInEveryTheme(data) {
        const p = Theme.paletteFor(data.mode, data.accent)
        const highContrast = data.mode.startsWith("hc")
        for (const pair of Theme.contrastPairs) {
            const minimum = highContrast && pair[2] >= 4.5 ? 7 : pair[2]
            const r = ratio(p[pair[0]], p[pair[1]])
            verify(r >= minimum, "%1 on %2 is %3:1, needs %4:1".arg(pair[0]).arg(pair[1]).arg(r.toFixed(2)).arg(minimum))
        }
    }

    function test_generatedCoversAreReadable() {
        for (const c of Theme.coverPalette)
            verify(ratio(c.cloth, c.ink) >= 4.5, "cover %1/%2".arg(c.cloth).arg(c.ink))
    }
}
