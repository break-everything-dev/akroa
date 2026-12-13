// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import Dogear.Backend
import Dogear.Ui

// Guards two regressions:
// 1. Every list the backend hands to the UI is a C++ QAbstractItemModel
//    (count + roles), as in the real backend, never QML's ListModel; the UI
//    must not depend on ListModel-only API such as get(). The mock declares
//    these properties as `var`, so Dogear.Ui compiles without assuming a type.
// 2. The live Theme roles carry the palette values (roles once named
//    `onAccent…` were read as signal handlers and stayed black), and icons
//    and labels on filled and tonal buttons have enough contrast.
TestCase {
    id: testCase
    name: "ModelsAndTheme"
    when: windowShown

    Component { id: bookList; BookListModel {} }
    Component { id: facets; FacetModel {} }
    Component { id: search; CatalogSearch { query: "a" } }
    Component { id: browse; CatalogBrowse {} }
    Component { id: genres; CatalogGenres {} }
    Component { id: details; BookDetails { bookId: 7 } }
    Component { id: catalogDetails; CatalogBookDetails { bookKey: "treasure-island" } }
    Component { id: person; PersonDetails { personId: 3 } }
    Component { id: series; SeriesDetails { seriesId: 3 } }
    Component { id: iconButton; IconButton { iconName: "play" } }
    Component { id: textButton; Button { text: "Resume" } }
    Component {
        id: tile
        BookTile {
            bookId: 24; title: "Анна Каренина"; authors: "Лев Толстой"; coverUrl: ""; progress: 0
            readingStatus: ReadingStatus.NotStarted; available: true; remainingMs: 0; seriesName: ""
            seriesSequence: 0; offline: false
        }
    }

    function test_facetAndSourceFilters() {
        const m = createTemporaryObject(bookList, testCase, { facetKind: FacetKind.Authors, facetValue: "Jane Austen" })
        tryCompare(m, "count", 3)
        m.facetKind = FacetKind.Series
        m.facetValue = "Oz"
        tryCompare(m, "count", 3)
        m.facetKind = -1
        m.sourceFilter = 1
        tryCompare(m, "count", 2)
        m.sourceFilter = -1
        m.includeMissing = false
        tryVerify(() => m.count === Library.bookCount - Library.missingBooks.count)
    }

    function test_offlineIsNotMissing() {
        const t = createTemporaryObject(tile, testCase, { offline: true })
        compare(t.badgeText, "Storage offline")
        compare(t.statusLine, "Лев Толстой", "the author stays visible")
        t.offline = false
        t.available = false
        compare(t.badgeText, "Missing")
    }

    function isItemModel(m) {
        return m !== null && m !== undefined && typeof m.rowCount === "function"
               && typeof m.count === "number" && typeof m.get === "undefined"
    }

    function test_singletonModels() {
        const models = {
            "Library.continueListening": Library.continueListening, "Library.recentlyAdded": Library.recentlyAdded,
            "Library.recentlyFinished": Library.recentlyFinished, "Library.missingBooks": Library.missingBooks,
            "Library.roots": Library.roots, "Player.chapters": Player.chapters, "Player.bookmarks": Player.bookmarks,
            "App.notices": App.notices, "Recommendations.forYou": Recommendations.forYou,
            "Recommendations.upNextInSeries": Recommendations.upNextInSeries, "Catalog.providers": Catalog.providers,
            "Downloads.items": Downloads.items
        }
        for (const name in models)
            verify(isItemModel(models[name]), name + " is a QAbstractItemModel without ListModel API")
        verify(Library.continueListening.count > 0)
        compare(Library.continueListening.rowCount(), Library.continueListening.count)
    }

    function test_instantiableModels() {
        for (const c of [bookList, facets, search, browse, genres])
            verify(isItemModel(createTemporaryObject(c, testCase)), "instantiable list type")
        const d = createTemporaryObject(details, testCase)
        for (const m of [d.chapters, d.bookmarks, d.links, d.tags, d.authorsModel, d.narratorsModel])
            verify(isItemModel(m))
        const c = createTemporaryObject(catalogDetails, testCase)
        for (const m of [c.authorsModel, c.sections, c.links])
            verify(isItemModel(m))
        verify(c.sections.count > 0)
        const p = createTemporaryObject(person, testCase)
        for (const m of [p.links, p.written, p.narrated])
            verify(isItemModel(m))
        const s = createTemporaryObject(series, testCase)
        verify(isItemModel(s.books))
        verify(s.gaps.length > 0, "Oz has a gap with a free catalogue book")
    }

    // ---- theme ----
    function luminance(c) {
        const f = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
    }
    function ratio(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }

    function test_liveRoles_data() {
        return ["light", "sepia", "dark", "black", "highContrast"].map(t => ({ tag: t, theme: t }))
    }
    function test_liveRoles(data) {
        Settings.setValue("appearance/theme", data.theme)
        const p = Theme.paletteFor(Theme.mode, String(Theme.accentChoice.value))
        const roles = [["bg", "bg"], ["surface", "surface"], ["surfaceAlt", "surfaceAlt"], ["text", "text"],
                       ["textMuted", "textMuted"], ["accent", "accent"], ["accentSoft", "accentSoft"],
                       ["textOnAccent", "onAccent"], ["textOnAccentSoft", "onAccentSoft"], ["danger", "danger"],
                       ["textOnDanger", "onDanger"], ["inverseSurface", "inverseSurface"],
                       ["inverseText", "inverseText"], ["inverseAccent", "inverseAccent"]]
        for (const r of roles)
            compare(String(Theme[r[0]]).toLowerCase(), p[r[1]].toLowerCase(), "Theme." + r[0])

        for (const kind of ["filled", "tonal"]) {
            const b = createTemporaryObject(iconButton, testCase, { kind: kind })
            verify(ratio(b.iconColor, b.fillColor) >= 4.5, "%1 icon button in %2: %3:1".arg(kind).arg(data.theme).arg(ratio(b.iconColor, b.fillColor).toFixed(2)))
        }
        for (const kind of ["filled", "tonal", "danger"]) {
            const b = createTemporaryObject(textButton, testCase, { kind: kind })
            verify(ratio(b.contentColor, b.fillColor) >= 4.5, "%1 button in %2".arg(kind).arg(data.theme))
        }
        Settings.reset("appearance/theme")
    }
}
