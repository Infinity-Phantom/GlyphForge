# GFS script language reference

GFS ("GlyphForge Script") is the event language of a scenario. Every
`scripts/*.gfs` file in a package is compiled when the scenario loads or is
checked; scripts are referenced by maps (`npcs[].script`, `triggers[].script`,
`on_enter`) and by `call`.

This reference documents the language as implemented in `src/game/script.cpp`
and `src/game/session.cpp`. Related pages: the package and map context is in
[scenario-format.md](scenario-format.md); complete working scripts are in
[cookbook.md](cookbook.md); the dangerous commands are described in
[security.md](security.md).

## 1. File structure

* UTF-8 text; LF or CRLF line endings. A leading UTF-8 BOM is accepted and
  ignored (common with Windows editors).
* One command per line. **Indentation is ignored** — it is used for readability
  only, never for block structure.
* `#` starts a comment **outside string literals**; the rest of the line is
  ignored. There is no block-comment syntax.
* Blank lines and comment-only lines are ignored.
* A line may contain one command plus its arguments. Commands are bare words
  (`say`, `jump`, `battle`); IDs are bare words; player-visible text is
  double-quoted.
* A label is a line starting with `::` followed by a slug name.
* `scripts/foo.gfs` paths are package paths: they must start with `scripts/`
  and end with `.gfs`. Only the files under `scripts/` can be referenced.

A script ends when execution falls off its last line, or at `return` from its
top-level frame, or at `end_game`. Scripts are compiled completely even if
unreachable; a syntax error anywhere in the file fails loading/`--check`.

### 1.1 Strings and escapes

Strings use double quotes. Inside a string the supported escapes are:

| Escape | Result |
| --- | --- |
| `\"` | `"` |
| `\\` | `\` |
| `\n` | newline (dialogue/ending text can span lines) |
| `\t` | tab |
| `\r` | carriage return (accepted by the engine; `tools/pack_game.py` does not accept `\r`, so prefer `\n`) |

No other escape is valid — `\x`, `\u`, `\'` and a trailing backslash are compile
errors. Strings may contain UTF-8 text and `{}` interpolation.

```gfs
say "Narrator" "The path forks here.\nBoth ways look cold."
```

### 1.2 Text interpolation

Every text that is *shown to the player* is a **template**. `{expression}` is
replaced by the expression's value when the line executes:

```gfs
say "Merchant" "You have {gold} gold, {player.name}."
notify "Quest: {flag.quest_started} / {battle.result}"
```

Templates exist for: `say` text, `choice` prompt, `notify`, `end_game`,
`exec` command, `read_file`/`write_file` path and `write_file` content. They do
**not** apply to command IDs, `say` speakers, or choice option labels (those are
literal strings).

* `{{` produces a literal `{`, `}}` produces a literal `}`.
* A single `}` without a matching `}` is treated as a literal `}`; still, use
  `}}` for clarity.
* An unclosed `{`, or an expression that fails to parse, is a compile error:
  `invalid expression in text template: ...` / `unclosed '{' in text template`.
* Expressions inside `{}` must stay on one line.
* Values are rendered with their text form: numbers as decimal integers,
  booleans as `true`/`false`, strings as-is.

```gfs
say "Narrator" "Use {{braces}} to show a literal brace."
say "You" "HP {hp}/{max_hp}, {flag.quest_started}."
```

## 2. Program flow

### 2.1 Labels, `jump`

```
::label_name
```

Labels are top-level anchors in the same file. Label names are slugs
(`[a-z0-9_-]+`) and must be unique within the script. `jump label_name` moves
execution to that label **within the current script**. Forward jumps are fine;
a jump to a missing label is a compile error (`jump target "x" does not exist`).

Labels are not allowed inside a `choice` block. The packaging tool also rejects
labels inside `if` blocks; keep labels at top level.

### 2.2 `call` and `return`

```gfs
call "scripts/common.gfs"
```

Pushes a new script frame; when it `return`s (or ends), execution resumes after
the `call` in the caller. Calls can nest (the engine pushes frames). The called
path must be an existing `.gfs` in the package. `return` without a call ends the
current script (and, if it was a trigger/NPC script, returns to exploration).

