# Scenario package format reference

This is the authoritative reference for what a GlyphForge scenario package is,
what the engine accepts, and what every field means. It is derived from the
implementation (`src/game/content.cpp`, `src/game/script.cpp`, `src/core/zip.cpp`,
`src/game/save.cpp`) and the packaged demos.

Every complete example in this page was validated with the bundled engine. The
[quickstart](quickstart.md) contains a complete, minimal, verified package; the
[demo-walkthrough](demo-walkthrough.md) describes the two shipped packages, which
are the best large examples.

## 1. What a package is

A scenario is a single **`.zip` archive** (no directory, no extra side files)
containing:

```text
game.json                 required    manifest
maps/<id>.json            required    at least the start map; one file per map
scripts/<name>.gfs        optional    event scripts; all of them are compiled
music/<name>.wav          optional    PCM WAV loops referenced by the manifest
```

The engine looks only at:

* the exact entry `game.json` (must exist);
* all entries under `maps/` that end in `.json`;
* all entries under `scripts/` that end in `.gfs`;
* music files named by the manifest's `music` table.

Other entries are ignored by the engine (the packaging tool warns and skips
them, see [§2](#2-source-tree-and-tools)).

### 1.1 ZIP contract and limits

The ZIP reader is deliberately small and strict:

| Property | Accepted value |
| --- | --- |
| Archive style | single-volume ZIP, classic format (no ZIP64) |
| Compression methods | STORE (0) and DEFLATE (8) only |
| Encryption | not supported; an encrypted entry is an error |
| Entry names | UTF-8, `/` separators; `\` is normalized to `/`; leading `./` is dropped |
| Path safety | absolute names, Windows drive letters and any `..` segment are rejected |
| Duplicate names | rejected after normalization |
| CRC | verified for every entry read; a mismatch is an error |
| Maximum entries | 4096 |
| Maximum single entry | 256 MiB uncompressed |
| Maximum total uncompressed | 512 MiB |
| Maximum package file size | 512 MiB |
| Comment | allowed up to 65 535 bytes; the EOCD record must end at end of file |

Additionally the engine enforces: music ≤ 16 MiB per file, total `.gfs` source
≤ 8 MiB, at most 256 maps, and at least one usable map.

If an archive is truncated or not a ZIP at all, loading fails with a message
such as:

```text
CHECK FAILED
truncated.zip: cannot open ZIP archive: zip: end of central directory record not found (not a ZIP archive or truncated)
```

### 1.2 Manual packaging

`tools/pack_game.py` is the supported way to build a package (deterministic,
validating, DEFLATE, fixed timestamps). Any standard ZIP tool works if it
produces the contract above, but the engine will still validate the content; a
hand-made archive skips the authoring checks the packer performs.

```sh
# supported
python tools/pack_game.py games/emberfall
# writes games/emberfall.zip

# a plain zip CLI also works
cd games/emberfall && zip -r ../mygame.zip game.json maps scripts music
```

Note that `tools/pack_game.py` always writes `<source-dir>.zip` next to the
source directory.

## 2. Source tree and tools

A source tree mirrors the archive:

```text
mygame/
  game.json
  maps/village.json
  maps/forest.json
  scripts/elder.gfs
  music/village.wav
```

`tools/pack_game.py` (Python 3, standard library only):

```sh
python tools/pack_game.py games/emberfall             # pack one
python tools/pack_game.py games/emberfall games/tutorial   # several
```

It:

* reads `game.json` at the root and every file directly inside `maps/`,
  `scripts/` and `music/` (other files produce warnings and are skipped);
* rejects unknown JSON fields, duplicate keys, invalid UTF-8, invalid WAV
  headers, non-rectangular maps, undefined legend glyphs, bad references,
  misplaced NPCs/triggers/exits, invalid start positions, and scripts that fail
  the GFS command/label/expression checks;
* prints errors and writes **nothing** if any error was found; warnings do not
  block packing;
* sorts entries, fixes timestamps to 1980-01-01 and uses DEFLATE, so packing the
  same sources twice produces byte-identical ZIPs.

`tools/gen_music.py` generates the demo WAV loops. It is optional; any PCM WAV
meeting [§8](#8-music-and-wav-requirements) can be used.

## 3. IDs, slugs and counts

An **ID/slug** is:

* at least 1 and at most 64 characters;
* only `a-z`, `0-9`, `_` and `-` (lowercase ASCII letters and digits);
* used for: `game.json.id`, map ids, item ids, enemy ids, music names, NPC ids,
  trigger ids, flag names (`flag.<slug>`), variable names (`var.<slug>`) and
  script labels.

Uniqueness rules:

| Kind | Unique within |
| --- | --- |
| item id | the whole manifest (`items`) |
| enemy id | the whole manifest (`enemies`) |
| music name | the whole manifest (`music`) |
| map id | the package |
| NPC id | one map |
| trigger id | one map |
| label name | one script |

Player-visible text (titles, names, dialogue) is arbitrary UTF-8 and is not
slug-constrained.

## 4. `game.json` manifest

Strict JSON object. Unknown fields are errors. `format` is optional and defaults
to `1`; if present it must be `1`. The root keys are exactly:

`format, id, title, subtitle, author, version, description, theme, start,
player, items, enemies, music, permissions, credits`.

### 4.1 Top-level fields

| Field | Type | Required | Default | Constraints / meaning |
| --- | --- | --- | --- | --- |
| `format` | integer | no | `1` | must be `1` if present |
| `id` | string | **yes** | — | slug; also the save-folder name (`saves/<id>/`) |
| `title` | string | **yes** | — | non-empty; shown on title screen and info page |
| `subtitle` | string | no | `""` | title-screen subtitle |
| `author` | string | no | `""` | shown on the consent screen and info page |
| `version` | string | no | `""` | shown on info page; recorded in saves |
| `description` | string | no | `""` | info-page text (wrapped automatically) |
| `theme` | string | no | `"dark"` | `"dark"` or `"light"`; the scenario's default theme (see note below) |
| `credits` | string | no | `""` | info-page footer |
| `start` | object | **yes** | — | start position, see 4.2 |
| `player` | object | **yes** | — | player definition, see 4.3 |
| `items` | array | no | empty | item definitions, see 4.4 |
| `enemies` | array | no | empty | enemy definitions, see 4.5 |
| `music` | object | no | empty | music table, see 4.6 |
| `permissions` | object | no | none/denied | dangerous permissions, see 4.7 |

> **Theme note.** Theme precedence is: `--theme` command-line override, then the
> player's stored preference (`saves/config.json`, written whenever the player
> toggles the theme in game), then the manifest's `theme`, then `dark`. The
> manifest field is also displayed on the Scenario Info page. A player who
> toggles the theme keeps that choice across scenarios, so a scenario's `theme`
> mainly affects a player's first run.

### 4.2 `start`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `map` | string | **yes** | — | slug; must be a defined map |
| `x` | integer | **yes** | — | `0..255`; must be in bounds |
| `y` | integer | **yes** | — | `0..255`; must be in bounds |
| `facing` | string | no | `"down"` | `up`, `down`, `left`, `right` |

The start tile must be walkable and must not contain an NPC. It is a validation
error to start on a solid tile or to point at a missing map.

```json
"start": { "map": "village", "x": 12, "y": 9, "facing": "up" }
```

### 4.3 `player`

`hp` and `mp` are **maxima**; current values start full. There is no separate
current/max pair in the manifest.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `name` | string | **yes** | — | non-empty; used by `{player.name}` |
| `glyph` | string | no | `"@"` | exactly one terminal cell wide |
| `level` | integer | no | `1` | `1..999` |
| `hp` | integer | **yes** | — | `1..9999`; starts full, becomes `max_hp` |
| `mp` | integer | no | `20` | `0..9999`; starts full, becomes `max_mp` |
| `atk` | integer | **yes** | — | `0..9999` |
| `def` | integer | **yes** | — | `0..9999` |
| `gold` | integer | no | `0` | `0..9999999` |
| `xp` | integer | no | `0` | `0..9999999` |
| `items` | object | no | `{}` | item id → positive integer count; ids must be defined in `items` |

```json
"player": {
  "name": "Wanderer", "glyph": "@",
  "level": 1, "hp": 60, "mp": 20, "atk": 8, "def": 4, "gold": 30, "xp": 0,
  "items": { "potion": 2 }
}
```

### 4.4 `items`

Optional array of item definitions. Item ids must be unique.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | **yes** | — | non-empty |
| `glyph` | string | no | `"!"` | one terminal cell |
| `description` | string | no | `""` | item description on the items screen |
| `price` | integer | no | `0` | `0..9999999`; informational — shops are script-authored |
| `kind` | string | no | `"key"` | `"heal"`, `"mana"` or `"key"` |
| `amount` | integer | no | `0` | `0..9999`; `heal`/`mana` require `>= 1` |

How kinds behave:

* `heal` — usable in the field and in battle: restores `amount` HP, clamped to
  `max_hp`, consumes one.
* `mana` — same but restores MP.
* `key` — listed in the inventory but cannot be used; used for quest items and
  as a `take` target.

```json
"items": [
  { "id": "potion", "name": "Potion", "glyph": "!", "price": 20,
    "description": "A bitter herb draught. Restores 25 HP.",
    "kind": "heal", "amount": 25 },
  { "id": "ember_shard", "name": "Ember Shard", "glyph": "*",
    "description": "A shard of living ember.", "kind": "key" }
]
```

### 4.5 `enemies`

Optional array of enemy definitions. Enemy ids must be unique.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | **yes** | — | non-empty; shown in battle |
| `glyph` | string | no | `"?"` | one terminal cell; drawn in a 3×3 block in battle |
| `hp` | integer | **yes** | — | `1..999999` |
| `atk` | integer | **yes** | — | `0..99999` |
| `def` | integer | **yes** | — | `0..99999` |
| `xp` | integer | no | `0` | `0..9999999`; granted on victory |
| `gold` | integer | no | `0` | `0..9999999`; granted on victory |
| `drops` | array | no | empty | drop definitions, see below |

Each drop object has exactly `item` (string, required, must be a defined item id)
and `chance` (number `0.0..1.0`, required). The chance is rolled once per
victory; on success one of the item is added.

```json
"enemies": [
  { "id": "boar", "name": "Ashen Boar", "glyph": "b",
    "hp": 20, "atk": 6, "def": 2, "xp": 8, "gold": 6,
    "drops": [ { "item": "potion", "chance": 0.3 } ] }
]
```

Battle math (for balancing): player attack damage is
`atk * 2 - enemy_def + random(-1..2)`, minimum 1. Enemy damage is
`enemy_atk * 2 - player_def + random(-1..1)`, minimum 1, halved (rounded up,
minimum 1) while the player is defending. Flee succeeds 50% of the time.
Victory grants `xp` and `gold`, then levels up while
`xp >= level * 20` (max level 99): each level adds `+8 max_hp`, `+4 max_mp`,
`+2 atk`, `+1 def` and refills HP/MP.

### 4.6 `music`

Optional object mapping a **music name** (slug) to a **path inside the archive**
(non-empty string, normally `music/<something>.wav`). Files must exist and be
valid PCM WAV, at most 16 MiB each. Music names that scripts/maps reference must
be defined here.

```json
"music": {
  "title": "music/title.wav",
  "village": "music/village.wav",
  "battle": "music/battle.wav"
}
```

Two names have built-in meaning:

* `title` — starts playing automatically on the title screen (first load and
  when returning to the title), if defined.
* `battle` — played automatically when a `battle` begins, if defined; the
  previous track is restored when the battle ends.

Maps may choose a track (`"music": "village"` on the map); scripts can switch
tracks with `music <name>` or stop playback with `music stop`.

### 4.7 `permissions`

Optional object. Both fields are optional.

| Field | Type | Default | Values |
| --- | --- | --- | --- |
| `exec` | boolean | `false` | allow `exec` |
| `files` | string | `"none"` | `none`, `read`, `write` |

`files: "write"` implies read access. A scenario is **dangerous** if
`exec` is true or `files` is not `none`. If a script uses `exec` without
`permissions.exec`, or `read_file`/`write_file` without a matching `files`
level, validation fails. See [security.md](security.md) for the full story.

```json
"permissions": { "exec": true, "files": "read" }
```

## 5. `maps/<id>.json`

One file per map. `id` must equal the file name without `.json`. The root keys
are exactly: `format, id, name, music, legend, tiles, exits, npcs, triggers,
on_enter`.

All coordinates are **0-based**, `x` is the column (left→right) and `y` is the
row (top→bottom). `width` and `height` are derived from `tiles`.

### 5.1 Top-level map fields

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `format` | integer | no | `1` | must be `1` if present |
| `id` | string | **yes** | — | slug; must match the file name |
| `name` | string | **yes** | — | non-empty; shown in the HUD and saves |
| `music` | string | no | none | music name; must be defined in `music` |
| `legend` | object | **yes** | — | non-empty; see 5.2 |
| `tiles` | array | **yes** | — | 1..256 row strings, all the same length 1..256 |
| `exits` | array | no | empty | see 5.3 |
| `npcs` | array | no | empty | see 5.4 |
| `triggers` | array | no | empty | see 5.5 |
| `on_enter` | string | no | none | script path `scripts/....gfs`; must exist |

`format` must be `1` if present. The map `id` mismatch is a classic error:

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - maps/village.json: field "id" must match the file name (expected "village")
```

### 5.2 `legend` and `tiles`

`legend` is an object whose **keys are exactly one Unicode code point** — the
character used in the `tiles` strings. Every entry is an object:

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `glyph` | string | no | the legend key | exactly one terminal cell wide; what is actually drawn |
| `solid` | boolean | no | `false` | true = blocks movement |
| `name` | string | no | `""` | informational |

`tiles` is an array of strings. Rules:

* between 1 and 256 rows;
* each row between 1 and 256 code points;
* every row has exactly the same number of **code points** (not bytes);
* every character used in the rows must have a legend entry;
* the glyph drawn for a tile is the legend's `glyph` (which may differ from the
  key character). It must render one cell wide.

A minimal example:

```json
"legend": {
  "#": { "glyph": "█", "solid": true, "name": "Stone wall" },
  ".": { "glyph": "·", "solid": false, "name": "Floor" }
},
"tiles": [
  "######",
  "#....#",
  "#....#",
  "######"
]
```

Use code-point columns when designing maps: a Japanese or emoji glyph in a
legend entry is fine for `glyph` **only if it renders one cell wide** (CJK wide
characters do not). The rect check counts code points, so rows containing wide
characters would draw misaligned; keep legend keys and row characters to
one-cell glyphs.

### 5.3 `exits`

An exit is a walkable tile that teleports the player when they step onto it.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `x` | integer | **yes** | — | `0..255`, in bounds |
| `y` | integer | **yes** | — | `0..255`, in bounds |
| `to` | string | **yes** | — | target map id (slug) |
| `tx` | integer | **yes** | — | `0..255`; target in bounds |
| `ty` | integer | **yes** | — | `0..255`; target in bounds |
| `facing` | string | no | `"down"` | facing after arrival |

Validation:

* the exit tile must be walkable and inside the map;
* no two exits/triggers may share a tile;
* the target map must exist and `(tx,ty)` must be inside it and walkable;
* the packer additionally warns if the target tile holds an NPC.

```json
"exits": [
  { "x": 8, "y": 0, "to": "ruins", "tx": 10, "ty": 13, "facing": "up" },
  { "x": 8, "y": 14, "to": "village", "tx": 12, "ty": 1, "facing": "down" }
]
```

Walking onto an exit runs the target map's `on_enter` hook and then any
`"mode": "enter"` trigger on the arrival tile. (A script `warp` does **not** run
`on_enter`; see [script-reference.md](script-reference.md#warp).)

### 5.4 `npcs`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique in this map |
| `name` | string | **yes** | — | non-empty; shown in dialogue/errors |
| `glyph` | string | no | `"?"` | one terminal cell |
| `x` | integer | **yes** | — | `0..255`, in bounds |
| `y` | integer | **yes** | — | `0..255`, in bounds |
| `facing` | string | no | `"down"` | initial facing (visual only) |
| `solid` | boolean | no | `true` | solid NPCs block movement |
| `script` | string | no | — | `scripts/...gfs` path; must exist if set |

Rules:

* the NPC tile must be walkable (draw the NPC glyph on top of a walkable tile,
  not by putting `G` into `tiles`);
* two NPCs may not share a tile;
* the packer rejects an NPC sharing a tile with an exit;
* the start position may not contain an NPC.

Interacting: press Confirm while facing the NPC (or while standing on a
non-solid NPC's tile). A solid NPC is talked to from an adjacent tile; walking
into it only turns the player toward it. The NPC's `facing` is purely cosmetic —
dialogue always works from any adjacent side. If an NPC has no script, Confirm
shows a "has nothing to say" toast.

### 5.5 `triggers`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique in this map |
| `x` | integer | **yes** | — | `0..255`, in bounds |
| `y` | integer | **yes** | — | `0..255`, in bounds |
| `mode` | string | no | `"enter"` | `"enter"` or `"interact"` |
| `once` | boolean | no | `false` | fire at most once per save |
| `script` | string | **yes** | — | `scripts/...gfs` path; must exist |

Rules:

* the trigger tile must be walkable and in bounds;
* no trigger may share a tile with an exit, another trigger, or an NPC;
* `"enter"` fires automatically when the player steps onto the tile (after an
  exit has been handled; use one or the other on a given tile);
* `"interact"` fires when the player presses Confirm while standing on the tile
  — but only if Confirm did not first interact with an NPC (facing or standing
  on one takes priority);
* with `"once": true`, the engine records the trigger as fired **before**
  running its script and stores it in the save file, so it will not fire again
  even if the script fails or the player leaves without finishing it.

A trigger whose tile is not walkable is a validation error. Triggers cannot be
placed on an exit tile; use a script `warp` inside the trigger when you need a
conditional gate.

### 5.6 `on_enter`

An optional script path. It runs whenever the map becomes active through
**normal movement**:

* when a new game starts on the start map;
* when the player walks onto an exit that targets this map.

It does **not** run when a script uses `warp`, nor when a save is loaded. A
one-time intro uses a flag guard (see
[cookbook.md](cookbook.md#9-first-visit-intro-guard)).

### 5.7 Map validation gotchas

These are the errors authors hit most often, all verified against the engine:

| Message | Cause |
| --- | --- |
| `tiles[N] has X columns, expected Y` | one row's code-point width differs |
| `tiles[N][M] uses undefined tile glyph "Z"` | a row character missing from `legend` |
| `field "id" must match the file name (expected "village")` | map id ≠ file stem |
| `npc tile must be walkable` | NPC placed on a solid tile |
| `trigger tile must be walkable` | trigger placed on a solid tile |
| `exit tile must be walkable` | exit placed on a solid tile |
| `another exit/trigger already occupies this tile` | duplicate occupancy |
| `npc "elder" script references missing script "scripts/elder.gfs"` | missing `.gfs` |
| `start position must be walkable` / `start position is occupied by an npc` | bad start |

The packer also emits warnings (not errors) for unreachable NPCs/triggers/exits,
unused legend entries and exit targets that hold an NPC. Treat warnings as hints:
a gate that is permanently closed will show its trigger as unreachable.

## 6. Validation pipeline

The engine validates before any content runs. There are two stages:

1. **Package validation** (`Package::load`): ZIP structure, strict JSON, unknown
   fields, manifest schema, map schema, WAV headers, cross references (maps,
   scripts, items, enemies, music), start position.
2. **Script compilation** (`compile_all`): every `.gfs` file under `scripts/` is
   compiled, whether or not any map references it. This checks syntax, known
   commands, balanced blocks, label targets, expression syntax, choice options,
   and permission declarations.

`--check` runs both stages and prints a report, then exits `0` (OK) or `1`
(failure). It needs no terminal:

```sh
./build/glyphforge --check games/emberfall.zip
```

Exit codes: `0` pass, `1` validation/load failure, `2` usage error (for example
`--check` without a path). Interactive loading performs the same checks; a
failure opens an error screen describing the problem.

Important behaviours:

* **Unknown fields are errors** at every level (manifest, start, player, item,
  enemy, drop, permissions, map, legend entry, exit, NPC, trigger). This is
  deliberate typo protection: `"permisions"` does not silently do nothing.
* **Strict JSON**: no comments, no trailing commas, no duplicate object keys, no
  `NaN`/`Infinity`, at most 256 levels of nesting. A UTF-8 BOM is allowed.
* **All scripts compile**, including unused ones. A broken script that no map
  can reach still fails `--check`.
* A package with zero usable maps fails even if `game.json` is valid.
* A `--check` report begins with `CHECK FAILED` (package stage) or
  `SCRIPT CHECK FAILED` (script stage, after the package summary was printed).

## 7. Items, inventory and item use

The engine tracks an inventory of item id → count (`0..9999`). `give` adds
(with a cap of 9999), `take` removes (clamped at 0; the entry disappears at 0).
The Items screen lists only items held with count > 0, in manifest order. `heal`
and `mana` items are usable in the field and in battle; `key` items are listed
with their description but are not usable.

`game.json` item `price` is informational. Shops are script-authored: see
[cookbook.md](cookbook.md#3-script-authored-shop).

## 8. Music and WAV requirements

Each file referenced by the `music` table must be a **RIFF/WAVE PCM** file:

* `RIFF`/`WAVE` header and a valid `RIFF` size;
* a `fmt ` chunk of at least 16 bytes with audio format `1` (PCM);
* 1 or 2 channels;
* sample rate > 0;
* 8-bit or 16-bit samples;
* a non-empty `data` chunk;
* file size ≤ 16 MiB.

Any sample rate is accepted (the bundled files use 22050 Hz, 16-bit mono).
Looping quality is an author concern: the engine loops the file as given. The
shipped demos use 6-second loops generated by `tools/gen_music.py`.

Missing or invalid music is reported at validation time (not silently ignored):

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - game.json: music "title": cannot read "music/title.wav": zip: entry not found: 'music/title.wav'
```

At playback time, a missing audio device or backend is **not** fatal: the game
continues silently. Windows uses `winmm`; POSIX tries `ffplay`, `mpv`, then
`aplay`/`paplay` if present.

## 9. Dangerous permissions in the format

`permissions.exec` and `permissions.files` are declarations. They must match
what the scripts actually use — the compiler cross-checks every script:

* any `exec` requires `permissions.exec: true`;
* any `read_file` requires `permissions.files` of `"read"` or `"write"`;
* any `write_file` requires `permissions.files: "write"`.

If a package declares permissions but a given script never uses them, that is
allowed (it only makes the consent screen scarier). The runtime trust decision
is separate from the declaration; see [security.md](security.md).

## 10. Saves and configuration

Save data lives under the constant root `saves/` (relative to the engine's
working directory, not the package), or under the directory given with
`--saves DIR`:

```text
saves/
  config.json                  global preferences
  <game-id>/
    meta.json                  {"last_slot": N}
    slot1.json
    slot2.json
    slot3.json
```

* `config.json` currently stores `{"theme": "dark"|"light"}`. It is shared by
  all scenarios.
* Slots 1–3 per scenario id. Files are written atomically (temp file + rename).
* Saving is only possible during exploration (pause menu → Save). The engine
  refuses to save while a script, dialogue, choice, wait, battle or command
  output is active.
* `meta.json` remembers the most recent slot for the title screen's **Continue**
  entry; if it is missing or stale, the engine falls back to the highest
  existing slot.
* Loading validates `game_id`, the scenario `version` (if both sides have one),
  map/position validity and item references. A save from a different scenario
  or version is rejected with a toast.
* `var.*` variables and the in-progress script/battle state are **not** saved.
  Put anything that must survive a save into `flag.*` or the inventory.

A save slot file looks like this (pretty-printed here; the engine writes 2-space
indented JSON):

```json
{
  "format": 1,
  "game_id": "emberfall",
  "game_version": "1.0.0",
  "saved_at": "2026-11-29T12:34:56Z",
  "location": "Ember Village",
  "level": 2,
  "playtime_ms": 88000,
  "map": "village",
  "x": 11,
  "y": 5,
  "facing": "left",
  "player": {
    "name": "Wanderer",
    "level": 2,
    "hp": 68,
    "max_hp": 68,
    "mp": 24,
    "max_mp": 24,
    "atk": 10,
    "def": 5,
    "gold": 116,
    "xp": 13
  },
  "inventory": [
    { "item": "potion", "count": 6 }
  ],
  "flags": [
    { "key": "quest_started", "value": true },
    { "key": "gold_earned", "value": 50 },
    { "key": "last_giver", "value": "Maeve" }
  ],
  "fired_triggers": [
    "forest/boar_ambush",
    "village/cache"
  ]
}
```

`fired_triggers` entries are `<map-id>/<trigger-id>`. `flags` values may be
numbers, booleans or strings. Inventory entries with count 0 are omitted.

## 11. `--check` reference

```text
Usage: glyphforge --check <scenario.zip>
```

* no terminal required;
* prints the package summary (id, title, version, map/script/music/item/enemy
  counts, dangerous-permission status);
* on success prints `OK` and exits 0;
* on package failure prints `CHECK FAILED` plus the error report and exits 1;
* on script failure prints `SCRIPT CHECK FAILED` plus one
  `path:line: message` per error and exits 1;
* missing path / usage problems exit 2.

Use it in CI:

```sh
for pkg in games/*.zip; do ./build/glyphforge --check "$pkg" || exit 1; done
```

## 12. Unknown-field behaviour (important)

Every JSON object is validated against an explicit allow-list. Anything else is
an error, even when it looks harmless:

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - game.json: unknown field "formt"
```

This applies to `game.json`, `start`, `player`, each item, each enemy, each
drop, `permissions`, each map, each legend entry, each exit, each NPC and each
trigger. If you add a field that the engine does not know, `--check` will tell
you immediately. Comment-style keys such as `"_comment"` are also rejected; put
explanations in `description`/`credits`, in the source tree outside the package,
or in `.gfs` script comments.

## 13. A complete manifest and map

A complete verified pair is printed in full in
[quickstart.md](quickstart.md#3-make-a-scenario-source-tree). For a large,
comment-rich example, read `games/emberfall/game.json` and
`games/emberfall/maps/*.json` at the repository root.

Next: [script-reference.md](script-reference.md) for the language that brings
these maps to life, and [cookbook.md](cookbook.md) for ready-made patterns.
