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
| `mock/Dogear/Backend/` | Mock `Dogear.Backend`: 28 public-domain books, scenarios |
| `tools/uishot.cpp`, `tools/make-assets.py` | Screenshot tool; asset generator (fonts, icon subset, mock covers) |
| `tests/` | `tst_ui` (Qt Quick Test): screens × sizes, contrast |

Controls: Icon, UiText, Button (5 kinds), IconButton, Card, ListRow, Switch, Slider,
SeekBar, LinearProgress, BusyIndicator, SearchField, TextField, Chip, SegmentedControl,
Stepper, Sheet, Snackbar, NavigationBar, NavigationRail (rail ↔ sidebar), TopBar,
Cover, DogEar, Logo, Skeleton, EmptyState, ScrollBar, ToolTip, Menu, MenuItem, Divider,
SectionHeader.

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
  `--text-scale 2`, `--rtl`, `--input touch`, `--playing`); no `--out` = live window.
- Mock args: `--scenario=`, `--set=KEY=VALUE`, `--system-scheme=dark`,
  `--platform=android`, `--inset-top=24`, `--pitch-correction=off`.

## For the second UI engineer (next)
1. **Discover** + catalogue page: catalogue variant of `BookTile`/`Shelf`
   (`providerId, bookKey`), `SearchField`, `Chip`, `EmptyState` (offline), a `Sheet`
   for "312 MB on mobile data?". Needs Catalog mocks.
2. **Downloads**: `ListRow` + `LinearProgress`, `Menu` (export/remove), `Snackbar`.
3. **Person**, **Series**: `TopBar`, `Cover`, `BookRow`, link `ListRow`s. 4. **Edit
   details**: `TextField`, `Chip`, `ConfirmSheet`. 5. Library folders, shortcut sheet
   (F1/?), "Go to time…", facet browsing (`FacetModel` is mocked).

## Not done yet (deferred by the PM, or rough)
- Gallery page; RTL/200 % are in `--full` only, not reviewed screen by screen.
- Keyboard-navigation test suite and seek-bar behaviour tests; shortcuts are
  implemented and were exercised by hand only.
- `huge` (5,000 books) and `error` scenarios; `missing` exists.
- Catalog / Downloads / SimilarBooks / PersonDetails / SeriesDetails mocks.
- Plurals use `Format.plural` (English forms); move to `qsTr("%n …")` with a
  generated English `.qm` when translations start.
- Library status filter is not remembered (view and sort are). SeekBar: dragging
  away does not cancel (Esc does); its bubble can touch the screen edge.
- Night "dim player" look (LR-SLP-9), first-run hint system, kids mode: not built.
- qmllint: 88 warnings remain, all in three categories that Qt 6.4 cannot
  express otherwise — *Unqualified access* (70: delegates/Components using ids
  of their page; the fix is `pragma ComponentBehavior: Bound`, 6.5+ only),
  *Cannot defer property assignment* (12: ids inside `contentItem`/`background`;
  harmless, the style is never swapped), *QJSValue may not be a method* (4:
  `Qt.callLater` in the mock) and one *layoutDirection not found on
  QQmlApplication* (missing from 6.4's type info; works at runtime).

## Contract changes (see the change log in `docs/ui-backend-contract.md`)
`App.systemColorScheme/systemHighContrast/systemReducedMotion/systemTextScale/
touchPrimary/insetTop/Bottom/Left/Right/windowState/saveWindowState()`,
`Settings.runAction()`, `BookListModel.missingOnly`,
`BookDetails.hasCustomCover`, `Player.sleepDurationMs`, chapter role
`isPlayed`; schema fields `keywords`, `buttonText`, `confirm`
(`app/settings/SCHEMA.md` should document them — not my file).
