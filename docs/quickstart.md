# Quickstart: build, run and author your first 1.1 scenario

This page takes you from an empty checkout to a playable 1.1 scenario in about
fifteen minutes: a class, a skill, a starting weapon, an achievement tree, a
colored UI and a two-enemy tactical encounter with custom AI. The complete
source of the example is shown below and is known to pack with
`glyphforge --pack`, pass `glyphforge --check`, and play to its ending under
`--replay`.

If you have never played GlyphForge, run the bundled demos first (step 2); the
tutorial teaches the interface in five minutes.

## 0. What you need

* A C++23 compiler. **g++ is the supported compiler** (built and tested with
  g++ 16.2 from MinGW-w64 on Windows; recent g++ on Linux/macOS also works).
  MSVC is not tested.
* A real interactive terminal (64×20 minimum, 100×30 recommended) to play in.
  The headless commands `--check`, `--pack`, `--replay` and `--frames` work in
  any shell or CI job.
* On Windows, MinGW `windres` if you want the icon/version resources and the
  installer. Building the engine itself only needs g++.
* **No Python.** The 1.1 workflow packs and validates scenarios with the engine.

## 1. Build the engine

### Windows (PowerShell)

```powershell
cd GlyphForge
.\build.ps1                 # builds build\glyphforge.exe
.\build.ps1 -Tests          # builds and runs the unit tests
```

`build.bat` is an equivalent batch-file build (`build.bat tests` builds and
runs the tests). Both compile the icon/VERSIONINFO resources with `windres` and
link `g++ -std=c++23 -O2 -Wall -Wextra ... -Isrc ... -lwinmm`.

### POSIX

```sh
cd GlyphForge
./build.sh                  # builds build/glyphforge
./build.sh tests            # builds and runs the unit tests
```

`./build.sh` does not need `windres` (resources are Windows-only).

### CMake / Make (portable alternatives)

```sh
cmake -S . -B build-release && cmake --build build-release
ctest --test-dir build-release --output-on-failure

# or
make            # build/glyphforge
make tests      # build and run build/glyphforge_tests
```

