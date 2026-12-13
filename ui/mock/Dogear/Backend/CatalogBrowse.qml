// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport

// Mock of CatalogBrowse: newest, popular, or by genre/author/language.
MockListModel {
    id: model

    property string providerId: ""
    property string kind: "newest"
    property string value: ""
    property string language: ""
    property int status: LoadStatus.Idle
    property string errorText: ""
    readonly property bool canFetchMore: false

    function fetchMore() {}
    function refresh() { _run() }

    onKindChanged: Qt.callLater(_run)
    onValueChanged: Qt.callLater(_run)
    onLanguageChanged: Qt.callLater(_run)

    readonly property Connections _catalog: Connections {
        target: Catalog
        function onRevisionChanged() { model._run() }
        function onOnlineChanged() { model._run() }
    }
    function _run() {
        if (!Catalog.online) {
            _clear()
            errorText = qsTr("Dogear can’t reach LibriVox right now. Your own books still play.")
            status = LoadStatus.Error
            return
        }
        const rows = Catalog._select(kind, value, "", language)
        _setRows(rows)
        errorText = ""
        status = rows.length > 0 ? LoadStatus.Ready : LoadStatus.Empty
    }

    Component.onCompleted: _run()
}
