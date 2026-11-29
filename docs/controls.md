# Controls, screens and terminal requirements

GlyphForge is keyboard-only. There is no mouse input, no colour and no graphics
mode: every screen is a grid of monochrome terminal cells.

## Terminal requirements

* A real **interactive terminal**. Interactive play calls the platform console
  APIs; if stdin/stdout are redirected it refuses to start and prints:

  ```text
  error: GlyphForge needs an interactive terminal: stdin/stdout are not consoles
  GlyphForge needs an interactive terminal. Use --check or --replay for headless runs.
  ```

  Headless commands (`--check`, `--replay`, `--frames`) work fine when
  redirected.
* On Windows, a console with ANSI/VT support (Windows 10+) and a Unicode font.
  The engine uses the alternate screen buffer, hides the cursor, and restores
  the console on exit.
* On POSIX, a UTF-8 terminal. Background music needs `ffplay`, `mpv`, `aplay` or
  `paplay` on `PATH`; without one the game runs silently (not an error).
* **Size:** target at least **64×20** cells; the layout is designed for about
  **100×30** and looks best at 100×30 or larger. The engine handles terminal
  resize events live and redraws; below the design size content is clipped
  rather than crashing. `--frames` renders on a fixed 100×30 canvas.

## Universal keys

| Action | Keys |
| --- | --- |
| Move / menu cursor up | `Up`, `W`, `K` |
| Move / menu cursor down | `Down`, `S`, `J` |
| Move / menu cursor left | `Left`, `A`, `H` |
| Move / menu cursor right | `Right`, `D`, `L` |
| Confirm / interact / advance | `Enter`, `Space` |
| Menu / pause / back | `Esc` |
| Toggle dark/light theme | `T` |
| Scroll page up | `PageUp` |
| Scroll page down | `PageDown` |

Key letters are case-insensitive (`T` and `t` both toggle the theme). Other
printable keys are ignored. Menus wrap around at the ends.

## Title screen

Shown after loading a package (and after leaving or finishing a game). It
displays the engine's name, the scenario title/subtitle, and this menu:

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

Notes:

* **Continue** is enabled only when a save exists; it loads the most recent slot
  (`meta.json` remembers it, with a fallback to the highest existing slot).
* **Load Game** always opens the load menu (empty slots are shown).
* **Change Scenario** returns to the scenario picker (same as `Esc`).
* **Quit** exits the engine.
* If the manifest defines a `title` music track it plays here.
* The footer shows the current theme and the package file name.

## Scenario picker

Shown when the engine is launched **without** a package path. It scans the
current working directory and `./games/` for `*.zip` files and lists them sorted.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection (wraps) |
| `Enter` / `Space` | load the selected package |
| `R` | rescan the directories |
| `Q` or `Esc` | quit the engine |

If no packages are found, the picker explains how to create and pack one. If a
package fails to load, an error screen explains why and returns you to the
picker. A package given on the command line skips the picker.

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

The **default selection is Deny**; pressing Enter immediately sandboxes the
scenario. The decision applies to the current run only. See
[security.md](security.md) for the consequences.

## Exploration

The default gameplay screen: a header bar, the map view, a status line, and a
footer bar.

| Key | Effect |
| --- | --- |
| `Up`/`Down`/`Left`/`Right` (or WASD/HJKL) | turn and walk one tile; solid tiles, solid NPCs and the map border block movement |
| `Enter` / `Space` | interact: talk to an NPC you face (or stand on), or fire an `"interact"` trigger under you |
| `Esc` | open the pause menu (ignored while a cutscene/script is active) |
| `T` | toggle theme |

The header shows scenario title · map name and, on the right, player name,
level, HP/MP and gold. A line above the footer shows facing and `(x, y)`
coordinates; the footer shows the controls and playtime. Toasts appear at the
top-left for about 3 seconds.

Walking onto an exit immediately moves you to the target map; walking onto an
`"enter"` trigger immediately runs its script. A script pauses exploration until
it finishes or yields to dialogue, choice, wait, battle or a command output
panel.

## Dialogue

| Key | Effect |
| --- | --- |
| `Enter` / `Space` | first press reveals the whole line (skips the typewriter), second press advances |

All other keys are ignored while a dialogue box is open. The speaker name is
shown highlighted; `\n` in the script text starts a new wrapped line.

## Choice menus

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move between the 1–4 options (wraps) |
| `Enter` / `Space` | choose the highlighted option |

`Esc` is ignored during a choice — a choice cannot be cancelled, because the
scenario script expects a decision. Options may loop back to the same prompt if
the author writes it that way.

## Pause menu

Press `Esc` during exploration. The menu is:

```text
▸ Resume
  Items
  Status
  Save
  Load
  Toggle Theme
  Scenario Info
  Quit to Title
```

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection |
| `Enter` / `Space` | activate |
| `Esc` | resume exploration |

**Quit to Title** returns to the title screen without saving. Use **Save** first
if you want to keep progress.

## Items screen

Reached from the pause menu. Lists held items (count and description) in
manifest order.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | move the selection |
| `Enter` / `Space` | use the selected item |
| `Esc` | back to the pause menu |

`heal` items restore HP, `mana` items restore MP (both clamped to the maximum,
and one is consumed). `key` items are listed with their description but produce
a "cannot be used" toast — they exist for quests.

## Status screen

