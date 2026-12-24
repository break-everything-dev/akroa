# Third-party code and assets

`NOTICE` lists what the builds contain; `packaging/licences/` has the texts
and `components.json`, the list behind *Settings › About › Licences*. CI puts
the texts into the AppImage and the Windows folder with
`tools/ci/collect-licences.sh`; on Android the page in the app carries them.

When a component is added or changes version, update `NOTICE`,
`components.json` and the text together. `tst_app_settings` fails when they
disagree with each other, with the pins in `cmake/AkroaDependencies.cmake` or
with the Qt version of the release builds. After a change of the Qt version
run `packaging/licences/qt-notices.py`, which collects the notices of the
code inside Qt.

## Fonts and icons

Assets bundled with Akroa, where they came from and under which licence.
Only licences that let Akroa stay MIT are accepted (Apache-2.0, ISC, MIT, OFL-1.1
for fonts). Regenerate the derived files with `ui/tools/make-assets.py`.

| Asset | Bundled as | Source | Licence | Changes |
|---|---|---|---|---|
| Literata 3 (Regular, Medium) | `ui/Akroa/Ui/assets/fonts/AkroaSerif-*.ttf` | npm `@expo-google-fonts/literata` 0.4.3 (Google Fonts; github.com/googlefonts/literata) | SIL OFL 1.1 — `LICENSE-AkroaSerif-OFL.txt` | Renamed family to "Akroa Serif" |
| Atkinson Hyperlegible Next (Regular, Medium, SemiBold) | `ui/Akroa/Ui/assets/fonts/AkroaSans-*.ttf` | npm `@expo-google-fonts/atkinson-hyperlegible-next` 0.4.1 (github.com/googlefonts/atkinson-hyperlegible-next) | SIL OFL 1.1 — `LICENSE-AkroaSans-OFL.txt` | Renamed family to "Akroa Sans"; tabular figures made the default digits |
| Phosphor Icons 2.1 (Regular, Fill), 80-glyph subset | `ui/Akroa/Ui/assets/fonts/AkroaIcons*.ttf`, names in `ui/Akroa/Ui/Icons.qml` | npm `@phosphor-icons/web` 2.1.2 (phosphoricons.com) | MIT — `LICENSE-AkroaIcons-MIT.txt` | Subset; renamed family |

Neither font declares a Reserved Font Name; the renamed families are
modified versions under the same OFL 1.1 licence.

The mock backend's sample covers (`ui/mock/Akroa/Backend/covers/`) are drawn
by `ui/tools/make-assets.py` with the fonts above; the titles they show are
public-domain works.
