# Demo walkthrough: Emberfall and First Steps

Two complete scenarios ship with the repository:

| Package | Source tree | Theme | Size | Contents |
| --- | --- | --- | --- | --- |
| `games/emberfall.zip` | `games/emberfall/` | dark | 3 maps, 5 NPCs | full quest, 2 battles, item pickup, script shop, `exec` demo, 5 music tracks |
| `games/tutorial.zip` | `games/tutorial/` | light | 1 map, 1 NPC | one of each core feature: intro, dialogue choice, battle, item pickup, ending |

Both are self-contained `.zip` packages built from the source trees. The source
is what you edit; the `.zip` files are build products committed for convenience.
`games/README.md` is the short in-repo description; this page is the detailed
walkthrough. Screens on this page were captured with `--frames`; blank rows may
be trimmed and long log/speaker areas shortened to keep the page readable.

Validate both first:

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
```

Both print `OK` with exit code 0. Run one with:

```powershell
.\build\glyphforge.exe games\emberfall.zip
```

or headless, as the end-to-end replays do:

```powershell
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3
```

The verified outcome of the Emberfall replay is a title-screen snapshot with all
quest flags set, the Warden and boar defeated, and the ending reached:

```json
{"state":"title","map":"village","x":11,"y":5,"facing":"left","script_active":false,
 "last_battle_result":"win",
 "flags":{"boar_defeated":true,"ember_shard_taken":true,"gate_open":true,
          "intro_seen":true,"quest_done":true,"quest_started":true,
          "warden_defeated":true},
 "player":{"name":"Wanderer","level":2,"hp":68,"max_hp":68,"mp":24,"max_mp":24,
           "atk":10,"def":5,"gold":116,"xp":13},
 "inventory":{"potion":6},"music":"title"}
```

(The JSON above is reflowed and trimmed to selected fields for readability; the
engine prints the full snapshot on one line.)

---

## Emberfall — "A small tale of ashes"

A short 5–10 minute monochrome RPG with a beginning, a quest, a boss and an
ending. It is the reference for what a complete scenario looks like: NPC
dialogue, branching choices, flags, a gated route, two fights, a shop, an item
pickup, music changes and one scripted ending.

### The story in one paragraph

The hearths of Emberfall are dying. The Warden stole the Ember Shard and keeps it
in the Sunken Ruins north through the Ashen Woods. Elder Maeve asks the wanderer
to retrieve it. Along the way there is a merchant, a gate guard, a pessimistic
villager, a boar, an optional "Oracle" that demonstrates the dangerous `exec`
permission, and the Warden itself. Returning the shard ends the story.

### Starting screen

```text
   GLYPHFORGE                                                               dark  |  emberfall.zip


             ┌────────────────────────────────────────────────────────────────────────┐
             │                                                                        │
             │   G L Y P H F O R G E                                                  │
             │   a small terminal role-playing engine                                 │
             │                                                                        │
             │   Emberfall                                                            │
             │   A small tale of ashes                                                │
             │                                                                        │
             │                                                                        │
             │    ▸ New Game                                                          │
             │      Continue  (no saves)                                              │
             │      Load Game                                                         │
             │      Scenario Info                                                     │
             │      Change Scenario                                                   │
             │      Quit                                                              │
             │                                                                        │
             │                                                                        │
             │                                                                        │
             │                                                                        │
             │                                                                        │
             │                                                                        │
             │ Up/Down select   Enter confirm   T theme   emberfall.zip               │
             └────────────────────────────────────────────────────────────────────────┘
