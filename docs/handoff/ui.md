# Handoff: UI (design system, shell, core screens, mock backend)

Read `docs/ux/ux-spec.md` first (direction, navigation, keyboard map, tokens).

## Layout of `ui/`
| Path | What |
|---|---|
| `Dogear/Ui/Theme.qml` | Tokens: colour roles per theme × accent, fonts, sizes, radii, motion. Reads choices via `Setting` |
| `Dogear/Ui/Adaptive.qml` | Size classes (`compact/medium/expanded`, `shortHeight`), `touch`, `pageMargin` |
| `Dogear/Ui/Format.qml`, `Router.qml`, `Icons.qml` | Time/speed text; navigation requests; icon name → glyph (generated) |
| `Dogear/Ui/controls/` | 29 controls on `QtQuick.Templates` (list below) |
| `Dogear/Ui/books/` | BookTile, BookRow, ContinueCard, Shelf |
| `Dogear/Ui/screens/`, `sheets/`, `shell/`, `Main.qml` | Pages, sheets, mini-player, window |
| `mock/Dogear/Backend/`, `MockSupport/` | Mock `Dogear.Backend` (28 books, 23 LibriVox-like titles, downloads); C++ `MockListModel` |
| `tools/uishot.cpp`, `tools/make-assets.py` | Screenshot tool; asset generator (fonts, icon subset, mock covers) |
| `tests/` | `tst_ui`: screens × sizes, contrast, live theme roles, model types, seek bar |

Controls: the 29 files in `controls/` (Templates-based; Sheet adapts bottom sheet ↔ dialog).

## How to …
- **Add a screen**: `FocusScope` in `screens/`, listed in `Dogear/Ui/CMakeLists.txt`.
  Navigate only via `Router` (`openBook`, `push(component|url, props)`, `openSheet`).
  Swap `placeholderPage` in `Main.qml`'s `on…Requested` handler for it; optional
  `handleBack(): bool`. Add its route to `tst_screens.qml` and the shot script.
- **Sheet**: subclass `Sheet` (children `width: sheet.innerWidth`); add to `Main.openSheet`.
- **Component**: Templates base, `StateLayer` hover/press, `FocusRing` on `visualFocus`,
  disabled opacity, ≥ 48 dp, `Accessible.*`, `Theme` tokens only.
- **Theme/accent**: add to `Theme.bases` / `Theme.accents` (light + dark), to
  `themeModes`/`accentNames` and the schema choices; `tst_contrast` checks it.
  Then regenerate `tests/theme-golden.js` (every palette, checked unchanged by
  `tst_systemcolours`) — only when a palette is meant to change.
- **System colours** (`systemColors`): `Theme.systemColoursFor()` maps
  `SystemPalette` to the roles (rules in ux-spec §8); not in `themeModes`.
  `Theme.systemColoursAdjusted` drives the note in `SettingRow`. Tests set
  the application palette through `MockPalette` (Dogear.MockSupport);
  `uishot --palette tools/palettes/<scheme>.json` does the same for shots.
  Schema: choices may carry `platforms`, `dependsOn` may use `notEquals`
  (both UI-only; `app/settings/SCHEMA.md` still to be updated by its owner).
  Later: Android Material You (Qt's palette there is not the wallpaper
  colours; needs a backend `App` property). On Windows with Qt < 6.6 the
  highlight is the classic system highlight, not the Settings accent
  (`SystemPalette.accent` is 6.6+).
- **Icon**: add to `ICONS` in `ui/tools/make-assets.py`, run `--only icons`. An icon
  font (Phosphor subset) beat SVG/PathSvg: tintable, crisp at any density, no image
  decoding, ~37 KB for two weights, identical on 6.4 and Android.
- **Add a setting**: schema entry only; the settings UI is generated.

