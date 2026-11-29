# Quickstart: build, run and author your first scenario

This page takes you from an empty checkout to a playable `.zip` scenario in about
ten minutes. The complete source of the example is shown below and is known to
pass `tools/pack_game.py` and `glyphforge --check`.

## 0. What you need

* A C++23 compiler. **g++ is the supported compiler** (the project is built and
  tested with g++ 16.2 from MinGW-w64 on Windows; recent g++ on Linux/macOS
  also works). MSVC is not tested.
* Python 3 (standard library only) for the packaging and music tools.
* A real interactive terminal to play in. Headless `--check` / `--replay`
  commands work anywhere, including CI.

## 1. Build the engine

### Windows (PowerShell)

```powershell
cd GlyphForge
.\build.ps1                 # builds build\glyphforge.exe
.\build.ps1 -Tests          # builds and runs the unit tests
```

`build.bat` is an equivalent batch-file build (pass `tests` to build and run the
tests). Both scripts invoke `g++ -std=c++23 ... -Isrc ... -lwinmm`.

### POSIX

```sh
cd GlyphForge
./build.sh                  # builds build/glyphforge
./build.sh tests            # builds and runs the unit tests
```

### CMake / Make (portable alternatives)

```sh
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure

# or
make            # build/glyphforge
make tests      # build and run build/glyphforge_tests
```

If you prefer a direct compiler invocation, the complete Windows command is
(PowerShell does not expand wildcards for native programs, so the source list is
built explicitly):

```powershell
New-Item -ItemType Directory -Force build | Out-Null
$sources = Get-ChildItem src -Recurse -Filter *.cpp | ForEach-Object FullName
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc `
  @sources -o build/glyphforge.exe -lwinmm
```

On POSIX drop `-lwinmm`; on macOS the audio backend falls back to an external
player if one is installed.

Confirm the build:

```powershell
.\build\glyphforge.exe --version
# GlyphForge 1.0.0 (C++23)
.\build\glyphforge.exe --help
```

## 2. Run the demos

The repository ships two complete packages. Validate them first — `--check`
needs no terminal and exits `0` on success:

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
```

```text
GlyphForge scenario check
  package : games\emberfall.zip
  id      : emberfall
  title   : Emberfall
  version : 1.0.0
  maps    : 3
  scripts : 10
  music   : 5
  items   : 2
  enemies : 2
  perms   : DANGEROUS (exec or file access requested)
  compiled: 10 programs
OK
```

Then play one:

```powershell
.\build\glyphforge.exe games\emberfall.zip
```

Movement is arrow keys / WASD, Confirm is Enter or Space, Esc opens the pause
menu. Emberfall asks for consent to run shell commands — choose *Deny* and it
still plays; the Oracle NPC just takes its fallback branch. The tutorial is
gentler:

```powershell
.\build\glyphforge.exe games\tutorial.zip
```

You can also start the engine with **no arguments** to get the scenario picker,
which scans the current directory and `./games/` for `*.zip` files:

```powershell
.\build\glyphforge.exe
```

No save files are needed; saving is done from the pause menu (Esc → Save) and
writes under `saves/<game-id>/`.

## 3. Make a scenario source tree

A scenario source tree is just a directory with `game.json`, `maps/`,
`scripts/` and (optionally) `music/`. Create `myfirst/` at the repository root.

### `myfirst/game.json`

```json
{
  "format": 1,
  "id": "myfirst",
  "title": "My First Scenario",
  "subtitle": "A one-room hello world",
  "author": "Your Name",
  "version": "1.0.0",
  "description": "A tiny scenario that shows how maps, scripts and the manifest fit together.",
  "theme": "dark",
  "start": { "map": "room", "x": 2, "y": 2, "facing": "down" },
  "player": {
    "name": "Traveller",
    "glyph": "@",
    "level": 1,
    "hp": 30,
    "mp": 5,
    "atk": 5,
    "def": 2,
    "gold": 0,
    "xp": 0
  },
  "credits": "Built from docs/quickstart.md."
}
```

Only `format` (optional, defaults to 1), `id`, `title`, `start` and `player`
(with `name`, `hp`, `atk`, `def`) are required. `items`, `enemies`, `music`,
`permissions`, `subtitle`, `author`, `version`, `description` and `credits` are
optional. Every unknown field is a validation error, so watch the spelling.

### `myfirst/maps/room.json`

A map is a grid of characters. `legend` says what each character means
(`solid` tiles block movement) and which glyph to draw. The start position is
`(2,2)` in this 8×6 room; the NPC stands at `(3,2)`.

```json
{
  "format": 1,
  "id": "room",
  "name": "First Room",
  "legend": {
    "#": { "glyph": "█", "solid": true, "name": "Stone wall" },
    ".": { "glyph": "·", "solid": false, "name": "Floor" }
  },
  "tiles": [
    "########",
    "#......#",
    "#......#",
    "#......#",
    "#......#",
    "########"
  ],
  "npcs": [
    { "id": "greeter", "name": "Greeter", "glyph": "G", "x": 3, "y": 2,
      "facing": "down", "script": "scripts/greeter.gfs" }
  ]
}
```

