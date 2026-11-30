# Cookbook: verified scenario-authoring recipes

Practical, copy-paste recipes for the things scenario authors actually build in
1.1: quests, gates, shops, tactical battles with AI, classes and skill trees,
achievements, equipment, parties, random rolls, colored UIs, cutscenes,
dangerous actions and headless testing.

Every **complete script** below is the exact text of the *cookbook verification
package* (`game id: pattern`): 3 maps, 18 scripts, 2 classes, 5 skills, 6 items,
3 enemies, 2 encounters, 3 achievements, 1 actor and a 5-track music table. That
package was packed with `glyphforge --pack` and accepted by `glyphforge --check`
(`compiled : 18 programs`, `OK`). JSON snippets are the exact manifest/map
fragments used by that package. Where a snippet is only a fragment (for example
one `ui` block), it is labelled as such.

Adapt ids, coordinates and paths to your own scenario. The complete field
format is in [scenario-format.md](scenario-format.md); the language reference is
in [script-reference.md](script-reference.md); combat is detailed in
[combat.md](combat.md).

## The verification package at a glance

Use these ids as the reference vocabulary for the recipes:

| Kind | Ids |
| --- | --- |
| maps | `village` (20×10), `forest` (20×10), `ruins` (20×10) |
| items | `potion` (heal 25), `ether` (mana 10), `herb` (key), `ember_shard` (key), `oak_sword` (weapon, +2 atk), `ash_armor` (armor, +2 def) |
| skills | `slash` (active, single, melee), `cleave` (active, radius, requires `slash`), `firebolt` (active, ranged 3), `mend` (active, ally heal, requires `firebolt`), `toughness` (passive, requires `slash`) |
| classes | `warrior` (HP+15/ATK+4/DEF+3/SPD+1, move 4, range 1, skill `slash`), `mage` (MP+15/ATK+1/SPD+2, move 3, range 3, skill `firebolt`) |
| enemies | `slime`, `boar` (Ashen Boar), `warden` (The Warden, `firebolt`, AI with a flee rule) |
| encounters | `boar_ambush` (boar + terrain), `warden_fight` (warden + 2 slimes + terrain) |
| achievements | `first_steps` (root), `boar_slayer` (child), `warden_felled` (child) |
| actors | `lyra` (mage, joins the party) |
| music | `title`, `village`, `forest`, `ruins`, `battle` |
| player | level 1, class `warrior`, `oak_sword` equipped, 2 potions, 60 gold |

## Recipe index

