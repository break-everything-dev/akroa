// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick
import "SchemaData.js" as SchemaData

// Mock of the Settings singleton: values live in memory for the session.
// Startup arguments --set=KEY=VALUE override initial values (used by uishot).
QtObject {
    id: settings

    readonly property var schema: SchemaData.schema
    property bool showAdvanced: false

    signal changed(string key, var value)

    function value(key) {
        return _values.hasOwnProperty(key) ? _values[key] : _meta(key).default
    }
    function setValue(key, newValue) {
        const meta = _meta(key)
        if (meta.key === undefined) {
            console.warn("Settings: unknown key", key)
            return
        }
        const v = _coerce(meta, newValue)
        if (v === undefined || v === value(key))
            return
        _values[key] = v
        changed(key, v)
    }
    function reset(key) {
        if (!_values.hasOwnProperty(key))
            return
        delete _values[key]
        changed(key, value(key))
    }
    function resetAll() {
        const keys = Object.keys(_values)
        _values = {}
        for (let i = 0; i < keys.length; ++i)
            changed(keys[i], value(keys[i]))
    }
    function isDefault(key) { return !_values.hasOwnProperty(key) }
    function runAction(actionId) {
        if (actionId === "settings.resetAll") {
            resetAll()
            App._post(NoticeKind.Success, qsTr("Settings reset. Your library and history are unchanged."), "", null)
        } else if (actionId === "library.rescan") {
            Library.rescan()
        } else {
            App._post(NoticeKind.Info, qsTr("Done: %1").arg(actionId), "", null)
        }
    }

    // ---- mock internals ----
    property var _values: ({})
    property var _index: ({})

    function _meta(key) { return _index[key] || {} }
    function _defaultFor(key) { return _meta(key).default }
    function _coerce(meta, v) {
        switch (meta.type) {
        case "bool": return v === true || v === "true"
        case "int": case "real": case "duration": {
            let n = Number(v)
            if (isNaN(n)) return undefined
            if (meta.min !== undefined) n = Math.max(meta.min, n)
            if (meta.max !== undefined) n = Math.min(meta.max, n)
            return meta.type === "real" ? n : Math.round(n)
        }
        case "choice": {
            for (let i = 0; i < meta.choices.length; ++i) {
                if (String(meta.choices[i].value) === String(v))
                    return meta.choices[i].value
            }
            return undefined
        }
        case "action": return undefined
        default: return String(v)
        }
    }
    function _indexCategory(category) {
        const groups = category.groups || []
        for (let g = 0; g < groups.length; ++g) {
            for (let s = 0; s < groups[g].settings.length; ++s)
                _index[groups[g].settings[s].key] = groups[g].settings[s]
        }
        const kids = category.children || []
        for (let c = 0; c < kids.length; ++c)
            _indexCategory(kids[c])
    }

    Component.onCompleted: {
        for (let c = 0; c < schema.categories.length; ++c)
            _indexCategory(schema.categories[c])
        const args = Qt.application.arguments
        for (let i = 0; i < args.length; ++i) {
            if (!args[i].startsWith("--set="))
                continue
            const pair = args[i].substring(6)
            const eq = pair.indexOf("=")
            if (eq > 0)
                setValue(pair.substring(0, eq), pair.substring(eq + 1))
        }
    }
}