```gfs
# scripts/common.gfs
say "Narrator" "A cold wind rises."
return
```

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

`end` closes the block. Conditions are full expressions
([§4](#4-expressions)); any truthy value passes. Blocks nest. `elif`/`else`
must not be used after `else`; `end` must match an open `if`. Unclosed blocks
are compile errors. Inside an `if` block, ordinary commands, nested `if`
blocks and `choice` blocks are allowed. Labels are the only restricted item:
the engine forbids them inside a `choice` block, and `tools/pack_game.py`
requires labels to be top level.

### 2.4 `choice` / `option` / `endchoice`

```gfs
choice "Will you retrieve the Ember Shard?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
```

* `choice "<prompt>"` opens a block; the prompt is a template.
* `option "<label>" -> target_label` — 1 to **4** options per choice. The label
  is shown literally in the menu (no interpolation); the target must be a label
  in the same script.
* `endchoice` closes the block. Only `option` and `endchoice` lines may appear
  inside it; `if`, labels and other commands are rejected.
* At runtime the engine shows the prompt and options, the player selects with
  Up/Down and confirms with Enter. **Choosing an option jumps to its target
  label**; execution never falls through past `endchoice`. A `jump` written
  directly after `endchoice` is therefore unreachable dead code (the demo scripts
  include one for readability; it is harmless).
* If an option target label does not exist, compilation fails with
  `choice target "..." does not exist`.
* An empty choice (no options) fails with `a choice needs at least one option`.

Because selection jumps to a label, all branches must be routed explicitly:

```gfs
choice "Buy a Potion for 20 gold?"
    option "Yes, please." -> buy
    option "Maybe later." -> leave
endchoice

::buy
set gold = gold - 20
give potion 1
return

::leave
say "Merchant" "Come back soon."
return
```

## 3. Commands

The complete command set is fixed; anything else is a compile error
(`unknown command "..."`). Every command below lists its syntax, what it does,
and validation rules.

### `say`

```
say "text"
say "Speaker" "text"
```

Shows a dialogue box. With two strings the first is the speaker name (literal,
highlighted in the box), the second is the text (template). With one string it
is narration (no speaker). The text is word-wrapped to the box width. In the
interactive engine the text is revealed with a typewriter effect: the first
Confirm reveals the whole line, the next advances. `--replay`/`--instant` skip
the typewriter. Empty text is replaced by a single space. Runtime pauses the
script until confirmed; multiple `say` lines are separate boxes.

```gfs
say "Narrator" "The village of Emberfall huddles beneath a sky of drifting ash."
say "Elder Maeve" "You return! I can feel the shard's warmth from here."
```

Compile errors: missing/mismatched quotes, more than two arguments.

### `choice` / `option` / `endchoice`

See [§2.4](#24-choice--option--endchoice).

### `jump`

```
jump label
```

Same-script jump. Compile error if the label does not exist. If the target label
does not exist at the time the jump executes (only possible if content changed),
the engine aborts the script with `Script error: missing label "..."`.

### `call`

```
call "scripts/other.gfs"
```

Runs another script and returns to the next line. The path must start
`scripts/` and end `.gfs` and exist in the package.

### `return`

```
return
```

Leaves the current script frame. From a `call`ed script, control returns to the
caller after its `call`. From a top-level map/NPC script, the script ends and
the player returns to exploration. Takes no arguments.

### `if` / `elif` / `else` / `end`

See [§2.3](#23-if--elif--else--end).

### `set`

```
set <target> = <expression>
```

Assigns a variable. The target must be one of the writable targets in
[§5.3](#53-set-targets-and-clamping); anything else is a compile error
(`invalid set target "..."`). The expression may be any valid expression.

```gfs
set flag.quest_started = true
set gold = gold + 50
set var.damage = atk * 2 - 4
set player.name = "Ash Walker"
```

Note: `=` is assignment; `==` is comparison. `set flag.x = 1` stores a number,
`set flag.x = true` a boolean, `set flag.x = "text"` a string.

### `give`

```
give <item_id>
give <item_id> <count_expression>
```

Adds `count` (default 1) of an item, capped so the held count never exceeds
9999. Negative/zero counts add nothing. The item id must be defined in
`game.json` (`unknown item "..."` otherwise). The count argument is a full
expression that is evaluated at runtime.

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

Removes up to `count` (default 1); removal is clamped at zero and the item
disappears from the inventory at zero. Use it for quest turn-ins. Same item and
expression validation as `give`.

```gfs
take ember_shard 1
```

### `heal`

```
heal <expression>
```

Adds the amount to current HP and clamps to `0..max_hp`. Negative amounts deal
"damage" down to 0. This is a script command, not an item use.

```gfs
heal 25
heal 999      # full heal (clamped)
heal -10      # lose 10 HP, never below 0
```

### `restore`

```
restore <expression>
```

Same as `heal` but for MP (`0..max_mp`).

### `wait`

```
wait <milliseconds>
```

Pauses script execution for N milliseconds (non-blocking to the renderer: the
map is redrawn while waiting). In `--replay`/`--instant` mode waits are skipped
immediately. Amounts `<= 0` do nothing. Useful for cutscene pacing.

```gfs
wait 600
```

### `warp`

```
warp <map_id> <x> <y>
warp <map_id> <x> <y> <facing>
```

Teleports the player to another (or the same) map. `x`/`y` are integer
literals — **not** expressions. `facing` is optional (`up`, `down`, `left`,
`right`, default `down`). The target map and tile are validated at compile time:
the map must exist, coordinates in bounds, and the tile walkable
(`warp: (...) is a solid tile`).

Important semantics:

* `warp` does **not** run the target map's `on_enter` hook and does **not**
  fire an `"enter"` trigger on the destination tile.
* The map's music starts (if the map has a `music`), and the state becomes
  exploration.
* A `warp` during dialogue/cutscene is the usual way to hand control to a new
  area mid-script; the rest of the script continues after the warp.

```gfs
warp forest 8 12 down
warp village 12 9 up
```

### `music`

```
music <music_name>
music stop
```

Queues a background-music change. The name must be defined in the manifest's
`music` table (`unknown music track "..."` otherwise); `stop` stops playback.
Music is applied by the UI loop between frames; repeating the currently playing
track is skipped. A battle automatically plays the `battle` track if defined and
restores the previous track afterwards, so script `music` changes around a
battle are usually unnecessary.

```gfs
music forest
music stop
```

### `battle`

```
battle <enemy_id>
```

Starts a 1-vs-1 turn-based battle against an enemy defined in `game.json`
(`unknown enemy "..."` otherwise). The battle screen offers **Attack**,
**Defend**, **Item** and **Flee** (50% success). Victory grants XP/gold/drops
and may level the player up. Defeat sets the player's HP to 0 but is **not** a
game over: the script resumes and must handle it, typically with `warp` + `heal`.

After the battle ends, execution continues at the next line and the read-only
variable `battle.result` is one of `"win"`, `"flee"`, `"defeat"`
([§6](#6-battle-results)).

```gfs
music battle
battle boar
if battle.result == "defeat"
    warp village 12 9 up
    heal 999
elif battle.result == "flee"
    notify "You slip away."
else
    set flag.boar_defeated = true
end
```

### `end_game`

```
end_game "message"
```

Shows the ending screen with the (template) message, stops the current script,
and waits for the player to press Enter. Afterwards the game returns to the
title screen. The message may omit the trailing argument in the engine (it then
prints "The End."), but `tools/pack_game.py` requires exactly one quoted string,
so always provide one. Use `\n` for paragraph breaks.

```gfs
end_game "The Ember Shard glows again.\n\nThank you for playing."
```

### `notify`

```
notify "text"
```

Shows a non-blocking toast at the top-left for about 3.2 seconds. Up to 4
toasts are stacked (older ones are dropped). Does not pause the script. Text is
a template.

```gfs
notify "Found: Potion x1"
```

### `exec` — dangerous

```
exec "command"
```

Runs a shell command and shows its combined stdout/stderr in a scrollable
**Command Output** panel. Requires `permissions.exec: true` in `game.json`, or
compilation fails. While the panel is open the script is paused; Enter closes it
and the script continues. The command string is a template (dangerous: do not
interpolate untrusted text). The read-only variable `exec.exit` receives the
exit code, or `-1` when the command was blocked/timed out. See
[security.md](security.md#3-exec-in-detail) for exact process semantics, the
30-second timeout, the 64 KiB output cap and the consent/deny flow.

```gfs
exec "echo Hello from Emberfall!"
if exec.exit == 0
    say "Oracle" "The machine answered."
else
    say "Oracle" "It stays silent."
end
```

### `read_file` — dangerous

```
read_file "<path>" -> var.<name>
read_file "<path>" -> flag.<name>
```

Reads a text file into a variable. Requires `permissions.files` of `"read"` or
`"write"`. The path is a template; it is used exactly as given, relative to the
engine's working directory. Only regular files are read, at most 256 KiB.
On success the destination becomes a string and `fs.ok` becomes `true`; on
failure the destination becomes `""` and `fs.ok` becomes `false`, with a toast.
If the permission is denied, the destination is `""` and `fs.ok` is `false`.

```gfs
read_file "save_notes.txt" -> var.notes
if fs.ok
    say "Scribe" "The note reads: {var.notes}"
else
    say "Scribe" "There is no note."
end
```

The destination must be `var.<slug>` or `flag.<slug>`; player stats are not
valid destinations.

### `write_file` — dangerous

```
write_file "<path>" "<content>"
```

Writes the template content to the path (creating/truncating the file). Requires
`permissions.files: "write"`. The parent directory must already exist (the
engine creates files, not directories). Sets `fs.ok` on success. Path and
content are templates; the same warning about interpolating untrusted text
applies. On denial nothing is written, a toast appears, and `fs.ok` is `false`.

```gfs
write_file "glyphforge_note.txt" "Written by {player.name}.\n"
if fs.ok
    notify "Note written."
end
```

**There is no sandboxing of these commands.** Denying the permission blocks
them; granting it gives the scenario the same access to the filesystem and shell
as the player's user account. Read [security.md](security.md) before using them.

## 4. Expressions

Expressions appear in `if`/`elif` conditions, `set` values, `give`/`take`
counts, `heal`/`restore`/`wait` amounts, text interpolation and the dangerous
command/path/content templates.

### 4.1 Literals and values

| Literal | Example | Notes |
| --- | --- | --- |
| integer | `42`, `0` | decimal only; no floats |
| string | `"text"` | same escapes as command strings |
| boolean | `true`, `false` | |
| variable | `gold`, `flag.quest_started`, `os` | dotted paths allowed |

Values have three runtime kinds: number (`int64`), boolean, string. Missing
`flag.*`/`var.*` variables read as number `0` (a variable that was never set is
a valid, falsy value). Unknown variable *names* are rejected when the script is
compiled: a typo such as `{goldd}` or `player.goldt` fails `--check` and scenario
loading with an error like `unknown variable "goldd"`. Note that a misspelled
flag name such as `flag.quest_strted` is still a syntactically valid flag name
(it simply was never set), so flag typos are not caught automatically.

### 4.2 Operators and precedence

From lowest to highest binding:

| Level | Operators | Associativity | Notes |
| --- | --- | --- | --- |
| 1 | `or` | left | |
| 2 | `and` | left | short-circuits |
| 3 | `not` | right (unary) | |
| 4 | `==` `!=` `<` `<=` `>` `>=` | left | chains allowed, e.g. `1 < x < 3` parses as `(1 < x) < 3` |
| 5 | `+` `-` | left | `+` concatenates when either side is a string |
| 6 | `*` `/` `%` | left | integer division; truncates toward zero |
| 7 | unary `-` | right | |
| 8 | `( )` | — | grouping |

There is no unary `+`, no `!` operator (use `not`), no ternary and no
assignment inside expressions.

```gfs
if flag.quest_started and not flag.quest_done
if gold >= 20 and gold < 100
if os == "windows" or os == "linux"
set var.total = (atk + def) * 2
```

### 4.3 Coercion rules

* **Truthiness** (`if`, `and`, `or`, `not`): number ≠ 0; boolean itself;
  string is true when non-empty.
* **Comparison `==`/`!=`**: if either side is a string, both are compared as
  text (`"{gold}" == "30"` is true when gold is 30); two booleans compare
  booleans; otherwise numbers are compared numerically.
* **Ordering `< <= > >=`**: if either side is a string, text comparison;
  otherwise numeric.
* **Arithmetic** uses numbers. A string used as a number evaluates to `0`; a
  boolean is `1`/`0`.
* **`+` with either side a string** concatenates both operands' text forms.
* Division/modulo by zero yields `0` (no crash, no error).
* Integer overflow follows `int64` and is not checked.

### 4.4 Examples

```gfs
set var.half = hp / 2
set var.parity = gold % 2
set var.greeting = "Hello, " + player.name + "!"
if var.greeting == "Hello, Cook!"
    notify "Name interpolation and string + both work."
end
if (1 < 2) and not false
    notify "Parentheses and logic work."
end
```

## 5. Variables

### 5.1 Readable variables

| Name | Kind | Meaning |
| --- | --- | --- |
| `hp` / `player.hp` | number | current HP |
| `max_hp` / `player.max_hp` | number | maximum HP |
| `mp` / `player.mp` | number | current MP |
| `max_mp` / `player.max_mp` | number | maximum MP |
| `atk` / `player.atk` | number | attack |
| `def` / `player.def` | number | defence |
| `gold` / `player.gold` | number | gold |
| `level` / `player.level` | number | level |
| `xp` / `player.xp` | number | experience points |
| `name` / `player.name` | string | player name |
| `map` | string | id of the current map |
| `x` | number | player x (0-based column) |
| `y` | number | player y (0-based row) |
| `os` | string | `"windows"`, `"linux"` or `"macos"` |
| `flag.<slug>` | any | persistent flag; `0` when unset |
| `var.<slug>` | any | session variable; `0` when unset |
| `battle.result` | string | `"win"`, `"flee"`, `"defeat"`; `""` before the first finished battle |
| `exec.exit` | number | exit code of the last `exec`; `-1` before any exec and when blocked/timed out |
| `fs.ok` | boolean | success of the last `read_file`/`write_file`; `false` initially |

Read-only values (`map`, `x`, `y`, `os`, `battle.result`, `exec.exit`, `fs.ok`,
`max_hp`, `max_mp`) cannot be assigned. Unknown variable names (e.g. `foo`,
`goldd`, `player.goldt`, `flag.`) are rejected at compile/`--check` time, so
those typos are caught before the scenario runs. A `flag.<name>` or
`var.<name>` that is spelled correctly but was never set simply reads as number
`0`; that is not an error. Because any syntactically valid flag name is legal,
a misspelled flag name quietly becomes a new unset flag — spell flag names
exactly. Run `--check` after editing and `--replay` to inspect the final flag
dump.

### 5.2 Flag vs variable lifetime

* `flag.*` — created on first assignment, persisted in save files, cleared on
  **New Game**. Survives save/load. Use it for quest state.
* `var.*` — session temporary, cleared on New Game and on every load, **not
  saved**. Use it for scratch values inside one script run.
* Player stats and inventory are part of the save. `exec.exit`, `fs.ok` and
  `battle.result` are session-only: they are not written to saves and are reset
  on New Game, but a **load** keeps the running session's last values (the
  engine does not clear them when applying a save).

### 5.3 Set targets and clamping

`set` accepts exactly these targets (plus the `player.` prefixed forms):

| Target | Clamped to | Notes |
| --- | --- | --- |
| `hp` | `0 .. max_hp` | |
| `mp` | `0 .. max_mp` | |
| `gold` | `0 .. 9999999` | |
| `atk` | `0 .. 9999` | |
| `def` | `0 .. 9999` | |
| `level` | `1 .. 99` | does not recalculate stats |
| `xp` | `0 .. 9999999` | does not trigger level-up by itself |
| `name` | any string | `to_text()` of the value |
| `flag.<slug>` | unrestricted value | number/bool/string |
| `var.<slug>` | unrestricted value | number/bool/string |

`max_hp`, `max_mp`, `map`, `x`, `y`, `os`, `battle.result`, `exec.exit` and
`fs.ok` are read-only. Assigning a string to a numeric stat assigns `0` (the
string's numeric coercion). To change the player's name use
`set name = "..."` or `set player.name = "..."`.

```gfs
set hp = hp + 25
set gold = gold - 20
set flag.quest_done = true
set flag.times_helped = flag.times_helped + 1
set name = "Ash Walker"
```

## 6. Battle results

`battle.result` is a string set when a battle finishes and preserved until the
next battle finishes (it is not saved):

| Value | Meaning |
| --- | --- |
| `"win"` | enemy defeated; rewards applied |
| `"flee"` | player escaped (50% chance per attempt) |
| `"defeat"` | player HP reached 0; no game over |

Before the first battle the value is `""` (empty string, which is false in a
condition). It is not saved, so a save never carries a battle result; within a
running session the last value survives a load (only New Game clears it). A
typical handler:

```gfs
battle boar
if battle.result == "defeat"
    warp village 12 9 up
    heal 999
elif battle.result == "flee"
    notify "You escape."
else
    set flag.boar_defeated = true
end
```

The script resumes only after the player dismisses the victory/defeat/flee
screen with Enter. A defeat leaves the player at 0 HP until the script heals
them, so always handle `"defeat"` (warp somewhere safe and `heal`).

## 7. Errors and limits

### 7.1 Compile-time errors

Script compilation reports `scripts/name.gfs:line: message` and collects one
message per failing file. Examples (all verified against the engine):

```text
scripts/elder.gfs:1: unclosed block (missing end/endchoice)
scripts/elder.gfs:1: jump target "nowhere" does not exist
scripts/extra.gfs:1: script uses exec but game.json does not request permissions.exec
scripts/elder.gfs:12: invalid set target "max_hp"
scripts/elder.gfs:7: unknown command "shout"
```

`--check` prints these under `SCRIPT CHECK FAILED` and exits 1. Interactive
loading shows a `SCRIPT ERROR` screen. Common causes and fixes are in
[troubleshooting.md](troubleshooting.md).

### 7.2 Runtime errors

Compiled scripts can still fail at runtime if the world state is inconsistent
(should not happen with valid content). The engine then aborts the whole script,
shows a toast `Script error: <message>`, clears the script stack and returns to
exploration. Examples: `missing label "x"`, `script "scripts/x.gfs" is not
compiled`, `unknown map "x"`. Runtime errors do not crash the engine.

There is a safety guard of **200 000 executed instructions per script run**
(per frame-loop entry). A `jump` loop without a yield would hit it, abort the
script with `script executed too many instructions`, and return to exploration.
GFS has no `while` loop; loops are written by jumping backwards and must yield
somewhere (`say`, `choice`, `wait`, `battle`, `exec`, ...) to avoid this guard.

### 7.3 Other limits and notes

* Scripts are UTF-8 source; total `.gfs` content in a package ≤ 8 MiB.
* The number of scripts is not separately capped beyond the archive limits.
* Dialogue text wraps to the box; very long single words are truncated/handled
  by the renderer. Prefer short lines and `\n` for paragraphs.
* `end_game` stops the script immediately; do not place important commands after
  it in the same path.

## 8. A complete verified script

The following is the quest-giver script from the verified cookbook package
(`scripts/elder.gfs` in the cookbook pattern scenario). It uses flags,
`say`, `choice`, labels, `give`, stat math and `notify`.

```gfs
# scripts/elder.gfs
# Recipe: accept / decline a quest with flags.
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
notify "Quest started."
say "Elder" "Take this potion. The gate is open now."
return

::decline
say "Elder" "Come back when you are ready."
return
```

More scripts — shops, gates, battles, cutscenes, one-time triggers, branching
dialogue, portable `exec` and file I/O — are collected in
[cookbook.md](cookbook.md). Package-level rules for referencing these scripts
from maps are in [scenario-format.md](scenario-format.md#5-mapsidjson).
