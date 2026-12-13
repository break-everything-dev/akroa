// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes
import Dogear.Ui

// Book cover: loaded asynchronously at the displayed size, never stretched
// or cropped (sits on the bottom edge of its box), with slightly rounded
// corners. Without art, a cloth-bound placeholder with the title is drawn,
// its colour derived from the title. `dogEar` turns the corner down.
Item {
    id: root

    property url source
    property string title
    property string author
    property bool dogEar: false
    property color matte: Theme.bg
    property real radius: Theme.radiusCover
    property bool decorative: false

    readonly property bool hasImage: image.status === Image.Ready
    readonly property var cloth: Theme.coverPalette[hash(title) % Theme.coverPalette.length]

    implicitWidth: 160
    implicitHeight: 160
    Accessible.role: Accessible.Graphic
    Accessible.name: decorative ? "" : qsTr("Cover of %1").arg(title)
    Accessible.ignored: decorative

    function hash(s) {
        let h = 7
        for (let i = 0; i < s.length; ++i)
            h = (h * 31 + s.charCodeAt(i)) | 0
        return Math.abs(h)
    }

    Image {
        id: image
        anchors.fill: parent
        source: root.source
        asynchronous: true
        cache: true
        fillMode: Image.PreserveAspectFit
        verticalAlignment: Image.AlignBottom
        sourceSize.width: Math.ceil(root.width * Screen.devicePixelRatio)
        sourceSize.height: Math.ceil(root.height * Screen.devicePixelRatio)
        smooth: true
        visible: root.hasImage
    }

    Item {
        id: frame
        width: root.hasImage ? image.paintedWidth : root.width
        height: root.hasImage ? image.paintedHeight : root.height
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter

        Rectangle {
            id: placeholder
            visible: !root.hasImage
            anchors.fill: parent
            color: root.cloth.cloth
            Rectangle {
                id: inner
                anchors.fill: parent
                anchors.margins: Math.max(3, parent.width * 0.06)
                color: "transparent"
                border.width: Math.max(1, parent.width / 120)
                border.color: root.cloth.ink
                opacity: 0.55
            }
            Text {
                anchors.fill: inner
                anchors.margins: Math.max(4, parent.width * 0.06)
                anchors.bottomMargin: authorText.visible ? authorText.height + parent.width * 0.08 : anchors.margins
                text: root.title
                color: root.cloth.ink
                font.family: Theme.serifFamily
                font.weight: Font.Medium
                font.pixelSize: Math.max(9, root.width * 0.12)
                fontSizeMode: Text.Fit
                minimumPixelSize: 7
                wrapMode: Text.Wrap
                maximumLineCount: 5
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                textFormat: Text.PlainText
            }
            Text {
                id: authorText
                visible: root.width >= 96 && root.author !== ""
                anchors.bottom: inner.bottom
                anchors.bottomMargin: parent.width * 0.06
                anchors.horizontalCenter: inner.horizontalCenter
                width: inner.width - parent.width * 0.1
                text: root.author
                color: root.cloth.ink
                font.family: Theme.sansFamily
                font.pixelSize: Math.max(8, root.width * 0.065)
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
            }
        }

        // Rounded corners without an effect: paint the matte outside a rounded rectangle.
        Shape {
            anchors.fill: parent
            visible: root.radius > 0
            asynchronous: true
            ShapePath {
                readonly property real w: frame.width
                readonly property real h: frame.height
                readonly property real r: Math.min(root.radius, frame.width / 4)
                fillColor: root.matte
                strokeWidth: -1
                fillRule: ShapePath.OddEvenFill
                startX: 0; startY: 0
                PathLine { x: frame.width; y: 0 }
                PathLine { x: frame.width; y: frame.height }
                PathLine { x: 0; y: frame.height }
                PathLine { x: 0; y: 0 }
                PathMove { x: Math.min(root.radius, frame.width / 4); y: 0 }
                PathLine { x: frame.width - Math.min(root.radius, frame.width / 4); y: 0 }
                PathArc { x: frame.width; y: Math.min(root.radius, frame.width / 4); radiusX: Math.min(root.radius, frame.width / 4); radiusY: radiusX }
                PathLine { x: frame.width; y: frame.height - Math.min(root.radius, frame.width / 4) }
                PathArc { x: frame.width - Math.min(root.radius, frame.width / 4); y: frame.height; radiusX: Math.min(root.radius, frame.width / 4); radiusY: radiusX }
                PathLine { x: Math.min(root.radius, frame.width / 4); y: frame.height }
                PathArc { x: 0; y: frame.height - Math.min(root.radius, frame.width / 4); radiusX: Math.min(root.radius, frame.width / 4); radiusY: radiusX }
                PathLine { x: 0; y: Math.min(root.radius, frame.width / 4) }
                PathArc { x: Math.min(root.radius, frame.width / 4); y: 0; radiusX: Math.min(root.radius, frame.width / 4); radiusY: radiusX }
            }
        }

        DogEar {
            visible: root.dogEar
            anchors.top: parent.top
            anchors.right: parent.right
            size: Math.max(10, Math.round(frame.width * 0.15))
            matte: root.matte
        }
    }
}
