// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

// Navigation requests from screens and controls. Main.qml is the only
// listener; screens never reach into the shell or into each other.
QtObject {
    signal navigateRequested(string destination)
    signal bookRequested(int bookId)
    signal personRequested(int personId, string name)
    signal seriesRequested(int seriesId, string name)
    signal editRequested(int bookId)
    signal catalogBookRequested(string providerId, string bookKey)
    signal playerRequested(bool open)
    signal sheetRequested(string name, var properties)
    signal pageRequested(var page, var properties)
    signal backRequested()
    signal searchRequested()
    signal settingsRequested(string categoryId)
    // Emitted by the shell once the target page is showing.
    signal searchFieldFocusRequested()
    signal settingsCategoryRequested(string categoryId)
    signal libraryFiltersRequested()

    // destination: "home" | "library" | "discover" | "downloads" | "settings"
    function navigate(destination: string) { navigateRequested(destination) }
    function openBook(bookId: int) { bookRequested(bookId) }
    function openPerson(personId: int, name: string) { personRequested(personId, name) }
    function openSeries(seriesId: int, name: string) { seriesRequested(seriesId, name) }
    function openEditDetails(bookId: int) { editRequested(bookId) }
    function openCatalogBook(providerId: string, bookKey: string) { catalogBookRequested(providerId, bookKey) }
    function openPlayer() { playerRequested(true) }
    function closePlayer() { playerRequested(false) }
    // name: "speed" | "sleep" | "chapters" | "bookmarks" | "choice" | "confirm" | "missing"
    function openSheet(name: string, properties) { sheetRequested(name, properties || {}) }
    // page: a Component or a URL; pushed onto the main page stack.
    function push(page, properties) { pageRequested(page, properties || {}) }
    function back() { backRequested() }
    function focusSearch() { searchRequested() }
    function openSettings(categoryId: string) { settingsRequested(categoryId) }
}
