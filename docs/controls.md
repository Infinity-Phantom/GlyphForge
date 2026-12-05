# Controls, screens and terminal requirements

GlyphForge is keyboard-first and mouse-aware. Every screen is a grid of
terminal cells; scenarios may color it with a palette, but the engine never
leaves the terminal. 1.1 adds `E` (inventory), `K` (skills), `Y` (achievements),
mouse exploration, the in-app Studio and runtime language switching.

> 1.0 used `K`/`J`/`H`/`L` as vim-style movement aliases. In 1.1 `K` is the
> skill tree; movement is **arrow keys or `WASD`** only.

## Terminal requirements

* A real **interactive terminal**. Interactive play calls the platform console
  APIs; if stdin/stdout are redirected it refuses to start and prints:

  ```text
  error: GlyphForge needs an interactive terminal: stdin/stdout are not consoles
  GlyphForge needs an interactive terminal. Use --check, --replay or --pack for headless runs.
  ```

  Headless commands (`--check`, `--pack`, `--replay`, `--frames`) work fine when
  redirected.
* **Size**: at least **64×20** cells to play; **80×24** for Studio; the layout is
  designed for about **100×30** and looks best there. Resize events are handled
  live; content is clipped rather than crashing below the design size.
  `--frames` always renders a fixed 100×30 canvas.
* On Windows, a console with ANSI/VT support (Windows 10+, Windows Terminal,
  conhost). The engine switches to the alternate screen, hides the cursor, sets
  the window icon/title (`GlyphForge 1.1.1`) and restores the console on exit.
* On POSIX, a UTF-8 terminal. Background music needs `ffplay`, `mpv`, `aplay` or
  `paplay` on `PATH`; without one the game runs silently (not an error).
* **Colors**: truecolor (24-bit) is used when a scenario defines a palette.
  Terminals without truecolor still render the layout; a scenario with no
  palette uses the pure monochrome `dark`/`light` theme.

## Universal keys

| Action | Keys |
| --- | --- |
| Move / menu cursor up | `Up`, `W` |
| Move / menu cursor down | `Down`, `S` |
| Move / menu cursor left | `Left`, `A` |
| Move / menu cursor right | `Right`, `D` |
| Confirm / interact / advance | `Enter`, `Space` |
| Menu / pause / back / skip | `Esc` |
| Inventory | `E` |
| Skill tree | `K` |
| Achievement tree | `Y` |
| Toggle dark/light theme | `T` |
| Scroll up / down | `PageUp` / `PageDown` |

Key letters are case-insensitive. Other printable keys are ignored. Menus
scroll, page and wrap as described per screen.

## Mouse

* Works anywhere the engine runs interactively; no extra setup.
* **Explore:** hovering the map highlights the tile under the cursor; a **left
  click** starts BFS auto-walk to that tile (the player walks one step per
  timer tick). Clicking a wall/NPC/out-of-map area shows a "No path" toast.
  Any key press cancels auto-walk.
* **Battle:** the grid accepts mouse input during your movement and target
  phases. Moving the mouse moves the target cursor; a **left click** sets the
  cursor to the clicked cell and immediately confirms it (walk if the cell is
  reachable, resolve the target in a targeting phase).
* **Studio:** clicking footer keys, list rows, map cells, palette rows and tool
  rows works in addition to keys.
* Menus, dialogue and dialogue choices remain keyboard-only.
* Mouse input cannot be replayed with `--replay` (action files are keyboard
  actions only).

## Scenario picker

Shown when the engine is launched **without** a package path. Scans the current
working directory and `./games/` for `*.zip` files, sorted.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection (wraps) |
| `Enter` / `Space` | load the selected package |
| `L` | cycle UI language (writes `saves/config.json`) |
| `N` | open Studio |
| `R` | rescan the directories |
| `Q` / `Esc` | quit the engine |

