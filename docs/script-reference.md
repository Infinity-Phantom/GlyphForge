# GFS script language reference (GlyphForge 1.1)

GFS ("GlyphForge Script") is the event language of a scenario. Every
`scripts/*.gfs` file in a package is compiled when the scenario loads or is
checked; scripts are referenced by maps (`npcs[].script`, `triggers[].script`,
`on_enter`) and by `call`.

This reference documents the language as implemented in `src/game/script.cpp`
and the session runtime (`src/game/session_core.cpp`,
`src/game/session_battle.cpp`, `src/game/session_shell.cpp`). Related pages: the
package/map context is in [scenario-format.md](scenario-format.md); tactical
battles in [combat.md](combat.md); classes/skills/achievements in
[progression.md](progression.md); equipment in [inventory.md](inventory.md);
the dangerous commands in [security.md](security.md).

## 1. File structure

* UTF-8 text; LF or CRLF line endings. A leading UTF-8 BOM is accepted.
* One command per line. **Indentation is ignored** — it is for readability only.
* `#` starts a comment **outside string literals**; the rest of the line is
  ignored. There is no block-comment syntax.
* Blank and comment-only lines are ignored.
* Commands are bare words (`say`, `jump`, `battle`); IDs are bare words;
  player-visible text is double-quoted.
* A label is a line starting with `::` followed by a slug name.
* Package script paths must look like `scripts/name.gfs` and exist in the
  package.

A script ends when execution falls off its last line, at `return` from its
top-level frame, or at `end_game`. Every script is compiled completely even if
unreachable; a syntax error anywhere fails loading/`--check`.

### 1.1 Strings and escapes

| Escape | Result |
| --- | --- |
| `\"` | `"` |
| `\\` | `\` |
| `\n` | newline |
| `\t` | tab |
| `\r` | carriage return |

No other escape is valid (`\x`, `\u`, `\'` and a trailing backslash are compile
errors). Strings may contain UTF-8 and `{}` interpolation.

### 1.2 Text interpolation

Every text shown to the player is a **template**: `{expression}` is replaced by
the expression's value when the line executes.

```gfs
say "Merchant" "You have {gold} gold, {player.name}."
notify "Quest started: {flag.quest_started}"
```

Templates are used for `say` text, `choice` prompts, `notify`, `end_game`,
`exec` commands, `read_file`/`write_file` paths and `write_file` content. They
do **not** apply to command IDs, `say` speakers, or choice option labels.

* `{{` produces a literal `{`, `}}` a literal `}`.
* An unclosed `{` or a bad expression inside `{}` is a compile error.
* Expressions inside `{}` must stay on one line.
* Numbers render as decimal integers, booleans as `true`/`false`, strings as-is.

## 2. Program flow

### 2.1 Labels and `jump`

```
::label_name
```

Labels are anchors in the same file; names are slugs and must be unique in the
script. `jump label` moves execution within the current script. A missing target
is a compile error. Labels are allowed at top level and inside `if` blocks, but
are **not** allowed inside a `choice` block. Jumping into or out of an `if`
block is not scoped by the engine, so keep labels at top level unless you are
deliberate about the control flow.

### 2.2 `call` and `return`

```gfs
call "scripts/common.gfs"
```

Pushes a new script frame; when it returns, execution resumes after the `call`.
Calls nest. The called path must exist. `return` without a call ends the current
script.

### 2.3 `if` / `elif` / `else` / `end`

```gfs
if flag.quest_started and not flag.quest_done
    say "Elder" "The ruins lie north."
elif gold >= 100
    say "Elder" "You are rich, but the ruins remain."
else
    say "Elder" "We have little to offer."
end
```

