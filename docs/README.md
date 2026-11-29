# GlyphForge documentation

GlyphForge is a **pure-terminal, monochrome, data-driven 2D RPG engine**. You do
not write C++ to make a game: you build a scenario as a `.zip` package of JSON
maps, GFS event scripts, a small manifest and optional WAV music, and the engine
turns it into a playable exploration RPG with dialogue, choices, items, shops,
battles and endings.

Everything on screen is black and white. The engine draws in a grid of terminal
cells and uses only two themes:

* **dark** — pure white ink on a pure black background;
* **light** — pure black ink on a pure white background.

No colour, no mouse, no graphics files: just text, box drawing and keyboard
input. The two bundled demos (`games/emberfall.zip` and `games/tutorial.zip`)
are complete playable scenarios that also serve as worked examples.

## The scenario concept in one page

A scenario package is a ZIP archive with four kinds of content:

```
game.json                 required  manifest: title, start point, player, items, enemies, music, permissions
maps/<id>.json            required  grid maps: legend, tiles, exits, NPCs, triggers, on_enter hook
scripts/<name>.gfs        optional  event scripts written in the GFS scripting language
music/<name>.wav          optional  looping PCM WAV background tracks (8- or 16-bit)
```

The player explores the map grid with the arrow keys (or WASD). Walking onto an
*exit* tile moves to another map. Walking onto a *trigger* tile, pressing
Confirm while standing on one, or pressing Confirm while facing an NPC runs a
**script**. A script is a plain-text list of one command per line:

```gfs
# scripts/elder.gfs - a fragment
say "Elder Maeve" "The Warden stole the Ember Shard."
choice "Will you retrieve it?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
give potion 1
notify "Quest started: retrieve the Ember Shard."
return

::decline
say "Elder Maeve" "Come back when your heart is ready."
```

The script language covers dialogue, choices, jumps and calls, conditionals,
flag/stat arithmetic, item rewards, healing, map warps, music changes, battles,
endings and toast notifications. Flags (`flag.*`) persist in save files, so
quest state survives quit and reload. Engine values such as the result of the
last battle (`battle.result`) or the host platform (`os`) are available as
read-only variables.

Maps, actors and items are pure data, and scripts are an interpreted,
sandbox-free-in-principle language — **except** for an intentionally dangerous
feature: a scenario may declare permissions to run shell commands (`exec`) and
read or write files. The engine asks the player for explicit consent before any
such scenario runs and can be told to deny them (`--deny-dangerous`) or trust
them (`--trust`). Read [security.md](security.md) before you use or distribute
such a scenario; the risk is real and documented there in detail.

### What a scenario can express

| Feature | How |
| --- | --- |
| Multi-map world | `maps/*.json` + `exits` and script `warp` |
| NPCs and dialogue | `npcs` in the map, `say` / `choice` in scripts |
| Quest state | `flag.*` variables, saved and loaded with the game |
| Gates and locks | conditional triggers / exits that test flags |
| Shops | ordinary scripts that do `set gold = gold - N` and `give item` |
| Random-ish battles | `enemies` in the manifest, `battle` command, `battle.result` |
| Rewards and pickups | `give`, `take`, one-time triggers (`"once": true`) |
| Cutscenes | `say`, `wait`, `music`, `warp` |
| Endings | `end_game "message"` |
| Music | named WAV tracks, `music <name>` / `music stop` |
| Safe experiment | `--check`, `--replay`, `--frames` headless tooling |

## Where to go next

| Page | What it covers |
| --- | --- |
| [quickstart.md](quickstart.md) | Build the engine, run the demos, and make a first playable scenario in about ten minutes. |
| [scenario-format.md](scenario-format.md) | The authoritative package format: ZIP limits, every `game.json` and map field, defaults, constraints, WAV rules, saves. |
| [script-reference.md](script-reference.md) | Complete GFS language reference: every command, expressions, variables, blocks, interpolation, errors. |
| [security.md](security.md) | Dangerous permissions, the consent screen, `exec`/file semantics, threat model, author and player guidance. |
| [cookbook.md](cookbook.md) | Copy-paste recipes for quests, gates, shops, battles, cutscenes, one-time events, branching dialogue, `exec`, saves. |
| [controls.md](controls.md) | Every key on every screen, themes, persistence, terminal requirements. |
| [troubleshooting.md](troubleshooting.md) | Validation errors and their fixes, runtime problems, and how to debug with `--replay` / `--frames`. |
| [demo-walkthrough.md](demo-walkthrough.md) | Full walkthroughs of Emberfall and First Steps, music list, repacking, captured screens. |

Recommended first pass: [quickstart.md](quickstart.md) → [scenario-format.md](scenario-format.md)
→ [script-reference.md](script-reference.md) → [cookbook.md](cookbook.md). Keep
[security.md](security.md) open if your scenario uses `exec`, `read_file` or
`write_file`.

## Project documentation outside `docs/`

* [`games/README.md`](../games/README.md) — the two demo packages, their quests and how to repack them.
* [`README.md`](../README.md) — repository overview, requirements, build commands and project layout.

## Build and run in one screen

```sh
# Windows (PowerShell), with g++ 16.2+ on PATH
.\build.ps1
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe games\emberfall.zip

# POSIX
./build.sh
./build/glyphforge --check games/emberfall.zip
./build/glyphforge games/emberfall.zip
```

No package argument opens the interactive scenario picker, which scans the
current directory and `./games/` for `*.zip` files. Headless commands
(`--check`, `--replay`) need no terminal.

## Conventions used in these docs

* Paths are relative to the repository root unless stated otherwise.
* `./build/glyphforge.exe` is the Windows binary; `./build/glyphforge` is the
  POSIX binary. Commands are shown for whichever platform matters.
* `<angle brackets>` are placeholders, not literal text.
* JSON examples use `//`-free, strict JSON: no comments and no trailing commas.
  Any text after a `#` in a `.gfs` example is a real GFS comment.
* Every complete JSON/script example in these pages is validated against the
  engine. The `docs/quickstart.md` package and the cookbook pattern package were
  packed with `tools/pack_game.py`, accepted by `--check`, and played with
  `--replay` (see the verification notes at the end of each page where relevant).