```

(The engine draws boxes with Unicode box-drawing characters; the frame above
was captured verbatim from `--frames`, with the surrounding blank rows trimmed.)

### Full quest walkthrough

Coordinates are `(x, y)`, 0-based, matching the map files. Movement is one tile
per press; Confirm is Enter or Space.

1. **Village — start (12,9), facing up.** New Game runs the map's `on_enter`
   script `scripts/village_enter.gfs`, which is guarded by `flag.intro_seen`:
   three narration lines and a toast that tells you to find Elder Maeve. After
   the narration you stand in Ember Village:

   ```text
      Emberfall  ·  Ember Village                              Wanderer  Lv1  HP 60/60  MP 20/20  30G


      Find Elder Maeve in the plaza and press Confirm.


                                         ████████████=████████████
                                         █···········=···········█
                                         █··▓·······G=········▓··█
                                         █···········=···········█
                                         █······=========········█
                                         █····=====E====M====····█
                                         █···········=···········█
                                         █···········=···········█
                                         █···===·O···=·····===···█
                                         █···········@·R·········█
                                         █··▓········=········▓··█
                                         █···········=···········█
                                         █████████████████████████


     Facing up  ·  (12, 9)
     WASD/Arrows move   Enter interact   Esc menu   T theme                                    0m 04s
   ```

2. **Talk to Elder Maeve (10,5).** Walk north to `(12,5)` and west to `(11,5)`,
   facing left. Confirm starts `scripts/elder.gfs`: three dialogue lines and a
   choice.

3. **Accept or decline.** The choice offers *“I will find the Ember Shard.”* and
   *“I am not ready yet.”* Accepting sets `flag.quest_started` and
   `flag.gate_open`, gives one potion and 10 gold, and opens the north gate.
   Declining only shows a line; you can talk again. The choice looks like this:

   ```text
    ┌────────────────────────────────────────────────────────────────────────────────────────────────┐
    │  Will you retrieve the Ember Shard from the ruins?                                             │
    │                                                                                                │
    │  ▸ I will find the Ember Shard.                                                                │
    │    I am not ready yet.                                                                         │
    │                                                                                                │
    └────────────────────────────────────────────────────────────────────────────────────────────────┘
   ```

   Choose with Up/Down and confirm with Enter. Declining is safe: talking to her
   again re-offers the quest.

4. **Optional village errands.**
   * **Merchant Dell (15,5)** — a script-authored shop. With at least 20 gold you
     can choose to buy a Potion for 20 gold (`scripts/merchant.gfs`).
   * **Villager Rowan (14,9)** — reacts to quest state (`scripts/branch.gfs`
     pattern; increases flavour after the quest).
   * **Gate Guard (11,2)** — explains the barred gate and updates after the
     quest starts.
   * **The Oracle (8,8)** — the dangerous-permission demo, see below.
5. **North gate (12,0).** Walk to `(12,1)` and step up onto `(12,0)`, which is
   an `"enter"` trigger running `scripts/gate_pass.gfs`. If
   `flag.quest_started and flag.gate_open` are set it plays a toast, switches to
   the forest track and warps you to the Ashen Woods at `(8,12)`; otherwise it
   only says the gate is barred.
6. **Ashen Woods.** Walk north to `(8,9)` to hit the one-time boar trigger
   (`scripts/forest_battle.gfs`). The script plays the battle track, describes
   the ambush, then runs `battle boar`:
   * **win** — `flag.boar_defeated = true`, a potion is given, the forest track
     returns;
   * **flee** — you escape, no flag, one toast;
   * **defeat** — you wake back in the village at `(12,9)`, fully healed, with a
     line from the Elder. The forest fight is a `"once": true` trigger, so a
     player who loses can walk back and try again.
   The optional cache at `(4,6)` is another one-time trigger and gives a potion.
   Continue north along the trail to the exit at `(8,0)`, which leads to the
   Sunken Ruins arrival tile `(10,13)`.
7. **Sunken Ruins.** Walk north along the processional way to `(10,4)` to trigger
   the Warden (`scripts/ruins_boss.gfs`, repeatable trigger, flag-guarded after a
   win). Victory gives `ember_shard`, sets `flag.warden_defeated` and
   `flag.ember_shard_taken`; a defeat warps you home and heals you, so the boss
   is retryable; a flee leaves it alive.
8. **Return to Elder Maeve (10,5).** Take the south exit at `(10,14)` to the
   forest at `(8,1)`, then the forest south exit at `(8,14)` to the village at
   `(12,1)`, then walk to `(11,5)` beside her and Confirm. Because
   `flag.warden_defeated` is set, she takes the shard, gives 50 gold and two
   potions, sets `flag.quest_done`, switches to the title music and calls
   `end_game` with the closing message. Enter on the ending screen returns to
   the title.

### The dangerous Oracle demo

The Oracle at `(8,8)` is the scenario's intentional `exec` demonstration.
`game.json` declares `"permissions": { "exec": true }`, so loading Emberfall
interactively first shows the consent screen (unless you passed `--trust` or
`--deny-dangerous`). Its script says two lines, then runs:

```gfs
if os == "windows"
    exec "echo Hello from Emberfall!"
else
    exec "echo Hello from Emberfall!"
end

if exec.exit == 0
    say "Oracle" "The machine answered: Hello from Emberfall!"
else
    notify "The Oracle's machine stays silent."
    say "Oracle" "No matter. The words are not for everyone. Walk on."
