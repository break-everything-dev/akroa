// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// Now Playing. Full screen on compact and medium windows (cover beside the
// controls when the window is wide), a docked panel on expanded ones.
// At rest it shows the cover, titles, the scrubber, five transport controls
// and four secondary actions; everything else is under More (LR-PLY-5).
FocusScope {
    id: root
    objectName: "nowPlaying"

    property bool docked: false
    readonly property bool horizontal: !docked && width > height * 1.15
    // Large text in a small window: drop the cover and fold the secondary
    // actions into More so the transport stays on screen (QA-13).
    readonly property bool tight: !docked && Theme.textScale > 1.3 && height < 760
    readonly property real margin: Adaptive.compact || docked ? Theme.spaceXl : Theme.spaceXxl

    Setting { id: scopeSetting; key: "playback/scrubberScope" }
    Setting { id: timeAtSpeed; key: "playback/timeLeftReflectsSpeed" }
    Setting { id: dimSetting; key: "sleep/dimPlayer" }
    Setting { id: gestures; key: "controls/gestures" }
    readonly property bool bookScope: scopeSetting.value === "book" || Player.chapterCount < 2
    readonly property real rangeStart: bookScope ? 0 : Player.positionMs - Player.chapterPositionMs
    readonly property real rangeEnd: bookScope ? Player.durationMs : rangeStart + Player.chapterDurationMs
    readonly property bool sleeping: Player.sleepMode !== SleepMode.Off

    function skip(forward) {
        if (forward)
            Player.skipForward()
        else
            Player.skipBack()
    }

    // While a sleep timer runs, the player darkens after a while without a
    // touch. The first touch only wakes it, so it cannot hit a button.
    readonly property bool mayDim: dimSetting.value === true && sleeping && Player.playing && !Theme.highContrast
    property bool dimmed: false
    property int dimAfterMs: 15000
    onMayDimChanged: wake()
    function wake() {
        dimmed = false
        if (mayDim)
            idle.restart()
        else
            idle.stop()
    }
    Timer {
        id: idle
        interval: root.dimAfterMs
        onTriggered: root.dimmed = root.mayDim
    }
    PointHandler { onActiveChanged: root.wake() }
    HoverHandler { onPointChanged: root.wake() }

    component PlayerAction: T.AbstractButton {
        id: action
        property string iconName
        property string label
        property bool active: false
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: Math.max(64, actionColumn.implicitHeight + Theme.spaceM)
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.name: text
        contentItem: Item {
            Column {
                id: actionColumn
                anchors.centerIn: parent
                spacing: 4
                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: action.iconName
                    filled: action.active
                    color: action.active ? Theme.accent : Theme.text
                }
                UiText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: action.label
                    role: "caption"
                    color: action.active ? Theme.accent : Theme.textMuted
                }
            }
        }
        background: Rectangle {
            radius: Theme.radiusMedium
            color: "transparent"
            StateLayer {
                radius: parent.radius
                hovered: action.hovered
                pressed: action.down
            }
            FocusRing {
                radius: parent.radius + 3
                shown: action.visualFocus
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    EmptyState {
        anchors.fill: parent
        visible: !Player.hasBook
        iconName: "headphones"
        title: qsTr("Nothing playing")
        message: qsTr("Choose a book in your library and it plays here.")
    }

    RowLayout {
        id: header
        visible: Player.hasBook
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: Theme.spaceXs
        anchors.rightMargin: Theme.spaceXs
        height: Theme.topBarHeight
        IconButton {
            visible: !root.docked
            iconName: "chevron-down"
            text: qsTr("Close Now Playing")
            shortcutHint: "Esc"
            onClicked: Router.closePlayer()
        }
        UiText {
            Layout.fillWidth: true
            Layout.leftMargin: root.docked ? Theme.spaceXl - Theme.spaceXs : 0
            text: root.docked ? qsTr("Now playing") : ""
            role: "titleSmall"
            muted: true
        }
        IconButton {
            id: moreButton
            iconName: "more"
            text: qsTr("More options")
            onClicked: moreMenu.open()
            Menu {
                id: moreMenu
                y: moreButton.height
                x: moreButton.width - width
                MenuItem {
                    visible: root.tight
                    height: visible ? implicitHeight : 0
                    text: qsTr("Speed, %1").arg(Format.speed(Player.speed))
                    iconName: "speed"
                    onTriggered: Router.openSheet("speed", {})
                }
                MenuItem {
                    visible: root.tight
                    height: visible ? implicitHeight : 0
                    text: root.sleeping ? qsTr("Sleep timer, %1 left").arg(Format.clock(Player.sleepRemainingMs)) : qsTr("Sleep timer")
                    iconName: "sleep"
                    onTriggered: Router.openSheet("sleep", {})
                }
                MenuItem {
                    visible: root.tight
                    height: visible ? implicitHeight : 0
                    text: qsTr("Chapters")
                    iconName: "chapters"
                    onTriggered: Router.openSheet("chapters", {})
                }
                MenuItem {
                    visible: root.tight
                    height: visible ? implicitHeight : 0
                    text: qsTr("Add a bookmark")
                    iconName: "bookmark"
                    onTriggered: Player.addBookmark("")
                }
                MenuItem {
                    text: qsTr("Book details")
                    iconName: "book"
                    onTriggered: Router.openBook(Player.bookId)
                }
                MenuItem {
                    text: qsTr("Bookmarks")
                    iconName: "bookmarks"
                    onTriggered: Router.openSheet("bookmarks", {})
                }
                MenuItem {
                    text: qsTr("Playback settings")
                    iconName: "settings"
                    onTriggered: Router.openSettings("playback")
                }
            }
        }
    }

    Flickable {
        id: flick
        visible: Player.hasBook
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentHeight: Math.max(height, controls.implicitHeight + (root.horizontal || root.tight ? 0 : 160) + root.margin)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        interactive: contentHeight > height + 1
        T.ScrollBar.vertical: ScrollBar {}

        GridLayout {
            id: body
            x: root.margin
            width: flick.width - 2 * root.margin
            height: flick.contentHeight - root.margin
            columns: root.horizontal ? 2 : 1
            columnSpacing: Theme.spaceXxl
            rowSpacing: Theme.spaceXl

            Item {
                id: coverSlot
                visible: !root.tight
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                Layout.preferredWidth: root.horizontal ? body.width * 0.42 : -1
                Cover {
                    readonly property real side: Math.min(coverSlot.width, coverSlot.height, 520)
                    width: side
                    height: side
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.verticalCenterOffset: 0
                    source: Player.coverUrl
                    title: Player.title
                    author: Player.authors
                    pageFold: true
                    radius: Theme.radiusSmall
                    matte: Theme.bg

                    // Swipe or double-tap to skip (off by default).
                    TapHandler {
                        objectName: "coverTap"
                        enabled: gestures.value === true
                        onDoubleTapped: (point) => root.skip(point.position.x >= parent.width / 2)
                    }
                    DragHandler {
                        id: swipe
                        enabled: gestures.value === true
                        target: null
                        yAxis.enabled: false
                        onActiveChanged: {
                            if (!active && Math.abs(activeTranslation.x) > parent.width / 5)
                                root.skip(activeTranslation.x < 0)
                        }
                    }
                }
            }

            ColumnLayout {
                id: controls
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: root.horizontal ? body.width * 0.58 : -1
                spacing: Theme.spaceM

                // Titles: the chapter is what changes, so it leads.
                UiText {
                    Layout.fillWidth: true
                    text: Player.chapterCount > 1
                          ? qsTr("Chapter %1 of %2").arg(Player.chapterIndex + 1).arg(Player.chapterCount)
                          : Player.authors
                    role: "label"
                    color: Theme.accent
                    elide: Text.ElideRight
                }
                UiText {
                    Layout.fillWidth: true
                    text: Player.chapterCount > 1 ? Player.chapterTitle : Player.title
                    role: root.docked || root.tight || Adaptive.shortHeight ? "title" : "headline"
                    wrapMode: Text.Wrap
                    maximumLineCount: root.tight ? 4 : (Theme.textScale > 1.3 ? 8 : 3)
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                UiText {
                    Layout.fillWidth: true
                    Layout.topMargin: -Theme.spaceXs
                    text: Player.chapterCount > 1 ? (Player.authors !== "" ? qsTr("%1, by %2").arg(Player.title).arg(Player.authors) : Player.title)
                                                  : (Player.narrators !== "" ? qsTr("Read by %1").arg(Player.narrators) : "")
                    muted: true
                    wrapMode: Text.Wrap
                    visible: !root.tight && text !== ""
                    maximumLineCount: Theme.textScale > 1.3 ? 6 : 2
                    elide: Text.ElideRight
                }

                // Error and buffering states.
                Card {
                    visible: Player.errorText !== ""
                    Layout.fillWidth: true
                    interactive: false
                    color: Theme.surfaceAlt
                    contentItem: ColumnLayout {
                        spacing: Theme.spaceS
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceM
                            Icon { name: "error"; color: Theme.danger; Layout.alignment: Qt.AlignTop }
                            UiText {
                                Layout.fillWidth: true
                                text: Player.errorText
                                wrapMode: Text.Wrap
                            }
                        }
                        Button {
                            objectName: "skipFailedButton"
                            visible: Player.errorCanSkip
                            kind: "tonal"
                            iconName: "next-chapter"
                            text: qsTr("Skip to the next part")
                            onClicked: Player.skipFailedTrack()
                        }
                    }
                }

                // Scrubber.
                SeekBar {
                    id: seek
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceS
                    rangeStartMs: root.rangeStart
                    rangeEndMs: root.rangeEnd
                    positionMs: Player.positionMs
                    bookDurationMs: Player.durationMs
                    chapters: Player.chapters
                    showBookHint: !root.bookScope
                    fineStepMs: Player.skipBackMs > 0 ? Math.min(Player.skipBackMs, 15000) : 5000
                    label: root.bookScope ? qsTr("Position in book") : qsTr("Position in chapter")
                    onSeekRequested: (ms) => Player.seek(ms)
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: -Theme.spaceXs
                    UiText {
                        text: Format.clock(seek.displayMs - root.rangeStart)
                        role: "caption"
                        muted: true
                    }
                    UiText {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: Player.buffering ? qsTr("Buffering…")
                              : Format.left(Player.remainingMs) + (Player.speed !== 1 ? qsTr(" at %1").arg(Format.speed(Player.speed)) : "")
                        role: "caption"
                        muted: true
                        elide: Text.ElideRight
                    }
                    UiText {
                        // Chapter time left, at the current speed like the book's (QA-17).
                        text: Format.signedClock(-(root.rangeEnd - seek.displayMs) / (timeAtSpeed.value === false ? 1 : Player.speed))
                        role: "caption"
                        muted: true
                    }
                }

                // Transport.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceS
                    spacing: 0
                    Item { Layout.fillWidth: true }
                    IconButton {
                        iconName: "previous-chapter"
                        filledIcon: true
                        text: qsTr("Previous chapter")
                        shortcutHint: "Ctrl+←"
                        enabled: Player.chapterCount > 1
                        onClicked: Player.previousChapter()
                    }
                    Item { Layout.fillWidth: true }
                    IconButton {
                        iconName: "skip-back"
                        badge: Format.seconds(Player.skipBackMs)
                        iconSize: 38
                        visualSize: Theme.transportButton
                        text: qsTr("Back %1 seconds").arg(Format.seconds(Player.skipBackMs))
                        shortcutHint: "←"
                        autoRepeat: false
                        onClicked: Player.skipBack()
                        onPressAndHold: Router.openSettings("playback")
                    }
                    Item { Layout.fillWidth: true }
                    IconButton {
                        id: playButton
                        kind: "filled"
                        iconName: Player.playing ? "pause" : "play"
                        filledIcon: true
                        iconSize: 32
                        visualSize: Theme.playButton
                        text: Player.playing ? qsTr("Pause") : qsTr("Play")
                        shortcutHint: qsTr("Space")
                        focus: true
                        onClicked: Player.toggle()
                        BusyIndicator {
                            anchors.centerIn: parent
                            size: Theme.playButton
                            color: Theme.textOnAccent
                            running: Player.loading || Player.buffering
                        }
                    }
                    Item { Layout.fillWidth: true }
                    IconButton {
                        iconName: "skip-forward"
                        badge: Format.seconds(Player.skipForwardMs)
                        iconSize: 38
                        visualSize: Theme.transportButton
                        text: qsTr("Forward %1 seconds").arg(Format.seconds(Player.skipForwardMs))
                        shortcutHint: "→"
                        onClicked: Player.skipForward()
                        onPressAndHold: Router.openSettings("playback")
                    }
                    Item { Layout.fillWidth: true }
                    IconButton {
                        iconName: "next-chapter"
                        filledIcon: true
                        text: qsTr("Next chapter")
                        shortcutHint: "Ctrl+→"
                        enabled: Player.chapterIndex + 1 < Player.chapterCount
                        onClicked: Player.nextChapter()
                    }
                    Item { Layout.fillWidth: true }
                }

                // Next in series, at the end of a book (OB-17).
                Card {
                    visible: Player.progress >= 1 && Player.nextInSeries.available === true
                    Layout.fillWidth: true
                    onClicked: Player.playNextInSeries()
                    contentItem: RowLayout {
                        spacing: Theme.spaceM
                        Icon { name: "series"; color: Theme.accent }
                        UiText {
                            Layout.fillWidth: true
                            text: qsTr("Play next: %1").arg(Player.nextInSeries.title || "")
                            role: "bodyStrong"
                            wrapMode: Text.Wrap
                        }
                        Icon { name: "play"; filled: true; color: Theme.accent }
                    }
                }

                // Secondary actions, one tap each (2 × 2 when text is large).
                GridLayout {
                    visible: !root.tight
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceS
                    columns: Theme.textScale > 1.3 ? 2 : 4
                    columnSpacing: Theme.spaceXs
                    rowSpacing: Theme.spaceXs
                    PlayerAction {
                        iconName: "speed"
                        label: Format.speed(Player.speed)
                        active: Player.speed !== 1
                        text: qsTr("Playback speed, %1").arg(Format.speed(Player.speed))
                        onClicked: Router.openSheet("speed", {})
                    }
                    PlayerAction {
                        iconName: "sleep"
                        label: !root.sleeping ? qsTr("Sleep")
                               : Player.sleepMode === SleepMode.EndOfChapter ? qsTr("End of chapter")
                               : Format.clock(Player.sleepRemainingMs)
                        active: root.sleeping
                        text: root.sleeping ? qsTr("Sleep timer, %1 left").arg(Format.spoken(Player.sleepRemainingMs))
                                            : qsTr("Sleep timer")
                        onClicked: Router.openSheet("sleep", {})
                    }
                    PlayerAction {
                        iconName: "chapters"
                        label: qsTr("Chapters")
                        text: qsTr("Chapters and bookmarks")
                        onClicked: Router.openSheet("chapters", {})
                    }
                    PlayerAction {
                        iconName: "bookmark"
                        label: qsTr("Bookmark")
                        text: qsTr("Add a bookmark here")
                        onClicked: Player.addBookmark("")
                        onPressAndHold: Router.openSheet("bookmarks", {})
                    }
                }
            }
        }
    }

    Rectangle {
        objectName: "dimmer"
        anchors.fill: parent
        z: 10
        color: "black"
        opacity: root.dimmed ? 0.7 : 0
        visible: opacity > 0
        Accessible.ignored: true
        Behavior on opacity { NumberAnimation { duration: Theme.durationMedium } }
        MouseArea {
            anchors.fill: parent
            enabled: root.dimmed
            onPressed: root.wake()
        }
    }
}
