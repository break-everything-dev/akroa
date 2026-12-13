// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import Dogear.Backend

// Design tokens. Every colour, font, size, radius and duration used by the
// controls and screens comes from here. Choices are read through the
// Settings backend; nothing here is persisted by the UI.
//
// Direction: bookbinding. Light themes are cool paper with ink and a
// bookcloth-green accent; dark themes are deep green-black with a gilt
// accent, like lettering on a spine. Titles are set in a book face
// (Dogear Serif = Literata), everything else in a hyper-legible sans
// (Dogear Sans = Atkinson Hyperlegible Next, tabular figures).
QtObject {
    id: theme

    // ---- choices ----
    readonly property Setting themeChoice: Setting { key: "appearance/theme" }
    readonly property Setting darkStyleChoice: Setting { key: "appearance/darkStyle" }
    readonly property Setting accentChoice: Setting { key: "appearance/accent" }
    readonly property Setting textScaleChoice: Setting { key: "appearance/textScale" }
    readonly property Setting reduceMotionChoice: Setting { key: "accessibility/reduceMotion" }
    readonly property Setting largeControlsChoice: Setting { key: "accessibility/largerPlayerControls" }

    readonly property bool systemDark: App.systemColorScheme === "dark"
    readonly property string mode: modeFor(String(themeChoice.value), systemDark,
                                           App.systemHighContrast, String(darkStyleChoice.value))
    readonly property bool dark: palette.dark
    // System colours under the OS high-contrast flag keep the desktop's
    // (high-contrast) scheme and hold text to 7:1, like Dogear's own HC themes.
    readonly property bool highContrast: mode === "hcLight" || mode === "hcDark"
                                         || (mode === "systemColors" && App.systemHighContrast)
    readonly property var palette: paletteFor(mode, String(accentChoice.value))
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft

    // ---- colour roles ----
    readonly property color bg: palette.bg                     // window and page background
    readonly property color surface: palette.surface           // cards, sheets, bars
    readonly property color surfaceAlt: palette.surfaceAlt     // fields, tracks, quiet fills
    readonly property color outline: palette.outline           // hairlines and dividers (decorative)
    readonly property color outlineStrong: palette.outlineStrong // control boundaries, >= 3:1
    readonly property color text: palette.text
    readonly property color textMuted: palette.textMuted
    readonly property color accent: palette.accent             // primary actions, current state
    readonly property color textOnAccent: palette.onAccent
    readonly property color accentSoft: palette.accentSoft     // selected and tonal fills
    readonly property color textOnAccentSoft: palette.onAccentSoft
    readonly property color danger: palette.danger
    readonly property color textOnDanger: palette.onDanger
    readonly property color success: palette.success
    readonly property color warning: palette.warning
    readonly property color inverseSurface: palette.inverseSurface // snackbars, tooltips
    readonly property color inverseText: palette.inverseText
    readonly property color inverseAccent: palette.inverseAccent
    readonly property color focusRing: highContrast ? text : accent
    readonly property color hover: Qt.rgba(text.r, text.g, text.b, 0.08)
    readonly property color pressed: Qt.rgba(text.r, text.g, text.b, 0.14)
    readonly property color scrim: mode === "systemColors" ? Qt.rgba(0, 0, 0, dark ? 0.62 : 0.42)
                                   : dark ? Qt.rgba(0, 0, 0, 0.62) : Qt.rgba(0.09, 0.13, 0.12, 0.42)

    // Generated covers: cloth colour and ink, chosen per title.
    readonly property var coverPalette: [
        { cloth: "#2F4B3C", ink: "#E9D8A6" }, { cloth: "#7A2E3A", ink: "#F1DDB5" },
        { cloth: "#23395B", ink: "#E8EEF2" }, { cloth: "#3B3355", ink: "#E7D9B8" },
        { cloth: "#5C4A2E", ink: "#F2E6C9" }, { cloth: "#1F4E5A", ink: "#E3EFEA" },
        { cloth: "#6A3B5C", ink: "#F3DDE8" }, { cloth: "#2B2B2B", ink: "#EDE6D6" }
    ]

    readonly property var themeModes: ["light", "sepia", "dark", "black", "hcLight", "hcDark"]
    readonly property var accentNames: ["binding", "oxblood", "ink", "plum"]

    readonly property var bases: ({
        light: { dark: false, bg: "#F6F7F4", surface: "#FFFFFF", surfaceAlt: "#E9ECE6", outline: "#D5DAD2",
                 outlineStrong: "#77827B", text: "#17211E", textMuted: "#525E58", danger: "#A8321F",
                 onDanger: "#FFFFFF", success: "#1F6B3A", warning: "#7A5200",
                 inverseSurface: "#26312C", inverseText: "#EEF2EF" },
        sepia: { dark: false, bg: "#F1E7D3", surface: "#F9F2E2", surfaceAlt: "#E6DAC1", outline: "#D3C4A5",
                 outlineStrong: "#85714E", text: "#33291D", textMuted: "#5F5240", danger: "#9C2F1D",
                 onDanger: "#FFFFFF", success: "#1F6235", warning: "#734B00",
                 inverseSurface: "#3A3024", inverseText: "#F6EEDD" },
        dark: { dark: true, bg: "#111916", surface: "#18221E", surfaceAlt: "#212D28", outline: "#2D3B35",
                outlineStrong: "#71847B", text: "#E9EEEA", textMuted: "#A6B4AD", danger: "#FF8A75",
                onDanger: "#3B0A02", success: "#7FD49B", warning: "#F0C060",
                inverseSurface: "#E4EAE6", inverseText: "#17211E" },
        black: { dark: true, bg: "#000000", surface: "#0B0F0D", surfaceAlt: "#151B18", outline: "#242D29",
                 outlineStrong: "#6B7B73", text: "#DDE3DF", textMuted: "#9BA8A1", danger: "#F58573",
                 onDanger: "#330802", success: "#78CC94", warning: "#E6B85C",
                 inverseSurface: "#DDE3DF", inverseText: "#0B0F0D" },
        hcLight: { dark: false, bg: "#FFFFFF", surface: "#FFFFFF", surfaceAlt: "#EFEFEF", outline: "#000000",
                   outlineStrong: "#000000", text: "#000000", textMuted: "#2E2E2E", danger: "#8A0000",
                   onDanger: "#FFFFFF", success: "#004D1A", warning: "#4D3300",
                   accent: "#00358A", onAccent: "#FFFFFF", accentSoft: "#D9E6FF", onAccentSoft: "#001F52",
                   inverseSurface: "#000000", inverseText: "#FFFFFF", inverseAccent: "#FFD60A" },
        hcDark: { dark: true, bg: "#000000", surface: "#000000", surfaceAlt: "#1C1C1C", outline: "#FFFFFF",
                  outlineStrong: "#FFFFFF", text: "#FFFFFF", textMuted: "#E2E2E2", danger: "#FFA394",
                  onDanger: "#000000", success: "#8CF0AB", warning: "#FFD675",
                  accent: "#FFD60A", onAccent: "#000000", accentSoft: "#3D3300", onAccentSoft: "#FFE97A",
                  inverseSurface: "#FFFFFF", inverseText: "#000000", inverseAccent: "#00358A" }
    })
    readonly property var accents: ({
        binding: { light: { accent: "#1F5A4A", onAccent: "#FFFFFF", accentSoft: "#D3E6DD", onAccentSoft: "#12382E" },
                   dark: { accent: "#E2B45C", onAccent: "#1C1503", accentSoft: "#3A3118", onAccentSoft: "#F3D9A0" } },
        oxblood: { light: { accent: "#8B2635", onAccent: "#FFFFFF", accentSoft: "#F3D9DC", onAccentSoft: "#5A1520" },
                   dark: { accent: "#F29B9B", onAccent: "#3A0A10", accentSoft: "#47202A", onAccentSoft: "#FFD5D5" } },
        ink: { light: { accent: "#27508F", onAccent: "#FFFFFF", accentSoft: "#DCE5F5", onAccentSoft: "#14305C" },
               dark: { accent: "#9DBBF2", onAccent: "#0D1E3D", accentSoft: "#1F2D47", onAccentSoft: "#D3E0FA" } },
        plum: { light: { accent: "#6A3B7C", onAccent: "#FFFFFF", accentSoft: "#EADCF0", onAccentSoft: "#42204F" },
                dark: { accent: "#D4A8E6", onAccent: "#2B1236", accentSoft: "#382640", onAccentSoft: "#EED8F7" } }
    })

    // Text/background pairs that must meet WCAG contrast in every theme
    // (checked by tests/tst_contrast.qml). [foreground, background, minimum]
    readonly property var contrastPairs: [
        ["text", "bg", 4.5], ["text", "surface", 4.5], ["text", "surfaceAlt", 4.5],
        ["textMuted", "bg", 4.5], ["textMuted", "surface", 4.5], ["textMuted", "surfaceAlt", 4.5],
        ["accent", "bg", 4.5], ["accent", "surface", 4.5], ["accent", "surfaceAlt", 3.0],
        ["onAccent", "accent", 4.5], ["onAccentSoft", "accentSoft", 4.5], ["text", "accentSoft", 4.5],
        ["danger", "bg", 4.5], ["danger", "surface", 4.5], ["onDanger", "danger", 4.5],
        ["success", "surface", 4.5], ["warning", "surface", 4.5], ["warning", "surfaceAlt", 4.5],
        ["inverseText", "inverseSurface", 4.5], ["inverseAccent", "inverseSurface", 4.5],
        ["outlineStrong", "bg", 3.0], ["outlineStrong", "surface", 3.0], ["outlineStrong", "surfaceAlt", 3.0]
    ]

    function modeFor(choice, sysDark, sysHighContrast, darkStyle) {
        if (choice === "systemColors")
            return "systemColors"
        if (choice === "highContrast" || (choice === "system" && sysHighContrast))
            return sysDark ? "hcDark" : "hcLight"
        if (choice === "system")
            return sysDark ? (darkStyle === "black" ? "black" : "dark") : "light"
        return bases[choice] !== undefined ? choice : "light"
    }
    function paletteFor(mode, accentName) {
        if (mode === "systemColors")
            return systemColours || systemColoursFor(desktopRoles(), App.systemHighContrast)
        const base = bases[mode] || bases.light
        const p = Object.assign({}, base)
        if (base.accent === undefined) {
            const a = accents[accentName] || accents.binding
            Object.assign(p, base.dark ? a.dark : a.light)
            p.inverseAccent = base.dark ? a.light.accent : a.dark.accent
        }
        return p
    }

    // ---- System colours: the desktop's colour scheme ----
    // KDE colour schemes and Windows' colours reach Qt as the application
    // palette; the backend's App.desktopPalette carries it and notifies on
    // every change, so these bindings follow without a restart. (QML's
    // SystemPalette is not used: on Qt 6.12 it takes a new palette without
    // notifying bindings.) Rules
    // (docs/ux/ux-spec.md §8):
    //  window → bg; base → surface; alternateBase → surfaceAlt; windowText →
    //  text; text halfway to placeholderText → textMuted; highlight → accent;
    //  highlightedText → onAccent; the first of mid/midlight/light/dark that
    //  shows but stays quiet → outline. Everything else is derived below.
    //  Each foreground is then checked with the WCAG maths of tst_contrast
    //  against every background it is used on and, when short, moved towards
    //  black (light backgrounds) or white (dark ones) until it passes.
    readonly property var systemColours: mode === "systemColors"
                                         ? systemColoursFor(desktopRoles(), App.systemHighContrast) : null
    // True when a colour the desktop pairs itself (window text, highlight,
    // highlighted text) had to move to stay readable. Settings says so.
    readonly property bool systemColoursAdjusted: systemColours !== null && systemColours.adjusted

    readonly property var systemRules: ({
        midLuminance: 0.179,    // black and white text contrast equally on this luminance
        nearBlack: 0.03,        // luminance below which a dark tone steps lighter, not darker
        nearWhite: 0.85,        // luminance above which a light tone steps darker, not lighter
        steps: 100,             // resolution of every move from one colour towards another
        surfaceStep: 1.04,      // minimum contrast ratio surface : bg, so cards separate
        altStep: 1.08,          // minimum surfaceAlt : surface and : bg, so tracks and fields show
        outlineMin: 1.25,       // decorative outline : bg and surface, so dividers show ...
        outlineMax: 3.0,        // ... without becoming a strong boundary
        mutedShare: 0.5,        // textMuted = text moved this far towards placeholderText
        softTint: 0.2,          // share of highlight in accentSoft (lowered if text needs it)
        inverseTone: 0.08       // inverseSurface = text moved this far towards bg
    })

    function desktopRoles() {
        const s = App.desktopPalette
        return { window: s.window, windowText: s.windowText, base: s.base, alternateBase: s.alternateBase,
                 placeholderText: s.placeholderText, highlight: s.highlight, highlightedText: s.highlightedText,
                 light: s.light, midlight: s.midlight, mid: s.mid, dark: s.dark }
    }
    function hexColour(hex) {
        return Qt.rgba(parseInt(hex.substr(1, 2), 16) / 255, parseInt(hex.substr(3, 2), 16) / 255,
                       parseInt(hex.substr(5, 2), 16) / 255, 1)
    }
    // Colours are kept at 8 bits per channel so the checks here match the
    // "#rrggbb" values the tests (and the screen) see.
    function mixColours(a, b, t) {
        const q = v => Math.round(v * 255) / 255
        return Qt.rgba(q(a.r + (b.r - a.r) * t), q(a.g + (b.g - a.g) * t), q(a.b + (b.b - a.b) * t), 1)
    }
    function over(c, backdrop) { return mixColours(backdrop, c, c.a) }
    function luminance(c) {
        const f = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
    }
    function contrast(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }
    function isDarkColour(c) { return luminance(c) < systemRules.midLuminance }
    // The direction a tone of c moves in without crossing to the other side.
    function sideTone(c) {
        const l = luminance(c)
        if (isDarkColour(c))
            return l < systemRules.nearBlack ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1)
        return l > systemRules.nearWhite ? Qt.rgba(0, 0, 0, 1) : Qt.rgba(1, 1, 1, 1)
    }
    // The first colour from `from` towards `to` that reaches `minimum`
    // against every one of `backgrounds`.
    function toneFrom(from, to, backgrounds, minimum) {
        for (let i = 0; i <= systemRules.steps; ++i) {
            const c = mixColours(from, to, i / systemRules.steps)
            if (backgrounds.every(b => contrast(c, b) >= minimum))
                return c
        }
        return to
    }
    // fg, or the nearest colour towards black or white that meets every
    // [background, minimum]. The direction follows the first background, so
    // 4.5:1 is always reached when the backgrounds share a side (they do:
    // surfaces are kept on bg's side).
    function readableOn(fg, pairs) {
        const target = isDarkColour(pairs[0][0]) ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1)
        for (let i = 0; i <= systemRules.steps; ++i) {
            const c = mixColours(fg, target, i / systemRules.steps)
            if (pairs.every(p => contrast(c, p[0]) >= p[1]))
                return c
        }
        return target
    }
    function firstVisibleLine(candidates, backgrounds) {
        for (const c of candidates) {
            if (backgrounds.every(b => contrast(c, b) >= systemRules.outlineMin && contrast(c, b) <= systemRules.outlineMax))
                return c
        }
        return null
    }

    // Dogear's roles from the desktop palette `d` (colours as SystemPalette
    // gives them). Values are "#rrggbb" like the built-in palettes.
    function systemColoursFor(d, sysHighContrast) {
        const r = systemRules
        const min = sysHighContrast ? 7 : 4.5
        const bg = over(d.window, Qt.rgba(0, 0, 0, 1))
        const dark = isDarkColour(bg)   // light or dark from the scheme's own window colour
        const onBgSide = c => isDarkColour(c) === dark

        let surface = over(d.base, bg)
        if (!onBgSide(surface) || contrast(surface, bg) < r.surfaceStep)
            surface = toneFrom(bg, sideTone(bg), [bg], r.surfaceStep)
        let surfaceAlt = over(d.alternateBase, surface)
        // Fields and tracks sit on bg as well as on surface: they must show on both.
        if (!onBgSide(surfaceAlt) || contrast(surfaceAlt, surface) < r.altStep || contrast(surfaceAlt, bg) < r.altStep)
            surfaceAlt = toneFrom(surface, sideTone(surface), [surface, bg], r.altStep)

        const surfaces = [[bg, min], [surface, min], [surfaceAlt, min]]
        const windowText = over(d.windowText, bg)
        const text = readableOn(windowText, surfaces)
        const textMuted = readableOn(mixColours(text, over(d.placeholderText, surface), r.mutedShare), surfaces)

        const highlight = over(d.highlight, surface)
        const accent = readableOn(highlight, [[bg, min], [surface, min], [surfaceAlt, 3]])
        const highlightedText = over(d.highlightedText, accent)
        const onAccent = readableOn(highlightedText, [[accent, min]])
        // Tonal fills: the strongest tint of the highlight (up to softTint)
        // that text still reads on.
        let accentSoft = surface
        for (let i = Math.round(r.softTint * r.steps); i > 0; --i) {
            const c = mixColours(surface, highlight, i / r.steps)
            if (contrast(text, c) >= min) {
                accentSoft = c
                break
            }
        }
        const onAccentSoft = readableOn(mixColours(text, accent, 0.5), [[accentSoft, min]])

        const lines = [d.mid, d.midlight, d.light, d.dark].map(c => over(c, surface))
        const outline = firstVisibleLine(lines, [bg, surface])
                        || toneFrom(surface, sideTone(surface), [bg, surface], r.outlineMin)
        const outlineStrong = readableOn(outline, [[bg, 3], [surface, 3], [surfaceAlt, 3]])

        // Status colours: QPalette has none, so Dogear's own (light or dark
        // set) are checked against the desktop's surfaces.
        const own = dark ? bases.dark : bases.light
        const danger = readableOn(hexColour(own.danger), surfaces)
        const onDanger = readableOn(hexColour(own.onDanger), [[danger, min]])
        const success = readableOn(hexColour(own.success), surfaces)
        const warning = readableOn(hexColour(own.warning), surfaces)

        // Snackbars and tooltips: a surface in the text colour.
        const inverseSurface = mixColours(text, bg, r.inverseTone)
        const inverseText = readableOn(bg, [[inverseSurface, min]])
        const inverseAccent = readableOn(highlight, [[inverseSurface, min]])

        const moved = (a, b) => String(a) !== String(b)
        const p = { dark: dark, accent, onAccent, accentSoft, onAccentSoft, bg, surface, surfaceAlt, outline,
                    outlineStrong, text, textMuted, danger, onDanger, success, warning,
                    inverseSurface, inverseText, inverseAccent }
        for (const k in p) {
            if (k !== "dark")
                p[k] = String(p[k])
        }
        // Only an unreadable body text is worth telling the listener about.
        // Darkening a light highlight for use as text, or picking a dark icon
        // on it, is routine (stock Breeze needs both) and stays silent.
        p.adjusted = moved(text, windowText)
        return p
    }

    // ---- type ----
    readonly property FontLoader serifRegular: FontLoader { source: "assets/fonts/DogearSerif-Regular.ttf" }
    readonly property FontLoader serifMedium: FontLoader { source: "assets/fonts/DogearSerif-Medium.ttf" }
    readonly property FontLoader sansRegular: FontLoader { source: "assets/fonts/DogearSans-Regular.ttf" }
    readonly property FontLoader sansMedium: FontLoader { source: "assets/fonts/DogearSans-Medium.ttf" }
    readonly property FontLoader sansSemiBold: FontLoader { source: "assets/fonts/DogearSans-SemiBold.ttf" }
    readonly property FontLoader iconsRegular: FontLoader { source: "assets/fonts/DogearIcons.ttf" }
    readonly property FontLoader iconsFill: FontLoader { source: "assets/fonts/DogearIconsFill.ttf" }

    readonly property string serifFamily: "Dogear Serif"
    readonly property string sansFamily: "Dogear Sans"
    readonly property string iconFamily: "Dogear Icons"
    readonly property string iconFillFamily: "Dogear Icons Fill"

    // User text scale (1.0 – 2.0); 0 in the setting means "match the device".
    readonly property real textScale: {
        const chosen = Number(textScaleChoice.value)
        const s = chosen > 0 ? chosen : App.systemTextScale
        return Math.max(0.85, Math.min(2.0, s > 0 ? s : 1))
    }
    function sp(px) { return Math.round(px * textScale) }

    // Scale (in px at 100 %): 34 / 26 / 21 serif; 17 / 16 / 14 / 13 sans.
    readonly property var fonts: ({
        display: Qt.font({ family: serifFamily, pixelSize: sp(34), weight: Font.Medium }),
        headline: Qt.font({ family: serifFamily, pixelSize: sp(26), weight: Font.Medium }),
        title: Qt.font({ family: serifFamily, pixelSize: sp(21), weight: Font.Medium }),
        titleSmall: Qt.font({ family: sansFamily, pixelSize: sp(17), weight: Font.DemiBold }),
        body: Qt.font({ family: sansFamily, pixelSize: sp(16), weight: Font.Normal }),
        bodyStrong: Qt.font({ family: sansFamily, pixelSize: sp(16), weight: Font.DemiBold }),
        bodySmall: Qt.font({ family: sansFamily, pixelSize: sp(14), weight: Font.Normal }),
        label: Qt.font({ family: sansFamily, pixelSize: sp(14), weight: Font.DemiBold }),
        caption: Qt.font({ family: sansFamily, pixelSize: sp(13), weight: Font.Medium })
    })

    // ---- space, size, shape ----
    readonly property real dp: 1   // Qt applies the device pixel ratio; 1 logical px = 1 dp
    readonly property int spaceXs: 4
    readonly property int spaceS: 8
    readonly property int spaceM: 12
    readonly property int spaceL: 16
    readonly property int spaceXl: 24
    readonly property int spaceXxl: 32
    readonly property int spaceHuge: 48

    readonly property bool largeControls: largeControlsChoice.value === true
    readonly property int touchTarget: 48
    readonly property int iconSize: 24
    readonly property int iconSmall: 20
    readonly property int playButton: largeControls ? 88 : 72
    readonly property int transportButton: largeControls ? 64 : 56
    readonly property int topBarHeight: 64
    readonly property int navBarHeight: 72
    readonly property int railWidth: 88
    readonly property int sidebarWidth: 248
    readonly property int miniPlayerHeight: 68
    readonly property int focusRingWidth: 2

    readonly property int radiusCover: 4      // books are nearly square-cornered
    readonly property int radiusSmall: 8
    readonly property int radiusMedium: 12
    readonly property int radiusCard: 18
    readonly property int radiusSheet: 26

    // Navigation labels grow with text size only up to 130 %, so five
    // destinations still fit side by side; their icons and names stay readable.
    readonly property font navLabel: Qt.font({ family: sansFamily, weight: Font.DemiBold,
                                               pixelSize: Math.round(13 * Math.min(textScale, 1.3)) })

    // Height of the text under a BookTile (two title lines, one caption).
    readonly property real tileTextHeight: fonts.bodyStrong.pixelSize * 1.3 * 2 + fonts.bodySmall.pixelSize * 1.4 + spaceS * 2 + 4

    // ---- motion ----
    readonly property bool reducedMotion: reduceMotionChoice.value === "on"
                                         || (reduceMotionChoice.value !== "off" && App.systemReducedMotion)
    readonly property int durationShort: reducedMotion ? 0 : 120
    readonly property int durationMedium: reducedMotion ? 0 : 220
    readonly property int durationLong: reducedMotion ? 0 : 360
    readonly property int easing: Easing.OutCubic
    readonly property int easingEmphasized: Easing.OutQuint
}
