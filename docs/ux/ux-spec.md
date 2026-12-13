# Dogear UX specification

Acceptance criteria live in `docs/product/listener-requirements.md` (LR-…);
this document is how the UI meets them. Keep it true as the UI changes.

## 1. Principles
1. **Your place first.** Opening Dogear answers "where was I?"; one tap resumes.
2. **Calm at rest, rich on demand.** Five transport controls and four
   secondary actions on the player; everything else one tap away (More,
   sheets, long-press / right-click). No setting is needed for a good start.
3. **Every gesture has a button; every button has a key.** Touch, mouse and
   keyboard-only users reach every function (LR-THM-5, LR-THM-7, LR-PLT-9).
4. **Nothing surprising.** No autoplay, no modal for background events, no
   bright surface at night, no destructive action without a plain warning.
5. **Honest words.** Empty states say why and offer the next step; errors say
   what happened and what is safe ("your place is saved").

## 2. Visual direction
Bookbinding. Light themes are cool paper (#F6F7F4) with green-black ink and
a bookcloth-green accent (#1F5A4A); dark themes are a deep green-black
(#111916) lit by a **gilt** accent (#E2B45C), like lettering on a spine —
warm enough for bedside listening without glare; Black is true #000 for
OLED. Titles are set in a book face (**Dogear Serif** = Literata), all UI text
in **Dogear Sans** (Atkinson Hyperlegible Next, tabular figures so clocks do
not jitter). Covers lead: large, nearly square-cornered (4 dp), never cropped;
books without art get a cloth-bound placeholder lettered with the title. The
one signature: the **dog-ear** — a folded corner in the accent colour on every
cover you are partway through, and in the logo. Shapes elsewhere are soft
(cards 18 dp, sheets 26 dp, pill buttons); no shadows, no gradients, no blur.

## 3. Navigation per size class (`Adaptive`)
| Class | Width | Navigation | Now Playing | Mini-player |
|---|---|---|---|---|
| compact | < 600 dp | bottom bar (5) | full-screen layer, slides up | above the bar |
| medium | 600–1023 | rail (icons + labels) | full-screen; cover beside controls when wide | bottom of content |
| expanded | ≥ 1024 | sidebar with wordmark | docked right panel (360–460 dp) | hidden (panel shows it) |

Destinations: Home, Library, Discover, Downloads, Settings. Pages push onto
one stack per destination. **Back** (Android back, Esc, mouse back button):
close sheet → close full-screen player → page's own back (Settings detail
pane) → pop → go Home → leave the app (Android). Height class `shortHeight`
(< 520 dp, phone landscape) tightens the player title.

## 4. Screen inventory
| Screen | Purpose / primary actions | Status |
|---|---|---|
| Home | Continue listening (hero + rows, one-tap Resume), up next in series, recently added; empty → first-run choices; missing-books banner | built |
| Library | Covers/list, search as you type, sort, status chips, scan progress | built (facets left) |
| Book details | Play/Resume/Listen again, mark (un)finished, start over, chapters, bookmarks, description, details with provenance, location, links, next in series; More: edit, cover, remove | built |
| Now Playing | Scrubber, transport, speed, sleep, chapters, bookmark; More: details, bookmarks, settings | built |
| Speed / Sleep / Chapters+Bookmarks sheets | see §5 | built |
| Settings | Generated from schema; search; advanced switch; per-setting and per-page reset; two panes when wide | built |
| Choice / Confirm / Missing-books sheets | Choice setting; destructive confirmations; OB-10 decision (Keep is default) | built |
| Discover, catalogue book page | LibriVox search (title starts / surname) and browse; sections stream; download with size and the mobile-data choice (default: wait for Wi-Fi) | built |
| Downloads | Storage used vs budget, progress, pause/resume/cancel/retry, export a copy | built |
| Person, Series | Person: links, own and free books; Series: order, up next, gaps with free copies | built |
| Edit details | Field editor, cover choice, swap author/narrator | placeholder → 2nd engineer |
| Library folders, Shortcuts sheet, Licences, Go to time | management and reference | placeholder / not started |

## 5. Player layout
Compact portrait, top to bottom: collapse ⌄ and More ⋮ · cover (fills the
remaining height, square) · "Chapter 8 of 12" (accent label) · chapter title
(serif headline) · "Book, by Author" · scrubber · elapsed / time left in book
at speed / chapter remaining · transport `|◀  ↺15  ▶  ↻30  ▶|` (play 72 dp,
skips 56 dp, lower half of the screen, LR-THM-8) · secondary row: Speed (shows
1.25×), Sleep (shows countdown), Chapters, Bookmark (long-press: list).
Medium landscape / phone landscape: cover left 42 %, controls right.
Expanded: the same column in the docked panel. At > 130 % text the secondary
row becomes 2 × 2 and the page scrolls.

**Scrubber** (`SeekBar`): covers the current chapter (setting: whole book);
a thin line beneath shows the whole book with the chapter's span marked.
Dragging shows a bubble with target time and offset; seeks on release; Esc
cancels; arrow keys step (Shift: 30 s); Home/End; screen readers get spoken
time and increase/decrease actions. Every jump offers "Jumped from 1:02:03 ·
Go back" (snackbar, Ctrl+Z).

**Speed sheet**: big current value, − / slider / + (0.05 steps), preset chips
from settings, what it applies to, pitch warning when the engine cannot
preserve pitch, "Back to 1×". **Sleep sheet**: the usual duration as one big
button (≤ 2 actions, LR-SLP-1), other presets, end of chapter (disabled with
reason when there are none), custom length; while running: countdown, +5,
+15, Cancel. **Chapters sheet**: current chapter highlighted and centred,
played state, durations; Bookmarks tab with add, jump, delete (undo).

## 6. Input rules
- Touch targets ≥ 48 dp (chips draw 36 dp inside 48); play 72 dp (88 with
  "Larger player controls").
- Pointer: hover state layers, tooltips naming the control and its shortcut,
  persistent thin scroll bars, play button on cover hover. Input kind is
  learnt from events (`Adaptive.touch`), never from the OS name.
- Long-press / right-click opens related settings or lists; never the only path.
- Focus: visible 2 dp ring (accent, or text colour in high contrast).

**Keyboard map** (unmodified keys only when the focused control does not use them):
| Key | Action | Key | Action |
|---|---|---|---|
| Space, media key | play / pause | ← / → | skip back / forward |
| Ctrl+← / Ctrl+→ | previous / next chapter | [ / ] | speed −/+ 0.1× |
| B | add bookmark | T | sleep timer sheet |
| S | speed sheet | C | chapters sheet |
| N | open Now Playing | / or Ctrl+F | search library |
| Ctrl+Z | undo last jump | Ctrl+, | settings |
| Ctrl+1…4 | Home, Library, Discover, Downloads | Esc, Back | back (see §3) |
On the scrubber: ←/→ fine step, Shift coarse, Home/End, Esc cancels a drag.

## 7. Design tokens (`Theme`)
- **Colour roles**: bg, surface, surfaceAlt, outline (decorative),
  outlineStrong (≥ 3:1 boundaries), text, textMuted, accent, onAccent,
  accentSoft, onAccentSoft, danger, onDanger, success, warning,
  inverseSurface/Text/Accent (snackbars, tooltips), focusRing, hover (8 %),
  pressed (14 %), scrim.
- **Type** (px at 100 %, × text scale): display 34, headline 26, title 21
  (serif, medium); titleSmall 17 semibold, body 16, bodyStrong 16 semibold,
  bodySmall 14, label 14 semibold, caption 13 (sans). Navigation labels cap
  at 130 %.
- **Space**: 4, 8, 12, 16, 24, 32, 48. Page margin 16 (compact) / 24.
- **Radii**: cover 4, small 8, medium 12, card 18, sheet 26, pills full.
- **Elevation**: none drawn; layers separate by surface tone, hairline
  outline in light themes, scrim behind sheets.
- **Motion**: 120 / 220 / 360 ms, OutCubic (OutQuint for sheets and the
  player layer). Reduced motion (OS or setting) → 0 ms.
- **Unit**: 1 dp = 1 logical px (Qt applies the device pixel ratio).

## 8. Themes
System (follows OS appearance and high-contrast flag; "When the device is
dark" chooses Dark or Black), Light, Sepia, Dark, Black, High contrast (light
or dark by OS). Accents: bookcloth green/gilt (default), oxblood, ink blue,
plum — each tuned per light/dark; high contrast ignores the accent. Sheets
and dialogs stay inside the theme's range (no bright surface in dark themes).

**System colours** (Linux and Windows) applies the desktop's colour scheme
(KDE colour scheme, Windows colours — Qt's palette, active group) to
Dogear's design; it follows scheme changes live. Light or dark comes from
the scheme's window colour (luminance below 0.179, where black and white
text contrast equally, is dark). Mapping: window → bg; base → surface
(a 1.04:1 tone of bg instead if base matches bg or sits on the other side
of mid-grey); alternateBase → surfaceAlt (≥ 1.08:1 from surface and bg,
else a tone of surface); windowText → text; text halfway to placeholderText
→ textMuted; highlight → accent (and focus ring, dog-ear fold);
highlightedText → onAccent; the first of mid / midlight / light / dark that
is 1.25–3:1 against bg and surface → outline (else a tone of surface);
outline taken to 3:1 → outlineStrong. Derived: accentSoft = surface tinted
with up to 20 % highlight (less if text needs it), onAccentSoft = text
halfway to accent; danger / success / warning (and onDanger) = Dogear's own
light or dark values; inverseSurface = text 8 % towards bg, inverseText =
bg, inverseAccent = highlight; scrim neutral black. Generated covers keep
their cloth colours (they are content, like cover art). **Never unreadable:**
every foreground is checked against each background it is used on with the
rules of §9 and, if short, moved towards black (light backgrounds) or white
(dark) until it passes. Only when the scheme's own body text (window text)
had to move does Settings say "Some colours were adjusted to stay readable."
under the theme; darkening a light highlight for use as text, or choosing a
dark icon on it, is routine (stock Breeze needs both) and stays silent. The accent choice is disabled (kept, not reset) while System
colours is on.

## 9. Accessibility rules
- Contrast: text ≥ 4.5:1, ≥ 7:1 in high contrast, boundaries ≥ 3:1 — every
  role pair in every theme/accent is checked by `ui/tests/tst_contrast.qml`.
- State is never colour alone (switch thumb has a check, chips a tick,
  statuses are words).
- Text scale 100–200 % (OS or setting); titles wrap; pages scroll; layouts
  switch (player 2 × 2 row, stacked hero card) instead of clipping.
- Every control: accessible name, role, state; covers named "Cover of …"
  except where decorative next to the title; quiet by design (no
  continuous announcements).
- Right-to-left: layouts mirror via `LayoutMirroring`; direction-bearing
  icons flip; the dog-ear moves to the leading corner.
