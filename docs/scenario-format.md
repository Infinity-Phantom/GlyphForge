# Scenario package format reference (GlyphForge 1.1)

This is the authoritative reference for what a GlyphForge 1.1 scenario package is,
what the engine accepts, and what every field means. It is derived from the
implementation (`src/game/content.cpp`, `src/game/script.cpp`, `src/core/zip.cpp`,
`src/game/save.cpp`, `src/game/profile.cpp`) and from packages validated with the
bundled engine.

The complete package examples on this page were packed and checked with
`--pack`/`--check` on GlyphForge 1.1.1; the save/profile/config JSON examples
match the engine's own writers. The [quickstart](quickstart.md) has a
ten-minute first scenario; the [demo walkthrough](demo-walkthrough.md) describes
the two shipped games, which are the best large examples; `games/emberfall/game.json`
in the repository is a complete 1.1 manifest.

Related pages: [script-reference.md](script-reference.md) for event scripts,
[combat.md](combat.md) for tactical battles, [progression.md](progression.md) for
classes/skills/achievements, [inventory.md](inventory.md) for equipment,
[customization.md](customization.md) for colours and UI, [packaging.md](packaging.md)
for the packing/installer workflow and [security.md](security.md) for permissions.

## 1. What a package is

A scenario is a single **`.zip` archive** (no directory, no side files) containing:

```text
game.json                 required    manifest
maps/<id>.json            required    at least the start map; one file per map
scripts/<name>.gfs        optional    event scripts; all of them are compiled
music/<name>.wav          optional    PCM WAV loops referenced by the manifest
```

The engine reads only:

* the exact entry `game.json`;
* every entry under `maps/` ending in `.json`;
* every entry under `scripts/` ending in `.gfs`;
* the music files named by the manifest's `music` table.

Other entries are ignored by the engine. The built-in packer
(`glyphforge --pack`, see [packaging.md](packaging.md)) copies every file of the
source directory, skipping hidden and OS-junk files, so keep unrelated files out
of the source tree.

### 1.1 Version and compatibility

* `"format": 1` is the package format, and it **stays 1 in 1.1**. The new fields
  (classes, skills, achievements, actors, party, encounters, `ui`, item kinds and
  colours, `language`, ...) are all optional.
* A 1.0 package that contains only the 1.0 fields still loads and plays exactly
  as before; `--check` reports it as valid.
