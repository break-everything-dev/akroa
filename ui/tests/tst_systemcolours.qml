// SPDX-License-Identifier: MIT
import QtQuick
import QtTest
import Akroa.Backend
import Akroa.MockSupport
import Akroa.Ui
import "theme-golden.js" as Golden

// The "System colours" theme takes the desktop's colour scheme (Qt's
// application palette, set here through MockPalette) and loses nothing:
// the roles follow the palette, live; every text pair stays readable
// however bad the scheme; the accent setting is kept but disabled; and
// every existing theme and accent is exactly what it was before.
TestCase {
    id: testCase
    name: "SystemColours"
    when: windowShown

    Component { id: mainComponent; Main {} }
    Component { id: iconButton; IconButton { iconName: "play" } }
    Component { id: textButton; Button { text: "Resume" } }
    Component { id: settingRow; SettingRow {} }
    Component { id: choiceSheet; ChoiceSheet {} }

    // Same values as ui/tools/palettes/*.json.
    readonly property var breezeLight: ({
        window: "#eff0f1", windowText: "#232629", base: "#ffffff", alternateBase: "#f7f7f7", text: "#232629",
        placeholderText: "#707d8a", button: "#fcfcfc", buttonText: "#232629", highlight: "#3daee9",
        highlightedText: "#ffffff", light: "#ffffff", midlight: "#e5e7e9", mid: "#bcc0c4", dark: "#888e93",
        shadow: "#474a4c" })
    readonly property var breezeDark: ({
        window: "#202326", windowText: "#fcfcfc", base: "#141618", alternateBase: "#1d1f22", text: "#fcfcfc",
        placeholderText: "#a1a9b1", button: "#292c30", buttonText: "#fcfcfc", highlight: "#3daee9",
        highlightedText: "#fcfcfc", light: "#40454b", midlight: "#33373c", mid: "#24272a", dark: "#101113",
        shadow: "#000000" })
    readonly property var aubergineAmber: ({
        window: "#2b1d36", windowText: "#f1e6fa", base: "#22162c", alternateBase: "#33243f", text: "#f1e6fa",
        placeholderText: "#a893bb", button: "#3a2a48", buttonText: "#f1e6fa", highlight: "#f2a33a",
        highlightedText: "#2a1600", light: "#5a4570", midlight: "#46355a", mid: "#30223c", dark: "#160d1d",
        shadow: "#000000" })
    // Every pair passes as the desktop gives it: nothing may move.
    readonly property var wellBehaved: ({
        window: "#f4f1ea", windowText: "#2b2a28", base: "#ffffff", alternateBase: "#ebe6dc", text: "#2b2a28",
        placeholderText: "#6e6a62", highlight: "#6b2f8a", highlightedText: "#ffffff", light: "#ffffff",
        midlight: "#e4ded3", mid: "#c9c2b5", dark: "#8f8778" })
    // Low-contrast text on the window, grey on grey, and a near-white highlight.
    readonly property var unreadable: ({
        window: "#808080", windowText: "#8a8a8a", base: "#7a7a7a", alternateBase: "#858585", text: "#8a8a8a",
        placeholderText: "#888888", highlight: "#f8f8f8", highlightedText: "#ffffff", light: "#828282",
        midlight: "#818181", mid: "#808080", dark: "#7f7f7f" })

    readonly property var existingThemes: ["system", "light", "sepia", "dark", "black", "highContrast"]
    readonly property var roles: [
        "bg", "surface", "surfaceAlt", "outline", "outlineStrong", "text", "textMuted", "accent", "textOnAccent",
        "accentSoft", "textOnAccentSoft", "danger", "textOnDanger", "success", "warning", "inverseSurface",
        "inverseText", "inverseAccent", "focusRing", "hover", "pressed", "scrim", "dark", "highContrast", "mode"]
    // Mirrors tst_screens.qml.
    readonly property var sizes: [
        { tag: "compact", w: 412, h: 915 },
        { tag: "medium", w: 800, h: 1280 },
        { tag: "expanded", w: 1440, h: 900 }
    ]
    readonly property var routes: [
        "home", "library", "book:7", "book:24", "book:17", "player", "sheet:speed", "sheet:sleep",
        "sheet:chapters", "sheet:bookmarks", "settings", "settings:playback", "settings:sleep",
        "settings:appearance", "discover", "downloads", "person", "person:104", "series", "series:1",
        "catalog:treasure-island", "catalog:pride-and-prejudice", "catalog:jane-eyre:download",
        "catalog:war-and-peace-ru", "folders", "filters", "sheet:shortcuts", "network", "licences",
        "licences:qt-third-party.txt"
    ]
    property var before: ({})

    // ---- WCAG, as in tst_contrast (independent of Theme's own maths) ----
    function luminance(c) {
        const v = typeof c === "string"
                ? [1, 3, 5].map(o => parseInt(c.substr(o, 2), 16) / 255) : [c.r, c.g, c.b]
        const f = x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4)
        return 0.2126 * f(v[0]) + 0.7152 * f(v[1]) + 0.0722 * f(v[2])
    }
    function ratio(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }

    function useScheme(scheme) { compare(MockPalette.apply(scheme), "", "palette applies") }
    function choose(theme, accent) {
        Settings.setValue("appearance/theme", theme)
        if (accent !== undefined)
            Settings.setValue("appearance/accent", accent)
    }
    function hex(c) { return String(c).toLowerCase() }
    function snapshot() {
        const all = {}
        for (const t of existingThemes) {
            for (const a of Theme.accentNames) {
                choose(t, a)
                const s = {}
                for (const r of roles)
                    s[r] = String(Theme[r])
                all[t + "/" + a] = s
            }
        }
        return all
    }
    function findSetting(key) {
        const visit = node => {
            if (Array.isArray(node)) {
                for (const n of node) {
                    const found = visit(n)
                    if (found)
                        return found
                }
            } else if (node && typeof node === "object") {
                if (node.key === key && node.type)
                    return node
                for (const k of ["categories", "children", "groups", "settings"]) {
                    const found = node[k] ? visit(node[k]) : null
                    if (found)
                        return found
                }
            }
            return null
        }
        return visit(Settings.schema)
    }
    // Every role pair of Theme.contrastPairs, and the buttons' content on
    // their fills, meets its minimum (7:1 for text in high contrast).
    function verifyReadable(scheme) {
        const p = Theme.palette
        for (const pair of Theme.contrastPairs) {
            const minimum = Theme.highContrast && pair[2] >= 4.5 ? 7 : pair[2]
            const r = ratio(p[pair[0]], p[pair[1]])
            verify(r >= minimum, "%1: %2 on %3 is %4:1, needs %5:1".arg(scheme).arg(pair[0]).arg(pair[1])
                   .arg(r.toFixed(2)).arg(minimum))
        }
        for (const kind of ["filled", "tonal"]) {
            const b = createTemporaryObject(iconButton, testCase, { kind: kind })
            verify(ratio(b.iconColor, b.fillColor) >= 4.5, "%1: %2 icon button".arg(scheme).arg(kind))
        }
        for (const kind of ["filled", "tonal", "danger"]) {
            const b = createTemporaryObject(textButton, testCase, { kind: kind })
            verify(ratio(b.contentColor, b.fillColor) >= 4.5, "%1: %2 button".arg(scheme).arg(kind))
        }
    }

    function initTestCase() {
        before = snapshot()   // the application palette is still the platform's
        cleanup()
    }
    function cleanup() {
        Settings.reset("appearance/theme")
        Settings.reset("appearance/accent")
    }
    function cleanupTestCase() {
        MockPalette.restore()
    }

    function test_existingPalettesAreUnchanged() {
        const keys = Object.keys(Golden.palettes)
        compare(keys.length, Theme.themeModes.length * Theme.accentNames.length)
        for (const key of keys) {
            const parts = key.split("/")
            const expected = Golden.palettes[key]
            const actual = Theme.paletteFor(parts[0], parts[1])
            compare(Object.keys(actual).sort().join(), Object.keys(expected).sort().join(), key + " roles")
            for (const role in expected)
                compare(actual[role], expected[role], key + " " + role)
        }
    }

    function test_followsBreezeLight() {
        useScheme(breezeLight)
        choose("systemColors")
        compare(Theme.mode, "systemColors")
        verify(!Theme.dark)
        compare(hex(Theme.bg), breezeLight.window)
        compare(hex(Theme.surface), breezeLight.base)
        compare(hex(Theme.text), breezeLight.windowText)
        // #f7f7f7 hardly shows on white, so surfaceAlt is a step towards the
        // text that shows on the window too (search fields sit there).
        verify(ratio(Theme.surfaceAlt, Theme.surface) >= Theme.systemRules.altStep)
        verify(ratio(Theme.surfaceAlt, Theme.bg) >= Theme.systemRules.altStep)
        // Breeze's highlight is too light to read as text on the window:
        // same hue, darker - a routine tweak, so no note on the stock scheme.
        const highlight = Theme.hexColour(breezeLight.highlight)
        fuzzyCompare(Theme.accent.hsvHue, highlight.hsvHue, 0.01)
        verify(luminance(Theme.accent) < luminance(highlight))
        verify(!Theme.systemColoursAdjusted)
        verifyReadable("Breeze Light")
    }

    function test_followsBreezeDark() {
        useScheme(breezeDark)
        choose("systemColors")
        verify(Theme.dark)
        compare(hex(Theme.bg), breezeDark.window)
        compare(hex(Theme.surface), breezeDark.base)
        // alternateBase is 1.05:1 from the window: fields step lighter instead.
        verify(ratio(Theme.surfaceAlt, Theme.surface) >= Theme.systemRules.altStep)
        verify(ratio(Theme.surfaceAlt, Theme.bg) >= Theme.systemRules.altStep)
        compare(hex(Theme.text), breezeDark.windowText)
        compare(hex(Theme.accent), breezeDark.highlight)
        // White on Breeze blue is 2.4:1; the text on accent fills goes dark.
        verify(hex(Theme.textOnAccent) !== breezeDark.highlightedText)
        verify(!Theme.systemColoursAdjusted) // routine, not worth a note
        // Breeze Dark's `mid` is the window colour; the divider must still show.
        verify(ratio(Theme.outline, Theme.bg) >= Theme.systemRules.outlineMin, "outline on bg")
        verify(ratio(Theme.outline, Theme.surface) >= Theme.systemRules.outlineMin, "outline on surface")
        verifyReadable("Breeze Dark")
    }

    function test_wellBehavedSchemeIsUsedAsItIs() {
        useScheme(wellBehaved)
        choose("systemColors")
        compare(hex(Theme.bg), wellBehaved.window)
        compare(hex(Theme.surface), wellBehaved.base)
        compare(hex(Theme.surfaceAlt), wellBehaved.alternateBase)
        compare(hex(Theme.text), wellBehaved.windowText)
        compare(hex(Theme.accent), wellBehaved.highlight)
        compare(hex(Theme.textOnAccent), wellBehaved.highlightedText)
        compare(hex(Theme.outline), wellBehaved.mid)
        verify(!Theme.systemColoursAdjusted)
        verifyReadable("well-behaved")
    }

    function test_unreadableSchemeIsMadeReadable() {
        useScheme(unreadable)
        choose("systemColors")
        verify(Theme.systemColoursAdjusted)
        verifyReadable("unreadable")
        verify(ratio(Theme.outline, Theme.bg) >= Theme.systemRules.outlineMin, "outline on bg")
    }

    function test_followsSchemeChangesWithoutRestart() {
        useScheme(breezeLight)
        choose("systemColors")
        compare(hex(Theme.bg), breezeLight.window)
        verify(!Theme.dark)
        useScheme(breezeDark)
        compare(hex(Theme.bg), breezeDark.window)
        compare(hex(Theme.accent), breezeDark.highlight)
        verify(Theme.dark)
        useScheme(aubergineAmber)
        compare(hex(Theme.bg), aubergineAmber.window)
        compare(hex(Theme.accent), aubergineAmber.highlight)
        verifyReadable("Aubergine and amber")
    }

    function test_switchingBackRestoresEveryExistingTheme() {
        useScheme(unreadable)   // a desktop palette must not leak into Akroa's own themes
        choose("systemColors", "ink")
        verify(Theme.systemColoursAdjusted)
        const after = snapshot()
        for (const key in before) {
            for (const r of roles)
                compare(after[key][r], before[key][r], key + " " + r)
        }
        verify(!Theme.systemColoursAdjusted)
    }

    function test_accentChoiceIsKeptButDisabled() {
        const row = createTemporaryObject(settingRow, testCase, { setting: findSetting("appearance/accent"), width: 400 })
        choose("light", "oxblood")
        verify(row.available)
        choose("systemColors")
        verify(!row.available)
        verify(!row.enabled)
        compare(Settings.value("appearance/accent"), "oxblood")
        choose("dark")
        verify(row.available)
        compare(Theme.palette.accent, Theme.accents.oxblood.dark.accent)
    }

    function test_themeRowNotesAdjustedColours() {
        const row = createTemporaryObject(settingRow, testCase, { setting: findSetting("appearance/theme"), width: 400 })
        useScheme(unreadable)
        compare(row.note, "")
        choose("systemColors")
        compare(row.label(Settings.value("appearance/theme")), "System colours")
        compare(row.note, "Some colours were adjusted to stay readable.")
        useScheme(wellBehaved)
        compare(row.note, "")
    }

    function test_systemColoursAreOfferedOnDesktopsOnly() {
        const theme = findSetting("appearance/theme")
        const sheet = createTemporaryObject(choiceSheet, testCase, { setting: theme })
        const values = platform => sheet.offered(theme.choices, platform).map(c => c.value).join()
        compare(values("linux"), existingThemes.join() + ",systemColors")
        compare(values("windows"), existingThemes.join() + ",systemColors")
        compare(values("android"), existingThemes.join())
    }

    function test_everyScreen_data() {
        const rows = []
        for (const s of sizes) {
            for (const r of routes)
                rows.push({ tag: s.tag + "/" + r, w: s.w, h: s.h, route: r })
        }
        return rows
    }
    function test_everyScreen(data) {
        useScheme(aubergineAmber)
        choose("systemColors")
        const win = createTemporaryObject(mainComponent, null, { width: data.w, height: data.h })
        verify(win !== null)
        tryCompare(Player, "hasBook", true)
        win.openRoute(data.route)
        wait(60)
        compare(Theme.mode, "systemColors")
        win.goBack()
    }
}
