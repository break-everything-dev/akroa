// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtTest
import Dogear.Backend
import Dogear.Ui

// Every screen and sheet opens at every size class without warnings (the
// test runner fails the run on any QML warning), in the default and empty
// scenarios, and the shell picks the right navigation for each size.
TestCase {
    id: testCase
    name: "Screens"
    when: windowShown

    Component {
        id: mainComponent
        Main {}
    }

    readonly property var sizes: [
        { tag: "compact", w: 412, h: 915 },
        { tag: "medium", w: 800, h: 1280 },
        { tag: "expanded", w: 1440, h: 900 }
    ]
    readonly property var routes: [
        "home", "library", "book:7", "book:24", "book:17", "player", "sheet:speed", "sheet:sleep",
        "sheet:chapters", "sheet:bookmarks", "settings", "settings:playback", "settings:sound",
        "settings:appearance", "discover", "downloads", "person", "person:104", "series", "series:1",
        "catalog:treasure-island", "catalog:pride-and-prejudice", "catalog:jane-eyre:download", "edit"
    ]

    function test_routes_data() {
        const rows = []
        for (const s of sizes) {
            for (const r of routes)
                rows.push({ tag: s.tag + "/" + r, w: s.w, h: s.h, route: r })
        }
        return rows
    }
    function test_routes(data) {
        const win = createTemporaryObject(mainComponent, null, { width: data.w, height: data.h })
        verify(win !== null)
        tryCompare(Player, "hasBook", true)
        win.openRoute(data.route)
        wait(60)
        compare(Adaptive.compact, data.w < 600)
        if (data.route.startsWith("sheet:"))
            verify(win.activeSheet !== null, "a sheet is open")
        const backHandled = win.goBack()
        verify(backHandled || data.route === "home" || (data.route === "player" && Adaptive.expanded),
               "back does something on " + data.route)
    }

    function test_emptyScenario_data() {
        return sizes.map(s => ({ tag: s.tag, w: s.w, h: s.h }))
    }
    function test_emptyScenario(data) {
        MockScenario.name = "empty"
        const win = createTemporaryObject(mainComponent, null, { width: data.w, height: data.h })
        verify(win !== null)
        verify(Library.isEmpty)
        for (const r of ["home", "library", "player", "settings"]) {
            win.openRoute(r)
            wait(30)
        }
        MockScenario.name = "default"
        tryCompare(Player, "hasBook", true)
    }

    function test_navigationFollowsSizeClass() {
        const win = createTemporaryObject(mainComponent, null, { width: 412, height: 915 })
        compare(Adaptive.sizeClass, 0)
        compare(win.playerDocked, false)
        win.width = 800
        tryCompare(Adaptive, "sizeClass", 1)
        win.width = 1440
        tryCompare(Adaptive, "sizeClass", 2)
        tryCompare(Player, "hasBook", true)
        compare(win.playerDocked, true)
    }
}
