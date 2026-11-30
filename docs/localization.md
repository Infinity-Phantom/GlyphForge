# Localization reference (GlyphForge 1.1)

GlyphForge 1.1 separates two languages:

1. the **engine UI language** — menus, HUD, battle labels, Studio, pickers,
   messages. This is translated at runtime from data files under `lang/`
   (English, Simplified Chinese and Japanese in 1.1).
2. the **scenario content language** — all text authored inside a scenario
   (dialogue, item names, descriptions, map names) is single-language content
   chosen by the author. The manifest may declare it with `language` for
   information; the engine never machine-translates content.

This page documents the UI localization system from `src/core/lang.cpp`,
`src/core/lang.hpp`, `src/app.cpp`, the session language menu and the build
layout. Related pages: [scenario-format.md §3.1](scenario-format.md#31-top-level-fields)
for the scenario `language` metadata, [packaging.md](packaging.md) for shipping
`lang/` next to the executable.

## 1. Language files

### 1.1 Location and discovery

Language files are JSON files in a `lang/` directory. At startup the engine
scans these locations in order and uses the **first directory that contains at
least one `.json` file**:

1. `<directory of glyphforge.exe>/lang`
2. `<parent of that directory>/lang`
3. `<current working directory>/lang`
4. `<current working directory>/resources/lang`

Every `*.json` file in that directory becomes an available language, keyed by
its file stem (`en.json` → `en`, `zh.json` → `zh`, `ja.json` → `ja`, ...). A
file that is not valid JSON or not a JSON object is skipped (with an error saved
in the language manager); a broken file never crashes the engine. If **no**
language directory is found, discovery fails and the engine runs with
`tr()` returning the raw key (see §3).

In the shipped multi-file install, `lang/` sits next to `glyphforge.exe`, which
is the first search location, so the installed game finds its own translations
regardless of the working directory.

### 1.2 File format

A language file is a **flat JSON object mapping key → string**:

```json
{
  "_native": "English",
  "app.title": "GlyphForge",
  "title.new_game": "New Game",
  "pause.resume": "Resume",
  "battle.round": "Round {0}",
  "hud.gold": "{0}G"
}
```

* Values must be strings; non-string values are ignored.
* There is no nesting: keys are flat dotted names (`title.new_game`).
* `_native` is special: it is the language's display name in that language
  (shown by the picker/pause menu and the language manager). If absent the
  engine uses built-in names for `en`, `zh` (中文（简体）) and `ja` (日本語), and
  the code itself for any other language.
* `en.json` is the key source of truth: every key the engine asks for should
  exist there. Other files should use the same keys; missing keys fall back to
  English, extra keys are ignored.
* The engine migrates UI strings to `gf::tr()`/`gf::trf()` progressively; some
  engine screens have built-in English fallbacks (notably the battle screen),
  and a few strings may still be literal English during the 1.1 cycle.
* Key namespaces include `app.*`, `title.*`, `pause.*`, `menu.*`, `hud.*`,
  `info.*`, `inventory.*`, `status.*`, `battle.*`, `studio.*`, `log.*`,
  `error.*`, `toast.*`, `ui.*`.

### 1.3 Formatting (`trf`)

Parameterized keys use `std::format` braces, e.g. `"battle.round": "Round {0}"`
or `"hud.gold": "{0}G"`. `trf(key, args...)` formats the (possibly fallback)
pattern with the given arguments. If formatting throws (for example a bad
pattern), the unformatted pattern is returned instead of crashing.

## 2. Runtime language selection

### 2.1 Command line

```
--lang en|zh|ja
```

Any code with a matching `lang/<code>.json` works; an unknown code is rejected
by the language manager and the engine falls back to English. `--lang` affects
interactive UI only (`--check`/`--pack` output is English and unaffected;
`--replay` uses the selected language only for strings the session draws).

The startup selection order is:

1. `--lang <code>` if given;
2. the persisted `language` in `saves/config.json`;
3. `en`.

### 2.2 Scenario picker

The interactive scenario picker scans `./` and `./games/` for `.zip` packages.
Its footer includes the current language code and the hint
`L language`. Pressing **L** cycles through the discovered languages, switches
immediately, updates the footer status line and **writes the choice to
`saves/config.json`**. If no language files are found it shows
`No language files found in lang/`.

### 2.3 In-game pause menu

Pause menu → **Language** cycles through the discovered languages, switches
immediately (toast `Language: <native>`) and, like theme changes, is written to
`saves/config.json` when the session exits or the next scenario is opened.
With only one language file it shows `No other language files found in lang/.`.

The title screen's language cannot be changed from the title menu itself; use
`--lang`, the picker `L`, or the pause menu. The current UI language and code
are shown in the title/picker status lines.

### 2.4 Persistence

`saves/config.json` stores the global preference:

```json
{ "theme": "dark", "language": "zh" }
```

It is shared by all scenarios (it is not per-scenario). `--saves DIR` isolates
`saves/`, so QA runs can use a throwaway language/theme config.

## 3. Fallback rules

When the engine asks for a key, `gf::tr(key)` looks it up in this order:

1. the currently selected language table;
2. the English (`en`) table;
3. the key itself.

Consequences:

* A missing key in `zh.json` shows the English string; a key missing everywhere
  shows the raw key (e.g. `title.new_game`), which is easy to spot.
* A selected language whose file disappeared still falls back per key to
  English.
* If **no** language files are found at all, there is no English table either,
  so `tr()` returns raw keys. The 1.1 distribution always ships `lang/en.json`;
  the battle screen and a few screens additionally carry built-in English
  defaults so they stay readable even then.
* English is sorted first in the language list (for pickers/cycles), the other
  languages are sorted by code.

## 4. Scenario content language

Scenario text is authored in one language and displayed exactly as written; the
engine does not translate it. The optional manifest field:

```json
"language": "en"
```

is metadata (max 16 bytes) that means "this content is written in English".
It is printed by `--check` (`language : en` or `(unspecified)`) and on the
Scenario Info screen (`scenario language: en` / `not specified`). The scenario
picker does **not** filter or sort by content language.

Authors who want multi-language content should ship separate scenarios (or
separate `game.json` text variants); there is no per-string content
translation table in 1.1.

## 5. Adding a language

1. Copy `lang/en.json` to `lang/<code>.json` (e.g. `lang/fr.json`; the code is
   the file stem and is what `--lang` and the picker show).
2. Translate the **values**, keeping every key unchanged. Keep `_native` set to
   the language's own name (e.g. `"Français"`).
3. Put the file in the `lang/` directory next to `glyphforge.exe` (or in the
   `lang/` of the distribution you are preparing).
4. Restart the engine (discovery happens at startup) and pick the language with
   `--lang fr`, the picker `L` key, or pause menu → Language.

Rules of thumb:

* Do not rename or nest keys; the engine looks up exact dotted strings.
* Keep `std::format` placeholders (`{0}`, `{1}`, ...) intact and in the same
  order.
* Missing keys are tolerated (English fallback), so partial translations are
  usable.
* Text may be UTF-8; CJK wide glyphs are rendered in two terminal cells by the
  canvas, and the layout wraps on display width.

## 6. What ships in 1.1

* `lang/en.json` — English, the key source of truth (required).
* `lang/zh.json` — Simplified Chinese.
* `lang/ja.json` — Japanese.

The trilingual engine is part of the 1.1 deliverable. During development the
files are added incrementally: engine strings fall back to English for any key
that is not yet translated, so a partially populated `zh.json`/`ja.json` is
valid and never breaks the game. This page (and all English docs) will be
mirrored as `*.zh-CN.md` in the Chinese documentation pass.

## 7. Verification notes

A standalone harness exercised `src/core/lang.cpp` directly and confirmed:

* discovery from the executable's sibling `lang/` directory;
* three languages loaded, English sorted first;
* `_native` overriding display names (including Chinese/Japanese UTF-8);
* switching to `zh`/`ja`, and translation lookups;
* missing keys falling back to English (`battle.round`), unknown keys returning
  the key itself, `trf` formatting of both translated and fallback patterns;
* rejecting an unknown language code without changing the active language;
* when no language files exist at all, discovery fails and `tr()` returns the
  key.

The language-picker and pause-menu switching paths are wired in `src/app.cpp`
and `src/game/session_core.cpp` as described above; they require an interactive
terminal, so they are not reachable from the headless `--check`/`--pack` modes.

## 8. Limitations

* No automatic content translation and no per-scenario translation tables:
  scenarios are single-language.
* No date/number collation or pluralization system: `trf` is plain
  `std::format`.
* Language files are loaded at startup; adding a file while the game is running
  requires a restart (the picker's `R` rescans scenarios, not languages).
* Some engine screens may still contain literal English strings until the
  localization pass for that screen is complete; missing keys are handled but
  literal strings are not translated.
* Terminal font support for CJK/emoji depends on the player's terminal; glyphs
  wider than two cells are reduced by the canvas.
