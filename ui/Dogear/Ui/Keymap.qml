// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// The keyboard map, in one place: Main.qml dispatches keys from it and the
// shortcut sheet (? or F1) lists it, so the two can never disagree.
// Unmodified keys only reach Main when the focused control does not use
// them (a text field keeps its letters, a button its Space).
QtObject {
    readonly property string playing: qsTr("Listening")
    readonly property string moving: qsTr("Getting around")

    // action: what Main.runShortcut does; keys: how the sheet shows it;
    // ctrl: needs Ctrl; hidden: not listed (an alternative key for an action).
    readonly property var entries: [
        { action: "toggle", keys: qsTr("Space"), key: Qt.Key_Space, group: playing, text: qsTr("Play or pause") },
        { action: "skipBack", keys: "←", key: Qt.Key_Left, group: playing, text: qsTr("Skip back") },
        { action: "skipForward", keys: "→", key: Qt.Key_Right, group: playing, text: qsTr("Skip forward") },
        { action: "previousChapter", keys: qsTr("Ctrl+←"), key: Qt.Key_Left, ctrl: true, group: playing, text: qsTr("Previous chapter") },
        { action: "nextChapter", keys: qsTr("Ctrl+→"), key: Qt.Key_Right, ctrl: true, group: playing, text: qsTr("Next chapter") },
        { action: "slower", keys: "[", key: Qt.Key_BracketLeft, group: playing, text: qsTr("Slower") },
        { action: "faster", keys: "]", key: Qt.Key_BracketRight, group: playing, text: qsTr("Faster") },
        { action: "bookmark", keys: "B", key: Qt.Key_B, group: playing, text: qsTr("Add a bookmark") },
        { action: "sleep", keys: "T", key: Qt.Key_T, group: playing, text: qsTr("Sleep timer") },
        { action: "speed", keys: "S", key: Qt.Key_S, group: playing, text: qsTr("Playback speed") },
        { action: "chapters", keys: "C", key: Qt.Key_C, group: playing, text: qsTr("Chapters and bookmarks") },
        { action: "undoJump", keys: qsTr("Ctrl+Z"), key: Qt.Key_Z, ctrl: true, group: playing, text: qsTr("Go back after a jump") },
        { action: "toggle", key: Qt.Key_MediaTogglePlayPause, hidden: true },
        { action: "toggle", key: Qt.Key_MediaPlay, hidden: true },
        { action: "toggle", key: Qt.Key_MediaPause, hidden: true },
        { action: "player", keys: "N", key: Qt.Key_N, group: moving, text: qsTr("Open Now Playing") },
        { action: "search", keys: qsTr("/ or Ctrl+F"), key: Qt.Key_Slash, group: moving, text: qsTr("Search your library") },
        { action: "search", key: Qt.Key_F, ctrl: true, hidden: true },
        { action: "home", keys: qsTr("Ctrl+1"), key: Qt.Key_1, ctrl: true, group: moving, text: qsTr("Home") },
        { action: "library", keys: qsTr("Ctrl+2"), key: Qt.Key_2, ctrl: true, group: moving, text: qsTr("Library") },
        { action: "discover", keys: qsTr("Ctrl+3"), key: Qt.Key_3, ctrl: true, group: moving, text: qsTr("Discover") },
        { action: "downloads", keys: qsTr("Ctrl+4"), key: Qt.Key_4, ctrl: true, group: moving, text: qsTr("Downloads") },
        { action: "settings", keys: qsTr("Ctrl+,"), key: Qt.Key_Comma, ctrl: true, group: moving, text: qsTr("Settings") },
        { action: "back", keys: qsTr("Esc"), key: Qt.Key_Escape, group: moving, text: qsTr("Back, or close a sheet") },
        { action: "shortcuts", keys: qsTr("? or F1"), key: Qt.Key_Question, group: moving, text: qsTr("This list of shortcuts") },
        { action: "shortcuts", key: Qt.Key_F1, hidden: true }
    ]

    // The entry for a key press, or null.
    function find(key: int, ctrl: bool) {
        for (let i = 0; i < entries.length; ++i) {
            const e = entries[i]
            if (e.key === key && (e.ctrl === true) === ctrl)
                return e
        }
        return null
    }
}
