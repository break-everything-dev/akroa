#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regenerates the bundled UI assets. The outputs are committed, so a normal
build needs neither Python nor network.

  fonts   ui/Dogear/Ui/assets/fonts/DogearSerif-*.ttf   (Literata, renamed)
          ui/Dogear/Ui/assets/fonts/DogearSans-*.ttf    (Atkinson Hyperlegible
                                                        Next, tabular figures
                                                        made the default)
  icons   ui/Dogear/Ui/assets/fonts/DogearIcons*.ttf    (Phosphor, subset)
          ui/Dogear/Ui/Icons.qml                        (name -> glyph map)
  covers  ui/mock/Dogear/Backend/covers/*.jpg           (drawn here, for the mock)

Usage (packages unpacked with `npm pack <name>` + tar, see docs/THIRD-PARTY.md):
  make-assets.py --literata DIR --atkinson DIR --phosphor DIR [--only fonts|icons|covers]

Requires: fontTools, Pillow.
"""
import argparse
import os
import re
import sys

from fontTools import subset
from fontTools.ttLib import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
UI = os.path.dirname(HERE)
FONT_DIR = os.path.join(UI, "Dogear", "Ui", "assets", "fonts")
ICONS_QML = os.path.join(UI, "Dogear", "Ui", "Icons.qml")
COVER_DIR = os.path.join(UI, "mock", "Dogear", "Backend", "covers")

# Design-system icon name -> Phosphor icon name. Screens use the left-hand
# names only, so the icon set can be replaced without touching them.
ICONS = {
    "home": "house", "library": "books", "discover": "compass",
    "downloads": "download-simple", "settings": "gear-six",
    "search": "magnifying-glass", "close": "x", "clear": "x-circle",
    "back": "arrow-left", "forward": "arrow-right",
    "chevron-right": "caret-right", "chevron-left": "caret-left",
    "chevron-down": "caret-down", "chevron-up": "caret-up",
    "more": "dots-three-vertical", "play": "play", "pause": "pause",
    "previous-chapter": "skip-back", "next-chapter": "skip-forward",
    "skip-back": "arrow-counter-clockwise", "skip-forward": "arrow-clockwise",
    "bookmark": "bookmark-simple", "bookmarks": "bookmarks-simple",
    "sleep": "moon", "timer": "timer", "speed": "gauge",
    "chapters": "list-bullets", "check": "check",
    "check-circle": "check-circle", "circle": "circle",
    "radio-on": "radio-button", "warning": "warning",
    "error": "warning-circle", "info": "info", "add": "plus",
    "remove": "minus", "sort": "sort-ascending", "filter": "funnel",
    "grid": "squares-four", "list": "rows", "folder": "folder",
    "folder-add": "folder-plus", "person": "user", "narrator": "microphone",
    "tag": "tag", "series": "stack", "delete": "trash",
    "edit": "pencil-simple", "image": "image", "link": "link",
    "external": "arrow-square-out", "globe": "globe",
    "volume": "speaker-high", "palette": "palette",
    "sliders": "sliders-horizontal", "privacy": "shield-check",
    "storage": "hard-drives", "text-size": "text-aa",
    "accessibility": "person-arms-spread", "keyboard": "keyboard",
    "headphones": "headphones", "clock": "clock",
    "history": "clock-counter-clockwise", "offline": "wifi-slash",
    "spinner": "circle-notch", "book": "book-open", "restart": "repeat",
    "undo": "arrow-u-up-left", "copy": "copy", "expand": "arrows-out-simple",
    "collapse": "arrows-in-simple", "help": "question", "export": "export",
    "backup": "floppy-disk", "language": "translate", "wifi": "wifi-high",
    "star": "star", "lock": "lock", "sun": "sun", "stop": "stop",
}
MIRRORED_IN_RTL = ["back", "forward", "chevron-right", "chevron-left", "external", "undo"]


def rename(font, family, style, weight=None):
    """Gives the file an app-private family name so it can never clash with a
    system-installed copy, and one family/style pair every platform agrees on."""
    name = font["name"]
    name.names = [n for n in name.names if n.nameID not in (1, 2, 3, 4, 6, 16, 17, 21, 22, 25)]
    postscript = (family + "-" + style).replace(" ", "")
    for name_id, value in ((1, family), (2, style), (3, f"{family} {style}; Dogear"),
                           (4, f"{family} {style}"), (6, postscript)):
        name.setName(value, name_id, 3, 1, 0x409)
        name.setName(value, name_id, 1, 0, 0)
    if weight is not None:
        font["OS/2"].usWeightClass = weight


def freeze_tabular_figures(font):
    """Points the character map at the font's own `tnum` glyphs, because QML on
    Qt 6.4 cannot switch OpenType features and clock digits must not jitter."""
    gsub = font["GSUB"].table
    lookups = set()
    for record in gsub.FeatureList.FeatureRecord:
        if record.FeatureTag == "tnum":
            lookups.update(record.Feature.LookupListIndex)
    mapping = {}
    for index in lookups:
        for sub in gsub.LookupList.Lookup[index].SubTable:
            sub = getattr(sub, "ExtSubTable", sub)
            mapping.update(getattr(sub, "mapping", {}))
    for table in font["cmap"].tables:
        for codepoint, glyph in list(table.cmap.items()):
            if glyph in mapping:
                table.cmap[codepoint] = mapping[glyph]
    return len(mapping)


def make_fonts(literata, atkinson):
    os.makedirs(FONT_DIR, exist_ok=True)
    for folder, style, weight in (("400Regular", "Regular", 400), ("500Medium", "Medium", 500)):
        font = TTFont(os.path.join(literata, folder, f"Literata_{folder}.ttf"))
        rename(font, "Dogear Serif", style, weight)
        font.save(os.path.join(FONT_DIR, f"DogearSerif-{style}.ttf"))
    for folder, style, weight in (("400Regular", "Regular", 400), ("500Medium", "Medium", 500),
                                  ("600SemiBold", "SemiBold", 600)):
        font = TTFont(os.path.join(atkinson, folder, f"AtkinsonHyperlegibleNext_{folder}.ttf"))
        frozen = freeze_tabular_figures(font)
        rename(font, "Dogear Sans", style, weight)
        font.save(os.path.join(FONT_DIR, f"DogearSans-{style}.ttf"))
        print(f"DogearSans-{style}: {frozen} tabular glyphs made default")


def make_icons(phosphor):
    os.makedirs(FONT_DIR, exist_ok=True)
    css = open(os.path.join(phosphor, "src", "regular", "style.css"), encoding="utf-8").read()
    codepoints = {m.group(1): int(m.group(2), 16) for m in re.finditer(
        r'\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9a-fA-F]+)"', css)}
    missing = sorted(v for v in ICONS.values() if v not in codepoints)
    if missing:
        sys.exit("Unknown Phosphor icons: " + ", ".join(missing))
    wanted = sorted({codepoints[v] for v in ICONS.values()})
    for source, family, out in (("regular/Phosphor.ttf", "Dogear Icons", "DogearIcons.ttf"),
                                ("fill/Phosphor-Fill.ttf", "Dogear Icons Fill", "DogearIconsFill.ttf")):
        font = TTFont(os.path.join(phosphor, "src", source))
        options = subset.Options()
        options.layout_features = []
        options.hinting = False
        options.glyph_names = False
        options.notdef_outline = True
        subsetter = subset.Subsetter(options)
        subsetter.populate(unicodes=wanted)
        subsetter.subset(font)
        rename(font, family, "Regular", 400)
        font.save(os.path.join(FONT_DIR, out))
    lines = [
        "// SPDX-License-Identifier: GPL-3.0-or-later",
        "// Generated by ui/tools/make-assets.py from the ICONS table there.",
        "// Do not edit by hand: add the icon to that table and run the script.",
        "pragma Singleton",
        "import QtQuick",
        "",
        "QtObject {",
        "    // Design-system icon name -> glyph in the bundled icon fonts.",
        "    readonly property var glyphs: ({",
    ]
    for name in sorted(ICONS):
        lines.append(f'            "{name}": "\\u{codepoints[ICONS[name]]:04x}",')
    lines += [
        "        })",
        "    // Icons that point along the reading direction and flip in right-to-left layouts.",
        "    readonly property var mirroredInRtl: (" + repr(MIRRORED_IN_RTL).replace("'", '"') + ")",
        "",
        "    function has(name: string): bool {",
        "        return glyphs[name] !== undefined",
        "    }",
        "",
        "    function glyph(name: string): string {",
        "        if (name === \"\")",
        "            return \"\"",
        "        const g = glyphs[name]",
        "        if (g === undefined) {",
        "            console.warn(\"Icons: unknown icon name\", name)",
        "            return \"\"",
        "        }",
        "        return g",
        "    }",
        "}",
        "",
    ]
    with open(ICONS_QML, "w", encoding="utf-8") as out:
        out.write("\n".join(lines))
    print(f"icons: {len(ICONS)} names, {len(wanted)} glyphs")


# ---- Sample covers for the mock backend (our own drawings, no third-party art) ----

COVERS = [
    # file, template, title, author, colours
    ("pride-and-prejudice", "cloth", "Pride and Prejudice", "Jane Austen", ("#7A2E3A", "#F1DDB5")),
    ("emma", "bands", "Emma", "Jane Austen", ("#D9822B", "#F6EFE0", "#2A2320")),
    ("persuasion", "type", "Persuasion", "Jane Austen", ("#E8E1D0", "#27384A", "#B5523B")),
    ("tale-of-two-cities", "type", "A Tale of Two Cities", "Charles Dickens", ("#1E2A44", "#F3E7CF", "#D14B3D")),
    ("great-expectations", "cloth", "Great Expectations", "Charles Dickens", ("#2F4B3C", "#E9D8A6")),
    ("christmas-carol", "sun", "A Christmas Carol", "Charles Dickens", ("#8E1F2B", "#F5E9D3", "#E0B251")),
    ("adventures-of-sherlock-holmes", "type", "The Adventures of Sherlock Holmes", "Arthur Conan Doyle", ("#2B2B2B", "#EDE6D6", "#C89B3C")),
    ("study-in-scarlet", "bands", "A Study in Scarlet", "Arthur Conan Doyle", ("#A32B2B", "#F4EEE2", "#231F1C")),
    ("sign-of-the-four", "cloth", "The Sign of the Four", "Arthur Conan Doyle", ("#3B3355", "#E7D9B8")),
    ("hound-of-the-baskervilles", "sun", "The Hound of the Baskervilles", "Arthur Conan Doyle", ("#1F3230", "#DCE5DA", "#E7C76A")),
    ("anne-of-green-gables", "sun", "Anne of Green Gables", "L. M. Montgomery", ("#3F7A54", "#F7F0DC", "#F2B84B")),
    ("anne-of-avonlea", "bands", "Anne of Avonlea", "L. M. Montgomery", ("#4F8FA8", "#F7F2E4", "#22323A")),
    ("wonderful-wizard-of-oz", "type", "The Wonderful Wizard of Oz", "L. Frank Baum", ("#1F7A5C", "#F8F1D8", "#F2C230")),
    ("marvelous-land-of-oz", "cloth", "The Marvelous Land of Oz", "L. Frank Baum", ("#6A4C93", "#F2E3B3")),
    ("time-machine", "sun", "The Time Machine", "H. G. Wells", ("#23395B", "#E8EEF2", "#F26B4E")),
    ("war-of-the-worlds", "type", "The War of the Worlds", "H. G. Wells", ("#B33A2B", "#F6E9D7", "#231A16")),
    ("twenty-thousand-leagues", "tall", "Twenty Thousand Leagues Under the Seas", "Jules Verne", ("#0F4C5C", "#E6F0EE", "#F2B66D")),
    ("around-the-world", "bands", "Around the World in Eighty Days", "Jules Verne", ("#2E6F95", "#F5F0E1", "#1D2B36")),
    ("frankenstein", "cloth", "Frankenstein", "Mary Shelley", ("#263238", "#CFD8C0")),
    ("dracula", "type", "Dracula", "Bram Stoker", ("#141414", "#E9E2D2", "#9E1B1B")),
]


def make_covers():
    from PIL import Image, ImageDraw, ImageFont

    os.makedirs(COVER_DIR, exist_ok=True)
    serif = os.path.join(FONT_DIR, "DogearSerif-Medium.ttf")
    serif_regular = os.path.join(FONT_DIR, "DogearSerif-Regular.ttf")
    sans = os.path.join(FONT_DIR, "DogearSans-Medium.ttf")

    def wrap(draw, text, font, width):
        lines, line = [], ""
        for word in text.split():
            trial = (line + " " + word).strip()
            if draw.textlength(trial, font=font) <= width or not line:
                line = trial
            else:
                lines.append(line)
                line = word
        return lines + [line]

    def fit(draw, text, path, width, height, start, floor=18, max_lines=5):
        size = start
        while size > floor:
            font = ImageFont.truetype(path, size)
            lines = wrap(draw, text, font, width)
            widest = max(draw.textlength(l, font=font) for l in lines)
            if len(lines) <= max_lines and len(lines) * size * 1.14 <= height and widest <= width:
                return font, lines
            size -= 2
        font = ImageFont.truetype(path, floor)
        return font, wrap(draw, text, font, width)

    def block(draw, lines, font, x, y, fill, align="left", width=0):
        step = font.size * 1.14
        for i, line in enumerate(lines):
            dx = 0
            if align == "center":
                dx = (width - draw.textlength(line, font=font)) / 2
            draw.text((x + dx, y + i * step), line, font=font, fill=fill)
        return y + len(lines) * step

    for name, template, title, author, colours in COVERS:
        w, h = (400, 600) if template == "tall" else (480, 480)
        img = Image.new("RGB", (w, h), colours[0])
        d = ImageDraw.Draw(img)
        small = ImageFont.truetype(sans, 19)
        if template == "cloth":
            bg, ink = colours
            d.rectangle((22, 22, w - 23, h - 23), outline=ink, width=3)
            d.rectangle((32, 32, w - 33, h - 33), outline=ink, width=1)
            font, lines = fit(d, title.upper(), serif, w - 130, 220, 46)
            top = 110 + (220 - len(lines) * font.size * 1.14) / 2
            end = block(d, lines, font, 65, top, ink, "center", w - 130)
            d.line((w / 2 - 34, end + 18, w / 2 + 34, end + 18), fill=ink, width=2)
            d.ellipse((w / 2 - 5, end + 13, w / 2 + 5, end + 23), fill=ink)
            block(d, [author], small, 65, h - 92, ink, "center", w - 130)
        elif template == "bands":
            band, paper, ink = colours
            d.rectangle((0, 150, w, 330), fill=paper)
            font, lines = fit(d, title, serif, w - 80, 150, 50)
            top = 150 + (180 - len(lines) * font.size * 1.14) / 2
            block(d, lines, font, 40, top, ink, "center", w - 80)
            block(d, [author.upper()], small, 40, 372, paper, "center", w - 80)
            d.ellipse((w / 2 - 26, 50, w / 2 + 26, 102), outline=paper, width=3)
        elif template == "type":
            bg, ink, accent = colours
            d.rectangle((40, 44, 104, 52), fill=accent)
            font, lines = fit(d, title, serif, w - 80, 290, 68, max_lines=5)
            block(d, lines, font, 40, 76, ink)
            block(d, [author], small, 40, h - 68, ink)
        elif template == "sun":
            bg, ink, accent = colours
            d.ellipse((w - 250, -70, w + 70, 250), fill=accent)
            d.rectangle((0, h - 150, w, h), fill=ink)
            font, lines = fit(d, title, serif, w - 90, 190, 50, max_lines=4)
            top = h - 170 - len(lines) * font.size * 1.14
            block(d, lines, font, 40, top, ink)
            block(d, [author], small, 40, h - 96, bg)
        else:  # tall: a book-shaped cover, to exercise aspect-fit
            bg, ink, accent = colours
            for i in range(7):
                y = 330 + i * 34
                d.arc((-60, y, w + 60, y + 120), 180, 360, fill=accent, width=3)
            font, lines = fit(d, title, serif, w - 70, 250, 44, max_lines=6)
            block(d, lines, font, 35, 52, ink)
            block(d, [author], ImageFont.truetype(serif_regular, 22), 35, h - 62, ink)
        img.save(os.path.join(COVER_DIR, name + ".jpg"), quality=84, optimize=True)
    print(f"covers: {len(COVERS)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--literata")
    parser.add_argument("--atkinson")
    parser.add_argument("--phosphor")
    parser.add_argument("--only", choices=["fonts", "icons", "covers"])
    args = parser.parse_args()
    if args.only in (None, "fonts"):
        make_fonts(args.literata, args.atkinson)
    if args.only in (None, "icons"):
        make_icons(args.phosphor)
    if args.only in (None, "covers"):
        make_covers()


if __name__ == "__main__":
    main()
