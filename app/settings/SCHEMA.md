# Settings schema format

`settings-schema.json` declares every user setting once (ADR-015). The
settings screens are generated from it, defaults come from it, and the
backend validates writes against it. Adding a setting means adding one entry
here and reading the value where it is needed — no UI work.

The tree is **hierarchical on purpose** (OB-8): a new user sees a handful of
categories with a few plain choices each; an experienced user can switch on
*advanced* settings and drill into sub-pages.

```jsonc
{
  "version": 1,
  "categories": [
    {
      "id": "playback",                 // unique among siblings; [a-z][A-Za-z0-9]*
      "title": "Playback",
      "summary": "Skipping, speed and resuming",   // one line under the title
      "icon": "play",                   // name from the design system's icon set
      "groups": [                       // sections on this category's page
        {
          "id": "skipping",
          "title": "Skipping",
          "settings": [
            {
              "key": "playback/skipForwardSeconds",   // "<category>/<name>", stable forever
              "type": "int",            // bool | int | real | string | choice | duration | color | action
              "default": 30,
              "min": 5, "max": 300, "step": 5,
              "unit": "s",              // shown after the value; optional
              "title": "Skip forward",
              "description": "How far the forward button jumps.",   // optional, one sentence
              "advanced": false,        // true = hidden until "Show advanced settings" is on
              "platforms": ["android", "linux", "windows"],   // optional; default all
              "dependsOn": { "key": "playback/someToggle", "equals": true },   // optional; disables the row otherwise
                                        // ("notEquals": value is also accepted: enabled unless the key has that value)
              "restartRequired": false, // optional
              "keywords": ["jump", "seek"],   // optional; extra words settings search matches
              "buttonText": "Rescan now",      // action type only: the button label
              "confirm": "Rescan every library folder?"   // action type only: ask before running
            }
          ]
        }
      ],
      "children": [ /* nested categories: same shape, shown as sub-pages */ ]
    }
  ]
}
```

## Types

| `type` | Extra fields | Stored as | Control |
|--------|--------------|-----------|---------|
| `bool` | — | bool | Switch |
| `int`, `real` | `min`, `max`, `step`, `unit` | number | Stepper or slider |
| `duration` | `min`, `max`, `step` (all in seconds) | int seconds | Duration picker |
| `string` | `maxLength`, `placeholder`, `pattern` (a regular expression the whole text must match) | string | Text field |
| `choice` | `choices: [{ "value": …, "label": "…", "description"?: "…", "platforms"?: […] }]` (a choice with `platforms` is offered only there) | the chosen `value` | Radio list / dropdown |
| `color` | — | `"#rrggbb"` | Colour swatches |
| `action` | `action: "<id>"`, `buttonText`, optional `confirm` — no stored value | — | Button; the backend runs the named action via `Settings.runAction(id)` (e.g. `library.rescan`, `storage.clearCache`); asks first when `confirm` is set |

Optional on any setting: `keywords` (extra words the settings search
matches), `platforms`, `dependsOn`, `restartRequired`. On `action` only:
`buttonText` (the button label) and `confirm` (question asked first).

The backend (`app/src/SettingsStore.cpp`) refuses writes that do not match
the type, `min`/`max`, `choices`, `maxLength` or `pattern`; a stored value that no
longer validates reads as the default; a value equal to the default is not
stored. Actions run in `app/backend/SettingsBackend.cpp`, except `ui.*`, which
`SettingRow.qml` handles by opening a page or sheet.

## Rules

* Only settings that do something are listed. An idea for a setting goes into
  `docs/STATUS.md`, not here: `tst_app_settings` fails for a key that no code
  reads and for an action that nothing runs.
* A `bool`, `string` or `action`, and a `choice` whose options do not explain
  themselves, has a `description` that says what changes. What it says has to
  stay true when the behaviour changes.
* Keys never change once shipped. To replace a setting, add a new key and
  migrate the old value in the backend.
* Every setting has a default that is right for a new user; nobody should
  need to open settings to have a good first experience.
* `title` and `description` are sentence case, plain words, no jargon.
  They are translated by key (`settings.<key>.title`) at runtime.
* Dangerous or destructive operations are `action`s with a confirmation in
  the UI, never plain toggles.
* A category should fit on one screen without advanced settings shown; if it
  does not, split it with `children`.