* Unknown fields are still errors (see [§5](#5-validation-pipeline)).
* A 1.1 save file carries the new `progression`/`party` data; see
  [§9](#9-saves-profiles-and-configuration).

### 1.2 ZIP contract and limits

The ZIP reader is deliberately small and strict:

| Property | Accepted value |
| --- | --- |
| Archive style | single-volume ZIP, classic format (no ZIP64) |
| Compression methods | STORE (0) and DEFLATE (8) only |
| Encryption | not supported; an encrypted entry is an error |
| Entry names | UTF-8, `/` separators; `\` is normalised to `/`; leading `./` is dropped |
| Path safety | absolute names, Windows drive letters and any `..` segment are rejected |
| Duplicate names | rejected after normalisation |
| CRC | verified for every entry read; a mismatch is an error |
| Maximum entries | 4096 |
| Maximum single entry | 256 MiB uncompressed |
| Maximum total uncompressed | 512 MiB |
| Maximum package file size | 512 MiB |
| Comment | allowed up to 65 535 bytes; the EOCD record must end at end of file |

Additionally the engine enforces: music ≤ 16 MiB per file, total `.gfs` source
≤ 8 MiB, at most 256 map files, and at least one usable map.

### 1.3 Source tree and tools

A source tree mirrors the archive:

```text
mygame/
  game.json
  maps/village.json
  scripts/elder.gfs
  music/village.wav
```

Use the built-in packer (no Python, no external ZIP tool required):

```sh
glyphforge --pack games/mygame                 # writes games/mygame.zip
glyphforge --pack games/mygame --out build/mygame.zip
glyphforge --check games/mygame.zip            # validate
```

Or build with the Studio UI (`glyphforge --studio`, validate with `F3`, pack
with `F4`). See [packaging.md](packaging.md) and [studio.md](studio.md). Any
standard ZIP tool also works if it produces the contract in §1.2, but then only
the engine checks apply.

## 2. IDs, slugs and counts

An **ID/slug** is:

* at least 1 and at most 64 characters;
* only `a-z`, `0-9`, `_` and `-`;
* used for: `game.json.id`, map ids, item ids, enemy ids, skill ids, class ids,
  actor ids, encounter ids, achievement ids, music names, NPC ids, trigger ids,
  flag names (`flag.<slug>`), variable names (`var.<slug>`) and script labels.

Uniqueness rules:

| Kind | Unique within |
| --- | --- |
| item, enemy, skill, class, actor, encounter, achievement id | the whole manifest |
| music name | the whole manifest |
| map id | the package |
| NPC id / trigger id | one map |
| label name | one script |
| party / encounter `allies` entries | may not repeat a member in practice (see [combat.md](combat.md)) |

Player-visible text (titles, names, dialogue) is arbitrary UTF-8 and is not
slug-constrained.

## 3. `game.json` manifest

Strict JSON object. Unknown fields are errors. `format` is optional and defaults
to `1`; if present it must be `1`. The root keys are exactly:

`format, id, title, subtitle, author, version, description, language, theme,
start, player, items, enemies, skills, classes, achievements, actors, party,
encounters, music, ui, permissions, credits`.

All root keys except `id`, `title`, `start` and `player` are optional.

### 3.1 Top-level fields

| Field | Type | Required | Default | Constraints / meaning |
| --- | --- | --- | --- | --- |
| `format` | integer | no | `1` | must be `1` if present |
| `id` | string | **yes** | — | slug; save/profile folder name (`saves/<id>/`) |
| `title` | string | **yes** | — | non-empty; title screen and scenario info |
| `subtitle` | string | no | `""` | title-screen subtitle |
| `author` | string | no | `""` | consent screen and info page |
| `version` | string | no | `""` | info page; recorded in saves and checked on load |
| `description` | string | no | `""` | info-page text (wrapped) |
| `language` | string | no | `""` | **content** language metadata (e.g. `"en"`, `"zh"`, `"ja"`); max 16 bytes; shown in `--check` and on the info page. Independent of the engine UI language ([localization.md](localization.md)) |
| `theme` | string | no | `"dark"` | `"dark"` or `"light"`; the scenario's default theme |
| `credits` | string | no | `""` | info-page footer |
| `start` | object | **yes** | — | start position, §3.2 |
| `player` | object | **yes** | — | player definition, §3.3 |
| `items` | array | no | empty | §3.4 |
| `enemies` | array | no | empty | §3.5 |
| `skills` | array | no | empty | §3.6 |
| `classes` | array | no | empty | §3.7 |
| `achievements` | array | no | empty | §3.8 |
| `actors` | array | no | empty | §3.9 |
| `party` | array | no | empty | actor ids that start in the party |
| `encounters` | array | no | empty | §3.10 |
| `music` | object | no | empty | §3.11 |
| `ui` | object | no | defaults | §3.12 |
| `permissions` | object | no | none/denied | §3.13 |

> **Theme precedence.** `--theme` command-line override, then the player's
> stored preference (`saves/config.json`, written when the player toggles the
> theme), then the manifest's `theme`, then `dark`. The manifest value is also
> shown on the Scenario Info page.

### 3.2 `start`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `map` | string | **yes** | — | slug; must be a defined map |
| `x` | integer | **yes** | — | `0..255`; must be in bounds |
| `y` | integer | **yes** | — | `0..255`; must be in bounds |
| `facing` | string | no | `"down"` | `up`, `down`, `left`, `right` |

The start tile must be walkable and must not contain an NPC.

```json
"start": { "map": "village", "x": 12, "y": 9, "facing": "up" }
```

### 3.3 `player`

`hp`/`mp` are **base** values. In 1.1 the effective maximum is derived from
base + class bonus + per-level growth + equipment + learned passive skills (see
[progression.md](progression.md)); current HP/MP still start full.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `name` | string | **yes** | — | non-empty; `{player.name}` |
| `glyph` | string | no | `"@"` | exactly one terminal cell wide |
| `level` | integer | no | `1` | `1..999` (the session clamps to 99) |
| `hp` | integer | **yes** | — | `1..9999` base max HP |
| `mp` | integer | no | `20` | `0..9999` base max MP |
| `atk` | integer | **yes** | — | `0..9999` base attack |
| `def` | integer | **yes** | — | `0..9999` base defence |
| `gold` | integer | no | `0` | `0..9999999` |
| `xp` | integer | no | `0` | `0..9999999` |
| `speed` | integer | no | `5` | `0..999`; battle initiative and speed-derived stats |
| `class` | string | no | `""` | class id; empty/unknown falls back to the builtin "Wanderer" |
| `skills` | array | no | empty | starting **learned** skill ids (must exist) |
| `equipment` | object | no | `{}` | slot → item id: `weapon`, `armor`, `accessory`; must reference an item of the matching kind |
| `skill_points` | integer | no | `0` | `0..9999`; starting unspent skill points |
| `items` | object | no | `{}` | item id → positive integer count; ids must exist |

```json
"player": {
  "name": "Wanderer", "glyph": "@", "level": 1,
  "hp": 60, "mp": 20, "atk": 8, "def": 4, "gold": 30, "xp": 0,
  "speed": 5, "class": "warrior", "skill_points": 1,
  "skills": [], "equipment": { "weapon": "rusty_sword" },
  "items": { "potion": 2 }
}
```

Starting equipment items are automatically put into the inventory (count 1) if
they are not already given by `items`. Choosing a class on the class-select
screen also learns that class's `skills`.

### 3.4 `items`

Optional array. Item ids must be unique. 1.1 adds colours and equipment.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | **yes** | — | non-empty |
| `glyph` | string | no | `"!"` | one terminal cell |
| `color` | string | no | none | `#rgb` or `#rrggbb` |
| `description` | string | no | `""` | inventory description |
| `price` | integer | no | `0` | `0..9999999`; informational only (shops are scripted) |
| `kind` | string | no | `"key"` | `heal`, `mana`, `key`, `weapon`, `armor`, `accessory` |
| `amount` | integer | no | `0` | `0..9999`; `heal`/`mana` require `>= 1` |
| `bonus_hp` | integer | no | `0` | `-999..9999` equipment bonus |
| `bonus_mp` | integer | no | `0` | `-999..9999` |
| `bonus_atk` | integer | no | `0` | `-999..9999` |
| `bonus_def` | integer | no | `0` | `-999..9999` |
| `bonus_speed` | integer | no | `0` | `-99..999` |
| `skills` | array | no | empty | skills granted **while equipped**; must exist |

How kinds behave:

* `heal` / `mana` — consumable in the field and in battle; restores `amount`
  HP/MP; consumes one. See [inventory.md](inventory.md).
* `key` — listed in the inventory but cannot be used; quest items.
* `weapon` / `armor` / `accessory` — equipment for the matching slot. Stat
  bonuses apply while equipped; a `skills` list grants those active skills in
  battle. Equipment items must not have `amount > 0` (validation error
  `equipment item "x" cannot have an "amount"`).

```json
"items": [
  { "id": "potion", "name": "Potion", "glyph": "!", "color": "#ff8080",
    "description": "A bitter herb draught. Restores 25 HP.",
    "price": 20, "kind": "heal", "amount": 25 },
  { "id": "iron_sword", "name": "Iron Sword", "glyph": "/", "color": "#c0c0ff",
    "description": "+4 attack while equipped.", "price": 45, "kind": "weapon",
    "bonus_atk": 4 },
  { "id": "ember_shard", "name": "Ember Shard", "glyph": "*",
    "description": "A shard of living ember.", "kind": "key" }
]
```

### 3.5 `enemies`

Optional array. Enemy ids must be unique. 1.1 adds colours, MP, speed, movement
range, skills and custom AI.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | **yes** | — | non-empty; battle log and status panel |
| `glyph` | string | no | `"?"` | one terminal cell |
| `color` | string | no | none | `#rgb` or `#rrggbb` |
| `hp` | integer | **yes** | — | `1..999999` |
| `mp` | integer | no | `0` | `0..9999` |
| `atk` | integer | **yes** | — | `0..99999` |
| `def` | integer | **yes** | — | `0..99999` |
| `speed` | integer | no | `4` | `0..999`; initiative |
| `move` | integer | no | `3` | `0..20`; battle movement budget |
| `range` | integer | no | `1` | `1..20`; basic attack range |
| `xp` | integer | no | `0` | `0..9999999`; granted on victory |
| `gold` | integer | no | `0` | `0..9999999`; granted on victory |
| `skills` | array | no | empty | active skills the AI may use (must exist) |
| `ai` | array | no | empty | AI rules, §3.5.1 |
| `drops` | array | no | empty | `{ "item": <defined id>, "chance": 0.0..1.0 }` |

#### 3.5.1 AI rules

Each rule is an object:

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `when` | string | no | always | condition expression evaluated at runtime (see [combat.md](combat.md#8-ai-rules)); **not validated by `--check`** |
| `action` | string | **yes** | — | `attack`, `skill`, `move`, `flee`, `wait` |
| `target` | string | no | `"nearest"` | `nearest`, `weakest`, `random`, `self` |
| `skill` | string | no | `""` | skill id, required when `action` is `"skill"` |
| `priority` | integer | no | `0` | parsed and range-checked, currently ignored: rules are tried in list order |

Rules are evaluated in order; the first applicable rule is used. An invalid
`target` is a validation error. An invalid or unknown `when` expression is **not**
a validation error — the rule is skipped at runtime, and if no rule applies the
AI falls back to "attack the nearest enemy". See
[combat.md](combat.md#8-ai-rules) for all condition variables and action semantics.

```json
"enemies": [
  { "id": "wisp", "name": "Wisp", "glyph": "w", "color": "#80c0ff",
    "hp": 10, "mp": 5, "atk": 3, "def": 1, "speed": 6, "move": 3, "range": 2,
    "xp": 4, "gold": 2, "skills": ["spark"],
    "ai": [
      { "when": "self.hp_pct < 30", "action": "flee" },
      { "when": "distance > 2", "action": "move", "target": "nearest" },
      { "action": "skill", "skill": "spark", "target": "weakest" },
      { "action": "attack", "target": "nearest" }
    ],
    "drops": [ { "item": "mana_draught", "chance": 0.2 } ] }
]
```

### 3.6 `skills`

Optional array of skill-tree definitions. Skill ids must be unique. Skills are
**not** class-restricted in the data model: classes only list starting skills;
the skill tree screen can learn any skill whose level/prerequisite/point
requirements are met.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | **yes** | — | non-empty |
| `glyph` | string | no | `"*"` | one terminal cell |
| `color` | string | no | none | `#rgb` or `#rrggbb` |
| `description` | string | no | `""` | skill-tree detail pane |
| `kind` | string | no | `"active"` | `active` or `passive` |
| `target` | string | no | `"enemy"` | `enemy`, `ally`, `self`, `tile` |
| `shape` | string | no | `"single"` | `single`, `radius`, `line`, `cross` |
| `range` | integer | no | `1` | `1..20` (Chebyshev) |
| `area` | integer | no | `0` | `0..5`; radius/line/cross size |
| `power` | integer | no | `0` | `-999..9999`; damage bonus or heal amount |
| `mp` | integer | no | `0` | `0..9999` MP cost in battle |
| `cooldown` | integer | no | `0` | `0..99` caster turns between uses |
| `level` | integer | no | `1` | `1..99` required player level to learn |
| `cost` | integer | no | `1` | `1..99` skill points to learn |
| `requires` | array | no | empty | prerequisite skill ids (all must be learned first) |
| `bonus_hp` | integer | no | `0` | `-999..9999` passive bonus while learned |
| `bonus_mp` | integer | no | `0` | `-999..9999` |
| `bonus_atk` | integer | no | `0` | `-999..9999` |
| `bonus_def` | integer | no | `0` | `-999..9999` |
| `bonus_speed` | integer | no | `0` | `-99..999` |

`requires` is the JSON key (the C++ field is called `prerequisites`). Every
listed prerequisite must be a defined skill. Passive bonuses only apply to
skills the player has **learned**; a passive skill granted by equipment still
shows in the tree as granted but does not add its bonuses.

```json
"skills": [
  { "id": "slash", "name": "Slash", "glyph": "/", "color": "#ffd060",
    "kind": "active", "target": "enemy", "shape": "single",
    "range": 1, "power": 4, "mp": 0, "cooldown": 0, "level": 1, "cost": 1 },
  { "id": "cleave", "name": "Cleave", "glyph": "*", "color": "#ff8040",
    "description": "Sweeps every foe within one tile of the target.",
    "kind": "active", "target": "enemy", "shape": "radius",
    "range": 1, "area": 1, "power": 3, "mp": 4, "cooldown": 1,
    "level": 1, "cost": 1, "requires": ["slash"] },
  { "id": "toughness", "name": "Toughness", "glyph": "#",
    "kind": "passive", "target": "self", "shape": "single",
    "level": 1, "cost": 1, "requires": ["slash"],
    "bonus_hp": 10, "bonus_def": 2 }
]
```

### 3.7 `classes`

Optional array. Class ids must be unique. A scenario with **more than one**
class shows a class-select screen for a new game; with zero or one class the
game starts immediately (with that class, or the builtin Wanderer if none).

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id`, `name` | string | **yes** | — | slug (unique) / non-empty |
| `glyph` | string | no | `"?"` | one terminal cell |
| `color` | string | no | none | hex colour |
| `description` | string | no | `""` | class-select screen |
| `bonus_hp` … `bonus_def` | integer | no | `0` | `-999..9999`; added over the player's base stats |
| `bonus_speed` | integer | no | `0` | `-99..999` |
| `growth_hp` … `growth_def` | integer | no | `8,4,2,1` | `0..999` per level above 1 |
| `growth_speed` | integer | no | `0` | `0..99` |
| `move` | integer | no | `3` | `1..20` battle movement budget |
| `range` | integer | no | `1` | `1..20` basic attack range |
| `skills` | array | no | empty | starting skills (must exist) |

```json
"classes": [
  { "id": "warrior", "name": "Warrior", "glyph": "W", "color": "#e0a050",
    "description": "Ash and iron.", "bonus_hp": 15, "bonus_atk": 4,
    "bonus_def": 3, "bonus_speed": 1, "growth_hp": 8, "growth_mp": 2,
    "growth_atk": 2, "growth_def": 2, "growth_speed": 0,
    "move": 4, "range": 1, "skills": ["slash"] }
]
```

### 3.8 `achievements`

Optional array. Achievement ids must be unique. Achievements form a tree via
`parent`; unlocking a child requires its parent to be unlocked first.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id`, `name` | string | **yes** | — | slug (unique) / non-empty |
| `glyph` | string | no | `"*"` | one terminal cell |
| `color` | string | no | none | hex colour |
| `description` | string | no | `""` | detail pane |
| `parent` | string | no | `""` | achievement id or empty for a root; must exist |
| `hidden` | boolean | no | `false` | hidden until unlocked (not listed in the tree before) |

Unlock from a script with `achievement <id>`; progress is stored in the
per-scenario profile and shown on the achievements screen (`Y`). See
[progression.md](progression.md#6-achievements).

```json
"achievements": [
  { "id": "first_win", "name": "First Blood", "glyph": "*",
    "color": "#ffd060", "description": "Win your first battle." },
  { "id": "boar_slayer", "name": "Boar Slayer", "glyph": "b",
    "description": "Defeat the Ashen Boar.", "parent": "first_win" },
  { "id": "ash_walker", "name": "Ash Walker", "glyph": "?",
    "description": "Find the hidden cache.", "parent": "first_win",
    "hidden": true }
]
```

### 3.9 `actors` and `party`

`actors` are recruitable party members (NOCs that fight with the player).
`party` lists the actor ids that start in the party.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id`, `name` | string | **yes** | — | slug (unique) / non-empty |
| `glyph` | string | no | `"?"` | one terminal cell |
| `color` | string | no | none | hex colour |
| `class` | string | no | `""` | class id; bonuses/growth apply to the actor |
| `description` | string | no | `""` | |
| `level` | integer | no | `1` | `1..99` |
| `hp` | integer | no | `30` | `1..9999` base |
| `mp` | integer | no | `0` | `0..9999` base |
| `atk` | integer | no | `4` | `0..9999` base |
| `def` | integer | no | `2` | `0..9999` base |
| `speed` | integer | no | `5` | `0..999` base |
| `skills` | array | no | empty | active skills used in battle (must exist) |

Actors are always player-controlled in battle (like the player); their stats are
derived exactly like the player's (base + class bonus + growth for
`level - 1`). Recruit with `join <actor-id>` and dismiss with `leave <actor-id>`;
the party is stored in the save file. `party_size` counts the player plus party
actors. Actors are **not** listed as separate entities on maps.

```json
"actors": [
  { "id": "lyra", "name": "Lyra", "glyph": "L", "color": "#80c0ff",
    "class": "mage", "description": "A wandering mage.", "level": 1,
    "hp": 26, "mp": 20, "atk": 3, "def": 1, "speed": 8,
    "skills": ["firebolt", "mend"] }
],
"party": []
```

### 3.10 `encounters`

Optional array of pre-built battles (enemy groups with terrain and settings).
They are used by `battle <encounter-id>`; `battle <enemy-id>` also works and
starts a single-enemy battle on the default grid.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique |
| `name` | string | no | `""` | battle header title |
| `music` | string | no | none | music name; must exist; battles otherwise use the `battle` track |
| `enemies` | array | **yes** | — | at least one defined enemy id; duplicates are allowed (two of the same enemy) |
| `allies` | array | no | empty | extra actor ids that join **in addition to** the current party for this battle only |
| `can_flee` | boolean | no | `true` | whether the Leave action may succeed |
| `escape_distance` | integer | no | `7` | `1..30`; flee/disengage distance (see [combat.md](combat.md)) |
| `terrain` | array | no | empty | battle grid rows; only `#` (solid) and `.` (floor); all rows the same width, 1..30 columns, 1..14 rows |

If `terrain` is omitted the battle uses the default **14×8** grid. With terrain,
the grid is exactly the terrain's width × height. `#` tiles block movement and
are drawn as `#`; all other tiles are floor.

```json
"encounters": [
  { "id": "boar_ambush", "name": "Ashen Ambush", "music": "battle",
    "enemies": ["boar"], "allies": [], "can_flee": true,
    "escape_distance": 7,
    "terrain": [
      "..............",
      "..............",
      "....##...##...",
      "..............",
      "..............",
      "....##...##...",
      "..............",
      ".............."
    ] }
]
```

### 3.11 `music`

Optional object mapping a **music name** (slug) to a **path inside the archive**
(non-empty string). Files must exist in the package and be valid PCM WAV, at
most 16 MiB each. Names referenced by maps, encounters or scripts must be
defined here.

```json
"music": {
  "title": "music/title.wav",
  "village": "music/village.wav",
  "battle": "music/battle.wav"
}
```

Two names have built-in meaning:

* `title` — plays on the title screen (first load and when returning to it).
* `battle` — plays when a battle begins unless the encounter sets its own
  `music`; the previous track is restored when the battle ends.

Maps may choose a track (`"music": "village"` on the map); scripts switch tracks
with `music <name>` / `music stop`.

### 3.12 `ui` — scenario UI customization

All fields are optional; defaults reproduce the monochrome 1.1 look. Detailed
guidance and a full palette example are in [customization.md](customization.md).

| Field | Type | Default | Values |
| --- | --- | --- | --- |
| `borders` | string | `"single"` | `single`, `double`, `none` (panel borders) |
| `map_frame` | string | `"none"` | `none`, `single`, `double` (frame around the map viewport) |
| `dialogue_position` | string | `"bottom"` | `bottom`, `top` |
| `show_hud` | boolean | `true` | top bar with name/level/HP/MP/gold |
| `show_hints` | boolean | `true` | bottom hint bar on the explore screen |
| `show_playtime` | boolean | `true` | playtime segment in the HUD |
| `cursor_glyph` | string | `"+"` | one terminal cell; mouse-hover highlight on the map |
| `title_art` | array | empty | up to 12 strings, each ≤160 bytes; replaces the default title logo |
| `palette` | object | empty | role → `#rgb`/`#rrggbb`; see below |

Allowed palette roles (any other role is a validation error):

`text`, `dim`, `border`, `panel`, `title`, `accent`, `player`, `npc`, `enemy`,
`item`, `hp`, `mp`, `gold`, `damage`, `heal`, `dialogue`, `speaker`, `toast`,
`cursor`, `map_bg`, `range`, `area`, `grid`.

Missing roles fall back to monochrome ink styles, so palettes can be partial.
The scenario info screen lists the active `ui` settings.

```json
"ui": {
  "borders": "double",
  "map_frame": "single",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": false,
  "cursor_glyph": "*",
  "title_art": [ " D O C S   D E M O ", " a reference example " ],
  "palette": {
    "text": "#d8d8e0", "dim": "#707080", "border": "#8a7a68",
    "panel": "#101018", "title": "#ffc860", "accent": "#60c0ff",
    "player": "#ffffff", "npc": "#a0ffa0", "enemy": "#ff8080",
    "item": "#ffd060", "hp": "#60ff60", "mp": "#60a0ff",
    "gold": "#ffd060", "damage": "#ff6060", "heal": "#60ff60",
    "dialogue": "#ffffff", "speaker": "#ffd060", "toast": "#c0ffff",
    "cursor": "#ffd060", "map_bg": "#08080c", "range": "#4060a0",
    "area": "#a04040", "grid": "#303040"
  }
}
```

There is no per-map UI override: `ui` exists only at the manifest level.

### 3.13 `permissions`

Optional object. Both fields are optional.

| Field | Type | Default | Values |
| --- | --- | --- | --- |
| `exec` | boolean | `false` | allow `exec` |
| `files` | string | `"none"` | `none`, `read`, `write` |

`files: "write"` implies read access. A package is **dangerous** if `exec` is
true or `files` is not `none`. Scripts that use `exec` without
`permissions.exec`, `read_file` without file read access, or `write_file`
without `write` fail compilation. See [security.md](security.md).

```json
"permissions": { "exec": true, "files": "read" }
```

## 4. `maps/<id>.json`

One file per map. `id` must equal the file name without `.json`. The root keys
are exactly: `format, id, name, music, legend, tiles, exits, npcs, triggers,
on_enter`.

All coordinates are **0-based**, `x` is the column and `y` the row. `width` and
`height` are derived from `tiles`.

### 4.1 Top-level map fields

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `format` | integer | no | `1` | must be `1` if present |
| `id` | string | **yes** | — | slug; must match the file name |
| `name` | string | **yes** | — | non-empty; HUD and saves |
| `music` | string | no | none | music name; must be defined |
| `legend` | object | **yes** | — | non-empty; §4.2 |
| `tiles` | array | **yes** | — | 1..256 row strings, all the same length 1..256 |
| `exits` | array | no | empty | §4.3 |
| `npcs` | array | no | empty | §4.4 |
| `triggers` | array | no | empty | §4.5 |
| `on_enter` | string | no | none | script path `scripts/....gfs`; must exist |

A map `id` that does not match the file name is a classic error:

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - maps/village.json: field "id" must match the file name (expected "village")
```

### 4.2 `legend` and `tiles`

`legend` is an object whose **keys are exactly one Unicode code point** used in
the `tiles` strings. Every entry is an object:

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `glyph` | string | no | the legend key | exactly one terminal cell; drawn |
| `solid` | boolean | no | `false` | true = blocks movement |
| `name` | string | no | `""` | informational |
| `fg` | string | no | none | `#rgb`/`#rrggbb` foreground colour (1.1) |
| `bg` | string | no | none | `#rgb`/`#rrggbb` background colour (1.1) |

`tiles` rules:

* 1..256 rows, each 1..256 code points;
* all rows have the same number of **code points**;
* every character used in the rows must have a legend entry;
* the drawn glyph may differ from the legend key but must render one cell wide.

```json
"legend": {
  "#": { "glyph": "#", "solid": true, "name": "Wall" },
  ".": { "glyph": ".", "solid": false, "name": "Floor", "fg": "#707080" },
  ",": { "glyph": "'", "solid": false, "name": "Grass", "fg": "#60c060" },
  "~": { "glyph": "~", "solid": true, "name": "Water", "fg": "#4080ff", "bg": "#001030" }
},
"tiles": [
  "######",
  "#....#",
  "#..,.#",
  "######"
]
```

### 4.3 `exits`

An exit is a walkable tile that teleports the player when stepped onto.

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `x`, `y` | integer | **yes** | — | `0..255`, in bounds, walkable |
| `to` | string | **yes** | — | target map id (slug) |
| `tx`, `ty` | integer | **yes** | — | target in bounds and walkable |
| `facing` | string | no | `"down"` | facing after arrival |

Validation: no two exits/triggers share a tile; the target map must exist; the
target tile must be in bounds and walkable.

Walking onto an exit runs the target map's `on_enter` hook and then any
`"mode": "enter"` trigger on the arrival tile. A script `warp` does **not** run
`on_enter` (see [script-reference.md](script-reference.md#warp)).

### 4.4 `npcs`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique in this map |
| `name` | string | **yes** | — | non-empty |
| `glyph` | string | no | `"?"` | one terminal cell |
| `color` | string | no | none | `#rgb`/`#rrggbb` (1.1) |
| `x`, `y` | integer | **yes** | — | `0..255`, in bounds, walkable tile |
| `facing` | string | no | `"down"` | visual only |
| `solid` | boolean | no | `true` | solid NPCs block movement |
| `script` | string | no | — | `scripts/...gfs`; must exist if set |

Rules: the NPC tile must be walkable; two NPCs may not share a tile; NPCs,
exits and triggers cannot share tiles; the start position may not contain an
NPC. Confirm while facing an adjacent solid NPC (or standing on a non-solid
one) runs its script; NPCs without a script show a toast.

### 4.5 `triggers`

| Field | Type | Required | Default | Constraints |
| --- | --- | --- | --- | --- |
| `id` | string | **yes** | — | slug, unique in this map |
| `x`, `y` | integer | **yes** | — | `0..255`, in bounds, walkable |
| `mode` | string | no | `"enter"` | `enter` or `interact` |
| `once` | boolean | no | `false` | fire at most once per save |
| `script` | string | **yes** | — | `scripts/...gfs`; must exist |

`enter` fires automatically when the player steps onto the tile; `interact`
fires on Confirm while standing on the tile (an NPC interaction takes priority).
With `once: true` the engine records the trigger as fired **before** running the
script and stores it in the save, so it will not fire again. A trigger may not
share a tile with an exit, another trigger or an NPC.

### 4.6 `on_enter`

Runs whenever the map becomes active through normal movement: on a new game on
the start map, or when walking onto an exit that targets this map. It does
**not** run for a script `warp` and does not run when a save is loaded. Use a
flag guard for one-time intros.

## 5. Validation pipeline

The engine validates before any content runs. There are two stages:

1. **Package validation** (`Package::load`): ZIP structure, strict JSON, unknown
   fields, manifest schema, map schema, WAV headers, every cross-reference
   (maps, scripts, items, enemies, skills, classes, actors, party, encounters,
   achievements, music, starting equipment, AI skill ids), start position.
2. **Script compilation** (`compile_all`): every `.gfs` in the package is
   compiled, whether referenced or not. This checks syntax, known commands,
   balanced blocks, labels/choice targets, expression syntax and known variable
   names, and permission declarations.

`--check` runs both stages and prints a report; exit codes: `0` pass, `1`
validation/load failure, `2` usage error.

```text
$ glyphforge --check games/emberfall.zip
GlyphForge 1.1.1 scenario check
  package  : games/emberfall.zip
  id       : emberfall
  title    : Emberfall
  version  : 1.1.1
  language : en
  maps     : 3
  scripts  : 10
  music    : 5
  items    : 8
  enemies  : 3
  skills   : 9
  classes  : 2
  actors   : 1
  achieves : 4
  encounters: 2
  perms    : DANGEROUS (exec or file access requested)
  compiled : 10 programs
OK
```

Important behaviours:

* **Unknown fields are errors** at every level (manifest, start, player, item,
  enemy, AI rule, drop, skill, class, achievement, actor, encounter, music,
  permissions, `ui`, palette role, map, legend entry, exit, NPC, trigger).
* **Strict JSON**: no comments, no trailing commas, no duplicate keys, no
  `NaN`/`Infinity`, at most 256 levels of nesting. A UTF-8 BOM is allowed.
* **All scripts compile**, including unused ones.
* A package with zero usable maps fails.
* A `--check` report begins with `CHECK FAILED` (package stage) or
  `SCRIPT CHECK FAILED` (script stage, after the package summary).

Common validation messages:

| Message | Cause |
| --- | --- |
| `field "id" must be a slug` | uppercase or other non-slug characters |
| `unknown field "x"` | typo or a field the engine does not know |
| `player references unknown class "rogue"` | `player.class` not defined |
| `skill "cleave" references unknown skill "missing"` | bad `requires` |
| `achievement "boar_slayer" has unknown parent "nope"` | bad `parent` |
| `encounter warden references unknown enemy "wisp"` | bad encounter list |
| `starting equipment weapon must be a weapon item` | slot/item kind mismatch |
| `equipment item "wand" cannot have an "amount"` | equipment has `amount > 0` |
| `enemies[0].ai[1]: field "target" must be nearest, weakest, random or self` | bad AI target |
| `ui: unknown ui palette role "goldx"` | role not in the allowed list |
| `ui: field "title_art" supports at most 12 lines` | too much title art |
| `field "language" is too long` | over 16 bytes |
| `terrain may only contain '#' and '.'` | invalid encounter terrain |

## 6. Items, inventory and equipment

The engine tracks an inventory of item id → count (`0..9999`); `give` adds (cap
9999), `take` removes (clamped at 0, entry disappears). The inventory screen
(`E`) lists held items in manifest order. `heal`/`mana` items are usable in the
field and in battle; `key` items are listed with their description but are not
usable. Weapon/armor/accessory items are equipped rather than consumed; their
stat bonuses and granted skills apply while equipped. Details and the exact
equip/unequip rules are in [inventory.md](inventory.md).

`game.json` item `price` is informational; shops are scripted (see
[cookbook.md](cookbook.md)).

## 7. Music and WAV requirements

Each file referenced by the `music` table must be a **RIFF/WAVE PCM** file:

* `RIFF`/`WAVE` header and a valid `RIFF` size;
* a `fmt ` chunk of at least 16 bytes with audio format `1` (PCM);
* 1 or 2 channels;
* sample rate > 0;
* 8-bit or 16-bit samples;
* a non-empty `data` chunk;
* file size ≤ 16 MiB.

Any sample rate is accepted; the demos use 22050 Hz, 16-bit mono. Looping
quality is an author concern: the engine loops the file as given. At playback
time a missing audio device/backend is not fatal — the game continues silently.
Windows uses `winmm`; POSIX tries `ffplay`, `mpv`, then `aplay`/`paplay`.

## 8. Dangerous permissions in the format

`permissions.exec` and `permissions.files` are declarations that the compiler
cross-checks against the scripts:

* any `exec` requires `permissions.exec: true`;
* any `read_file` requires `files` of `"read"` or `"write"`;
* any `write_file` requires `files: "write"`.

Declaring permissions that are never used is legal. The runtime trust decision
is separate from the declaration; see [security.md](security.md).

## 9. Saves, profiles and configuration

### 9.1 File layout

Save data lives under `saves/` (relative to the engine's working directory) or
under `--saves DIR`:

```text
saves/
  config.json                  global preferences (theme, UI language)
  <game-id>/
    meta.json                  {"last_slot": N}
    slot1.json  slot2.json  slot3.json
  profiles/<game-id>.json      persistent per-scenario profile
```

Slots are 1–3 per scenario id; files are written atomically (temp + replace).
Saving is only possible during exploration (pause menu → Save); the engine
refuses to save while a script/dialogue/choice/wait/battle/output is active.
`--saves DIR` isolates everything, including profiles.

### 9.2 Save file schema (format 1, 1.1)

A 1.1 save slot adds `progression` and `party`; the rest is unchanged from 1.0.
Example (the engine writes 2-space indented JSON):

```json
{
  "format": 1,
  "game_id": "docs_demo",
  "game_version": "1.1.1",
  "saved_at": "2026-11-30T12:34:56Z",
  "location": "Ashen Field",
  "level": 2,
  "playtime_ms": 21000,
  "map": "field",
  "x": 2,
  "y": 2,
  "facing": "up",
  "player": {
    "name": "Tester",
    "level": 2,
    "hp": 83,
    "max_hp": 83,
    "mp": 22,
    "max_mp": 22,
    "atk": 16,
    "def": 9,
    "speed": 7,
    "gold": 30,
    "xp": 0
  },
  "progression": {
    "class": "warrior",
    "skill_points": 1,
    "learned_skills": ["cleave", "slash"],
    "equipment": { "weapon": "rusty_sword" }
  },
  "party": [],
  "inventory": [ { "item": "potion", "count": 1 } ],
  "flags": [ { "key": "intro_seen", "value": true } ],
  "fired_triggers": [ "field/cache" ]
}
```

Notes:

* `fired_triggers` entries are `<map-id>/<trigger-id>`; `flags` values may be
  numbers, booleans or strings.
* `player.max_hp`/`max_mp`/`atk`/`def`/`speed` are informational snapshots: on
  load the engine **re-derives** them from the manifest, class, level,
  equipment and learned passive skills, then restores `name`, `level`, `hp`,
  `mp`, `gold`, `xp` and clamps HP/MP. Hand-editing max stats has no effect.
* Loading validates: `game_id` must match; `game_version` must match when both
  the save and the current manifest have a non-empty version; the map must exist
  and the position be walkable; the class, learned skills, equipment slots and
  items, party actors and inventory item ids must all exist in the current
  package. A save from a different scenario/version is rejected with a toast.
* `var.*` variables and in-progress script/battle state are **not** saved.
* `battle.result`, `exec.exit`, `fs.ok` are session values, not saved.

### 9.3 Profile file

`saves/profiles/<game-id>.json` survives New Game and save deletion. It is
created/updated on new game, achievement unlock, battle end, save and exit:

```json
{
  "playthroughs": 3,
  "total_playtime_ms": 184000,
  "steps": 412,
  "battles_won": 4,
  "battles_lost": 1,
  "battles_fled": 2,
  "items_used": 6,
  "deaths": 1,
  "achievements": [ "first_steps", "boar_slayer" ]
}
```

Missing/corrupt files load as a fresh profile; all counters are clamped to be
non-negative. The Statistics screen (pause menu → Statistics) shows this data
plus the current session's playtime/steps. See [progression.md](progression.md).

### 9.4 `saves/config.json`

```json
{ "theme": "dark", "language": "en" }
```

Shared by all scenarios; written when the player toggles the theme, picks a UI
language, or exits a session. `--theme` overrides the theme for that run.

## 10. A complete minimal 1.1 package

The following three files were packed with `glyphforge --pack` and accepted by
`glyphforge --check` on 1.1.1. They use a class, a skill, an achievement, an AI
enemy and an encounter with terrain.

`game.json`:

```json
{
  "format": 1,
  "id": "mini_demo",
  "title": "Mini Demo",
  "language": "en",
  "theme": "dark",
  "start": { "map": "room", "x": 2, "y": 2, "facing": "down" },
  "player": {
    "name": "Hero",
    "hp": 40,
    "atk": 6,
    "def": 2,
    "gold": 5,
    "speed": 5,
    "class": "warrior",
    "skill_points": 1,
    "skills": [],
    "equipment": { "weapon": "rusty_sword" },
    "items": { "potion": 1 }
  },
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 20 },
    { "id": "rusty_sword", "name": "Rusty Sword", "glyph": "/", "kind": "weapon", "bonus_atk": 2 }
  ],
  "skills": [
    { "id": "slash", "name": "Slash", "kind": "active", "target": "enemy",
      "shape": "single", "range": 1, "power": 3, "cost": 1 }
  ],
  "classes": [
    { "id": "warrior", "name": "Warrior", "glyph": "W", "bonus_hp": 10,
      "bonus_atk": 2, "move": 3, "range": 1, "skills": ["slash"] }
  ],
  "achievements": [
    { "id": "first_win", "name": "First Win", "description": "Win a battle." }
  ],
  "enemies": [
    { "id": "slime", "name": "Slime", "glyph": "s", "hp": 10, "atk": 2,
      "def": 0, "speed": 3, "xp": 2, "gold": 1,
      "ai": [
        { "when": "distance > 1", "action": "move", "target": "nearest" },
        { "action": "attack", "target": "nearest" }
      ] }
  ],
  "encounters": [
    { "id": "slime_fight", "name": "Slime Fight", "enemies": ["slime"],
      "terrain": ["........", "..#.....", "........", "........"] }
  ],
  "ui": {
    "borders": "single",
    "map_frame": "single",
    "title_art": [" MINI DEMO "]
  },
  "permissions": { "exec": false, "files": "none" }
}
```

`maps/room.json`:

```json
{
  "format": 1,
  "id": "room",
  "name": "Small Room",
  "legend": {
    "#": { "glyph": "#", "solid": true, "name": "Wall" },
    ".": { "glyph": ".", "solid": false, "name": "Floor" }
  },
  "tiles": [
    "##########",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "##########"
  ],
  "npcs": [
    { "id": "guide", "name": "Guide", "glyph": "G", "x": 3, "y": 3,
      "script": "scripts/guide.gfs" }
  ]
}
```

`scripts/guide.gfs`:

```gfs
say "Guide" "Welcome to the mini demo."
battle slime_fight
if battle.result == "win"
    achievement first_win
    notify "You won in {battle.rounds} rounds."
end
say "Guide" "Goodbye."
```

Next: [script-reference.md](script-reference.md) for the language that brings
these maps to life, and [combat.md](combat.md) for the tactical battle system.
