// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Dogear.Backend
import Dogear.Ui

// Settings, generated from the schema (ADR-015): categories → category page
// with groups → sub-pages. Search finds settings across the tree. Two panes
// on expanded windows.
FocusScope {
    id: page

    readonly property bool twoPane: width >= 740
    readonly property var categories: Settings.schema.categories || []
    readonly property string query: search.text.trim().toLowerCase()
    property string selectedId: ""
    readonly property url categoryPage: Qt.resolvedUrl("SettingsCategoryPage.qml")

    function isVisible(setting, showAdvanced, platform) {
        return (!setting.advanced || showAdvanced)
               && (!setting.platforms || setting.platforms.indexOf(platform) >= 0)
    }
    function findCategory(id, list) {
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === id)
                return list[i]
            const inner = findCategory(id, list[i].children || [])
            if (inner)
                return inner
        }
        return null
    }
    function openCategory(id) {
        const category = findCategory(id, categories)
        if (!category)
            return
        if (twoPane) {
            selectedId = id
            detail.clear(T.StackView.Immediate)
            detail.push(categoryPage, { category: category, embeddedStack: detail, showBack: false }, T.StackView.Immediate)
        } else {
            Router.push(categoryPage, { category: category })
        }
    }
    function handleBack() {
        if (twoPane && detail.depth > 1) {
            detail.pop()
            return true
        }
        return false
    }
    // Every visible setting matching the query, with its path.
    function searchResults(q, showAdvanced, platform) {
        const out = []
        const walk = function (category, path) {
            const here = path.concat([category.title])
            const groups = category.groups || []
            for (let g = 0; g < groups.length; ++g) {
                for (let s = 0; s < groups[g].settings.length; ++s) {
                    const setting = groups[g].settings[s]
                    if (!isVisible(setting, showAdvanced, platform))
                        continue
                    const hay = [setting.title, setting.description || "", (setting.keywords || []).join(" ")].join(" ").toLowerCase()
                    if (hay.indexOf(q) >= 0)
                        out.push({ setting: setting, path: here.concat([groups[g].title]).join(" › ") })
                }
            }
            const kids = category.children || []
            for (let c = 0; c < kids.length; ++c)
                walk(kids[c], here)
        }
        for (let i = 0; i < categories.length; ++i)
            walk(categories[i], [])
        return out
    }

    Connections {
        target: Router
        function onSettingsCategoryRequested(categoryId) { page.openCategory(categoryId) }
    }

    onTwoPaneChanged: if (twoPane && selectedId === "" && categories.length > 0) openCategory(categories[0].id)
    Component.onCompleted: if (twoPane && categories.length > 0) openCategory(categories[0].id)

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Flickable {
            id: listPane
            Layout.fillHeight: true
            Layout.fillWidth: !page.twoPane
            Layout.preferredWidth: page.twoPane ? Math.min(360, page.width * 0.4) : -1
            contentHeight: listColumn.implicitHeight + Theme.spaceHuge
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            T.ScrollBar.vertical: ScrollBar {}

            ColumnLayout {
                id: listColumn
                width: Math.min(listPane.width, 760) - 2 * Adaptive.pageMargin + (page.twoPane ? Theme.spaceL : 0)
                x: page.twoPane ? Adaptive.pageMargin - Theme.spaceS : (listPane.width - width) / 2
                spacing: Theme.spaceXs

                UiText {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceL
                    Layout.leftMargin: page.twoPane ? Theme.spaceS : 0
                    text: qsTr("Settings")
                    role: "headline"
                    Accessible.role: Accessible.Heading
                }
                SearchField {
                    id: search
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceM
                    Layout.bottomMargin: Theme.spaceM
                    placeholderText: qsTr("Search settings")
                }

                Repeater {
                    model: page.query === "" ? page.categories : []
                    delegate: ListRow {
                        required property var modelData
                        Layout.fillWidth: true
                        iconName: modelData.icon || ""
                        text: modelData.title
                        subtitle: modelData.summary || ""
                        chevron: !page.twoPane
                        highlighted: page.twoPane && page.selectedId === modelData.id
                        onClicked: page.openCategory(modelData.id)
                    }
                }

                Repeater {
                    model: page.query !== "" ? page.searchResults(page.query, Settings.showAdvanced, App.platform) : []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 0
                        UiText {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.spaceL
                            Layout.topMargin: Theme.spaceS
                            text: modelData.path
                            role: "caption"
                            color: Theme.accent
                            wrapMode: Text.Wrap
                        }
                        SettingRow {
                            Layout.fillWidth: true
                            setting: modelData.setting
                        }
                    }
                }
                UiText {
                    visible: page.query !== "" && page.searchResults(page.query, Settings.showAdvanced, App.platform).length === 0
                    Layout.fillWidth: true
                    Layout.margins: Theme.spaceL
                    text: Settings.showAdvanced ? qsTr("No settings match “%1”.").arg(search.text)
                                                : qsTr("No settings match “%1”. Turn on advanced settings to search those too.").arg(search.text)
                    muted: true
                    wrapMode: Text.Wrap
                }

                Divider {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spaceM
                    Layout.bottomMargin: Theme.spaceS
                }
                ListRow {
                    Layout.fillWidth: true
                    iconName: "sliders"
                    text: qsTr("Show advanced settings")
                    subtitle: qsTr("For fine-tuning. Nothing here is needed for everyday listening.")
                    onClicked: Settings.showAdvanced = !Settings.showAdvanced
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: Settings.showAdvanced
                    trailing: Component {
                        Switch {
                            checked: Settings.showAdvanced
                            focusPolicy: Qt.NoFocus
                            onToggled: {
                                Settings.showAdvanced = checked
                                checked = Qt.binding(() => Settings.showAdvanced)
                            }
                        }
                    }
                }
                UiText {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.spaceL
                    Layout.topMargin: Theme.spaceL
                    text: qsTr("%1 %2").arg(App.name).arg(App.version)
                    role: "caption"
                    muted: true
                }
            }
        }

        Rectangle {
            visible: page.twoPane
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.outline
        }

        T.StackView {
            id: detail
            visible: page.twoPane
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
        }
    }
}
