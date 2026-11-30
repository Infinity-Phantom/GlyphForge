# Demo walkthrough: Emberfall and First Steps

GlyphForge 1.1 ships two complete, playable scenarios as source trees and as
packed `.zip` packages:

| Package | Source | Theme | Contents |
| --- | --- | --- | --- |
| `games/emberfall.zip` | `games/emberfall/` | dark | 3 maps, 5 NPCs, a full quest, 2 classes, a 9-skill tree, 8 items (3 equipment slots), a 4-node achievement tree, a recruitable party member, 2 tactical encounters (including a 3-vs-3 boss), an `exec` permission demo and 5 music tracks. |
| `games/tutorial.zip` | `games/tutorial/` | light | 1 map, 1 NPC, 1 class, 2 skills, 3 items, a 3-node achievement tree, a guided lesson and a 2-enemy tactical battle. |

Both packages are self-contained (`game.json`, `maps/*.json`, `scripts/*.gfs`,
`music/*.wav`). The sources are what you edit; the `.zip` files are build
products. Validate and repack them with the engine — no Python:

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip

# after editing the source trees:
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
```

`--check` on Emberfall reports `DANGEROUS (exec or file access requested)`
because of the Oracle demo; the tutorial is `safe`.

Run a demo:

```powershell
.\build\glyphforge.exe games\emberfall.zip     # the full game
.\build\glyphforge.exe games\tutorial.zip      # the guided lesson
```

The scenario picker (no argument) lists both from `./games/`.

The screens below are real `--frames` captures from the shipped packages
(100×30 canvas, trailing spaces trimmed, cropped to the interesting rows).

---

# Emberfall — "A small tale of ashes"

A 10–20 minute RPG demo with a beginning, a quest, two tactical fights and an
ending. `theme` is `dark` with a custom ash palette: brown-gray borders, gold
titles, green NPCs, red enemies, blue MP, a single map frame and 5 lines of
custom `title_art`.

## Classes

New Game opens the class-select screen (Emberfall defines two classes):

| Class | Glyph / color | Bonus over base | Per level | Move / Range | Starting skill |
| --- | --- | --- | --- | --- | --- |
| `warrior` | `W` `#e0a050` | HP +15, ATK +4, DEF +3, SPD +1 | HP +8, MP +2, ATK +2, DEF +2 | 4 / 1 | `slash` |
| `mage` | `M` `#80a0ff` | MP +15, ATK +1, SPD +2 | HP +4, MP +6, ATK +2, DEF +1, SPD +1 | 3 / 3 | `firebolt` |

