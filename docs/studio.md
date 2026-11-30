# Studio: the in-app scenario editor (GlyphForge 1.1)

GlyphForge 1.1 includes **Studio**, a terminal UI for creating and editing
scenario source trees without leaving the application and without Python. It
edits a normal source directory (`game.json`, `maps/*.json`, `scripts/*.gfs`,
optional `music/`), validates it with the real engine loader and script
compiler, packs it with the built-in C++ ZIP writer, and can launch a playtest.

This page documents Studio as implemented in `src/game/studio.hpp` /
`src/game/studio.cpp` and hosted by `src/app.cpp`. Related pages:
[scenario-format.md](scenario-format.md) for the data being edited,
[packaging.md](packaging.md) for `--pack`/installers, [script-reference.md](script-reference.md)
for the script language.

## 1. Launching

* `glyphforge --studio` — start directly in Studio.
* In the interactive scenario picker, press **N** — open Studio (also offered
  when no scenarios are found).
* After Studio quits it returns to the picker; the game itself is not started
  unless you use playtest.

Studio is a full-screen TUI. It needs at least **80×24** terminal cells; below
that it shows an "enlarge the terminal" notice (F10, Q or Esc still quits). All
dialogs and forms are keyboard driven; mouse clicks are supported as shortcuts
(§4).

Studio works on `<current working directory>/games` by default (the same `games/` the
picker scans), so a packed scenario appears in the picker immediately.

## 2. Screens

```text
Project list
└─ Overview ── Manifest form
   ├─ Maps ───── Map list ── Map editor ── entity forms
   ├─ Scripts ── Script list ── Script editor
   ├─ Data editors ── Data list ── Entry list ── entry forms
   ├─ Validate / Pack / Playtest (modal result)
   ├─ Save all
   └─ Close project
```

Header/footer show the screen, project id, status/toast line and the screen's
key hints. Modals (single-line text input, choice list, scrollable
errors/help) float on top and capture all input.

### 2.1 Global keys

These work on every screen (not inside a modal):

| Key | Action |
| --- | --- |
| `F1` | help (scrollable key reference) |
| `F2` | save **all** dirty files (manifest, maps, scripts) |
| `F3` | validate (packs in memory, loads, compiles → result modal) |
| `F4` | validate then pack to `<games>/<id>.zip` |
| `F5` | validate then request a playtest of a temporary package |
| `F6` | map list (blocked while inside a form/map/script editor) |
| `F7` | script list (same restriction) |
| `F8` | data editors list (same restriction) |
| `F10` | quit Studio (asks to save when the project is dirty) |

`Esc` is the universal "back/cancel"; `Q`/`Esc` on the project list quit Studio.
List screens support Up/Down, PageUp/PageDown (5 rows), Home/End and Enter.

### 2.2 Project list

Studio scans `games/` for **sub-directories containing a `game.json`** (hidden
directories are skipped) and lists them as `id — title` (or a warning when
`game.json` cannot be parsed).

| Key | Action |
| --- | --- |
| Up/Down, PageUp/PageDown, Home/End | select |
| Enter | open the selected project (overview) |
| `N` | new project |
| `R` | rescan the games directory |
| `Q` / `Esc` | quit Studio |

**New project** asks for a project id (slug: `a-z`, `0-9`, `_`, `-`, 1–64
characters) and then a title, and refuses to reuse an existing directory. It
creates and opens:

```text
games/<id>/game.json        theme dark, start map start (2,2), Wanderer
                            with potion ×2, permissions off
games/<id>/maps/start.json  16×10 room with walls and a Guide NPC
games/<id>/scripts/intro.gfs  two `say` lines and a `notify` tip
```

The template validates cleanly; press `F3` to confirm, then edit.

### 2.3 Overview

The project home screen is a menu:

1. Manifest (form editor)
2. Maps
3. Scripts
4. Data editors (items/enemies/classes/skills/achievements/actors/encounters)
5. Validate
6. Pack
7. Playtest
8. Save all
9. Close project

