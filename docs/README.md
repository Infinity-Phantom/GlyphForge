# GlyphForge documentation

GlyphForge is a **pure-terminal, color-capable, data-driven 2D RPG engine**. You
do not write C++ to make a game: you build a scenario as a `.zip` package of JSON
maps, GFS event scripts, a small manifest and optional WAV music, and the engine
turns it into a playable exploration RPG with dialogue, choices, shops, party
members, tactical many-vs-many battles, classes, equipment, achievements and
endings.

This page is the index for the 1.1.0 documentation. Every page has a Chinese
translation with a `.zh-CN.md` suffix, maintained by a separate translation
pass; the English pages are authoritative for 1.1.0.

## What is new in 1.1

* **Own software identity** — application icon and VERSIONINFO resources, a
  per-user Windows installer with shortcuts/uninstaller, and a multi-file
  distribution layout.
* **No Python** — `glyphforge --pack` builds and validates scenario `.zip`
  files; Studio packs and playtests too.
* **Studio** — in-app scenario authoring: projects, manifest, map painting,
  NPC/trigger/exit placement, script editor, data editors, validate/pack/playtest.
* **Trilingual UI** — `lang/en.json`, `lang/zh.json`, `lang/ja.json`; switch with
  `--lang`, the picker `L` key or the pause menu. Chinese documentation mirrors.
* **Color and customized UI** — truecolor cells and per-scenario `ui` palettes,
  tile/NPC/item/skill colors, borders, map frame, dialogue position, HUD toggles,
  title art, cursor glyph.
* **Mouse** — hover a map tile to highlight it, click to auto-walk; battle
  targeting accepts clicks.
* **Tactical combat** — grid battles with terrain, initiative/rounds, movement,
  ranges, skills and AoE shapes, items, defend, flee/disengage and JSON enemy AI.
* **Classes, skill trees, achievements** — class bonuses and growth, skill
  points and prerequisites, per-scenario achievement trees, persistent profile.
* **Equipment and inventory** — weapon/armor/accessory slots, consumables, `E`.
* **Party members** — `join`/`leave`, many-vs-many battles.
* **`random(min, max)`**, playtime/profile statistics and new battle result
  variables.

## The scenario concept in one page

A scenario package is a ZIP archive with four kinds of content:

```text
game.json                 required  manifest: title, start point, player, classes,
                                    skills, items, enemies, actors, encounters,
                                    achievements, music, ui, permissions
maps/<id>.json            required  grid maps: legend, tiles, exits, NPCs,
                                    triggers, on_enter hook
scripts/<name>.gfs        optional  event scripts written in GFS
music/<name>.wav          optional  looping PCM WAV background tracks
```

The player explores the map grid with the arrow keys or `WASD`. Walking onto an
*exit* moves to another map. Walking onto an `enter` trigger, pressing Confirm
while standing on an `interact` trigger, or pressing Confirm while facing an NPC
runs a **script**. A script is a plain-text list of one command per line:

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
gain_skill_points 1
give potion 1
notify "Quest started."
return