Reached from the pause menu; shows player name, level, HP/MP, attack, defence,
gold and experience. Press `Esc` to go back.

## Save menu

Reached from the pause menu. Three slots are listed with location, level,
playtime and timestamp (empty slots are marked `-- empty --`).

| Key | Effect |
| --- | --- |
| `Up` / `Down` | choose a slot |
| `Enter` / `Space` | save to the slot (overwrites without confirmation) |
| `Esc` | back |

Saving is only possible during exploration. The engine refuses with
`You cannot save right now.` if a script, dialogue, choice, wait, battle or
command output is active — and the pause menu cannot be opened at those times
anyway. Save files are written atomically under
`saves/<game-id>/slotN.json`; `meta.json` records the latest slot for
**Continue**. See [scenario-format.md](scenario-format.md#10-saves-and-configuration)
for the file contents.

## Load menu

Reachable from the title screen (**Load Game**) and the pause menu (**Load**).

| Key | Effect |
| --- | --- |
| `Up` / `Down` | choose a slot |
| `Enter` / `Space` | load the slot |
| `Esc` | back to where you came from |

A successful load returns to exploration on the saved map and position. Loading
from the pause menu does not go back to the title. Invalid/foreign saves are
rejected with a toast (`Load failed: ...`) and the game continues.

## Scenario Info

Reachable from the title screen and the pause menu. Scrollable page showing the
scenario title/subtitle, id, version, author, package file name, default theme,
dangerous-permission summary, the description, a controls reminder, a security
warning and the credits.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | scroll one line |
| `PageUp` / `PageDown` | scroll eight lines |
| `Esc` | back |

## Battle

Battles start from the `battle` command. The screen shows the enemy art block,
enemy HP bar, a log panel, the player's status and four commands:

```text
▸ Attack
  Defend
  Item
  Flee
```

| Key | Context | Effect |
| --- | --- | --- |
| `Up` / `Down` | command menu | select Attack / Defend / Item / Flee (wraps) |
| `Enter` / `Space` | command menu | execute the selected command |
| `Up` / `Down` | item submenu | select an item |
| `Enter` / `Space` | item submenu | use the item (heal/mana only) |
| `Esc` | item submenu | close the item submenu |
| `Enter` / `Space` | victory / defeat / fled screen | dismiss and resume the script |

Battle mechanics (all in [scenario-format.md](scenario-format.md#45-enemies)):

* Attack and Defend each end in an enemy turn; Defend halves incoming damage.
* Item opens the held-item list; using a heal/mana item consumes it and the
  enemy still gets a turn. Key items cannot be used.
* Flee has a 50% success chance. A failed flee lets the enemy attack.
* Victory shows rewards and any level-up, then Enter resumes the script.
* Defeat does **not** end the game: HP is 0, Enter resumes the script, and the
  scenario is expected to warp/heal you (Emberfall sends you back to the
  village). A scenario that ignores `battle.result` can leave you at 0 HP.
* The `battle` music track plays automatically if defined; the previous track is
  restored afterwards.

The footer still says `Esc back`; in the top-level command menu `Esc` does
nothing, so choose a command. (Use `Esc` only to close the item submenu.)

## Command output panel

Opened by the dangerous `exec` command, whether it ran or was blocked. Shows the
command, its exit code (or `blocked by scenario permissions`), and the captured
output.

| Key | Effect |
| --- | --- |
| `Up` / `Down` | scroll one line |
| `PageUp` / `PageDown` | scroll eight lines |
| `Enter`, `Esc` or the menu key | close the panel and resume the script |

The script is paused while the panel is open, so `exec.exit` can be checked
after closing it.

## Ending screen

Reached from the `end_game` command. Shows the ending message.

| Key | Effect |
| --- | --- |
| `Enter` / `Space` | return to the title screen |
| `Esc` | return to the title screen |

After returning to the title, title music starts again (if the scenario defines
a `title` track). The save slots are unchanged; finishing a scenario does not
auto-save.

## Theme

* `T` toggles **dark** (white ink on black) and **light** (black ink on white) on
  every screen, including menus and the title.
* The chosen theme is written to `saves/config.json` and restored on the next
  launch (global — it is not per scenario).
* `--theme dark|light` forces a theme for that run, overriding the stored
  preference and the scenario default.
* Theme precedence: `--theme` → stored preference (`saves/config.json`) →
  `game.json`'s `theme` → `dark`. The scenario's own `theme` therefore applies
  until the player toggles/saves a preference, which then wins for all scenarios.
* Emphasis is done with bold, underline and inverse video — no colours are ever
  emitted.

## Persistence summary

| What | Where | When |
| --- | --- | --- |
| Save slots | `saves/<game-id>/slot1..3.json` | pause menu → Save |
| Latest slot | `saves/<game-id>/meta.json` | every save (used by Continue) |
| Theme | `saves/config.json` | theme toggle / quitting |
| Replay `--saves DIR` | that directory instead of `saves/` | every run with the flag |

The saves root is relative to the engine's working directory, not to the
scenario ZIP.

## No in-game audio controls

The engine has no volume, mute or track-select UI. Music is whatever the
scenario's manifest/maps/scripts request, played by the platform backend
(`winmm` on Windows; an external `ffplay`/`mpv`/`aplay`/`paplay` process on
POSIX). Use the OS mixer to control volume. A missing backend or audio device is
never fatal — the game continues silently.