Up/Down/PageUp/PageDown/Home/End select, Enter activates, `Esc` closes the
project (with the unsaved-changes prompt).

### 2.4 Manifest form

The manifest editor is a form with these fields (grouped by headings):

| Group | Fields |
| --- | --- |
| Metadata | `title`, `subtitle`, `author`, `version`, `description`, `credits`, content `language`, `theme` (enum) |
| Start position | `start.map`, `start.x`, `start.y`, `start.facing` (enum) |
| Player | `player.name`, `player.glyph`, `player.level`, `player.hp`, `player.mp`, `player.atk`, `player.def`, `player.gold`, `player.xp`, `player.speed`, `player.class`, `player.skill_points`, `player.skills` (comma list) |
| Permissions | `permissions.exec` (bool), `permissions.files` (enum none/read/write) |

Form keys: Up/Down move between fields (headings are skipped),
PageUp/PageDown ±8, Home/End first/last; Enter or Space edits the selected
field; Esc returns to the overview.

Editing behaviour:

* **Text fields** open a single-line editor: type, Backspace/Delete,
  Left/Right/Home/End move the caret, Enter confirms, Esc cancels (up to 320
  code points; surrounding whitespace is trimmed).
* **Integer fields** take a signed integer; the value is clamped to the field's
  valid range (the same ranges as the validator). Non-integers are rejected with
  a toast.
* **Boolean fields** toggle on Enter.
* **Enum fields** open a choice list (Up/Down/Home/End, Enter confirm, Esc
  cancel).
* **Comma lists** (player skills, item skills, class skills, prerequisites,
  encounter enemies/allies/terrain) are typed comma-separated; whitespace
  around entries is trimmed and empty entries dropped.

### 2.5 Data editors (`F8`)

Seven categories: **Items, Enemies, Classes, Skills, Achievements, Actors,
Encounters**. Selecting a category lists its entries (id and name); `Enter`
opens an entry form, `A` adds a valid default entry (`new_item_1`,
`new_enemy_1`, ...), `D` deletes the selected entry after a confirmation,
`Esc` goes back.

Entry form fields per category:

| Category | Fields |
| --- | --- |
| Items | id, name, glyph, color, description, kind (heal/mana/key/weapon/armor/accessory), amount, price, bonus HP/MP/ATK/DEF/SPD, granted skills (comma list) |
| Enemies | id, name, glyph, color, hp, mp, atk, def, speed, move, range, xp, gold, skills (comma list) |
| Classes | id, name, glyph, color, description, bonus HP/MP/ATK/DEF/SPD, growth HP/MP/ATK/DEF/SPD, move, range, starting skills (comma list) |
| Skills | id, name, glyph, color, description, kind, target, shape, range, area, power, MP, cooldown, required level, skill point cost, prerequisites (comma list), bonus HP/MP/ATK/DEF/SPD |
| Achievements | id, name, glyph, color, description, parent id (empty = root), hidden |
| Actors | id, name, glyph, color, class id, description, level, hp, mp, atk, def, speed, skills (comma list) |
| Encounters | id, name, music track, enemies (comma ids), extra allies (comma actor ids), can flee, escape distance, terrain rows (comma list of `#`/`.` strings) |

Defaults are internally consistent skeletons, but cross-references (skill ids,
class ids, item ids, music names) are only checked by `F3` — run validate
before packing.

### 2.6 Maps and the map editor

The **map list** (`F6`) shows `maps/*.json`. `Enter` opens the map editor, `A`
creates a new map (prompts for a slug id, creates a template JSON with default
legend and tiles and opens it), `D` deletes the map file (confirm), `Esc`
returns to the overview.

The **map editor** is a paint tool over the map's tiles with a side panel for
the legend palette and tools:

| Key | Action |
| --- | --- |
| Arrows | move the map cursor |
| Home/End | first/last column |
| PageUp/PageDown | first/last row |
| `1`–`5` | select tool: 1 Paint, 2 Start, 3 NPC, 4 Trigger, 5 Exit |
| `Tab` | next tool |
| Space / Enter | apply the current tool at the cursor |
| `P` | choose a paint tile from the map's legend (palette dialog) |
| `]` / `[` | cycle the paint tile forwards/backwards |
| Delete / Backspace | remove the NPC/trigger/exit under the cursor (tools 3–5) |
| `S` | save the map file |
| `Esc` | back to the map list (unsaved-changes prompt) |

