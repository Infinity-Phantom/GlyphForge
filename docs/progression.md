# Progression reference: classes, levels, skills and achievements (GlyphForge 1.1)

GlyphForge 1.1 adds character progression on top of the 1.0 exploration/RPG
base: classes with stat bonuses and per-level growth, XP and level-ups with
skill points, a learnable skill tree, persistent achievements, and a
per-scenario profile with playtime and battle statistics.

This page is derived from `src/game/profile.cpp`, the session progression code
(`src/game/session_battle.cpp`, `src/game/session_core.cpp`) and the screens in
`src/game/render.cpp`. JSON field definitions are in
[scenario-format.md](scenario-format.md#36-skills); battle use of skills is in
[combat.md](combat.md); equipment bonuses are in [inventory.md](inventory.md).

## 1. Classes

A scenario may define zero, one or many `classes` in `game.json`.

* **Zero classes** — no class-select screen; the player uses the builtin
  "Wanderer" (no bonuses, growth 8/4/2/1, move 3, range 1).
* **One class** — no class-select screen; a new game starts directly with that
  class (its starting skills are learned).
* **Two or more classes** — New Game opens a class-select screen first.
  Up/Down selects, Enter confirms. The chosen class's `skills` are added to the
  learned set, and its colour is used for the player's battle unit.

The initial `player.class` from the manifest is only a default/preview; the
class chosen at the class-select screen (or via `set_class`) wins and is stored
in the save as `progression.class`.

`set_class <class-id>` from a script changes class at any time: the new class's
skills are added to the learned set (existing learned skills are kept, nothing
is removed), derived stats are recalculated and **HP/MP are refilled**. This
lets a scenario offer advanced classes or job changes.

## 2. Levels and XP

| Rule | Value |
| --- | --- |
| Starting level | `player.level` (manifest, default 1; the session clamps to `1..99`) |
| XP source | battle rewards: the sum of defeated enemies' `xp` |
| XP to next level | `level * 20` (level 1→2 needs 20, 2→3 needs 40, ...) |
| On level-up | level +1, **+1 skill point**, all derived stats recalculated, HP/MP refilled |
| Multiple levels | XP is consumed in a loop, so a large reward can level up several times |
| Maximum | level 99 |

`gain_xp` is internal; scripts cannot add XP directly (`set xp = ...` only sets
the counter and does **not** level the player up). `set level = ...` changes the
level and recalculates derived stats, but does not award skill points or trigger
the level-up heal loop.

The level is shown in the HUD (`LvN`), the status/statistics screens and save
slot lines.

## 3. Derived stats

The player's effective stats are **derived**, not stored directly, every time
something changes:

```text
steps  = max(0, level - 1)

max_hp = player.hp  + class.bonus_hp  + steps * class.growth_hp
                    + equipment bonus_hp (each equipped item once)
                    + learned passive skill bonus_hp
max_mp = player.mp  + class.bonus_mp  + steps * class.growth_mp
                    + equipment bonus_mp + learned passive bonus_mp
atk    = player.atk + class.bonus_atk + steps * class.growth_atk
                    + equipment bonus_atk + learned passive bonus_atk
def    = player.def + class.bonus_def + steps * class.growth_def
                    + equipment bonus_def + learned passive bonus_def
speed  = player.speed + class.bonus_speed + steps * class.growth_speed
                    + equipment bonus_speed + learned passive bonus_speed

move   = class.move      (no class -> builtin Wanderer: 3)
range  = class.range     (no class -> builtin Wanderer: 1)
```

Details and clamps:

* **Class lookup**: `progression.class` when non-empty, otherwise
  `player.class`; an empty or unknown class id falls back to the builtin
  Wanderer (no bonuses, growths 8/4/2/1/0, move 3, range 1).
* **Equipment**: bonuses come only from equipped weapon/armor/accessory items
  (`progression.equipment`). Each item id counts once even if a corrupt save
  put it in several slots. Skills granted by equipment are usable in battle,
  but a passive skill granted by equipment does **not** add its stat bonus —
  only **learned** passive skills do (see §5).
* **Clamps**: `max_hp >= 1`, `max_mp/atk/def/speed/move >= 0`, `range >= 1`.
  All values fit in a normal `int`.
* When stats are recalculated for a non-level-up reason (equip, unequip,
  learning a passive, loading a save), current HP/MP are clamped to the new
  maxima. New game, class change and level-up refill HP/MP to full.

### 3.1 Party actors

Actors are derived the same way but simpler:

```text
max_hp = actor.hp + class.bonus_hp + (actor.level - 1) * class.growth_hp
... and the same for mp/atk/def/speed ...
move   = class.move, range = class.range
```

Actors use **their own fixed `level`** from the manifest (they do not gain XP),
plus the bonuses of their `class` (or the Wanderer fallback). They have no
equipment or learned skill tree of their own; their `skills` list is what they
bring to battle.

### 3.2 Where the numbers come from

| Screen | Shows |
| --- | --- |
| HUD (top bar) | name, level, HP/MP, gold, playtime |
| Status (pause menu → Status) | derived stats, class, equipment and known skills |
| Statistics (pause menu → Statistics) | profile stats and current session metrics |
| Skills (`K`) | skill points, tree, requirements, passive bonuses |

## 4. Skill points

Skill points are spent to learn skills. They come from:

* `player.skill_points` at the start of a new game;
* **+1 per level-up**;
* the script command `gain_skill_points <expression>` (positive amounts only).

They are stored in the save (`progression.skill_points`) and shown at the top
right of the skills screen.

## 5. Skill trees

### 5.1 What is in the tree

The skills screen (`K` from exploration, or pause menu → Skills) lists **every**
skill defined in the manifest's `skills` array, in manifest order. Skills are
**not restricted by class**: classes only provide starting skills, so any class
can learn any skill whose requirements are met. This keeps scenarios simple and
lets a Mage buy a Warrior's passive if the scenario allows it.

Markers in the list:

| Marker | Meaning |
| --- | --- |
| `[x]` | learned (in `progression.learned_skills`) |
| `[E]` | granted by equipped equipment (usable in battle, not "learned") |
| `[+]` | currently learnable (all requirements met, enough points) |
| `[ ]` | locked (learned prerequisites, level or points missing) |

The detail pane shows kind, target, shape, cost, required level, MP cost,
cooldown, range/area/power, prerequisites, passive bonuses and the description.
Up/Down moves the cursor, PageUp/PageDown jumps eight rows, Enter tries to learn
the highlighted skill, Esc returns.

### 5.2 Learning requirements

A skill can be learned when **all** of these hold:

1. it exists and is not already learned;
2. **every** id in `requires` is already learned;
3. the player's level is at least the skill's `level` (values below 1 are
   treated as 1);
4. the player has at least the skill's `cost` skill points.

Learning deducts `cost` points, inserts the skill into the learned set, and
recalculates derived stats (so passive bonuses apply immediately). Failure
shows the reason as a toast and changes nothing. Learning is saved with the
save file.

### 5.3 Active and passive skills

* `kind: "active"` — appears in the battle Skills menu and costs MP/cooldown.
* `kind: "passive"` — never appears in battle; while learned it contributes its
  `bonus_hp/mp/atk/def/speed` to the derived stats. (A passive granted by
  equipment is usable for nothing and adds no bonus; it is only listed as
  `[E]` for information.)

The same skill can be both granted by equipment (active use) and learned; the
`[x]` marker wins and the bonuses still apply once.

### 5.4 Learning from scripts

```gfs
gain_skill_points 2
learn_skill cleave
notify "Skill points left: {skill_points}"
```

`learn_skill` applies exactly the same validation as the UI and shows the
failure reason as a toast; it never deducts on failure. `set_class` also grants
the class's starting skills for free (they are examples/templates, not part of
the skill-point economy).

