# Security, dangerous permissions and threat model (GlyphForge 1.1)

GlyphForge scenarios are normally pure data: JSON maps, JSON content tables and
an interpreted script language. They cannot read memory, link native code, or
touch the network on their own. GlyphForge 1.1 adds tactical battles, classes,
skills, achievements, colours, mouse input, an in-app editor and a packaging
installer — none of which adds a new dangerous capability to a scenario. The one
deliberate exception is unchanged from 1.0 and is the most important thing on
this page:

> **A scenario may request permission to run arbitrary shell commands and to
> read/write files with the player's user privileges. If the player allows it,
> the scenario can do anything that user account can do. If the player denies
> it, the engine blocks those operations and play continues — that refusal is
> the only protection the engine itself provides.**

This is an intentional feature, not a bug and not a hidden backdoor. It exists
so scenario authors can build things like the Oracle NPC in Emberfall (a small
`echo` demonstration) without the engine having to embed a general-purpose
programming language. It is documented, declared in the manifest, shown on a
consent screen, and can be overridden from the command line. But it is a real
capability grant, and this page is honest about it.

## 1. What is dangerous

Three GFS commands are gated:

| Command | Capability | Manifest requirement |
| --- | --- | --- |
| `exec "command"` | run a shell command | `"permissions": { "exec": true }` |
| `read_file "path" -> var.x` | read any file the user can read | `"permissions": { "files": "read" }` or `"write"` |
| `write_file "path" "text"` | create/overwrite any file the user can write | `"permissions": { "files": "write" }` |

There is no other gate, scope, allow-list or path restriction once permission is
granted. `files: "write"` implies read access. `exec` is a separate switch: a
scenario can request exec without file access, file access without exec, or
both.

Everything else — `warp`, `battle`, `give`, `set`, `say`, classes, skills,
achievements, palette colours, AI rules and so on — can only affect the running
game session, its save files and the per-scenario profile. Scenario colours and
title art cannot emit terminal control sequences (see §6.1). In 1.1 the battle
AI's `when` expressions and the `random(min, max)` function are evaluated by the
engine's own small parsers, not by a shell or a general evaluator.

## 2. The permission lifecycle

### 2.1 Declaration (author)

In `game.json`:

```json
"permissions": { "exec": true, "files": "read" }
```

Both fields are optional (`exec` defaults to `false`, `files` to `"none"`). A
package is **dangerous** if either is non-default. On load, every script is
compiled and the compiler cross-checks usage: a script that uses `exec` without
`permissions.exec` fails validation, and so on. This prevents an author from
accidentally shipping a scenario that silently cannot run its own script.

Declaring permissions that are never used is legal. It only makes the consent
screen more alarming.

### 2.2 Consent (player, interactive)

When a dangerous package is loaded interactively and neither CLI override is
given, the engine shows a consent screen before the title screen. It displays:

* the scenario title and `author` field (both self-reported by the scenario);
* the source `.zip` file name;
* the requested permissions, from the manifest;

* this warning, verbatim:

```text
Dangerous actions run with your user privileges. A malicious scenario could
read, modify or delete your files, run arbitrary programs, or contact the
network. Only allow scenarios you trust.
```

Two choices are offered:

```text
Allow dangerous actions for this session (unsafe)
Deny dangerous actions and play sandboxed (recommended)
```

* Up/Down selects; Enter/Space confirms; **Esc denies**.
* The **safe choice (Deny) is selected by default**. Enter without moving the
  selection sandboxes the scenario.
* The decision is **per session**. It is not remembered for the next run and
  there is no "always trust this author" option.

The same consent screen is used for a Studio playtest (`F5`) and for any other
interactive launch of a dangerous package.

### 2.3 CLI modes and overrides

| Flag | Effect |
| --- | --- |
| `--trust` | Grant every permission the manifest declares, without asking. |
| `--deny-dangerous` | Deny all dangerous actions without asking. |
| neither | If the package is dangerous: show the consent screen (interactive). |
| `--saves DIR` | Move saves/config/profiles out of the working directory (isolation option). |
| `--lang en\|zh\|ja` | UI language only; no effect on trust. |
| `--theme dark\|light` | Theme only. |

