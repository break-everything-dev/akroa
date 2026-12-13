// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// Binding helper for one setting: `Setting { key: "playback/skipBackSeconds" }`.
// Assigning `value` writes through to Settings.
QtObject {
    id: setting

    property string key
    property var value
    readonly property var defaultValue: _default
    readonly property bool isDefault: _isDefault

    property var _default
    property bool _isDefault: true
    property bool _syncing: false

    function _pull() {
        _syncing = true
        value = key !== "" ? Settings.value(key) : undefined
        _default = key !== "" ? Settings._defaultFor(key) : undefined
        _isDefault = key !== "" ? Settings.isDefault(key) : true
        _syncing = false
    }

    onKeyChanged: _pull()
    onValueChanged: {
        if (!_syncing && key !== "" && value !== Settings.value(key))
            Settings.setValue(key, value)
    }

    readonly property Connections _watch: Connections {
        target: Settings
        function onChanged(changedKey, newValue) {
            if (changedKey === setting.key)
                setting._pull()
        }
    }

    Component.onCompleted: _pull()
}