::decline
say "Elder Maeve" "Come back when your heart is ready."
```

The script language covers dialogue, choices, jumps and calls, conditionals,
flags and stat arithmetic, item rewards, healing, map warps, music, battles,
classes/skills/equipment/party, achievements, endings and toast notifications.
Flags (`flag.*`) persist in save files. Read-only values expose the player
(`hp`, `gold`, `skill_points`, `class`...), the world (`map`, `x`, `y`, `os`),
the last battle (`battle.result`, `battle.rounds`, `battle.damage_dealt`,
`battle.damage_taken`), dangerous-action results (`exec.exit`, `fs.ok`), the
party size and `random(min, max)`.

A scenario may declare permissions to run shell commands (`exec`) and read or
write files. The engine asks the player for explicit consent before such a
scenario runs and can be told to deny them (`--deny-dangerous`) or trust them
(`--trust`). Read [security.md](security.md) before using or distributing such
a scenario; the risk is real and documented there in detail.

### What a scenario can express

| Feature | How |
| --- | --- |
| Multi-map world | `maps/*.json` + `exits` and script `warp` |
| NPCs and dialogue | `npcs` in the map, `say` / `choice` in scripts |
| Quest state | `flag.*` variables, saved and loaded with the game |
| Gates and locks | conditional triggers that test flags before `warp` |
| Shops | a script that checks `gold`, subtracts and `give`s items |
| Tactical battles | `encounters` in the manifest, `battle <encounter>`, `battle.result` |
| Party battles | `actors` + `join`/`leave`, many-vs-many encounters |
| Classes and skills | `classes` / `skills` in the manifest, class select, `K` skill tree |
| Achievements | `achievements` tree, `achievement <id>` in scripts, `Y` screen |
| Equipment | weapon/armor/accessory items with stat bonuses, `E` screen, `equip` |
| Randomness | `random(min, max)` in any expression, deterministic with `--seed` |
| Rewards and pickups | `give`, `take`, one-time triggers (`"once": true`) |
| Cutscenes | `say`, `wait`, `music`, `warp` |
| Endings | `end_game "message"` |
| Music | named WAV tracks, `music <name>` / `music stop` |
| Color / custom UI | manifest `ui` palette, per-tile `fg`/`bg`, NPC/item colors |
| Mouse exploration | hover highlights, click auto-walks with BFS pathfinding |
| Safe experiment | `--check`, `--replay`, `--frames` headless tooling |

## Where to go next

Pick by what you want to do. Every page has a `.zh-CN.md` Chinese mirror.

| Page | English | 中文 | What it covers |
| --- | --- | --- | --- |
| Quickstart | [quickstart.md](quickstart.md) | [quickstart.zh-CN.md](quickstart.zh-CN.md) | Build the engine, run the demos and make a playable 1.1 scenario in ~15 minutes. |
| Package format | [scenario-format.md](scenario-format.md) | [scenario-format.zh-CN.md](scenario-format.zh-CN.md) | Authoritative `.zip` layout, every manifest/map field, defaults, limits, WAV rules, saves. |
| Script reference | [script-reference.md](script-reference.md) | [script-reference.zh-CN.md](script-reference.zh-CN.md) | Complete GFS language reference: commands, expressions, variables, blocks, interpolation, errors. |
| Combat | [combat.md](combat.md) | [combat.zh-CN.md](combat.zh-CN.md) | Tactical grid combat: initiative, movement, ranges, AoE, skills, items, fleeing, AI rules, controls. |
| Progression | [progression.md](progression.md) | [progression.zh-CN.md](progression.zh-CN.md) | Classes, derived stats, level growth, skill points/trees, achievement trees, profile stats, `random()`. |
| Inventory | [inventory.md](inventory.md) | [inventory.zh-CN.md](inventory.zh-CN.md) | Item kinds, equipment slots and bonuses, using/equipping, starting equipment, `equip`/`unequip`. |
| Customization | [customization.md](customization.md) | [customization.zh-CN.md](customization.zh-CN.md) | Palette roles, per-tile/NPC/item colors, borders, map frame, dialogue position, HUD toggles, title art, cursor. |
| Localization | [localization.md](localization.md) | [localization.zh-CN.md](localization.zh-CN.md) | `lang/*.json`, `--lang`, runtime switching, persistence, scenario language metadata, adding a language. |
| Packaging | [packaging.md](packaging.md) | [packaging.zh-CN.md](packaging.zh-CN.md) | `--pack`, Studio pack/playtest, installer (`--build-installer`, `build.ps1 -Package`), icon/resources, distribution. |
| Studio | [studio.md](studio.md) | [studio.zh-CN.md](studio.zh-CN.md) | In-app scenario editor: projects, manifest/data/map/script editing, validate/pack/playtest, key map and limits. |
| Cookbook | [cookbook.md](cookbook.md) | [cookbook.zh-CN.md](cookbook.zh-CN.md) | Verified copy-paste recipes: quests, gates, shops, tactical battles + AI, classes/skills, achievements, equipment, party, random, UI, Studio. |
| Controls | [controls.md](controls.md) | [controls.zh-CN.md](controls.zh-CN.md) | Every key on every screen, battle controls, mouse, Studio, language/theme persistence, terminal requirements. |
| Troubleshooting | [troubleshooting.md](troubleshooting.md) | [troubleshooting.zh-CN.md](troubleshooting.zh-CN.md) | Real 1.1 validation errors and fixes, battle/mouse/color/audio issues, Studio, packer/installer, saves, replay debugging. |
| Demo walkthrough | [demo-walkthrough.md](demo-walkthrough.md) | [demo-walkthrough.zh-CN.md](demo-walkthrough.zh-CN.md) | Full walkthroughs of Emberfall and First Steps, replay commands and final snapshots, music list, captured screens. |
| Security | [security.md](security.md) | [security.zh-CN.md](security.zh-CN.md) | Dangerous permissions, the consent screen, `exec`/file semantics, threat model, author/player guidance. |

Recommended first passes:

* **Players**: [quickstart.md](quickstart.md) → [controls.md](controls.md) →
  [demo-walkthrough.md](demo-walkthrough.md).
* **Scenario authors**: [quickstart.md](quickstart.md) →
  [scenario-format.md](scenario-format.md) →
  [script-reference.md](script-reference.md) → [cookbook.md](cookbook.md) →
  [combat.md](combat.md) / [progression.md](progression.md) /
  [inventory.md](inventory.md) / [customization.md](customization.md).
* **Packaging/distribution**: [packaging.md](packaging.md) and
  [security.md](security.md).
* Keep [security.md](security.md) open if your scenario uses `exec`,
  `read_file` or `write_file`.

## Project documentation outside `docs/`

* [`games/README.md`](../games/README.md) — the two demo packages, quests and
  how to repack them ([中文](../games/README.zh-CN.md)).
* [`README.md`](../README.md) — repository overview, requirements, build
  commands and project layout ([中文](../README.zh-CN.md)).
* [`CHANGELOG.md`](../CHANGELOG.md) — release notes
  ([中文](../CHANGELOG.zh-CN.md)).

## Build and run in one screen

```powershell
# Windows (PowerShell), with g++ 16.2+ and windres on PATH
.\build.ps1
.\build\glyphforge.exe --version
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe games\emberfall.zip
.\build\glyphforge.exe --studio

# POSIX
./build.sh
./build/glyphforge --version
./build/glyphforge --check games/emberfall.zip
./build/glyphforge games/emberfall.zip
```

`--check`, `--replay`, `--frames` and `--pack` are headless and need no
terminal. Without a package argument, the interactive scenario picker scans the
current directory and `./games/` for `*.zip` packages.

## Conventions used in these docs

* Paths are relative to the repository root unless stated otherwise.
* `./build/glyphforge.exe` is the Windows binary; `./build/glyphforge` is the
  POSIX binary. Commands are shown for whichever platform matters.
* `<angle brackets>` are placeholders, not literal text.
* JSON examples are strict JSON: no comments, no trailing commas. Unknown
  fields are validation errors. Text after a `#` in a `.gfs` example is a real
  GFS comment.
* The 1.1 examples in these docs were validated against the engine: complete
  packages were packed with `glyphforge --pack`, accepted by `glyphforge
  --check`, and the tutorial/quickstart/cookbook flows were driven with
  `--replay` (see the verification notes at the end of the relevant pages).
