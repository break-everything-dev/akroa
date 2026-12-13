// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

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
    title: Player.hasBook ? qsTr("%1 — Dogear").arg(Player.title) : App.name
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

    Binding { target: Adaptive; property: "windowWidth"; value: window.width }
    Binding { target: Adaptive; property: "windowHeight"; value: window.height }

    Component.onCompleted: {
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
        case "discover": return { page: placeholderPage, props: {
            title: qsTr("Discover"), iconName: "discover",
            message: qsTr("Free public-domain audiobooks from LibriVox and other open libraries will be listed here, ready to stream or download.") } }
        case "downloads": return { page: placeholderPage, props: {
            title: qsTr("Downloads"), iconName: "downloads",
            message: qsTr("Books you download appear here with their progress. Downloads are stored by Dogear and can be exported unchanged.") } }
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
                         choice: choiceSheet, confirm: confirmSheet, missing: missingSheet }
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
    // player | sheet:<name> | person | series | edit | missing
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
            Router.openPerson(3, "Arthur Conan Doyle")
            break
        case "series":
            Router.openSeries(1, "Sherlock Holmes")
            break
        case "edit":
            Router.openEditDetails(Player.bookId || 1)
            break
        default:
            console.warn("Main: unknown route", route)
        }
    }

    function changeSpeed(delta) {
        Player.speed = Math.round(Math.max(Player.minSpeed, Math.min(Player.maxSpeed, Player.speed + delta)) * 100) / 100
    }
    // Unmodified keys that bubble up unhandled from the focused control.
    function handleKey(event) {
        event.accepted = false
        if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) {
            event.accepted = goBack()
            return
        }
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            return
        const book = Player.hasBook
        switch (event.key) {
        case Qt.Key_Space: case Qt.Key_MediaTogglePlayPause: case Qt.Key_MediaPlay: case Qt.Key_MediaPause:
            if (book) Player.toggle()
            break
        case Qt.Key_Left: if (book) Player.skipBack(); break
        case Qt.Key_Right: if (book) Player.skipForward(); break
        case Qt.Key_BracketLeft: if (book) changeSpeed(-0.1); break
        case Qt.Key_BracketRight: if (book) changeSpeed(0.1); break
        case Qt.Key_B: if (book) Player.addBookmark(""); break
        case Qt.Key_T: if (book) openSheet("sleep", {}); break
        case Qt.Key_S: if (book) openSheet("speed", {}); break
        case Qt.Key_C: if (book) openSheet("chapters", {}); break
        case Qt.Key_N: openPlayer(); break
        case Qt.Key_Slash: focusSearch(); break
        default: return
        }
        event.accepted = true
    }

    Shortcut { sequences: [StandardKey.Find]; onActivated: window.focusSearch() }
    Shortcut { sequence: "Ctrl+Left"; enabled: Player.hasBook; onActivated: Player.previousChapter() }
    Shortcut { sequence: "Ctrl+Right"; enabled: Player.hasBook; onActivated: Player.nextChapter() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: Player.canUndoSeek; onActivated: Player.undoSeek() }
    Shortcut { sequence: "Ctrl+,"; onActivated: window.openSettings("") }
    Shortcut { sequence: "Ctrl+1"; onActivated: window.navigate("home") }
    Shortcut { sequence: "Ctrl+2"; onActivated: window.navigate("library") }
    Shortcut { sequence: "Ctrl+3"; onActivated: window.navigate("discover") }
    Shortcut { sequence: "Ctrl+4"; onActivated: window.navigate("downloads") }

    Connections {
        target: Router
        function onNavigateRequested(destination) { window.navigate(destination) }
        function onBookRequested(bookId) { window.pushPage(bookPage, { bookId: bookId }) }
        function onPersonRequested(personId, name) {
            window.pushPage(placeholderPage, { title: name, iconName: "person", showBack: true,
                            message: qsTr("A page about this person — their books, the books they read, and links — will be here.") })
        }
        function onSeriesRequested(seriesId, name) {
            window.pushPage(placeholderPage, { title: name, iconName: "series", showBack: true,
                            message: qsTr("Every book of this series, in order, with what you have finished and what comes next, will be here.") })
        }
        function onEditRequested(bookId) {
            window.pushPage(placeholderPage, { title: qsTr("Edit details"), iconName: "edit", showBack: true,
                            message: qsTr("Correct the title, people, series, genres and description. Your edits are kept by Dogear; your files are never changed.") })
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
    Component { id: placeholderPage; PlaceholderPage {} }
    Component { id: speedSheet; SpeedSheet {} }
    Component { id: sleepSheet; SleepSheet {} }
    Component { id: chaptersSheet; ChaptersSheet {} }
    Component { id: choiceSheet; ChoiceSheet {} }
    Component { id: confirmSheet; ConfirmSheet {} }
    Component { id: missingSheet; MissingBooksSheet {} }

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
                Layout.preferredWidth: Math.round(Math.min(460, Math.max(360, window.width * 0.3)))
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
        width: Adaptive.compact ? parent.width - 2 * Theme.spaceL : 480
        x: Adaptive.compact ? Theme.spaceL : (Adaptive.expanded ? Theme.sidebarWidth + Theme.spaceXl : Theme.railWidth + Theme.spaceXl)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: App.insetBottom + Theme.spaceL
                              + (window.playerOpen ? 0
                                 : (Adaptive.compact ? Theme.navBarHeight : 0) + (Player.hasBook && !window.playerDocked ? Theme.miniPlayerHeight : 0))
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
                visible: index === 0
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
