# GlyphForge

**GlyphForge** is a pure-terminal, monochrome, data-driven 2D RPG engine written
in C++23 and built with g++. It plays in a text console — no graphics, no colour,
no mouse — and turns `.zip` scenario packages into playable exploration RPGs with
dialogue, choices, items, shops, turn-based battles and endings.

```text
   GLYPHFORGE                                                               dark  |  emberfall.zip

             ┌────────────────────────────────────────────────────────────────────────┐
             │   G L Y P H F O R G E                                                  │
             │   a small terminal role-playing engine                                 │
             │                                                                        │
             │   Emberfall                                                            │
             │   A small tale of ashes                                                │
             │                                                                        │
             │    ▸ New Game                                                          │
             │      Continue  (no saves)                                              │
             │      Load Game                                                         │
             │      Scenario Info                                                     │
             │      Change Scenario                                                   │
             │      Quit                                                              │
             │ Up/Down select   Enter confirm   T theme   emberfall.zip               │
             └────────────────────────────────────────────────────────────────────────┘
```

Rendering is strictly black and white: **dark** is white ink on black, **light**
is black ink on white. Emphasis uses bold, underline and inverse video only.
Scenarios are content, not code: JSON maps, a text scripting language, optional
WAV music and a consent-gated set of dangerous capabilities.

## Features

* **Pure terminal, strictly monochrome** — two themes, box-drawing UI, live
  resize, cross-platform terminal backend (Windows console and POSIX).
* **Data-driven scenarios** — a scenario is a single `.zip` with a JSON
  manifest, JSON grid maps and GFS event scripts; no recompilation to author.
* **Exploration** — grid movement, collision, NPC interaction, exits, map
  triggers and per-map `on_enter` hooks.
* **Story scripting** — dialogue with speaker names and typewriter reveal,
  choices, labels/jumps/calls, conditional blocks, flags, stats, item rewards,
  warps, music commands, toasts and endings.
* **RPG systems** — player stats, inventory (heal/mana/key items), script-authored
  shops, XP/gold/drops, level-ups, and 1-vs-1 turn-based battles with
  Attack/Defend/Item/Flee and `battle.result` branches (no automatic game over).
* **Three save slots per scenario** — atomic JSON saves, Continue/Load, playtime
  tracking; theme preference stored globally.
* **Background music** — looping PCM WAV tracks (`winmm` on Windows;
  `ffplay`/`mpv`/`aplay`/`paplay` on POSIX), map/script/battle/title selection.
* **Dangerous permissions, deliberately** — scenarios can declare `exec` and
  file read/write access. The engine asks the player for consent, supports
  `--trust` / `--deny-dangerous`, and degrades gracefully when denied. This is
  powerful and genuinely risky: read [docs/security.md](docs/security.md).
* **Headless tooling** — `--check` validates packages without a terminal;
  `--replay` drives a real session from a recorded actions file and prints a
  final JSON snapshot; `--frames` renders plain-text screens for debugging and
  documentation.
* **Authoring tools** — `tools/pack_game.py` validates a source tree and packs a
  deterministic `.zip`; `tools/gen_music.py` generates the demo WAV loops.
* **Two complete demo scenarios** — a three-map quest (`emberfall.zip`) and a
  one-map tutorial (`tutorial.zip`), with sources and end-to-end replays.

## Requirements

| Requirement | Notes |
| --- | --- |
| **g++ with C++23** | **g++ is the supported compiler.** Developed and tested with g++ 16.2 (MinGW-w64 on Windows); recent g++ on Linux/macOS works. MSVC is not tested. |
| Windows or POSIX | Windows 10+ console (ANSI/VT), or a UTF-8 POSIX terminal. |
| Python 3 | Only for `tools/pack_game.py` and `tools/gen_music.py` (standard library). Not needed to play. |
| CMake ≥ 3.22 (optional) | For the CMake build. The shell/batch scripts and Makefile need only g++. |
| Interactive terminal | To play. `--check` and `--replay` are headless. |
| ~64×20 terminal cells | Minimum practical size; 100×30 or more looks best. |

The code uses `std::expected`, `std::format`, `std::span` and `std::ranges`.
On Windows the audio backend links `-lwinmm`.

## Build

All commands are run from the repository root.

### Windows (PowerShell) — recommended

```powershell
.\build.ps1                 # build build\glyphforge.exe
.\build.ps1 -Tests          # build and run the unit tests
.\build.ps1 -Clean -Tests   # clean, rebuild tests, run them
.\build.ps1 -Run            # build and launch the engine
```

`build.ps1` accepts `-Compiler` (default `g++`), `-Tests`, `-Clean` and `-Run`.

### Windows (batch)

```bat
build.bat            :: builds build\glyphforge.exe
build.bat tests      :: builds and runs build\glyphforge_tests.exe
```

### POSIX (`build.sh`)

