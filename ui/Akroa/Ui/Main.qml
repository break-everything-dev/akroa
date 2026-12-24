// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// The application window: adaptive navigation (bottom bar / rail / sidebar),
// the page stack and back handling, the mini-player, Now Playing (full
// screen or docked), sheets, snackbars and the keyboard map. Screens talk to
// this file only through the Router singleton.
T.ApplicationWindow {
    id: window

    width: 1280
    height: 800
    minimumWidth: 320
    minimumHeight: 360
    visible: true
    title: Player.hasBook ? qsTr("%1 — Akroa").arg(Player.title) : App.name
    color: Theme.bg
    font: Theme.fonts.body

    readonly property var destinations: [
        { key: "home", label: qsTr("Home"), icon: "home" },
        { key: "library", label: qsTr("Library"), icon: "library" },
        { key: "discover", label: qsTr("Discover"), icon: "discover" },
        { key: "downloads", label: qsTr("Downloads"), icon: "downloads" },
        { key: "settings", label: qsTr("Settings"), icon: "settings" }
    ]
    property string currentDestination: ""
    property bool playerOpen: false
    readonly property bool playerDocked: Adaptive.expanded && Player.hasBook
    property var activeSheet: null
    readonly property real dockWidth: Math.round(Math.min(460, Math.max(360, window.width * 0.3)))

    Binding { target: Adaptive; property: "windowWidth"; value: window.width }
    Binding { target: Adaptive; property: "windowHeight"; value: window.height }

    Component.onCompleted: {
        // Since Qt 6.9 the window pads its content by the safe area. The parts
        // below place themselves with App.inset*, so that would be space
        // twice. An assignment here ends Qt's binding; one from C++ does not.
        for (const padding of ["topPadding", "leftPadding", "rightPadding", "bottomPadding"]) {
            if (padding in window)
                window[padding] = 0
        }
        const s = App.windowState
        if (s && s.width > 0) {
            x = s.x; y = s.y; width = s.width; height = s.height
            if (s.maximized)
                showMaximized()
        }
        navigate("home")
    }
    onClosing: App.saveWindowState({ x: x, y: y, width: width, height: height,
                                     maximized: visibility === Window.Maximized })

    // ---- navigation ----
    function pageFor(key) {
        switch (key) {
        case "home": return { page: homePage, props: {} }
        case "library": return { page: libraryPage, props: {} }
        case "settings": return { page: settingsPage, props: {} }
        case "discover": return { page: discoverPage, props: {} }
        case "downloads": return { page: downloadsPage, props: {} }
        }
        return null
    }
    function navigate(key) {
        const target = pageFor(key)
        if (!target)
            return
        if (!Adaptive.expanded)
            playerOpen = false
        currentDestination = key
        stack.clear(T.StackView.Immediate)
        stack.push(target.page, target.props, T.StackView.Immediate)
    }
    function pushPage(page, props) {
        if (!Adaptive.expanded)
            playerOpen = false
        stack.push(page, props || {})
    }
    function goBack() {
        if (activeSheet) {
            activeSheet.close()
            return true
        }
        if (playerOpen) {
            playerOpen = false
            return true
        }
        const page = stack.currentItem
        if (page && typeof page["handleBack"] === "function" && page["handleBack"]())
            return true
        if (stack.depth > 1) {
            stack.pop()
            return true
        }
        if (currentDestination !== "home") {
            navigate("home")
            return true
        }
        return false
    }
    function openPlayer() {
        if (!Player.hasBook)
            return
        if (!Adaptive.expanded)
            playerOpen = true
    }
    function focusSearch() {
        if (currentDestination !== "library" || stack.depth > 1)
            navigate("library")
        if (!Adaptive.expanded)
            playerOpen = false
        Router.searchFieldFocusRequested()
    }
    function openSettings(categoryId) {
        if (currentDestination !== "settings" || stack.depth > 1)
            navigate("settings")
        if (categoryId !== "")
            Router.settingsCategoryRequested(categoryId)
    }
    function openSheet(name, props) {
        const sheets = { speed: speedSheet, sleep: sleepSheet, chapters: chaptersSheet, bookmarks: chaptersSheet,
                         choice: choiceSheet, confirm: confirmSheet, missing: missingSheet,
                         shortcuts: shortcutsSheet, libraryFilters: libraryFilterSheet }
        const component = sheets[name]
        if (!component) {
            console.warn("Main: unknown sheet", name)
            return
        }
        if (activeSheet)
            activeSheet.close()
        const initial = Object.assign(name === "bookmarks" ? { initialTab: 1 } : {}, props || {})
        const sheet = component.createObject(window.contentItem, initial)
        sheet.closed.connect(function () {
            // The window may already be going away (its children are destroyed with it).
            if (!window || typeof sheet.destroy !== "function")
                return
            if (window.activeSheet === sheet)
                window.activeSheet = null
            sheet.destroy()
        })
        activeSheet = sheet
        sheet.open()
    }
    // Opens a screen or sheet by name; used by uishot and the tests.
    // home | library | discover | downloads | settings[:category] | book:<id> |
    // player | sheet:<name> | person | series | network
    function openRoute(route) {
        const parts = route.split(":")
        switch (parts[0]) {
        case "home": case "library": case "discover": case "downloads":
            navigate(parts[0])
            break
        case "settings":
            openSettings(parts[1] || "")
            break
        case "book":
            navigate("library")
            pushPage(bookPage, { bookId: Number(parts[1] || Player.bookId || 1) })
            break
        case "player":
            openPlayer()
            break
        case "sheet":
            openPlayer()
            openSheet(parts[1], {})
            break
        case "person":
            Router.openPerson(Number(parts[1] || 3), "")
            break
        case "series":
            Router.openSeries(Number(parts[1] || 3), "")
            break
        case "catalog":
            navigate("discover")
            pushPage(catalogBookPage, { providerId: "librivox", bookKey: parts[1] || "treasure-island",
                                        autoDownload: parts[2] === "download" })
            break
        case "network":
            openSettings("privacy")
            pushPage(networkUsePage, {})
            break
        case "licences":
            openSettings("about")
            pushPage(licencesPage, {})
            if (parts[1])
                pushPage(licenceTextPage, { title: parts[1], fileName: parts[1] })
            break
        case "folders":
            navigate("library")
            pushPage(libraryFoldersPage, {})
            break
        case "filters":
            navigate("library")
            Router.libraryFiltersRequested()
            break
        default:
            console.warn("Main: unknown route", route)
        }
    }

    function changeSpeed(delta) {
        Player.speed = Math.round(Math.max(Player.minSpeed, Math.min(Player.maxSpeed, Player.speed + delta)) * 100) / 100
    }
    // Keys that bubble up unhandled from the focused control, dispatched
    // through Keymap (the same table the shortcut sheet lists).
    function handleKey(event) {
        event.accepted = false
        if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) {
            event.accepted = goBack()
            return
        }
        if (event.modifiers & (Qt.AltModifier | Qt.MetaModifier))
            return
        const entry = Keymap.find(event.key, (event.modifiers & Qt.ControlModifier) !== 0)
        if (entry)
            event.accepted = runShortcut(entry.action)
    }
    function runShortcut(action) {
        const book = Player.hasBook
        switch (action) {
        case "toggle": if (book) Player.toggle(); return book
        case "skipBack": if (book) Player.skipBack(); return book
        case "skipForward": if (book) Player.skipForward(); return book
        case "previousChapter": if (book) Player.previousChapter(); return book
        case "nextChapter": if (book) Player.nextChapter(); return book
        case "slower": if (book) changeSpeed(-0.1); return book
        case "faster": if (book) changeSpeed(0.1); return book
        case "bookmark": if (book) Player.addBookmark(""); return book
        case "sleep": if (book) openSheet("sleep", {}); return book
        case "speed": if (book) openSheet("speed", {}); return book
        case "chapters": if (book) openSheet("chapters", {}); return book
        case "undoJump": if (Player.canUndoSeek) Player.undoSeek(); return Player.canUndoSeek
        case "player": openPlayer(); return true
        case "search": focusSearch(); return true
        case "home": case "library": case "discover": case "downloads": navigate(action); return true
        case "settings": openSettings(""); return true
        case "shortcuts": openSheet("shortcuts", {}); return true
        }
        return false
    }

    Connections {
        target: Router
        function onNavigateRequested(destination) { window.navigate(destination) }
        function onBookRequested(bookId) { window.pushPage(bookPage, { bookId: bookId }) }
        function onPersonRequested(personId, name) { window.pushPage(personPage, { personId: personId, name: name }) }
        function onSeriesRequested(seriesId, name) { window.pushPage(seriesPage, { seriesId: seriesId, name: name }) }
        function onCatalogBookRequested(providerId, bookKey) {
            window.pushPage(catalogBookPage, { providerId: providerId, bookKey: bookKey })
        }
        function onPlayerRequested(open) { if (open) window.openPlayer(); else window.playerOpen = false }
        function onSheetRequested(name, properties) { window.openSheet(name, properties) }
        function onPageRequested(page, properties) { window.pushPage(page, properties) }
        function onBackRequested() { window.goBack() }
        function onSearchRequested() { window.focusSearch() }
        function onSettingsRequested(categoryId) {
            if (!Adaptive.expanded)
                window.playerOpen = false
            window.openSettings(categoryId)
        }
    }
    Connections {
        target: App
        function onFolderPicked(purpose, location) {
            if (purpose === "library")
                Library.addRoot(location)
        }
    }

    Component { id: homePage; HomePage {} }
    Component { id: libraryPage; LibraryPage {} }
    Component { id: bookPage; BookPage {} }
    Component { id: settingsPage; SettingsPage {} }
    Component { id: discoverPage; DiscoverPage {} }
    Component { id: downloadsPage; DownloadsPage {} }
    Component { id: networkUsePage; NetworkUsePage {} }
    Component { id: licencesPage; LicencesPage {} }
    Component { id: licenceTextPage; LicenceTextPage {} }
    Component { id: catalogBookPage; CatalogBookPage {} }
    Component { id: personPage; PersonPage {} }
    Component { id: seriesPage; SeriesPage {} }
    Component { id: speedSheet; SpeedSheet {} }
    Component { id: sleepSheet; SleepSheet {} }
    Component { id: chaptersSheet; ChaptersSheet {} }
    Component { id: choiceSheet; ChoiceSheet {} }
    Component { id: confirmSheet; ConfirmSheet {} }
    Component { id: missingSheet; MissingBooksSheet {} }
    Component { id: shortcutsSheet; ShortcutsSheet {} }
    Component { id: libraryFilterSheet; LibraryFilterSheet {} }
    Component { id: libraryFoldersPage; LibraryFoldersPage {} }

    // ---- shell ----
    Item {
        id: shell
        anchors.fill: parent
        anchors.topMargin: App.insetTop
        anchors.leftMargin: App.insetLeft
        anchors.rightMargin: App.insetRight
        focus: !window.playerOpen
        LayoutMirroring.enabled: Theme.rtl
        LayoutMirroring.childrenInherit: true
        Keys.onPressed: (event) => window.handleKey(event)

        RowLayout {
            anchors.fill: parent
            spacing: 0

            NavigationRail {
                visible: !Adaptive.compact
                Layout.fillHeight: true
                sidebar: Adaptive.expanded
                destinations: window.destinations
                currentKey: window.currentDestination
                onActivated: (key) => window.navigate(key)
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                T.StackView {
                    id: stack
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    focus: true
                    pushEnter: Transition {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationMedium; easing.type: Theme.easing }
                        NumberAnimation { property: "x"; from: 24; to: 0; duration: Theme.durationMedium; easing.type: Theme.easing }
                    }
                    pushExit: Transition {
                        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationShort }
                    }
                    popEnter: Transition {
                        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationMedium; easing.type: Theme.easing }
                    }
                    popExit: Transition {
                        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationShort }
                        NumberAnimation { property: "x"; from: 0; to: 24; duration: Theme.durationShort }
                    }
                }
                MiniPlayer {
                    visible: Player.hasBook && !window.playerDocked
                    Layout.fillWidth: true
                }
                NavigationBar {
                    visible: Adaptive.compact
                    Layout.fillWidth: true
                    destinations: window.destinations
                    currentKey: window.currentDestination
                    onActivated: (key) => window.navigate(key)
                }
                Item {
                    visible: !Adaptive.compact
                    Layout.fillWidth: true
                    implicitHeight: App.insetBottom
                }
            }

            Rectangle {
                visible: window.playerDocked
                Layout.fillHeight: true
                implicitWidth: 1
                color: Theme.outline
            }
            Loader {
                active: window.playerDocked
                visible: active
                Layout.fillHeight: true
                Layout.preferredWidth: window.dockWidth
                sourceComponent: NowPlaying { docked: true }
            }
        }
    }

    // Full-screen Now Playing on compact and medium windows.
    Item {
        id: playerLayer
        width: parent.width
        height: parent.height
        y: window.playerOpen && !window.playerDocked ? 0 : height
        visible: y < height
        focus: window.playerOpen
        LayoutMirroring.enabled: Theme.rtl
        LayoutMirroring.childrenInherit: true
        Keys.onPressed: (event) => window.handleKey(event)
        Behavior on y { NumberAnimation { duration: Theme.durationMedium; easing.type: Theme.easingEmphasized } }

        Rectangle {
            anchors.fill: parent
            color: Theme.bg
        }
        Loader {
            anchors.fill: parent
            anchors.topMargin: App.insetTop
            anchors.bottomMargin: App.insetBottom
            anchors.leftMargin: App.insetLeft
            anchors.rightMargin: App.insetRight
            active: playerLayer.visible
            focus: true
            sourceComponent: NowPlaying { docked: false }
        }
    }

    // Snackbars: undo for jumps, then backend notices one at a time.
    Column {
        id: snackbars
        readonly property real contentLeft: App.insetLeft + (Adaptive.compact ? 0 : (Adaptive.expanded ? Theme.sidebarWidth : Theme.railWidth))
        readonly property real contentWidth: window.width - contentLeft - App.insetRight - (window.playerDocked ? window.dockWidth + 1 : 0)
        readonly property real bottomChrome: (Adaptive.compact ? Theme.navBarHeight : 0)
                                             + (Player.hasBook && !window.playerDocked ? Theme.miniPlayerHeight : 0)
        width: Math.min(480, contentWidth - 2 * Theme.spaceL)
        x: contentLeft + Theme.spaceL
        // Over the full-screen player, messages sit at the top so they never
        // cover its controls (QA-9); elsewhere above the bottom bars.
        y: window.playerOpen ? App.insetTop + Theme.topBarHeight
                             : parent.height - height - App.insetBottom - Theme.spaceL - bottomChrome
        spacing: Theme.spaceS
        LayoutMirroring.enabled: Theme.rtl
        LayoutMirroring.childrenInherit: true

        Snackbar {
            visible: Player.canUndoSeek
            width: parent.width
            timeout: 0
            message: qsTr("Jumped from %1").arg(Format.clock(Player.undoSeekTargetMs))
            actionText: qsTr("Go back")
            onActionTriggered: Player.undoSeek()
            onDismissed: Player.canUndoSeek = false
        }
        Repeater {
            model: App.notices
            delegate: Snackbar {
                required property int index
                required property int noticeId
                required property string text
                required property string actionLabel
                // One message at a time: the newest replaces older ones (QA-9).
                readonly property bool superseded: index < App.notices.count - 1
                onSupersededChanged: if (superseded) Qt.callLater(App.dismissNotice, noticeId)
                visible: !superseded && !Player.canUndoSeek
                width: snackbars.width
                message: text
                actionText: actionLabel
                onActionTriggered: App.triggerNoticeAction(noticeId)
                onDismissed: App.dismissNotice(noticeId)
            }
        }
    }

    // Tracks whether the user is on touch or a pointer, without taking events.
    Item {
        anchors.fill: parent
        z: 1000
        HoverHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onPointChanged: if (Adaptive.touch) Adaptive.touch = false
        }
        PointHandler {
            acceptedDevices: PointerDevice.TouchScreen
            onActiveChanged: if (active && !Adaptive.touch) Adaptive.touch = true
        }
        TapHandler {
            acceptedButtons: Qt.BackButton
            onTapped: window.goBack()
        }
    }
}