Conditions are full expressions ([§4](#4-expressions)); any truthy value
passes. Blocks nest; `elif`/`else` must not follow `else`; unclosed blocks are
compile errors.

### 2.4 `choice` / `option` / `endchoice`

```gfs
choice "Will you retrieve the Ember Shard?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
```

* 1 to **4** options per choice.
* The label is literal text (no interpolation); the target must be a label in
  the same script.
* Only `option` and `endchoice` lines may appear inside the block.
* Choosing an option **jumps to its target label**; execution never falls
  through past `endchoice`. A line after `endchoice` is unreachable unless a
  branch jumps there.

## 3. Commands

The supported command set is fixed; anything else is a compile error
(`unknown command "x"`). References to ids are validated at compile time where
noted.

### `say`

```
say "text"
say "Speaker" "text"
```

Shows a dialogue box; two strings mean speaker + text (both are the same
template rules; the speaker is literal). Text wraps to the box; the typewriter
effect is skipped by `--instant`/`--replay`. Empty text becomes a space.

### `choice` / `option` / `endchoice`

See [§2.4](#24-choice--option--endchoice).

### `jump`, `call`, `return`, `if` / `elif` / `else` / `end`

See [§2](#2-program-flow).

### `set`

```
set <target> = <expression>
```

Assigns a writable variable ([§5.3](#53-set-targets-and-clamping)).

```gfs
set flag.quest_started = true
set gold = gold + 50
set var.damage = atk * 2 - 4
set player.name = "Ash Walker"
```

`=` assigns, `==` compares. Stored values keep their kind (number/bool/string).

### `give`

```
give <item_id>
give <item_id> <count_expression>
```

Adds `count` (default 1) of an item, capped at 9999 held. The item id must be
defined. The count is a runtime expression.

```gfs
give potion 1
give potion {2 + 1}
give ether level - 1
```

### `take`

```
take <item_id>
take <item_id> <count_expression>
```

Removes up to `count` (default 1); clamped at zero (the inventory entry
disappears). Use for quest turn-ins.

### `heal` / `restore` / `wait`

```
heal <expression>
restore <expression>
wait <milliseconds>
```

`heal` adds to current HP and clamps to `0..max_hp` (negative values deal
damage down to 0). `restore` is the MP equivalent. `wait` pauses script
execution for N ms (skipped in `--instant`/`--replay`); amounts ≤ 0 do nothing.
All three require an expression.

### `warp`

```
warp <map_id> <x> <y>
warp <map_id> <x> <y> <facing>
```

Teleports the player. Coordinates are integer literals, not expressions; facing
is `up`, `down`, `left`, `right` (default `down`). The map and destination tile
are validated at compile time (must exist, in bounds, walkable).

* `warp` does **not** run the target map's `on_enter` hook and does not fire an
  `enter` trigger on the destination tile.
* The target map's music starts; the state becomes exploration; the rest of the
  script continues.

### `music`

```
music <music_name>
music stop
```

Queues a background-music change. The name must exist in the manifest's `music`
table; `stop` stops playback. A battle automatically uses the encounter's
`music` (or the `battle` track) and restores the previous track afterwards.

### `battle`

```
battle <enemy_id>
battle <encounter_id>
```

Starts the **tactical grid battle** ([combat.md](combat.md)). The argument may
be a single enemy id or an encounter id; the compiler accepts either (`unknown
enemy or encounter "x"` otherwise). After the battle finishes, execution
continues on the next line with `battle.result` set.

```gfs
battle boar_ambush
if battle.result == "win"
    achievement boar_slayer
    notify "Won in {battle.rounds} rounds."
elif battle.result == "flee"
    notify "You escaped after {battle.rounds} rounds."
else
    warp field 2 2 down
    heal 999
end
```

### `end_game`

```
end_game
end_game "message"
```

Shows the ending screen (the message is an optional template; default "The
End."), stops the script, saves the profile, and returns to the title when the
player confirms. The prefix `end_game` can be written without a message in the
engine; providing one is recommended.

### `notify`

```
notify "text"
```

Non-blocking toast at the top of the screen for ~3.2 s (up to 4 stacked).
Text is a template; the script keeps running.

### `exec` — dangerous

```
exec "command"
```

Runs a shell command and shows its combined stdout/stderr in a scrollable
**Command Output** panel. Requires `permissions.exec` or compilation fails.
While the panel is open the script is paused; Enter/Esc closes it and the script
continues. `exec.exit` receives the exit code, or `-1` when blocked or timed
out. The command is a template (never interpolate untrusted data). Exact process
semantics, the 30 s timeout and the 64 KiB output cap are in
[security.md](security.md#3-exec-in-detail).

### `read_file` — dangerous

```
read_file "<path>" -> var.<name>
read_file "<path>" -> flag.<name>
```

Reads a regular text file (≤ 256 KiB) into a variable. Requires
`permissions.files` of `"read"` or `"write"`. On success the destination becomes
a string and `fs.ok` is `true`; on failure or denial the destination becomes
`""`, `fs.ok` is `false` and a toast appears. The path is a template and is used
exactly as given (relative to the engine's working directory unless absolute).

### `write_file` — dangerous

```
write_file "<path>" "<content>"
```

Creates/truncates a file with the template content. Requires
`permissions.files: "write"`. The parent directory must already exist. Success
sets `fs.ok = true`; failure/denial sets it to `false` and shows a toast.

**These commands are not sandboxed.** Denying the permission blocks them;
granting it gives the scenario the player's file/shell access. Read
[security.md](security.md) before using them.

### `achievement` (1.1)

```
achievement <achievement_id>
```

Unlocks a persistent achievement in the profile. The id must exist. Unlocking is
idempotent; a new unlock shows a toast and saves the profile. If the achievement
has a `parent`, the parent must already be unlocked, otherwise a toast explains
the failure and nothing changes. See [progression.md](progression.md#6-achievements).

### `set_class` (1.1)

```
set_class <class_id>
```

Changes the player's class. The class must exist. The class's `skills` are added
to the learned set (union with existing skills), derived stats are recalculated
and HP/MP are refilled, and a toast confirms the change. Because
`progression.class` is stored in the save, the change persists.

### `learn_skill` (1.1)

```
learn_skill <skill_id>
```

Learns a skill from the tree, spending its `cost` in skill points. The skill
must exist; at runtime the engine checks already-learned, prerequisites
(`requires`), required player level and available skill points. Failure shows
the reason as a toast and deducts nothing. Success recalculates derived stats
(passive bonuses) and shows a toast.

### `gain_skill_points` (1.1)

```
gain_skill_points <expression>
```

Adds skill points (positive amounts only; ≤ 0 is ignored). Shows a toast when
points are added.

### `equip` (1.1)

```
equip <item_id>
```

Equips a weapon/armor/accessory. Compile-checked: the item must exist and be
equipment (`item "x" is not equipment`). At runtime the item must be held in the
inventory; equipping does not consume it. Stats recalculate and a toast appears.
Equipping replaces whatever was in that slot.

### `unequip` (1.1)

```
unequip <slot>
```

`slot` is `weapon`, `armor` or `accessory` (compile-validated). Clears the slot,
recalculates stats and shows a toast; if nothing is equipped it shows a toast and
does nothing else.

### `join` / `leave` (1.1)

```
join <actor_id>
leave <actor_id>
```

Adds/removes a recruitable actor to/from the party. The actor id must exist. The
party is saved and used in battles; joining an actor already in the party is
ignored. `party_size` counts the player, so a party of one actor reports 2.

## 4. Expressions

Expressions appear in `if`/`elif` conditions, `set` values, `give`/`take`
counts, `heal`/`restore`/`wait` amounts, `random(...)` arguments, text
interpolation and dangerous-command templates.

### 4.1 Literals and values

| Literal | Example | Notes |
| --- | --- | --- |
| integer | `42`, `0` | decimal only; no floats |
| string | `"text"` | same escapes as command strings |
| boolean | `true`, `false` | |
| variable | `gold`, `flag.quest_started`, `os` | dotted paths allowed |

Runtime values are `int64` numbers, booleans or strings. Missing `flag.*`/
`var.*` variables read as number `0`. Unknown variable **names** are rejected at
compile time (`unknown variable "goldd"`), but a misspelled valid flag name is
just a new, unset flag.

### 4.2 Operators and precedence

Lowest to highest:

| Level | Operators | Notes |
| --- | --- | --- |
| 1 | `or` | short-circuits |
| 2 | `and` | short-circuits |
| 3 | `not` | unary, right-associative |
| 4 | `==` `!=` `<` `<=` `>` `>=` | chains parse left-to-right |
| 5 | `+` `-` | `+` concatenates when either side is a string |
| 6 | `*` `/` `%` | integer; division truncates toward zero |
| 7 | unary `-` | |
| 8 | `( )` | grouping |

There is no unary `+`, no `!` operator (use `not`), no ternary and no assignment
inside expressions. (The separate AI condition mini-language used by enemy rules
does accept `!`, `&&`, `||` and `=` — see [combat.md](combat.md#8-ai-rules).)

```gfs
if flag.quest_started and not flag.quest_done
if gold >= 20 and gold < 100
if os == "windows" or os == "linux"
set var.total = (atk + def) * 2
```

### 4.3 `random(min, max)` (1.1)

```
random(min, max)
```

Returns a uniformly random integer in the **inclusive** range; the two arguments
are expressions. If `min > max` the engine swaps them. The generator is the
session RNG, so `--seed N` makes runs deterministic. `random` must have exactly
two arguments (`random(min, max) takes exactly two arguments`); other function
names are compile errors (`unknown function "time"`).

```gfs
set var.roll = random(1, 6)
if random(1, 2) == 1
    notify "Heads."
else
    notify "Tails."
end
```

### 4.4 Coercions

* **Truthiness**: number ≠ 0; boolean; non-empty string.
* **Equality**: if either side is a string both compare as text; two booleans
  compare as booleans; otherwise numbers.
* **Ordering**: text when either side is a string, otherwise numeric.
* **Arithmetic** uses numbers: strings are `0`, booleans are `1`/`0`.
* Division/modulo by zero yields `0`. Integer overflow follows `int64`.

## 5. Variables

### 5.1 Readable variables

| Name | Kind | Meaning |
| --- | --- | --- |
| `hp` / `player.hp` | number | current HP |
| `max_hp` / `player.max_hp` | number | derived maximum HP |
| `mp` / `player.mp` | number | current MP |
| `max_mp` / `player.max_mp` | number | derived maximum MP |
| `atk` / `player.atk` | number | derived attack |
| `def` / `player.def` | number | derived defence |
| `gold` / `player.gold` | number | gold |
| `level` / `player.level` | number | level (1..99 in session) |
| `xp` / `player.xp` | number | experience points |
| `name` / `player.name` | string | player name |
| `map` | string | current map id |
| `x`, `y` | number | player position |
| `os` | string | `"windows"`, `"linux"` or `"macos"` |
| `skill_points` | number | unspent skill points (1.1) |
| `class` | string | current class id (may be empty) (1.1) |
| `party_size` | number | player + party actors (1.1) |
| `flag.<slug>` | any | persistent flag; `0` when unset |
| `var.<slug>` | any | session variable; `0` when unset |
| `battle.result` | string | `"win"`, `"flee"`, `"defeat"`; `""` before the first finished battle |
| `battle.rounds` | number | rounds of the current/last battle (1.1) |
| `battle.damage_dealt` | number | damage the party applied in the current/last battle (1.1) |
| `battle.damage_taken` | number | damage the party took in the current/last battle (1.1) |
| `exec.exit` | number | exit code of the last `exec`; `-1` before/blocked/timed out |
| `fs.ok` | boolean | success of the last `read_file`/`write_file` |

Notes:

* The battle variables read live values while a battle is active and the final
  values afterwards. They are **not** saved.
* Player speed (`speed` / `player.speed`) is readable in 1.1 and used for
  battle initiative; it is derived from base stats, class, level growth,
  equipment and passive skills.
* Read-only names cannot be assigned: `max_hp`, `max_mp`, `map`, `x`, `y`, `os`,
  `battle.*`, `exec.exit`, `fs.ok`, `skill_points`, `class`, `party_size`.
* `flag.<name>`/`var.<name>` are valid any time; an unset one reads `0`.

### 5.2 Lifetime

* `flag.*` — persistent, saved, cleared on New Game. Use for quest state.
* `var.*` — session temporary; cleared on New Game and on every load; not saved.
* Player stats, inventory, progression (class, skill points, learned skills,
  equipment) and the party are part of the save.
* `exec.exit`, `fs.ok`, `battle.*` are session-only and reset on New Game.

### 5.3 Set targets and clamping

`set` accepts exactly these targets (and the `player.` prefixed forms):

| Target | Clamped to | Notes |
| --- | --- | --- |
| `hp` | `0 .. max_hp` | |
| `mp` | `0 .. max_mp` | |
| `gold` | `0 .. 9999999` | |
| `atk` | `0 .. 9999` | direct override; any later stat recalculation replaces it |
| `def` | `0 .. 9999` | |
| `level` | `1 .. 99` | **recalculates derived stats** (does not level-up loop) |
| `xp` | `0 .. 9999999` | does not trigger level-up by itself |
| `name` | any string | text form of the value |
| `flag.<slug>` | any value | number/bool/string |
| `var.<slug>` | any value | number/bool/string |

`max_hp`, `max_mp`, `map`, `x`, `y`, `os`, `battle.*`, `exec.exit`, `fs.ok`,
`skill_points`, `class`, `party_size` are read-only. Assigning a string to a
numeric stat assigns the string's numeric coercion (`0`).

```gfs
set hp = hp + 25
set gold = gold - 20
set flag.quest_done = true
set var.times_helped = var.times_helped + 1
set name = "Ash Walker"
```

## 6. Battle results and integration

`battle.result` is a string set when a battle finishes and preserved until the
next battle ends (not saved):

| Value | Meaning |
| --- | --- |
| `"win"` | all enemies defeated; rewards applied |
| `"flee"` | the party escaped (Leave action or automatic disengage) |
| `"defeat"` | all party units fell; HP is 0, no game over |

A defeat does **not** end the game: the script resumes with `battle.result ==
"defeat"`, so always handle it (typically `warp` somewhere safe and `heal 999`).
After the battle the script continues on the next line; rewards are already
granted and toasted. `battle.rounds`, `battle.damage_dealt` and
`battle.damage_taken` describe that battle.

```gfs
battle boar
if battle.result == "defeat"
    warp village 12 9 up
    heal 999
elif battle.result == "flee"
    notify "You slip away after {battle.rounds} rounds."
else
    set flag.boar_defeated = true
    notify "Damage dealt: {battle.damage_dealt}; taken: {battle.damage_taken}."
end
```

An encounter can also forbid fleeing (`can_flee: false`); the Leave action then
always fails. See [combat.md](combat.md).

## 7. AI conditions

Enemy AI rules use their own small condition language (implemented in
`battle.cpp`), not the GFS expression parser. It supports numbers, parentheses,
comparisons, `and`/`or`/`not` (also `&&`/`||`/`!`), and these variables:
`self.hp`, `self.max_hp`, `self.mp`, `self.max_mp`, `self.hp_pct`, `self.mp_pct`,
`target.hp`, `target.max_hp`, `target.mp`, `target.max_mp`, `target.hp_pct`,
`target.mp_pct`, `distance`, `round`, `allies_alive`, `enemies_alive`, `true`,
`false`. An AI `when` expression is **not** validated by `--check`: if it fails
to parse at runtime the rule is skipped. Full syntax, percentage rounding and
action semantics are in [combat.md](combat.md#8-ai-rules).

## 8. Errors and limits

### 8.1 Compile-time errors

Compilation reports `scripts/name.gfs:line: message` per failing file. Examples
(verified against the engine):

```text
scripts/elder.gfs:1: unclosed block (missing end/endchoice)
scripts/elder.gfs:7: unknown command "shout"
scripts/elder.gfs:12: invalid set target "max_hp"
scripts/elder.gfs:3: jump target "nowhere" does not exist
scripts/elder.gfs:4: choice target "missing" does not exist
scripts/extra.gfs:1: say text: unknown variable "goldd"
scripts/extra.gfs:1: script uses exec but game.json does not request permissions.exec
scripts/extra.gfs:1: script uses write_file but game.json does not request permissions.files = "write"
```

`--check` prints these under `SCRIPT CHECK FAILED` and exits 1; interactive
loading shows a `SCRIPT ERROR` screen.

### 8.2 Runtime errors

Compiled scripts can still fail at runtime if world state is inconsistent:
unknown map/label, missing compiled script, etc. The engine aborts the script,
shows a toast `Script error: <message>`, clears the script stack and returns to
exploration. Runtime errors do not crash the engine.

There is a guard of **200 000 executed instructions per script run**. GFS has no
`while`; loops are written with backward `jump`s and must yield somewhere
(`say`, `choice`, `wait`, `battle`, `exec`, ...) to avoid hitting the guard.

### 8.3 Limits

* Total `.gfs` source in a package ≤ 8 MiB.
* Number of scripts is not separately capped beyond ZIP limits.
* `end_game` stops the script immediately; do not rely on commands after it.
* Long dialogue wraps to the box; use `\n` for paragraphs.

## 9. Complete verified scripts

The following scripts are part of the docs example package that was packed and
checked with GlyphForge 1.1 (`--pack` + `--check`). Map context: a two-map
scenario with an Elder NPC on `field` and two classes.

`scripts/intro.gfs` (a map `on_enter` hook):

```gfs
# scripts/intro.gfs - runs when the start map is first entered.
if flag.intro_seen
    return
end
set flag.intro_seen = true
achievement first_steps
say "Narrator" "Welcome, {player.name}. You carry {gold} gold and {skill_points} skill points."
notify "Tip: E opens the inventory, K the skill tree, Y the achievements."
```

`scripts/elder.gfs` (choices, tactical battle, 1.1 commands, battle variables):

```gfs
# scripts/elder.gfs - the quest giver in the docs example.
if flag.boar_done
    say "Elder" "The trail is quiet now. The boar will trouble us no more."
    return
end

say "Elder" "A huge boar blocks the forest trail. Will you deal with it?"
choice "What will you do?"
    option "Fight the boar." -> fight
    option "Ask about skills." -> skills
    option "Leave." -> leave
endchoice
jump leave

::fight
battle boar_ambush
if battle.result == "defeat"
    warp field 2 2 down
    heal 999
    say "Elder" "We carried you back. Rest, then try again."
elif battle.result == "flee"
    notify "You fled the ambush after {battle.rounds} round(s)."
else
    set flag.boar_done = true
    achievement boar_slayer
    give potion 1
    notify "Won in {battle.rounds} rounds. Dealt {battle.damage_dealt}, took {battle.damage_taken}."
end
return

::skills
gain_skill_points 1
learn_skill cleave
give ash_cloak 1
equip ash_cloak
unequip armor
join lyra
notify "Class {class}, party {party_size}, {skill_points} skill points left."
return

::leave
say "Elder" "Steel and nerve, friend. Come back with both."
return
```

A command-coverage script that uses every 1.1 command except the dangerous
`exec`/`read_file`/`write_file` (it is never called, but all scripts are
compiled, so it was validated by `--check`):

```gfs
# scripts/kitchen_sink.gfs - compile-only coverage of the 1.1 command set.
# It is never called; every script in a package is compiled by --check.

::start
say "Narrator" "A template with {{literal braces}} and {player.name}."
say "Line two"
notify "notify {gold}"
wait 10
heal 5
restore 5
give potion 1
take potion 1
set flag.touch = true
set var.count = 1
set name = "Renamed"
if var.count >= 1 and not flag.touch == false
    call "scripts/helper.gfs"
elif random(1, 6) == 6
    notify "Lucky."
else
    notify "Ordinary."
end
choice "Pick one."
    option "One" -> one
    option "Two" -> two
endchoice
jump one

::one
music theme
battle boar
battle boar_ambush
achievement first_steps
set_class mage
learn_skill firebolt
gain_skill_points 2
equip spark_wand
unequip weapon
join lyra
leave lyra
warp camp 2 3 up
end_game "Done: {battle.result} after {battle.rounds} rounds."

::two
say "Narrator" "Two."
return
```

More patterns — shops, gates, cutscenes, one-time triggers, portable `exec` and
file I/O — are in [cookbook.md](cookbook.md). Package-level rules for referencing
scripts from maps are in [scenario-format.md](scenario-format.md#4-mapsidjson).