Note that the NPC is **not** painted into `tiles`; the tile under an NPC must be
walkable and the NPC glyph is drawn on top. The map `id` must exactly match the
file name (`room.json` → `"room"`).

### `myfirst/scripts/greeter.gfs`

```gfs
# scripts/greeter.gfs
# Every line is one command. Indentation is ignored; # starts a comment.

say "Greeter" "Hello, {player.name}! Welcome to GlyphForge."
choice "Will you stay a while?"
    option "Yes, gladly." -> stay
    option "Actually, goodbye." -> farewell
endchoice
jump stay

::stay
say "Greeter" "Then let this be the first of many stories."
end_game "You have finished your first scenario.\n\nBuild another one!"

::farewell
say "Greeter" "Farewell. The door is always open."
```

`{player.name}` is text interpolation: it is replaced by the current value of
the player name when the line is shown. `{{` and `}}` produce literal braces.

Your tree now looks like this:

```text
myfirst/
  game.json
  maps/room.json
  scripts/greeter.gfs
```

## 4. Validate and pack

`tools/pack_game.py` validates the whole source tree and writes
`<directory>.zip` next to it. It refuses to write an archive if validation
fails.

```powershell
python tools\pack_game.py myfirst
```

```text
== validating myfirst
Packed myfirst.zip
  game.json                          542 B ->      308 B ( 56.8%)
  maps/room.json                     463 B ->      225 B ( 48.6%)
  scripts/greeter.gfs                490 B ->      307 B ( 62.7%)
  3 files, 1495 B -> 840 B (56.2% of original)
  archive: 1174 B
```

(Exact byte counts vary with your whitespace; the structure and the `Packed`
line are the important parts.)

Now let the engine validate the finished archive:

```powershell
.\build\glyphforge.exe --check myfirst.zip
```

```text
GlyphForge scenario check
  package : myfirst.zip
  id      : myfirst
  title   : My First Scenario
  version : 1.0.0
  maps    : 1
  scripts : 1
  music   : 0
  items   : 0
  enemies : 0
  perms   : safe
  compiled: 1 programs
OK
```

## 5. Play it

```powershell
.\build\glyphforge.exe myfirst.zip
```

Choose **New Game**, then walk east (Right/D) so you are facing the Greeter, and
press Enter. The first frame and the dialogue look like this (captured with
`--replay ... --frames`):

```text
--- step 3 confirm ---
   My First Scenario  ·  First Room                           Traveller  Lv1  HP 30/30  MP 5/5  0G




                                              ████████
                                              █······█
                                              █·@G···█
                                              █······█
                                              █······█
                                              ████████



 ┌────────────────────────────────────────────────────────────────────────────────────────────────┐
 │  Greeter                                                                                       │
 │  Hello, Traveller! Welcome to GlyphForge.                                                      │
 │                                                                                                │
 │                                                                                                │
 │                                                                                                │
 │                                                                                             ▼  │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
```

Confirm advances dialogue, then opens the choice; choose *Yes, gladly.* to reach
the ending screen.

### Verify headless with a replay

You can drive the whole scenario without a terminal. Put one action per line in
a text file (`#` comments and blank lines are ignored):

```text
# myfirst.replay
confirm
right
confirm
confirm
confirm
confirm
```

```powershell
.\build\glyphforge.exe myfirst.zip --replay myfirst.replay --seed 1
```

The final line is a JSON snapshot. The last action above confirms the ending;
you should see `"state":"ending"` and a non-empty `"ending"` field (and
`"flags":{}` because this scenario uses no flags). Add `--frames` to print a
plain-text frame after every action, which is the fastest way to see what the
engine is doing. See [troubleshooting.md](troubleshooting.md#debugging-with-replay-and-frames)
for more.

## 6. Where to go from here

You now have the whole loop: **edit source tree → pack → check → play**. The
natural next steps are:

1. [scenario-format.md](scenario-format.md) — every manifest and map field, the
   ZIP contract, items, enemies, music, permissions and save files.
2. [script-reference.md](script-reference.md) — every command, expression and
   variable in GFS.
3. [cookbook.md](cookbook.md) — working recipes for quests, gates, shops,
   battles, cutscenes and branching dialogue, mostly copied from the bundled
   demos.
4. [security.md](security.md) — before you add `exec`, `read_file` or
   `write_file` to a scenario, and before you play someone else's.

Two useful habits:

* Run `--check` after every edit; it compiles **every** script in the package,
  not just the ones the current map can reach.
* Keep the demo sources (`games/emberfall/`, `games/tutorial/`) open as
  reference — they are small, commented and idiomatic, and the tutorial scripts
  are explicitly written as a teaching example.
