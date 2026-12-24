// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// One generated setting. The control follows the schema type
// (app/settings/SCHEMA.md): bool → switch, int/real/duration → stepper,
// choice → current value opening a choice sheet, string → text field,
// action → button (with a confirmation when the schema asks for one).
FocusScope {
    id: row

    property var setting: ({})
    property bool showDivider: false
    readonly property string type: setting.type || ""
    // dependsOn: { key, equals } enables the row for one value of `key`;
    // { key, notEquals } for every value but one.
    readonly property bool available: !setting.dependsOn
                                      || (setting.dependsOn.notEquals !== undefined
                                          ? dependency.value !== setting.dependsOn.notEquals
                                          : dependency.value === setting.dependsOn.equals)
    readonly property bool clickable: type === "bool" || type === "choice"
    // A one-line status note under the value (UI state, not schema text).
    readonly property string note: setting.key === "appearance/theme" && Theme.systemColoursAdjusted
                                   ? qsTr("Some colours were adjusted to stay readable.")
                                   : setting.key === "data/folder" ? App.dataDirectory : ""

    implicitWidth: 320
    implicitHeight: Math.max(Theme.touchTarget + Theme.spaceL, layout.implicitHeight + 2 * Theme.spaceM)
    enabled: available
    opacity: available ? 1 : 0.5
    activeFocusOnTab: false

    Setting { id: current; key: row.setting.key || "" }
    Setting { id: dependency; key: row.setting.dependsOn ? row.setting.dependsOn.key : "" }

    function label(v) {
        switch (type) {
        case "bool": return v ? qsTr("On") : qsTr("Off")
        case "choice": {
            const choices = setting.choices || []
            for (let i = 0; i < choices.length; ++i) {
                if (String(choices[i].value) === String(v))
                    return choices[i].label
            }
            return String(v)
        }
        case "duration": return Format.clock(Number(v) * 1000)
        case "real": return Number(v).toFixed(2).replace(/\.?0+$/, "") + (setting.unit ? " " + setting.unit : "")
        case "int": return String(v) + (setting.unit ? " " + setting.unit : "")
        default: return String(v)
        }
    }
    function activate() {
        if (type === "bool")
            current.value = !current.value
        else if (type === "choice")
            Router.openSheet("choice", { setting: setting })
    }
    function runAction() {
        const id = setting.action || ""
        if (id === "ui.libraryFolders") {
            Router.push(Qt.resolvedUrl("LibraryFoldersPage.qml"), {})
        } else if (id === "ui.networkUse") {
            Router.push(Qt.resolvedUrl("NetworkUsePage.qml"), {})
        } else if (id === "ui.licences") {
            Router.push(Qt.resolvedUrl("LicencesPage.qml"), {})
        } else if (id === "ui.shortcuts") {
            Router.openSheet("shortcuts", {})
        } else if (setting.confirm) {
            Router.openSheet("confirm", { title: setting.title, message: setting.confirm, confirmText: setting.buttonText || setting.title,
                             danger: true, action: function () { Settings.runAction(id) } })
        } else {
            Settings.runAction(id)
        }
    }

    Rectangle {
        visible: row.showDivider
        x: Theme.spaceL
        width: parent.width - 2 * Theme.spaceL
        height: 1
        color: Theme.outline
    }

    T.AbstractButton {
        id: hit
        anchors.fill: parent
        visible: row.clickable
        enabled: row.available
        hoverEnabled: true
        focusPolicy: row.type === "choice" ? Qt.StrongFocus : Qt.NoFocus
        text: row.setting.title || ""
        onClicked: row.activate()
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.description: row.label(current.value)
        background: Item {
            StateLayer {
                hovered: hit.hovered
                pressed: hit.down
                radius: Theme.radiusMedium
            }
            FocusRing {
                anchors.margins: 2
                radius: Theme.radiusMedium
                shown: hit.visualFocus
            }
        }
    }

    RowLayout {
        id: layout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: Theme.spaceL
        anchors.rightMargin: Theme.spaceS
        spacing: Theme.spaceS

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            UiText {
                Layout.fillWidth: true
                text: row.setting.title || ""
                wrapMode: Text.Wrap
            }
            UiText {
                Layout.fillWidth: true
                visible: text !== ""
                text: row.setting.description || ""
                role: "bodySmall"
                muted: true
                wrapMode: Text.Wrap
            }
            UiText {
                Layout.fillWidth: true
                visible: row.type === "choice"
                text: row.label(current.value)
                role: "bodySmall"
                color: Theme.accent
                wrapMode: Text.Wrap
            }
            UiText {
                Layout.fillWidth: true
                visible: text !== ""
                text: row.note
                role: "bodySmall"
                muted: true
                wrapMode: Text.Wrap
            }
            TextField {
                visible: row.type === "string"
                Layout.fillWidth: true
                Layout.topMargin: Theme.spaceXs
                text: row.type === "string" ? String(current.value) : ""
                placeholderText: row.setting.placeholder || ""
                maximumLength: row.setting.maxLength || 200
                Accessible.name: row.setting.title || ""
                onEditingFinished: {
                    current.value = text
                    // A text that is refused gives way to the value in force.
                    text = Qt.binding(() => row.type === "string" ? String(current.value) : "")
                }
            }
        }
        IconButton {
            visible: !current.isDefault && row.type !== "action"
            iconName: "undo"
            iconSize: Theme.iconSmall
            text: qsTr("Reset to default (%1)").arg(row.label(current.defaultValue))
            onClicked: Settings.reset(row.setting.key)
        }
        Switch {
            visible: row.type === "bool"
            checked: current.value === true
            Accessible.name: row.setting.title || ""
            onToggled: {
                current.value = checked
                checked = Qt.binding(() => current.value === true)
            }
        }
        Stepper {
            visible: row.type === "int" || row.type === "real" || row.type === "duration"
            value: Number(current.value) || 0
            from: row.setting.min !== undefined ? row.setting.min : 0
            to: row.setting.max !== undefined ? row.setting.max : 100
            stepSize: row.setting.step || 1
            valueText: row.label(current.value)
            accessibleName: row.setting.title || ""
            onValueModified: (v) => current.value = v
        }
        Icon {
            visible: row.type === "choice"
            name: "chevron-right"
            size: Theme.iconSmall
            color: Theme.textMuted
        }
        Button {
            visible: row.type === "action"
            kind: "tonal"
            text: row.setting.buttonText || qsTr("Run")
            Accessible.description: row.setting.title || ""
            onClicked: row.runAction()
        }
    }
}
