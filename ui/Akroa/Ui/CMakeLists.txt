# SPDX-License-Identifier: MIT
# Akroa.Ui: design tokens, controls, the application shell and screens.
# Files in sub-folders import the module itself ("import Akroa.Ui").

set(ui_singletons Theme.qml Icons.qml Adaptive.qml Format.qml Router.qml Keymap.qml UiState.qml)
set_source_files_properties(${ui_singletons} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(akroa_ui STATIC)
qt_add_qml_module(akroa_ui
    URI Akroa.Ui
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${AKROA_UI_QML_DIR}/Akroa/Ui"
    IMPORT_PATH "${AKROA_MOCK_QML_DIR}"
    QML_FILES
        ${ui_singletons}
        Main.qml
        controls/Icon.qml
        controls/UiText.qml
        controls/FocusRing.qml
        controls/StateLayer.qml
        controls/Button.qml
        controls/IconButton.qml
        controls/Card.qml
        controls/ListRow.qml
        controls/Switch.qml
        controls/Slider.qml
        controls/SeekBar.qml
        controls/LinearProgress.qml
        controls/BusyIndicator.qml
        controls/SearchField.qml
        controls/TextField.qml
        controls/Chip.qml
        controls/SegmentedControl.qml
        controls/Stepper.qml
        controls/Sheet.qml
        controls/Snackbar.qml
        controls/NavigationBar.qml
        controls/NavigationRail.qml
        controls/TopBar.qml
        controls/Cover.qml
        controls/PageFold.qml
        controls/Logo.qml
        controls/Skeleton.qml
        controls/EmptyState.qml
        controls/ScrollBar.qml
        controls/ToolTip.qml
        controls/Menu.qml
        controls/MenuItem.qml
        controls/Divider.qml
        controls/SectionHeader.qml
        books/BookTile.qml
        books/BookRow.qml
        books/ContinueCard.qml
        books/Shelf.qml
        books/SuggestionTile.qml
        books/CatalogTile.qml
        shell/MiniPlayer.qml
        shell/ScanFailureBanner.qml
        screens/LibraryFoldersPage.qml
        sheets/LibraryFilterSheet.qml
        sheets/ShortcutsSheet.qml
        screens/HomePage.qml
        screens/LibraryPage.qml
        screens/BookPage.qml
        screens/NowPlaying.qml
        screens/SettingsPage.qml
        screens/SettingsCategoryPage.qml
        screens/SettingRow.qml
        screens/NetworkUsePage.qml
        screens/LicencesPage.qml
        screens/LicenceTextPage.qml
        screens/DiscoverPage.qml
        screens/CatalogBookPage.qml
        screens/DownloadsPage.qml
        screens/PersonPage.qml
        screens/SeriesPage.qml
        sheets/SpeedSheet.qml
        sheets/SleepSheet.qml
        sheets/ChaptersSheet.qml
        sheets/ChoiceSheet.qml
        sheets/ConfirmSheet.qml
        sheets/MissingBooksSheet.qml
    RESOURCES
        assets/fonts/AkroaSerif-Regular.ttf
        assets/fonts/AkroaSerif-Medium.ttf
        assets/fonts/AkroaSans-Regular.ttf
        assets/fonts/AkroaSans-Medium.ttf
        assets/fonts/AkroaSans-SemiBold.ttf
        assets/fonts/AkroaIcons.ttf
        assets/fonts/AkroaIconsFill.ttf)
target_link_libraries(akroa_ui PRIVATE Qt6::Quick)