1. [Accept / decline a quest with flags](#1-accept--decline-a-quest-with-flags)
2. [Flag-gated gate](#2-flag-gated-gate)
3. [Script-authored shop (and equipment)](#3-script-authored-shop-and-equipment)
4. [Tactical encounter with defeat and flee handling](#4-tactical-encounter-with-defeat-and-flee-handling)
5. [Repeatable boss guarded by a flag](#5-repeatable-boss-guarded-by-a-flag)
6. [Party recruitment and many-vs-many battles](#6-party-recruitment-and-many-vs-many-battles)
7. [Class bonuses and the skill tree](#7-class-bonuses-and-the-skill-tree)
8. [Achievement trees](#8-achievement-trees)
9. [Equipment and starting equipment](#9-equipment-and-starting-equipment)
10. [Colored palette and UI customization](#10-colored-palette-and-ui-customization)
11. [Random rolls with `random(min, max)`](#11-random-rolls-with-randommin-max)
12. [Cutscene then warp](#12-cutscene-then-warp)
13. [Item rewards and quest turn-in](#13-item-rewards-and-quest-turn-in)
14. [Music changes](#14-music-changes)
15. [One-time trigger](#15-one-time-trigger)
16. [First-visit intro guard](#16-first-visit-intro-guard)
17. [Branching NPC dialogue](#17-branching-npc-dialogue)
18. [Portable `exec` with `os`](#18-portable-exec-with-os)
19. [File read/write with fallback](#19-file-readwrite-with-fallback)
20. [Multi-map travel](#20-multi-map-travel)
21. [Save-friendly design](#21-save-friendly-design)
22. [Testing a scenario headlessly](#22-testing-a-scenario-headlessly)
23. [Validate, pack and playtest in Studio](#23-validate-pack-and-playtest-in-studio)

---

## 1. Accept / decline a quest with flags

**File:** `scripts/elder.gfs` (NPC `elder` at `(3,3)` in `village`).
**Shows:** `if`/`return` guards, `choice`, labels, flags, `give`, stat math,
`gain_skill_points`, `achievement`, `notify`.

```gfs
# scripts/elder.gfs
# Recipe 1: accept / decline a quest with flags, a reward and a skill point.
if flag.quest_done
    say "Elder" "The hearths burn again because of you."
    return
end

if flag.quest_started
    say "Elder" "The Ember Shard waits in the ruins to the north."
    return
end

say "Elder" "The Warden stole our Ember Shard."
choice "Will you bring it back?"
    option "I will go." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
set flag.gate_open = true
give potion 1
set gold = gold + 10
gain_skill_points 1
achievement first_steps
notify "Quest started."
say "Elder" "Take this potion. The gate is open now."
return

::decline
say "Elder" "Come back when you are ready."
return
```

Referenced from the map:

```json
"npcs": [
  { "id": "elder", "name": "Elder", "glyph": "E", "color": "#ffd060",
    "x": 3, "y": 3, "facing": "down", "script": "scripts/elder.gfs" }
]
```

**Why it works:** the two early `if ... return` guards make the NPC safe to talk
to in any quest state (before accept, during, after completion). `choice` always
jumps to a label, so `jump decline` after `endchoice` is never reached (it is a
documented fallback). `gain_skill_points 1` is what makes `K` useful right
after the quest starts; `achievement first_steps` unlocks the root node of the
tree used by recipe 8.

---

## 2. Flag-gated gate

**Files:** trigger in `maps/village.json` + `scripts/gate.gfs`.
**Shows:** combining a flag condition with `warp`, and the "locked" branch.

```gfs
# scripts/gate.gfs
# Recipe 2: a flag-gated gate: a trigger that warps only when the quest is open.
if flag.quest_started and flag.gate_open
    notify "The gate swings open."
    music forest
    warp forest 2 4 down
else
    say "The gate is barred with elder-iron."
    say "A word with the Elder might change that."
end
```

```json
"triggers": [
  { "id": "north_gate", "x": 10, "y": 1, "mode": "enter", "once": false,
    "script": "scripts/gate.gfs" }
]
```

**Why a trigger and not an exit?** An exit teleports unconditionally. A trigger
can test flags and either `warp` or show a hint. The trigger is
`"once": false` so the player can retry after accepting the quest; the gate
reads current flags, so no `once` bookkeeping is needed.

`warp` validates its target at compile time: the destination must exist, be in
bounds and be walkable, and the facing must be `up`/`down`/`left`/`right`.

---

## 3. Script-authored shop (and equipment)

**File:** `scripts/shop.gfs` (NPC `merchant` at `(6,3)`).
**Shows:** gold check, `choice`, `set gold = gold - N`, `give`, `equip`,
messages, per-price branching.

```gfs
# scripts/shop.gfs
# Recipe 3: a script-authored shop; equipment is equipped at once.
say "Merchant" "Draughts! Bitter, reliable draughts!"

if gold >= 45
    choice "What will it be?"
        option "Oak Sword (45 gold)" -> buy_sword
        option "Potion (20 gold)" -> buy_potion
        option "Maybe later." -> leave
    endchoice
    jump leave
elif gold >= 20
    choice "Buy a Potion for 20 gold?"
        option "Yes, please." -> buy_potion
        option "Maybe later." -> leave
    endchoice
    jump leave
else
    say "Merchant" "Come back with 20 gold."
end
return

::buy_sword
set gold = gold - 45
give oak_sword 1
equip oak_sword
notify "Bought and equipped: Oak Sword."
return

::buy_potion
set gold = gold - 20
give potion 1
notify "Bought: Potion x1"
return

::leave
say "Merchant" "The hearth keeps the cold out. Mostly."
return
```

**Notes:**

* The item `price` field is informational; the price here is a script constant.
  Keep them in sync by convention.
* `gold` is clamped at 0, but the `if gold >= 20` check is what prevents free
  potions. Always check before subtracting.
* `equip` needs the item in the pack: `give oak_sword 1` comes first. Equipping
  replaces the current weapon and recomputes derived stats immediately.
* GFS has no arrays or loops, so a multi-item shop is written out explicitly:
  one `choice` and one label per purchase.

---

## 4. Tactical encounter with defeat and flee handling

**Files:** `scripts/encounter.gfs` (one-time trigger at forest `(10,5)`),
`encounters` and enemy `ai` blocks in `game.json`.
**Shows:** `battle <encounter-id>`, `battle.result` and the new
`battle.rounds` / `battle.damage_dealt` / `battle.damage_taken` variables,
`warp`, `heal`, `music`, `achievement`.

```gfs
# scripts/encounter.gfs
# Recipe 4: a tactical encounter (encounter id, terrain and AI in game.json)
# with win / flee / defeat handling and the new battle result variables.
music battle
say "A scarred Ashen Boar bursts out of the bracken!"
battle boar_ambush

if battle.result == "defeat"
    warp village 2 4 up
    heal 999
    music village
    notify "You wake in the village, healed."
elif battle.result == "flee"
    notify "You slip away through the ash."
    music forest
else
    set flag.boar_defeated = true
    achievement boar_slayer
    give potion 1
    notify "The trail north is clear."
    say "Boar fought in {battle.rounds} rounds: {battle.damage_dealt} dealt, {battle.damage_taken} taken."
    music forest
end
```

The encounter and the enemy AI that make this a tactical fight:

```json
"enemies": [
  {
    "id": "boar", "name": "Ashen Boar", "glyph": "b", "color": "#c09060",
    "hp": 34, "atk": 6, "def": 3, "speed": 4, "move": 3, "range": 1,
    "xp": 8, "gold": 6,
    "ai": [
      { "when": "distance > 1", "action": "move", "target": "nearest" },
      { "action": "attack", "target": "nearest" }
    ],
    "drops": [{ "item": "potion", "chance": 0.3 }]
  }
],
"encounters": [
  {
    "id": "boar_ambush", "name": "Ashen Ambush", "music": "battle",
    "enemies": ["boar"], "allies": [],
    "can_flee": true, "escape_distance": 7,
    "terrain": [
      "..............",
      "..............",
      "....##...##...",
      "..............",
      "..............",
      "....##...##...",
      "..............",
      ".............."
    ]
  }
]
```

```json
"triggers": [
  { "id": "ambush", "x": 10, "y": 5, "mode": "enter", "once": true,
    "script": "scripts/encounter.gfs" }
]
```

**Notes:**

* `battle` accepts an **enemy id** (one enemy, no terrain) or an **encounter
  id** (group, terrain, music, flee settings). Prefer encounters for 1.1.
* `battle.result` is `"win"`, `"flee"` or `"defeat"`; before any battle it is
  `""`. Fleeing and automatic disengagement both produce `"flee"`.
* A defeat is never a game over: the engine leaves the player at 0 HP and
  resumes the script. Always handle it (`warp` + `heal 999` is the safe
  pattern).
* The engine automatically plays the encounter's `music` (or the `battle`
  track) and restores the previous track afterwards, so an explicit
  `music battle` is optional but clearer.
* `battle.rounds` etc. are read-only variables valid after the battle; the
  `battle_round`/`battle_damage_*` snapshot fields show live values while a
  battle is active.
* The AI rules are evaluated in order: move to the nearest party member while
  out of melee range, otherwise attack. An empty `when` always matches.

---

## 5. Repeatable boss guarded by a flag

**File:** `scripts/boss.gfs` (repeating trigger at ruins `(10,3)`).
**Shows:** a flag guard instead of `"once": true`, so a defeated or fleeing
player can try again, and a party battle.

```gfs
# scripts/boss.gfs
# Recipe 4b: a repeatable boss encounter guarded by a flag.
if flag.warden_defeated
    say "Only ash and a cold wind remain."
    return
end

music battle
say "Warden" "Turn back."
battle warden_fight

if battle.result == "defeat"
    warp village 2 4 up
    heal 999
    music village
    notify "You are knocked back to the village."
elif battle.result == "flee"
    music ruins
    say "You slip back into the corridor."
else
    give ember_shard 1
    set flag.warden_defeated = true
    achievement warden_felled
    notify "You claim the Ember Shard!"
    music ruins
end
```

```json
"triggers": [
  { "id": "warden_guard", "x": 10, "y": 3, "mode": "enter", "once": false,
    "script": "scripts/boss.gfs" }
]
```

The guard flag (`flag.warden_defeated`) is what stops the fight after a win,
while `"once": false` keeps it available after a defeat/flee. The `boss` battle
itself is a group of three enemies (`warden`, `slime`, `slime`) in the manifest —
see recipe 6 for putting the player's own party into it.

---

## 6. Party recruitment and many-vs-many battles

**Files:** `scripts/party.gfs` (NPC `lyra_npc` at `(9,6)`), the `actors` list,
and an encounter with several party units.
**Shows:** `join`, `party_size`, a many-vs-many battle, `leave` (not used by the
NPC here, shown below).

```gfs
# scripts/party.gfs
# Recipe: recruit an actor, then fight with the party (many-vs-many).
if not flag.lyra_joined
    set flag.lyra_joined = true
    join lyra
    say "Lyra" "My fire is yours."
    notify "Lyra joined the party. Party size: {party_size}."
else
    say "Lyra" "I will wait here."
end

say "Lyra" "Let us try a fight together."
battle slime
if battle.result == "win"
    say "Lyra" "Good. Party battles work."
end
```

```json
"actors": [
  { "id": "lyra", "name": "Lyra", "glyph": "L", "color": "#80c0ff",
    "class": "mage", "description": "A mage who joins the party.",
    "level": 1, "hp": 26, "mp": 20, "atk": 3, "def": 1, "speed": 8,
    "skills": ["firebolt", "mend"] }
],
"party": []
```

**Notes:**

* `join lyra` adds the actor to the party (persistent in the save);
  `leave lyra` removes it. Joining twice is a no-op.
* In battle, party actors are units controlled by the tactical battle just like
  the player (each gets a movement and action phase); the player unit is always
  included. `party_size` counts the player, so the notification above says 2.
* Recruiting from the manifest `party` list instead of a script starts the game
  with those actors already in the party (useful for a sequel/epilogue).
* Many-vs-many encounters put the whole party on the left and the `enemies` on
  the right, filling the nearest free cells. Terrain still applies.

---

## 7. Class bonuses and the skill tree

**Files:** `classes` + `skills` blocks, `scripts/trainer.gfs` (NPC `trainer`).
**Shows:** class bonuses/growth, `gain_skill_points`, `learn_skill`, `class`,
`set_class` and skill-tree prerequisites.

```gfs
# scripts/trainer.gfs
# Recipe: class bonuses, skill points and the skill tree.
say "Trainer" "Every class can learn any skill; the tree gates what comes next."
gain_skill_points 2
if class == "warrior"
    learn_skill cleave
else
    learn_skill mend
end
set_class warrior
say "Trainer" "You are a warrior now; derived stats were recomputed."
notify "Skill points left: {skill_points}."
```

```json
"classes": [
  { "id": "warrior", "name": "Warrior", "glyph": "W", "color": "#e0a050",
    "description": "High health and heavy hits.", "bonus_hp": 15,
    "bonus_mp": 0, "bonus_atk": 4, "bonus_def": 3, "bonus_speed": 1,
    "growth_hp": 8, "growth_mp": 2, "growth_atk": 2, "growth_def": 2,
    "growth_speed": 0, "move": 4, "range": 1, "skills": ["slash"] },
  { "id": "mage", "name": "Mage", "glyph": "M", "color": "#80a0ff",
    "description": "Ranged fire and healing.", "bonus_hp": 0, "bonus_mp": 15,
    "bonus_atk": 1, "bonus_def": 0, "bonus_speed": 2, "growth_hp": 4,
    "growth_mp": 6, "growth_atk": 2, "growth_def": 1, "growth_speed": 1,
    "move": 3, "range": 3, "skills": ["firebolt"] }
],
"skills": [
  { "id": "cleave", "name": "Cleave", "glyph": "*", "color": "#ff8040",
    "description": "A radius strike.", "kind": "active", "target": "enemy",
    "shape": "radius", "range": 1, "area": 1, "power": 3, "mp": 4,
    "cooldown": 1, "level": 1, "cost": 1, "requires": ["slash"] },
  { "id": "mend", "name": "Mend", "glyph": "+", "color": "#60ff90",
    "description": "Heals an ally.", "kind": "active", "target": "ally",
    "shape": "single", "range": 3, "power": 12, "mp": 5, "cooldown": 1,
    "level": 1, "cost": 1, "requires": ["firebolt"] },
  { "id": "toughness", "name": "Toughness", "glyph": "#", "color": "#60c0c0",
    "description": "Passive: +10 max HP, +2 defense.", "kind": "passive",
    "target": "self", "shape": "single", "range": 1, "level": 1, "cost": 1,
    "requires": ["slash"], "bonus_hp": 10, "bonus_def": 2 }
]
```

**Notes:**

* Derived stats = base `player` stats + class bonuses + per-level growth
  (`level-1` steps) + equipped item bonuses + learned passive skill bonuses.
  `Status` and `E` show the derived values; `atk` in the manifest is only the
  base.
* Class selection happens only when the manifest defines **two or more**
  classes. A single-class scenario starts directly with that class; no classes
  means the builtin Wanderer defaults.
* Every script-listed class starting skill is seeded as learned. The tree
  (`K`) lists all scenario skills; learning validates: not already learned,
  prerequisites learned, player level >= skill `level`, and enough
  `skill_points` for `cost`.
* `set_class` switches class and recomputes stats; it keeps learned skills and
  adds the new class's starting skills. It does not reset level.
* Skill points come from level-ups and from `gain_skill_points <expr>`.

---

## 8. Achievement trees

**Files:** `achievements` block + `scripts/achievements.gfs`.
**Shows:** parent/child prerequisites, hidden nodes, and how achievements are
unlocked and persisted.

```gfs
# scripts/achievements.gfs
# Recipe: an achievement tree; a child requires its parent to be unlocked first.
achievement first_steps
achievement boar_slayer
notify "Achievement tree updated."
```

```json
"achievements": [
  { "id": "first_steps", "name": "First Steps", "glyph": "*",
    "color": "#ffd060", "description": "Begin the journey." },
  { "id": "boar_slayer", "name": "Boar Slayer", "glyph": "b",
    "color": "#c0ff80", "description": "Beat the boar.",
    "parent": "first_steps" },
  { "id": "warden_felled", "name": "Warden Felled", "glyph": "W",
    "color": "#ff8040", "description": "Beat the Warden.",
    "parent": "first_steps" }
]
```

**Notes:**

* `parent` must name another achievement; a child can only be unlocked after
  its parent. An unknown id or an un-unlocked parent is rejected with a toast.
* `"hidden": true` achievements are not shown in the `Y` tree until unlocked
  (use them for secrets). Emberfall's hidden *Ash Walker* is a good example.
* Achievements are stored in the profile
  (`saves/profiles/<game-id>.json`), so they survive New Game and save/load and
  are per saves root.
* Unlocking the same achievement twice is idempotent (no duplicate, no toast).

---

## 9. Equipment and starting equipment

**Files:** `items` block, `player.equipment`, `scripts/equipment.gfs`.
**Shows:** weapon/armor slots, stat bonuses, `equip`, `unequip`, starting
equipment.

```gfs
# scripts/equipment.gfs
# Recipe: give, equip and unequip equipment.
give ash_armor 1
equip ash_armor
say "Quartermaster" "That ash armor is yours."
give oak_sword 1
equip oak_sword
unequip weapon
notify "Equipped the armor; weapon slot is empty again."
```

```json
"items": [
  { "id": "oak_sword", "name": "Oak Sword", "glyph": "/", "color": "#c0a080",
    "description": "+2 attack while equipped.", "price": 25, "kind": "weapon",
    "bonus_atk": 2 },
  { "id": "ash_armor", "name": "Ash Armor", "glyph": "[", "color": "#a08060",
    "description": "+2 defense while equipped.", "price": 40, "kind": "armor",
    "bonus_def": 2 }
],
"player": {
  "name": "Tester", "hp": 40, "mp": 10, "atk": 8, "def": 3, "gold": 60,
  "class": "warrior",
  "equipment": { "weapon": "oak_sword" },
  "items": { "potion": 2 }
}
```

**Notes:**

* Slots are `weapon`, `armor`, `accessory`. An item's `kind` decides its slot;
  `starting equipment` must match the slot (`"armor": "ash_armor"`), otherwise
  validation fails: `starting equipment "armor" must be a "armor" item`.
* Stat bonuses use the `bonus_hp`, `bonus_mp`, `bonus_atk`, `bonus_def` and
  `bonus_speed` fields. There is no plain `atk`/`def` on an item; heal/mana
  items use `amount` instead.
* In the inventory (`E`), Enter equips items from the pack and unequips an
  equipped item; `equip`/`unequip` in scripts do the same without the UI.
* Equipment can grant skills via its `skills` list; they show as "Granted by
  equipment" in `K` and are usable in battle. Only the item's stat bonuses
  apply (passive *skill* bonuses of granted skills do not stack).
* Consumables (`heal`/`mana`) and `key` items cannot be equipped.

---

## 10. Colored palette and UI customization

**Files:** the manifest `ui` block and per-tile `fg`/`bg` + NPC `color`.
**Shows:** palette roles, borders, map frame, dialogue position, HUD toggles,
cursor glyph and `title_art`.

```json
"ui": {
  "borders": "single",
  "map_frame": "double",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": true,
  "cursor_glyph": "+",
  "title_art": [
    "  C O O K B O O K  ",
    " verified patterns "
  ],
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

Per-tile colors go in the map legend; entity colors go on the entity:

```json
"legend": {
  "#": { "glyph": "█", "solid": true, "name": "Wall", "fg": "#6a5a4a", "bg": "#181410" },
  ".": { "glyph": "·", "solid": false, "name": "Ground", "fg": "#6a6050", "bg": "#141210" }
},
"npcs": [
  { "id": "elder", "name": "Elder", "glyph": "E", "color": "#ffd060",
    "x": 3, "y": 3, "facing": "down", "script": "scripts/elder.gfs" }
]
```

**Notes:**

* The 23 palette roles are `text`, `dim`, `border`, `panel`, `title`, `accent`,
  `player`, `npc`, `enemy`, `item`, `hp`, `mp`, `gold`, `damage`, `heal`,
  `dialogue`, `speaker`, `toast`, `cursor`, `map_bg`, `range`, `area`, `grid`.
  Unknown roles and non-`#rrggbb` colors fail validation.
* Every omitted role falls back to the monochrome dark/light theme, so you can
  add color gradually. `T` still toggles the base theme.
* `borders`: `single`/`double`/`none`; `map_frame`: `none`/`single`/`double`;
  `dialogue_position`: `bottom`/`top`.
* `title_art` replaces the default logo (at most 12 lines, 160 bytes each);
  `cursor_glyph` is the explore cursor (exactly one terminal cell wide).
* `show_hud` hides the top-right player stats, `show_hints` the footer control
  hints, `show_playtime` the playtime segment (useful for screenshots).
* Battle colors come from the same palette (`grid`, `range`, `area`, `hp`,
  `mp`, `damage`, `heal`, `enemy`, plus `player` as the party color).
* Full reference: [customization.md](customization.md).

---

## 11. Random rolls with `random(min, max)`

**File:** `scripts/random.gfs` (NPC `bard`).
**Shows:** `random(min, max)` (inclusive) inside text templates and conditions,
and storing a roll in `var.*`.

```gfs
# scripts/random.gfs
# Recipe: random(min, max), inclusive, using the session RNG (--seed makes it
# deterministic). The roll is stored in a var so every use sees the same value.
say "Bard" "The bones say: {random(1, 6)}."
set var.roll = random(1, 100)
if var.roll >= 50
    notify "Fortune smiles: {var.roll}."
else
    notify "Fortune frowns: {var.roll}."
end
```

**Notes:**

* `random(min, max)` returns an integer in `[min, max]` inclusive from the
  session RNG; it works in any expression, including `{...}` interpolation.
* Every use rolls again, so store the result in a `var.*` when you need the same
  value twice (as above).
* `--seed N` makes a run reproducible; without it the seed is random.
* `var.*` is not saved. Persist anything that must survive a save in `flag.*`
  (or use the profile-backed achievements/statistics).

---

## 12. Cutscene then warp

**Files:** `scripts/cutscene.gfs`, one-time trigger at village `(16,8)`.
**Shows:** `notify`, `say`, `wait`, `music` and `warp` in sequence.

```gfs
# scripts/cutscene.gfs
# Recipe 5: cutscene, wait, music change and warp.
notify "The ground shakes."
say "Narrator" "A hidden stair opens beneath your feet."
wait 600
music ruins
warp ruins 5 5 up
say "Narrator" "You land in the Sunken Ruins."
```

```json
"triggers": [
  { "id": "cutscene", "x": 16, "y": 8, "mode": "enter", "once": true,
    "script": "scripts/cutscene.gfs" }
]
```

**Notes:**

* `wait 600` pauses the script for 600 ms while the engine keeps rendering. In
  `--replay`/`--instant` it is skipped.
* `warp` does **not** run the destination's `on_enter` or enter triggers.
* The destination tile must be walkable and inside the map, or the script will
  not compile.
* After `warp`, the rest of the script keeps running in the new map.

---

## 13. Item rewards and quest turn-in

**File:** `scripts/rewards.gfs` (NPC `quartermaster`).
**Shows:** `give`, `take`, `heal`, `restore`, `notify`.

```gfs
# scripts/rewards.gfs
# Recipe 6: item rewards, taking quest items, healing and restoring MP.
give potion 2
give ether 1
take herb 1
heal 20
restore 5
notify "Rewards applied."
say "Quartermaster" "Take these. You have earned them."
```

A complete turn-in, as used by Emberfall's Elder:

```gfs
if flag.warden_defeated
    say "Elder Maeve" "You return! I can feel the Ember Shard's warmth from here."
    take ember_shard 1
    give greater_potion 2
    set gold = gold + 50
    set flag.quest_done = true
    notify "Reward: 50 gold and 2 Greater Potions."
    music title
    end_game "The Ember Shard glows in Elder Maeve's hands.\n\nFor the first time in years the hearths of Emberfall burn bright.\n\nThank you for playing Emberfall."
end
```

**Notes:**

* `take` is clamped at zero: calling it when the player has none does not
  underflow or error.
* `give`/`take` counts are expressions: `give potion {1 + 1}` and
  `give potion level` are legal.
* Every item id must exist in `game.json`; an unknown id is a compile error.
* `heal`/`restore` are clamped to the maximum HP/MP.

---

## 14. Music changes

**File:** `scripts/music_switch.gfs` (village trigger at `(14,8)`).
**Shows:** `music <name>`, `music stop`.

```gfs
# scripts/music_switch.gfs
# Recipe 7: music changes and stopping music.
music forest
say "The woods hum with an old song."
music battle
say "Drums answer from the dark."
music stop
say "Silence."
```

**Notes:**

* Every name must exist in `game.json`'s `music` table (except `stop`).
* Music is applied by the UI loop between frames, so a `music` command takes
  effect just after the current command yields.
* Repeating the track that is already playing is skipped.
* Define `title` and `battle` tracks to get title-screen and battle music for
  free. Maps also select music (`"music": "village"`), used on arrival; a script
  `music` overrides it.
* Audio is best-effort: no backend means silence, never an error.

---

## 15. One-time trigger

**Files:** `scripts/one_time.gfs`, trigger at village `(3,8)`.
**Shows:** `"once": true`, and a script body without any guard.

```gfs
# scripts/one_time.gfs
# Recipe 8: one-time trigger body (the map trigger has "once": true).
say "You push aside the ash-caked roots and find a pouch."
give potion 1
notify "Found: Potion x1"
set flag.cache_found = true
```

```json
"triggers": [
  { "id": "cache", "x": 3, "y": 8, "mode": "enter", "once": true,
    "script": "scripts/one_time.gfs" }
]
```

**Notes:**

* The engine marks the trigger fired **before** running the script and stores it
  in the save; it never fires again for that save, even if the script fails.
* `"mode": "enter"` fires on stepping onto the tile; `"mode": "interact"` fires
  on Confirm while standing on it.
* The trigger tile must be walkable and cannot share a tile with an exit, an
  NPC, or another trigger.
* If the pickup should be repeatable, drop `"once"` and guard with a flag (or
  use no flag for an infinite source).
* The script still sets a flag here because later dialogue may want it; `once`
  is what enforces one-time behaviour.

---

## 16. First-visit intro guard

**Files:** `scripts/intro.gfs` plus the map's `"on_enter"`.
**Shows:** the `flag.intro_seen` pattern for one-time map intros.

```gfs
# scripts/intro.gfs
# Recipe 9: first-visit intro guard, run from the map's "on_enter" hook.
if flag.intro_seen
    return
end

set flag.intro_seen = true
music village
say "Narrator" "Welcome to the recipe village."
say "Narrator" "Each script in this package is a cookbook recipe."
notify "Read docs/cookbook.md, then edit these files."
```

```json
"on_enter": "scripts/intro.gfs"
```

**Notes:**

* `on_enter` runs when the map becomes active through normal movement (new game
  on the start map, or walking onto an exit into this map). It does **not** run
  after a script `warp` and does not run when loading a save.
* The guard flag is what makes it a *first visit* intro, not the hook itself.
  `flag.*` is shared across maps in one scenario — use distinct names
  (`flag.forest_intro_seen`) per map.
* Set the flag before the `say` lines so a script error cannot replay the intro
  on every entry.

---

## 17. Branching NPC dialogue

**File:** `scripts/branch.gfs` (NPC `rowan` at `(6,6)`).
**Shows:** `if` / `elif` / `else` / `end` chains keyed on flags.

```gfs
# scripts/branch.gfs
# Recipe 10: branching NPC dialogue with if / elif / else.
if flag.quest_done
    say "Rowan" "The hearths are warm again!"
elif flag.warden_defeated
    say "Rowan" "You carry the shard! Show the Elder."
elif flag.quest_started
    say "Rowan" "The woods are dangerous. Take a potion."
else
    say "Rowan" "Ash falls like grey snow."
    say "Rowan" "Talk to the Elder in the plaza."
end
```

**Notes:**

* Order matters: test the most advanced state first (`quest_done` before
  `warden_defeated` before `quest_started`).
* Unset flags are `0` (falsy), so the `else` branch is the "never talked" state.
* Keep lines short because dialogue wraps; `\n` forces a new wrapped line.
* Add `give potion 1` inside a branch if the villager should actually hand one
  over; give it a separate one-time flag if it must happen once.

---

## 18. Portable `exec` with `os`

**File:** `scripts/oracle.gfs` (NPC `oracle`), manifest
`"permissions": { "exec": true }`.
**Shows:** `os`, platform branching, `exec`, `exec.exit` fallback.

```gfs
# scripts/oracle.gfs
# Recipe 11: portable exec guarded by os, with a fallback when denied.
# game.json must declare: "permissions": { "exec": true }
say "Oracle" "You walk the realm of {os}, little wanderer."

if os == "windows"
    exec "echo Hello from %COMPUTERNAME%!"
else
    exec "echo Hello from $(hostname)!"
end

if exec.exit == 0
    say "Oracle" "The machine answered."
else
    notify "The Oracle's machine stays silent."
end
```

The verification package's combined permissions block is
`"permissions": { "exec": true, "files": "write" }`: `exec` enables this
recipe, `files: "write"` is used by recipe 19.

**Notes:**

* `os` is `"windows"`, `"linux"` or `"macos"`.
* `exec` runs through `cmd.exe /C` on Windows and `/bin/sh -c` on POSIX. The
  commands above are each native to their platform.
* The engine shows the command output in a modal panel and resumes when it is
  closed; `exec.exit` is the exit code (`-1` when blocked or timed out).
* If the player denies permission, `exec` is not run, the panel says blocked,
  `exec.exit` is `-1`, and the fallback branch plays. **Always** provide that
  fallback.
* Never interpolate untrusted text into the command. See
  [security.md](security.md#3-exec-in-detail).
* A portable minimal version that works everywhere (used by Emberfall):

```gfs
exec "echo Hello from Emberfall!"
if exec.exit == 0
    say "Oracle" "The machine answered: Hello from Emberfall!"
else
    say "Oracle" "No matter. The words are not for everyone."
end
```

---

## 19. File read/write with fallback

**File:** `scripts/file_io.gfs` (NPC `scribe`), manifest
`"permissions": { "files": "write" }` (write implies read).
**Shows:** `read_file`, `write_file`, `fs.ok`, `var.*`.

```gfs
# scripts/file_io.gfs
# Recipe 12: file read/write with a fallback.
# game.json must declare: "permissions": { "files": "write" }
read_file "cookbook_note.txt" -> var.note
if fs.ok
    say "Scribe" "The note says: {var.note}"
else
    say "Scribe" "There is no note yet. Writing one."
    write_file "cookbook_note.txt" "Written by a GlyphForge scenario.\n"
    if fs.ok
        notify "Note written."
    else
        notify "The ink is dry (permission denied or path unwritable)."
    end
end
```

**Notes:**

* Paths are relative to the engine's working directory, used as given. There is
  no sandbox root.
* `read_file` reads at most 256 KiB; a missing/large file yields `""` and
  `fs.ok = false`. Its destination must be `var.<name>` or `flag.<name>`.
* `write_file` does not create parent directories. Write to a file name in the
  current directory (as above) or document the directory.
* When permission is denied or the operation fails, `fs.ok` is false and the
  scenario continues; branch on it so the player is never stuck.
* File access is dangerous. Request it only if the scenario genuinely needs it,
  and read [security.md](security.md) first.

---

## 20. Multi-map travel

**Files:** `maps/village.json`, `maps/forest.json`, `maps/ruins.json` exits.
**Shows:** `exits` with `to`/`tx`/`ty`/`facing`.

`maps/village.json` — an exit tile at `(18,4)` that leads to the forest:

```json
"exits": [
  { "x": 18, "y": 4, "to": "forest", "tx": 2, "ty": 4, "facing": "up" }
]
```

`maps/forest.json` — back to the village and on to the ruins:

```json
"exits": [
  { "x": 10, "y": 8, "to": "village", "tx": 17, "ty": 4, "facing": "down" },
  { "x": 18, "y": 4, "to": "ruins", "tx": 10, "ty": 7, "facing": "up" }
]
```

`maps/ruins.json` — one way back:

```json
"exits": [
  { "x": 10, "y": 8, "to": "forest", "tx": 17, "ty": 4, "facing": "down" }
]
```

Checklist:

* The exit tile and both target tiles must be **walkable**.
* `ty` is a row; rows are 0-based and the border may be solid.
* The target map's id must match its file name.
* On arrival, the target map's `on_enter` runs and an `enter` trigger on the
  arrival tile fires. Place exits and arrival triggers on different tiles to
  avoid surprising double events.
* The packer warns if an exit target lands on a tile occupied by an NPC.
* For conditional travel (quest gates), use a trigger + `warp` instead of an
  exit (recipe 2).

---

## 21. Save-friendly design

Save files persist `flag.*`, stats, inventory, progression (class, learned
skills, skill points, equipment), the party and fired one-time triggers. They do
**not** persist `var.*` values, the current script frame, dialogue, battle state
or the command-output panel. Design around that:

1. **Put persistent progress in `flag.*`**, not `var.*`. A quest that stores
   "stage" in `var.stage` loses it on load.
2. **Use one flag per fact.** `flag.quest_stage = 2` is fine, but multiple
   boolean flags are easier to branch on and to inspect in `--replay` output.
3. **Do not save mid-event.** Saving is only possible in exploration; Save
   refuses (`You cannot save right now.`) while a script, dialogue, choice,
   wait, battle or command output is active. A player cannot save in the middle
   of your cutscene, so you do not need to serialize mid-cutscene state.
4. **Make scripts idempotent after load.** A loaded save resumes in exploration
   at the saved tile; no `on_enter`/trigger re-fires. Scripts the player talks to
   again should re-check flags first (recipes 1, 15, 17).
5. **One-time triggers are stored separately** in the save
   (`fired_triggers`), so `"once": true` survives loads even without a flag.
   Still set a flag if the event must change later dialogue.
6. **`take` and stat arithmetic are clamped**, so an edited save cannot
   underflow gold/HP. Do not rely on that for logic; check before subtracting.
7. **Profile data (playtime, battles, achievements) is separate.** It lives in
   `saves/profiles/<game-id>.json` and survives New Game; do not confuse it with
   save slots.
8. **Test save/load.** Play to a milestone, save, load from the title's
   Continue/Load, and verify flags/dialogue branches. `--saves DIR` gives you
   isolated save directories for tests.

---

## 22. Testing a scenario headlessly

Put the actions in a text file such as `tests/replay/my_scenario.txt` (or a
scratch file outside the repository).

1. Validate the package:

   ```powershell
   .\build\glyphforge.exe --pack mygame
   .\build\glyphforge.exe --check mygame.zip
   ```

2. Write an actions file. One action per line; blank lines and `#` comments are
   ignored. Actions: `up`, `down`, `left`, `right`, `confirm` (aliases `enter`,
   `space`), `cancel`/`esc`, `menu`/`pause`, `pageup`, `pagedown`, `theme`,
   `inventory`, `skills`, `achievements`. Anything after a space is ignored.

   ```text
   # my_scenario.replay
   confirm
   confirm
   up
   right
   confirm
   ```

3. Replay it and read the final JSON snapshot:

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --seed 7 --saves scratch-saves
   ```

   The snapshot includes `state`, position, `flags`, `inventory`, `progression`,
   `party`, `profile`, player stats, `last_battle_result` and `music`. Use
   `--trust` only if the scenario needs dangerous permissions; without it they
   are denied.

4. Add `--frames` to print the rendered screen after every action:

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --frames --seed 7
   ```

   This is the fastest way to see the actual layout, dialogue text and choices
   without a terminal (fixed 100×30 canvas).

**Tactical battles need three confirms per player turn:** confirm to skip/move,
confirm to pick Attack (or navigate the action menu first), confirm to pick the
target. Enemy turns advance automatically. See
[demo-walkthrough.md](demo-walkthrough.md) for working end-to-end replay files.

More on the snapshot fields and a QA loop:
[troubleshooting.md](troubleshooting.md#debugging-with-replay-and-frames).

---

## 23. Validate, pack and playtest in Studio

The in-app editor performs the same pipeline without a terminal workflow:

1. `glyphforge --studio` (or `N` in the scenario picker). Studio edits
   directories under `games/` that contain `game.json`.
2. Edit the manifest (`F1` opens help), maps (`F6`), scripts (`F7`) and game
   data (`F8`). `F2` saves everything.
3. `F3` **Validate** — packs in memory, loads the package and compiles every
   script; problems are listed in a scrollable error modal.
4. `F4` **Pack** — validates and writes `games/<id>.zip`.
5. `F5` **Playtest** — validates, packs, then the host runs the scenario and
   returns to Studio.

Studio never runs scenario content during validation and never needs Python.
The full key map is in [studio.md](studio.md) and
[controls.md](controls.md#studio-in-app-scenario-editor).

---

## Verification note

The scripts above are the 18 `.gfs` files of the verification package, with the
matching manifest/map fragments. The package was built with:

```powershell
.\build\glyphforge.exe --pack .coord\docs3\cookbook\pattern
# Packed pattern (27 files) -> .coord\docs3\cookbook\pattern.zip
.\build\glyphforge.exe --check .coord\docs3\cookbook\pattern.zip
# GlyphForge 1.1.0 scenario check ... maps: 3, scripts: 18, music: 5, items: 6,
# enemies: 3, skills: 5, classes: 2, actors: 1, achieves: 3, encounters: 2,
# perms: DANGEROUS (exec or file access requested), compiled: 18 programs
# OK
```

The dangerous-permission recipes (18, 19) are why the package reports
`DANGEROUS`; `--replay` runs of it need `--trust` for those branches.
