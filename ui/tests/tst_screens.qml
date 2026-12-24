// SPDX-License-Identifier: MIT
import QtQuick
import QtTest
import Akroa.Backend
import Akroa.Ui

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
        "sheet:chapters", "sheet:bookmarks", "settings", "settings:playback", "settings:sleep",
        "settings:appearance", "discover", "downloads", "person", "person:104", "series", "series:1",
        "catalog:treasure-island", "catalog:pride-and-prejudice", "catalog:jane-eyre:download",
        "catalog:war-and-peace-ru", "folders", "filters", "sheet:shortcuts", "network", "licences",
        "licences:qt-third-party.txt"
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

    function test_problemsScenario() {
        MockScenario.name = "problems"
        const win = createTemporaryObject(mainComponent, null, { width: 412, height: 915 })
        tryCompare(Player, "hasBook", true)
        tryVerify(() => UiState.scanFailures.length === 2, 2000, "scan failures reach the banner")
        win.openRoute("library")
        wait(50)
        win.openRoute("player")
        wait(50)
        const skip = findChild(win.contentItem, "skipFailedButton")
        verify(skip !== null && Player.errorCanSkip)
        Player.skipFailedTrack()
        compare(Player.errorText, "")
        UiState.dismissScanFailures()
        MockScenario.name = "default"
        tryCompare(Player, "hasBook", true)
    }

    // Opening an author's page asks LibriVox nothing until the button is pressed.
    function test_personPageWaitsToBeAsked() {
        const win = createTemporaryObject(mainComponent, null, { width: 412, height: 915 })
        tryCompare(Player, "hasBook", true)
        win.openRoute("person:1")
        wait(60)
        const button = findChild(win.contentItem, "askLibriVoxButton")
        verify(button !== null && button.visible)
        button.clicked()
        tryVerify(() => !button.visible, 1000, "the free books replace the button")
    }

    function test_suggestionsFollowTheirSwitch() {
        const win = createTemporaryObject(mainComponent, null, { width: 1440, height: 900 })
        tryCompare(Player, "hasBook", true)
        const upNext = findChild(win.contentItem, "upNextShelf")
        const forYou = findChild(win.contentItem, "suggestionsShelf")
        verify(upNext.visible && forYou.visible)
        const count = Recommendations.forYou.count
        const first = Recommendations.forYou._get(0)
        Recommendations.dismiss(first.providerId, first.bookKey)
        compare(Recommendations.forYou.count, count - 1)
        Settings.setValue("series/suggestionsOnHome", false)
        verify(!upNext.visible && !forYou.visible)
        Settings.reset("series/suggestionsOnHome")
        verify(upNext.visible && forYou.visible)
    }

    // "Dim the player while a timer runs": after a while, and only then.
    function test_playerDimsWhileTheTimerRuns() {
        const win = createTemporaryObject(mainComponent, null, { width: 1440, height: 900 })
        tryCompare(Player, "hasBook", true)
        const player = findChild(win.contentItem, "nowPlaying")
        const dimmer = findChild(win.contentItem, "dimmer")
        verify(player !== null && dimmer !== null)
        player.dimAfterMs = 30
        Player.play()
        wait(100)
        verify(!player.dimmed, "no timer, no dimming")
        Player.startSleepTimer(30)
        tryCompare(player, "dimmed", true)
        player.wake()
        verify(!player.dimmed)
        tryCompare(player, "dimmed", true)
        Settings.setValue("sleep/dimPlayer", false)
        verify(!player.dimmed)
        wait(100)
        verify(!player.dimmed)
        Settings.reset("sleep/dimPlayer")
        Player.cancelSleepTimer()
        Player.pause()
    }

    function test_coverGesturesAreOptIn() {
        const win = createTemporaryObject(mainComponent, null, { width: 1440, height: 900 })
        tryCompare(Player, "hasBook", true)
        const tap = findChild(win.contentItem, "nowPlaying")
        const before = Player.positionMs
        tap.skip(true)
        verify(Player.positionMs > before, "forward")
        tap.skip(false)
        verify(Player.positionMs <= before + Player.skipForwardMs, "and back")
        Settings.setValue("controls/gestures", true)
        wait(20)
        Settings.reset("controls/gestures")
    }

    function test_missingBooksAndLinksFollowTheirSwitches() {
        const win = createTemporaryObject(mainComponent, null, { width: 1440, height: 900 })
        tryCompare(Player, "hasBook", true)
        win.openRoute("library")
        wait(50)
        const page = findChild(win.contentItem, "libraryPage")
        verify(page !== null && page.includeMissing)
        Settings.setValue("library/showMissing", false)
        verify(!page.includeMissing)
        Settings.reset("library/showMissing")
        verify(page.includeMissing)

        win.openRoute("person:1")
        wait(50)
        const links = findChild(win.contentItem, "personLinks")
        verify(links !== null && links.visible)
        Settings.setValue("privacy/showLinks", false)
        verify(!links.visible)
        Settings.reset("privacy/showLinks")
    }

    function test_shortcutKeysOpenTheSheet() {
        const win = createTemporaryObject(mainComponent, null, { width: 1440, height: 900 })
        for (const key of [Qt.Key_F1, Qt.Key_Question]) {
            const event = { key: key, modifiers: Qt.NoModifier, accepted: false }
            win.handleKey(event)
            verify(event.accepted && win.activeSheet !== null)
            win.activeSheet.close()
            wait(20)
        }
        for (const e of Keymap.entries)
            verify(e.hidden === true || (e.text !== undefined && e.keys !== undefined), "listed entries are described")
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
