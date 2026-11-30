# Troubleshooting and debugging

GlyphForge validates scenarios thoroughly and fails with readable messages. The
first rule of troubleshooting: **run `--check` (or Studio F3) and read the error
list**.

```powershell
.\build\glyphforge.exe --check mygame.zip
```

There are two stages and two headings:

* `CHECK FAILED` — the package itself is invalid: ZIP, JSON, schema, references,
  maps, WAV, start position, UI config.
* `SCRIPT CHECK FAILED` — the package loaded, but one or more `.gfs` files failed
  to compile. The package summary is printed first, then lines like
  `scripts/elder.gfs:12: unclosed block (missing end/endchoice)`.

Exit codes: `0` success, `1` validation/pack failure, `2` usage error (e.g.
`--check` without a path, `--replay` without an actions file, unknown action in
a replay file).

The in-app packer uses the same validation: `glyphforge --pack <source-dir>`
prints `PACK FAILED` plus the same messages, so you can validate a source tree
before packing. `--check` validates the finished archive, which also catches a
stale/incorrect `.zip`.

---

## 1. Package and JSON errors

### 1.1 Strict JSON

The parser is RFC 8259 strict. It rejects:

```text
CHECK FAILED
maps/room.json: line 6, column 27: expected ',' or '}' in object, found 's'
```

Common causes: trailing comma, comment (`//` or `/* */`), single quotes,
unquoted keys, `NaN`/`Infinity`, duplicate object keys
(`duplicate object key "x"`), invalid UTF-8. A UTF-8 BOM is accepted; a missing
comma is reported with line/column. Fix the JSON, not the engine.

### 1.2 Unknown fields

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - game.json: player: unknown field "speed_bonus"
```

Unknown fields are **errors** at every level — manifest, `start`, `player`,
classes, skills, items, enemies, AI rules, drops, encounters, actors,
achievements, music, `ui`, `palette`, permissions, maps, legend entries, exits,
NPCs, triggers. Delete the field or use the correct spelling. There is no
`_comment` escape hatch; put notes in `description`/`credits` or `.gfs`
comments.

### 1.3 1.1 content errors (real messages)

```text
- game.json: player references unknown class "rouge"
- game.json: party references unknown actor "ghost"
- game.json: encounter "e" references unknown enemy "ghost"
- game.json: enemy "slime" AI references unknown skill "nope"
- game.json: starting equipment "armor" must be a "armor" item
- game.json: ui: unknown ui palette role "banana"
- game.json: ui: ui palette role "text" must be a #rrggbb colour
- maps/room.json: legend "#": field "fg" must be a #rrggbb colour
- maps/room.json: unknown music "nope"
- maps/room.json: tiles[1][3] uses undefined tile glyph "?"
```

Fixes:

* **Classes/skills/actors/enemies/encounters/achievements:** the id must exist
  in the corresponding manifest list, and the spelling must match exactly
  (ids are lowercase slugs: `[a-z0-9_-]+`).
* **Skill prerequisites (`requires`)** must name existing skills in the manifest
  (and the tree is enforced when learning, not when defining).
* **AI rules:** `action` must be `attack`, `skill`, `move`, `flee` or `wait`;
  `target` must be `nearest`, `weakest`, `random` or `self`; a `skill` action
  needs an existing skill id. `when` is a small expression (numbers,
  `self.hp_pct`, `self.mp_pct`, `target.hp_pct`, `distance`, `round`,
  `allies_alive`, `enemies_alive`, parentheses, `and`/`or`/`not`,
  comparisons); an empty/true rule always matches and invalid rules are skipped
  at runtime.
* **Equipment:** a `weapon`/`armor`/`accessory` item goes in the matching
  `player.equipment` slot; consumables/key items cannot be equipped.
* **Colors:** every color is `#rrggbb` (6 hex digits), including `ui.palette`
  roles, `legend` tile `fg`/`bg`, and NPC/item/skill/enemy/class/achievement
  `color`. Only the 23 documented palette roles are accepted (see
  [customization.md](customization.md)).
* **Music:** every name in `music` and every map/script reference must exist in
  the manifest `music` table, and the WAV must be present and valid.

### 1.4 Missing / wrong-typed / out-of-range fields

The messages are explicit:

```text
- game.json: missing required field "id"
- game.json: field "title" must be a string
- game.json: field "theme" must be "dark" or "light"
- game.json: field "start" must be an object
- player: field "hp" must be between 1 and 9999
- enemies[0]: field "hp" must be between 1 and 999999
- items[0]: heal/mana items need a positive "amount"
- skills[0]: field "kind" must be active or passive
- skills[0]: field "shape" must be single, radius, line or cross
- encounters[0]: field "terrain" must be at most 30x14 cells
- permissions: field "files" must be "none", "read" or "write"
- ui: field "borders" must be single, double or none
- ui: field "map_frame" must be none, single or double
- ui: field "cursor_glyph" must be exactly one terminal cell wide
- ui: field "title_art" supports at most 12 lines
- maps/room.json: legend keys must be exactly one code point
- maps/room.json: field "glyph" must be exactly one terminal cell wide
```

Fix the value or the field type. The ranges and defaults are listed in
[scenario-format.md](scenario-format.md#3-gamejson-manifest).

### 1.5 Map shape errors

| Message | Fix |
| --- | --- |
| `tiles[3] has 24 columns, expected 25` | pad/shorten that row to the same **code-point** count (watch wide glyphs and trailing spaces) |
| `tiles[5][5] uses undefined tile glyph "Z"` | add a `"Z"` legend entry, or change the character |
| `field "id" must match the file name (expected "village")` | either rename the file or change the `id` |
| `tiles must have between 1 and 256 rows` / `tiles[N] must have between 1 and 256 columns` | split the map or fix the row |
| `field "legend" must define at least one tile` | add a legend entry |
| `unknown music "forest"` | define it in `game.json.music` or change the map's `music` |
| `on_enter script "scripts/x.gfs" does not exist` | create the file or fix the path (`scripts/…gfs`) |

### 1.6 Placement / reference errors

```text
- maps/village.json: npc tile must be walkable
- maps/village.json: exit tile must be walkable
- maps/village.json: trigger tile must be walkable
- maps/village.json: another exit/trigger already occupies this tile
- maps/village.json: another npc already occupies this tile
- maps/village.json: npc "elder" script references missing script "scripts/elder.gfs"
- maps/village.json: exit at (8, 0) targets unknown map "ruins"
- maps/village.json: exit at (8, 0) has destination (10, 13) outside map "ruins"
- maps/village.json: exit at (8, 0) lands on a solid tile
- game.json: start map "village" is not defined
- game.json: start position is outside the start map
- game.json: start position must be walkable
- game.json: start position is occupied by an npc
- game.json: player starting item "potion" is not defined
- game.json: enemy "boar" drops unknown item "potion"
```

Frequent causes:

* **NPC glyph painted into `tiles`.** The map grid defines terrain only; the NPC
  is drawn on top. Leave a walkable floor tile at the NPC position and declare
  the glyph in the NPC object.
* **Exit on a border wall.** A walkable exit must be on a non-solid tile.
* **Reusing a tile** for two triggers, an exit, or an NPC. Only one occupant per
  tile is allowed.
* **Typo in a path.** Script paths are package paths: `scripts/elder.gfs`, not
  `elder.gfs`, not `scripts\elder.gfs`, and not with a trailing space.
* **id vs file name.** `maps/village.json` must contain `"id": "village"`, and
  the manifest `start.map` must match the id.

### 1.7 Music / WAV errors

```text
- game.json: music "title": cannot read "music/title.wav": zip: entry not found: 'music/title.wav'
- game.json: music "title": "music/title.wav": not a RIFF WAVE file
- game.json: music "title": "music/title.wav": only PCM WAV files are supported
- game.json: music "title": "music/title.wav": WAV must be mono or stereo
- game.json: music "title": "music/title.wav": WAV must use 8-bit or 16-bit samples
- game.json: music "title": "music/title.wav": WAV has no data chunk
- game.json: music "title": file is larger than 16777216 bytes
```

Fix the path, re-encode the file as PCM WAV (16-bit mono 22050 Hz is what the
demos use), or remove the entry. There is no music generator in 1.1 — use any
audio tool that writes a PCM WAV, and keep loops short (the demos use ~6 s
loops, about 260 KiB each). See
[scenario-format.md](scenario-format.md#7-music-and-wav-requirements).

### 1.8 ZIP errors

```text
CHECK FAILED
notzip.zip: cannot open ZIP archive: zip: archive is too small (11 bytes) to contain an end of central directory record
CHECK FAILED
package not found: some-directory
- zip: ZIP64 archives are not supported
- zip: unsupported compression method 12 (only STORE=0 and DEFLATE=8 are supported)
- zip: encrypted entries are not supported
- zip: path traversal in entry name '...'
- zip: duplicate entry name '...'
- zip: entry '...' exceeds the per-file size limit of 268435456 bytes
- zip: total uncompressed size exceeds the limit of 536870912 bytes
- zip: archive has too many entries (5000; limit is 4096)
- zip: CRC-32 mismatch for 'game.json'
- ZIP archive is missing game.json
- package contains no maps/ files
```

Repack the source tree with the engine (`glyphforge --pack <source-dir>`),
which produces a compatible deterministic archive. A ZIP that is actually a
directory path gives `package not found`.

### 1.9 Package size limits

| Limit | Value | Message |
| --- | --- | --- |
| Package file | 512 MiB | `package is too large (... bytes, limit 536870912)` |
| Per ZIP entry | 256 MiB | `entry '...' exceeds the per-file size limit` |
| Total uncompressed | 512 MiB | `total uncompressed size exceeds the limit` |
| Music entry | 16 MiB | `music "x": file is larger than 16777216 bytes` |
| Total script source | 8 MiB | `package scripts exceed the 8 MiB limit` |
| Maps | 256 | `package contains more than 256 maps` |
| Encounter terrain | 30×14 | `field "terrain" must be at most 30x14 cells` |

---

## 2. Script (GFS) compile errors

Script errors are printed one per line as `scripts/<name>.gfs:<line>: <message>`
under `SCRIPT CHECK FAILED`. Every script in the package is compiled, so a
broken file fails the check even if no map can reach it.

| Message | Meaning / fix |
| --- | --- |
| `unknown command "shout"` | command is not part of GFS; check [script-reference.md](script-reference.md#3-commands) |
| `unclosed block (missing end/endchoice)` | add `end` or `endchoice` for the open `if`/`choice` |
| `elif without if` / `else without if` / `end without matching if` | misplaced block keyword |
| `duplicate else` / `elif after else` | an `if` chain has two `else`s or an `elif` after `else` |
| `option outside of a choice block` / `endchoice without choice` | block nesting mistake |
| `a choice needs at least one option` | add `option` lines |
| `a choice can have at most 4 options` | choices support 1–4 options |
| `only option and endchoice lines are allowed inside a choice block` | move `say`/`if`/labels out of the choice body |
| `labels are not allowed inside a choice block` | move the label to top level |
| `jump target "x" does not exist` | create the label or fix the spelling (forward jumps are OK) |
| `choice target "x" does not exist` | an `option -> x` label is missing |
| `invalid expression: ...` | fix the condition/argument syntax |
| `unknown variable "goldd"` | variable typo; only documented names, `player.*`, `flag.<slug>`, `var.<slug>` are accepted |
| `expected an expression` | `if`, `heal`, `wait`, `set` etc. are missing their expression |
| `invalid set target "max_hp"` | only writable targets are allowed; see [script-reference.md](script-reference.md#53-set-targets-and-clamping) |
| `invalid set target "battleresult"` | typo; read-only values cannot be assigned |
| `unknown item "potionn"` | define the item in `game.json.items` |
| `unknown enemy or encounter "nope"` | `battle` takes an enemy id **or** an encounter id; fix the spelling or define it |
| `unknown class "rouge"` | `set_class` needs a class defined in `game.json.classes` |
| `unknown skill "nope"` | `learn_skill` needs a skill defined in `game.json.skills` |
| `unknown achievement "nope"` | `achievement` needs an achievement defined in `game.json.achievements` |
| `unknown actor "ghost"` | `join`/`leave` need an actor defined in `game.json.actors` |
| `item "potion" is not equipment` | `equip` only accepts `weapon`/`armor`/`accessory` items |
| `unequip slot must be weapon, armor or accessory` | fix the slot name |
| `unknown music track "forrest"` | define the track in `game.json.music` |
| `warp: unknown map "ruinz"` | map id typo |
| `warp: (10, 99) is outside map "ruins"` | coordinates outside the grid |
| `warp: (10, 0) is a solid tile` | the destination must be walkable |
| `script uses exec but game.json does not request permissions.exec` | add `"permissions": { "exec": true }` |
| `script uses read_file but game.json does not request permissions.files` | add `"files": "read"` (or `"write"`) |
| `script uses write_file but game.json does not request permissions.files = "write"` | set `"files": "write"` |
| `unknown escape \x` | only `\" \\ \n \t` (and `\r` in the engine) are valid |
| `unterminated string literal` / `expected a quoted string` | missing closing `"` |
| `unexpected text after ...` | extra arguments; e.g. `say` takes at most two strings |
| `script path must look like scripts/name.gfs` | `call`/`on_enter`/NPC/trigger paths must start `scripts/` and end `.gfs` |
| `script "scripts/x.gfs" does not exist in the package` | file missing from the ZIP/`scripts/` |

Real examples:

```text
scripts/bad.gfs:1: unknown command "shout"
scripts/bad.gfs:1: unknown variable "notsp"
scripts/bad.gfs:1: unknown class "rouge"
scripts/bad.gfs:1: unknown achievement "nope"
scripts/bad.gfs:1: unknown actor "ghost"
scripts/bad.gfs:1: unknown skill "nope"
scripts/bad.gfs:1: item "potion" is not equipment
scripts/bad.gfs:1: script uses exec but game.json does not request permissions.exec
scripts/bad.gfs:1: unknown enemy or encounter "nope"
```

### 2.1 Runtime ("Script error: ...") toasts

A script that compiles can still fail while running if the world is inconsistent
(this should not happen with valid content), or if a scripted action is rejected
at runtime. The engine aborts the script and shows a toast, e.g.:

* `Script error: missing label "x"` — label lookup failed at runtime;
* `Script error: script "scripts/x.gfs" is not compiled` — package changed while
  running (should not happen in normal play);
* `Script error: script executed too many instructions` — a jump loop that never
  yields (GFS has no `while`; add `say`/`wait`/`choice` to a loop so play can
  advance);
* `Script error: unknown map "x"` / `unknown enemy "x"` — runtime state lost.

Rejected-but-non-fatal runtime actions are shown as toasts and the script keeps
going:

* `learn_skill` failures (toast text from `profile.cpp`): `skill 'x' is already
  learned`, `skill 'x' requires 'y' to be learned first`, `skill 'x' requires
  level N (player is level M)`, `skill 'x' costs N skill point(s) but only M
  available`;
* `equip`/`unequip` failures: item not in the pack, wrong slot, empty slot;
* `achievement` failures: unknown id, or a parent that is not unlocked yet;
* `join`/`leave`: unknown actor; joining twice is a no-op.

If you see a script error, reproduce with `--replay` and inspect the last steps.
The state returns to exploration and the game continues.

---

## 3. Runtime problems

### 3.1 "GlyphForge needs an interactive terminal"

You ran the engine with stdin/stdout redirected (pipe, CI job, a wrapper that
does not provide a console). Interactive play requires a real console. Use
`--check` to validate, `--replay`/`--frames` for scripted runs, and a real
terminal window to play. On Windows, Windows 10+ consoles support the required
ANSI/VT output; Windows Terminal, `conhost` and PowerShell in a normal window
all work.

### 3.2 Terminal too small, clipped or garbled

Play at 64×20 or larger (100×30 recommended); Studio needs 80×24. Below 64×20
the engine shows a "terminal too small" notice. If characters are garbled, use a
UTF-8 capable terminal font with box-drawing and block glyphs (the demos use
`█`, `·`, `≈`, arrows and box drawing). Enlarging the window is usually enough.
`--frames` always renders a fixed 100×30 canvas.

### 3.3 No sound / music missing

Audio is best-effort and never fatal:

* Windows uses `winmm` (`PlaySoundW`). If there is no audio device, music is
  silent; gameplay continues.
* POSIX needs `ffplay`, `mpv`, `aplay` or `paplay` on `PATH`. Without one the
  engine plays no music and continues.
* Check that the package defines a track and that the map/script requests it.
  `--replay` snapshots include the current `music` name; Scenario Info lists the
  package.
* Validation catches bad WAV headers before play; there is no volume control in
  the engine.

### 3.4 `exec` blocked or output empty

* The scenario declared `exec` and you (or the engine) denied it. The Command
  Output panel says `blocked by scenario permissions`; `exec.exit` is `-1`.
  Restart and allow the permission, or run with `--trust`.
* A `--replay` run **never** asks for consent: pass `--trust` if the scenario
  needs dangerous actions, otherwise they are denied.
* `exec` captures stdout+stderr; a command that writes nowhere shows
  `(no output)`.
* Commands longer than 30 seconds are killed; `exec.exit` is `-1`.
* Output beyond 64 KiB is dropped.
* Shell syntax is platform-specific (`cmd.exe /C` vs `/bin/sh -c`); branch on
  `os`. Quote interpolation is text substitution — never interpolate untrusted
  text into a command (see [security.md](security.md#3-exec-in-detail)).

### 3.5 Colors do not show / look wrong

* A scenario with **no `ui.palette`** intentionally renders the monochrome
  dark/light theme; that is not a bug. Add palette roles to color it.
* When a palette exists, roles you did not define still fall back to the
  monochrome theme, so a partially colored UI is normal.
* Truecolor needs a terminal that supports 24-bit SGR (`38;2;r;g;b`). Most
  modern terminals do; some minimal consoles/CI logs do not.
* `T` toggles the monochrome base theme, which affects the roles the palette
  does not override (and scenarios without a palette).
* Colors are validated as `#rrggbb`; a typo fails `--check` instead of silently
  falling back.

### 3.6 Mouse does not work

* Mouse events need interactive input. In a redirected/piped session there are
  no mouse events at all; use the keyboard or `--replay`.
* Menus, dialogue and choices are keyboard-only by design; mouse works on the
  map, the battle grid and in Studio.
* On Windows consoles, **QuickEdit/selection mode** can swallow clicks (the
  click starts a text selection instead of reaching the game). Click once to
  leave selection mode, or disable QuickEdit in the console properties. Windows
  Terminal does not have this problem.
* Some terminals forward only keyboard input by default; enable mouse reporting
  in the terminal profile if clicks do nothing.
* Clicking a non-walkable tile logs "No path to that place." — hover must be
  over a walkable, reachable tile to auto-walk.

### 3.7 Saves, loading, profile and achievements

* Saves are under `saves/<game-id>/slotN.json` relative to the directory you
  launched the engine from (or `--saves DIR`). If a save "disappears", check the
  working directory and `--saves`.
* Profile statistics and achievements live in `saves/profiles/<game-id>.json`;
  they survive New Game and save/load but are per saves root. Clearing saves also
  clears achievements.
* `Load failed: save belongs to a different scenario` — the save's `game_id`
  does not match the package id.
* `Load failed: save was created for a different scenario version` — the
  package's `version` changed. Keep the version stable or start a new game.
* `Load failed: save references an unknown map` / `unknown item` / `unknown
  class` / `unknown skill` / `unknown actor` — the package changed
  incompatibly; the save stores ids.
* `Load failed: save position is not walkable` — the map changed under the save.
* `Load failed: save has invalid equipment item` — an equipment slot holds an
  item that is not valid for it (edited save/package).
* `You cannot save right now.` — saving is only possible during exploration; you
  cannot save from dialogue/battle/command output.
* Flags/vars: only `flag.*` is saved. If progress vanishes after load, you stored
  state in `var.*`. See [cookbook.md](cookbook.md#21-save-friendly-design).

### 3.8 A trigger or NPC does not respond

* **NPC:** stand adjacent and face it, then Enter. Solid NPCs block movement (so
  walking into them only turns you toward them); a non-solid NPC can be talked
  to from its tile.
* **Interact trigger:** you must stand *on* the trigger tile and press Enter. If
  an NPC is adjacent/on the tile, the NPC interaction wins.
* **Enter trigger:** fires only when you step onto the tile. `"once": true`
  triggers that already fired are stored in the save; New Game resets them.
* **`on_enter`:** does not run after a script `warp` or after loading a save;
  only on new game and when walking through an exit. If your intro does not
  appear after a warp, that is intended.
* **Exit:** only fires when stepped on; a wall-bordered exit tile is invalid.
* A script that is still running blocks exploration — finish the dialogue/choice,
  close the command output, or resolve the battle.

### 3.9 Player stuck at 0 HP after a battle

That is defeat behaviour, not a crash. The scenario script must handle
`battle.result == "defeat"` (typically `warp` + `heal 999`). If you are the
author, add that branch; see
[cookbook.md](cookbook.md#4-tactical-encounter-with-defeat-and-flee-handling).
Fleeing and disengagement also end the battle with `result = "flee"`, so handle
that too.

### 3.10 Battle problems

* **A player unit cannot reach a tile:** movement uses an 8-direction BFS limited
  by the unit's `move` budget; solid terrain (`#`) and occupied cells block the
  path. "Cannot reach that cell." means exactly that.
* **Skills greyed out / not usable:** no MP ("Not enough MP."), on cooldown
  ("<skill> is not ready yet."), or passive (not listed in the action menu).
* **No target in range:** "No target in range." — move first or use a longer
  range skill.
* **Flee always fails:** the encounter may set `"can_flee": false`; otherwise the
  50% roll can fail repeatedly. Disengagement (moving the whole party beyond
  `escape_distance`) is automatic.
* **Battle never ends:** check the AI rules. A rule with `"action": "wait"` and
  no fallback can let enemies idle forever; add an attack rule at the end. A
  `when` expression that is invalid causes the rule to be skipped.
* **Enemy never uses its skill:** `skills` must list the skill id and an AI rule
  with `"action": "skill"` and the same `skill` id; MP/cooldown still apply.
* **Party member missing:** `join <actor>` in a script (and `party`/`actors` in
  the manifest); party members appear in many-vs-many battles and in Status.

### 3.11 Music does not change

* The track name must exist in `game.json.music`; unknown names fail validation.
* Repeating the current track is deliberately a no-op.
* Map music plays on arrival; script `music` overrides it.
* The `battle` track/encounter music plays during battles and the previous track
  is restored afterwards.
* No backend → silence, but no error.

### 3.12 Theme or language resets

* Theme precedence is `--theme` → stored preference (`saves/config.json`) →
  scenario `theme` → `dark`. Toggling in game writes the preference immediately;
  a stored preference wins for all scenarios afterwards. Delete
  `saves/config.json` (or use another `--saves`) to see the scenario default
  again.
* Language: the engine looks for `lang/*.json` next to the executable, in its
  parent directory and in the working directory. If no files are found, the UI
  uses English (or raw keys in a dev build). `--lang xx` with an unknown code
  falls back to English. Pick `L` in the picker or Language in the pause menu to
  cycle.
* Language changes are stored when the engine exits; if you kill it forcefully
  the last choice may not be persisted.

### 3.13 Class, skill and equipment problems

* **No class-select screen:** it only appears with two or more classes. With one
  class that class is used; with none the builtin Wanderer defaults apply.
* **"Learn skill" fails:** the skill tree rejects already-known skills, missing
  prerequisites, insufficient player level and insufficient skill points. The
  toast names the reason; hover the skill in the tree to see its requirements.
* **Derived stats look higher than the manifest:** class bonuses, per-level
  growth, equipment and learned passive skills are added on top of the base
  `player` stats. Status/inventory show the derived values.
* **"Equipped" item not shown in the slot:** equipping replaces a slot; the
  previous item returns to the pack. `equip` from a script requires the item to
  be in the pack (give it first).
* **Skill granted by equipment:** it appears as "Granted by equipment" in the
  skill tree and is usable in battle, but its passive bonuses do not stack (only
  the item's own stat bonuses count).

### 3.14 Packer issues (`--pack`)

* `PACK FAILED / not a directory: X` — the path must be a directory, not the
  `.zip`.
* The source directory must contain `game.json` at its root; nesting it inside a
  subdirectory produces `ZIP archive is missing game.json` after packing is
  attempted.
* Validation equals `--check`, including compiling every script; the archive is
  not written on any error.
* Output defaults to `<parent>/<dir-name>.zip`; `--out FILE` overrides it,
  replacing the file if it exists.
* `--pack` never runs scenario content and never touches the network.
* The `.zip` does not update automatically when you edit the source tree — pack
  again after edits.

### 3.15 Installer / setup problems

* `build.ps1 -Package` requires MinGW `windres` (it fails with "packaging
  requires windres (MinGW binutils)"). Build the engine without `-Package` if
  you only need the executable.
* The produced installer is
  `build\GlyphForge-1.1.0-Setup.exe`; the distribution folder is `build\dist\`.
* Setup installs **per user** to `%LOCALAPPDATA%\Programs\GlyphForge` and does
  not need administrator rights.
* `This executable is not a valid GlyphForge installer.` — the file does not
  have the appended payload/footer (e.g. the setup stub was copied instead of
  the built installer, or the file was truncated).
* `The installer payload is corrupt.` — the appended ZIP cannot be opened;
  rebuild the installer.
* The setup summary can warn that shortcuts or the uninstall registry entry
  failed ("some finishing steps failed"): the install directory is still
  populated; check permissions and run again, or launch
  `%LOCALAPPDATA%\Programs\GlyphForge\glyphforge.exe` directly.
* Windows SmartScreen/antivirus may warn about an unsigned self-extracting
  executable; that is expected for locally built software.
* Uninstall from **Windows Settings → Apps → GlyphForge** (the uninstaller
  removes shortcuts, the registry key and the install directory) or run
  `GlyphForgeUninstall.exe` in the install directory.

### 3.16 Studio problems

* **A project is not listed:** Studio scans `<working directory>/games/` for
  sub-directories that contain `game.json`. Move/create the project there, or
  launch Studio from the directory that contains `games/`. Press `R` to rescan.
* **"Cannot open <dir>: game.json: ..."** — the manifest is not valid JSON.
  Fix it in a text editor (Studio shows the JSON error) and reopen; Studio
  refuses to edit an unreadable project.
* **"terminal too small":** Studio needs at least 80×24; enlarge the terminal.
  In that state only F10/Q/Esc work.
* **F3 validation errors:** Studio shows a scrollable problem list. Fix the
  fields/files it names; F3 validates by packing in memory, loading the package
  and compiling every script, so it is the same check as `--check`.
* **F4 pack fails:** the project must validate first; the output is
  `games/<id>.zip`, overwriting an existing archive.
* **F5 playtest:** Studio validates, writes the playtest package, the host runs
  it (consent screen may appear for dangerous permissions) and then returns to
  Studio with unsaved state intact.
* **Unsaved changes:** the header shows `*`, the status line `[unsaved]`. Closing
  the project or quitting asks Save/Discard/Cancel. F2 saves everything. There is
  no undo/redo, so save often.
* Studio edits the **source directory**, not the `.zip`: packed packages must be
  re-packed (F4) after edits.
* Studio needs interactive input; over a pipe it cannot run. Use `--pack` /
  `--check` instead.

### 3.17 Version compatibility

* 1.0 scenario packages (`"format": 1` without the new optional fields) still
  load and play; 1.1 packages may not load on a 1.0 engine.
* A save records the scenario `version`; changing the version invalidates old
  saves for that scenario. To keep saves across content updates, keep the
  version stable until you want a save break.
* `--version` and `--check` print `1.1.0`; if you see 1.0.0 you are running an
  old executable — rebuild.

---

## Debugging with replay and frames

`--replay FILE` runs a real session headlessly, one action per line, and prints
a JSON snapshot at the end. It requires a package and an actions file. Comments
(`#`) and blank lines are ignored.

```text
# actions: one per line; text after a space is ignored
confirm
up
up
right
confirm
```

```powershell
.\build\glyphforge.exe mygame.zip --replay actions.txt --seed 7
```

Valid action names:

| Action | Aliases |
| --- | --- |
| `up` | |
| `down` | |
| `left` | |
| `right` | |
| `confirm` | `enter`, `space` |
| `cancel` | `esc` |
| `menu` | `pause` |
| `pageup` | |
| `pagedown` | |
| `theme` | |
| `inventory` | |
| `skills` | |
| `achievements` | |

An unknown action aborts with exit code 2:

```text
error: unknown action "jump" (line 5)
```

(The number is the count of actions executed so far, not the physical file line:
comments and blank lines are not counted.)

Exit codes for replay: `0` success, `1` package/script load failure, `2` usage
error (missing package/action file, cannot open the actions file, unknown
action).

### What the snapshot tells you

The final line is compact JSON. Some fields are context-dependent (for example
`dialogue` appears only in the `dialogue` state):

| Field | Meaning |
| --- | --- |
| `state` | `title`, `class_select`, `explore`, `dialogue`, `choice`, `battle`, `command_output`, `inventory`, `skills`, `achievements`, `stats`, `status`, `save_menu`, `load_menu`, `info`, `ending`, ... |
| `map`, `x`, `y`, `facing` | position |
| `playtime_ms` | accumulated playtime |
| `script_active` | whether a script is still running |
| `exec_exit` | last `exec` exit code (`-1` = blocked/never run) |
| `fs_ok` | last file read/write success |
| `battle_active` | whether a battle is in progress |
| `last_battle_rounds`, `last_battle_result` | last battle summary (`win`/`flee`/`defeat`) |
| `battle_round`, `battle_damage_dealt`, `battle_damage_taken` | live battle counters while `battle_active` |
| `dialogue`, `dialogue_speaker` | current dialogue (dialogue state only) |
| `choice_options`, `choice_selected` | current choice (choice state only) |
| `command`, `command_output`, `command_exit`, `command_blocked` | command panel contents (command-output state only) |
| `ending` | ending message (ending state only) |
| `player` | name, level, hp/max_hp, mp/max_mp, atk, def, speed, gold, xp |
| `inventory`, `flags`, `toasts` | game state |
| `progression` | `class`, `skill_points`, `learned_skills`, `equipment` |
| `party` | actor ids in the party |
| `profile` | playthroughs, total playtime, steps, battles won/lost/fled, items used, deaths, achievements |
| `music` | current music name |

This is the quickest way to assert that a quest flow sets the right flags, that
a battle ended as `win`, or that a denied `exec` produced `exec_exit: -1` and
`command_blocked: true`.

### Frames

Add `--frames` to print the full 100×30 text screen after the initial state and
after every action:

```text
--- initial ---
...
--- step 1 confirm ---
...
--- step 2 up ---
...
```

Frames are rendered exactly as the interactive canvas would be (plain text,
trailing spaces trimmed per row). The engine also forces instant text in replay,
so typewriter effects and `wait` do not slow the run. Capture real screens for
documentation or compare layouts.

### Reproducibility

* `--seed N` makes battle randomness, drops, AI random targets and `random()`
  deterministic (`N=0` means a random seed).
* Running the same package + replay + seed twice produces identical final JSON.
* `--frames` does not change game logic.
* Dangerous permissions are denied unless `--trust` is passed.
* `--saves DIR` isolates saves and the profile; without it, replays update the
  real profile (playtime/achievements). Use a scratch directory for tests.

### A QA loop for a scenario

```powershell
# 1. structure, references and script compilation
.\build\glyphforge.exe --pack mygame
.\build\glyphforge.exe --check mygame.zip

# 2. script execution and final state
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7

# 3. same, with visual frames
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7 --frames

# 4. denied-dangerous variant, to prove the fallbacks work
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_oracle.txt --seed 7
```

If a replay stops in the wrong state, check the last frame: the state name tells
you whether you are stuck in `dialogue`, `choice`, `battle` or `command_output`,
and the snapshot's `choice_options`, battle counters and `script_active`
usually explain why. Add the missing `confirm` actions; remember that a choice
does not advance until Confirm, and every tactical battle turn needs
`confirm` (skip/move) + `confirm` (action) + `confirm` (target).

### Inspecting a package by hand

`--check` prints the parsed summary (maps, scripts, items, enemies, skills,
classes, actors, achievements, encounters), which is often enough to spot a
stale pack. For a file listing on Windows PowerShell:

```powershell
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead((Resolve-Path mygame.zip))
$zip.Entries | ForEach-Object { "$($_.FullName)  $($_.Length)" }
$zip.Dispose()
```

Useful when you suspect the ZIP layout, a missing `scripts/` entry, or a stale
pack (the ZIP is not rebuilt automatically from its source tree — re-run
`glyphforge --pack`).

---

## 4. Diagnostic checklist

When something is wrong, gather:

1. `glyphforge --version`
2. the exact command you ran (including `--check`/`--replay`/`--pack`/`--trust`/
   `--saves`)
3. the full `--check` (or `PACK FAILED`) output
4. the failing frame (`--frames`) or the frame before the problem
5. the final replay JSON snapshot
6. the package listing (`--check` summary and/or the ZIP listing above)
7. for dangerous features: the permission block from `game.json` and whether you
   used `--trust`, `--deny-dangerous`, or answered the consent screen

With those items, almost every failure is either a validation message that names
the file and line, or a state transition visible in a frame.
