# GlyphForge demo scenarios

This folder contains two complete, playable scenario source trees and the
packed `.zip` packages the engine loads:

| Package | Source | Theme | Contents |
| --- | --- | --- | --- |
| `emberfall.zip` | `emberfall/` | dark | 3 maps, 5 NPCs, a full quest, 2 battles, item pickup, shop, `exec` demo, 5 music tracks |
| `tutorial.zip` | `tutorial/` | light | 1 map, 1 NPC, 1 choice, 1 battle, 1 item pickup, ending |

Both packages are self-contained: `game.json`, `maps/*.json`,
`scripts/*.gfs` and `music/*.wav`. The scenario sources are what you edit; the
zips are build products committed for convenience.

## Emberfall — "A small tale of ashes"

A short 5–10 minute monochrome RPG demo with a beginning, a quest, a boss and
an ending. `theme` is `dark` (white ink on black).

### Quest walkthrough

1. **Village (start at 12,9).** The first arrival runs
   `scripts/village_enter.gfs` through the map's `on_enter` hook
   (`flag.intro_seen` guards it).
2. **Talk to Elder Maeve (10,5).** She explains that the Warden stole the Ember
   Shard. A choice offers *accept* / *decline*; accepting sets
   `flag.quest_started`, opens the pass gate (`flag.gate_open`), gives a potion
   and a little gold.
3. **Optional village errands.** Merchant Dell (15,5) is a script-authored shop
   (`if gold >= 20` → `set gold = gold - 20`, `give potion 1`). Villager Rowan
   (14,9) comments on the ash. The Gate Guard (11,2) explains the gate. The
   Oracle (8,8) demonstrates the dangerous-but-sandboxed `exec` permission.
4. **North gate (12,0).** A trigger checks
   `flag.quest_started and flag.gate_open` and warps to the Ashen Woods at
   (8,12); before the quest it only hints that Elder Maeve can open it.
5. **Ashen Woods.** Walking north crosses a one-time boar battle trigger at
   (8,9). Losing warps the player back to the village, heals them and lets them
   try again. A one-time pickup at (4,6) gives a potion.
6. **Sunken Ruins.** The north forest exit (8,0) leads to the ruins entrance
   (10,13). The processional way leads up to the Warden at (10,4); defeating it
   gives `ember_shard`, sets `flag.warden_defeated` and `flag.ember_shard_taken`.
   A defeat warps home and heals; the boss trigger is repeatable.
7. **Return to Elder Maeve.** She takes the shard, pays 50 gold and 2 potions,
   sets `flag.quest_done`, switches to the title music and calls `end_game`
   with a closing message.

Coordinates (all on-foot):

| Map | Size | Notes |
| --- | --- | --- |
| `village` | 25×13 | start (12,9); elder (10,5); merchant (15,5); guard (11,2); oracle (8,8); rowan (14,9); gate trigger (12,0) → forest |
| `forest` | 25×15 | warp-in (8,12); boar trigger (8,9) once; cache trigger (4,6) once; exit (8,14) → village (12,1); exit (8,0) → ruins (10,13) |
| `ruins` | 21×15 | warp-in (10,13); Warden trigger (10,4); exit (10,14) → forest (8,1) |

### Dangerous permissions

`game.json` declares `"permissions": { "exec": true }` because the Oracle runs
`exec "echo Hello from Emberfall!"` (portable: `echo` exists in `cmd.exe` and
`/bin/sh`). The engine asks for consent at load. If the player denies it,
`exec.exit` becomes `-1` and the Oracle's script takes its harmless fallback
branch — nothing else in the scenario depends on the shell.

### Music

| Name | File | Mood |
| --- | --- | --- |
| `title` | `music/title.wav` | sombre D natural minor |
| `village` | `music/village.wav` | warm C major waltz |
| `forest` | `music/forest.wav` | mysterious A dorian |
| `ruins` | `music/ruins.wav` | ominous D harmonic minor |
| `battle` | `music/battle.wav` | driving E minor |

## Tutorial — "First Steps"

`theme` is `light` (black ink on white). The single grass map teaches one of
each core authoring feature, and its scripts are written as commented examples:

* `scripts/garden_enter.gfs` — an `on_enter` intro guarded by `flag.intro_seen`;
* `scripts/guide.gfs` — one NPC, a dialogue choice, and `end_game` after the
  slime is beaten;
* `scripts/grass_battle.gfs` — a repeatable battle trigger (so a defeat is
  recoverable) with `battle.result` handling;
* `scripts/flowerbed.gfs` — a one-time item pickup (`give potion 1`).

Start at (4,6); the Guide stands at (6,4), the tall-grass battle trigger at
(4,2) and the one-time flowerbed pickup at (10,5).

## Rebuilding

From the repository root (Python 3, standard library only):

```sh
# 1. regenerate the WAV music into both scenario source trees
python tools/gen_music.py

# 2. validate and pack both scenarios -> games/emberfall.zip, games/tutorial.zip
python tools/pack_game.py games/emberfall games/tutorial
```

`tools/gen_music.py` writes deterministic, seamless 6-second 16-bit mono
22050 Hz loops (~1.6 MB total before compression, ~1.3 MB after packing).
`tools/pack_game.py` is deterministic too: entries are sorted, timestamps are
fixed, and DEFLATE is used, so packing the same sources twice produces
byte-identical archives. It validates strict JSON, map rectangles and legends,
entity placement/references, WAV headers, the script command whitelist, blocks,
labels and dangerous-permission declarations, then prints a per-file
size/compression summary. Any error exits non-zero and writes no archive.

`--check` in the engine validates the same packages again at runtime.