end
```

A portable command is deliberately used: `echo` exists in both `cmd.exe` and
`/bin/sh`. Nothing else in the scenario depends on the result.

**With permission granted** (`--trust`, or Allow on the consent screen), the
command output panel shows:

```text
 ┌  COMMAND OUTPUT  ────────────────────────────────────────────────────────────────────────────┐
 │  $ echo Hello from Emberfall!                                                                │
 │  exit code 0                                                                                 │
 │                                                                                              │
 │  Hello from Emberfall!                                                                       │
 │                                                                                              │
 │                                                                                              │
 │  Up/Down scroll   Enter close   [1/1]                                                         │
 └──────────────────────────────────────────────────────────────────────────────────────────────┘
```

**With permission denied** (press Esc on the consent screen, or launch with
`--deny-dangerous`, or replay without `--trust`), nothing is executed:

```text
 ┌  COMMAND OUTPUT  ────────────────────────────────────────────────────────────────────────────┐
 │  $ echo Hello from Emberfall!                                                                │
 │  blocked by scenario permissions                                                             │
 │                                                                                              │
 │  Blocked: this scenario was not granted the 'exec' permission.                               │
 │  Restart the scenario and allow dangerous permissions, or launch the engine with --trust.    │
 │                                                                                              │
 │  Up/Down scroll   Enter close   [1/1]                                                         │
 └──────────────────────────────────────────────────────────────────────────────────────────────┘
