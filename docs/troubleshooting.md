# Troubleshooting and debugging

GlyphForge validates scenarios thoroughly and fails with readable messages. The
first rule of troubleshooting: **run `--check` and read the error list**.

```powershell
.\build\glyphforge.exe --check mygame.zip
```

There are two stages and two headings:

* `CHECK FAILED` — the package itself is invalid: ZIP, JSON, schema, references,
  maps, WAV, start position.
* `SCRIPT CHECK FAILED` — the package loaded, but one or more `.gfs` files failed
  to compile. The package summary is printed first, followed by lines like
  `scripts/elder.gfs:12: unclosed block (missing end/endchoice)`.

Exit codes: `0` success, `1` validation failure, `2` usage error (e.g. `--check`
without a path, `--replay` without an actions file, unknown action in a replay
file).

---

## 1. Package and JSON errors

### 1.1 Strict JSON

The parser is RFC 8259 strict. It rejects:

```text
game.json: line 1, column 32: expected a string object key, found '}'
```

Common causes: trailing comma, comment (`//` or `/* */`), single quotes,
unquoted keys, `NaN`/`Infinity`, duplicate object keys (`duplicate object key
"x"`), invalid UTF-8. A UTF-8 BOM is accepted; a missing comma is reported with
line/column. Fix the JSON, not the engine.

### 1.2 Unknown fields

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - game.json: unknown field "formt"
```

Unknown fields are **errors** at every level — manifest, `start`, `player`,
items, enemies, drops, permissions, maps, legend entries, exits, NPCs, triggers.
Delete the field or use the correct spelling. There is no `_comment` escape
hatch; put notes in `description`/`credits` or in `.gfs` comments.

### 1.3 Missing / wrong-typed / out-of-range fields

The messages are explicit:

```text
- game.json: missing required field "id"
- game.json: field "title" must be a string
- game.json: field "theme" must be "dark" or "light"
- player: field "hp" must be between 1 and 9999
- enemies[0]: field "hp" must be between 1 and 999999
- items[0]: heal/mana items need a positive "amount"
- permissions: field "files" must be "none", "read" or "write"
- maps/room.json: legend keys must be exactly one code point
- maps/room.json: field "glyph" must be exactly one terminal cell wide
```

Fix the value or the field type. The ranges and defaults are listed in
[scenario-format.md](scenario-format.md#4-gamejson-manifest).

### 1.4 Map shape errors

| Message | Fix |
| --- | --- |
| `tiles[3] has 24 columns, expected 25` | pad/shorten that row to the same **code-point** count (watch wide glyphs and trailing spaces) |
| `tiles[5][5] uses undefined tile glyph "Z"` | add a `"Z"` legend entry, or change the character |
| `field "id" must match the file name (expected "village")` | either rename the file or change the `id` |
| `tiles must have between 1 and 256 rows` / `tiles[N] must have between 1 and 256 columns` | split the map or fix the row |
| `field "legend" must define at least one tile` | add a legend entry |
| `unknown music "forest"` | define it in `game.json.music` or change the map's `music` |
| `on_enter script "scripts/x.gfs" does not exist` | create the file or fix the path (`scripts/…gfs`) |

### 1.5 Placement / reference errors

```text
- maps/village.json: npc tile must be walkable
- maps/village.json: exit tile must be walkable
- maps/village.json: trigger tile must be walkable
- maps/village.json: another exit/trigger already occupies this tile
- maps/village.json: another npc already occupies this tile
- maps/village.json: an npc already occupies this tile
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
  the glyph in the NPC object. The packer reports this doubly:
  `tiles[2] uses 'G' which has no legend entry` and
  `npcs[0]: occupied tile (3,2) is not walkable`.
* **Exit on a border wall.** A walkable exit must be on a non-solid tile, e.g. a
  gap in the wall (`=`) rather than `#`.
* **Reusing a tile** for two triggers, an exit, or an NPC. Only one occupant per
  tile is allowed.
* **Typo in a path.** Script paths are package paths: `scripts/elder.gfs`, not
  `elder.gfs` and not `scripts/elder.gfs ` with a trailing space.

The packer also reports **warnings** that do not block packing: unused legend
entries, unreachable NPCs/triggers/exits, an exit target that holds an NPC, and
a WAV whose length is outside the typical loop range. Treat them as hints.