The footer reads
`Enter load   Up/Down select   L language   N studio   R rescan   Q quit`.
If no packages exist, the picker explains how to create one with `--studio` or
`glyphforge --pack`. A package given on the command line skips the picker; if it
fails to load, an error screen explains why and returns to the picker.

## Title screen

Shown after loading a package and after leaving or finishing a game. It shows
the engine name, scenario title/subtitle, `title_art` (if the manifest defines
it, otherwise the default logo), and this menu:

```text
▸ New Game
  Continue  (no saves)
  Load Game
  Scenario Info
  Change Scenario
  Quit
```

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection |
| `Enter` / `Space` | activate the selected entry |
| `T` | toggle theme |
| `Esc` | leave the game and return to the scenario picker |

* **New Game** starts the scenario. If the manifest defines two or more
  classes, the class-select screen is shown first; with zero or one class the
  game starts immediately (a builtin "Wanderer" class is used when there are
  none).
* **Continue** is enabled only when a save exists; it loads the most recent slot
  (`meta.json` remembers it, with a fallback to the highest existing slot).
* **Load Game**, **Scenario Info**, **Change Scenario** and **Quit** behave as
  named. The title music (`title` track, if defined) plays here.
* The footer shows theme and `language: <code>`.

## Class select

Shown by New Game only when the scenario defines **two or more** classes. A
scenario with zero or one class starts immediately (with one class that class is
used; with none the builtin "Wanderer" defaults apply).

| Key | Effect |
| --- | --- |
| `Up` / `Down` | choose a class |
| `Enter` / `Space` | begin the game with the highlighted class |
| `Esc` | back to the title screen |

The panel shows each class's level-1 derived stats, its bonuses over the base
player, per-level growth, movement/range and starting skills.

## Consent screen (dangerous scenarios)

Shown only for a package that declares dangerous permissions, and only when
neither `--trust` nor `--deny-dangerous` was passed. It lists the requested
permissions and the author, warns that the scenario can act with your user
privileges, and offers:

```text
 ▸ Allow dangerous actions for this session (unsafe)
   Deny dangerous actions and play sandboxed (recommended)
```

| Key | Effect |
| --- | --- |
| `Up` / `Down` | switch between Allow and Deny |
| `Enter` / `Space` | confirm the selected choice |
| `Esc` | deny (sandboxed) immediately |

The **default selection is Deny**. The decision applies to the current run only.
See [security.md](security.md) for the consequences.

## Exploration

The default gameplay screen: a header bar (scenario · map · position, plus HUD
when enabled), the map viewport, and a footer bar with facing/position and the
control hints (both configurable via `ui.show_hud` / `ui.show_hints`;
`ui.show_playtime` controls the playtime segment).

| Key | Effect |
| --- | --- |
| `Up`/`Down`/`Left`/`Right` or `WASD` | turn and walk one tile; solid tiles, solid NPCs and the map border block movement |
| `Enter` / `Space` | interact: talk to the NPC you face (or stand on), or fire an `interact` trigger under you |
| `E` | open the inventory/equipment screen (ignored while a script is active) |
| `K` | open the skill tree (ignored while a script is active) |
| `Y` | open the achievements screen (ignored while a script is active) |
| `Esc` | open the pause menu (ignored while a script is active) |
| `T` | toggle theme |
| Mouse | hover highlights a tile; left click auto-walks there |

Walking onto an exit immediately moves to the target map. Walking onto an
`enter` trigger immediately runs its script. A script pauses exploration until
it finishes or yields to dialogue, a choice, a wait, a battle or a command
output panel. Toasts appear at the top-left for a few seconds.

## Dialogue

| Key | Effect |
| --- | --- |
| `Enter` / `Space` | first press reveals the whole line (skips the typewriter), second press advances |

All other keys are ignored while a dialogue box is open. The speaker is shown
highlighted; `\n` in the script text starts a new wrapped line. The dialogue box
is at the bottom or top according to `ui.dialogue_position`.