```text
      ╔  CHOOSE YOUR CLASS  ═════════════════════════════════════════════════════════════════╗
      ║ W Warrior                      Warrior                                               ║
      ║ M Mage                         Level 1: HP 75  MP 20  ATK 12  DEF 7                  ║
      ║                                SPD 6   MOV 4   RNG 1                                 ║
      ║                                Bonuses: HP +15  MP +0  ATK +4  DEF +3  SPD +1        ║
      ║                                Per level: HP +8  MP +2  ATK +2  DEF +2  SPD +0       ║
      ║                                Starting skills: Slash                                ║
      ║                                Ash and iron. High health, heavy hits and a cleaving  ║
      ║                                strike that hits a whole cluster of foes.             ║
      ║ Up/Down select   Enter begin   Esc back                                              ║
      ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

The class-select preview shows base stats plus class bonuses. The equipped
starting sword is added once the game begins (the Status screen then shows
ATK 14 for the Warrior: base 8 + class 4 + sword 2).

## Quest walkthrough

1. **Village (start at 12,9, facing up).** After choosing a class, the map's
   `on_enter` script (`scripts/village_enter.gfs`, guarded by
   `flag.intro_seen`) plays a four-line intro, unlocks the root achievement
   *First Steps* and teaches the controls. Cropped explore frame:

   ```text
      Emberfall  ·  Ember Village  (12, 9)                  Wanderer Lv1 HP 75/75 MP 20/20 30G 0m 01s
   ┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
   │  Achievement unlocked: First Steps!                                                              │
   │                                    ████████████=████████████                                     │
   │                                    █···········=···········█                                     │
   │                                    █··▓·······G=········▓··█                                     │
   │                                    █····≈······=···········█                                     │
   │                                    █······=========········█                                     │
   │                                    █····=====E====M====····█                                     │
   │                                    █···········=···········█                                     │
   │                                    █···········=···········█                                     │
   │                                    █···===·O···=·····===···█                                     │
   │                                    █···········@·R·········█                                     │
   │                                    █··▓········=········▓··█                                     │
   │                                    █···········=···········█                                     │
   │                                    █████████████████████████                                     │
   └──────────────────────────────────────────────────────────────────────────────────────────────────┘
     Facing up  ·  (12, 9)  WASD/Arrows move   Enter interact   E inventory   K skills   Y achievements ...
   ```

2. **Talk to Elder Maeve (10,5).** Walk up/left to the plaza and face her, then
   press Confirm. She explains that the Warden stole the Ember Shard and offers
   a choice (*accept* / *decline*). Accepting sets `flag.quest_started`,
   `flag.gate_open`, gives a potion, 10 gold and **1 skill point** (press `K` to
   spend it), and unlocks *First Steps* if the intro did not already.

   ```text
   ╔════════════════════════════════════════════════════════════════════════════════════════════════╗
   ║  Elder Maeve                                                                                   ║
   ║  Then take this potion, a little coin and a point of insight. The old pass gate is open now.   ║
   ╚════════════════════════════════════════════════════════════════════════════════════════════════╝
   ```

3. **Optional village errands.**
   | NPC | Position | What |
   | --- | --- | --- |
   | Merchant Dell | (15,5) | script-authored shop: Iron Sword 45g (auto-equipped) or a Potion for 20g. |
   | Gate Guard | (11,2) | explains the closed/open north pass. |
   | The Oracle | (8,8) | the dangerous-`exec` demonstration (see below). |
   | Villager Rowan | (14,9) | flavour dialogue that changes after the quest. |

4. **North gate (12,0).** The trigger `north_gate` checks
   `flag.quest_started and flag.gate_open`; when open it notifies and warps to
   the Ashen Woods at (8,12). Before the quest it only hints that Elder Maeve
   can open it.

5. **Ashen Woods.** The hidden cache at **(4,6)** is a one-time pickup: a
   Greater Potion, the `ash_cloak` armor (auto-equipped) and the hidden
   *Ash Walker* achievement. Walking north onto **(8,9)** starts the one-time
   `boar_ambush` tactical encounter. Losing warps the player home and heals;
   the one-time ambush does not repeat, but the quest can continue. Fleeing
   returns to the trail.

   ```text
    Battle: Ashen Ambush                                                                       Round 1
    ┌──────────────┐ ┌ Status ───────────────────────────────────────────────────────────────────────┐
    │              │ │Turn order: @ b                                                                │
    │              │ │───────────────────────────────────────────────────────────────────────────────│
    │    ##   ##   │ │@ Wanderer 80/80 HP 20/20 MP                                                   │
    │      @b      │ │b Ashen Boar 34/34 HP 0/0 MP                                                   │
    │              │ │                                                                               │
    │    ##   ##   │ │                                                                               │
    │              │ │                                                                               │
    │              │ │                                                                               │
    └──────────────┘ └───────────────────────────────────────────────────────────────────────────────┘
    ┌ Log ───────────────────────────────────────────────────────────────────────────────────────────┐
    │Ashen Ambush begins!                                                                            │
    │Wanderer's turn.                                                                                │
    │                                                                                                │
    └────────────────────────────────────────────────────────────────────────────────────────────────┘
    ┌ Action ────────────────────────────────────────────────────────────────────────────────────────┐
    │[ Attack ]  Skills   Items   Defend   Leave                                                     │
    │                                                                                                │
    │                                                                                                │
    │                                                                                                │
    └────────────────────────────────────────────────────────────────────────────────────────────────┘
    Up/Down: choose  Enter: confirm  Esc: back
   ```

6. **Sunken Ruins.** The north forest exit (8,0) leads to the ruins entrance
   (10,13). The processional way leads up to the Warden at **(10,4)**: Lyra
   steps out and joins the party with `join lyra`, then `warden_fight` starts a
   **3-versus-3** battle (Warrior + Lyra vs the Warden + two Cinder Wisps).
   Winning gives `ember_shard` + `ember_amulet` (auto-equipped), sets
   `flag.warden_defeated` / `flag.ember_shard_taken` and unlocks
   *Warden Felled*. A defeat warps home and heals; the boss trigger repeats.

7. **Return to Elder Maeve.** She takes the shard, pays 50 gold and 2 Greater
   Potions, sets `flag.quest_done`, switches to the title music and calls
   `end_game`:

   ```text
                 ╔  THE END  ═══════════════════════════════════════════════════════╗
                 ║            The Ember Shard glows in Elder Maeve's hands.         ║
                 ║      For the first time in years the hearths of Emberfall burn   ║
                 ║                               bright.                            ║
                 ║                   Thank you for playing Emberfall.               ║
                 ╚══════════════════════════════════════════════════════════════════╝
                          Thanks for playing Emberfall.
   ```

## Map coordinates

| Map | Size | Entities |
| --- | --- | --- |
| `village` | 25×13 | start (12,9); Elder (10,5); Merchant (15,5); Guard (11,2); Oracle (8,8); Rowan (14,9); north-gate trigger (12,0) → forest (8,12) |
| `forest` | 25×15 | warp-in (8,12); boar trigger (8,9, `once`); hidden cache (4,6, `once`); exit (8,14) → village (12,1); exit (8,0) → ruins (10,13) |
| `ruins` | 21×15 | warp-in (10,13); Warden trigger (10,4, repeatable); exit (10,14) → forest (8,1) |

Every position is reachable on foot; the map borders are solid except at exits
and the north-gate tile.

## Skills, items and achievements used by the demo

The `K` screen shows every skill in the manifest. `slash`, `cleave`,
`toughness`, `firebolt`, `mend`, `ember_lance` and `cinder_cross` are learnable
north of the class skill; `spark` and `ash_nova` are enemy skills. Between them
the tree demonstrates every target kind (`enemy`, `ally`, `self`, `tile`) and
every shape (`single`, `radius`, `line`, `cross`).

```text
   SKILLS                                                                          Skill points: 1
    ╔  SKILL TREE  ══════════════════════════════════════════════════════════════════════════╗
    ║  [x] / Slash                      │ Slash                                              ║
    ║  [+] * Cleave                     │ Learned                                            ║
    ║  [+] # Toughness                  │ Active skill   Target: Enemy   Shape: Single       ║
    ║  [+] ~ Firebolt                   │ Cost: 1 SP   Required level 1   MP 0   Cooldown 0  ║
    ║  [ ] + Mend                       │ Range 1   Area 0   Power 4                         ║
    ║  [ ] | Ember Lance                │ A quick, reliable strike. Costs nothing and never  ║
    ║  [ ] + Cinder Cross               │ misses its turn.                                   ║
    ║  [+] * Spark                      │                                                    ║
    ║  [+] @ Ash Nova                   │                                                    ║
    ║ Enter learn   Up/Down select   PgUp/PgDn jump   Esc back                               ║
    ╚══════════════════════════════════════════════════════════════════════════════════════════╝
