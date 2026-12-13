// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.Ui

// Text in one of the type roles: display, headline, title (serif);
// titleSmall, body, bodyStrong, bodySmall, label, caption (sans).
Text {
    property string role: "body"
    property bool muted: false

    font: Theme.fonts[role] !== undefined ? Theme.fonts[role] : Theme.fonts.body
    color: muted ? Theme.textMuted : Theme.text
    textFormat: Text.PlainText
    lineHeight: role === "body" || role === "bodySmall" ? 1.18 : 1.04
    Accessible.role: Accessible.StaticText
    Accessible.name: text
}
