# Packaging, distribution and installation (GlyphForge 1.1)

GlyphForge 1.1 removes Python from the authoring workflow: the engine itself
packs scenarios (`glyphforge --pack`), the in-app Studio packs from its UI, and
the release build produces a **multi-file distribution** plus a self-extracting
GUI installer with an icon, shortcuts and an uninstaller.

Related pages: [scenario-format.md](scenario-format.md) for the ZIP/scenario
format, [studio.md](studio.md) for the in-app authoring workflow,
[security.md](security.md) for what packing does and does not execute.

## 1. `glyphforge --pack`

```
glyphforge --pack <source-dir> [--out <file.zip>]
```

* `<source-dir>` is a scenario **source tree**: a directory containing
  `game.json` at its root (plus `maps/`, `scripts/`, optional `music/`).
* Without `--out`, the archive is written next to the source directory as
  `<source-dir-name>.zip` (e.g. `--pack games/emberfall` → `games/emberfall.zip`).
* The packer validates before writing: it builds the ZIP **in memory**, runs the
  normal package loader (`Package::load_bytes`) and compiles **all** scripts
  (`compile_all`). If anything fails it prints `PACK FAILED` with the validation
  report and writes nothing. Loading and compiling never execute scenario
  scripts or `exec`/file commands.
* On success it prints `Packed <id> (<n> files) -> <path>` and exits 0; failure
  exits 1; usage errors exit 2.
* The archive is written atomically (`*.tmp` + replace), so a crash cannot leave
  a half-written package.

Example:

```sh
glyphforge --pack games/emberfall
glyphforge --pack games/emberfall --out build/emberfall.zip
glyphforge --check games/emberfall.zip
```

### 1.1 What the packer includes

`collect_directory` recursively collects **every regular file** under the source
directory, then:

* skips hidden files and hidden directories (name starting with `.`), so
  `.git/`, editor backups and `.DS_Store` do not leak in;
* skips OS junk files (`Thumbs.db`, `ehthumbs.db`, `desktop.ini`, `.DS_Store`);
* skips symbolic links (never follows a link out of the tree);
* normalises paths to `/`, rejects absolute/drive-letter/`..`/empty/`.` path
  segments, control characters, NUL bytes and over-long names;
* rejects duplicate entry names;
* sorts entries by name for determinism;
* writes every entry with the **STORE** method (no compression), a fixed DOS
  timestamp (2024-01-01) and no extra fields.

Packing the same source tree twice therefore produces **byte-identical**
archives (verified: two `--pack` runs produced the same SHA-256). STORE-only
keeps the engine dependency-free but makes scenario ZIPs larger than a
DEFLATE-compressed ZIP; the engine's ZIP **reader** accepts both STORE and
DEFLATE, so externally-built packages still work.

### 1.2 Validation you get for free

Because `--pack` runs the full loader + script compiler, it catches the same
problems as `--check`: strict JSON, unknown fields, missing references,
duplicate ids, map/legend errors, bad WAVs, script syntax/unknown
variables/labels, and permission mismatches. `--check` remains useful for
packages you received from elsewhere.

## 2. Studio packing and playtesting

`glyphforge --studio` (or `N` in the scenario picker) opens the in-app editor.
Its global keys relevant to packaging:

| Key | Action |
| --- | --- |
| `F3` | **Validate** — packs the project in memory, loads it with the engine validator and compiles all scripts. Nothing is written. |
| `F4` | **Pack** — validates, then writes `<games-dir>/<project-id>.zip` (e.g. `games/mygame.zip`). |
| `F5` | **Playtest** — validates, writes a temporary package (`<temp>/glyphforge-studio/<id>.zip`) and asks the host to run it in the normal game session. Studio keeps its unsaved state across the playtest. |

Validation results (including engine error reports) appear in a scrollable
modal. Pack and playtest refuse to run if validation fails. In-memory edits are
included even if `F2` (save all) was not pressed. See [studio.md](studio.md).

## 3. The release package (`build.ps1 -Package`)

