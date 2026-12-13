// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Backend
import Dogear.Ui

// Radio list for a `choice` setting.
Sheet {
    id: sheet

    property var setting: ({})

    title: setting.title || ""

    Setting { id: current; key: sheet.setting.key || "" }

    // A choice may list `platforms`, like a setting; others are not offered.
    function offered(choices, platform) {
        return (choices || []).filter(c => !c.platforms || c.platforms.indexOf(platform) >= 0)
    }

    UiText {
        visible: text !== ""
        width: sheet.innerWidth
        text: sheet.setting.description || ""
        muted: true
        wrapMode: Text.Wrap
    }
    Column {
        width: sheet.innerWidth
        spacing: 2
        Accessible.role: Accessible.List
        Repeater {
            model: sheet.offered(sheet.setting.choices, App.platform)
            delegate: ListRow {
                required property var modelData
                readonly property bool selected: String(current.value) === String(modelData.value)
                width: parent.width
                iconName: selected ? "radio-on" : "circle"
                text: modelData.label
                subtitle: modelData.description || ""
                highlighted: selected
                Accessible.role: Accessible.RadioButton
                Accessible.checked: selected
                onClicked: {
                    current.value = modelData.value
                    sheet.close()
                }
            }
        }
    }
}