```

Items: `potion` (+25 HP), `greater_potion` (+50 HP), `mana_draught` (+15 MP),
`ember_shard` (key), `rusty_sword` (+2 ATK, starting), `iron_sword` (+4 ATK,
shop), `ash_cloak` (+2 DEF, +5 HP, hidden cache), `ember_amulet` (+5 MP, +1 SPD,
Warden reward). `E` shows the pack, slots and derived stats:

```text
   INVENTORY                                                                                   30G
     ╔  PACK  ══════════════════════════════════════════════════════════════════════════╗
     ║      ! Potion  x2  (Heal)                    │ Potion                                ║
     ║  [E] / Rusty Sword  x1  (Weapon)             │ Heal   in pack   x2                   ║
     ║                                              │ Price: 20G                            ║
     ║                                              │ A bitter herb draught. Restores 25    ║
     ║                                              │ HP.                                   ║
     ║                                              │ Equipment                             ║
     ║                                              │ Weapon   : Rusty Sword                ║
     ║                                              │ Armor    : (empty)                    ║
     ║                                              │ Accessory: (empty)                    ║
     ║                                              │ HP 75  MP 20  ATK 14  DEF 7  SPD 6    ║
     ║ Enter use / equip / unequip   Esc back                                               ║
     ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

Achievement tree (`Y`): root `first_steps`, children `boar_slayer`,
`warden_felled` and the hidden `ash_walker`. Hidden nodes are not listed until
unlocked; the header shows `unlocked / total`.