```sh
./build.sh           # builds build/glyphforge
./build.sh tests     # builds and runs the test suite
```

### CMake

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

This builds `glyphforge` and `glyphforge_tests` and registers the tests with
CTest.

### Make

```sh
make            # build/glyphforge
make tests      # build/glyphforge_tests and run it
make run        # build and launch
make clean
```

On Windows, `make` requires `mkdir`/`rm` in the environment; prefer the
PowerShell or batch scripts there.

### Direct g++ command

```powershell
# Windows (PowerShell expands the source list explicitly)
New-Item -ItemType Directory -Force build | Out-Null
$sources = Get-ChildItem src -Recurse -Filter *.cpp | ForEach-Object FullName
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc `
  @sources -o build/glyphforge.exe -lwinmm
```

```sh
# POSIX
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc \
  src/main.cpp src/app.cpp src/core/*.cpp src/game/*.cpp src/ui/*.cpp \
  -o build/glyphforge
```

## Run

```powershell
# scenario picker: scans the current directory and ./games/ for *.zip
.\build\glyphforge.exe

# play a specific package
.\build\glyphforge.exe games\emberfall.zip
.\build\glyphforge.exe games\tutorial.zip

# validate headlessly (exit 0 = OK)
.\build\glyphforge.exe --check games\emberfall.zip

# headless replay with a final JSON snapshot
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7
```

### Controls (summary)

| Action | Keys |
| --- | --- |
| Move / select | arrow keys, `WASD`, `HJKL` |
| Confirm / interact | `Enter`, `Space` |
| Menu / back | `Esc` |
| Toggle dark/light theme | `T` |
| Scroll info/output | `PageUp` / `PageDown` |

The title screen offers New Game / Continue / Load Game / Scenario Info / Change
Scenario / Quit. The pause menu (`Esc`) offers Resume / Items / Status / Save /
Load / Toggle Theme / Scenario Info / Quit to Title. Full details, including
battle and command-output keys, are in [docs/controls.md](docs/controls.md).

### CLI options

```text
glyphforge [scenario.zip] [options]

  --theme dark|light   force the colour theme
  --trust              automatically allow dangerous scenario actions
  --deny-dangerous     deny dangerous actions without asking
  --check [scenario]   validate a scenario package and exit
  --replay FILE        headless: replay actions from FILE
  --frames             with --replay, print a plain-text frame per step
  --instant            disable typewriter/waits (used by --replay)
  --seed N             deterministic RNG seed (battles)
  --saves DIR          save/config directory (default: saves)
  -h, --help           show this help
  -V, --version        show the version
```

`--check` exits 0 on success, 1 on validation failure, 2 on usage errors.
`--replay` exits 2 for a bad actions file/unknown action. `--help` and
`--version` exit 0.

## Create a scenario

A scenario source tree looks like this:

```text
mygame/
  game.json               manifest (title, start, player, items, enemies, music, permissions)
  maps/village.json       grid map: legend, tiles, exits, npcs, triggers, on_enter
  scripts/elder.gfs       event script
  music/village.wav       optional looping PCM WAV
```

A script is plain text, one command per line:

```gfs
say "Elder Maeve" "The Warden stole the Ember Shard."
choice "Will you retrieve it?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
give potion 1
notify "Quest started."
return

::decline
say "Elder Maeve" "Come back when your heart is ready."
```

Validate and pack the source tree, then play the resulting ZIP:

```powershell
python tools\pack_game.py mygame
.\build\glyphforge.exe --check mygame.zip
.\build\glyphforge.exe mygame.zip
```

Start with [docs/quickstart.md](docs/quickstart.md) for a complete ten-minute
walkthrough with all files shown.

## Documentation

All authoring and player documentation is under [`docs/`](docs/README.md):

| Page | Contents |
| --- | --- |
| [docs/README.md](docs/README.md) | Documentation index and one-page engine/scenario overview |
| [docs/quickstart.md](docs/quickstart.md) | Build, run the demos, create/validate/pack/play a first scenario |
| [docs/scenario-format.md](docs/scenario-format.md) | Authoritative package format: ZIP rules, every manifest/map field, WAV, saves |
| [docs/script-reference.md](docs/script-reference.md) | Complete GFS language: commands, expressions, variables, errors |
| [docs/security.md](docs/security.md) | Dangerous permissions, consent, `exec`/file semantics, threat model |
| [docs/cookbook.md](docs/cookbook.md) | Verified recipes: quests, gates, shops, battles, cutscenes, saves |
| [docs/controls.md](docs/controls.md) | Every key on every screen, persistence, terminal requirements |
| [docs/troubleshooting.md](docs/troubleshooting.md) | Validation/runtime errors and `--replay`/`--frames` debugging |
| [docs/demo-walkthrough.md](docs/demo-walkthrough.md) | Full Emberfall and First Steps walkthroughs, music, repacking, screens |
| [games/README.md](games/README.md) | The demo packages and their quests |

## Project layout

```text
src/
  core/       utf8, strict JSON, raw DEFLATE inflater, single-volume ZIP reader
  game/       content loader/validator, GFS compiler/runtime, session, save, renderer
  ui/         monochrome canvas, terminal backends, WAV music player
  main.cpp    entry point
  app.cpp     CLI parsing, picker, consent screen, main loop, --check/--replay
tests/        unit tests (test framework + per-module tests) and replay action files
tools/        pack_game.py (validate + deterministic pack), gen_music.py (demo WAVs)
games/        demo scenario source trees and the built .zip packages
docs/         authoring, security, cookbook, controls, troubleshooting, walkthroughs
build.ps1 build.bat build.sh CMakeLists.txt Makefile
```

Internally the engine is split into four layers: `core` (ports, JSON, ZIP,
UTF-8), `game` (content model, scripting, session state machine, save/load,
rendering), `ui` (canvas, terminal, audio) and the app shell.

## Tests

The test suite covers the JSON parser, ZIP reader/inflater, UTF-8 helpers,
canvas rendering, WAV validation, scenario package loading/validation, the GFS
compiler/expression evaluator and full game-session flows (intro, movement,
save/load, menus, permissions, battle outcomes and complete demo playthroughs).
Two recorded replay action files exercise both demo scenarios end to end.

```powershell
.\build.ps1 -Tests          # Windows
.\build.bat tests
./build.sh tests            # POSIX
make tests
ctest --test-dir build --output-on-failure   # CMake
```

Headless scenario QA (the replays are real recorded playthroughs):

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3
```

`tests/replay/*.txt` are plain text: one action per line, `#` comments allowed.
`--frames` turns them into a visual debugging tool. See
[docs/troubleshooting.md](docs/troubleshooting.md#debugging-with-replay-and-frames).

## Demo packages

| Package | Source | What it demonstrates |
| --- | --- | --- |
| [`games/emberfall.zip`](games/emberfall.zip) | `games/emberfall/` | Three maps, a full fetch quest, 5 NPCs, choices, script shop, gated gate, boar boss and Warden boss fights with defeat recovery, item pickup, 5 music tracks, `exec` demo with a safe deny fallback, and an ending. |
| [`games/tutorial.zip`](games/tutorial.zip) | `games/tutorial/` | One light-theme map with commented teaching scripts: first-visit intro, `on_enter`, NPC choice, repeatable battle trigger, one-time item pickup, `end_game`. |

Rebuild both packages from source:

```sh
python tools/gen_music.py
python tools/pack_game.py games/emberfall games/tutorial
```

The full quest walkthroughs, coordinates and captured screens are in
[docs/demo-walkthrough.md](docs/demo-walkthrough.md).

## Security warning

Scenarios can request permission to **run shell commands and read/write files**
with your user privileges. The engine shows a consent screen at load time and
supports `--trust` and `--deny-dangerous`, but these are capabilities, not a
sandbox. If you allow them, a malicious scenario can do anything your account
can do — read, modify or delete files, run programs, contact the network. Only
allow scenarios you trust; when in doubt deny (the default) or inspect the ZIP
first. Authors: request the minimum permissions, provide fallbacks when denied,
and never interpolate untrusted data into shell commands or file paths. Read
[docs/security.md](docs/security.md) before using this feature, and
[docs/scenario-format.md](docs/scenario-format.md#47-permissions) for the
manifest fields.

## Limitations

* Terminal only; strictly monochrome; keyboard only (no mouse, no gamepad, no
  graphics or image assets).
* g++ is the supported compiler; MSVC and non-C++23 toolchains are not tested.
* Single-player, single-party (one player character); battles are 1-vs-1 and
  turn-based.
* The scripting language has no functions-with-locals, arrays, loops or string
  indexing; loops are written with labels and jumps and must yield.
* Maps are rectangular grids up to 256×256; music is PCM WAV only (no OGG/MP3)
  and the engine has no volume/mute UI.
* Saving only happens in exploration (three slots); in-flight dialogue, battle,
  `wait` and `var.*` state are not persisted.
* `theme` in `game.json` is a per-scenario default: it applies until the player
  stores a theme preference (`saves/config.json`) or passes `--theme`; it is not
  a per-scene override.
* `exec`/file permissions are intentionally unscoped and unsandboxed and depend
  entirely on player consent.
* No network code, no achievements, no localization framework.
* Built with `-Wall -Wextra`; warnings may appear with compilers/flags other
  than the tested g++ 16.2 configuration.

## Version

GlyphForge 1.0.0. `glyphforge --version` prints the version and build language.

## Credits

GlyphForge is authorized by Infinity-Phantom. The engine, script language,
documentation and demo scenarios in this repository are original work for this
project; demo music is generated procedurally by `tools/gen_music.py`.

## License

No license file is included in this repository; treat the source and demo
content as provided for evaluation unless a license is added.
