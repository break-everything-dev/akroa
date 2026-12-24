// SPDX-License-Identifier: MIT
pragma Singleton
import QtQuick
import Akroa.MockSupport

// Mock of the App singleton. Startup arguments shape the simulated device:
//   --platform=android|linux|windows   --input=touch|pointer
//   --system-scheme=light|dark          --system-high-contrast=on
//   --system-reduced-motion=on          --system-text-scale=1.3
//   --inset-top=24 --inset-bottom=16 (also -left, -right; in dp)
QtObject {
    id: app

    readonly property string name: "Akroa"
    readonly property string version: "0.1.0 (mock backend)"
    readonly property string platform: MockScenario.argument("--platform=", "linux")
    readonly property bool canPickFolders: true
    readonly property string dataDirectory: "/home/listener/.local/share/Akroa/Akroa"
    readonly property bool hasSystemMediaControls: true
    property bool firstRun: MockScenario.name === "empty"
    readonly property var notices: MockListModel {}

    // Contract v1 additions: system preferences and device geometry.
    readonly property string systemColorScheme: MockScenario.argument("--system-scheme=", "light")
    // Same shape as the real backend: role -> colour, updated on every
    // application palette change (MockPalette watches for them).
    readonly property var desktopPalette: MockPalette.roles
    readonly property bool systemHighContrast: MockScenario.argument("--system-high-contrast=", "off") === "on"
    readonly property bool systemReducedMotion: MockScenario.argument("--system-reduced-motion=", "off") === "on"
    readonly property real systemTextScale: Number(MockScenario.argument("--system-text-scale=", "1"))
    readonly property bool touchPrimary: MockScenario.argument("--input=", platform === "android" ? "touch" : "pointer") === "touch"
    readonly property real insetTop: Number(MockScenario.argument("--inset-top=", "0"))
    readonly property real insetBottom: Number(MockScenario.argument("--inset-bottom=", "0"))
    readonly property real insetLeft: Number(MockScenario.argument("--inset-left=", "0"))
    readonly property real insetRight: Number(MockScenario.argument("--inset-right=", "0"))
    property var windowState: ({})

    signal folderPicked(string purpose, url location)
    signal imagePicked(url location)

    function licences() {
        return [
            { name: "Akroa", licence: "MIT", url: "https://github.com/break-everything-dev/akroa",
              about: "This app.", texts: [{ title: "MIT licence", file: "LICENSE" }, { title: "Notices", file: "NOTICE" }] },
            { name: "Qt", licence: "LGPL-3.0", url: "https://www.qt.io/licensing/open-source-lgpl-obligations",
              about: "Windows, controls, sound, database access and network. Unmodified shared libraries that you may replace.",
              texts: [{ title: "LGPL 3.0", file: "LGPL-3.0.txt" }, { title: "GPL 3.0", file: "GPL-3.0.txt" },
                      { title: "Code of others inside Qt", file: "qt-third-party.txt" }] },
            { name: "SQLite", licence: "Public domain", url: "https://sqlite.org/copyright.html",
              about: "The library database, through Qt.", texts: [] }
        ]
    }
    function licenceText(fileName) {
        return [fileName, "Permission is hereby granted, free of charge, to any person obtaining a copy of this software.",
                "The software is provided “as is”, without warranty of any kind."]
    }
    function openExternal(link) {
        _post(NoticeKind.Info, qsTr("Opening %1 in your browser").arg(link), "", null)
    }
    function showInFileManager(location) {
        _post(NoticeKind.Info, qsTr("Showing %1 in the file manager").arg(location), "", null)
    }
    function pickFolder(purpose) {
        _pickTimer.purpose = purpose
        _pickTimer.start()
    }
    function pickImage() {
        Qt.callLater(function () { app.imagePicked(Qt.resolvedUrl("covers/time-machine.jpg")) })
    }
    function dismissNotice(noticeId) {
        for (let i = 0; i < notices.count; ++i) {
            if (notices._get(i).noticeId === noticeId) {
                notices._remove(i)
                break
            }
        }
        delete _actions[noticeId]
    }
    function triggerNoticeAction(noticeId) {
        const action = _actions[noticeId]
        dismissNotice(noticeId)
        if (action)
            action()
    }
    function completeFirstRun() { firstRun = false }
    function saveWindowState(state) { windowState = state }

    // ---- mock internals ----
    property int _nextNotice: 1
    property var _actions: ({})
    readonly property Timer _pickTimer: Timer {
        property string purpose
        interval: 300
        onTriggered: app.folderPicked(purpose, "file:///home/listener/Audiobooks")
    }
    function _post(kind, text, actionLabel, action) {
        const id = _nextNotice++
        notices._append({ noticeId: id, kind: kind, text: text, actionLabel: actionLabel })
        if (action)
            _actions[id] = action
        return id
    }
}