```text
   ACHIEVEMENTS                                                                              1 / 4
     ╔  ACHIEVEMENT TREE  ══════════════════════════════════════════════════════════════╗
     ║  [x] * First Steps                           │ First Steps                           ║
     ║    [ ] b Boar Slayer                         │ Unlocked                              ║
     ║    [ ] W Warden Felled                       │ Begin the tale of Emberfall.          ║
     ║ Up/Down select   PgUp/PgDn jump   Esc back                                           ║
     ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

Party actor: `lyra` (mysterious mage, `L`, `#80c0ff`, class `mage`, HP 26 / MP 20,
skills `firebolt` + `mend`). With the class bonus her derived speed is 10, so
she acts before the Warrior and the wisps. `ruins_boss.gfs` calls `join lyra`,
so she stays in the save after the fight, and the boss encounter is a full
many-vs-many battle.

Encounters:

| Encounter | Name | Enemies | Terrain | Flee / escape distance |
| --- | --- | --- | --- | --- |
| `boar_ambush` | Ashen Ambush | `boar` | 14×8, four pillar blocks | yes / 7 |
| `warden_fight` | The Warden | `warden`, `wisp`, `wisp` | 14×8, four pillar blocks | yes / 8 |

Enemy AI: the boar moves to the nearest party member while `distance > 1`,
otherwise attacks. The Warden does the same and uses `ash_nova` when below 50%
HP. The wisps flee below 30% HP, keep their distance, and cast `spark` on the
weakest party member.

## Battle tips

* Press `Enter` on your own tile to skip movement — the boar starts one tile
  away, so the first round can go straight to Attack.
* The action menu starts on `Attack`; `Up`/`Down` reaches Skills, Items, Defend
  and Leave. `Esc` steps back.
* `Defend` halves incoming damage until your next turn; `Leave` succeeds
  automatically when every living party member is farther than
  `escape_distance` from every living enemy, otherwise it is a 50% roll.
* Turn order is descending speed per round. Defeated units are skipped.
* The Warrior wants `cleave` (radius 1) against clusters; the Mage wants
  `firebolt` at range and `mend` on wounded allies. Skill points come from
  level-ups (XP from battles), Elder Maeve's reward and the quest acceptance.
* Equipment matters: the Ash Cloak and Ember Amulet are free quest rewards; the
  Iron Sword is a shop upgrade.

## The Oracle: dangerous `exec` with a fallback

`game.json` declares `"permissions": { "exec": true }` because the Oracle at
(8,8) runs `exec "echo Hello from Emberfall!"`. For a normal launch, the engine
shows the consent screen before the game starts (default **Deny**). With
`--trust` the command runs; with `--deny-dangerous` (or Deny/Esc on the consent
screen) it is blocked and `exec.exit` is `-1`. Either way the Oracle's script
takes a branch so gameplay continues.

