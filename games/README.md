# GlyphForge demo scenarios

This folder contains two complete, playable 1.1 scenario source trees and the
packed `.zip` packages the engine loads:

| Package | Source | Theme | Contents |
| --- | --- | --- | --- |
| `emberfall.zip` | `emberfall/` | dark | 3 maps, 5 NPCs, a full quest, 2 classes, a 9-skill tree, 8 items (3 equipment slots), a 4-node achievement tree, a recruitable actor, 2 tactical encounters, `exec` demo, 5 music tracks |
| `tutorial.zip` | `tutorial/` | light | 1 map, 1 NPC, 1 class, 2 skills, 3 items, a 3-node achievement tree, a 2-enemy tactical encounter, the guided lesson and ending |

Both packages are self-contained: `game.json`, `maps/*.json`,
`scripts/*.gfs` and `music/*.wav`. The scenario sources are what you edit; the
zips are build products committed for convenience. Pack them with the engine
(see [Rebuilding](#rebuilding)); Python is not part of the workflow anymore.

## What the demos showcase in 1.1

* **Color** — every map defines `fg`/`bg` per legend tile, NPCs/items/enemies
  have colors, and both manifests define a full `ui.palette` (including the
  range/area/grid roles used by the battle screen). Emberfall is a dark ash
  palette with double borders, a map frame and custom `title_art`; the tutorial
  is a bright garden palette with single borders.
* **Classes + skill tree** — Emberfall has two class-select choices
  (`warrior`, `mage`); the tutorial has one starter class. Skills carry
  `kind`, `target`, `shape` (single/radius/line/cross), range/area/power/mp/
  cooldown/level/cost and tree prerequisites.
* **Equipment** — `weapon` / `armor` / `accessory` items with stat bonuses;
  the player starts with a weapon equipped, scripts grant/equip more, and the
  shop uses the same `equip` command.
* **Achievements** — a tree with a root, children and a hidden node, unlocked
  by `achievement <id>` in scripts and shown on the `Y` screen.
* **Party** — Emberfall's mage `lyra` joins with `join lyra` before the boss,
  turning that fight into a 3-versus-3 tactical battle.
* **Tactical battles** — script `battle <encounter-id>` starts a many-vs-many
  grid fight with terrain, initiative, movement, ranges, skills, items,
  defend/flee and custom JSON AI per enemy.
* **Custom UI** — `borders`, `map_frame`, `dialogue_position`, HUD/hints/
  playtime toggles, `cursor_glyph`, `title_art` and the palette all come from
  the manifest, plus mouse hover/click movement in explore mode.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys / `WASD` | move, move the cursor in menus and battles |
| `Enter` / `Space` | confirm, talk, advance dialogue, confirm battle actions |
| `Esc` | pause menu / cancel / skip battle movement |
| `E` | inventory and equipment (Confirm uses a potion or equips/unequips) |
| `K` | skill tree (Confirm spends skill points on a learnable skill) |
| `Y` | achievement tree |
| `T` | toggle the dark/light theme |
| `PageUp` / `PageDown` | scroll long lists |
| Mouse | hover a map tile to highlight it, click to auto-walk there (BFS) |

Battle controls: your unit starts in the movement phase — arrows move the
cursor, `Enter` walks to the cursor or skips movement when the cursor is on
your unit. Then the action menu opens (Attack is the default; use
Up/Down to pick Skills, Items, Defend or Leave), `Enter` confirms a target,
`Esc` steps back. Enemy units act automatically after a short delay.

## Emberfall — "A small tale of ashes"

A short 10–20 minute RPG demo with a beginning, a quest, a boss and an ending.
`theme` is `dark`; the palette paints ash-brown borders, gold titles, green
NPCs, red enemies and blue MP. `language` is `en`.

### Classes and starting skills

Both classes are offered on the class-select screen after **New Game**
(Warrior is the first entry):

| Class | Glyph / color | Bonus over base | Per level | Move / Range | Starting skill |
| --- | --- | --- | --- | --- | --- |
| `warrior` | `W` `#e0a050` | HP +15, ATK +4, DEF +3, SPD +1 | HP +8, MP +2, ATK +2, DEF +2 | 4 / 1 | `slash` |
| `mage` | `M` `#80a0ff` | MP +15, ATK +1, SPD +2 | HP +4, MP +6, ATK +2, DEF +1, SPD +1 | 3 / 3 | `firebolt` |

The player starts at level 1 with base HP 60, MP 20, ATK 8, DEF 4, SPD 5,
30 gold, 2 potions, **1 skill point**, and the `rusty_sword` equipped. Elder
Maeve grants a second skill point when the quest is accepted.

### Skill tree (all `game.json` skill ids)

| Skill | Kind / target / shape | Cost | Level | Requires | Effect |
| --- | --- | --- | --- | --- | --- |
| `slash` | active / enemy / single | 1 | 1 | — | power 4, range 1, no MP |
| `cleave` | active / enemy / radius 1 | 1 | 1 | `slash` | power 3, range 1, 4 MP, cooldown 1 — hits a cluster |
| `toughness` | passive / self | 1 | 1 | `slash` | +10 max HP, +2 DEF |
| `firebolt` | active / enemy / single | 1 | 1 | — | power 6, range 3, 3 MP |
| `mend` | active / ally / single | 1 | 1 | `firebolt` | heals 12, range 3, 5 MP, cooldown 1 |
| `ember_lance` | active / enemy / line | 2 | 2 | `firebolt` | power 5, range 3, area 1, 6 MP, cooldown 2 |
| `cinder_cross` | active / tile / cross | 1 | 2 | `firebolt` | power 3, range 3, cross radius 1, 6 MP, cooldown 2 |
| `spark` | active / enemy / single | — | 1 | — | Cinder Wisp attack, power 3, range 2, 1 MP |
| `ash_nova` | active / enemy / radius 1 | — | 1 | — | Warden attack, power 3, range 1, 3 MP |

`spark` and `ash_nova` are enemy skills; the other seven appear on the `K`
screen as learnable/locked nodes (class skills are learned automatically).
Between them the tree covers every target kind (`enemy`, `ally`, `self`,
`tile`) and every shape (`single`, `radius`, `line`, `cross`).

### Items and equipment

| Item id | Kind | Effect / bonus | Price |
| --- | --- | --- | --- |
| `potion` | heal | +25 HP | 20 |
| `greater_potion` | heal | +50 HP | 45 |
| `mana_draught` | mana | +15 MP | 25 |
| `ember_shard` | key | quest item | — |
| `rusty_sword` | weapon | +2 ATK (starting weapon, equipped) | 25 |
| `iron_sword` | weapon | +4 ATK (sold by Dell) | 45 |
| `ash_cloak` | armor | +2 DEF, +5 max HP (hidden forest cache) | 40 |
| `ember_amulet` | accessory | +5 max MP, +1 SPD (Warden's keepsake) | 60 |

Scripts equip items with `equip <id>` (`unequip <slot>` also exists). In the
`E` screen Confirm equips/unequips the selected equipment, or uses a
consumable.

### Achievement tree

| Id | Parent | Hidden | Unlocked by |
| --- | --- | --- | --- |
| `first_steps` "First Steps" | — (root) | no | `scripts/village_enter.gfs` on first arrival |
| `boar_slayer` "Boar Slayer" | `first_steps` | no | winning `boar_ambush` in `scripts/forest_battle.gfs` |
| `warden_felled` "Warden Felled" | `first_steps` | no | winning `warden_fight` in `scripts/ruins_boss.gfs` |
| `ash_walker` "Ash Walker" | `first_steps` | yes | the hidden cache trigger `scripts/forest_cache.gfs` |

### Party actor

`lyra` — **Lyra**, glyph `L`, color `#80c0ff`, class `mage`, level 1,
HP 26 / MP 20 / ATK 3 / DEF 1 / SPD 8, skills `firebolt` + `mend`,
description "A young Emberfall mage who followed the ash trail north."
The `ruins_boss.gfs` script calls `join lyra`, so she is in the party for the
Warden fight (and stays in the save afterwards).

### Tactical encounters

| Encounter id | Name | Enemies | Terrain | Flee / escape distance |
| --- | --- | --- | --- | --- |
| `boar_ambush` | Ashen Ambush | `boar` | 14×8, four pillar blocks | yes / 7 |
| `warden_fight` | The Warden | `warden`, `wisp`, `wisp` | 14×8, four pillar blocks | yes / 8 |

Enemy stats and custom AI rules (`when` expressions use `self.hp_pct`,
`distance`, etc.):

| Enemy id | HP / MP / ATK / DEF / SPD / MOVE / RANGE | Skills | AI rules |
| --- | --- | --- | --- |
| `boar` | 34 / 0 / 6 / 3 / 4 / 3 / 1 | — | `distance > 1` → move nearest; attack nearest |
| `warden` | 40 / 9 / 9 / 3 / 4 / 3 / 1 | `ash_nova` | `distance > 1` → move nearest; `self.hp_pct < 50` → skill `ash_nova` on nearest; attack nearest |
| `wisp` | 10 / 5 / 3 / 1 / 6 / 3 / 2 | `spark` | `self.hp_pct < 30` → flee; `distance > 2` → move nearest; skill `spark` on weakest; attack nearest |

Scripts start them with `battle boar_ambush` / `battle warden_fight`. The battle
result is in `battle.result` (`win` / `defeat` / `flee`); defeat warps the party
home and heals, flee returns to the map — the quest stays completable.

### Quest walkthrough

1. **Village (start at 12,9, facing up).** `New Game` opens the class-select
   screen; pick Warrior or Mage. `scripts/village_enter.gfs` (map `on_enter`,
   guarded by `flag.intro_seen`) tells the story, unlocks `first_steps` and
   teaches the controls.
2. **Talk to Elder Maeve (10,5).** She explains that the Warden stole the Ember
   Shard. A choice offers *accept* / *decline*; accepting sets
   `flag.quest_started`, opens the pass gate (`flag.gate_open`), gives a potion,
   10 gold and a skill point.
3. **Optional village errands.** Merchant Dell (15,5) is a script-authored
   shop (`if gold >= 45`: Iron Sword 45g, or a potion for 20g; buying the sword
   equips it). Villager Rowan (14,9) comments on the ash. The Gate Guard (11,2)
   explains the gate. The Oracle (8,8) demonstrates the dangerous-but-sandboxed
   `exec` permission.
4. **North gate (12,0).** The trigger checks
   `flag.quest_started and flag.gate_open` and warps to the Ashen Woods at
   (8,12); before the quest it only hints that Elder Maeve can open it.
5. **Ashen Woods.** The hidden cache at (4,6) is a one-time pickup: a Greater
   Potion, the `ash_cloak` (auto-equipped) and the hidden `ash_walker`
   achievement. Walking north crosses the one-time `boar_ambush` trigger at
   (8,9). Losing warps the player back to the village and heals them; the one-time
   ambush does not repeat, but the quest can still be continued.
6. **Sunken Ruins.** The north forest exit (8,0) leads to the ruins entrance
   (10,13). The processional way leads up to the Warden at (10,4): Lyra joins
   the party with `join lyra`, then `warden_fight` starts a 3-versus-3 battle.
   Winning gives `ember_shard` + `ember_amulet` (auto-equipped), sets
   `flag.warden_defeated` / `flag.ember_shard_taken` and unlocks
   `warden_felled`. A defeat warps home and heals; the boss trigger repeats.
7. **Return to Elder Maeve.** She takes the shard, pays 50 gold and 2 Greater
   Potions, sets `flag.quest_done`, switches to the title music and calls
   `end_game` with a closing message.

Coordinates (all on-foot):

| Map | Size | Notes |
| --- | --- | --- |
| `village` | 25×13 | start (12,9); elder (10,5); merchant (15,5); guard (11,2); oracle (8,8); rowan (14,9); gate trigger (12,0) → forest (8,12) |
| `forest` | 25×15 | warp-in (8,12); boar trigger (8,9) once; hidden cache trigger (4,6) once; exit (8,14) → village (12,1); exit (8,0) → ruins (10,13) |
| `ruins` | 21×15 | warp-in (10,13); Warden trigger (10,4); exit (10,14) → forest (8,1) |

### Battle tips

* Press `Enter` on your own tile to skip movement when a target is already in
  reach — the first battle round starts with the boar one tile away.
* The action menu remembers `Attack` as the default; `Down` reaches Skills,
  Items, Defend and Leave.
* `Defend` halves incoming damage until your next turn; `Leave` succeeds
  automatically when every living party member is farther than
  `escape_distance` from every living enemy, otherwise it is a 50% roll.
* Many-vs-many: enemy and party turns are resolved in descending speed order;
  Lyra (SPD 10) acts before the Warrior and before the wisps.
* Fighters want `cleave` (radius 1) when enemies cluster; mages want `firebolt`
  at range and `mend` on wounded allies. Skill points come from level-ups,
  Elder Maeve's reward and script milestones.
* Equipment matters: the Ash Cloak (+2 DEF, +5 HP) and Ember Amulet (+5 MP,
  +1 SPD) are free quest rewards; the Iron Sword is a shop upgrade.

### Dangerous permissions

`game.json` declares `"permissions": { "exec": true }` because the Oracle runs
`exec "echo Hello from Emberfall!"` (portable: `echo` exists in `cmd.exe` and
`/bin/sh`). The engine asks for consent at load. If the player denies it,
`exec.exit` becomes `-1` and the Oracle's script takes its harmless fallback
branch — nothing else in the scenario depends on the shell.

### Music

| Name | File | Mood |
| --- | --- | --- |
| `title` | `music/title.wav` | sombre D natural minor |
| `village` | `music/village.wav` | warm C major waltz |
| `forest` | `music/forest.wav` | mysterious A dorian |
| `ruins` | `music/ruins.wav` | ominous D harmonic minor |
| `battle` | `music/battle.wav` | driving E minor |

## Tutorial — "First Steps"

`theme` is `light` (a bright garden palette: dark ink on a cream panel, green
lawn, warm path). The single grass map teaches one of each core authoring
feature, and its scripts are written as commented examples:

* `scripts/garden_enter.gfs` — an `on_enter` intro guarded by `flag.intro_seen`;
  teaches arrow keys, mouse click-to-walk, `E`/`K`/`Y`, unlocks `first_steps`;
* `scripts/guide.gfs` — one NPC, a dialogue choice, battle hints, and
  `end_game` after the slimes are beaten;
* `scripts/grass_battle.gfs` — the repeatable `slime_pair` tactical encounter
  (two enemies with AI) with `battle.result` handling; winning unlocks
  `slime_whisperer` and grants a potion;
* `scripts/flowerbed.gfs` — a one-time pickup: the `sun_hat` armor (equipped
  with `equip sun_hat`) and the `flower_picker` achievement.

Tutorial content ids:

| Kind | Ids |
| --- | --- |
| class | `gardener` (glyph `G`, `#207020`; HP +5, MP +10, ATK +1, DEF +2, SPD +1; move 3, range 2; starts with `thorn`) |
| skills | `thorn` (active enemy single, range 2, power 3, 1 MP), `heal_leaf` (active self heal 10, 4 MP, cooldown 1, requires `thorn`) |
| items | `potion` (+25 HP), `wooden_trowel` (weapon +1 ATK, starting and equipped), `sun_hat` (armor +1 DEF) |
| achievements | `first_steps` (root), `flower_picker`, `slime_whisperer` (both children) |
| enemy | `slime`: HP 12 / ATK 3 / DEF 1 / SPD 3 / move 3 / range 1, AI `distance > 1` → move nearest, else attack nearest |
| encounter | `slime_pair` — two `slime`s, 14×8 open garden grid, flee allowed, escape distance 7 |

Start at (4,6); the Guide stands at (6,4), the tall-grass battle trigger at
(4,2) and the one-time flowerbed pickup at (10,5). The lesson flow is:
intro → Guide → choice → tall grass → `slime_pair` battle → back to Guide →
`end_game`.

## Replays (headless verification)

The engine can replay scripted input and print a machine-readable final
snapshot. The committed replays live in `tests/replay/`:

```sh
# Emberfall: full quest -> title screen, flags.quest_done=true
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --seed 7 --trust

# Tutorial: full lesson -> title screen, flags.slime_beaten=true
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3

# Oracle exec demo: with --trust exec.exit is 0; without it exec.exit is -1 and
# the script takes its fallback branch (both end in the explore state)
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7 --trust
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7

# Optional UI tour: class select, inventory/equipment, skill tree, achievements
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\ui_tour_emberfall.txt --seed 7
```

Replay files take one action per line (`up`, `down`, `left`, `right`,
`confirm`, `cancel`, `menu`, `pageup`, `pagedown`, `theme`, `inventory`,
`skills`, `achievements`); lines starting with `#` are comments. Add `--frames`
to print a plain-text frame after every step when debugging (it is not needed
for the checks above).

## Rebuilding

From the repository root, using the engine only (no Python):

```sh
# Linux/macOS
./build/glyphforge --pack games/emberfall
./build/glyphforge --pack games/tutorial
./build/glyphforge --check games/emberfall.zip
./build/glyphforge --check games/tutorial.zip
```

```bat
REM Windows
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
```

`--pack <source-dir>` validates the source tree (strict JSON, map rectangles
and legends, entity placement/references, script compilation, WAV headers,
dangerous-permission declarations), builds a deterministic ZIP next to the
source directory (`games/emberfall.zip`, `games/tutorial.zip`) and prints the
file count. Pass `--out <file.zip>` to write elsewhere. `--check` validates a
packed `.zip` the same way the engine validates it at runtime.

The committed `.zip` sizes for 1.1.0 are roughly 1.29 MiB (`emberfall.zip`)
and 270 KiB (`tutorial.zip`); the WAV music dominates both.
