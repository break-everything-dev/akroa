# Third-party assets

Assets bundled with Dogear, where they came from and under which licence.
Only licences that let Dogear stay MIT are accepted (Apache-2.0, ISC, MIT, OFL-1.1
for fonts). Regenerate the derived files with `ui/tools/make-assets.py`.

| Asset | Bundled as | Source | Licence | Changes |
|---|---|---|---|---|
| Literata 3 (Regular, Medium) | `ui/Dogear/Ui/assets/fonts/DogearSerif-*.ttf` | npm `@expo-google-fonts/literata` 0.4.3 (Google Fonts; github.com/googlefonts/literata) | SIL OFL 1.1 — `LICENSE-DogearSerif-OFL.txt` | Renamed family to "Dogear Serif" |
| Atkinson Hyperlegible Next (Regular, Medium, SemiBold) | `ui/Dogear/Ui/assets/fonts/DogearSans-*.ttf` | npm `@expo-google-fonts/atkinson-hyperlegible-next` 0.4.1 (github.com/googlefonts/atkinson-hyperlegible-next) | SIL OFL 1.1 — `LICENSE-DogearSans-OFL.txt` | Renamed family to "Dogear Sans"; tabular figures made the default digits |
| Phosphor Icons 2.1 (Regular, Fill), 80-glyph subset | `ui/Dogear/Ui/assets/fonts/DogearIcons*.ttf`, names in `ui/Dogear/Ui/Icons.qml` | npm `@phosphor-icons/web` 2.1.2 (phosphoricons.com) | MIT — `LICENSE-DogearIcons-MIT.txt` | Subset; renamed family |

Neither font declares a Reserved Font Name; the renamed families are
modified versions under the same OFL 1.1 licence.

The mock backend's sample covers (`ui/mock/Dogear/Backend/covers/`) are drawn
by `ui/tools/make-assets.py` with the fonts above; the titles they show are
public-domain works.