```powershell
# allow it for this run
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --trust --seed 7

# deny it (no consent prompt in replay)
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7
```

The final snapshots end in `explore` on the village map; the difference is
`exec_exit` and the toast:

| Run | `exec_exit` | Toast |
| --- | --- | --- |
| `--trust` | `0` | (success branch, no fallback toast) |
| no trust | `-1` | `The Oracle's machine stays silent.` |

## Music

| Name | File | Mood |
| --- | --- | --- |
| `title` | `music/title.wav` | sombre D natural minor |
| `village` | `music/village.wav` | warm C major waltz |
| `forest` | `music/forest.wav` | mysterious A dorian |
| `ruins` | `music/ruins.wav` | ominous D harmonic minor |
| `battle` | `music/battle.wav` | driving E minor |

Map music plays on arrival, `battle`/encounter music during battles (the
previous track resumes afterwards), and the `title` track on the title screen.

## Headless verification

The committed end-to-end replay picks Warrior, accepts the quest, finds the
hidden cache, wins both tactical encounters and returns the shard:

```powershell
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7 --saves scratch-saves
```

The final line is a snapshot. Important fields for 1.1:

```json
{"state":"title",
 "last_battle_rounds":4,
 "last_battle_result":"win",
 "flags":{"boar_defeated":true,"ember_shard_taken":true,
          "forest_cache_found":true,"gate_open":true,"intro_seen":true,
          "lyra_joined":true,"quest_done":true,"quest_started":true,
          "warden_defeated":true},
 "progression":{"class":"warrior","skill_points":3,
                "learned_skills":["slash"],
                "equipment":{"accessory":"ember_amulet","armor":"ash_cloak",
                             "weapon":"rusty_sword"}},
 "party":["lyra"],
 "profile":{"playthroughs":1,"battles_won":2,"battles_lost":0,
            "achievements":["ash_walker","boar_slayer","first_steps","warden_felled"]}}
```

There is also a shorter UI tour replay that demonstrates the class select,
inventory/equipment (`E`), skill tree (`K`) and achievements (`Y`):

```powershell
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\ui_tour_emberfall.txt --seed 7
```

Add `--frames` to any of these to print the rendered screen after every action;
that is how every screen quote in this page was captured.

---

# First Steps — the tutorial

`theme` is `light`, with a bright garden palette (dark ink on a cream panel,
green lawn, warm stone path). The single map teaches one of each core authoring
feature, and its scripts are commented examples.

## Content

| Kind | Ids |
| --- | --- |
| map | `garden` (15×9) |
| class | `gardener` (HP +5, MP +10, ATK +1, DEF +2, SPD +1; move 3, range 2; starts with `thorn`) |
| skills | `thorn` (active, enemy single, range 2, power 3, 1 MP), `heal_leaf` (active, self heal 10, 4 MP, cooldown 1, requires `thorn`) |
| items | `potion` (+25 HP), `wooden_trowel` (weapon +1 ATK, starting and equipped), `sun_hat` (armor +1 DEF) |
| achievements | `first_steps` (root), `flower_picker`, `slime_whisperer` (children) |
| enemy | `slime` — HP 12 / ATK 3 / DEF 1 / SPD 3 / move 3 / range 1; AI moves to the nearest party member while `distance > 1`, otherwise attacks |
| encounter | `slime_pair` — two slimes on a 14×8 open garden grid, flee allowed, escape distance 7 |
| music | `garden` |

Because the scenario defines a single class, New Game opens directly in the
garden — there is no class-select screen.

## Lesson flow

1. **Garden (start at 4,6).** `garden_enter.gfs` runs from the map's `on_enter`
   hook (guarded by `flag.intro_seen`): five narration lines teach movement,
   mouse click-to-walk, `E`/`K`/`Y` and unlock *First Steps*.