## Choice menus

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move between the 1–4 options (wraps) |
| `Enter` / `Space` | choose the highlighted option |

`Esc` is ignored during a choice — a choice cannot be cancelled, because the
scenario script expects a decision.

## Pause menu

Press `Esc` during exploration (with no active script). The menu is:

```text
▸ Resume
  Inventory
  Skills
  Achievements
  Statistics
  Status
  Save
  Load
  Toggle Theme
  Language
  Scenario Info
  Quit to Title
```

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection |
| `Enter` / `Space` | activate |
| `Esc` | resume exploration |
| `E` / `K` / `Y` | jump straight to Inventory / Skills / Achievements |

* **Statistics** shows the persistent profile: total playtime, playthroughs,
  steps, battles won/lost/fled, items used, deaths, achievements, plus this
  session's playtime and steps.
* **Language** cycles through the languages found in `lang/` (the current one is
  persisted in `saves/config.json` when the game closes). With no other
  language files it shows "No other language files found in lang/."
* **Quit to Title** saves the profile (not the game) and returns to the title
  screen. Use **Save** first if you want to keep progress.

## Inventory and equipment (`E`)

Shown with `E` from exploration or from the pause menu. The left column lists
held items with counts and kind (`Heal`, `Mana`, `Key`, `Weapon`, `Armor`,
`Accessory`); equipment slots are marked. The right column shows the selected
item's description, price and the equipment summary (weapon/armor/accessory)
with derived stats.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | select an item |
| `Enter` / `Space` | use a consumable (`heal`/`mana`), or equip/unequip equipment |
| `Esc` | back |

* Using a `heal`/`mana` item restores its `amount`, clamped to the maximum, and
  consumes one; `key` items cannot be used ("That item cannot be used.").
* Equipping an item moves it into its slot (replacing whatever was there) and
  recomputes derived stats; unequipping returns it to the pack.
* Equipment that grants skills shows "Granted by equipment" in the skill tree.

## Status (`Status` in the pause menu)

Shows name, class, level and XP, HP/MP bars, attack, defense, speed/move/range,
gold, playtime, known skills count, skill points, party members and equipment
slots. `Esc` goes back.

## Statistics (`Statistics` in the pause menu)

Shows the per-scenario profile (persistent across playthroughs) and the current
session's playtime/steps. `Esc` goes back.

## Skills (`K`)

The skill tree lists every skill defined by the scenario with its learned /
available / locked state (`[x]` learned, `[+]` available, `[ ]` locked/granted
by equipment), prerequisites, level and point cost, and the selected skill's
details.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | select a skill |
| `Enter` / `Space` | learn the selected skill (spends skill points) |
| `PageUp` / `PageDown` | jump five entries |
| `Esc` | back |

Learning fails with a toast if the skill is already known, its parent skill is
not known, the player level is too low, or there are not enough skill points.
The header shows the remaining skill points; the footer reads
`Enter learn   Up/Down select   PgUp/PgDn jump   Esc back`.

## Achievements (`Y`)

The achievement tree lists every non-hidden achievement (hidden ones appear once
unlocked), showing parent prerequisites and unlocked state.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | select an achievement |
| `PageUp` / `PageDown` | jump five entries |
| `Esc` | back |

The header shows `unlocked / total`. Achievements are unlocked by the
`achievement <id>` script command and stored in the scenario profile, so they
survive `New Game` and save/load.

## Save menu

Reached from the pause menu → **Save**. Three slots are listed with location,
level, playtime and timestamp; empty slots are marked `Slot N  -- empty --`.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | choose a slot |
| `Enter` / `Space` | save to the slot (overwrites without confirmation) |
| `Esc` | back |

