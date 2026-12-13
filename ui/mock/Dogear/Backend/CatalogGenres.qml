// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Dogear.MockSupport

// Mock of CatalogGenres: roles name, bookCount.
MockListModel {
    property string providerId: ""

    Component.onCompleted: {
        const counts = {}
        Catalog._entries.forEach(e => e.genres.forEach(g => counts[g] = (counts[g] || 0) + 1))
        _setRows(Object.keys(counts).sort().map(g => ({ name: g, bookCount: counts[g] })))
    }
}
