# UI and colour customization reference (GlyphForge 1.1)

GlyphForge 1.0 was deliberately monochrome: pure white ink on black (dark theme)
or pure black ink on white (light theme). GlyphForge 1.1 keeps those themes as
the **defaults** but lets a scenario add colours and reshape the UI through the
manifest's optional `ui` object and per-entity colour fields, using truecolor
terminal output when the terminal supports it.

Everything here is still pure text: there are no images, fonts or graphics
files. Colour applies to terminal cells (foreground/background RGB). See
[scenario-format.md §3.12](scenario-format.md#312-ui--scenario-ui-customization)
for the schema tables and [combat.md §11](combat.md#11-battle-ui-and-colours)
for battle colours.

## 1. Theme vs palette

* The **theme** (`dark`/`light`) is the monochrome base. It decides the default
  ink: dark = white-on-black, light = black-on-white. Theme precedence is
  `--theme` → `saves/config.json` → manifest `theme` → `dark`; the player can
  toggle it with `T` or pause menu → Toggle Theme.
* The scenario **palette** (`ui.palette`) overrides individual roles with
  explicit colours. A role that is absent from the palette falls back to the
  monochrome ink style, so a partial palette is valid and colour is optional.
* Cells drawn with an explicit RGB foreground/background are emitted as
  **24-bit truecolor** (`SGR 38;2;r;g;b` / `48;2;r;g;b`). Cells without explicit
  colours use the theme, exactly like 1.0.

This means a scenario that defines no `ui` looks identical to 1.0 (monochrome),
and a scenario can colour only what it cares about.

### 1.1 Terminal requirements

* UTF-8 terminal with a font containing the glyphs you use.
* Truecolor support for palette colours: modern terminals (Windows Terminal,
  recent Windows consoles with VT enabled, xterm-256color derivatives, iTerm2,
  kitty, alacritty, GNOME Terminal, ... ) render 24-bit SGR. Terminals that do
  not understand 24-bit colour may approximate or ignore the colour; the game
  keeps running.
* The monochrome themes work on any ANSI/VT-capable terminal. A terminal that
  is too small shows a "terminal too small" notice; sizing guidance is in
  [controls.md](controls.md).

## 2. Colour format

Every colour field accepts:

* `#rrggbb` — six hex digits, e.g. `#ff8040`;
* `#rgb` — three hex digits, each expanded by doubling (`#f80` = `#ff8800`).

Hex digits are case-insensitive. Anything else is a validation error
(`field "color" must be a #rrggbb colour`, or
`ui palette role "x" must be a #rrggbb colour`). Empty/absent fields mean "no
explicit colour" (theme fallback).

## 3. Palette roles

`ui.palette` is an object mapping a role name to a colour. The allowed roles are
fixed; an unknown role is a validation error (`unknown ui palette role "x"`).

| Role | Used for |
| --- | --- |
| `text` | general text, unit names, HUD text, tile default foreground |
| `dim` | secondary text, disabled entries, hints, empty slots |
| `border` | panel boxes, separators, map frame, vertical splits |
| `panel` | panel interiors and filled bars (top/bottom bars, toasts): sets the background; plain text inside panels inherits it |
| `title` | screen titles, item/skill/achievement names in detail panes, title art |
| `accent` | highlights: selected detail headings, turn/system log lines, phase labels, prompts |
| `player` | player map glyph and party units in battle (battle falls back to it via the `party` colour alias when this role is set) |
| `npc` | NPC map glyphs |
| `enemy` | enemy glyphs and enemy unit lines in battle |
| `item` | item glyphs in lists, skill glyph fallback |
| `hp` | HP values/bars in HUD/status/inventory |
| `mp` | MP values/bars |
| `gold` | gold amounts, prices, unlocked achievement names |
| `damage` | damage log lines, defeat wording |
| `heal` | healing log lines, victory wording, learnable markers |
| `dialogue` | dialogue body text |
| `speaker` | dialogue speaker name |
| `toast` | toast text |
| `cursor` | selection background (menus/lists), mouse-hover highlight cell (with contrast text), battle cursor |
| `map_bg` | map viewport background (fills the whole map area) |
| `range` | movement-range and attack-range preview cells (`.`) in battle |
| `area` | area-of-effect preview cells (`*`) in battle |
| `grid` | solid `#` terrain in battle |

Behaviour details worth knowing:

* **`panel`** is the only role that sets a background for whole panels and
  bars. When `panel` is set, plain foreground roles drawn inside a panel get the
  panel background, so there are no theme-coloured holes. Bars use the panel
  background with `text` (or an automatic contrast colour) as foreground.
* **`cursor`** is used as a background for the selected row; the text on it uses
  an automatic black/white contrast colour chosen by luminance. Mouse-hover
  highlight uses the same scheme with the `cursor` background.
* **`map_bg`** fills the map viewport and is also used as the background of map
  entities that have no explicit background, so NPCs/items/player glyphs blend
  into the map instead of leaving theme-coloured squares.
* Missing roles simply fall back to monochrome ink, so an empty palette (or no
  `ui` at all) is valid.

A complete 23-role dark palette (validated with `--check` in the docs example):

```json
"ui": {
  "borders": "double",
  "map_frame": "single",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": true,
  "cursor_glyph": "*",
  "title_art": [ " D O C S   D E M O ", " a reference example " ],
  "palette": {
    "text": "#d8d8e0",
    "dim": "#707080",
    "border": "#8a7a68",
    "panel": "#101018",
    "title": "#ffc860",
    "accent": "#60c0ff",
    "player": "#ffffff",
    "npc": "#a0ffa0",
    "enemy": "#ff8080",
    "item": "#ffd060",
    "hp": "#60ff60",
    "mp": "#60a0ff",
    "gold": "#ffd060",
    "damage": "#ff6060",
    "heal": "#60ff60",
    "dialogue": "#ffffff",
    "speaker": "#ffd060",
    "toast": "#c0ffff",
    "cursor": "#ffd060",
    "map_bg": "#08080c",
    "range": "#4060a0",
    "area": "#a04040",
    "grid": "#303040"
  }
}
```

A light-colour example (from the tutorial package) uses the same roles with a
light background and dark ink:

```json
"ui": {
  "borders": "single",
  "map_frame": "single",
  "cursor_glyph": "*",
  "palette": {
    "text": "#202020", "dim": "#606060", "border": "#405060",
    "panel": "#f0f0e8", "title": "#206030", "accent": "#2060a0",
    "player": "#202020", "npc": "#205020", "enemy": "#a02020",
    "item": "#806000", "hp": "#208020", "mp": "#2040a0",
    "gold": "#806000", "damage": "#c02020", "heal": "#208020",
    "dialogue": "#202020", "speaker": "#206030", "toast": "#a05000",
    "cursor": "#a03000", "map_bg": "#f8f8f0", "range": "#80a0d0",
    "area": "#d08080", "grid": "#909080"
  }
}
```

## 4. Per-entity colours

Besides the global palette, individual data entries can carry a `color`:

| Data | Field | Where it appears |
| --- | --- | --- |
| map tile | `legend[].fg`, `legend[].bg` | the tile's glyph in the map viewport; `fg` overrides `text`, `bg` overrides `map_bg` |
| NPC | `npcs[].color` | NPC glyph on the map (wins over the `npc` palette role) |
| item | `items[].color` | item glyph in the inventory/items lists |
| class | `classes[].color` | class colour; the player's battle unit uses it when no `player` palette role is set |
| actor | `actors[].color` | party actor battle unit glyph |
| enemy | `enemies[].color` | enemy battle unit glyph |
| skill | `skills[].color` | skill glyph in the skill tree and skill name in the battle skill list |
| achievement | `achievements[].color` | achievement glyph in the tree (when unlocked) |

Precedence on the map: tile `fg`/`bg` → NPC `color` → palette role → theme ink.
Precedence for the player glyph: palette `player` → class colour → theme ink.
In battle, a unit's own `color` (class/actor/enemy) wins over the theme's
party/enemy role; if absent, `player` (party) or `enemy` palette colours are
used.

## 5. Layout and HUD options

| Field | Default | Effect |
| --- | --- | --- |
| `borders` | `"single"` | `single`/`double` draw panel boxes in that line style; `none` removes panel boxes (panels still fill with `panel` colour and keep titles) |
| `map_frame` | `"none"` | `single`/`double` draw a box around the whole map viewport; `none` draws edge to edge |
| `dialogue_position` | `"bottom"` | `bottom` or `top` placement of the dialogue box |
| `show_hud` | `true` | top bar with player name, level, HP/MP, gold and playtime |
| `show_hints` | `true` | bottom hint line on the explore screen |
| `show_playtime` | `true` | whether the playtime segment appears in the HUD (only when `show_hud` is on) |
| `cursor_glyph` | `"+"` | glyph drawn on the map tile under the mouse (one terminal cell) |
| `title_art` | empty | up to 12 lines (≤160 bytes each) shown centred on the title screen **instead of** the default logo/tagline; the scenario title/subtitle still appear below when space allows |

The map viewport is centred when the map is smaller than the terminal and
scrolls around the player when it is larger, regardless of these options. The
Scenario Info screen (pause menu/title → Scenario Info) prints the active `ui`
settings for debugging.

## 6. Things that are *not* customizable

* No per-map UI override — `ui` is manifest-level only.
* No custom fonts, images, animation, screen transitions, or terminal control
  sequences from scenarios. Scenarios can set cell colours and text; the engine
  lays out every cell (control characters are dropped by the renderer).
* UI text wording is engine-localized, not scenario-authored (see
  [localization.md](localization.md)).
* Battle layout (grid/status/log/action panels) is fixed; only colours change.
* The status/HUD field set is fixed; there is no custom HUD layout.

## 7. Verification notes

The two settings above are the palettes of the docs example (dark) and the
tutorial package (light); both packages pass `--check`. A `--replay --frames`
run of the docs example verified the *layout* consequences in plain text: tiles
used their glyphs (`#` walls, `'` grass, `~` water), `map_frame` drew a
single-line border, `borders: "double"` produced double-line panels, and the HUD
omitted playtime (`show_playtime: false`). `--frames` output is a plain-text
dump, so the actual colours and the mouse-hover `cursor_glyph` are not visible
there; the colour mapping (tile `fg`/`bg`, entity colours, palette roles,
truecolor SGR emission) and the hover highlight are implemented in
`battle.cpp`/`render.cpp`/`terminal.cpp` as described above and are observable
in an interactive truecolor terminal.

Limitations: exotic or low-colour terminals may not show truecolor; themes and
palettes are tested on the standard 100×30 headless canvas used by `--frames`.