## 6. Achievements

Achievements are scenario-defined milestones. They form a tree with `parent`,
can be `hidden`, and are persisted in the per-scenario **profile** (not in the
save), so they survive New Game, deleting saves and starting over.

### 6.1 Unlocking

Scripts unlock them:

```gfs
achievement first_steps
achievement boar_slayer
```

* The id must exist (the compiler checks it).
* Unlocking is **idempotent**: unlocking an already-unlocked achievement is a
  no-op (no toast, no error).
* If the achievement has a non-empty `parent`, the parent must already be
  unlocked; otherwise the unlock fails with a toast explaining the requirement
  and nothing changes. (The loader only checks that the parent exists, not for
  cycles.)
* A new unlock shows `Achievement unlocked: <name>!` and immediately writes the
  profile.
* `hidden: true` hides the achievement (and its subtree rows) on the
  achievements screen until it is unlocked; its children are also hidden while
  they are locked.

### 6.2 The achievements screen (`Y`)

Open with `Y` from exploration or pause menu → Achievements.

* The tree is laid out depth-first from the roots, indented by depth; each row
  shows `[x]`/`[ ]`, the achievement glyph and its name.
* The top-right counter shows `unlocked / total`.
* The detail pane shows name, locked/unlocked state, description and parent.
* Up/Down selects (scrolling when the list is long), PageUp/PageDown jumps,
  Esc returns. (Selecting is for reading; unlocking only happens through
  scripts.)