The Windows release build is driven by `build.ps1 -Package`. It requires
`g++` (MinGW-w64) **and `windres`** (MinGW binutils) for the resources. Steps:

1. Build `build/glyphforge.exe` from all engine sources (excluding
   `setup.cpp`/`uninstall.cpp`), compiling
   `src/resources/glyphforge.rc` with `windres` (icon + VERSIONINFO) and linking
   the resource object.
2. Build the installer **stub** `build/GlyphForgeSetupStub.exe`:
   `src/setup.cpp` + `src/game/installer.cpp` + the C++ ZIP writer/reader,
   with `-mwindows`, plus `src/resources/setup.rc` and
   `-lole32 -luuid -lshell32`.
3. Build the uninstaller `build/GlyphForgeUninstall.exe` from
   `src/uninstall.cpp` + `src/resources/uninstall.rc`, same libraries.
4. Assemble `build/dist/` — the normal multi-file application:
   * `glyphforge.exe`, `GlyphForgeUninstall.exe`;
   * `lang/` (language JSON files), `docs/`, `games/` (only `.zip` and `.md`
     are kept in the games copy);
   * `README.md`, `README.zh-CN.md`, `CHANGELOG.md`, `CHANGELOG.zh-CN.md`,
     `LICENSE` when present.
5. Run the just-built engine to append the payload:
   `glyphforge --build-installer --dist build/dist --stub build/GlyphForgeSetupStub.exe --output build/GlyphForge-1.1.1-Setup.exe`.

The result is a **single setup executable** plus the staging `dist/` directory.
Install is per-user (no administrator privileges) and the installed application
is multi-file, so language files, documentation and demo scenarios can be
updated or inspected individually.

### 3.1 `--build-installer` CLI

```
glyphforge --build-installer --dist <dir> --stub <stub.exe> --output <setup.exe>
```

* All three flags are required by `run_installer`; missing ones print
  `error: --build-installer needs --dist DIR --stub FILE --output FILE` and exit
  with a usage error.