## Adaptive layout
`Main.qml` feeds `Adaptive.windowWidth/Height`. Compact: bottom bar +
mini-player, Now Playing is a full-screen layer. Medium: rail, same player
(cover beside controls when wide). Expanded: sidebar + docked Now Playing
panel; pages get ~790 dp on a 1440 dp laptop, so Book details switches to two
columns at 720 dp and Settings to two panes at 740 dp. Insets come from
`App.inset*`. Input kind: `App.touchPrimary`, then pointer events.

## Tooling
- Tests `ctest --test-dir build/agent-ui -L ui` (any QML warning fails);
  lint `cmake --build build/agent-ui --target all_qmllint`.
- `tools/ui-screenshots.sh [--full]` → `build/ui-shots/`. One shot: `uishot --size
  412x915 --theme dark --route sheet:sleep --out x.png` (`--scenario empty|missing`,
  `--text-scale 2`, `--rtl`, `--input touch`, `--playing`, `--palette file.json`
  with `--theme systemColors`); no `--out` = live window.
- Mock args: `--scenario=`, `--set=KEY=VALUE`, `--system-scheme=dark`,
  `--platform=android`, `--inset-top=24`, `--pitch-correction=off`.

## Milestone 2 (built) and next
Built: Discover (`DiscoverPage`, `CatalogTile`), catalogue book page (stream per section,
download with the mobile-data choice via `ConfirmSheet.alternative*`), Downloads,
Person, Series (gaps link to the catalogue). Next for the second UI engineer:
**Edit details** (`TextField`, `Chip`, `ConfirmSheet`), Library folders, shortcut sheet
(F1/?), "Go to time…", facet browsing (`FacetModel` mocked), Internet Archive tab.
**Models rule**: use `count`, roles and `model:` only; never ListModel API.
Round 3 (QA fixes): Library folders page, filter sheet (facets, source, missing), offline
badges, scan-failure banner (`UiState`), one snackbar at a time (top over the full player),
tight player reflow at large text, error skip, shortcut sheet from `Keymap` (Main dispatches
from the same table), catalogue error/size-unknown states, Discover language filter. QA-19 (HC light/dark) needs schema choices.

## Not done yet (deferred by the PM, or rough)
- Gallery page; RTL/200 % are in `--full` only, not reviewed screen by screen.
- Keyboard-navigation test suite and seek-bar behaviour tests; shortcuts are
  implemented and were exercised by hand only.
- `huge` (5,000 books) and `error` scenarios; `missing` exists.
- SimilarBooks mock; catalogue paging (`canFetchMore`) is not exercised.
- Plurals use `Format.plural` (English forms); move to `qsTr("%n …")` with a
  generated English `.qm` when translations start.
- Library status filter is not remembered (view and sort are). SeekBar: dragging
  away does not cancel (Esc does); its bubble can touch the screen edge.
- Night "dim player" look (LR-SLP-9), first-run hint system, kids mode: not built.
- qmllint: see `all_qmllint`; warnings remain, all in three categories that Qt 6.4 cannot
  express otherwise — *Unqualified access* (92: delegates/Components using ids
  of their page; the fix is `pragma ComponentBehavior: Bound`, 6.5+ only),
  *Cannot defer property assignment* (16: ids inside `contentItem`/`background`;
  harmless, the style is never swapped), *QJSValue may not be a method* (7:
  `Qt.callLater` in the mock) and one *layoutDirection not found on
  QQmlApplication* (missing from 6.4's type info; works at runtime).

## Contract changes (see the change log in `docs/ui-backend-contract.md`)
`App.systemColorScheme/systemHighContrast/systemReducedMotion/systemTextScale/
touchPrimary/insetTop/Bottom/Left/Right/windowState/saveWindowState()`,
`Settings.runAction()`, `BookListModel.missingOnly`,
`BookDetails.hasCustomCover`, `Player.sleepDurationMs`, chapter role
`isPlayed`; schema fields `keywords`, `buttonText`, `confirm`. v2: lists are
QAbstractItemModels (mock: `MockListModel`, `var`-typed), `searchHint`,
`download(allowMetered)`, `Downloads.metered`, `statusText`, `SeriesDetails.gaps`.