Tool behaviour:

* **Paint** writes the currently selected legend character into the tile grid
  (the status line shows the palette tile); painting the same tile is a no-op.
* **Start** sets the manifest start to the cursor cell on this map
  (`start.map/x/y`); remember to save the manifest.
* **NPC / Trigger / Exit** — if an entity of that kind already occupies the
  cursor cell, its form opens; otherwise a new entity is added there and its
  form opens. New NPCs get a unique `npc_N` id and empty script; new triggers a
  `trigger_N` id with the first existing script path (if any); new exits are
  pre-filled with a target map (another map when available) and its first
  walkable cell.

Entity forms (also reached from the map editor) edit the usual map JSON fields:

| Kind | Fields |
| --- | --- |
| NPC | id, name, glyph, color, x, y, facing, solid, script path |
| Trigger | id, x, y, mode (enter/interact), once, script path |
| Exit | x, y, target map, target x/y, facing |

Save with `S` (map) and `F2` (everything). Unsaved map changes prompt
Save/Discard/Cancel when leaving the editor.

### 2.7 Scripts and the script editor

The **script list** (`F7`) lists `scripts/*.gfs` by file name. `Enter` opens
the script, `A` creates a new script (prompts for a slug; writes a two-line
template: a comment header, one `say` line), `D` deletes the file after a
confirmation, `Esc` returns.

The **script editor** shows the file's lines with a line cursor and scroll:

| Key | Action |
| --- | --- |
| Up/Down | move the line cursor |
| PageUp/PageDown | move 10 lines |
| Home/End | first/last line |
| Enter | edit the current line (single-line editor) |
| `I` | insert a new line after the cursor |
| `D` | delete the current line (confirm) |
| `S` | save the script file |
| `Esc` | back to the script list (unsaved-changes prompt) |

Editing a line or inserting one opens the single-line editor (type, Backspace,
Left/Right/Home/End, Enter confirm, Esc cancel). Studio does not parse scripts
while editing: indentation, comments and GFS structure are just text here; use
`F3` to compile.

### 2.8 Validate, pack and playtest

