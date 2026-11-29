#!/usr/bin/env python3
"""Pack GlyphForge scenario source trees into deterministic .zip packages.

Usage:
    python tools/pack_game.py games/emberfall [games/tutorial ...]

For every source directory this writes ``<directory>.zip`` next to it (for
example ``games/emberfall.zip``).  The archive layout and validation rules come
from the GlyphForge package specification:

* ``game.json`` manifest, ``maps/<id>.json``, ``scripts/<name>.gfs``,
  ``music/<name>.wav`` only -- anything else is reported and skipped;
* strict JSON (UTF-8, no duplicate keys, no NaN/Infinity, unknown fields are
  errors), reference checks for maps/items/enemies/music/scripts, rectangular
  maps whose legend covers every tile character, walkable start tile, sane
  entity placement, valid WAV headers, and a script compiler that enforces the
  command whitelist, balanced if/choice blocks, known labels and expression
  syntax (including the dangerous ``exec``/``read_file``/``write_file``
  permission requirements).

Packing is deterministic: entries are sorted, all timestamps are fixed to
1980-01-01, names use forward slashes and DEFLATE is used for every entry, so
packing the same sources twice produces byte-identical archives.

The tool exits non-zero when validation finds an error and then writes no zip
at all; warnings do not prevent packing.
"""

import json
import os
import re
import struct
import sys
import zipfile

ZIP_TIMESTAMP = (1980, 1, 1, 0, 0, 0)
COMPRESSION = zipfile.ZIP_DEFLATED

SLUG_RE = re.compile(r"^[a-z0-9_-]+$")
FACINGS = {"up", "down", "left", "right"}

MANIFEST_KEYS = {
    "format", "id", "title", "subtitle", "author", "version", "description",
    "theme", "start", "player", "items", "enemies", "music", "permissions",
    "credits",
}
START_KEYS = {"map", "x", "y", "facing"}
PLAYER_KEYS = {
    "name", "glyph", "level", "hp", "mp", "atk", "def", "gold", "xp", "items",
}
ITEM_KEYS = {"id", "name", "glyph", "description", "price", "kind", "amount"}
ENEMY_KEYS = {"id", "name", "glyph", "hp", "atk", "def", "xp", "gold", "drops"}
DROP_KEYS = {"item", "chance"}
PERMISSION_KEYS = {"exec", "files"}
MAP_KEYS = {
    "format", "id", "name", "music", "legend", "tiles", "exits", "npcs",
    "triggers", "on_enter",
}
LEGEND_KEYS = {"glyph", "solid", "name"}
EXIT_KEYS = {"x", "y", "to", "tx", "ty", "facing"}
NPC_KEYS = {"id", "name", "glyph", "x", "y", "facing", "script"}
TRIGGER_KEYS = {"id", "x", "y", "mode", "once", "script"}

PLAYER_STATS = {
    "hp", "max_hp", "mp", "max_mp", "atk", "def", "gold", "level", "xp", "name",
}
SCRIPT_COMMANDS = {
    "::label", "say", "choice", "option", "endchoice", "jump", "call",
    "return", "if", "elif", "else", "end", "set", "give", "take", "heal",
    "restore", "wait", "warp", "music", "battle", "end_game", "notify",
    "exec", "read_file", "write_file",
}

KNOWN_VARIABLES = {
    "hp", "max_hp", "mp", "max_mp", "atk", "def", "gold", "level", "xp",
    "name", "map", "x", "y", "os",
}


# --------------------------------------------------------------- diagnostics


class Report:
    def __init__(self):
        self.errors = []
        self.warnings = []

    def error(self, message):
        self.errors.append(message)

    def warning(self, message):
        self.warnings.append(message)


def check_keys(value, allowed, where, report):
    """Reject unknown JSON fields (the engine does the same) and non-objects."""
    if not isinstance(value, dict):
        report.error("%s: expected an object" % where)
        return False
    for key in value:
        if key not in allowed:
            report.error("%s: unknown field %r" % (where, key))
    return True


def as_slug(value, where, report):
    if not isinstance(value, str) or not SLUG_RE.match(value):
        report.error("%s: expected a slug matching [a-z0-9_-]+, got %r"
                     % (where, value))
        return False
    return True


def as_int(value, where, report, minimum=None):
    if isinstance(value, bool) or not isinstance(value, int):
        report.error("%s: expected an integer, got %r" % (where, value))
        return False
    if minimum is not None and value < minimum:
        report.error("%s: must be >= %d, got %d" % (where, minimum, value))
        return False
    return True


def as_bool(value, where, report):
    if not isinstance(value, bool):
        report.error("%s: expected true/false, got %r" % (where, value))
        return False
    return True


def as_text(value, where, report):
    if not isinstance(value, str) or not value:
        report.error("%s: expected a non-empty string" % where)
        return False
    return True


def glyph_width_one(glyph):
    """True when the glyph renders as a single terminal cell."""
    import unicodedata

    if not isinstance(glyph, str) or len(glyph) != 1:
        return False
    if unicodedata.category(glyph).startswith("C"):
        return False
    return unicodedata.east_asian_width(glyph) not in ("W", "F")


# ------------------------------------------------------------------- loading