### 6.3 Persistence

Achievements live in `saves/profiles/<scenario-id>.json` under
`"achievements": [ "id", ... ]`; see
[scenario-format.md §9.3](scenario-format.md#93-profile-file). The profile is
loaded when the scenario session starts and saved on unlock, on new game, on
battle end, on manual save and when leaving the session. Because it is keyed by
scenario id, achievements are shared across all saves of that scenario.

## 7. Profile statistics and playtime

Every scenario keeps a **ProfileData** record:

| Field | Incremented when |
| --- | --- |
| `playthroughs` | the player starts a new game (after class choice) |
| `total_playtime_ms` | every tick while the session is not on the title screen |
| `steps` | every movement input in exploration (including attempts into walls — it counts inputs, not successful steps) |
| `battles_won` / `battles_lost` / `battles_fled` | at the end of a battle according to `battle.result` |
| `items_used` | each consumable used in the field or in battle |
| `deaths` | each battle defeat |
| `achievements` | each new unlock |

The **Statistics** screen (pause menu → Statistics) shows these totals plus the
current session's playtime and steps and the achievements count.
The HUD can show the current session playtime when `ui.show_playtime` is on.

Playtime is accumulated with the session tick (milliseconds) and saved in both
the slot (`playtime_ms`) and the profile (`total_playtime_ms`). The title screen
does not count toward playtime.

## 8. `random(min, max)`

The expression function `random(min, max)` returns a seeded random integer in
the inclusive range `[min, max]` (arguments are expressions; `min > max` is
swapped). It uses the session's RNG, so `--seed N` makes playthroughs
deterministic — useful for tests and replays.

```gfs
set var.gold_gift = random(5, 15)
set gold = gold + var.gold_gift
notify "You find {var.gold_gift} gold."
if random(1, 100) <= 10
    notify "A rare find!"
end
```

The same RNG is used by battle damage rolls, drop chances, AI `random` target
selection and flee rolls, so a fixed `--seed` fully determines a replay.

## 9. Example progression flow (verified)

The verified 1.1 docs example has two classes, two skill points and a skill
tree. A replay with `--replay --frames` on that package (class choice → use a
potion → learn a skill → open the achievements screen → save + load) produced:

* after choosing Warrior and deriving stats: `max_hp 83`, `max_mp 22`,
  `atk 16`, `def 9`, `speed 7` (base 60/20/8/4/6 + Warrior 15/0/4/3/1 + level-2
  growth 8/2/2/2/0 + Rusty Sword's `+2 atk`), exactly as the formulas above;
* learning `cleave` from the skills screen (skill points 2 → 1, tree marker
  `[x]`, `learned_skills` includes `cleave` and `slash`);
* using a Potion (`items_used 1`, inventory count decreased);
* `first_steps` unlocked from the map's `on_enter` script, shown in the
  achievements screen as `1 / 3`;
* a save/load round trip restored class, skill points, learned skills,
  equipment, inventory, flags and achievements (the load toast confirmed it).

More complete scripts using these commands are in
[script-reference.md](script-reference.md#9-complete-verified-scripts).

## 10. Limitations and notes

* XP and level-ups come only from battle victories; there are no quest XP
  rewards (use `set level`, `gain_skill_points` or scripted battles instead).
* Actors never level up; they are fixed by their manifest `level`.
* There is no class restriction on learning skills and no respec/refund: skill
  points spent are gone for that save. `set_class` keeps all learned skills.
* Passive bonuses from equipment-granted passives do not stack (only learned
  passives add stats).
* Achievements are per scenario id, shared by all its saves and playthroughs;
  deleting `saves/profiles/<id>.json` resets them.
* The profile is *not* a save: it stores aggregates and achievement ids only.
* `set level` is a scripting escape hatch; prefer battle XP for normal
  progression.