How each **mode** treats dangerous content:

| Mode | Runs scenario scripts? | Trust behaviour |
| --- | --- | --- |
| `--check <zip>` | No — loads the package and compiles scripts only | Nothing to trust; dangerous commands are never executed |
| `--pack <dir> [--out]` | No — builds the ZIP in memory, then loads+compiles it to validate | Nothing to trust; never executes content or `exec` |
| `--build-installer ...` | No — assembles a setup executable from a dist directory | Offline; never runs payloads or scenario content |
| `--studio` | No — editing/painting/scripting only | Playtest (`F5`) launches the normal session, which shows the consent screen or honours `--trust`/`--deny-dangerous` |
| `--replay FILE` | **Yes** — a full headless session replays actions | Dangerous actions are denied unless `--trust` is passed |
| interactive game | Yes | Consent screen, `--trust`, or `--deny-dangerous` |

In `--replay` mode there is no terminal and no consent screen. Trust is granted
only if `--trust` is passed; otherwise every dangerous action is denied. This is
intentional so QA replays never execute arbitrary commands by accident. It also
means a `--replay` run of a scenario that needs `exec` must pass `--trust`
explicitly. Verified against the danger demo package: without `--trust`,
`exec.exit` stays `-1`, the Command Output panel reports
`blocked by scenario permissions`, `read_file`/`write_file` set `fs.ok = false`
and write nothing; with `--trust`, `exec.exit` is the real exit code and the
file operations succeed.

`--trust` is a loaded gun on the command line: only use it on scenarios you have
inspected or written.

## 3. `exec` in detail

### 3.1 How the command is run

| Platform | Invocation |
| --- | --- |
| Windows | `cmd.exe /C <command>`, with `CREATE_NO_WINDOW`, stdout and stderr redirected to one pipe, stdin absent |
| POSIX | `/bin/sh -c <command>`, child process with stdout+stderr redirected to one pipe |

Exact semantics:

* The command string is passed **verbatim to the platform shell**. There is no
  quoting, escaping or argument splitting by the engine. Shell metacharacters
  (`&`, `|`, `>`, `;`, `$()`, `%VAR%`, ...) behave exactly as in a normal
  `cmd.exe` / `sh` command.
* The child inherits the engine's **working directory** — the directory you
  launched `glyphforge` from, not the scenario ZIP's location.
* The child inherits the **environment** (PATH, HOME/USERPROFILE, etc.). Nothing
  is scrubbed.
* The command runs with your OS user's privileges. It can start other
  processes, and on timeout the engine kills the whole process tree/group
  (`TerminateJobObject` on Windows, `SIGKILL` to the POSIX process group).
  Processes that deliberately detach (breakaway/setsid) can still outlive it.
* There is no per-command confirmation and no command allow-list.
* The engine waits for the process (it pumps the output pipe every 10 ms), so
  the game UI is frozen while a command runs.

### 3.2 Timeout, output and exit code

| Limit | Value |
| --- | --- |
| Timeout | **30 seconds**, after which the process tree is terminated (Windows job object, POSIX process group `SIGKILL`) |
| Captured output | **64 KiB** maximum, stdout and stderr merged; excess is discarded |
| Output encoding | strict UTF-8 when the bytes are valid; otherwise Windows falls back to the OEM code page and malformed bytes are replaced. Mixed-encoding output can therefore still be garbled |
| Exit code | stored in the read-only script variable `exec.exit` |
| Blocked exec | no process runs; `exec.exit = -1` |
| Timed-out exec | process tree killed; `exec.exit = -1`; the captured text gets a timeout note |

After the command finishes (or is blocked/killed), the engine opens a
scrollable **Command Output** panel:

```text
┌  COMMAND OUTPUT  ────────────────────────────────────────────┐
│  $ echo Hello from Emberfall!                                │
│  exit code 0                                                 │
│                                                              │
│  Hello from Emberfall!                                       │
│                                                              │
│ Up/Down scroll   Enter close   [1/1]                         │
└──────────────────────────────────────────────────────────────┘
```

