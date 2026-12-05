# GlyphForge changelog

All notable changes to this project are documented in this file.
The format is based on Keep a Changelog and this project adheres to
[Semantic Versioning](https://semver.org/).

## [1.1.1] - 2026-12-05

### Added

- **Battle action order display**: the battle status panel now shows the
  remaining action order for the current round as numbered unit names, with the
  active unit bracketed and the order based on speed/initiative.
- **GitHub Actions release pipeline**: `.github/workflows/release.yml` builds
  and tests the engine on Windows (MinGW-w64), Linux and macOS for every push,
  and on `v*` tags publishes a GitHub Release with the Windows installer,
  portable archives and SHA-256 checksums.
- `build.sh` accepts `EXTRA_FLAGS` for release builds (static libstdc++/libgcc).

### Fixed

- Tactical battle: selecting **Attack** with no living enemy inside the unit's
  `range` no longer opens an empty target-selection phase. The action menu stays
  open (with a `No target in range.` log line) so the player can choose a skill,
  item, Defend or Leave instead.
- Tactical battle: cancelling the action menu after moving now undoes the move
  and returns to the movement phase, so the player can reposition before
  committing an action.

## [1.1.0] - 2026-11-30

GlyphForge 1.1 turns the terminal RPG engine into an installable, localized,
authoring-capable game tool.

### Added

- **Own application icon**: a hand-written C++ icon generator
  (`tools/icon_gen.cpp`) produces `assets/glyphforge.ico` (16/32/48/256 px);
  the icon and VERSIONINFO are embedded in the engine, setup and uninstaller,
  and the console window gets the icon and title at startup.
- **Installer and multi-file distribution**: `build.ps1 -Package` builds a
  `dist/` directory and a self-extracting `GlyphForge-1.1.0-Setup.exe`
  (GUI setup stub + appended ZIP payload). Setup installs per-user, creates
  Start Menu and Desktop shortcuts, registers an uninstaller and installs the
  engine, language files, documentation, demo scenarios and uninstaller as
  separate files.
- **Built-in C++ scenario packer** (`glyphforge --pack <source-dir>`): builds
  and validates `.zip` scenarios without Python or external tools. The
  previous Python packer and music generator scripts were removed.
- **Studio** (`glyphforge --studio`, or `N` in the scenario picker): in-app
  scenario authoring. Create projects, edit the manifest, paint maps, place
  NPCs/triggers/exits, edit scripts with a UTF-8 line editor, edit items,
  enemies, classes, skills, achievements, actors and encounters, validate,
  pack and playtest without leaving the software.
- **Trilingual engine UI**: English, Simplified Chinese and Japanese UI
  strings live in separate `lang/en.json`, `lang/zh.json`, `lang/ja.json`
  files. Switch at runtime with `--lang`, the picker `L` key or the pause
  menu Language entry; the choice is stored in `saves/config.json`. Scenarios
  remain single-language content and may declare their content `language`.
- **Chinese documentation**: every documentation file has a Chinese
  translation (`.zh-CN.md`).
- **Colored UI**: terminal rendering now supports truecolor foreground and
  background cells while keeping the pure black/white dark and light themes.
- **Per-scenario UI customization**: manifest `ui` palette roles, per-tile
  `fg`/`bg`, NPC/item/skill colors, custom borders, map frame, dialogue
  position, HUD/hint/playtime toggles, title art and cursor glyph.
- **Mouse support**: hover highlights the map tile under the cursor; a left
  click auto-walks the player there with BFS pathfinding. The tactical battle
  also accepts mouse clicks for cursor/target selection.
- **Tactical combat**: many-vs-many grid battles (default 14x8) with terrain,
  speed-based initiative/rounds, 8-direction movement ranges, melee and ranged
  attacks, active skills with MP/cooldown, single/radius/line/cross shapes,
  heals, items, defend, flee and distance-based disengagement. Enemies support
  custom JSON AI rules (`when` conditions, action, target, skill).
- **Classes and skill trees**: class definitions with stat bonuses, per-level
  growth, movement/range and starting skills; a class selection screen; skill
  points on level-up; prerequisite/level/point-gated skill learning and a
  skill tree screen (`K`).
- **Achievements**: per-scenario achievement trees (parents/children, hidden
  nodes), unlocked from scripts, persisted in a player profile file, and shown
  in an achievements screen (`Y`).
- **Equipment and inventory**: weapon, armor and accessory slots with stat
  bonuses; `E` opens the inventory; use consumables, equip and unequip items;
  starting equipment and script `equip`/`unequip` commands.
- **Random variables**: `random(min, max)` expression function with the
  session's seeded RNG.
- **Playtime and profile statistics**: persistent per-scenario profile with
  total playtime, playthroughs, steps, battles won/lost/fled, items used,
  deaths and achievements, plus a Statistics screen.
- **Party members**: recruitable actors, `join`/`leave` script commands and
  many-vs-many battles.
- **Version 1.1.0** everywhere: CLI, resources, installer, documentation.

### Changed

- Battle command accepts either an enemy id (single enemy) or an encounter id
  (group with terrain/music/escape settings).
- `battle.result` is still `"win"`, `"defeat"` or `"flee"`; new read-only
  `battle.rounds`, `battle.damage_dealt`, `battle.damage_taken`.
- Scripts reject unknown variable *names* at compile time (typos in flags are
  still valid unset flags); UTF-8 BOM scripts are accepted.
- Save files include progression (class/skill points/learned skills/equipment)
  and party; profiles live in `saves/profiles/<scenario-id>.json`.
- Window identity (icon, title, version resource) is set at startup.
- Build scripts gained resources, static setup/uninstaller builds, a
  `-Package` mode and warning-free defaults.

### Fixed

- POSIX `exec` no longer waits 30 seconds for instant commands (POLLHUP EOF).
- Windows `exec` exit-code race fixed; timed-out commands kill the process
  tree; OEM-encoded output is decoded.
- `read_file -> flag.<name>` no longer rejected.
- Windows save replacement is atomic (`MoveFileExW`).
- Missing `src/app.cpp` in several documented build paths.
- Scenario default theme is no longer ignored.

## [1.0.0] - 2026-11-29

Initial release: pure-terminal monochrome 2D RPG engine with ZIP scenarios,
GFS scripting, dialogue/choices, items, 1v1 battles, save slots, WAV music,
dangerous `exec`/file permissions with consent, two demo scenarios, authoring
documentation and headless check/replay tooling.
