// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Akroa.Backend
import Akroa.Ui

// One licence text. A list of paragraphs, because the longest text has
// thousands of lines and only what is on screen should be laid out.
FocusScope {
    id: page

    required property string title
    required property string fileName

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TopBar {
            Layout.fillWidth: true
            showBack: true
            title: page.title
            onBackClicked: Router.back()
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property real textWidth: Math.min(width - 2 * Adaptive.pageMargin, 760)
            bottomMargin: Theme.spaceHuge
            spacing: Theme.spaceM
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            focus: true
            model: App.licenceText(page.fileName)
            T.ScrollBar.vertical: ScrollBar {}
            Keys.onUpPressed: list.flick(0, 900)
            Keys.onDownPressed: list.flick(0, -900)

            delegate: Item {
                required property string modelData
                width: list.width
                height: paragraph.implicitHeight
                UiText {
                    id: paragraph
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: list.textWidth
                    text: parent.modelData
                    textFormat: Text.PlainText
                    role: "bodySmall"
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
