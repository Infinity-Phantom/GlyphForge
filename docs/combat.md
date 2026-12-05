# Tactical combat reference (GlyphForge 1.1)

GlyphForge 1.1 replaces the 1.0 one-on-one duel with a **tactical grid battle**:
many party units versus many enemies, speed-based initiative, movement, melee
and ranged attacks, active skills with area shapes, items, defend, flee and
automatic disengagement, plus custom JSON AI for enemies.

This page documents the battle system as implemented in `src/game/battle.cpp`
and its session integration (`src/game/session_battle.cpp`), plus the scenario
data that configures it (`enemies`, `skills`, `encounters`, party actors).
Related pages: [scenario-format.md](scenario-format.md) for the JSON fields,
[script-reference.md](script-reference.md#battle) for the `battle` command and
battle result variables, [progression.md](progression.md) for stats/skills,
[customization.md](customization.md) for battle colours.

Every JSON/script fragment below comes from the verified 1.1 docs example
package (packed with `--pack`, checked with `--check`, driven with
`--replay --frames`).

## 1. Starting a battle

Battles only start from a script:

```gfs
battle boar_ambush      # encounter id: group, terrain, music, escape settings
battle boar             # enemy id: one enemy on the default grid
```

The argument is an enemy id **or** an encounter id (the compiler accepts either
and errors with `unknown enemy or encounter "x"`). A battle can be started from
any script, including NPC dialogue, triggers and `on_enter` hooks. While the
battle screen is active the script is paused; when the battle ends the script
resumes on the next line with `battle.result` set.

### 1.1 What fights

The battle always contains:

* the player (always player-controlled);
* every actor currently in the party (`party` in the manifest plus `join`), also
  player-controlled;
* for an encounter, the extra `allies` actor ids (also player-controlled,
  for this battle only);
* the encounter's `enemies` list, or the single enemy id — AI-controlled.

Party actors use the same stat derivation as the player (base stats + class
bonuses + growth for their level). Enemy combat stats come straight from the
enemy definition.

### 1.2 Encounter settings

```json
"encounters": [
  { "id": "warden_fight", "name": "The Warden", "music": "battle",
    "enemies": ["warden", "wisp", "wisp"], "allies": ["lyra"],
    "can_flee": true, "escape_distance": 7,
    "terrain": [
      "..............",
      "....#....#....",
      "..............",
      "..............",
      "..............",
      "....#....#....",
      "..............",
      ".............."
    ] }
]
```

| Setting | Default | Effect |
| --- | --- | --- |
| `enemies` | required | enemy ids; repeat an id for multiple copies |
| `allies` | empty | extra actor ids for this battle only (beyond the party) |
| `music` | none | track for this battle; if absent the `battle` music track is used; the previous track is restored afterwards |
| `can_flee` | `true` | whether Leave can end the battle as `"flee"` |
| `escape_distance` | `7` | distance used by Leave and automatic disengagement |
| `terrain` | empty | battle grid rows of `#` (solid) and `.` (floor); 1..30 columns × 1..14 rows |

## 2. The battlefield

* Default grid: **14×8** when no terrain is given. With `terrain` the grid is
  exactly the terrain's size (up to 30×14 in scenario data).
* `#` cells are solid: they are drawn as `#`, block movement and cannot hold a
  unit. All other cells are floor.
* Grid coordinates are 0-based: x grows right, y grows down.
* **Placement** is automatic. Party units fill free cells starting near the
  middle of the left half and moving leftwards, centred vertically; enemies fill
  free cells starting near the middle of the right half and moving rightwards.
  On a 14×8 grid the party starts around column 6 and enemies around column 7,
  on row 3, so a default battle starts with the sides close together. Solid
  tiles and already-used cells are skipped. If there are not enough free cells
  to place everyone the battle cannot start (`not enough free cells to place
  battle units` — practically only possible on tiny terrains).

The battle screen shows the grid in a framed box, a **Status** panel (turn
order and each living unit's HP/MP), a **Log** panel and a phase-dependent
**Action** panel, with the hint line at the bottom. Example frame captured with
`--replay --frames` (100×30 terminal) from a one-enemy probe battle:

```text
 Battle: Weakling                                                                           Round 1
 ┌──────────────┐ ┌ Status ───────────────────────────────────────────────────────────────────────┐
 │              │ │Turn order: [1 Champion] > 2 Weakling                                          │
 │              │ │───────────────────────────────────────────────────────────────────────────────│
 │              │ │@ Champion 100/100 HP 20/20 MP                                                 │
 │      @w      │ │w Weakling 1/1 HP 0/0 MP                                                       │
 │              │ │                                                                               │
 │              │ │                                                                               │
 │              │ │                                                                               │
 │              │ │                                                                               │
 └──────────────┘ └───────────────────────────────────────────────────────────────────────────────┘
 ┌ Log ───────────────────────────────────────────────────────────────────────────────────────────┐
 │Weakling begins!                                                                                │
 │Champion's turn.                                                                                │
 │                                                                                                │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 ┌ Action ────────────────────────────────────────────────────────────────────────────────────────┐
 │[ Attack ]  Skills   Items   Defend   Leave                                                     │
 │                                                                                                │
 │                                                                                                │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 Up/Down: choose  Enter: confirm  Esc: back
```

A 100×30 or larger terminal is recommended. The screen adapts to smaller
terminals (the status panel is hidden when narrow, the log shrinks, panels are
skipped when there is no room), but the tactical view is cramped below
roughly 80×24.

## 3. Turns, initiative and rounds

* At the start of a battle every living unit is ordered by **descending
  `speed`** (stable: ties keep the unit order, party units before enemies).
* Each unit acts once per **round**; when the order is exhausted a new round
  begins, the order is rebuilt from the living units and the round counter
  increments. The header shows `Round N` and the status panel shows the
  remaining turn order as numbered unit names, e.g.
  `Turn order: [1 Champion] > 2 Weakling`; the active unit is bracketed and
  the order follows the initiative order.
* Defeated units are skipped.
* At the **start of a unit's own turn** its `defending` flag clears and each of
  its skill cooldowns decreases by 1. A unit with `speed` 0 still acts, just
  later.
* Battle ends immediately when one side is wiped out, or when the party
  disengages (see §7). There is no simultaneous resolution.

### 3.1 A player unit's turn

1. **Movement phase.** The cursor starts on the unit. The reachable cells
   (shortest path cost ≤ `move`) are marked with `.`.
   * Arrow keys move the cursor; Enter on a reachable cell moves the unit there
     along the shortest path (movement is instantaneous, not animated);
     Enter on the unit's own cell opens the action menu without moving.
   * Esc opens the action menu directly ("skip movement").
   * Enter on an unreachable cell logs `Cannot reach that cell.`
2. **Action menu** — `Attack`, `Skills`, `Items`, `Defend`, `Leave`.
   * Up/Down selects, Enter confirms. Esc returns to movement; if the unit has
     already moved, the move is undone so you can choose a different position
     before committing an action.
   * Choosing `Attack` while no living enemy is inside the unit's `range` keeps
     this menu open and logs `No target in range.` (it does not open an empty
     target-selection screen). You can then pick a skill/item, Defend/Leave, or
     press Esc to undo the move and reposition.
3. The chosen action **ends the unit's turn** (Attack, skills, items, Defend,
   successful or failed Leave). Movement alone does not.

Actors in the party are player-controlled exactly like the player.

### 3.2 An enemy unit's turn

AI units wait a short delay (350 ms) and then act automatically; the screen
shows the phase `Enemy turn`. The AI rule system is described in §8.

## 4. Movement

* Movement uses **8-direction BFS** over the grid: up, down, left, right and the
  four diagonals all cost 1 per step (Chebyshev movement).
* A unit can move up to its **`move`** value (class `move` for the player and
  actors, enemy `move` for enemies); paths avoid solid tiles and cells occupied
  by living units (the mover's own starting cell is allowed).
* The preview `.` marks all cells reachable within that budget.
* Diagonal steps are always allowed, including when both orthogonal neighbours
  are blocked; there is no corner-cutting rule.
* Movement does not consume the action; after moving the action menu opens.

## 5. Attacks and damage

* Basic **Attack** targets one enemy within the attacker's **`range`**
  (Chebyshev distance: `max(|dx|, |dy|)`), using the class `range` for the
  player and actors and the enemy `range` for enemies.
* Attack damage:

  ```text
  base    = attacker.atk * 2 + skill.power - target.def
  damage  = max(1, base + random(-1, +1))        # basic attack uses power 0
  defending: damage = max(1, ceil(damage / 2))
  ```

  The random term is a seeded RNG roll, so `--seed` makes it reproducible.
  Damage is then applied to HP (and to the battle damage counters); the log
  reports the applied amount.
* Every action ends the unit's turn even if it did nothing (a failed flee or a
  target that vanished).

## 6. Skills

Skills are defined in the manifest ([scenario-format.md §3.6](scenario-format.md#36-skills)).
Only **`kind: "active"`** skills appear in the battle Skills menu; passive
skills never do (they only contribute stat bonuses while learned).

### 6.1 MP and cooldowns

* A skill costs `mp` MP; it cannot be selected when the unit has less MP
  (`Not enough MP.`).
* `cooldown: N` means the skill cannot be used for the next **N of the
  caster's own turns**; using it sets the cooldown, and it decrements at the
  start of each of the caster's turns. `0` = usable every turn.
* A skill whose cooldown is not ready is shown dimmed in the list and logs
  `<skill> is not ready yet.` if selected.

### 6.2 Targets

| `target` | Target selection | Effect |
| --- | --- | --- |
| `enemy` | choose a cell within `range`; the area must contain at least one living hostile | damage every living hostile in the area |
| `tile` | same targeting as `enemy` | identical resolve to `enemy`; kept for authoring clarity |
| `ally` | choose a cell within `range`; the area must contain at least one living ally | heal every living ally in the area for `power` |
| `self` | no target step; cast on the caster | heal the caster for `power` |

Healing never raises HP above the target's maximum. `power` is added for damage
(see §5) and is the heal amount for healing skills. A skill with a positive
`power` and `target: enemy` therefore does more damage than a basic attack; a
`power` of 0 is a normal attack with a different range/shape.

### 6.3 Shapes and area

The target cell focuses the effect; `area` sizes it:

| `shape` | Effect cells |
| --- | --- |
| `single` | just the targeted cell (`area` ignored) |
| `radius` | every cell within Chebyshev distance `area` of the target (a square of side `2*area+1` centred on the target) |
| `line` | a straight beam from the caster through the target, `max(|dx|,|dy|) + area` cells long (starting one step from the caster). If the target is not on a straight orthogonal/diagonal line, the beam snaps to the dominant axis |
| `cross` | the target plus four orthogonal arms of length `area` |

The area preview is drawn with `*` while targeting; range cells are drawn with
`.`; the cursor cell is underlined. The target must be within `range` even for
`radius`/`line`/`cross` skills. Whether a cell is solid does not matter for
skills — cells are affected by coordinate only.

## 7. Items, defend, leave and disengage

### 7.1 Items

The **Items** menu lists only held `heal`/`mana` consumables. Using one heals or
restores the **active unit** by the item's `amount`, consumes one, counts toward
the profile's `items_used`, ends the turn, and logs the use. Other item kinds
are not usable in battle (`That item cannot be used.`).

### 7.2 Defend

`Defend` sets the defending flag: incoming damage is halved (rounded up, minimum
1) until the start of that unit's next turn. Defending also clears when the unit
starts its next turn; it does not stack. Defend ends the turn.

### 7.3 Leave (flee)

`Leave` attempts to end the battle as a retreat:

* if `can_flee` is false, it always fails (`There is no escape from this
  battle.`) and ends the turn;
* if the distance to the nearest living enemy is **at least**
  `escape_distance`, the escape succeeds automatically;
* otherwise there is a **50 %** chance (seeded roll) of success.

A successful escape ends the battle with `result = "flee"`; a failure ends the
turn. Party units are not removed or repositioned — the battle simply ends.

### 7.4 Automatic disengagement

After every unit action and at the end of each round the engine checks the
distance between every living party unit and every living enemy. If **every**
living party unit is farther than `escape_distance` from **every** living enemy,
the battle ends immediately as `"flee"` and logs
`The party disengages from the battle.` This is what makes "run away and end the
fight" work even without pressing Leave: keep everyone far enough away for one
action/round boundary.

## 8. AI rules

Enemies act with an ordered list of rules in `enemies[].ai`. A rule has
`when` (optional condition), `action`, `target` and `skill`:

```json
"ai": [
  { "when": "self.hp_pct < 30", "action": "flee" },
  { "when": "distance > 2", "action": "move", "target": "nearest" },
  { "action": "skill", "skill": "spark", "target": "weakest" },
  { "action": "attack", "target": "nearest" }
]
```

Evaluation, at the start of the AI unit's turn:

1. Rules are tried **in list order**. `priority` is parsed and range-checked but
   currently has no effect — put important rules first.
2. The rule's `target` selector is resolved first (`nearest` is the default).
   An invalid selector value makes the whole rule be skipped (but is also a
   load-time validation error, so it cannot ship).
3. If `when` is present it is evaluated against that target. An empty `when`
   means "always". An expression that fails to parse or references an unknown
   variable makes the parser fail and the **rule is skipped** — `when` is not
   validated by `--check`.
4. The first rule whose condition is truthy and whose action is applicable wins.
   Inapplicable actions are skipped: `skill` with a missing/unknown skill, a
   passive skill, insufficient MP or an active cooldown; `attack`/`move` with no
   living hostile target.
5. If no rule applies, the enemy falls back to **attack the nearest hostile**.

### 8.1 Condition language

A small integer-only expression language (separate from GFS):

```text
or        := and (('||' | 'or') and)*
and       := unary (('&&' | 'and') unary)*
unary     := ('!' | 'not' | '-') unary | comparison
comparison:= primary (('<'|'<='|'>'|'>='|'=='|'!='|'=') primary)?
primary   := number | variable | '(' expr ')'
```

Variables:

| Variable | Value |
| --- | --- |
| `self.hp`, `self.max_hp`, `self.mp`, `self.max_mp` | the acting unit's current/max values |
| `self.hp_pct`, `self.mp_pct` | integer percentages (`hp * 100 / max`) |
| `target.hp`, `target.max_hp`, `target.mp`, `target.max_mp` | the selected target's values |
| `target.hp_pct`, `target.mp_pct` | integer percentages of the target |
| `distance` | Chebyshev distance from the actor to the selected target |
| `round` | current round (1-based) |
| `allies_alive` | living units on the actor's side (including itself) |
| `enemies_alive` | living units on the other side |
| `true`, `false` | 1 / 0 |

`target.*` and `distance` require a living selected target; if the selector
returns nothing, the rule is skipped. Comparisons return 1/0; arithmetic beyond
unary minus and comparisons is not available. `=` is accepted as equality (for
convenience); `==` also works.

### 8.2 Actions

| `action` | Behaviour |
| --- | --- |
| `attack` | approach the target until within the actor's `range`, then make a basic attack; if it still cannot reach, wait |
| `skill` | cast the named active skill. `self`-target skills are cast immediately; `ally` skills heal the caster when `target` is `self`, otherwise the most injured living ally in range (the selectors can only return hostiles or the caster); `enemy`/`tile` skills target the selected hostile, approaching into skill `range` first; waits if it cannot cast |
| `move` | move as close as possible to the selected target (up to `move` cells) without acting; logs `moves` |
| `flee` | move to the reachable cell that maximises distance from the nearest hostile; wait if no cell improves the situation |
| `wait` | do nothing and end the turn |

AI units never use items or defend.

## 9. Ending a battle

| Outcome | Condition | `battle.result` | Session behaviour |
| --- | --- | --- | --- |
| Victory | all enemies have 0 HP | `"win"` | XP/gold/drops granted, `battles_won` incremented |
| Defeat | all party units have 0 HP | `"defeat"` | HP stays 0, `battles_lost` and `deaths` incremented, no game over |
| Flee | successful Leave or automatic disengage | `"flee"` | `battles_fled` incremented |

When the battle finishes the session immediately leaves the battle screen,
copies the player unit's current HP/MP back to the player, restores the previous
music, records `battle.rounds`, `battle.damage_dealt` and `battle.damage_taken`
and resumes the paused script. There is no separate "press Enter to dismiss the
victory screen" step: rewards appear as toasts, and the script's
`battle.result` handling runs right away. The battle log's last entries (for
example `All enemies are defeated. Victory!`) are part of the battle log if it
was visible before the transition.

### 9.1 Rewards

On victory, for every defeated enemy definition:

* `xp` and `gold` are summed and granted;
* each `drops[]` entry rolls its `chance` (`0.0..1.0`) independently and adds
  one item on success;
* XP may trigger one or more level-ups (see
  [progression.md](progression.md#2-levels-and-xp)); drops/gold are toasted.

Enemies that were not defeated give nothing. Encounter `allies` are party units
and never give rewards.

## 10. Controls

### 10.1 Keyboard

| Context | Keys |
| --- | --- |
| Movement phase | Arrows move the cursor; Enter/Space: move to the cursor or open the menu on the unit's cell; Esc: open the action menu (skip movement) |
| Action menu | Up/Down select; Enter/Space confirm; Esc undo a pending move and return to movement (if no action has been committed) |
| Skills list | Up/Down select; Enter/Space cast or start targeting; Esc back |
| Items list | Up/Down select; Enter/Space use; Esc back |
| Target phase | Arrows move the cursor (clamped to the grid); Enter/Space confirm; Esc cancel (back to the menu or skills list) |
| Enemy turn | No input; the AI acts after a short delay |
| Finished | Session leaves the battle automatically |

### 10.2 Mouse

Mouse clicks work in the **movement** and **target** phases (a click does not
hover-highlight):

* a click on a grid cell first moves the battle cursor there, then confirms —
  in the movement phase this walks/opens the menu exactly like Enter; in the
  target phase it confirms the target;
* clicks outside the grid, in menus, during the enemy turn or after the battle
  are ignored;
* the grid's top-left cell is terminal cell (2, 2).

Mouse support is optional: the whole battle is playable by keyboard.

### 10.3 In battle the game is paused

While the battle screen is active, exploration input and scripts are paused.
Saving is not possible during a battle (the save menu is only reachable from
exploration/pause). Quitting the scenario loses the battle.

## 11. Battle UI and colours

The battle screen uses the scenario's `ui.palette` roles (missing roles fall
back to monochrome ink):

| Element | Palette role(s) |
| --- | --- |
| header, title, log turn/system text | `accent` |
| general text, round counter | `text` |
| boxes, frames | `border` |
| panel background | `panel` |
| solid terrain | `grid` |
| cursor | `cursor` |
| movement/target range marks | `range` |
| area-of-effect marks | `area` |
| party units without their own colour | `player` (fallback `party`) |
| enemy units without their own colour | `enemy` |
| HP / MP text | `hp` / `mp` |
| damage log / damage panel | `damage` |
| healing log / victory title | `heal` |

A unit's own `color` (player class colour, actor `color`, enemy `color`) wins
over the party/enemy default. The active unit is bold; defending units are
underlined; the cursor cell is underlined and uses the cursor colour. See
[customization.md](customization.md) for palette examples.

## 12. Verification notes

The docs example package contains `boar_ambush` and `warden_fight` encounters
(terrain, second encounter with three enemies and an extra ally), a two-class
party setup and the AI rules shown above; it was packed with `--pack` and
accepted by `--check`. A separate one-enemy probe package was driven with
`--replay --frames --seed 7` to capture the battle screen and confirm:
initiative order, movement-phase range markers, the action menu, target
confirmation, a one-hit victory, rewards (XP/gold applied before the script
resumed), `battle.rounds`/`battle.damage_dealt`/`battle.damage_taken` values in
the script, and that the session leaves the battle screen as soon as the battle
ends. AI movement/attack/skill/flee branches and the flee/disengage rules are
implemented in `battle.cpp` as described above.

## 13. Limitations and authoring tips

* One battle at a time; a `battle` command can only start a battle when none is
  active (scripts are paused during battles, so this is natural).
* Terrain is limited to `#`/`.` (30×14) — no height, cover, hazards or
  destructible tiles.
* There is no flanking, facing or line-of-sight system; distance is Chebyshev.
* AI `when` expressions are not validated by `--check`: a typo silently skips a
  rule. Test AI behaviour with `--replay --frames`.
* `priority` is currently ignored; order the `ai` array carefully.
* Party actors do not gain XP or levels; their `level` is fixed in the manifest.
* A defeat never ends the game by itself; the script must recover. Always
  handle `battle.result == "defeat"` (warp to safety and heal).
* Balance tip: with the damage formula `atk*2 + power - def`, a point of DEF is
  worth roughly two points of ATK; consider it when tuning enemies.