2. **Guide at (6,4).** Talk to her: she explains the lesson and asks a question
   with two answers ("I will fight the slimes" / "How does this work?"); both
   branches lead to the same next step.
3. **Tall grass trigger at (4,2).** Stepping on it (repeatable, not `once`)
   starts the **two-slime tactical battle**. The player starts with `thorn`
   (range 2) and `heal_leaf` learnable, plus the trowel equipped.
4. **Win, flee or lose.** Winning grants a potion, sets `flag.slime_beaten` and
   unlocks *Slime Whisperer*; losing heals and lets the player retry; fleeing
   steps out of the grass.
5. **Flowerbed pickup at (10,5), `once`.** Finds and equips the `sun_hat` armor
   and unlocks *Flower Picker*.
6. **Return to the Guide.** With `flag.slime_beaten` she closes the lesson with
   the ending screen whose message is:

   ```text
   Tutorial complete!

   You talked, chose, fought and found.

   Open Emberfall for a longer story.
   ```

## Headless verification

```powershell
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3 --saves scratch-saves
```

Expected final snapshot (important fields):

```json
{"state":"title",
 "last_battle_rounds":2,
 "last_battle_result":"win",
 "flags":{"intro_seen":true,"slime_beaten":true},
 "inventory":{"potion":3,"wooden_trowel":1},
 "progression":{"class":"gardener","skill_points":1,
                "learned_skills":["thorn"],
                "equipment":{"weapon":"wooden_trowel"}},
 "profile":{"playthroughs":1,"battles_won":1,
            "achievements":["first_steps","slime_whisperer"]}}
```

The tutorial replay is the shortest full example of the replay format: New Game,
intro confirms, walk to the Guide, dialogue/choice, walk to the grass, battle
rounds (three confirms per player turn), post-battle line, walk back, ending.

---

# What the demos demonstrate

| 1.1 feature | Where to look |
| --- | --- |
| Colors and palette | both scenarios' `ui.palette`, per-tile `fg`/`bg`, NPC colors; Emberfall is dark ash, the tutorial is a light garden |
| Custom borders/title art | Emberfall `borders: double`, `map_frame: single`, 5-line ASCII title; tutorial `borders: single` and a 2-line title |
| Classes + skill tree | Emberfall's class select and 9-skill tree; tutorial's single gardener class and 2 skills |
| Skill shapes/targets | `cleave` radius, `ember_lance` line, `cinder_cross` cross/tile, `mend` ally, `toughness` passive |
| Equipment | starting sword/trowel, shop sword, hidden cloak, Warden amulet, sun hat |
| Achievements | Emberfall's 4-node tree with a hidden node; tutorial's 3-node tree |
| Party / many-vs-many | Lyra joining before `warden_fight` (3v3) |
| Tactical AI | boar/warden/wisp rules in Emberfall; slime rules in the tutorial |
| Flee/defeat handling | both battle scripts branch on `battle.result` |
| Colored battle screen | both boss fights use `grid`/`range`/`area` palette roles |
| Mouse | explore any map: hover + click to auto-walk |
| `random()` / stats | not used by the demos; see [cookbook.md](cookbook.md#11-random-rolls-with-randommin-max) and [progression.md](progression.md) |
| Dangerous permissions | Emberfall's Oracle `exec` demo |
| Replay/frames | `tests/replay/*.txt` |

# Repacking and sizes

After editing a source tree, repack with the engine:

```powershell
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
```

`--pack` validates the source tree (strict JSON, map rectangles and legends,
entity placement/references, script compilation, WAV headers, permission
declarations), writes a deterministic ZIP next to the source directory and
prints the file count. `--check` validates the packed archive the same way the
engine does at runtime. The committed archives are roughly 1.3 MiB
(`emberfall.zip`) and 270 KiB (`tutorial.zip`); the WAV music dominates both.