Up/Down scroll one line, PageUp/PageDown scroll eight, Enter (or Esc) closes.
The script resumes after the panel is closed, so `exec.exit` can be tested on
the following lines.

A denied `exec` is shown differently: the panel says
`blocked by scenario permissions`, explains that the permission was not
granted, and `exec.exit` is `-1`. The scenario keeps playing; a well-written
one falls back to safe content (see `scripts/oracle.gfs` in Emberfall).

### 3.3 Interpolation danger

`exec` takes a **text template**. This is legal and useful:

```gfs
exec "echo Hello from {player.name}!"
```

It is also an injection point: if the interpolated value ever contains shell
metacharacters, they are interpreted by the shell. Scenario authors must not
build commands out of `read_file` contents, save flags, player names supplied by
outside tooling, or any other value they do not fully control. In most
scenarios the only dynamic values are fixed player stats and flags, but the
principle matters: **never treat game data as a trusted shell argument**.

## 4. `read_file` and `write_file` in detail

### 4.1 `read_file`

```
read_file "<template-path>" -> var.<name>
read_file "<template-path>" -> flag.<name>
```

* Path is used exactly as written, relative to the engine's working directory
  unless absolute. There is no sandbox root and no path traversal check — the
  path is an ordinary user path.
* Only a **regular file** is accepted (directories fail).
* Maximum size **256 KiB**; larger files fail.
* Content is read as raw bytes into a string. The destination becomes that
  string; `fs.ok` becomes `true`.
* On failure (missing file, permission denied, too large): destination becomes
  `""`, `fs.ok` is `false`, and a toast `read_file failed: <reason>` appears.
* If file access is denied by the player: destination is `""`, `fs.ok` is
  `false`, toast `read_file blocked by permissions.`

The destination must be `var.<slug>` or `flag.<slug>`. There is nothing that
prevents a scenario from reading `~/.ssh/id_rsa` or `%APPDATA%` if permission is
granted; the content then becomes a game variable and could be transmitted via
`exec`/network.

### 4.2 `write_file`

```
write_file "<template-path>" "<template-content>"
```

* Path is used exactly as written. The file is created if absent and
  **truncated** if present.
* The **parent directory is not created**; writing to a missing directory fails.
* The engine puts no size limit on the content (it is script/interpolation text).
* Success sets `fs.ok = true`; on failure `fs.ok = false` and a toast
  `write_file failed: <reason>` appears.
* If file access is denied: nothing is written, `fs.ok = false`, toast
  `write_file blocked by permissions.`

Overwriting files under the user account (including the engine's own saves,
config, profiles or unrelated documents) is possible. A scenario that writes
files should say so loudly and use narrow, purposeful paths.

## 5. What happens when permission is denied

Denial is a per-run policy switch (`TrustPolicy`), not a crash and not a
modified scenario. Gameplay continues normally:

| Operation | Denied behaviour |
| --- | --- |
| `exec` | command is not started; Command Output panel says blocked; `exec.exit = -1`; script continues |
| `read_file` | destination variable set to `""`; `fs.ok = false`; toast; script continues |
| `write_file` | no file written; `fs.ok = false`; toast; script continues |

Authors should design dangerous features to **degrade gracefully**:

```gfs
exec "echo Hello from Emberfall!"
if exec.exit == 0
    say "Oracle" "The machine answered: Hello from Emberfall!"
else
    notify "The Oracle's machine stays silent."
    say "Oracle" "No matter. The words are not for everyone. Walk on."
end
```

Emberfall does exactly this. The permission is really optional there, and the
rest of the scenario never depends on the shell.

## 6. Threat model

### 6.1 What the engine does protect against

* **Malformed packages**: ZIP parsing is strict (no ZIP64, no encryption, no
  path traversal in entry names, no absolute paths, per-file/total size limits,
  entry-count limit, CRC verification). A broken archive fails validation
  rather than crashing.
* **JSON weirdness**: strict parser, duplicate keys rejected, unknown fields
  rejected, depth limit. Bad content produces an error report.