```

`exec.exit` is `-1`, the Oracle takes the harmless fallback line, and play
continues. To reach the Oracle manually from the start: walk left three times
from `(12,9)` to `(9,9)`, up to `(9,8)`, press Left (blocked by the solid NPC,
but you turn left), then Confirm, and Confirm twice through the dialogue.

### Music

| Name | File | Mood (as authored) |
| --- | --- | --- |
| `title` | `music/title.wav` | sombre D natural minor |
| `village` | `music/village.wav` | warm C major waltz |
| `forest` | `music/forest.wav` | mysterious A dorian |
| `ruins` | `music/ruins.wav` | ominous D harmonic minor |
| `battle` | `music/battle.wav` | driving E minor |

The map JSONs select `village`, `forest` and `ruins`; scripts switch to
`battle`, back to area tracks, and finally to `title` for the ending.

### Quest flags set by Emberfall

| Flag | Set when |
| --- | --- |
| `flag.intro_seen` | first village `on_enter` |
| `flag.quest_started` | accepting the Elder's quest |
| `flag.gate_open` | same choice |
| `flag.boar_defeated` | winning the forest boar fight |
| `flag.forest_cache_found` | taking the forest cache |
| `flag.warden_defeated` | winning the ruins boss fight |
| `flag.ember_shard_taken` | same |
| `flag.quest_done` | returning the shard to the Elder |

---

## First Steps (tutorial) — "A tiny garden"

A one-map teaching scenario, `theme: light` (black ink on white), with
deliberately commented scripts that explain each command. It is the best file to
read first: `games/tutorial/scripts/*.gfs`.

Map: `garden`, 15×9. Start `(4,6)` facing up. Guide at `(6,4)`, tall-grass
battle trigger at `(4,2)` (`"once": false`), one-time flowerbed pickup at
`(10,5)`, `on_enter` = `scripts/garden_enter.gfs`.

### Walkthrough

1. **New Game.** `garden_enter.gfs` runs once (guarded by `flag.intro_seen`):
   sets the flag, starts the garden music, and prints three narration lines
   explaining that maps, scripts, music and the manifest are all data.
2. **Talk to the Guide (6,4).** From `(4,6)` walk up twice and right once to
   `(5,4)`, then Confirm. The Guide welcomes you and offers a choice: fight the
   slime or get a hint. Both branches are only dialogue + teaching text.
3. **Fight the slime.** Walk north twice and left once into the tall grass at
   `(4,2)`. The trigger is repeatable (`"once": false`) so a defeat is
   recoverable; the script is `grass_battle.gfs`:

   ```gfs
   if flag.slime_beaten
       say "Only a harmless puddle remains in the tall grass."
       return
   end

   say "A Garden Slime bounces out of the tall grass!"
   battle slime

   if battle.result == "defeat"
       heal 999
       notify "The slime oozes away. Try again when you are ready."
   elif battle.result == "flee"
       notify "You step back out of the grass."
   else
       give potion 1
       set flag.slime_beaten = true
       notify "Victory! You found a potion."
       say "Return to the Guide to finish the lesson."
   end
   ```

   The battle screen:

   ```text
      BATTLE                                                                             Garden Slime
                                         ┌─────────────────────┐
                                         │                     │
                                         │        s s s        │
                                         │        s s s        │
                                         │        s s s        │
                                         │                     │
                                         └─────────────────────┘
                                       [████████████████████] 12/12

     ┌  LOG  ───────────────────────────────────────────────────────────────────────────────────────┐
     │ Garden Slime blocks your path!                                                               │
     │                                                                                              │
     └──────────────────────────────────────────────────────────────────────────────────────────────┘

      ▸ Attack                                                           Apprentice   Lv 1
        Defend                                                           HP [██████████]
        Item                                                             MP [██████████]
        Flee
      Up/Down choose   Enter confirm   Esc back
   ```

4. **Pick up the flowerbed potion** at `(10,5)` (one-time trigger). This is the
   optional item-pickup lesson.
5. **Return to the Guide.** With `flag.slime_beaten` set, her script prints the
   closing lines and calls `end_game` with the tutorial-complete message. Enter
   returns to the title.

Verified replay result: `state=title`, `flag.slime_beaten=true`,
`flag.intro_seen=true`, `last_battle_result=win`, inventory `{potion: 2}`.

---

## What each demo demonstrates

| Authoring feature | Emberfall | First Steps |
| --- | --- | --- |
| Project manifest / title / info | `game.json` | `game.json` |
| Multi-map travel with exits | `forest`, `ruins` exits | — |
| `on_enter` + first-visit guard | `village_enter.gfs` | `garden_enter.gfs` |
| NPC dialogue & speaker | 5 NPCs | Guide |
| Choice with 2 options | Elder, Merchant | Guide |
| Branching dialogue | Rowan, Guard | — |
| Flag state / quest stages | quest flags | `flag.slime_beaten` |
| Flag-gated trigger (gate) | `gate_pass.gfs` | — |
| Script-authored shop | `merchant.gfs` | — |
| One-time trigger + reward | forest cache | flowerbed |
| Repeatable trigger | Warden (flag-guarded) | tall grass |
| Battle + defeat handling | boar, Warden | slime |
| `battle.result` branches | both fights | slime fight |
| Item rewards / `take` | Elder turn-in | potion pickup |
| Music switching | 5 tracks | 1 track |
| Ending | `end_game` | `end_game` |
| Dangerous `exec` + fallback | Oracle | — |

---

## Repacking the demos

From the repository root (Python 3, standard library only):

```sh
# 1. regenerate the WAV music into both source trees (optional; WAVs are committed)
python tools/gen_music.py

# 2. validate both trees and rebuild the .zip packages
python tools/pack_game.py games/emberfall games/tutorial
```

The packer prints a per-file compression summary and writes
`games/emberfall.zip` and `games/tutorial.zip` next to their sources. Packing is
deterministic (sorted entries, fixed timestamps, DEFLATE), so rebuilding without
source changes produces identical archives. As the packer validates strict
JSON, map shape/legend, references, WAV headers and script syntax, a successful
pack is a strong signal; still run `--check` on the result because the engine
has its own validation pass.

Replay the rebuilt packages to confirm the quests still complete:

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3
```

### Source tree layout

```text
games/
  emberfall/
    game.json                  manifest: 3 maps, 2 items, 2 enemies, 5 tracks, exec permission
    maps/village.json          start, 5 NPCs, gate trigger, on_enter
    maps/forest.json           2 exits, boar trigger, cache trigger
    maps/ruins.json            1 exit, Warden trigger
    scripts/village_enter.gfs  first-visit intro
    scripts/elder.gfs          quest accept/decline, turn-in and ending
    scripts/merchant.gfs       shop
    scripts/guard.gfs          branching guard dialogue
    scripts/rowan.gfs          branching villager dialogue
    scripts/gate_pass.gfs      flag-gated warp
    scripts/forest_battle.gfs  boar battle + outcomes
    scripts/forest_cache.gfs   one-time pickup
    scripts/ruins_boss.gfs     Warden battle + outcomes
    scripts/oracle.gfs         safe exec demo + fallback
    music/*.wav                5 loops
  tutorial/
    game.json                  manifest: 1 map, 1 item, 1 enemy, 1 track
    maps/garden.json           start, Guide, 2 triggers, on_enter
    scripts/garden_enter.gfs   commented intro
    scripts/guide.gfs          commented dialogue + choice + ending
    scripts/grass_battle.gfs   commented repeatable battle
    scripts/flowerbed.gfs      commented one-time pickup
    music/garden.wav           1 loop
```

Both `game.json` files and every demo script are commented; they are intended to
be read alongside [script-reference.md](script-reference.md) and
[cookbook.md](cookbook.md).
