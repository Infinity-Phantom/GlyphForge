# GlyphForge 1.1.1

[中文](./README.zh-CN.md)

GlyphForge is a **pure-terminal, color-capable, data-driven 2D RPG engine** with
a built-in scenario editor, a C++ scenario packer, trilingual UI and a
many-vs-many tactical battle system. You do not write C++ to make a game: you
build a scenario as a `.zip` package of JSON maps, GFS event scripts, a small
manifest and optional WAV music, and the engine turns it into a playable
exploration RPG with dialogue, choices, shops, party members, tactical battles
and endings.

Version 1.1.1 is the "own software" release: it ships with its own icon and
Windows installer, it can create and pack scenarios without Python, its UI is
localized (English, Simplified Chinese, Japanese), and its rendering supports
truecolor palettes while keeping the original monochrome dark/light themes as
defaults.

```text
   GLYPHFORGE                                                    dark  ·  emberfall.zip  ·  v1.1.1

           ╔════════════════════════════════════════════════════════════════════════════╗
           ║                          ___ __  __ ___ ___ ___                            ║
           ║                         | __|  \/  | _ ) __| _ \                           ║
           ║                         | _|| |\/| | _ \ _||   /                           ║
           ║                         |___|_|  |_|___/___|_|_\                           ║
           ║                             A SMALL TALE OF ASHES                          ║
           ║                                 Emberfall                                  ║
           ║                           A small tale of ashes                            ║
           ║    ▸ New Game                                                              ║
           ║      Continue  (saves found)                                               ║
           ║      Load Game                                                             ║
           ║      Scenario Info                                                         ║
           ║      Change Scenario                                                       ║
           ║      Quit                                                                  ║
           ║ Up/Down select   Enter confirm   T theme   language: en                    ║
           ╚════════════════════════════════════════════════════════════════════════════╝
```

## Highlights

* **Terminal-native RPG engine** — runs in a normal terminal/console on
  Windows, Linux and macOS. No window toolkit, no graphics files: box drawing,
  Unicode glyphs, optional truecolor.
* **Playable demos** — two complete scenarios ship with the repository and the
  installer (`games/emberfall.zip`, `games/tutorial.zip`).
* **Authoring inside the app** — `glyphforge --studio` (or `N` in the scenario
  picker) opens Studio: create projects, edit the manifest, paint maps, place
  NPCs/triggers/exits, edit scripts and game data, then validate, pack and
  playtest.
* **No Python required** — the engine itself packs, validates and replays
  scenarios (`--pack`, `--check`, `--replay`). The old Python packer and music
  generator were removed in 1.1.
* **Installable software** — `build.ps1 -Package` produces a `dist/` folder and
  a self-extracting `GlyphForge-1.1.1-Setup.exe` with a per-user installer,
  Start Menu/Desktop shortcuts, an uninstaller and an application icon.
* **Trilingual engine UI** — English, Simplified Chinese and Japanese strings
  live in `lang/en.json`, `lang/zh.json`, `lang/ja.json`; switch with `--lang`,
  the picker `L` key or the pause-menu Language entry. Every documentation page
  also has a Chinese `.zh-CN.md` sibling.
* **Tactical combat** — grid battles (default 14×8) with terrain, speed-based
  initiative and rounds, movement ranges, melee/ranged attacks, AoE shapes
  (single/radius/line/cross), MP/cooldowns, heals, items, defend, flee and
  distance-based disengagement. The status panel shows the numbered action
  order with the active unit highlighted. Enemies use JSON AI rules.
* **Classes, skill trees and achievements** — class bonuses and per-level
  growth, skill points, prerequisite/level/point-gated skill learning, a
  per-scenario achievement tree and a persistent player profile.
* **Equipment and inventory** — weapon/armor/accessory slots with stat
  bonuses, consumables, and `E` to manage everything in game.
* **Party members** — recruitable actors join with `join`; battles can be
  many-vs-many.