* **Script accidents**: the script language is interpreted. It can only call
  the documented commands. Compile-time reference checking (maps, scripts,
  items, enemies, skills, classes, actors, encounters, achievements, music,
  labels, blocks) catches most author mistakes. Unknown *variable names* are
  compile errors in 1.1.
* **AI condition safety**: enemy AI conditions are parsed by a small dedicated
  integer expression evaluator; malformed/unknown rules are skipped at runtime
  (and never fall back to anything executable).
* **Unauthorised dangerous actions**: the consent gate and `--deny-dangerous`.
  A scenario cannot grant itself permissions at runtime.
* **Pack/editor safety**: `--pack`, `--check` and Studio validation load and
  compile content but **do not execute** scenario scripts, `exec` commands,
  file access or AI. Studio's playtest runs the game session with the normal
  consent/trust rules.
* **Saves and profiles**: saves live under the configured saves root; loading
  validates the game id, game version (when both are present), map, position,
  class, skills, equipment, party and item references. Profiles live under
  `saves/profiles/<id>.json`.
* **Rendering**: the engine draws characters into its own cell grid with fixed
  or scenario-supplied RGB colours. Scenario text/glyphs are laid out cell by
  cell and control characters are dropped; a scenario cannot inject raw
  terminal escape sequences through dialogue, names, title art or palette
  fields (colours are validated `#rgb`/`#rrggbb` values, title art is capped at
  12 lines ×160 bytes, glyphs must be one cell wide).
* **Installer**: the setup executable extracts an embedded ZIP with the same
  strict reader (no absolute/`..` path escapes), installs per-user under
  `%LOCALAPPDATA%\Programs\GlyphForge`, and never downloads anything or runs
  the game/scenario during installation.

These protections are about robustness and accidental damage. None of them is a
security boundary around the user's account.

### 6.2 What the engine does not protect against

If permission is granted:

* **No OS sandbox.** No seccomp, AppContainer, job object, chroot, container or
  user switching. `exec` runs as you. `read_file`/`write_file` run as you.
* **No network restriction.** A command can download, upload, or reverse-shell.
* **No path restriction.** Files can be read or overwritten anywhere your user
  can reach.
* **No capability limit on the command.** The 30-second timeout and 64 KiB
  output cap bound the *engine's wait and buffer*, not what the child process
  does. A child can detach and keep running; it can write arbitrarily large files.
* **No audit trail.** There is no log of commands run or files touched beyond
  what the game shows on screen.
* **No verification of the manifest.** `author`, `title` and `description` are
  free text chosen by the scenario. They can lie.
* **The consent decision is only as good as the package.** A package that looks
  harmless on its title screen can `exec` a destructive command from a script
  that is only reachable deep in the game. Read the scripts before trusting it.
* **The trust flags are not authenticated.** Anyone can tell you to run with
  `--trust`; that is not consent.
* **Installer authenticity.** The setup executable is a Windows program; this
  project does not publish code signatures, so verify downloads (hash/source)
  like any unsigned software.

`--trust` is equivalent to running the scenario with your full user privileges,
just like running an unknown script or executable.

### 6.3 Save and profile data are not a trust boundary

Save slots and profiles are plain JSON under `saves/`. Players can edit them.
Scenarios should not treat flags, inventory contents, stats or achievement ids
as trustworthy inputs to dangerous operations (for example, do not build an
`exec` command out of a flag value, for the same injection reason as §3.3). Save
loading validates references, but a hand-edited save can still contain arbitrary
strings in flags and names.

## 7. Author responsibilities

If you ship a scenario:

1. **Request the minimum.** Do not declare `exec` if the demo can be done with
   normal commands. Do not request `files: "write"` when you only read.
2. **Prefer safe designs.** Quest flags, one-time triggers, script shops,
   tactical battles, classes/skills and branching dialogue cover almost all
   gameplay needs without any dangerous permission. The bundled Emberfall
   adventure uses exactly one `exec` for a demo, and nothing else.
3. **Degrade gracefully.** Always branch on `exec.exit`, `fs.ok`, or the
   returned value, and keep the game playable when denied.