def _strict_pairs(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate object key %r" % key)
        result[key] = value
    return result


def _reject_constant(name):
    raise ValueError("non-finite number %r is not valid JSON" % name)


def load_json(path, report, where):
    try:
        raw = open(path, "rb").read()
    except OSError as exc:
        report.error("%s: cannot read: %s" % (where, exc))
        return None
    try:
        text = raw.decode("utf-8-sig")
    except UnicodeDecodeError as exc:
        report.error("%s: not valid UTF-8: %s" % (where, exc))
        return None
    try:
        return json.loads(text, object_pairs_hook=_strict_pairs,
                          parse_constant=_reject_constant)
    except ValueError as exc:
        report.error("%s: invalid JSON: %s" % (where, exc))
        return None


def load_text(path, report, where):
    try:
        raw = open(path, "rb").read()
    except OSError as exc:
        report.error("%s: cannot read: %s" % (where, exc))
        return None
    try:
        return raw.decode("utf-8-sig")
    except UnicodeDecodeError as exc:
        report.error("%s: not valid UTF-8: %s" % (where, exc))
        return None


# ---------------------------------------------------------------- expression


class ExpressionError(ValueError):
    pass


def _lex_expression(text):
    """Tokenise an expression into (kind, value) pairs."""
    tokens = []
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch.isspace():
            i += 1
        elif ch.isdigit():
            j = i
            while j < n and text[j].isdigit():
                j += 1
            tokens.append(("int", int(text[i:j])))
            i = j
        elif ch == '"':
            j = i + 1
            parts = []
            while j < n:
                current = text[j]
                if current == "\\":
                    if j + 1 >= n:
                        raise ExpressionError("unterminated escape in string")
                    nxt = text[j + 1]
                    mapping = {'"': '"', "\\": "\\", "n": "\n", "t": "\t"}
                    if nxt not in mapping:
                        raise ExpressionError("unknown escape \\%s" % nxt)
                    parts.append(mapping[nxt])
                    j += 2
                elif current == '"':
                    j += 1
                    break
                else:
                    parts.append(current)
                    j += 1
            else:
                raise ExpressionError("unterminated string literal")
            tokens.append(("str", "".join(parts)))
            i = j
        elif ch.isalpha() or ch == "_":
            j = i
            while j < n and (text[j].isalnum() or text[j] in "._"):
                j += 1
            word = text[i:j]
            tokens.append(("ident", word))
            i = j
        elif text.startswith(("==", "!=", "<=", ">="), i):
            tokens.append(("op", text[i:i + 2]))
            i += 2
        elif ch in "<>+-*/%()":
            tokens.append(("op", ch))
            i += 1
        else:
            raise ExpressionError("unexpected character %r" % ch)
    return tokens


def _check_identifier(ident, report, where):
    if ident in ("true", "false"):
        return
    parts = ident.split(".")
    base = parts[0]
    if base == "player":
        if len(parts) != 2 or parts[1] not in PLAYER_STATS:
            report.error("%s: unknown player field in %r" % (where, ident))
    elif base in ("flag", "var"):
        if len(parts) != 2 or not SLUG_RE.match(parts[1]):
            report.error("%s: %r must be %s.<slug>" % (where, ident, base))
    elif base in KNOWN_VARIABLES:
        if len(parts) != 1:
            report.error("%s: unknown variable %r" % (where, ident))
    elif base == "battle":
        if ident != "battle.result":
            report.error("%s: unknown engine value %r" % (where, ident))
    elif base == "exec":
        if ident != "exec.exit":
            report.error("%s: unknown engine value %r" % (where, ident))
    elif base == "fs":
        if ident != "fs.ok":
            report.error("%s: unknown engine value %r" % (where, ident))
    else:
        report.error("%s: unknown variable %r" % (where, ident))


class _ExpressionParser:
    def __init__(self, text, report, where):
        self.tokens = _lex_expression(text)
        self.pos = 0
        self.report = report
        self.where = where

    # -- helpers ---------------------------------------------------------
    def _peek(self):
        return self.tokens[self.pos] if self.pos < len(self.tokens) else None

    def _advance(self):
        self.pos += 1

    def _match_op(self, *ops):
        token = self._peek()
        if token and token[0] == "op" and token[1] in ops:
            self._advance()
            return token[1]
        return None

    def _match_word(self, *words):
        token = self._peek()
        if token and token[0] == "ident" and token[1] in words:
            self._advance()
            return token[1]
        return None

    # -- grammar ---------------------------------------------------------
    def parse(self):
        if not self.tokens:
            raise ExpressionError("empty expression")
        self._parse_or()
        if self.pos != len(self.tokens):
            raise ExpressionError("unexpected token %r"
                                  % (self.tokens[self.pos][1],))

    def _parse_or(self):
        self._parse_and()
        while self._match_word("or"):
            self._parse_and()

    def _parse_and(self):
        self._parse_not()
        while self._match_word("and"):
            self._parse_not()

    def _parse_not(self):
        if self._match_word("not"):
            self._parse_not()
        else:
            self._parse_comparison()

    def _parse_comparison(self):
        self._parse_additive()
        if self._match_op("==", "!=", "<", "<=", ">", ">="):
            self._parse_additive()

    def _parse_additive(self):
        self._parse_multiplicative()
        while self._match_op("+", "-"):
            self._parse_multiplicative()

    def _parse_multiplicative(self):
        self._parse_unary()
        while self._match_op("*", "/", "%"):
            self._parse_unary()

    def _parse_unary(self):
        if self._match_op("-"):
            self._parse_unary()
        else:
            self._parse_primary()

    def _parse_primary(self):
        token = self._peek()
        if token is None:
            raise ExpressionError("unexpected end of expression")
        kind, value = token
        if kind == "int":
            self._advance()
        elif kind == "str":
            self._advance()
        elif kind == "ident":
            if value in ("and", "or", "not"):
                raise ExpressionError("unexpected keyword %r" % value)
            self._advance()
            _check_identifier(value, self.report, self.where)
        elif kind == "op" and value == "(":
            self._advance()
            self._parse_or()
            if not self._match_op(")"):
                raise ExpressionError("missing closing ')'")
        else:
            raise ExpressionError("unexpected token %r" % (value,))


def validate_expression(text, report, where):
    if not text.strip():
        report.error("%s: expected an expression" % where)
        return
    try:
        _ExpressionParser(text, report, where).parse()
    except ExpressionError as exc:
        report.error("%s: bad expression %r: %s" % (where, text, exc))


def validate_interpolation(text, report, where):
    """Check {expression} placeholders inside player-visible strings."""
    i, n = 0, len(text)
    while i < n:
        if text[i] == "{":
            if i + 1 < n and text[i + 1] == "{":
                i += 2
                continue
            end = text.find("}", i + 1)
            if end < 0:
                report.error("%s: unmatched '{' in %r" % (where, text))
                return
            validate_expression(text[i + 1:end], report,
                                "%s interpolation" % where)
            i = end + 1
        elif text[i] == "}":
            if i + 1 < n and text[i + 1] == "}":
                i += 2
            else:
                report.error("%s: unmatched '}' in %r" % (where, text))
                return
        else:
            i += 1


def validate_set_target(target, report, where):
    if target in PLAYER_STATS:
        return
    if target.startswith("player.") and target[7:] in PLAYER_STATS:
        return
    for prefix in ("flag.", "var."):
        if target.startswith(prefix):
            if SLUG_RE.match(target[len(prefix):]):
                return
    report.error("%s: cannot assign to %r" % (where, target))


# ------------------------------------------------------------------- scripts


def strip_comment(line):
    """Remove a # comment that is outside string literals."""
    out = []
    in_string = False
    escaped = False
    for ch in line:
        if in_string:
            out.append(ch)
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_string = False
        elif ch == '"':
            in_string = True
            out.append(ch)
        elif ch == "#":
            break
        else:
            out.append(ch)
    return "".join(out).strip()


def tokenize(line, report, where):
    """Split a command's arguments into ('str'|'word', value) tokens."""
    tokens = []
    i, n = 0, len(line)
    while i < n:
        ch = line[i]
        if ch.isspace():
            i += 1
            continue
        if ch == '"':
            j = i + 1
            parts = []
            closed = False
            while j < n:
                current = line[j]
                if current == "\\":
                    if j + 1 >= n:
                        report.error("%s: unterminated escape in string" % where)
                        return tokens
                    nxt = line[j + 1]
                    mapping = {'"': '"', "\\": "\\", "n": "\n", "t": "\t"}
                    if nxt not in mapping:
                        report.error("%s: unknown escape \\%s" % (where, nxt))
                        return tokens
                    parts.append(mapping[nxt])
                    j += 2
                elif current == '"':
                    closed = True
                    j += 1
                    break
                else:
                    parts.append(current)
                    j += 1
            if not closed:
                report.error("%s: unterminated string literal" % where)
                return tokens
            tokens.append(("str", "".join(parts)))
            i = j
        else:
            j = i
            while j < n and not line[j].isspace():
                j += 1
            tokens.append(("word", line[i:j]))
            i = j
    return tokens


def parse_script(arcname, text, ctx, report):
    """Compile one .gfs file, collecting cross references for later checks."""
    info = {
        "name": arcname,
        "labels": set(),
        "jumps": [],       # (target, where)
        "calls": [],       # (target path, where)
        "warps": [],       # (map, x, y, where)
        "uses_exec": False,
        "uses_read": False,
        "uses_write": False,
        "commands": 0,
    }

    statements = []
    for lineno, raw in enumerate(text.splitlines(), start=1):
        code = strip_comment(raw)
        if code:
            statements.append((lineno, code))

    # First pass: collect labels so forward jumps are legal.
    for lineno, code in statements:
        where = "%s:%d" % (arcname, lineno)
        if not code.startswith("::"):
            continue
        label = code[2:].strip()
        if not SLUG_RE.match(label):
            report.error("%s: bad label name %r" % (where, label))
        elif label in info["labels"]:
            report.error("%s: duplicate label %r" % (where, label))
        else:
            info["labels"].add(label)

    stack = []  # entries: {"kind", "line", "seen_else", "options"}
    where = arcname
    for lineno, code in statements:
        where = "%s:%d" % (arcname, lineno)
        if code.startswith("::"):
            if stack:
                report.error("%s: labels must be top level" % where)
            continue

        parts = code.split(None, 1)
        command = parts[0]
        rest = parts[1].strip() if len(parts) > 1 else ""

        # ---- block commands ------------------------------------------------
        if command == "if":
            validate_expression(rest, report, where)
            stack.append({"kind": "if", "line": lineno, "seen_else": False})
            continue
        if command == "elif":
            if not stack or stack[-1]["kind"] != "if":
                report.error("%s: 'elif' without a matching 'if'" % where)
            elif stack[-1]["seen_else"]:
                report.error("%s: 'elif' after 'else'" % where)
            validate_expression(rest, report, where)
            continue
        if command == "else":
            if not stack or stack[-1]["kind"] != "if":
                report.error("%s: 'else' without a matching 'if'" % where)
            elif stack[-1]["seen_else"]:
                report.error("%s: duplicate 'else'" % where)
            else:
                stack[-1]["seen_else"] = True
            if rest:
                report.error("%s: 'else' takes no arguments" % where)
            continue
        if command == "end":
            if not stack or stack[-1]["kind"] != "if":
                report.error("%s: 'end' without an open 'if'" % where)
            else:
                stack.pop()
            if rest:
                report.error("%s: 'end' takes no arguments" % where)
            continue
        if command == "choice":
            tokens = tokenize(rest, report, where)
            if len(tokens) != 1 or tokens[0][0] != "str":
                report.error("%s: choice expects one quoted prompt" % where)
            else:
                validate_interpolation(tokens[0][1], report, where)
            stack.append({"kind": "choice", "line": lineno, "options": []})
            info["commands"] += 1
            continue
        if command == "option":
            if not stack or stack[-1]["kind"] != "choice":
                report.error("%s: 'option' outside a choice block" % where)
                continue
            tokens = tokenize(rest, report, where)
            if (len(tokens) != 3 or tokens[0][0] != "str"
                    or tokens[1] != ("word", "->")
                    or tokens[2][0] != "word"):
                report.error(
                    "%s: option expects \"Label\" -> target_label" % where)
                continue
            validate_interpolation(tokens[0][1], report, where)
            stack[-1]["options"].append(tokens[2][1])
            continue
        if command == "endchoice":
            if not stack or stack[-1]["kind"] != "choice":
                report.error("%s: 'endchoice' without an open 'choice'" % where)
                continue
            options = stack.pop()["options"]
            if not 1 <= len(options) <= 4:
                report.error("%s: a choice needs 1..4 options, found %d"
                             % (where, len(options)))
            info["commands"] += 1
            continue

        # ---- ordinary commands --------------------------------------------
        if command not in SCRIPT_COMMANDS:
            report.error("%s: unknown script command %r" % (where, command))
            continue
        info["commands"] += 1

        if command == "say":
            tokens = tokenize(rest, report, where)
            if not tokens or len(tokens) > 2 or any(
                    kind != "str" for kind, _value in tokens):
                report.error("%s: say expects one or two quoted strings" % where)
            for _kind, value in tokens:
                validate_interpolation(value, report, where)
        elif command == "jump":
            tokens = tokenize(rest, report, where)
            if len(tokens) != 1 or tokens[0][0] != "word":
                report.error("%s: jump expects a label name" % where)
            else:
                info["jumps"].append((tokens[0][1], where))
        elif command == "call":
            tokens = tokenize(rest, report, where)
            if len(tokens) != 1 or tokens[0][0] != "str":
                report.error("%s: call expects one quoted script path" % where)
            else:
                info["calls"].append((tokens[0][1], where))
        elif command == "return":
            if rest:
                report.error("%s: return takes no arguments" % where)
        elif command == "set":
            match = re.match(r"^([A-Za-z_][A-Za-z0-9_.]*)\s*=\s*(.+)$", rest)
            if not match:
                report.error("%s: set expects 'target = expression'" % where)
            else:
                validate_set_target(match.group(1), report, where)
                validate_expression(match.group(2), report, where)
        elif command in ("give", "take"):
            arguments = rest.split(None, 1)
            if not arguments:
                report.error("%s: %s expects an item id" % (where, command))
                continue
            item_id = arguments[0]
            if not SLUG_RE.match(item_id):
                report.error("%s: bad item id %r" % (where, item_id))
            elif item_id not in ctx["items"]:
                report.error("%s: unknown item %r" % (where, item_id))
            if len(arguments) > 1:
                validate_expression(arguments[1], report, where)
        elif command in ("heal", "restore", "wait"):
            validate_expression(rest, report, where)
        elif command == "warp":
            arguments = rest.split()
            if len(arguments) not in (3, 4):
                report.error("%s: warp expects <map> <x> <y> [facing]" % where)
                continue
            map_id = arguments[0]
            if map_id not in ctx["maps"]:
                report.error("%s: warp to unknown map %r" % (where, map_id))
            else:
                try:
                    warp_x, warp_y = int(arguments[1]), int(arguments[2])
                    info["warps"].append((map_id, warp_x, warp_y, where))
                except ValueError:
                    report.error("%s: warp coordinates must be integers" % where)
            if len(arguments) == 4 and arguments[3] not in FACINGS:
                report.error("%s: bad facing %r" % (where, arguments[3]))
        elif command == "music":
            arguments = rest.split()
            if len(arguments) != 1:
                report.error("%s: music expects a name or 'stop'" % where)
            elif arguments[0] != "stop" and arguments[0] not in ctx["music"]:
                report.error("%s: unknown music %r" % (where, arguments[0]))
        elif command == "battle":
            arguments = rest.split()
            if len(arguments) != 1:
                report.error("%s: battle expects an enemy id" % where)
            elif arguments[0] not in ctx["enemies"]:
                report.error("%s: unknown enemy %r" % (where, arguments[0]))
        elif command in ("end_game", "notify"):
            tokens = tokenize(rest, report, where)
            if len(tokens) != 1 or tokens[0][0] != "str":
                report.error("%s: %s expects one quoted string"
                             % (where, command))
            else:
                validate_interpolation(tokens[0][1], report, where)
        elif command == "exec":
            tokens = tokenize(rest, report, where)
            if len(tokens) != 1 or tokens[0][0] != "str":
                report.error("%s: exec expects one quoted command" % where)
            info["uses_exec"] = True
        elif command == "read_file":
            tokens = tokenize(rest, report, where)
            if (len(tokens) != 3 or tokens[0][0] != "str"
                    or tokens[1] != ("word", "->")
                    or tokens[2][0] != "word"):
                report.error("%s: read_file expects \"path\" -> target" % where)
            else:
                validate_set_target(tokens[2][1], report, where)
            info["uses_read"] = True
        elif command == "write_file":
            tokens = tokenize(rest, report, where)
            if len(tokens) != 2 or any(kind != "str" for kind, _v in tokens):
                report.error("%s: write_file expects two quoted strings" % where)
            info["uses_write"] = True

    if stack:
        open_block = stack[-1]
        report.error("%s:%d: unclosed '%s' block (missing %s)"
                     % (arcname, open_block["line"], open_block["kind"],
                        "end" if open_block["kind"] == "if" else "endchoice"))

    return info


# ---------------------------------------------------------------------- maps


class GameMap:
    def __init__(self, map_id, data, arcname):
        self.id = map_id
        self.data = data
        self.arcname = arcname
        self.width = 0
        self.height = 0
        self.solid = []
        self.npc_tiles = set()
        self.trigger_tiles = set()
        self.exit_tiles = set()

    def in_bounds(self, x, y):
        return 0 <= x < self.width and 0 <= y < self.height

    def walkable(self, x, y):
        return self.in_bounds(x, y) and not self.solid[y][x]

    def neighbours(self, x, y):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if self.in_bounds(nx, ny):
                yield nx, ny


def parse_map(map_id, data, arcname, script_files, music_names, report):
    where = arcname
    if not check_keys(data, MAP_KEYS, where, report):
        return None

    if "format" not in data or data.get("format") != 1:
        report.error("%s: format must be 1" % where)
    if data.get("id") != map_id:
        report.error("%s: id %r does not match file name (expected %r)"
                     % (where, data.get("id"), map_id))
    if not as_text(data.get("name"), where + ".name", report):
        pass
    if "music" in data and data["music"] not in music_names:
        report.error("%s: unknown music %r" % (where, data["music"]))
    if "on_enter" in data:
        script = data["on_enter"]
        if not isinstance(script, str) or script not in script_files:
            report.error("%s: on_enter script %r does not exist"
                         % (where, script))

    legend = data.get("legend")
    if not isinstance(legend, dict) or not legend:
        report.error("%s: legend must be a non-empty object" % where)
        return None
    solid_by_char = {}
    for key, entry in legend.items():
        if not isinstance(key, str) or len(key) != 1:
            report.error("%s: legend key %r must be exactly one code point"
                         % (where, key))
            continue
        entry_where = "%s: legend[%r]" % (where, key)
        if not check_keys(entry, LEGEND_KEYS, entry_where, report):
            continue
        glyph = entry.get("glyph", key)
        if not glyph_width_one(glyph):
            report.error("%s: glyph %r does not render as one cell"
                         % (entry_where, glyph))
        solid = entry.get("solid", False)
        if not isinstance(solid, bool):
            report.error("%s: solid must be true/false" % entry_where)
        if "name" in entry and not as_text(entry["name"],
                                           entry_where + ".name", report):
            pass
        solid_by_char[key] = bool(solid)

    tiles = data.get("tiles")
    if not isinstance(tiles, list) or not tiles:
        report.error("%s: tiles must be a non-empty array" % where)
        return None
    if not 1 <= len(tiles) <= 256:
        report.error("%s: height must be 1..256, got %d"
                     % (where, len(tiles)))
    width = None
    game_map = GameMap(map_id, data, arcname)
    for row_index, row in enumerate(tiles):
        if not isinstance(row, str):
            report.error("%s: tiles[%d] is not a string" % (where, row_index))
            return None
        if width is None:
            width = len(row)
            if not 1 <= width <= 256:
                report.error("%s: width must be 1..256, got %d"
                             % (where, width))
        elif len(row) != width:
            report.error("%s: tiles[%d] has %d code points, expected %d"
                         % (where, row_index, len(row), width))
        for column, ch in enumerate(row):
            if ch not in solid_by_char:
                report.error("%s: tiles[%d] uses %r which has no legend entry"
                             % (where, row_index, ch))
        game_map.solid.append(
            [solid_by_char.get(ch, True) for ch in row])
    game_map.width = width or 0
    game_map.height = len(tiles)

    unused = set(solid_by_char) - {ch for row in tiles for ch in row}
    for ch in sorted(unused):
        report.warning("%s: legend entry %r is not used by any tile" % (where, ch))

    # ---- exits -----------------------------------------------------------
    exits = data.get("exits", [])
    if not isinstance(exits, list):
        report.error("%s: exits must be an array" % where)
        exits = []
    for index, exit_data in enumerate(exits):
        exit_where = "%s: exits[%d]" % (where, index)
        if not check_keys(exit_data, EXIT_KEYS, exit_where, report):
            continue
        if not as_int(exit_data.get("x"), exit_where + ".x", report):
            continue
        if not as_int(exit_data.get("y"), exit_where + ".y", report):
            continue
        x, y = exit_data["x"], exit_data["y"]
        if not game_map.in_bounds(x, y):
            report.error("%s: (%d,%d) is outside the map" % (exit_where, x, y))
            continue
        if not game_map.walkable(x, y):
            report.error("%s: exit tile (%d,%d) is solid" % (exit_where, x, y))
        if (x, y) in game_map.exit_tiles:
            report.error("%s: another exit already uses tile (%d,%d)"
                         % (exit_where, x, y))
        game_map.exit_tiles.add((x, y))
        if "to" not in exit_data or not as_slug(
                exit_data.get("to"), exit_where + ".to", report):
            pass
        for field in ("tx", "ty"):
            as_int(exit_data.get(field), "%s.%s" % (exit_where, field), report)
        if "facing" in exit_data and exit_data["facing"] not in FACINGS:
            report.error("%s: bad facing %r"
                         % (exit_where, exit_data["facing"]))

    # ---- NPCs ------------------------------------------------------------
    npcs = data.get("npcs", [])
    if not isinstance(npcs, list):
        report.error("%s: npcs must be an array" % where)
        npcs = []
    seen_npc_ids = set()
    for index, npc in enumerate(npcs):
        npc_where = "%s: npcs[%d]" % (where, index)
        if not check_keys(npc, NPC_KEYS, npc_where, report):
            continue
        npc_id = npc.get("id")
        if not as_slug(npc_id, npc_where + ".id", report):
            npc_id = "<invalid>"
        elif npc_id in seen_npc_ids:
            report.error("%s: duplicate npc id %r" % (npc_where, npc_id))
        seen_npc_ids.add(npc_id)
        if not as_text(npc.get("name"), npc_where + ".name", report):
            pass
        if "glyph" in npc and not glyph_width_one(npc["glyph"]):
            report.error("%s: glyph %r does not render as one cell"
                         % (npc_where, npc.get("glyph")))
        if "facing" in npc and npc["facing"] not in FACINGS:
            report.error("%s: bad facing %r" % (npc_where, npc["facing"]))
        if not isinstance(npc.get("script"), str) or \
                npc.get("script") not in script_files:
            report.error("%s: script %r does not exist"
                         % (npc_where, npc.get("script")))
        if not as_int(npc.get("x"), npc_where + ".x", report):
            continue
        if not as_int(npc.get("y"), npc_where + ".y", report):
            continue
        x, y = npc["x"], npc["y"]
        if not game_map.in_bounds(x, y):
            report.error("%s: (%d,%d) is outside the map" % (npc_where, x, y))
            continue
        if not game_map.walkable(x, y):
            report.error("%s: occupied tile (%d,%d) is not walkable"
                         % (npc_where, x, y))
        if (x, y) in game_map.npc_tiles:
            report.error("%s: another NPC already uses tile (%d,%d)"
                         % (npc_where, x, y))
        if (x, y) in game_map.exit_tiles:
            report.error("%s: NPC shares a tile with an exit (%d,%d)"
                         % (npc_where, x, y))
        game_map.npc_tiles.add((x, y))

    # ---- triggers --------------------------------------------------------
    triggers = data.get("triggers", [])
    if not isinstance(triggers, list):
        report.error("%s: triggers must be an array" % where)
        triggers = []
    seen_trigger_ids = set()
    for index, trigger in enumerate(triggers):
        trigger_where = "%s: triggers[%d]" % (where, index)
        if not check_keys(trigger, TRIGGER_KEYS, trigger_where, report):
            continue
        trigger_id = trigger.get("id")
        if not as_slug(trigger_id, trigger_where + ".id", report):
            trigger_id = "<invalid>"
        elif trigger_id in seen_trigger_ids:
            report.error("%s: duplicate trigger id %r"
                         % (trigger_where, trigger_id))
        seen_trigger_ids.add(trigger_id)
        mode = trigger.get("mode", "enter")
        if mode not in ("enter", "interact"):
            report.error("%s: mode must be 'enter' or 'interact'" % trigger_where)
        if "once" in trigger and not as_bool(
                trigger["once"], trigger_where + ".once", report):
            pass
        if not isinstance(trigger.get("script"), str) or \
                trigger.get("script") not in script_files:
            report.error("%s: script %r does not exist"
                         % (trigger_where, trigger.get("script")))
        if not as_int(trigger.get("x"), trigger_where + ".x", report):
            continue
        if not as_int(trigger.get("y"), trigger_where + ".y", report):
            continue
        x, y = trigger["x"], trigger["y"]
        if not game_map.in_bounds(x, y):
            report.error("%s: (%d,%d) is outside the map"
                         % (trigger_where, x, y))
            continue
        if not game_map.walkable(x, y):
            report.error("%s: trigger tile (%d,%d) is not walkable"
                         % (trigger_where, x, y))
        if (x, y) in game_map.trigger_tiles:
            report.error("%s: another trigger already uses tile (%d,%d)"
                         % (trigger_where, x, y))
        if (x, y) in game_map.exit_tiles:
            report.error("%s: trigger shares a tile with an exit (%d,%d)"
                         % (trigger_where, x, y))
        if (x, y) in game_map.npc_tiles:
            report.error("%s: trigger shares a tile with an NPC (%d,%d)"
                         % (trigger_where, x, y))
        game_map.trigger_tiles.add((x, y))

    return game_map


# ---------------------------------------------------------------------- WAVs


def wav_problem(data):
    """Return None for a valid PCM WAV, else a short problem description."""
    if len(data) < 44:
        return "file is too short to be a WAV"
    if data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        return "missing RIFF/WAVE header"
    fmt = None
    data_size = None
    position = 12
    while position + 8 <= len(data):
        chunk_id = data[position:position + 4]
        chunk_size = struct.unpack("<I", data[position + 4:position + 8])[0]
        payload = position + 8
        if chunk_id == b"fmt ":
            if chunk_size < 16 or payload + 16 > len(data):
                return "bad fmt chunk"
            fmt = struct.unpack("<HHIIHH", data[payload:payload + 16])
        elif chunk_id == b"data":
            if payload + chunk_size > len(data):
                return "data chunk is truncated"
            data_size = chunk_size
        position = payload + chunk_size + (chunk_size & 1)
    if fmt is None:
        return "missing fmt chunk"
    if data_size is None or data_size == 0:
        return "missing or empty data chunk"
    audio_format, channels, sample_rate, _byte_rate, _align, bits = fmt
    if audio_format != 1:
        return "not PCM (format %d)" % audio_format
    if channels not in (1, 2):
        return "unsupported channel count %d" % channels
    if sample_rate <= 0:
        return "invalid sample rate"
    if bits not in (8, 16):
        return "unsupported sample size %d" % bits
    return None


# ------------------------------------------------------------------ packaging


def discover_files(root, report):
    """Return sorted (arcname, absolute path) pairs for package files."""
    entries = []
    skipped = []
    for directory, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for filename in sorted(filenames):
            absolute = os.path.join(directory, filename)
            relative = os.path.relpath(absolute, root).replace(os.sep, "/")
            if relative == "game.json":
                entries.append((relative, absolute))
                continue
            if relative.startswith(("maps/", "scripts/", "music/")) and \
                    relative.count("/") == 1:
                entries.append((relative, absolute))
                continue
            skipped.append(relative)
    for relative in skipped:
        report.warning("skipping non-package file %r" % relative)
    entries.sort(key=lambda pair: pair[0])
    names = [name for name, _path in entries]
    if len(names) != len(set(names)):
        report.error("duplicate archive entry names found")
    return entries


def validate_package(root, report):
    """Validate a scenario source tree; return (entries, stats) or None."""
    root = os.path.normpath(root)
    entries = discover_files(root, report)
    by_name = {name: path for name, path in entries}

    # ---- manifest --------------------------------------------------------
    manifest_path = by_name.get("game.json")
    if not manifest_path:
        report.error("missing game.json manifest")
        return None, None
    manifest = load_json(manifest_path, report, "game.json")
    if manifest is None:
        return None, None
    if not check_keys(manifest, MANIFEST_KEYS, "game.json", report):
        return None, None
    if manifest.get("format") != 1:
        report.error("game.json: format must be 1")
    as_slug(manifest.get("id"), "game.json.id", report)
    as_text(manifest.get("title"), "game.json.title", report)
    if manifest.get("theme") not in ("dark", "light"):
        report.error("game.json: theme must be 'dark' or 'light'")
    if "subtitle" in manifest:
        as_text(manifest["subtitle"], "game.json.subtitle", report)
    if "author" in manifest:
        as_text(manifest["author"], "game.json.author", report)
    if "version" in manifest:
        as_text(manifest["version"], "game.json.version", report)
    if "description" in manifest:
        as_text(manifest["description"], "game.json.description", report)
    if "credits" in manifest:
        as_text(manifest["credits"], "game.json.credits", report)

    # ---- items -----------------------------------------------------------
    items = {}
    item_list = manifest.get("items", [])
    if not isinstance(item_list, list):
        report.error("game.json: items must be an array")
        item_list = []
    for index, item in enumerate(item_list):
        where = "game.json: items[%d]" % index
        if not check_keys(item, ITEM_KEYS, where, report):
            continue
        item_id = item.get("id")
        if not as_slug(item_id, where + ".id", report):
            continue
        if item_id in items:
            report.error("%s: duplicate item id %r" % (where, item_id))
            continue
        as_text(item.get("name"), where + ".name", report)
        if "glyph" in item and not glyph_width_one(item["glyph"]):
            report.error("%s: glyph %r does not render as one cell"
                         % (where, item.get("glyph")))
        if "description" in item:
            as_text(item["description"], where + ".description", report)
        kind = item.get("kind", "key")
        if kind not in ("heal", "mana", "key"):
            report.error("%s: kind must be heal, mana or key" % where)
        if kind in ("heal", "mana"):
            if not as_int(item.get("amount"), where + ".amount", report,
                          minimum=1):
                report.error("%s: %s items need a positive amount"
                             % (where, kind))
        if "price" in item:
            as_int(item["price"], where + ".price", report, minimum=0)
        items[item_id] = item

    # ---- enemies ---------------------------------------------------------
    enemies = {}
    enemy_list = manifest.get("enemies", [])
    if not isinstance(enemy_list, list):
        report.error("game.json: enemies must be an array")
        enemy_list = []
    for index, enemy in enumerate(enemy_list):
        where = "game.json: enemies[%d]" % index
        if not check_keys(enemy, ENEMY_KEYS, where, report):
            continue
        enemy_id = enemy.get("id")
        if not as_slug(enemy_id, where + ".id", report):
            continue
        if enemy_id in enemies:
            report.error("%s: duplicate enemy id %r" % (where, enemy_id))
            continue
        as_text(enemy.get("name"), where + ".name", report)
        if "glyph" in enemy and not glyph_width_one(enemy["glyph"]):
            report.error("%s: glyph %r does not render as one cell"
                         % (where, enemy.get("glyph")))
        for field in ("hp", "atk", "def"):
            as_int(enemy.get(field), "%s.%s" % (where, field), report,
                   minimum=0)
        for field in ("xp", "gold"):
            if field in enemy:
                as_int(enemy[field], "%s.%s" % (where, field), report,
                       minimum=0)
        drops = enemy.get("drops", [])
        if not isinstance(drops, list):
            report.error("%s: drops must be an array" % where)
            drops = []
        for drop_index, drop in enumerate(drops):
            drop_where = "%s.drops[%d]" % (where, drop_index)
            if not check_keys(drop, DROP_KEYS, drop_where, report):
                continue
            if drop.get("item") not in items:
                report.error("%s: unknown drop item %r"
                             % (drop_where, drop.get("item")))
            chance = drop.get("chance")
            if isinstance(chance, bool) or not isinstance(chance, (int, float)) \
                    or not 0.0 <= float(chance) <= 1.0:
                report.error("%s: chance must be a number in 0..1"
                             % drop_where)
        enemies[enemy_id] = enemy

    # ---- music -----------------------------------------------------------
    music = {}
    music_list = manifest.get("music", {})
    if not isinstance(music_list, dict):
        report.error("game.json: music must be an object")
        music_list = {}
    for name, path in music_list.items():
        where = "game.json: music[%r]" % name
        as_slug(name, where + " name", report)
        if not isinstance(path, str) or not path.startswith("music/") \
                or not path.endswith(".wav"):
            report.error("%s: expected a music/<name>.wav path" % where)
            continue
        if path not in by_name:
            report.error("%s: file %r is missing from the package"
                         % (where, path))
            continue
        problem = wav_problem(open(by_name[path], "rb").read())
        if problem:
            report.error("%s: %r is not a valid PCM WAV: %s"
                         % (where, path, problem))
        music[name] = path

    # ---- permissions -----------------------------------------------------
    permissions = manifest.get("permissions", {})
    if not isinstance(permissions, dict):
        report.error("game.json: permissions must be an object")
        permissions = {}
    check_keys(permissions, PERMISSION_KEYS, "game.json.permissions", report)
    if "exec" in permissions and not isinstance(permissions["exec"], bool):
        report.error("game.json.permissions.exec must be true/false")
    if "files" in permissions and permissions["files"] not in (
            "none", "read", "write"):
        report.error("game.json.permissions.files must be none, read or write")

    # ---- player ----------------------------------------------------------
    player = manifest.get("player")
    if check_keys(player, PLAYER_KEYS, "game.json.player", report):
        as_text(player.get("name"), "game.json.player.name", report)
        if "glyph" in player and not glyph_width_one(player["glyph"]):
            report.error("game.json.player.glyph does not render as one cell")
        for field in ("level", "hp", "mp", "atk", "def", "gold", "xp"):
            if field in player:
                as_int(player[field], "game.json.player." + field, report,
                       minimum=0)
        player_items = player.get("items", {})
        if not isinstance(player_items, dict):
            report.error("game.json.player.items must be an object")
        else:
            for item_id, count in player_items.items():
                if item_id not in items:
                    report.error("game.json.player.items: unknown item %r"
                                 % item_id)
                as_int(count, "game.json.player.items[%r]" % item_id, report,
                       minimum=0)

    # ---- script files discovered early (maps reference them) -------------
    script_files = {name for name in by_name if name.startswith("scripts/")
                    and name.endswith(".gfs")}

    # ---- maps ------------------------------------------------------------
    maps = {}
    map_entries = [(name, path) for name, path in entries
                   if name.startswith("maps/") and name.endswith(".json")]
    for name, path in map_entries:
        map_id = os.path.basename(name)[:-len(".json")]
        if not SLUG_RE.match(map_id):
            report.error("%s: map file name must be a slug" % name)
            continue
        if map_id in maps:
            report.error("%s: duplicate map id %r" % (name, map_id))
            continue
        map_data = load_json(path, report, name)
        if map_data is None:
            continue
        game_map = parse_map(map_id, map_data, name, script_files, music, report)
        if game_map is not None:
            maps[map_id] = game_map
    if not maps:
        report.error("package contains no usable maps")

    # ---- start -----------------------------------------------------------
    start = manifest.get("start")
    start_map = None
    if check_keys(start, START_KEYS, "game.json.start", report):
        map_id = start.get("map")
        if map_id not in maps:
            report.error("game.json.start: unknown map %r" % (map_id,))
        else:
            start_map = maps[map_id]
        as_int(start.get("x"), "game.json.start.x", report)
        as_int(start.get("y"), "game.json.start.y", report)
        if "facing" in start and start["facing"] not in FACINGS:
            report.error("game.json.start: bad facing %r" % start["facing"])
        if start_map is not None and isinstance(start.get("x"), int) \
                and isinstance(start.get("y"), int):
            sx, sy = start["x"], start["y"]
            if not start_map.in_bounds(sx, sy):
                report.error("game.json.start: (%d,%d) outside map %r"
                             % (sx, sy, map_id))
            elif not start_map.walkable(sx, sy):
                report.error("game.json.start: start tile (%d,%d) is solid"
                             % (sx, sy))
            elif (sx, sy) in start_map.npc_tiles:
                report.error("game.json.start: start tile (%d,%d) holds an NPC"
                             % (sx, sy))

    # ---- exit targets ----------------------------------------------------
    for game_map in maps.values():
        for exit_data in game_map.data.get("exits", []) or []:
            if not isinstance(exit_data, dict):
                continue
            target_id = exit_data.get("to")
            if target_id not in maps:
                report.error("%s: exit target map %r does not exist"
                             % (game_map.arcname, target_id))
                continue
            target_map = maps[target_id]
            tx = exit_data.get("tx")
            ty = exit_data.get("ty")
            if isinstance(tx, int) and isinstance(ty, int):
                if not target_map.in_bounds(tx, ty):
                    report.error("%s: exit target (%d,%d) outside map %r"
                                 % (game_map.arcname, tx, ty, target_id))
                elif not target_map.walkable(tx, ty):
                    report.error("%s: exit target tile (%d,%d) in %r is solid"
                                 % (game_map.arcname, tx, ty, target_id))
                elif (tx, ty) in target_map.npc_tiles:
                    report.warning(
                        "%s: exit target tile (%d,%d) in %r holds an NPC"
                        % (game_map.arcname, tx, ty, target_id))

    # ---- scripts ---------------------------------------------------------
    ctx = {
        "items": set(items),
        "enemies": set(enemies),
        "music": set(music),
        "maps": set(maps),
    }
    scripts = {}
    for name in sorted(script_files):
        text = load_text(by_name[name], report, name)
        if text is not None:
            scripts[name] = parse_script(name, text, ctx, report)

    for info in scripts.values():
        for target, where in info["jumps"]:
            if target not in info["labels"]:
                report.error("%s: jump to unknown label %r" % (where, target))
        for target, where in info["calls"]:
            if target not in script_files:
                report.error("%s: call to missing script %r" % (where, target))
        for warp_map, warp_x, warp_y, where in info["warps"]:
            if warp_map in maps and not maps[warp_map].in_bounds(warp_x, warp_y):
                report.error("%s: warp target (%d,%d) outside map %r"
                             % (where, warp_x, warp_y, warp_map))

    # ---- dangerous permission requirements --------------------------------
    for info in scripts.values():
        if info["uses_exec"] and not permissions.get("exec"):
            report.error("%s uses exec but game.json does not declare "
                         "permissions.exec" % info["name"])
        files_permission = permissions.get("files", "none")
        if info["uses_read"] and files_permission not in ("read", "write"):
            report.error("%s uses read_file but permissions.files is %r"
                         % (info["name"], files_permission))
        if info["uses_write"] and files_permission != "write":
            report.error("%s uses write_file but permissions.files is %r"
                         % (info["name"], files_permission))

    # ---- reachability warnings -------------------------------------------
    start_position = None
    if start_map is not None and isinstance(start.get("x"), int) \
            and isinstance(start.get("y"), int) \
            and start_map.in_bounds(start["x"], start["y"]):
        start_position = (start_map.id, start["x"], start["y"])
    check_reachability(maps, scripts, start_position, report)

    return entries, {"manifest": manifest, "maps": maps, "scripts": scripts,
                     "music": music, "items": items, "enemies": enemies,
                     "start_map": start_map}


def check_reachability(maps, scripts, start_position, report):
    """Warn about NPCs/triggers/exits that no arrival tile can reach.

    Arrival tiles are the manifest start position, every exit target and every
    script ``warp`` destination (assuming all gates are open).  This is only a
    warning-level heuristic, but it catches maps whose quest path is cut off.
    """
    arrivals = {map_id: set() for map_id in maps}
    if start_position is not None:
        arrivals[start_position[0]].add((start_position[1], start_position[2]))
    for map_id, game_map in maps.items():
        for exit_data in game_map.data.get("exits", []) or []:
            if not isinstance(exit_data, dict):
                continue
            if exit_data.get("to") in arrivals and \
                    isinstance(exit_data.get("tx"), int) and \
                    isinstance(exit_data.get("ty"), int):
                arrivals[exit_data["to"]].add(
                    (exit_data["tx"], exit_data["ty"]))
    for info in scripts.values():
        for map_id, x, y, _where in info["warps"]:
            if map_id in arrivals:
                arrivals[map_id].add((x, y))

    for map_id, game_map in maps.items():
        reachable = set()
        stack = [(x, y) for x, y in arrivals[map_id]
                 if game_map.walkable(x, y)]
        while stack:
            tile = stack.pop()
            if tile in reachable:
                continue
            reachable.add(tile)
            for neighbour in game_map.neighbours(*tile):
                if neighbour not in reachable and game_map.walkable(*neighbour):
                    stack.append(neighbour)
        if not reachable:
            continue
        for exit_data in game_map.data.get("exits", []) or []:
            if not isinstance(exit_data, dict):
                continue
            x, y = exit_data.get("x"), exit_data.get("y")
            if isinstance(x, int) and isinstance(y, int) and \
                    (x, y) not in reachable:
                report.warning("%s: exit at (%d,%d) is unreachable"
                               % (game_map.arcname, x, y))
        for npc in game_map.data.get("npcs", []) or []:
            if not isinstance(npc, dict):
                continue
            x, y = npc.get("x"), npc.get("y")
            if isinstance(x, int) and isinstance(y, int) and not any(
                    neighbour in reachable for neighbour in game_map.neighbours(x, y)):
                report.warning("%s: NPC %r at (%d,%d) has no reachable "
                               "neighbour" % (game_map.arcname, npc.get("id"),
                                              x, y))
        for trigger in game_map.data.get("triggers", []) or []:
            if not isinstance(trigger, dict):
                continue
            x, y = trigger.get("x"), trigger.get("y")
            if isinstance(x, int) and isinstance(y, int) and \
                    (x, y) not in reachable:
                report.warning("%s: trigger %r at (%d,%d) is unreachable"
                               % (game_map.arcname, trigger.get("id"), x, y))


# --------------------------------------------------------------------- output


def pack_archive(root, entries, report):
    root = os.path.normpath(root)
    output = os.path.abspath(root + ".zip")
    temporary = output + ".tmp"

    payload = []
    for arcname, path in entries:
        try:
            data = open(path, "rb").read()
        except OSError as exc:
            report.error("%s: cannot read: %s" % (arcname, exc))
            return None
        if arcname.endswith(".wav"):
            problem = wav_problem(data)
            if problem:
                report.error("%s: invalid PCM WAV: %s" % (arcname, problem))
                return None
            if not (264600 <= len(data) <= 22050 * 2 * 10 + 44):
                report.warning("%s: WAV length is outside a typical 6-10 s "
                               "loop" % arcname)
        payload.append((arcname, data))

    try:
        with zipfile.ZipFile(temporary, "w", compression=COMPRESSION) as archive:
            for arcname, data in sorted(payload, key=lambda pair: pair[0]):
                info = zipfile.ZipInfo(arcname, date_time=ZIP_TIMESTAMP)
                info.compress_type = COMPRESSION
                info.create_system = 3          # Unix for stable attributes
                info.external_attr = 0o644 << 16
                archive.writestr(info, data)
    except OSError as exc:
        report.error("cannot write %s: %s" % (output, exc))
        try:
            os.remove(temporary)
        except OSError:
            pass
        return None

    os.replace(temporary, output)
    return output


def print_summary(output, report):
    print("Packed %s" % os.path.relpath(output).replace(os.sep, "/"))
    total_raw = 0
    total_zip = 0
    with zipfile.ZipFile(output) as archive:
        infos = sorted(archive.infolist(), key=lambda info: info.filename)
        for info in infos:
            total_raw += info.file_size
            total_zip += info.compress_size
            ratio = (100.0 * info.compress_size / info.file_size
                     if info.file_size else 100.0)
            print("  %-28s %9d B -> %8d B (%5.1f%%)"
                  % (info.filename, info.file_size, info.compress_size, ratio))
        print("  %d files, %d B -> %d B (%.1f%% of original)"
              % (len(infos), total_raw, total_zip,
                 100.0 * total_zip / total_raw if total_raw else 100.0))
        print("  archive: %d B" % os.path.getsize(output))


def pack_one(root, report):
    root = os.path.normpath(root)
    if not os.path.isdir(root):
        report.error("%s: not a directory" % root)
        return False
    entries, stats = validate_package(root, report)
    if report.errors:
        return False
    if entries is None or stats is None:
        return False
    output = pack_archive(root, entries, report)
    return output is not None


def main(argv):
    if not argv or argv in (["-h"], ["--help"]):
        print(__doc__.strip())
        return 0 if argv else 2

    overall_errors = 0
    for root in argv:
        report = Report()
        print("== validating %s" % os.path.normpath(root).replace(os.sep, "/"))
        ok = pack_one(root, report)
        for warning in report.warnings:
            print("  WARNING: " + warning)
        for error in report.errors:
            print("  ERROR:   " + error)
        if report.errors:
            overall_errors += len(report.errors)
            print("  -> FAILED, %d error(s); no archive written"
                  % len(report.errors))
            continue
        if not ok:
            overall_errors += 1
            continue
        output = os.path.abspath(os.path.normpath(root) + ".zip")
        print_summary(output, report)
    return 1 if overall_errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