* **Colored, customizable UI** — scenario palettes, per-tile `fg`/`bg`,
  NPC/item/skill colors, custom borders, map frame, dialogue position,
  HUD/hint/playtime toggles, `title_art` and cursor glyph.
* **Mouse support** — hover highlights the map tile under the cursor and a
  click auto-walks there; the battle screen accepts mouse clicks too.
* **Persistence** — three save slots per scenario plus a profile that tracks
  playtime, playthroughs, steps, battles, items used and achievements.
* **Headless tooling** — `--check` validates a package; `--replay` drives a
  full session from an actions file and prints a JSON snapshot; `--frames`
  prints the rendered screen after every step.

## Requirements

| Requirement | Notes |
| --- | --- |
| **g++ with C++23** | The supported compiler is g++ (built and tested with g++ 16.2 from MinGW-w64 on Windows). Recent g++ on Linux/macOS also works. MSVC is not tested. |
| **Windows 10+ or POSIX** | Windows uses the console API, `winmm` audio and the `.rc`/icon resources; Linux/macOS use ANSI/VT output and an external music player. |
| **A real terminal** | At least 64×20 cells; 100×30 or larger recommended. Interactive play needs a console; headless commands work with redirected output. |
| **windres** (Windows packaging only) | MinGW binutils `windres` compiles the icon/VERSIONINFO resources; needed for the engine icon, setup stub, uninstaller and `-Package`. |
| **No Python** | 1.1 does not need Python for anything in the repository workflow. |

## Quick start

### Build (Windows, PowerShell)

```powershell
cd GlyphForge
.\build.ps1                 # builds build\glyphforge.exe (icon + version info)
.\build.ps1 -Tests          # builds and runs the unit test suite
.\build.ps1 -Clean -Tests   # clean rebuild + tests
.\build.ps1 -Run            # build, then launch the engine
```

`build.bat` is an equivalent batch-file build (`build.bat tests` for the test
suite). Both invoke `g++ -std=c++23 -O2 -Wall -Wextra ... -Isrc ... -lwinmm`
and link the compiled resources.

### Build (POSIX)

```sh
cd GlyphForge
./build.sh          # builds build/glyphforge
./build.sh tests    # builds and runs the unit tests
```

### Build (CMake or Make)

```sh
cmake -S . -B build-release && cmake --build build-release
ctest --test-dir build-release --output-on-failure

# or
make            # build/glyphforge
make tests      # build and run build/glyphforge_tests
make run
```

On Windows, CMake also compiles `src/resources/glyphforge.rc` and links
`winmm`. The Makefile is intended for POSIX (or MinGW shells); for a complete
Windows build with icon resources use `build.ps1`, `build.bat` or the direct
command below.

### Direct g++ command (Windows, PowerShell)

PowerShell does not expand wildcards for native programs, so list the sources.
This is the command `build.ps1` performs, including the resource object:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
windres -Iassets src\resources\glyphforge.rc -O coff -o build\glyphforge_res.o
$sources = @(
    "src\main.cpp", "src\app.cpp"
) + (Get-ChildItem -Path src\core, src\game, src\ui -Recurse -Filter *.cpp |
     ForEach-Object { $_.FullName })
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter `
    -Wno-missing-field-initializers -Isrc @sources build\glyphforge_res.o `
    -o build\glyphforge.exe -lwinmm -static -static-libgcc -static-libstdc++