4. **Be loud.** Say in the manifest `description`/`credits` and in the game
   itself what the scenario will run or touch. Do not hide a dangerous action
   behind an unrelated NPC.
5. **Never interpolate untrusted data into shell commands or paths.** Treat
   `read_file` results as untrusted text.
6. **Use portable commands.** `echo` works in both `cmd.exe` and `sh`; forks and
   pipes are platform-specific. Branch on `os` when needed.
7. **Clean up after yourself.** If you write a file, write it under a
   scenario-specific name and document it; do not overwrite user files.
8. **Test the denied path.** Run your scenario with `--deny-dangerous` and make
   sure nothing breaks or soft-locks.
9. **Test `--check` and `--replay` in CI** like the demos do; the engine
   validates permissions declarations for you. Pack with `--pack` (which runs
   the same validation without executing content).
10. **Keep AI/palette content tame.** AI `when` expressions are not validated by
    `--check`; a malformed rule is skipped at runtime. Palette and title-art
    fields are validated but are still author data — do not use them to probe
    the player's terminal beyond colours and glyphs.

## 8. Player advice

If you play a scenario you did not write:

1. **Treat a `.zip` scenario as executable code**, because with dangerous
   permissions it can become exactly that.
2. When the consent screen appears, **read the permission list**. If you do not
   need the feature, choose *Deny* (the default) or press Esc. Play continues
   sandboxed.
3. **Inspect before trusting.** A scenario is a ZIP of text; list it and read
   `game.json`, then look for `exec`, `read_file`, `write_file` in
   `scripts/`:

   ```sh
   unzip -l suspicious.zip
   unzip -p suspicious.zip game.json
   unzip -p suspicious.zip 'scripts/*.gfs' | grep -nE 'exec|read_file|write_file'
   ```

   (`unzip -p` works with standard ZIP tools; on Windows, 7-Zip can do the
   same. The built-in `--check` does schema validation but does not tell you
   whether a scenario *uses* its declared permissions.)
4. **Use `--deny-dangerous`** for unknown packages, especially in bulk/QA
   contexts. Use `--replay` without `--trust` to audit a scenario headlessly.
5. **Isolate when you must allow it.** Run the engine in a VM, container,
   throwaway user account or Windows Sandbox if you have to grant trust to
   something you do not fully understand. Use `--saves DIR` to keep saves and
   profiles away from a personal directory.
6. **Do not trust the author field.** It is a string the scenario supplies.
7. **Remember the flags are session-scoped.** You are not permanently trusting
   the scenario; you are trusting it until you quit the game.
8. **Installer:** the shipped setup runs as a normal per-user program and only
   extracts files/creates shortcuts/registry entries. If you received a setup
   executable from an untrusted source, treat it like any other unsigned
   installer.

## 9. Summary card

| Question | Answer |
| --- | --- |
| Can a plain scenario run code? | No. Only if `permissions` grant it **and** the player allows it. |
| Is the consent screen a security boundary? | It is the only boundary the engine has. Treat it as meaningful. |
| Does denying break the game? | It should not. Dangerous operations fall back (`-1`, `""`, `false`) and scripts should handle that. |
| Is `exec` sandboxed? | No. It runs through the platform shell with the player's privileges, CWD and environment. |
| What are the limits? | 30 s timeout, 64 KiB captured output, 256 KiB per file read. These bound the engine, not the process's real power. |
| Can a scenario read my files? | Not unless you grant `files` read/write **and** allow dangerous actions. Then yes, anywhere you can. |
| Can it phone home? | Only via an allowed `exec` command; the engine itself has no network code. |
| Does `--check`/`--pack`/Studio validation execute anything? | No. They load, validate and compile; `--pack` also writes the ZIP. Studio playtest runs the game and asks for consent. |
| Does the installer execute content? | No. It extracts the payload, creates shortcuts and an uninstall entry; it does not run the game or scenarios. |
| What should I do with unknown scenarios? | Deny (default) or don't run them; inspect the ZIP if curious. |
| What should authors do? | Ask for the least, degrade gracefully, document, and never interpolate untrusted text into shell/paths. |
