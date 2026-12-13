// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// One settings category: its groups of settings, then its sub-pages.
// Advanced settings and other platforms' settings are filtered out.
FocusScope {
    id: page

    required property var category
    property var embeddedStack: null
    property bool showBack: true
    readonly property var groups: category.groups || []
    readonly property var subcategories: category.children || []

    function isVisible(setting, showAdvanced, platform) {
        return (!setting.advanced || showAdvanced)
               && (!setting.platforms || setting.platforms.indexOf(platform) >= 0)
    }
    function openChild(child) {
        const props = { category: child, embeddedStack: page.embeddedStack, showBack: true }
        if (page.embeddedStack)
            page.embeddedStack.push(Qt.resolvedUrl("SettingsCategoryPage.qml"), props)
        else
            Router.push(Qt.resolvedUrl("SettingsCategoryPage.qml"), props)
    }
    function resetPage() {
        for (let g = 0; g < groups.length; ++g) {
            for (let s = 0; s < groups[g].settings.length; ++s) {
                if (groups[g].settings[s].type !== "action")
                    Settings.reset(groups[g].settings[s].key)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: page.showBack
            title: page.category.title
            titleRole: page.showBack ? "title" : "headline"
            onBackClicked: page.embeddedStack ? page.embeddedStack.pop() : Router.back()
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: column.implicitHeight + Theme.spaceHuge
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: column
                width: Math.min(flick.width - 2 * Adaptive.pageMargin, 760)
                x: page.embeddedStack ? Adaptive.pageMargin : (flick.width - width) / 2
                spacing: Theme.spaceL

                UiText {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.category.summary || ""
                    muted: true
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: page.groups
                    delegate: ColumnLayout {
                        id: group
                        required property var modelData
                        readonly property var shown: modelData.settings.filter(s => page.isVisible(s, Settings.showAdvanced, App.platform))
                        visible: shown.length > 0
                        Layout.fillWidth: true
                        spacing: Theme.spaceS
                        UiText {
                            Layout.fillWidth: true
                            Layout.topMargin: Theme.spaceS
                            text: group.modelData.title
                            role: "titleSmall"
                            wrapMode: Text.Wrap
                            Accessible.role: Accessible.Heading
                        }
                        Card {
                            Layout.fillWidth: true
                            interactive: false
                            padding: 0
                            contentItem: ColumnLayout {
                                spacing: 0
                                Repeater {
                                    model: group.shown
                                    delegate: SettingRow {
                                        required property var modelData
                                        required property int index
                                        Layout.fillWidth: true
                                        setting: modelData
                                        showDivider: index > 0
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: page.subcategories.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.spaceS
                    UiText {
                        Layout.topMargin: Theme.spaceS
                        text: qsTr("More")
                        role: "titleSmall"
                    }
                    Card {
                        Layout.fillWidth: true
                        interactive: false
                        padding: 0
                        contentItem: ColumnLayout {
                            spacing: 0
                            Repeater {
                                model: page.subcategories
                                delegate: ListRow {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    iconName: modelData.icon || ""
                                    text: modelData.title
                                    subtitle: modelData.summary || ""
                                    chevron: true
                                    radius: Theme.radiusCard
                                    onClicked: page.openChild(modelData)
                                }
                            }
                        }
                    }
                }

                Button {
                    visible: page.groups.length > 0
                    Layout.alignment: Qt.AlignLeft
                    kind: "text"
                    iconName: "undo"
                    text: qsTr("Reset this page to defaults")
                    onClicked: page.resetPage()
                }
            }
        }
    }
}