```

On POSIX the shell expands the wildcards, and there are no resources or
`winmm`:

```sh
g++ -std=c++23 -O2 -Wall -Wextra -Isrc \
    src/main.cpp src/app.cpp src/core/*.cpp src/game/*.cpp src/ui/*.cpp \
    -o build/glyphforge
```

Confirm the build and check the version:

```powershell
.\build\glyphforge.exe --version    # GlyphForge 1.1.1 (C++23)
.\build\glyphforge.exe --help
```

### Run

```powershell
# validate a package (no terminal needed)
.\build\glyphforge.exe --check games\emberfall.zip

# play a demo
.\build\glyphforge.exe games\emberfall.zip

# no arguments: interactive scenario picker (scans .\ and .\games\ for *.zip)
.\build\glyphforge.exe
```

The tutorial is the gentler introduction:

```powershell
.\build\glyphforge.exe games\tutorial.zip
```

## Command-line reference

```text
glyphforge [scenario.zip] [options]
glyphforge --studio
glyphforge --pack <source-dir> [--out file.zip]
glyphforge --build-installer --dist <dir> --stub <setup-stub.exe> --output <setup.exe>
```

| Option | Meaning |
| --- | --- |
| `--lang en\|zh\|ja` | UI language; missing files fall back to English. |
| `--theme dark\|light` | Force the color theme for this run (scenario default otherwise). |
| `--trust` | Allow dangerous scenario actions (`exec`, file access) without asking. Only for scenarios you wrote or trust. |
| `--deny-dangerous` | Deny dangerous actions without showing the consent screen. |
| `--check [scenario]` | Validate the package: ZIP, JSON, schema, maps, references, WAV, scripts; prints a summary and exits 0/1. |
| `--replay FILE` | Headless run driven by an actions file; prints a JSON snapshot of the final state. |
| `--frames` | With `--replay`: print a plain-text 100×30 frame before and after every action. |
| `--instant` | Disable typewriter text and `wait` delays (used by `--replay`). |
| `--seed N` | Deterministic RNG seed for battles and `random()` (`0` = random seed). |
| `--saves DIR` | Save/config directory (default: `saves` next to the working directory). |
| `--pack DIR` | Validate a scenario source directory and build its `.zip` (default `<parent>/<dir>.zip`). |
| `--out FILE` | With `--pack`, write the archive to a specific path. |
| `--studio` | Open the in-app scenario editor. |
| `--build-installer --dist DIR --stub FILE --output FILE` | Build a self-extracting setup executable from a distribution folder and a GUI stub. |
| `-h`, `--help` / `-V`, `--version` | Usage / version. |

Exit codes: `0` success, `1` validation/build failure, `2` usage error (bad
option, missing argument, unknown replay action).

## Packaging and installation

### Pack a scenario (no Python)

```powershell
.\build\glyphforge.exe --pack games\emberfall
# Packed emberfall (27 files) -> games\emberfall.zip
.\build\glyphforge.exe --check games\emberfall.zip
```

`--pack` reads a source directory (`game.json` at its root), validates the whole
scenario the same way `--check` does (including compiling every script), and
writes a deterministic STORE-method ZIP. It refuses to write a broken archive.
The same pack-and-validate path is used by Studio's **Pack** action (F4).

### Build the Windows installer

```powershell
.\build.ps1 -Package
```

This rebuilds the engine, the GUI setup stub (`build\GlyphForgeSetupStub.exe`),
the uninstaller (`build\GlyphForgeUninstall.exe`), a distribution folder
`build\dist\`, and the self-extracting installer:

```text
build\
  glyphforge.exe
  GlyphForgeUninstall.exe
  GlyphForge-1.1.1-Setup.exe
  dist\
    glyphforge.exe
    GlyphForgeUninstall.exe
    lang\            (UI language files)
    docs\            (documentation, English and Chinese)
    games\           (packed demo scenarios + games/README.md)
    README.md  README.zh-CN.md  CHANGELOG.md  CHANGELOG.zh-CN.md
```

Running the setup executable:

1. asks for confirmation (no administrator rights required);
2. extracts the payload to `%LOCALAPPDATA%\Programs\GlyphForge`;
3. creates `GlyphForge.lnk` in the Start Menu and on the Desktop;
4. registers an uninstall entry under
   `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\GlyphForge`.

Uninstall through **Windows Settings → Apps → GlyphForge**, or run
`GlyphForgeUninstall.exe` from the install directory. The installer, uninstaller
and icon are Windows-only build artifacts; POSIX builds are plain executables
that you copy wherever you like. The installer layout (GUI stub + appended ZIP
payload + footer) is documented in `docs/packaging.md`.

### GitHub Actions releases

Every push and pull request builds and tests the engine on **Windows
(MinGW-w64), Linux and macOS** in GitHub Actions
(`.github/workflows/release.yml`). Pushing a version tag publishes a GitHub
Release automatically:

```bash
git tag v1.1.1
git push origin v1.1.1
```

The release contains `GlyphForge-1.1.1-Setup.exe` (Windows installer),
`GlyphForge-1.1.1-windows-x86_64-portable.zip`,
`GlyphForge-1.1.1-linux-x86_64.tar.gz`,
`GlyphForge-1.1.1-macos-arm64.tar.gz` and a `SHA256SUMS.txt` file.

## Controls summary

| Key | Action |
| --- | --- |
| Arrows or `WASD` | move / move the cursor in menus and battles |
| `Enter` or `Space` | confirm, talk, advance dialogue, confirm battle action |
| `Esc` | pause menu, back, or skip the battle movement phase |
| `E` | inventory and equipment |
| `K` | skill tree (spend skill points) |
| `Y` | achievement tree |
| `T` | toggle dark/light monochrome theme |
| `PageUp` / `PageDown` | scroll long lists and info pages |
| Mouse | hover a map tile to highlight it; left click auto-walks there |
| Picker: `L` / `N` / `R` / `Q` | language / Studio / rescan / quit |

Every screen, the battle grid and the full Studio key map are documented in
[`docs/controls.md`](docs/controls.md).

## Authoring a scenario

A scenario source tree is a directory with this shape:

```text
mygame/
  game.json          required  manifest: id, title, start, player, classes, skills,
                               items, enemies, actors, encounters, achievements,
                               music, ui, permissions
  maps/<id>.json     required  grid maps: legend (glyphs, solid, fg/bg), tiles,
                               exits, NPCs, triggers, on_enter hook
  scripts/<name>.gfs optional  GFS event scripts (dialogue, choices, quests,
                               battles, warps, rewards, endings)
  music/<name>.wav   optional  looping PCM WAV tracks (8/16-bit mono or stereo)
```

1. Write the files (or create the project in Studio: `glyphforge --studio`).
2. Pack: `glyphforge --pack mygame` → `mygame.zip`.
3. Validate: `glyphforge --check mygame.zip`.
4. Play: `glyphforge mygame.zip` — or use Studio F5 to playtest.
5. Test headlessly: `glyphforge mygame.zip --replay actions.txt --seed 7`.

The 15-minute guided version is
[`docs/quickstart.md`](docs/quickstart.md). Every language command, field and
constraint is in
[`docs/scenario-format.md`](docs/scenario-format.md) and
[`docs/script-reference.md`](docs/script-reference.md); copy-paste patterns are
in [`docs/cookbook.md`](docs/cookbook.md).

## Bundled demos

| Package | Theme | What it shows |
| --- | --- | --- |
| `games/emberfall.zip` | dark | 3 maps, a full quest, 2 classes, 9 skills, 8 items with equipment, a 4-node achievement tree, a recruitable party member, 2 tactical encounters (including a 3-vs-3 boss), an `exec` permission demo, 5 music tracks. |
| `games/tutorial.zip` | light | 1 map, one class/skill/equipment item, a 3-node achievement tree, a guided lesson and a 2-enemy tactical battle. |

Source trees live in `games/emberfall/` and `games/tutorial/`; the `.zip` files
next to them are build products. Repack them with the engine:

```powershell
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
```

A step-by-step walkthrough, the exact replay commands and captured screens are
in [`docs/demo-walkthrough.md`](docs/demo-walkthrough.md).

## Documentation

English documentation lives in `docs/`; Chinese translations are the matching
`*.zh-CN.md` files (translation is maintained as a separate task — the English
pages are authoritative for 1.1.1).

| Page | English | 中文 |
| --- | --- | --- |
| Documentation index | [`docs/README.md`](docs/README.md) | [`docs/README.zh-CN.md`](docs/README.zh-CN.md) |
| Build, run and first scenario | [`docs/quickstart.md`](docs/quickstart.md) | [`docs/quickstart.zh-CN.md`](docs/quickstart.zh-CN.md) |
| Package format reference | [`docs/scenario-format.md`](docs/scenario-format.md) | [`docs/scenario-format.zh-CN.md`](docs/scenario-format.zh-CN.md) |
| GFS scripting language | [`docs/script-reference.md`](docs/script-reference.md) | [`docs/script-reference.zh-CN.md`](docs/script-reference.zh-CN.md) |
| Tactical combat and AI | [`docs/combat.md`](docs/combat.md) | [`docs/combat.zh-CN.md`](docs/combat.zh-CN.md) |
| Classes, skills, achievements | [`docs/progression.md`](docs/progression.md) | [`docs/progression.zh-CN.md`](docs/progression.zh-CN.md) |
| Equipment and inventory | [`docs/inventory.md`](docs/inventory.md) | [`docs/inventory.zh-CN.md`](docs/inventory.zh-CN.md) |
| Colors and UI customization | [`docs/customization.md`](docs/customization.md) | [`docs/customization.zh-CN.md`](docs/customization.zh-CN.md) |
| Localization | [`docs/localization.md`](docs/localization.md) | [`docs/localization.zh-CN.md`](docs/localization.zh-CN.md) |
| Packing and installer | [`docs/packaging.md`](docs/packaging.md) | [`docs/packaging.zh-CN.md`](docs/packaging.zh-CN.md) |
| Studio scenario editor | [`docs/studio.md`](docs/studio.md) | [`docs/studio.zh-CN.md`](docs/studio.zh-CN.md) |
| Cookbook (verified recipes) | [`docs/cookbook.md`](docs/cookbook.md) | [`docs/cookbook.zh-CN.md`](docs/cookbook.zh-CN.md) |
| Controls, every screen | [`docs/controls.md`](docs/controls.md) | [`docs/controls.zh-CN.md`](docs/controls.zh-CN.md) |
| Troubleshooting and debugging | [`docs/troubleshooting.md`](docs/troubleshooting.md) | [`docs/troubleshooting.zh-CN.md`](docs/troubleshooting.zh-CN.md) |
| Demo walkthrough | [`docs/demo-walkthrough.md`](docs/demo-walkthrough.md) | [`docs/demo-walkthrough.zh-CN.md`](docs/demo-walkthrough.zh-CN.md) |
| Security and dangerous actions | [`docs/security.md`](docs/security.md) | [`docs/security.zh-CN.md`](docs/security.zh-CN.md) |

Other documents:

* [`games/README.md`](games/README.md) — the demo packages, quests and how to repack them.
* [`CHANGELOG.md`](CHANGELOG.md) — the 1.1.1 change list.

## Project layout

```text
assets/            glyphforge.ico (generated by tools/icon_gen.cpp)
docs/              English documentation + .zh-CN.md translations
games/             demo scenario source trees and packed .zip packages
lang/              engine UI strings: en.json, zh.json, ja.json
src/
  main.cpp         entry point
  app.cpp          CLI, scenario picker, consent screen, session loop, Studio host
  core/            JSON, ZIP reader/writer, DEFLATE, UTF-8, localization
  game/            content model/validator, script compiler/runtime, session,
                   renderer, tactical battle, profile/progression, saves,
                   in-app packer, Studio, installer payload
  ui/              Canvas, terminal renderer/input, WAV music player
  resources/       Windows .rc icon + VERSIONINFO resources
  setup.cpp        self-extracting GUI installer stub
  uninstall.cpp    GUI uninstaller
tests/             unit tests, replay action files and data fixtures
tools/             icon_gen.cpp (C++ icon generator)
build.ps1 / build.bat / build.sh / CMakeLists.txt / Makefile
```

## Tests

```powershell
.\build.ps1 -Tests        # builds and runs build\glyphforge_tests.exe
```

The suite covers the ZIP reader/inflater and writer, strict JSON, Canvas and
terminal input events, WAV validation, content schema/validation, the GFS
compiler and session runtime, tactical battle rules and AI, profile/progression
math, saves, the in-app packer, the installer payload and Studio host logic.
The command exits non-zero if any test fails. On POSIX use
`./build.sh tests`; with CMake run `ctest --test-dir <build> --output-on-failure`.
Replay files under `tests/replay/` are end-to-end scenario checks — see
[`docs/troubleshooting.md`](docs/troubleshooting.md#debugging-with-replay-and-frames).

## Security

Scenarios can request two dangerous capabilities in `game.json`:

* `exec` — run shell commands with your user privileges;
* `files` — read or write files (`read` or `write`).

When a scenario declares them, the engine shows a consent screen before play
(default: **deny**), and the CLI offers `--trust` and `--deny-dangerous`. A
malicious scenario could read, modify or delete files, run programs or contact
the network. **Only allow scenarios you trust**, and read
[`docs/security.md`](docs/security.md) before you distribute or play one that
uses these permissions. The bundled demos only use `exec` for a harmless
`echo` demonstration with a sandboxed fallback.

Everything else is data-driven: maps, scripts and content cannot execute C++.
The in-app packer and Studio never run scenario content during validation.

## Limitations

* **Terminal only.** There is no GUI or sprite renderer. Truecolor UI depends on
  the terminal; the default themes are still pure monochrome black/white.
* **Scenario content is single-language.** Optional `language` metadata lets the
  picker/info page show its language, but the engine does not translate scenario
  text. Only the engine UI is trilingual.
* **Windows-only packaging.** Icon resources, the setup stub and the installer
  require Windows/MinGW tooling (`windres`, Win32 APIs). POSIX builds have no
  installer.
* **Replays are keyboard-only.** Mouse input cannot be scripted in `--replay`;
  `--frames` renders a fixed 100×30 canvas.
* **Audio is best-effort.** PCM WAV only, no volume/mute UI; on POSIX an external
  `ffplay`/`mpv`/`aplay`/`paplay` is used when available.
* **ZIP limits.** STORE/DEFLATE only (no ZIP64/encryption), ≤4096 entries,
  ≤512 MiB total uncompressed, ≤16 MiB per music file, ≤256 maps, ≤8 MiB of
  script source.
* **Studio is a TUI editor.** It edits scenario source directories (not `.zip`
  files), needs at least 80×24 cells, and has no undo/redo. Pack and validate
  (F3/F4) after editing.
* **No scripting loops.** GFS has no `while`; the runtime caps a script at
  200,000 instructions between yields and reports an error instead of hanging.
* Saves and `saves/config.json` live relative to the working directory unless
  `--saves` is given.
* A package is not rebuilt automatically: after editing a source tree, re-run
  `glyphforge --pack` (or Studio's Pack action).

## Version and compatibility

* Engine version **1.1.1** (`src/version.hpp` is the single source of truth).
* Package format is still `"format": 1`; all 1.1 additions are optional fields,
  so 1.0 scenario packages keep loading. Unknown fields are still rejected.
* Saves record the scenario version; a save created for a different scenario
  version is refused (`save was created for a different scenario version`).
* See [`CHANGELOG.md`](CHANGELOG.md) for the full 1.1.1 change list.

## Credits

GlyphForge is developed by Infinity-Phantom. Built with g++ and C++23; no
third-party runtime dependencies are required. The two demo scenarios, the
music loops and the application icon are original assets included with the
project.