For the complete direct `g++` command (including the resource object on
Windows), see the root [`README.md`](../README.md#direct-g-command-windows-powershell).

Confirm the build:

```powershell
.\build\glyphforge.exe --version
# GlyphForge 1.1.1 (C++23)
.\build\glyphforge.exe --help
```

## 2. Run the demos

The repository ships two complete packages. Validate them first — `--check`
needs no terminal and exits `0` on success:

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
```

```text
GlyphForge 1.1.1 scenario check
  package  : games\emberfall.zip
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

```powershell
.\build\glyphforge.exe --check games\tutorial.zip
```

Then play one:

```powershell
.\build\glyphforge.exe games\emberfall.zip
```

* **Movement**: arrow keys or `WASD` (or the mouse: hover to highlight, left
  click to auto-walk).
* **Confirm / interact**: `Enter` or `Space`. Face an NPC and press Confirm to
  talk.
* **`E`** opens the inventory/equipment screen; **`K`** the skill tree (spend
  skill points); **`Y`** the achievement tree; **`T`** toggles the monochrome
  dark/light theme; **`Esc`** opens the pause menu (which also has Inventory,
  Skills, Achievements, Statistics, Status, Save, Load, Theme, Language,
  Scenario Info and Quit to Title).
* Emberfall asks for consent to run the Oracle's shell command. Choose *Deny*
  and the scenario still plays — the Oracle takes its harmless fallback branch.
  With `--trust` the `exec` is allowed for that run.

The tutorial is the gentler introduction:

```powershell
.\build\glyphforge.exe games\tutorial.zip
```

You can also start the engine with **no arguments** to get the scenario picker,
which scans the current directory and `./games/` for `*.zip` files:

```powershell
.\build\glyphforge.exe
```

Picker keys: `Up`/`Down` select, `Enter` load, `L` cycle UI language,
`N` open Studio, `R` rescan, `Q`/`Esc` quit.

Saving is done from the pause menu (Esc → Save → slot 1–3) and writes under
`saves/<game-id>/` relative to the working directory (or `--saves DIR`).

## 3. Make a 1.1 scenario source tree

A scenario source tree is just a directory with `game.json`, `maps/`,
`scripts/` and (optionally) `music/`. For this walkthrough create a directory
called `emberwatch/` in the repository root.

### `emberwatch/game.json`

This manifest defines a single class (so New Game skips class selection), two
skills (one gated behind the other), a starting weapon, an achievement tree, a
dark palette with custom title art, and a two-enemy encounter with terrain and
per-enemy AI rules.

```json
{
  "format": 1,
  "id": "emberwatch",
  "title": "Emberwatch",
  "subtitle": "A quickstart in one room",
  "author": "Your Name",
  "version": "1.1.1",
  "description": "A minimal 1.1 scenario: one class, a skill, a starting weapon, an achievement tree, a colored UI and a two-enemy tactical encounter with custom AI.",
  "language": "en",
  "theme": "dark",
  "start": { "map": "hall", "x": 2, "y": 4, "facing": "right" },
  "player": {
    "name": "Warden",
    "glyph": "@",
    "level": 1,
    "hp": 30,
    "mp": 6,
    "atk": 7,
    "def": 3,
    "gold": 10,
    "xp": 0,
    "speed": 5,
    "class": "knight",
    "skill_points": 0,
    "skills": [],
    "equipment": { "weapon": "oak_sword" },
    "items": { "potion": 1 }
  },
  "items": [
    {
      "id": "potion",
      "name": "Potion",
      "glyph": "!",
      "color": "#ff8080",
      "description": "A bitter draught. Restores 20 HP.",
      "price": 15,
      "kind": "heal",
      "amount": 20
    },
    {
      "id": "oak_sword",
      "name": "Oak Sword",
      "glyph": "/",
      "color": "#c0a080",
      "description": "A practice blade. +2 attack while equipped.",
      "kind": "weapon",
      "bonus_atk": 2
    }
  ],
  "skills": [
    {
      "id": "smite",
      "name": "Smite",
      "glyph": "*",
      "color": "#ffd060",
      "description": "A heavy blow: +4 damage.",
      "kind": "active",
      "target": "enemy",
      "shape": "single",
      "range": 1,
      "area": 0,
      "power": 4,
      "mp": 0,
      "cooldown": 0,
      "level": 1,
      "cost": 1
    },
    {
      "id": "sweep",
      "name": "Sweep",
      "glyph": "@",
      "color": "#ff8040",
      "description": "Hits every foe around the target for 2 extra damage.",
      "kind": "active",
      "target": "enemy",
      "shape": "radius",
      "range": 1,
      "area": 1,
      "power": 2,
      "mp": 3,
      "cooldown": 1,
      "level": 1,
      "cost": 1,
      "requires": ["smite"]
    }
  ],
  "classes": [
    {
      "id": "knight",
      "name": "Knight",
      "glyph": "K",
      "color": "#e0a050",
      "description": "A steady Emberwatch blade.",
      "bonus_hp": 5,
      "bonus_mp": 0,
      "bonus_atk": 1,
      "bonus_def": 1,
      "bonus_speed": 0,
      "growth_hp": 6,
      "growth_mp": 2,
      "growth_atk": 2,
      "growth_def": 1,
      "growth_speed": 0,
      "move": 4,
      "range": 1,
      "skills": ["smite"]
    }
  ],
  "achievements": [
    {
      "id": "first_blood",
      "name": "First Blood",
      "glyph": "*",
      "color": "#ffd060",
      "description": "Win your first battle."
    },
    {
      "id": "goblin_bane",
      "name": "Goblin Bane",
      "glyph": "g",
      "color": "#ff8040",
      "description": "Clear the cellar goblins.",
      "parent": "first_blood"
    }
  ],
  "enemies": [
    {
      "id": "goblin",
      "name": "Cellar Goblin",
      "glyph": "g",
      "color": "#80c060",
      "hp": 10,
      "mp": 0,
      "atk": 3,
      "def": 0,
      "speed": 4,
      "move": 3,
      "range": 1,
      "xp": 5,
      "gold": 3,
      "ai": [
        { "when": "distance > 1", "action": "move", "target": "nearest" },
        { "action": "attack", "target": "nearest" }
      ],
      "drops": [{ "item": "potion", "chance": 0.25 }]
    }
  ],
  "encounters": [
    {
      "id": "goblin_pair",
      "name": "Cellar Goblins",
      "enemies": ["goblin", "goblin"],
      "allies": [],
      "can_flee": true,
      "escape_distance": 7,
      "terrain": [
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        ".............."
      ]
    }
  ],
  "music": {},
  "ui": {
    "borders": "double",
    "map_frame": "single",
    "dialogue_position": "bottom",
    "show_hud": true,
    "show_hints": true,
    "show_playtime": true,
    "cursor_glyph": "+",
    "title_art": [
      "  E M B E R W A T C H  ",
      " a quickstart scenario "
    ],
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
      "toast": "#c0ffff"
    }
  },
  "credits": "Built from docs/quickstart.md."
}
```

Only `format` (optional, defaults to 1), `id`, `title`, `start` and `player`
(with `name`, `hp`, `atk`, `def`) are required. Every other section is optional,
but every **unknown** field is a validation error, so watch the spelling.

Notes on the 1.1 fields used above:

* `player.class` selects the starting class; a class contributes **bonuses
  over the base stats** and a starting skill. Here `atk 7 + 1 class + 2 weapon =
  10`, `max_hp 30 + 5 = 35`.
* `skills[].requires` is the skill-tree prerequisite; `sweep` can only be
  learned after `smite`. `cost` is the skill-point price.
* `achievements[].parent` turns the list into a tree: `goblin_bane` only
  unlocks once `first_blood` is unlocked.
* `enemies[].ai` is an ordered rule list: each rule has an optional `when`
  expression (empty = always), an `action` (`attack`, `skill`, `move`, `flee`,
  `wait`) and a `target` (`nearest`, `weakest`, `random`, `self`).
* `encounters` groups enemies (and optionally `allies`) with terrain.
  `#` cells are solid; `escape_distance` controls fleeing/disengagement.
* `ui.palette` colors the whole UI. Any role can be omitted (it falls back to
  the monochrome theme); the full role list is in
  [`customization.md`](customization.md).

### `emberwatch/maps/hall.json`

A map is a grid of characters. `legend` says what each character means
(`solid` tiles block movement) and which glyph to draw, optionally with `fg` and
`bg` colors. Note that the NPC is **not** painted into `tiles`: the grid holds
terrain only, and the NPC is drawn on top of a walkable tile.

```json
{
  "format": 1,
  "id": "hall",
  "name": "Emberwatch Hall",
  "legend": {
    "#": { "glyph": "█", "solid": true, "name": "Stone wall", "fg": "#6a5a4a", "bg": "#16110c" },
    ".": { "glyph": "·", "solid": false, "name": "Flagstones", "fg": "#8a8070", "bg": "#12100e" }
  },
  "tiles": [
    "############",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "############"
  ],
  "exits": [],
  "npcs": [
    { "id": "keeper", "name": "Keeper", "glyph": "K", "color": "#a0ffa0",
      "x": 3, "y": 4, "facing": "left", "script": "scripts/keeper.gfs" }
  ],
  "triggers": []
}
```

The map `id` must exactly match the file name (`hall.json` → `"hall"`). The
player starts on `(2,4)` facing right, so the Keeper at `(3,4)` is directly in
front of you and Confirm immediately starts the conversation.

### `emberwatch/scripts/keeper.gfs`

```gfs
# scripts/keeper.gfs
# The only NPC in the quickstart. Accepting the request starts the tactical
# battle; the branches handle win, flee and defeat.

say "Keeper" "Goblins have been digging under the cellar again."
choice "Will you clear them out?"
    option "I will do it." -> fight
    option "Not today." -> decline
endchoice
jump decline

::fight
battle goblin_pair

if battle.result == "win"
    achievement first_blood
    achievement goblin_bane
    give potion 1
    notify "The keeper hands you a potion."
    end_game "The cellar is quiet.\n\nNow pack a scenario of your own:\n  glyphforge --pack <source-dir>"
elif battle.result == "flee"
    notify "You retreat up the cellar stairs."
else
    heal 999
    notify "The keeper drags you upstairs and patches you up."
end

::decline
say "Keeper" "The cellar door stays barred, then."
return
```

`{player.name}`, `{gold}` and arbitrary expressions can be embedded in `"..."`
text; `{{` and `}}` produce literal braces. `battle.result` is `"win"`,
`"flee"`, `"defeat"` or `""` before the first battle. Achievements are unlocked
in order because `goblin_bane` requires its parent `first_blood`.

Your tree now looks like this:

```text
emberwatch/
  game.json
  maps/hall.json
  scripts/keeper.gfs
```

## 4. Pack with the engine and validate

`glyphforge --pack <source-dir>` validates the source tree (including compiling
every script), builds the `.zip` and refuses to write on any error:

```powershell
.\build\glyphforge.exe --pack emberwatch
```

```text
Packed emberwatch (3 files) -> emberwatch.zip
```

The archive is written next to the directory (`emberwatch.zip`) unless `--out`
is given. Python is not involved. Now let the engine validate the finished
archive:

```powershell
.\build\glyphforge.exe --check emberwatch.zip
```

```text
GlyphForge 1.1.1 scenario check
  package  : emberwatch.zip
  id       : emberwatch
  title    : Emberwatch
  version  : 1.1.1
  language : en
  maps     : 1
  scripts  : 1
  music    : 0
  items    : 2
  enemies  : 1
  skills   : 2
  classes  : 1
  actors   : 0
  achieves : 2
  encounters: 1
  perms    : safe
  compiled : 1 programs
OK
```

The `skills : 2`, `achieves : 2`, `encounters : 1` lines confirm the 1.1 data was
parsed and cross-referenced. If anything is wrong, the output starts with
`CHECK FAILED` or `SCRIPT CHECK FAILED` and lists file/line errors — see
[`troubleshooting.md`](troubleshooting.md).

## 5. Play it

```powershell
.\build\glyphforge.exe emberwatch.zip
```

The engine opens on the title screen (your `title_art` replaces the default
logo). Choose **New Game**. Because the scenario defines exactly one class,
class selection is skipped and the game opens in the hall directly:

```text
   Emberwatch  ·  Emberwatch Hall  (2, 4)                    Warden Lv1 HP 35/35 MP 6/6 10G 0m 01s
┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
│                                                                                                  │
│                                           ████████████                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           █·@K·······█                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           ████████████                                           │
│                                                                                                  │
└──────────────────────────────────────────────────────────────────────────────────────────────────┘
```

Press **Enter** to talk to the Keeper, then **Enter** through the dialogue and
choose *"I will do it."* The tactical battle starts:

```text
 Battle: Cellar Goblins                                                                     Round 1
 ┌──────────────┐ ┌ Status ───────────────────────────────────────────────────────────────────────┐
 │              │ │Turn order: @ g g                                                              │
 │              │ │───────────────────────────────────────────────────────────────────────────────│
 │       g      │ │@ Warden 35/35 HP 6/6 MP                                                       │
 │      @g      │ │g Cellar Goblin 10/10 HP 0/0 MP                                                │
 │              │ │g Cellar Goblin 10/10 HP 0/0 MP                                                │
 │              │ │                                                                               │
 └──────────────┘ └───────────────────────────────────────────────────────────────────────────────┘
 ┌ Log ───────────────────────────────────────────────────────────────────────────────────────────┐
 │Cellar Goblins begins!                                                                          │
 │Warden's turn.                                                                                  │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 ┌ Action ────────────────────────────────────────────────────────────────────────────────────────┐
 │[ Attack ]  Skills   Items   Defend   Leave                                                     │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 Up/Down: choose  Enter: confirm  Esc: back
```

Battle flow for each of your units:

1. **Movement phase** — arrows move the cursor; `Enter` on your unit (or `Esc`)
   skips movement, `Enter` on a highlighted cell walks there first.
2. **Action menu** — `[ Attack ]`, Skills, Items, Defend, Leave. Up/Down
   selects, Enter confirms. Attack and enemy-killing blows end your turn.
3. **Targeting** — arrows pick a target cell, Enter confirms, Esc steps back.
   Range and AoE preview cells are highlighted.
4. Enemy units act automatically after a short pause.

Two attack turns clear the two goblins, then the script runs its win branch:
both achievements unlock, a potion is added, and `end_game` shows the ending
screen. Press Enter to return to the title.

While playing, try the 1.1 screens: **E** (inventory — the Oak Sword is
equipped, showing its +2 attack in the derived stats), **K** (skill tree —
`Smite` is learned from the class; `Sweep` is `[ ]` because it needs its `Smite`
prerequisite *and* one skill point, and this scenario has none yet), **Y**
(achievement tree — `Goblin Bane` is a child of `First Blood`) and **T**
(theme). Hover the map and click a floor tile to watch BFS auto-walk.

### Verify the whole flow headlessly

Put one action per line in a text file (`#` comments and blank lines are
ignored). This sequence is exactly what the interactive session above does:

```text
# emberwatch.replay - New Game, talk, accept, win the goblin fight, ending.
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
```

```powershell
.\build\glyphforge.exe emberwatch.zip --replay emberwatch.replay --seed 5 --frames
```

The final line is a JSON snapshot. The important fields:

```json
{"state":"ending", ...,
 "last_battle_rounds":2,
 "last_battle_result":"win",
 "ending":"The cellar is quiet.\n\nNow pack a scenario of your own:\n  glyphforge --pack <source-dir>",
 "inventory":{"oak_sword":1,"potion":3},
 "progression":{"class":"knight","skill_points":0,"learned_skills":["smite"],
                "equipment":{"weapon":"oak_sword"}},
 "profile":{"battles_won":1,"achievements":["first_blood","goblin_bane"], ...}}
```

`--frames` prints the rendered 100×30 screen before and after each action, which
is the fastest way to see the real layout, dialogue text and battle log without
a terminal. Use a scratch `--saves DIR` if you do not want the replay to touch
your real saves/profile. See
[`troubleshooting.md`](troubleshooting.md#debugging-with-replay-and-frames) for
the snapshot field list.

## 6. Where to go from here

You now have the whole loop: **edit source tree → `--pack` → `--check` →
play → `--replay`**. Natural next steps:

1. [scenario-format.md](scenario-format.md) — every manifest and map field, the
   ZIP contract, classes/skills/items/enemies/encounters/UI, permissions, saves.
2. [script-reference.md](script-reference.md) — every GFS command, expression,
   variable and error.
3. [combat.md](combat.md) — the tactical battle model, AI rules and controls.
4. [progression.md](progression.md) — classes, stat derivation, skill trees,
   achievements and profile statistics.
5. [inventory.md](inventory.md) — equipment slots and item use.
6. [customization.md](customization.md) — palette roles and UI options.
7. [cookbook.md](cookbook.md) — larger working recipes copied from the demos.
8. [security.md](security.md) — before you add `exec`, `read_file` or
   `write_file` to a scenario, and before you play someone else's.
9. [studio.md](studio.md) — author the same scenario with the in-app editor
   instead of a text editor.

Two useful habits:

* Run `--check` (or Studio F3) after every edit; it compiles **every** script in
  the package, not just reachable ones.
* Keep the demo sources (`games/emberfall/`, `games/tutorial/`) open as
  reference — they are small, commented and idiomatic.

## Verification note

The complete `emberwatch` package on this page was packed with
`glyphforge --pack`, accepted by `glyphforge --check` with the summary above,
and replayed with the 10-action file to the `ending` state shown
(`battle.result` `win`, 2 rounds, both achievements unlocked). The screens above
are real `--replay --frames` output, not mockups.