| Action | Key | What happens |
| --- | --- | --- |
| Validate | `F3` | Studio writes the manifest/maps/scripts from memory into an in-memory ZIP, loads it with the engine `Package::load_bytes`, compiles every script, and shows a scrollable result (`Validation OK: N map(s), M script(s), ...` or the engine's full error report). Nothing is written to disk. |
| Pack | `F4` | Validates first; on success writes `<games-dir>/<manifest id>.zip` with the deterministic C++ ZIP writer and shows the path and byte size. |
| Playtest | `F5` | Validates first; on success writes a temporary package (`<temp>/glyphforge-studio/<id>.zip`), then asks the host to run it in the normal game session. Studio keeps its state and returns after the playtest. |

Because validate/pack/playtest include **in-memory edits**, you can test without
`F2`; but save (`F2`/`S`) before leaving or hand-editing the files.

### 2.9 Unsaved changes

Studio tracks whether the manifest, any map or any script has unsaved edits:

* quitting Studio (`F10`, `Q`, `Esc` on project list) asks
  **Save and quit / Discard and quit / Cancel**;
* closing the project (Esc on the overview) asks
  **Save and close / Discard and close / Cancel**;
* leaving the map editor or script editor with unsaved changes for that file
  asks **Save / Discard / Cancel**.

Choosing Cancel returns to the editor; save errors are shown in a modal instead
of losing data.

## 3. What Studio writes

Studio edits the **source tree only** — the same files you can edit by hand:

```text
games/<project>/
  game.json
  maps/<id>.json
  scripts/<name>.gfs
  music/<name>.wav       (Studio never modifies music files)
```

* Saving uses 2-space indented JSON (`game.json` and maps) and plain UTF-8 text
  for scripts.
* Pack (`F4`) writes the ZIP next to the other games, not into the project.
* Playtest writes a throwaway copy under the system temp directory.
* There is no database and no hidden project file: deleting the directory
  removes the project from Studio's list.

## 4. Mouse support

Mouse is optional; everything works from the keyboard. When the terminal sends
mouse events, Studio accepts (0-based terminal coordinates):

* **footer key hints** — click to trigger that F-key/letter action;
* **list rows** — click selects; clicking the already-selected row activates it
  (open);
* **map cells** — click selects the cell; clicking the already-selected cell
  applies the current tool (paint/start/add-or-edit entity);
* **palette and tool rows** — click selects a paint tile or map tool;
* **form rows** — click selects a field; clicking the selected row edits it;
* **script lines** — click selects a line;
* **modal choice rows** — click selects; clicking the selected choice confirms.

The mouse wheel acts as Up/Down. Hover alone does nothing; there is no
drag-and-drop. Text-input modals are keyboard only.

## 5. Verifying a project

Recommended workflow:

1. `F3` — fix every validation error (they name the file and field).
2. `F2` — save everything.
3. `F5` — playtest the actual package in the game session; check dialogue,
   battles, menus, controls.
4. `F4` — pack; the `.zip` appears in `games/` and in the scenario picker.
5. Optionally run `glyphforge --check games/<id>.zip` from a terminal for the
   same validation outside Studio.

## 6. Verified behaviour

A headless host harness drove the Studio API (`Studio` from
`src/game/studio.hpp`) exactly as the real app does and confirmed:

* project list draws (and a "terminal too small" notice at 60×20);
* creating `games/probe_studio` wrote `game.json`, `maps/start.json`,
  `scripts/intro.gfs` and opened the overview;
* editing the manifest title through the form and `F2` changed `game.json`;
* painting a map tile with `]` (palette cycle) + Space and saving changed
  `maps/start.json`;
* editing a script line and saving changed `scripts/intro.gfs`;
* adding an item through the data editors and saving added the entry to
  `game.json`;
* `F3` reported `Validation OK: 1 map(s), 1 script(s), ...`;
* `F4` wrote `games/probe_studio.zip` and reported its size;
* `F5` produced a playtest package under the temp directory and requested the
  `PlayPackage` outcome;
* quitting with an unsaved map showed the unsaved-changes prompt, and choosing
  Discard quit Studio.

The Studio UI itself (drawing, mouse hit-testing) runs only in an interactive
terminal; it is fully keyboard driven and was exercised through the same public
API.

## 7. Limitations vs hand-editing JSON

Studio covers the common authoring loop, but it is not a raw JSON editor. These
things still require a text editor (or `F3` will simply flag them):

* **Manifest fields with no form**: `player.items` (starting inventory),
  `player.equipment` (starting equipment), `party` (starting party actors),
  `music` (the music name → WAV path table), and the whole `ui` block
  (palette, borders, map frame, dialogue position, HUD toggles, cursor glyph,
  title art), plus a manifest `id` change without renaming the directory.
* **Enemy fields with no form**: `ai` (AI rules) and `drops` (loot table).
* **Map fields with no form**: map `name`, `music`, `on_enter`, the legend
  itself (glyphs, names, `solid`, `fg`/`bg` colours) and map dimensions —
  Studio can paint with existing legend tiles but cannot add/recolour legend
  entries or resize a map (new maps use the fixed template size).
* **No raw JSON / script syntax checking while typing**; `F3` validates the
  whole package only.
* **No undo/redo**, no copy/paste between entries or maps, no multi-file search,
  no asset/music import, no project rename, no class-level view of references.
* **No localization authoring**: engine UI strings come from `lang/` files
  ([localization.md](localization.md)); scenario content is authored as-is.
* **Playtest is delegated**: Studio itself never executes scenario scripts; the
  host game session does (and applies the usual permission/consent rules).
* The UI labels are English in 1.1 (they are being routed through the runtime
  translation system); the keys/actions above are stable.