* Put `--build-installer` **before** `--output`: `--output` is interpreted as
  the installer output only when `--build-installer` has already been seen
  (otherwise it means the packer's `--out`).
* The product name is `GlyphForge`, the version comes from
  `src/version.hpp` (`1.1.1`), and the entry executable defaults to
  `glyphforge.exe`.
* Success prints `Built installer: <path>` and exits 0.

## 4. Installer format

The setup executable is a GUI stub with an appended ZIP payload and a footer.
From `src/game/installer.hpp` (all integers little-endian):

```text
[ GUI stub executable bytes                 ]
[ ZIP archive (STORE) of the dist/ files    ]   payload at payload_offset, payload_size
[ strings: product name, version, entry exe ]
[ fixed 30-byte record                      ]
[ magic "GLYPHFORGE1SETUP" (16 bytes)       ]   last 16 bytes of the file
```

Fixed record (30 bytes, immediately before the magic):

| Field | Type | Meaning |
| --- | --- | --- |
| `payload_offset` | u64 | byte offset of the ZIP payload (equals the stub size) |
| `payload_size` | u64 | payload length |
| `footer_version` | u32 | currently `1` (`kInstallerPayloadVersion`) |
| `footer_size` | u32 | strings + 30 + 16 |
| product/version/entry lengths | u16 ×3 | length-prefixed strings stored just before the record |

Reading validates the magic, footer version, footer size arithmetic, that the
payload ends exactly where the footer starts, non-zero payload/size and
non-empty product/entry names — a truncated or corrupted setup is reported as
an error instead of being trusted. The total file must stay below 4 GiB
(32-bit offsets in the format; no ZIP64).

The payload itself is a deterministic STORE ZIP of the `dist/` directory (same
writer as the scenario packer), so its contents are inspectable with any ZIP
tool by carving from `payload_offset` to `payload_offset + payload_size`.

## 5. Setup behaviour (Windows)

`GlyphForge-1.1.1-Setup.exe` is a GUI program (no console window):

1. Reads its own executable bytes, locates and decodes the payload/footer.
2. Shows a confirmation MessageBox:
   `Install GlyphForge <version> for the current user?` with the destination
   `%LOCALAPPDATA%\Programs\GlyphForge` (i.e.
   `C:\Users\<you>\AppData\Local\Programs\GlyphForge`). Cancel/No aborts.
3. Extracts every payload file to the install directory. Extraction uses the
   engine's ZIP reader, which rejects absolute paths, drive letters, `..` and
   backslash tricks, so the payload cannot escape the install directory.
4. Creates shortcuts:
   * Start Menu: `<Programs>\GlyphForge.lnk`;
   * Desktop: `GlyphForge.lnk`;
   both target `<install dir>\glyphforge.exe`, with the install directory as the
   working directory (so the scenario picker finds `games/`), description
   `GlyphForge - terminal RPG engine`.
5. Writes a per-user uninstall entry under
   `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\GlyphForge`
   (display name/version, publisher `Infinity-Phantom`, install location,
   uninstall string pointing at `GlyphForgeUninstall.exe`, display icon), so
   the app appears in Windows Settings → Apps.
6. Shows a summary MessageBox; partial failures (missing entry executable,
   shortcut creation, registry write, missing uninstaller in the payload) are
   listed instead of silently ignored.

The installer is completely offline: it does not download anything, and it
does not run `glyphforge.exe`, scenario scripts or `exec` commands during
installation.

## 6. Uninstaller (Windows)

`GlyphForgeUninstall.exe` (installed as part of the payload):

* shows a confirmation MessageBox listing what will be removed;
* removes the Start Menu and Desktop `GlyphForge.lnk` shortcuts;
* deletes the `HKCU\...\Uninstall\GlyphForge` registry tree;
* deletes the install directory. As a safety check it only removes a directory
  named `GlyphForge` located at least two levels below `%LOCALAPPDATA%`, and it
  re-launches itself from a temporary copy while deleting so the running
  executable does not block its own removal;
* warns about anything it could not remove.

Saves, profiles and `saves/config.json` live under the working directory /
`--saves`, not in the install directory, and are intentionally not removed by
the uninstaller.

## 7. Icon and version resources

* `tools/icon_gen.cpp` is a C++ generator that writes `assets/glyphforge.ico`
  with 16×16, 32×32, 48×48 and 256×256 images (dark rounded tile with a
  white/amber G/forge spark design). The `.ico` is committed and used by the
  builds.
* `src/resources/glyphforge.rc` (engine), `setup.rc` (setup stub) and
  `uninstall.rc` (uninstaller) each embed:
  * `1 ICON "glyphforge.ico"` (resource ID 1; compile with `-Iassets`);
  * a `VERSIONINFO` block with `FILEVERSION`/`PRODUCTVERSION` `1.1.1.0`,
    product `GlyphForge`, company `Infinity-Phantom`, file descriptions and
    original filenames.
* `windres` cannot read C++ constants, so the `.rc` files mirror the values
  from `src/version.hpp` as preprocessor macros (overridable with `-D`), and
  `tests/test_packaging.cpp` checks the mirrors stay in sync with the header.
* At startup the engine sets the console window icon (resource ID 1) and the
  title bar to `GlyphForge 1.1.1`.

## 8. Build entry points

| Platform | Command | Result |
| --- | --- | --- |
| Windows | `.\build.ps1` | engine `build\glyphforge.exe` (with icon/version resource when `windres` is available) |
| Windows | `.\build.ps1 -Tests` | builds and runs the unit-test executable |
| Windows | `.\build.ps1 -Package` | engine + setup stub + uninstaller + `build\dist\` + `build\GlyphForge-1.1.1-Setup.exe` |
| Windows | `.\build.ps1 -Clean -Tests` | clean rebuild + tests |
| Windows | `build.bat` | engine build via the batch wrapper |
| POSIX | `./build.sh` | engine `build/glyphforge` |
| POSIX | `make` / `cmake` | engine builds (see the repo `Makefile`/`CMakeLists.txt`) |
| POSIX | `EXTRA_FLAGS="-static-libstdc++ -static-libgcc" ./build.sh` | portable release binary (used by CI) |
| any | `glyphforge --pack ...` | scenario ZIP (cross-platform) |

The installer/setup/uninstaller parts are Windows-only; the engine, packer,
validation and game itself build and run on Windows, Linux and macOS.

### 8.1 GitHub Actions releases

`.github/workflows/release.yml` runs a `windows-latest` / `ubuntu-latest` /
`macos-latest` matrix on every push and pull request, building and testing the
engine. Pushing a tag such as `v1.1.1` additionally creates a GitHub Release with:

* `GlyphForge-1.1.1-Setup.exe` and a portable Windows ZIP;
* `GlyphForge-1.1.1-linux-x86_64.tar.gz`;
* `GlyphForge-1.1.1-macos-arm64.tar.gz`;
* `SHA256SUMS.txt`.

The POSIX archives contain the binary, `lang/`, `docs/`, the demo `games/` and
the READMEs/CHANGELOGs; they are built with static libstdc++/libgcc so they run
without the CI compiler's libraries. Create a release with:

```bash
git tag v1.1.1
git push origin v1.1.1
```

## 9. Multi-file install layout

After installation:

```text
%LOCALAPPDATA%\Programs\GlyphForge\
  glyphforge.exe
  GlyphForgeUninstall.exe
  lang\
    en.json  zh.json  ja.json
  docs\
    (documentation .md files, including .zh-CN mirrors)
  games\
    emberfall.zip  tutorial.zip  README.md
  README.md  README.zh-CN.md  CHANGELOG.md  CHANGELOG.zh-CN.md
```

The engine finds `lang/` next to itself (first search location), and the
shortcuts run with the install directory as the working directory so the
scenario picker sees `games/`. Player data (`saves/`, including profiles and
`config.json`) is created in the working directory unless `--saves DIR` is
given; it is not part of the install.

## 10. ZIP and packaging limitations

* The built-in ZIP writer is **STORE-only** and classic ZIP (no ZIP64): an
  install/distribution/payload over 4 GiB or with >65535 entries cannot be
  written.
* No encryption, no comments, no data descriptors, no directory entries; names
  are deterministic and validated.
* The reader accepts STORE and DEFLATE, so externally compressed scenarios
  work.
* `--pack` copies every non-hidden/non-junk regular file from the source tree —
  do not keep source-only assets (music projects, `.psd`, `.blend`, ...) in a
  source tree you pack.
* The setup executable embeds the whole `dist/` as an uncompressed payload, so
  it is roughly the size of the installed files; there is no compression step in
  1.1.
* Packaging is Windows-only for the installer; scenario packing is
  cross-platform.
* `-Package` requires `windres` (MinGW binutils) and fails early without it.

## 11. Verification notes

The 1.1 docs example was packed with the engine:

```text
> glyphforge --pack .coord/docs-scratch/example --out .coord/docs-scratch/docs_demo.zip
Packed docs_demo (9 files) -> .coord/docs-scratch/docs_demo.zip
> glyphforge --check .coord/docs-scratch/docs_demo.zip
... language : en ... compiled : 5 programs
OK
```

Packing twice produced byte-identical archives (same SHA-256). A probe dist
directory was assembled (`glyphforge.exe`, `GlyphForgeUninstall.exe`,
`lang/en.json`, `docs/`, `games/`) and an installer was produced with
`--build-installer`. A small harness (`read_installer` from
`src/game/installer.cpp`) confirmed the footer
(`product=GlyphForge version=1.1.1 entry=glyphforge.exe footer_version=1`,
payload offset equals the stub size), read back the embedded ZIP and listed its
entries (`docs/quickstart.md`, `games/danger.zip`, `glyphforge.exe`,
`lang/en.json`). `--build-installer` without `--dist`/`--stub`/`--output` prints
the documented usage error. The setup/uninstaller GUI flows themselves cannot be
exercised headlessly (they are Win32 `-mwindows` programs), but their sources
compile and the payload format is round-trip tested by the project's
`test_installer`/`test_packaging` tests.