Saving is only possible during exploration; the engine refuses with
`You cannot save right now.` if a script, dialogue, choice, wait, battle or
command output is active. Saves are written atomically under
`saves/<game-id>/slotN.json`; `meta.json` records the latest slot for
**Continue**. Save files include flags, stats, inventory, progression
(class/skills/skill points/equipment), party and fired triggers/profiles.
See [scenario-format.md](scenario-format.md#9-saves-profiles-and-configuration).

## Load menu

Reachable from the title screen (**Load Game**) and the pause menu (**Load**).

| Key | Effect |
| --- | --- |
| `Up` / `Down` | choose a slot |
| `Enter` / `Space` | load the slot |
| `Esc` | back to where you came from |

A successful load returns to exploration on the saved map and position. Loading
from the pause menu does not return to the title. Invalid/foreign saves are
rejected with a toast (`Load failed: ...`) and the game continues.

## Scenario Info

Reachable from the title screen and the pause menu. A scrollable page showing
scenario title/subtitle, id, version, author, package name, scenario language,
engine version, theme (and scenario default), dangerous-permission summary, UI
customization summary (borders, map frame, dialogue position, HUD/hints/
playtime, cursor glyph, title art lines, palette role count), the description,
a controls reminder, a security warning and the credits.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | scroll one line |
| `PageUp` / `PageDown` | scroll eight lines |
| `Esc` | back |

## Battle

Battles start from the `battle` script command (`battle <enemy-or-encounter>`).
The screen shows the grid, a status panel (numbered turn order with the active
unit bracketed, party and enemy HP/MP), a log panel and a phase/action panel. Each player-controlled unit has a
movement phase and then an action phase; enemy units act automatically after a
short delay.

### Movement phase

| Key | Effect |
| --- | --- |
| Arrows / `WASD` | move the cursor; reachable cells are highlighted |
| `Enter` / `Space` | move to the cursor cell (if reachable), then open the action menu; on your own cell it skips movement and opens the menu |
| `Esc` | skip movement and open the action menu |
| Mouse | click a cell to move the cursor there; click again to confirm |

If the cursor cell is unreachable, "Cannot reach that cell." is logged and the
phase continues. `battle.hint.move` in the panel reads
`Arrows: move cursor  Enter: move here  Esc: skip`.

### Action menu

```text
[ Attack ]  Skills   Items   Defend   Leave
```

| Key | Effect |
| --- | --- |
| `Up` / `Down` | select Attack / Skills / Items / Defend / Leave (wraps) |
| `Enter` / `Space` | confirm the selected action |
| `Esc` | back to the movement phase, undoing a move if no action has been committed yet |

* **Attack** enters targeting for the basic attack (range from the unit's class
  or enemy `range`). If no living enemy is in range, the action menu stays open
  and logs "No target in range." so you can choose another action or Esc to undo
  a pending move.
* **Skills** lists the unit's active skills with `MP` cost and remaining
  cooldown. Enter on a self-targeted skill resolves immediately; other targets
  enter targeting. Skills without enough MP/cooldown log a message and stay in
  the menu. Passive skills are not selectable.
* **Items** lists usable `heal`/`mana` consumables from the party inventory;
  using one consumes it and ends the turn. Key items are not usable.
* **Defend** halves incoming damage until the unit's next turn and ends the
  turn.
* **Leave** attempts to flee: automatic success if the nearest living enemy is
  at least `escape_distance` away, otherwise a 50% chance. A failed attempt ends
  the turn. `can_flee: false` encounters always refuse.

### Skills and targeting

| Key | Effect |
| --- | --- |
| `Up` / `Down` / `Left` / `Right` | move the target cursor (range-limited cells highlighted; AoE preview shown) |
| `Enter` / `Space` | confirm the target and resolve the action |
| `Esc` | cancel (back to the skill list, or the action menu for Attack) |
| Mouse | click to move the target cursor, click again to confirm |

The target panel shows the current cursor cell, the number of area cells in the
AoE preview and the footer `Arrows: choose target  Enter: confirm  Esc: cancel`.

### Enemy turns and the result screen

Enemy units act automatically; the panel shows "<name> is acting..." while they
decide. If all living party units stay farther than `escape_distance` from
every living enemy after an action or round end, the battle disengages with
`result = "flee"`. When one side is wiped out the battle finishes and shows
`Victory!`, `Defeat...` or `Escaped!` with the round and damage summary
(`Rounds: N  Damage dealt: N  Damage taken: N`); Enter dismisses it and resumes
the script.

Battle mechanics (initiative, ranges, AI rules, damage formula) are documented
in [combat.md](combat.md).

## Command output panel

Opened by the dangerous `exec` command, whether it ran or was blocked. Shows the
command, its exit code (or `blocked by scenario permissions`), and the captured
output.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | scroll one line |
| `PageUp` / `PageDown` | scroll eight lines |
| `Enter` / `Esc` / `Space` | close the panel and resume the script |

The script is paused while the panel is open, so `exec.exit` can be checked
after closing it.

## Ending screen

Reached from the `end_game` command. Shows the ending message and
`Thanks for playing <title>.`

| Key | Effect |
| --- | --- |
| `Enter` / `Space` | return to the title screen |
| `Esc` | return to the title screen |

After returning to the title, title music starts again (if defined). Finishing
a scenario does not auto-save; the save slots are unchanged, while the profile
(playtime, statistics, achievements) is updated.

## Studio (in-app scenario editor)

Open with `glyphforge --studio` or `N` in the scenario picker. Studio is a
self-contained TUI that edits scenario source directories under the current
`games/` folder (a directory is a project when it contains `game.json`). It
needs at least 80×24 cells; below that it shows a "terminal too small" notice
(only `F10`/`Q`/`Esc` work).

### Global keys (all screens)

| Key | Effect |
| --- | --- |
| `F1` | Studio help overlay |
| `F2` | save the whole project (manifest, maps, scripts) |
| `F3` | validate: pack in memory, load the package, compile all scripts |
| `F4` | validate and pack to `games/<id>.zip` |
| `F5` | validate and request a playtest (a temporary package is built and the host runs it, then returns to Studio) |
| `F6` | map list (not while already editing a form/map/script) |
| `F7` | script list |
| `F8` | data editors (items, enemies, classes, skills, actors, achievements, encounters) |
| `F10` | quit Studio (asks to save/discard/cancel when there are unsaved changes) |
| `Esc` | back / close modal / leave the current editor |

### Project list

| Key | Effect |
| --- | --- |
| `Up` / `Down` | select a project |
| `Enter` | open it |
| `N` | new project (prompts for a slug id, then a title; creates `game.json`, a map and an intro script) |
| `R` | rescan `games/` |
| `Q` / `Esc` / `F10` | quit Studio |

### Project overview

Menu: Edit manifest · Edit maps · Edit scripts · Edit data · Validate · Pack ·
Playtest · Save all · Close project.

| Key | Effect |
| --- | --- |
| `Up` / `Down`, `PageUp`/`PageDown`, `Home`/`End` | select an action |
| `Enter` | run it |
| `Esc` | close the project (asks to save when dirty) |

### Manifest and data forms

| Key | Effect |
| --- | --- |
| `Up` / `Down`, `PageUp`/`PageDown`, `Home`/`End` | move between fields |
| `Enter` / `Space` | edit the selected field |
| `Esc` | back to the previous screen |

Text fields use a single-line UTF-8 editor: type, `Backspace`, `Delete`,
`Left`/`Right`/`Home`/`End` move the caret, `Enter` confirms, `Esc` cancels.
Enum fields open a choice list (`Up`/`Down` + `Enter`); boolean fields toggle.

### Data lists and entry lists

| Key | Effect |
| --- | --- |
| `Up` / `Down`, `PageUp`/`PageDown`, `Home`/`End` | select |
| `Enter` | open the category / edit the entry |
| `A` | add an entry |
| `D` | delete the selected entry (asks for confirmation) |
| `Esc` | back |

### Map list and map editor

Map list: `Up`/`Down` select, `Enter` open, `A` add map (slug prompt), `D`
delete map, `Esc` back.

Map editor:

| Key | Effect |
| --- | --- |
| Arrows | move the cursor |
| `1`–`5` | select tool: 1 Paint tile, 2 Set start position, 3 NPC, 4 Trigger, 5 Exit |
| `Tab` | cycle tools |
| `P` | choose the legend palette tile |
| `]` / `[` | cycle the palette tile (Paint tool) |
| `Space` / `Enter` | use the current tool at the cursor |
| `Delete` | remove the NPC/trigger/exit under the cursor |
| `S` | save the map |
| `Esc` | back to the map list |

Placing an NPC/trigger/exit opens a small form for its id, script and
coordinates; new entities are validated when you validate/pack (F3/F4).

### Script list and script editor

Script list: `Up`/`Down` select, `Enter` open, `A` new script (slug prompt),
`D` delete script, `Esc` back.

Script editor:

| Key | Effect |
| --- | --- |
| `Up` / `Down`, `PageUp`/`PageDown`, `Home`/`End` | move the line cursor |
| `Enter` | edit the current line (single-line editor) |
| `I` | insert a line after the cursor |
| `D` | delete the current line (asks for confirmation) |
| `S` | save the script file |
| `Esc` | back to the script list |

### Mouse in Studio

Left clicks activate footer keys, list rows, map cells, palette rows and tool
rows. Keyboard remains fully sufficient.

## Theme and language

### Theme

* `T` toggles **dark** (white ink on black) and **light** (black ink on white)
  on every in-game screen: exploration, menus, the title, inventory, skills,
  battles and endings. (The scenario picker uses the stored theme; change it
  from a game or with `--theme`.)
* The choice is written to `saves/config.json` and restored globally on the next
  launch (it is not per scenario).
* `--theme dark|light` forces a theme for that run.
* Precedence: `--theme` → stored preference (`saves/config.json`) → scenario
  `game.json` `theme` → `dark`.
* When a scenario defines a `ui.palette`, colored cells override the
  monochrome theme's foreground/background for those roles; the theme still
  supplies everything not covered by the palette.

### Language

* The engine UI language comes from `lang/en.json`, `lang/zh.json`,
  `lang/ja.json` (flat key→string maps). English is the fallback; a missing key
  falls back to English, then to the key itself.
* Switch with `--lang en|zh|ja`, the picker `L` key, or the pause menu
  **Language** entry. Changes take effect immediately in the UI and are stored
  in `saves/config.json` when the engine exits; `--lang` overrides the stored
  choice for that run.
* Scenario content is **not** translated: it is authored in one language and
  the manifest's optional `language` field is shown on the title/info screen and
  in `--check` output.

## Persistence summary

| What | Where | When |
| --- | --- | --- |
| Save slots | `saves/<game-id>/slot1..3.json` | pause menu → Save |
| Latest slot | `saves/<game-id>/meta.json` | every save (used by Continue) |
| Profile (playtime, stats, achievements) | `saves/profiles/<game-id>.json` | continuously during play / on quit |
| Theme + language + scenario history | `saves/config.json` | theme/language change or engine exit |
| Replay isolation | `--saves DIR` replaces the whole saves root | every run with the flag |

The saves root is relative to the engine's working directory, not the scenario
ZIP. See [scenario-format.md](scenario-format.md) for file schemas.

## Audio

There are no in-game volume, mute or track-selection controls. Music is whatever
the scenario's manifest/maps/scripts request, played by the platform backend
(`winmm` on Windows; an external `ffplay`/`mpv`/`aplay`/`paplay` process on
POSIX). Use the OS mixer for volume. A missing backend or audio device is never
fatal — the game continues silently.
