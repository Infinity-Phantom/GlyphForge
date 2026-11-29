# Cookbook: verified scenario-authoring recipes

Practical, copy-paste recipes for the things scenario authors actually build.
Every script here is the exact text of the verified *cookbook pattern package*
that was packed with `tools/pack_game.py`, accepted by `glyphforge --check`, and
played with `--replay` (quest accepted, gate warped, boar battle won, flags
updated). The package was assembled from the snippets below; the base manifest
used for verification defines these ids:

* items: `potion` (heal 25, price 20), `ether` (mana 10, price 30),
  `herb` (key), `ember_shard` (key)
* enemies: `slime` (12/3/1, 5 xp), `boar` (20/6/2, 8 xp), `warden` (40/9/2, 25 xp)
* music: `title`, `village`, `forest`, `ruins`, `battle`
* maps: `village`, `forest`, `ruins` (20×10 each, solid border, walkable interior)

Adapt the ids, coordinates and paths to your own scenario. Every snippet states
which file it belongs in. The full package format is in
[scenario-format.md](scenario-format.md); the language reference is in
[script-reference.md](script-reference.md).

## Recipe index

1. [Accept / decline a quest with flags](#1-accept--decline-a-quest-with-flags)
2. [Flag-gated gate](#2-flag-gated-gate)
3. [Script-authored shop](#3-script-authored-shop)
4. [Battle with defeat and flee handling](#4-battle-with-defeat-and-flee-handling)
5. [Cutscene then warp](#5-cutscene-then-warp)
6. [Item rewards and quest turn-in](#6-item-rewards-and-quest-turn-in)
7. [Music changes](#7-music-changes)
8. [One-time trigger](#8-one-time-trigger)
9. [First-visit intro guard](#9-first-visit-intro-guard)
10. [Branching NPC dialogue](#10-branching-npc-dialogue)
11. [Portable `exec` with `os`](#11-portable-exec-with-os)
12. [File read/write with fallback](#12-file-readwrite-with-fallback)
13. [Multi-map travel](#13-multi-map-travel)
14. [Save-friendly design](#14-save-friendly-design)
15. [Testing a scenario headlessly](#15-testing-a-scenario-headlessly)

---

## 1. Accept / decline a quest with flags

**Put in:** `scripts/elder.gfs`, referenced from an NPC in `maps/village.json`.
**Shows:** `if`/`return` guards, `choice`, labels, flag state, `give`, stat math,
`notify`.

```gfs
# scripts/elder.gfs
# Recipe: accept / decline a quest with flags.
if flag.quest_done
    say "Elder" "The hearths burn again because of you."
    return
end

if flag.quest_started
    say "Elder" "The Ember Shard waits in the ruins to the north."
    return
end

say "Elder" "The Warden stole our Ember Shard."
choice "Will you bring it back?"
    option "I will go." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
set flag.gate_open = true
give potion 1
set gold = gold + 10
notify "Quest started."
say "Elder" "Take this potion. The gate is open now."
return

::decline
say "Elder" "Come back when you are ready."
return
```

Referenced from the map:

```json
"npcs": [
  { "id": "elder", "name": "Elder", "glyph": "E", "x": 3, "y": 3,
    "facing": "down", "script": "scripts/elder.gfs" }
]
```

**Why it works:** the two early `if ... return` guards make the NPC safe to talk
to in any quest state (before accept, during, after completion). The
`jump decline` after `endchoice` is unreachable dead code — choice selection
always jumps to a label — but it documents the fallback.

---

## 2. Flag-gated gate

**Put in:** a trigger in `maps/village.json` plus `scripts/gate.gfs`.
**Shows:** combining a flag condition with `warp`, and the "locked" branch.

```gfs
# scripts/gate.gfs
# Recipe: a flag-gated gate. Map trigger: mode "enter", once false.
if flag.quest_started and flag.gate_open
    notify "The gate swings open."
    music forest
    warp forest 10 6 down
else
    say "The gate is barred with elder-iron."
    say "A word with the Elder might change that."
end
```

```json
"triggers": [
  { "id": "north_gate", "x": 10, "y": 1, "mode": "enter", "once": false,
    "script": "scripts/gate.gfs" }
]
```

**Why a trigger and not an exit?** An exit teleports unconditionally. A trigger
can test flags and either `warp` or show a hint. The trigger is `"once": false`
so the player can retry after closing the quest; the gate reads current flags,
so no `once` bookkeeping is needed.

`warp` validates its target at compile time: the destination must exist, be in
bounds and be walkable. Give the player a visible gate tile and a matching
`warp` destination tile.

---

## 3. Script-authored shop

**Put in:** `scripts/shop.gfs`, referenced from the merchant NPC.
**Shows:** gold check, choice, `set gold = gold - N`, `give`, message.

```gfs
# scripts/shop.gfs
# Recipe: a script-authored shop. Prices live in the script, not the engine.
say "Merchant" "Draughts! Bitter, reliable draughts!"

if gold >= 20
    choice "Buy a Potion for 20 gold?"
        option "Yes, please." -> buy
        option "Maybe later." -> leave
    endchoice
    jump leave
else
    say "Merchant" "Come back with 20 gold."
end
return

::buy
set gold = gold - 20
give potion 1
notify "Bought: Potion x1"
say "Merchant" "Mind the cork."
return

::leave
say "Merchant" "The hearth keeps the cold out. Mostly."
return
```

**Notes:**

* The item `price` field in `game.json` is informational; the price here is a
  script constant. Keep them in sync by convention.
* `gold` cannot go below 0 (clamped), but the `if gold >= 20` check is what
  prevents free potions. Always check before subtracting.
* A multi-item shop is the same pattern repeated: one `choice` per screen,
  labels for each purchase. GFS has no arrays, so write the items out
  explicitly.

---

## 4. Battle with defeat and flee handling

**Put in:** `scripts/encounter.gfs`, referenced from a `"once": true` trigger.
**Shows:** `battle`, `battle.result`, `warp`, `heal`, `music`, defeat recovery.

```gfs
# scripts/encounter.gfs
# Recipe: battle with win / flee / defeat handling. Map trigger: once true.
music battle
say "A scarred Ashen Boar bursts out of the bracken!"
battle boar

if battle.result == "defeat"
    warp village 10 2 up
    heal 999
    music village
    notify "You wake in the village, healed."
elif battle.result == "flee"
    notify "You slip away through the ash."
    music forest
else
    set flag.boar_defeated = true
    give potion 1
    notify "The trail north is clear."
    music forest
end
```

```json
"triggers": [
  { "id": "ambush", "x": 10, "y": 5, "mode": "enter", "once": true,
    "script": "scripts/encounter.gfs" }
]
```

**Notes:**

* `battle.result` is `"win"`, `"flee"` or `"defeat"`. Before any battle it is
  `""`, so this script should only be reached through a battle.
* A defeat is never a game over; the engine leaves the player at 0 HP and
  resumes the script. Always handle it (`warp` + `heal` is the safe pattern).
* The engine automatically plays the `battle` track if one is defined and
  restores the previous track after the fight, so the explicit `music battle`
  at the top is optional. Setting the map/area music explicitly in each branch
  is clearer and safer for cutscene music.
* `heal 999` is a full heal because healing is clamped to `max_hp`.

Repeatable boss variant — don't use `"once"`, guard with a flag instead:

```gfs
# scripts/boss.gfs
# Recipe: a repeatable boss fight; flags stop the fight after a win.
if flag.warden_defeated
    say "Only ash and a cold wind remain."
    return
end

music battle
say "Warden" "Turn back."
battle warden

if battle.result == "defeat"
    warp village 10 2 up
    heal 999
    music village
    notify "You are knocked back to the village."
elif battle.result == "flee"
    music ruins
    say "You slip back into the corridor."
else
    give ember_shard 1
    set flag.warden_defeated = true
    notify "You claim the Ember Shard!"
    say "Carry the shard back to the Elder."
    music ruins
end
```

The map trigger for the boss is `"once": false` so a player who is defeated (or
flees) can walk back and try again; the `flag.warden_defeated` guard stops the
fight after a win. This is the pattern Emberfall uses for its boss.

---

## 5. Cutscene then warp

**Put in:** `scripts/cutscene.gfs`, referenced from a one-time trigger.
**Shows:** `notify`, `say`, `wait`, `music` and `warp` in sequence.

```gfs
# scripts/cutscene.gfs
# Recipe: cutscene -> warp -> new map music.
notify "The ground shakes."
say "Narrator" "A hidden stair opens beneath your feet."
wait 600
music ruins
warp ruins 10 8 up
say "Narrator" "You land in the Sunken Ruins."
```

**Notes:**

* `wait 600` pauses the script for 600 ms while the engine keeps rendering. In
  `--replay`/`--instant` it is skipped.
* `warp` does **not** run the destination's `on_enter` or enter triggers.
* The destination tile must be walkable and inside the map, or the script will
  not compile.
* After `warp`, the rest of the script keeps running in the new map, so you can
  continue the cutscene there.

---

## 6. Item rewards and quest turn-in

**Put in:** any script; the turn-in is usually the quest giver.
**Shows:** `give`, `take`, `heal`, `restore`, `notify`.

```gfs
# scripts/rewards.gfs
# Recipe: item rewards, taking quest items, healing and restoring.
give potion 2
give ether 1
take herb 1
heal 20
restore 5
notify "Rewards applied."
say "You feel restored."
```

A complete turn-in, as used by Emberfall's Elder:

```gfs
if flag.warden_defeated
    say "Elder" "You return! I can feel the shard's warmth from here."
    take ember_shard 1
    give potion 2
    set gold = gold + 50
    set flag.quest_done = true
    notify "Reward: 50 gold and 2 potions."
    music title
    end_game "The hearths of Emberfall burn bright again.\n\nThank you for playing."
end
```

**Notes:**

* `take` is clamped at zero: calling it when the player has none does not
  underflow or error.
* `give`/`take` counts are expressions: `give potion {1 + 1}` and
  `give potion level` are legal.
* Check that every item id used here is declared in `game.json`; an unknown id
  is a compile error, not a runtime surprise.

---

## 7. Music changes

**Put in:** any script (`scripts/music_switch.gfs`).
**Shows:** `music <name>`, `music stop`.

```gfs
# scripts/music_switch.gfs
# Recipe: music changes and stopping music.
music forest
say "The woods hum with an old song."
music battle
say "Drums answer from the dark."
music stop
say "Silence."
```

**Notes:**

* Every name must exist in `game.json`'s `music` table; `stop` is special.
* Music is applied by the UI loop between frames, so a `music` command takes
  effect just after the current command yields.
* Repeating the track that is already playing is skipped.
* Define `title` and `battle` tracks to get title-screen and battle music for
  free.
* Maps also select music (`"music": "village"` in the map), which is used on
  arrival; a script `music` overrides it.

---

## 8. One-time trigger

**Put in:** a trigger on a map plus its script.
**Shows:** `"once": true`, and a script body without any guard.

```gfs
# scripts/one_time.gfs
# Recipe: one-time trigger body. Map trigger: once true.
say "You push aside the ash-caked roots and find a pouch."
give potion 1
notify "Found: Potion x1"
set flag.cache_found = true
```

```json
"triggers": [
  { "id": "cache", "x": 15, "y": 7, "mode": "enter", "once": true,
    "script": "scripts/one_time.gfs" }
]
```

**Notes:**

* The engine marks the trigger fired **before** running the script and stores it
  in the save; it never fires again for that save, even if the script fails.
* `"mode": "enter"` fires on stepping onto the tile; `"mode": "interact"` fires
  on Confirm while standing on it.
* The trigger tile must be walkable and cannot share a tile with an exit, an
  NPC, or another trigger.
* If the pickup should be repeatable, drop `"once"` and guard with a flag (or
  use no flag for an infinite source — usually not what you want).
* The script still sets a flag in this recipe because it is useful for later
  dialogue ("you already found the cache"), but the trigger's `once` is what
  actually enforces one-time behaviour.

---

## 9. First-visit intro guard

**Put in:** `scripts/intro.gfs` plus the map's `"on_enter"`.
**Shows:** the standard `flag.intro_seen` pattern for one-time map intros.

```gfs
# scripts/intro.gfs
# First-visit intro guard: run once per save, driven by the map's on_enter hook.
if flag.intro_seen
    return
end

set flag.intro_seen = true
music village
say "Narrator" "Welcome to the recipe village."
say "Narrator" "Each script in this package is a cookbook recipe."
notify "Read docs/cookbook.md, then edit these files."
```

```json
"on_enter": "scripts/intro.gfs"
```

**Notes:**

* `on_enter` runs when the map becomes active through normal movement (new game
  on the start map, or walking onto an exit into this map). It does **not** run
  after a script `warp` and does not run when loading a save.
* The guard flag is what makes it a *first visit* intro, not the hook itself.
  Use a scenario-unique flag name: `flag.intro_seen` is shared across maps in
  the same scenario — use `flag.forest_intro_seen` if each map needs its own.
* Set the flag before the `say` lines so a script error cannot replay the intro
  on every entry (the pattern shown does this).

---

## 10. Branching NPC dialogue

**Put in:** `scripts/branch.gfs`, referenced from a villager NPC.
**Shows:** `if` / `elif` / `else` / `end` chains keyed on flags.

```gfs
# scripts/branch.gfs
# Recipe: branching NPC dialogue with if / elif / else.
if flag.quest_done
    say "Rowan" "The hearths are warm again!"
elif flag.warden_defeated
    say "Rowan" "You carry the shard! Show the Elder."
elif flag.quest_started
    say "Rowan" "The woods are dangerous. Take a potion."
else
    say "Rowan" "Ash falls like grey snow."
    say "Rowan" "Talk to the Elder in the plaza."
end
```

**Notes:**

* Order matters: test the most advanced state first (`quest_done` before
  `warden_defeated` before `quest_started`).
* Unset flags are `0` (falsy), so the `else` branch is the "never talked"
  state.
* Add `give potion 1` inside the quest-started branch if you want the villager
  to actually hand one over — the line above is only dialogue. (A one-time gift
  needs its own flag, e.g. `flag.rowan_gift`.)
* This pattern scales to any number of states; keep lines short because dialogue
  wraps.

---

## 11. Portable `exec` with `os`

**Put in:** `scripts/oracle.gfs`, referenced from an NPC.
**Manifest:** `"permissions": { "exec": true }`.
**Shows:** `os`, platform branching, `exec`, `exec.exit` fallback.

```gfs
# scripts/oracle.gfs
# Recipe: portable exec guarded by os, with a fallback when denied.
# game.json must declare: "permissions": { "exec": true }
say "Oracle" "You walk the realm of {os}, little wanderer."

if os == "windows"
    exec "echo Hello from %COMPUTERNAME%!"
else
    exec "echo Hello from $(hostname)!"
end

if exec.exit == 0
    say "Oracle" "The machine answered."
else
    notify "The Oracle's machine stays silent."
end
```

**Notes:**

* `os` is `"windows"`, `"linux"` or `"macos"`.
* `exec` runs through `cmd.exe /C` on Windows and `/bin/sh -c` on POSIX. The
  two commands above are each native to their platform; `echo` itself works on
  both, but `%VAR%` and `$(...)` are platform-specific.
* The engine shows the command output in a modal panel and resumes when it is
  closed; `exec.exit` is the exit code (`-1` when blocked or timed out).
* If the player denies permission, `exec` is not run, the panel says blocked,
  `exec.exit` is `-1`, and the fallback branch plays. **Always** provide that
  fallback.
* Never interpolate untrusted text into the command. See
  [security.md](security.md#3-exec-in-detail).

A portable minimal version that works everywhere and is used by Emberfall:

```gfs
exec "echo Hello from Emberfall!"
if exec.exit == 0
    say "Oracle" "The machine answered: Hello from Emberfall!"
else
    say "Oracle" "No matter. The words are not for everyone."
end
```

---

## 12. File read/write with fallback

**Put in:** `scripts/file_io.gfs`.
**Manifest:** `"permissions": { "files": "write" }` (write implies read).
**Shows:** `read_file`, `write_file`, `fs.ok`, `var.*`.

```gfs
# scripts/file_io.gfs
# Recipe: file access. game.json must declare "permissions": { "files": "write" }.
read_file "cookbook_note.txt" -> var.note
if fs.ok
    say "Scribe" "The note says: {var.note}"
else
    say "Scribe" "There is no note yet. Writing one."
    write_file "cookbook_note.txt" "Written by a GlyphForge scenario.\n"
    if fs.ok
        notify "Note written."
    else
        notify "The ink is dry (permission denied or path unwritable)."
    end
end
```

**Notes:**

* Paths are relative to the engine's working directory, used as given. There is
  no sandbox root.
* `read_file` reads at most 256 KiB; a missing/large file yields `""` and
  `fs.ok = false`.
* `write_file` does not create parent directories. Write to a file name in the
  current directory (as above) or document where you expect the directory to
  exist.
* When permission is denied or the operation fails, `fs.ok` is false and the
  scenario continues; branch on it so the player is never stuck.
* File access is dangerous. Request it only if the scenario genuinely needs it,
  and read [security.md](security.md) first.

---

## 13. Multi-map travel

**Put in:** `maps/forest.json` (exits), plus matching arrival coordinates.
**Shows:** `exits` with `to`/`tx`/`ty`/`facing`.

```json
"exits": [
  { "x": 10, "y": 0, "to": "ruins", "tx": 5, "ty": 8, "facing": "up" },
  { "x": 10, "y": 9, "to": "village", "tx": 10, "ty": 5, "facing": "down" }
]
```

```json
"exits": [
  { "x": 2, "y": 9, "to": "forest", "tx": 10, "ty": 1, "facing": "down" }
]
```

Checklist:

* The exit tile and both target tiles must be **walkable**.
* `ty` is a row; the walkable row in a 10-row map is usually `0..9` minus border.
* The target map's id must match its file name.
* On arrival, the target map's `on_enter` runs and an `"enter"` trigger on the
  arrival tile fires. Place exits and arrival triggers on different tiles to
  avoid surprising double events.
* The packer warns if an exit target lands on a tile occupied by an NPC.
* For conditional travel (quest gates), use a trigger + `warp` instead of an
  exit (recipe 2).

---

## 14. Save-friendly design

Save files persist flags, stats and inventory; they do **not** persist `var.*`
values, the current script frame, dialogue or battle state. Design around that:

1. **Put persistent progress in `flag.*`**, not `var.*`. A quest that stores
   "stage" in `var.stage` loses it on load.
2. **Store flags as simple values** (number/bool/string) and use one flag per
   fact. `flag.quest_stage = 2` is fine, but multiple boolean flags are easier
   to branch on and to debug in `--replay` output.
3. **Do not save mid-event.** Saving is only possible in exploration; the pause
   menu's Save refuses (`You cannot save right now.`) while a script, dialogue,
   choice, wait, battle or command output is active. A player cannot save in the
   middle of your cutscene, so you do not need to serialize mid-cutscene state.
4. **Make scripts idempotent after load.** A loaded save resumes in exploration
   at the saved tile; no `on_enter`/trigger re-fires. A script the player talks
   to again should re-check flags first (recipes 1, 8, 10).
5. **One-time triggers are stored separately** in the save
   (`fired_triggers`), so `"once": true` survives loads even without a flag.
   Still set a flag if the event must change later dialogue.
6. **`take` and stat arithmetic are clamped**, so a save-edited or repeat-loaded
   game cannot underflow gold/HP. Do not rely on that for logic; check before
   subtracting (shop pattern).
7. **Test save/load.** Play to a milestone, save, load from the title's
   Continue/Load, and verify flags/dialogue branches. `--saves DIR` gives you
   isolated save directories for tests.

---

## 15. Testing a scenario headlessly

**Put in:** a text file such as `tests/replay/my_scenario.txt`, or scratch
outside the repository.

1. Validate the package:

   ```powershell
   .\build\glyphforge.exe --check mygame.zip
   ```

2. Write an actions file. One action per line; blank lines and `#` comments are
   ignored. Actions: `up`, `down`, `left`, `right`, `confirm` (aliases `enter`,
   `space`), `cancel`/`esc`, `menu`/`pause`, `pageup`, `pagedown`, `theme`.
   Anything after a space on the line is ignored.

   ```text
   # my_scenario.replay
   confirm
   confirm
   up
   right
   confirm
   ```

3. Replay it and read the final JSON snapshot:

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --seed 7
   ```

   The snapshot includes `state`, position, `flags`, inventory, player stats,
   `last_battle_result` and `music` — perfect for asserting a quest flow. Use
   `--trust` only if the scenario needs dangerous permissions; without it they
   are denied. `--seed` makes battle randomness repeatable.

4. Add `--frames` to print the rendered screen after every action:

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --frames --seed 7
   ```

   This is the fastest way to see the actual layout, dialogue text and choices
   without a terminal. The engine renders on a fixed 100×30 canvas in replay
   mode.

See [troubleshooting.md](troubleshooting.md#debugging-with-replay-and-frames) for
interpreting the output and for the exit-code table.
