# SPDX-License-Identifier: GPL-3.0-or-later
# Dogear.Ui: design tokens, controls, the application shell and screens.
# Files in sub-folders import the module itself ("import Dogear.Ui").

set(ui_singletons Theme.qml Icons.qml Adaptive.qml Format.qml Router.qml Keymap.qml UiState.qml)
set_source_files_properties(${ui_singletons} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(dogear_ui STATIC)
qt_add_qml_module(dogear_ui
    URI Dogear.Ui
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${DOGEAR_UI_QML_DIR}/Dogear/Ui"
    IMPORT_PATH "${DOGEAR_MOCK_QML_DIR}"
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
        controls/DogEar.qml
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
        screens/PlaceholderPage.qml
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
        assets/fonts/DogearSerif-Regular.ttf
        assets/fonts/DogearSerif-Medium.ttf
        assets/fonts/DogearSans-Regular.ttf
        assets/fonts/DogearSans-Medium.ttf
        assets/fonts/DogearSans-SemiBold.ttf
        assets/fonts/DogearIcons.ttf
        assets/fonts/DogearIconsFill.ttf)
target_link_libraries(dogear_ui PRIVATE Qt6::Quick)