### 1.6 Music / WAV errors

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
demos use), or remove the entry. Regenerate the bundled loops with
`python tools/gen_music.py`. See
[scenario-format.md](scenario-format.md#8-music-and-wav-requirements).

### 1.7 ZIP errors

```text
- CHECK FAILED / notzip.zip: cannot open ZIP archive: zip: archive is too small (11 bytes) to contain an end of central directory record
- CHECK FAILED / truncated.zip: cannot open ZIP archive: zip: end of central directory record not found (not a ZIP archive or truncated)
- CHECK FAILED / package not found: some-directory
- zip: ZIP64 archives are not supported
- zip: unsupported compression method 12 (only STORE=0 and DEFLATE=8 are supported)
- zip: encrypted entries are not supported
- zip: path traversal in entry name '...'
- zip: duplicate entry name '...'
- zip: entry '...' exceeds the per-file size limit of 268435456 bytes
- zip: total uncompressed size exceeds the limit of 536870912 bytes
- zip: archive has too many entries (5000; limit is 4096)
- zip: CRC-32 mismatch for 'game.json'
- CHECK FAILED / ...: ZIP archive is missing game.json
- CHECK FAILED / ...: package contains no maps/ files
```

Repack with `python tools/pack_game.py <source-dir>` (it produces a compatible
deterministic archive), or re-export the ZIP without ZIP64/encryption and with
`game.json` at the archive root (not inside a subfolder). A ZIP file that is
actually a directory path gives `package not found`.

### 1.8 Package size limits

| Limit | Value | Message |
| --- | --- | --- |
| Package file | 512 MiB | `package is too large (... bytes, limit 536870912)` |
| Per ZIP entry | 256 MiB | `entry '...' exceeds the per-file size limit` |
| Total uncompressed | 512 MiB | `total uncompressed size exceeds the limit` |
| Music entry | 16 MiB | `music "x": file is larger than 16777216 bytes` |
| Total script source | 8 MiB | `package scripts exceed the 8 MiB limit` |
| Maps | 256 | `package contains more than 256 maps` |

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
| `unknown variable "goldd"` | variable/flag typo: only the names listed in [variables](script-reference.md#5-variables), `player.*`, `flag.<slug>` and `var.<slug>` are accepted |
| `expected an expression` | `if`, `heal`, `wait`, `set` etc. are missing their expression |
| `invalid set target "max_hp"` | only writable targets are allowed; see [set targets](script-reference.md#53-set-targets-and-clamping) |
| `invalid set target "battleresult"` | typo; read-only values cannot be assigned |
| `unknown item "potionn"` | define the item in `game.json.items` |
| `unknown enemy "slimee"` | define the enemy in `game.json.enemies` |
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

Some examples from real broken packages:

```text
scripts/elder.gfs:1: unclosed block (missing end/endchoice)
scripts/elder.gfs:1: jump target "nowhere" does not exist
scripts/oracle.gfs:15: script uses exec but game.json does not request permissions.exec
```

### 2.1 Runtime ("Script error: ...") toasts

A script that compiles can still fail while running if the world is inconsistent
(this should not happen with valid content). The engine aborts the script and
shows a toast, e.g.:

* `Script error: missing label "x"` — label lookup failed at runtime;
* `Script error: script "scripts/x.gfs" is not compiled` — package changed while
  running (should not happen in normal play);
* `Script error: script executed too many instructions` — a jump loop that never
  yields (GFS has no `while`; add `say`/`wait`/`choice` to a loop so play can
  advance);
* `Script error: unknown map "x"` / `unknown enemy "x"` — runtime state lost.

If you see one, reproduce with `--replay` and inspect the last steps. The state
returns to exploration and the game continues.

---

## 3. Runtime problems

### 3.1 "GlyphForge needs an interactive terminal"

You ran the engine with stdin/stdout redirected (e.g. inside a pipe, CI job, or
a terminal wrapper that does not provide a console). Interactive play requires a
real console. Use:

* `--check` to validate;
* `--replay` (+ `--frames`) for scripted runs;
* a real terminal window for play.

On Windows, Windows 10+ consoles support the required ANSI/VT output. Windows
Terminal, `conhost` and PowerShell in a normal window all work. If the console
does not support VT, the engine reports it at startup.

### 3.2 Terminal too small, clipped or garbled

Target at least 64×20; 100×30 or larger is recommended. The engine adapts to
resizes, but very small terminals clip menus and map views. If characters are
garbled, use a UTF-8 capable terminal font with box-drawing and block glyphs
(the demos use `█`, `·`, `≈`, arrows and box drawing). Enlarging the window is
usually enough.

### 3.3 No sound / music missing

Audio is best-effort and never fatal:

* Windows uses `winmm` (`PlaySoundW`). If there is no audio device, music is
  silent; gameplay continues.
* POSIX needs `ffplay`, `mpv`, `aplay` or `paplay` on `PATH`. Without one the
  engine plays no music and continues.
* Check that the package actually defines a track and that the map/script
  requests it. The Scenario Info page shows the package and permission summary;
  `--replay` snapshots include the current `music` name.
* No WAV player can loop without a valid 8/16-bit PCM WAV; validation catches
  bad headers before play.

### 3.4 `exec` blocked or output empty

* The scenario declared `exec` and you (or the engine) denied it. The Command
  Output panel says `blocked by scenario permissions`; `exec.exit` is `-1`.
  Restart and allow the permission, or run with `--trust`.
* A `--replay` run **never** asks for consent: pass `--trust` if the scenario
  needs dangerous actions, otherwise they are denied.
* `exec` captures stdout+stderr; a command that writes nowhere shows
  `(no output)`.
* Commands longer than 30 seconds are killed; the panel notes the timeout and
  `exec.exit` is `-1`.
* Output beyond 64 KiB is dropped.
* Shell syntax is platform-specific (`cmd.exe /C` vs `/bin/sh -c`); a command
  that works in one may fail in the other. Branch on `os`.

### 3.5 Saves, loading and "wrong version"

* Saves are under `saves/<game-id>/slotN.json` relative to the directory you
  launched the engine from (or `--saves DIR`). If a save "disappears", check the
  working directory and `--saves`.
* `Load failed: save belongs to a different scenario` — the save's `game_id`
  does not match the package id.
* `Load failed: save was created for a different scenario version` — the
  package's `version` changed. Either keep the version stable or delete the old
  save.
* `Load failed: save references an unknown map` / `unknown item` — the package
  changed incompatibly; the save format stores ids.
* `Load failed: save position is not walkable` — the map changed under the save.
* `You cannot save right now.` — saving is only possible during exploration; you
  cannot save from dialogue/battle/command output.
* Flags/vars: only `flag.*` is saved. If progress vanishes after load, you stored
  state in `var.*`. See [cookbook.md](cookbook.md#14-save-friendly-design).

### 3.6 A trigger or NPC does not respond

* **NPC:** stand adjacent and face it, then Enter. Solid NPCs block movement (so
  walking into them only turns you toward them), and non-solid NPCs can be
  talked to while standing on their tile. Check the NPC's tile is walkable.
* **Interact trigger:** you must stand *on* the trigger tile and press Enter.
  If an NPC is adjacent or on the tile, the NPC interaction wins.
* **Enter trigger:** fires only when you step onto the tile. `"once": true`
  triggers that already fired are stored in the save; new game resets them.
  A trigger whose tile is solid never fires (and fails validation).
* **`on_enter`:** does not run after a script `warp` or after loading a save;
  only on new game and on walking through an exit. If your intro does not
  appear after a warp, that is intended.
* **Exit:** only fires when stepped on; a wall-bordered exit tile is invalid.

### 3.7 Player stuck at 0 HP after a battle

That is defeat behaviour, not a crash. The scenario script must handle
`battle.result == "defeat"` (typically `warp` + `heal 999`). If you are the
author, add that branch; see
[cookbook.md](cookbook.md#4-battle-with-defeat-and-flee-handling).

### 3.8 Music does not change

* The track name must exist in `game.json.music`; unknown names fail validation.
* Repeating the current track is deliberately a no-op.
* Map music plays on arrival; script `music` overrides it.
* The `battle` track is automatic during battles and the previous track is
  restored afterwards.
* No backend → silence, but no error.

### 3.9 Theme resets / unexpected theme

Theme precedence is `--theme` → stored preference (`saves/config.json`) →
`game.json`'s `theme` → `dark`. If the theme keeps changing unexpectedly, check
where saves are written (`--saves` changes the root) or pass `--theme`. Toggling
the theme in game writes the config immediately and makes that preference win for
later scenarios.

---

## Debugging with replay and frames

`--replay FILE` runs a real session headlessly, one action per line, and prints
a JSON snapshot at the end. It requires a package and an actions file. Comments
(`#`) and blank lines are ignored.

```text
# actions: one per line
confirm
up
up
right
confirm
```

```powershell
.\build\glyphforge.exe mygame.zip --replay actions.txt --seed 7
```

Valid action names (extra text after a space is ignored):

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

An unknown action aborts with exit code 2:

```text
error: unknown action "jump" (line 5)
```

(The number is the count of actions executed so far, not the physical file line:
comments and blank lines are not counted.)

### 4.1 What the snapshot tells you

The final line is compact JSON. Some fields are context-dependent (for example
`dialogue` appears only in the `dialogue` state, `ending` only in `ending`):

| Field | Meaning |
| --- | --- |
| `state` | `title`, `explore`, `dialogue`, `choice`, `battle`, `command_output`, `ending`, `save_menu`, ... |
| `map`, `x`, `y`, `facing` | position |
| `playtime_ms` | accumulated playtime |
| `script_active` | whether a script is still running |
| `exec_exit` | last `exec` exit code (`-1` = blocked/never run) |
| `fs_ok` | last file read/write success |
| `dialogue`, `dialogue_speaker` | current dialogue text and speaker (dialogue state only) |
| `choice_options`, `choice_selected` | current choice (choice state only) |
| `command`, `command_output`, `command_exit`, `command_blocked` | command panel contents (command-output state only) |
| `ending` | ending message (ending state only) |
| `battle_log`, `battle_enemy`, `battle_enemy_hp` | battle state/result while a battle log exists |
| `last_battle_result` | `"win"`/`"flee"`/`"defeat"` after a battle |
| `player` | stats |
| `inventory`, `flags`, `toasts` | game state |
| `music` | current music name |

This is the quickest way to assert that a quest flow sets the right flags, that
a battle ended as `win`, or that a denied `exec` produced `exec_exit: -1` and
`command_blocked: true`.

### 4.2 Frames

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
trailing spaces trimmed per row). Capture real screens for documentation or
compare layouts. The engine also forces instant text in replay, so typewriter
effects and `wait` do not slow the run.

### 4.3 Reproducibility

* `--seed N` makes battle randomness deterministic (`N=0` means a random seed).
* Running the same package + replay + seed twice produces identical final JSON.
* `--frames` does not change game logic.
* Dangerous permissions are denied unless `--trust` is passed.

### 4.4 A QA loop for a scenario

```powershell
# 1. structure and references
.\build\glyphforge.exe --check mygame.zip

# 2. script execution and final state
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7

# 3. same, with visual frames
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7 --frames

# 4. denied-dangerous variant, to prove the fallbacks work
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_oracle.txt --seed 7
```

If a replay stops early, check the last frame: the state name tells you whether
you are stuck in `dialogue`, `choice`, `battle` or `command_output`, and the
snapshot's `choice_options`, `battle_log` and `script_active` usually explain
why. Add the missing `confirm` actions; remember that a `choice` does not
advance until Confirm, and a battle needs Confirm after the result screen.

### 4.5 Inspecting a package by hand

```powershell
python -c "import zipfile;[print(i.filename,i.file_size) for i in zipfile.ZipFile('mygame.zip').infolist()]"
```

Useful when you suspect the ZIP layout, a missing `scripts/` entry, or a stale
pack (the ZIP is not rebuilt automatically from its source tree — you must
re-run `tools/pack_game.py`).

---

## 5. Diagnostic checklist

When something is wrong, gather:

1. `glyphforge --version`
2. the exact command you ran (including `--check`/`--replay`/`--trust`)
3. the full `--check` output
4. the failing frame (`--frames`) or the frame before the problem
5. the final replay JSON snapshot
6. the package listing (`zipfile` or `unzip -l`)
7. for dangerous features: the permission block from `game.json` and whether
   you used `--trust`, `--deny-dangerous`, or answered the consent screen

With those five to seven items, almost every failure is either a validation
message that names the file and line, or a state transition visible in a frame.
