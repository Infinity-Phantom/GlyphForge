// GlyphForge - in-app scenario authoring mode ("Studio").
//
// The implementation is deliberately self-contained: it only depends on the
// public core/game/ui headers (json DOM, UTF-8 helpers, zip_writer, content
// packager and script compiler) plus gf::Canvas for drawing. It has no
// terminal I/O of its own; the host drives it with KeyEvent/MouseEvent values.

#include "studio.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/json.hpp"
#include "core/lang.hpp"
#include "core/utf8.hpp"
#include "core/zip_writer.hpp"
#include "game/content.hpp"
#include "game/script.hpp"

namespace gf::game {

namespace {

using json::Value;

constexpr int kMinWidth = 80;
constexpr int kMinHeight = 24;
constexpr int kMaxTextInput = 320;   // code points in the single-line editor
constexpr int kMaxPathText = 240;
constexpr std::size_t kScriptPageStep = 10;

// Style construction helper: Style has optional fg/bg members, so aggregate
// initialization would trigger -Wmissing-field-initializers.
Style ink_style(bool ink, bool bold = false) {
    Style style;
    style.ink = ink;
    style.bold = bold;
    return style;
}

// ---------------------------------------------------------------------------
// Small filesystem / text helpers
// ---------------------------------------------------------------------------

std::string path_text(const std::filesystem::path& path) {
    return path.generic_string();
}

bool is_blank(std::string_view text) {
    for (const char ch : text) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            return false;
        }
    }
    return true;
}

std::string trim_copy(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t' ||
                           text[begin] == '\r' || text[begin] == '\n')) {
        ++begin;
    }
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' ||
                           text[end - 1] == '\r' || text[end - 1] == '\n')) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

bool valid_project_slug(std::string_view text) {
    if (text.empty() || text.size() > 64) {
        return false;
    }
    for (const char ch : text) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                        ch == '_' || ch == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::optional<std::string> read_text_file(const std::filesystem::path& path,
                                          std::string* error) {
    std::error_code code;
    if (!std::filesystem::is_regular_file(path, code)) {
        if (error) {
            *error = tr("studio.error.file_not_found");
        }
        return std::nullopt;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        if (error) {
            *error = tr("studio.error.cannot_open");
        }
        return std::nullopt;
    }
    std::string text((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
    if (!input.eof() && input.fail()) {
        if (error) {
            *error = tr("studio.error.cannot_read");
        }
        return std::nullopt;
    }
    return text;
}

bool write_text_file(const std::filesystem::path& path, std::string_view text,
                     std::string* error) {
    std::error_code code;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), code);
        if (code) {
            if (error) {
                *error = trf("studio.error.cannot_create_dir",
                             code.message());
            }
            return false;
        }
    }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        if (error) {
            *error = tr("studio.error.cannot_open_write");
        }
        return false;
    }
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    output.flush();
    if (!output) {
        if (error) {
            *error = tr("studio.error.cannot_write");
        }
        return false;
    }
    return true;
}

std::vector<std::string> split_lines(std::string_view text) {
    std::vector<std::string> lines;
    std::string current;
    for (const char ch : text) {
        if (ch == '\n') {
            if (!current.empty() && current.back() == '\r') {
                current.pop_back();
            }
            lines.push_back(std::move(current));
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    if (!current.empty()) {
        lines.push_back(std::move(current));
    } else if (lines.empty()) {
        lines.emplace_back();
    }
    // A trailing newline is a line terminator, not an extra empty line.
    if (text.size() >= 1 && text.back() == '\n' && !lines.empty() &&
        lines.back().empty()) {
        // Keep a genuinely empty final line only when the file is a blank line.
    }
    if (!text.empty() && text.back() == '\n' && lines.size() > 1 &&
        lines.back().empty()) {
        lines.pop_back();
    }
    if (lines.empty()) {
        lines.emplace_back();
    }
    return lines;
}

std::string join_lines(const std::vector<std::string>& lines) {
    std::string text;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (index != 0) {
            text.push_back('\n');
        }
        text += lines[index];
    }
    text.push_back('\n');
    return text;
}

std::vector<std::string> split_csv(std::string_view text) {
    std::vector<std::string> result;
    std::string current;
    for (const char ch : text) {
        if (ch == ',' || ch == '\n') {
            const std::string item = trim_copy(current);
            if (!item.empty()) {
                result.push_back(item);
            }
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    const std::string item = trim_copy(current);
    if (!item.empty()) {
        result.push_back(item);
    }
    return result;
}

std::string join_csv(const std::vector<std::string>& values) {
    std::string text;
    for (std::size_t index = 0; index < values.size(); ++index) {
        if (index != 0) {
            text += ", ";
        }
        text += values[index];
    }
    return text;
}

std::vector<std::byte> bytes_of(std::string_view text) {
    std::vector<std::byte> bytes(text.size());
    if (!bytes.empty()) {
        std::memcpy(bytes.data(), text.data(), bytes.size());
    }
    return bytes;
}

std::string native_path_for_message(const std::filesystem::path& path) {
    return path.string();
}

// ---------------------------------------------------------------------------
// JSON DOM helpers
// ---------------------------------------------------------------------------

Value* find_member(Value& object, std::string_view key) {
    if (!object.is_object()) {
        return nullptr;
    }
    for (auto& [name, value] : object.object_items()) {
        if (name == key) {
            return &value;
        }
    }
    return nullptr;
}

const Value* find_member(const Value& object, std::string_view key) {
    if (!object.is_object()) {
        return nullptr;
    }
    for (const auto& [name, value] : object.object_items()) {
        if (name == key) {
            return &value;
        }
    }
    return nullptr;
}

std::vector<std::string_view> split_path(std::string_view path) {
    std::vector<std::string_view> parts;
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t dot = path.find('.', begin);
        const std::size_t end = dot == std::string_view::npos ? path.size() : dot;
        if (end > begin) {
            parts.push_back(path.substr(begin, end - begin));
        }
        if (dot == std::string_view::npos) {
            break;
        }
        begin = dot + 1;
    }
    return parts;
}

const Value* find_path(const Value& root, std::string_view path) {
    const Value* node = &root;
    for (const std::string_view part : split_path(path)) {
        node = find_member(*node, part);
        if (!node) {
            return nullptr;
        }
    }
    return node;
}

Value* ensure_path(Value& root, std::string_view path) {
    Value* node = &root;
    for (const std::string_view part : split_path(path)) {
        if (!node->is_object()) {
            *node = Value::make_object();
        }
        Value* child = find_member(*node, part);
        if (!child) {
            node->set(std::string(part), Value::make_object());
            child = find_member(*node, part);
            if (!child) {
                return nullptr;
            }
        }
        node = child;
    }
    return node;
}

std::string dom_string(const Value& root, std::string_view path,
                       std::string fallback = {}) {
    const Value* found = find_path(root, path);
    if (!found || !found->is_string()) {
        return fallback;
    }
    return std::string(found->as_string());
}

std::int64_t dom_int(const Value& root, std::string_view path,
                     std::int64_t fallback = 0) {
    const Value* found = find_path(root, path);
    if (!found || !found->is_number()) {
        return fallback;
    }
    return found->as_int(fallback);
}

bool dom_bool(const Value& root, std::string_view path, bool fallback = false) {
    const Value* found = find_path(root, path);
    if (!found || !found->is_bool()) {
        return fallback;
    }
    return found->as_bool(fallback);
}

std::vector<std::string> dom_string_list(const Value& root,
                                         std::string_view path) {
    std::vector<std::string> result;
    const Value* found = find_path(root, path);
    if (!found || !found->is_array()) {
        return result;
    }
    for (const Value& item : found->array_items()) {
        if (item.is_string() && !item.as_string().empty()) {
            result.emplace_back(item.as_string());
        }
    }
    return result;
}

void dom_set_string(Value& root, std::string_view path, std::string value) {
    if (Value* target = ensure_path(root, path)) {
        *target = Value::make_string(std::move(value));
    }
}

void dom_set_int(Value& root, std::string_view path, std::int64_t value) {
    if (Value* target = ensure_path(root, path)) {
        *target = Value::make_number(value);
    }
}

void dom_set_bool(Value& root, std::string_view path, bool value) {
    if (Value* target = ensure_path(root, path)) {
        *target = Value::make_bool(value);
    }
}

void dom_set_string_list(Value& root, std::string_view path,
                         const std::vector<std::string>& values) {
    if (Value* target = ensure_path(root, path)) {
        Value array = Value::make_array();
        for (const std::string& value : values) {
            array.push(Value::make_string(value));
        }
        *target = std::move(array);
    }
}

Value* ensure_array_member(Value& object, std::string_view key) {
    if (!object.is_object()) {
        object = Value::make_object();
    }
    Value* found = find_member(object, key);
    if (found && found->is_array()) {
        return found;
    }
    object.set(std::string(key), Value::make_array());
    return find_member(object, key);
}

// ---------------------------------------------------------------------------
// Editor data model
// ---------------------------------------------------------------------------

enum class FieldKind { Text, Int, Bool, Enum, StringList, Heading };

struct FormField {
    std::string label;
    std::string path; // dot path relative to the form root, empty for headings
    FieldKind kind = FieldKind::Text;
    int min_value = 0;
    int max_value = 9999999;
    std::vector<std::string> choices;
};

FormField heading_field(std::string label) {
    FormField field;
    field.label = std::move(label);
    field.kind = FieldKind::Heading;
    return field;
}

FormField text_field(std::string label, std::string path) {
    FormField field;
    field.label = std::move(label);
    field.path = std::move(path);
    field.kind = FieldKind::Text;
    return field;
}

FormField int_field(std::string label, std::string path, int minimum,
                    int maximum) {
    FormField field;
    field.label = std::move(label);
    field.path = std::move(path);
    field.kind = FieldKind::Int;
    field.min_value = minimum;
    field.max_value = maximum;
    return field;
}

FormField bool_field(std::string label, std::string path) {
    FormField field;
    field.label = std::move(label);
    field.path = std::move(path);
    field.kind = FieldKind::Bool;
    return field;
}

FormField enum_field(std::string label, std::string path,
                     std::vector<std::string> choices) {
    FormField field;
    field.label = std::move(label);
    field.path = std::move(path);
    field.kind = FieldKind::Enum;
    field.choices = std::move(choices);
    return field;
}

FormField list_field(std::string label, std::string path) {
    FormField field;
    field.label = std::move(label);
    field.path = std::move(path);
    field.kind = FieldKind::StringList;
    return field;
}

struct TileInfo {
    std::string glyph;
    bool solid = false;
    std::string name;
};

struct MapFile {
    std::filesystem::path file;
    std::string relative; // package path, e.g. "maps/start.json"
    std::string id;
    std::string name;
    Value doc;
    std::vector<std::u32string> rows;
    std::map<char32_t, TileInfo> legend;
    std::vector<char32_t> legend_keys;
    bool dirty = false;
    bool valid = true;
    std::string error;

    int width() const {
        return rows.empty() ? 0 : static_cast<int>(rows.front().size());
    }
    int height() const { return static_cast<int>(rows.size()); }
};

struct ScriptFile {
    std::filesystem::path file;
    std::string relative; // e.g. "scripts/intro.gfs"
    std::string name;
    std::vector<std::string> lines;
    bool dirty = false;
};

struct ProjectEntry {
    std::filesystem::path dir;
    std::string id;
    std::string title;
    bool valid = true;
};

struct HitBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    std::string action;
    int a = 0;
    int b = 0;
};

enum class Screen {
    ProjectList,
    Overview,
    Form,
    DataList,
    EntryList,
    MapList,
    MapEditor,
    ScriptList,
    ScriptEditor
};

enum class FormSource { None, Manifest, Entry, MapEntity };

struct FormState {
    FormSource source = FormSource::None;
    std::vector<FormField> fields;
    std::string title;
    int category = -1;
    int entry = -1;
    int map = -1;
    int entity_kind = -1; // 0 npc, 1 trigger, 2 exit
    int entity = -1;
    int selected = 0;
    int scroll = 0;
};

enum class ModalKind { None, TextInput, Choice, Errors, Help };

struct Modal {
    ModalKind kind = ModalKind::None;
    std::string title;
    std::string prompt;
    std::string action;
    std::string hint;
    int a = 0;
    int b = 0;
    std::u32string text;
    std::size_t cursor = 0;
    std::vector<std::string> choices;
    int choice = 0;
    std::vector<std::string> lines;
    int scroll = 0;
};

struct CategoryDef {
    std::string label;    // "Items"
    std::string singular; // "item"
    std::string list_key; // "items"
    std::vector<FormField> fields;
    Value (*make_default)(const Value& manifest, int ordinal) = nullptr;
};

// Default entries for the data list editors. Every default is a valid object
// skeleton that validation can refine as the author edits it.
Value make_item_default(const Value&, int ordinal) {
    Value item = Value::make_object();
    const std::string id = std::format("new_item_{}", ordinal);
    item.set("id", Value::make_string(id));
    item.set("name", Value::make_string("New Item"));
    item.set("glyph", Value::make_string("!"));
    item.set("kind", Value::make_string("key"));
    item.set("description", Value::make_string(""));
    return item;
}

std::string first_enemy_id(const Value& manifest) {
    const Value* enemies = find_member(manifest, "enemies");
    if (enemies && enemies->is_array()) {
        for (const Value& enemy : enemies->array_items()) {
            if (enemy.is_object()) {
                const Value* id = find_member(enemy, "id");
                if (id && id->is_string() && !id->as_string().empty()) {
                    return std::string(id->as_string());
                }
            }
        }
    }
    return {};
}

std::string first_class_id(const Value& manifest) {
    const Value* classes = find_member(manifest, "classes");
    if (classes && classes->is_array()) {
        for (const Value& cls : classes->array_items()) {
            if (cls.is_object()) {
                const Value* id = find_member(cls, "id");
                if (id && id->is_string() && !id->as_string().empty()) {
                    return std::string(id->as_string());
                }
            }
        }
    }
    return {};
}

Value make_enemy_default(const Value&, int ordinal) {
    Value enemy = Value::make_object();
    enemy.set("id", Value::make_string(std::format("new_enemy_{}", ordinal)));
    enemy.set("name", Value::make_string("New Enemy"));
    enemy.set("glyph", Value::make_string("?"));
    enemy.set("hp", Value::make_number(10));
    enemy.set("atk", Value::make_number(3));
    enemy.set("def", Value::make_number(1));
    return enemy;
}

Value make_class_default(const Value&, int ordinal) {
    Value cls = Value::make_object();
    cls.set("id", Value::make_string(std::format("new_class_{}", ordinal)));
    cls.set("name", Value::make_string("New Class"));
    cls.set("glyph", Value::make_string("?"));
    cls.set("growth_hp", Value::make_number(8));
    cls.set("growth_mp", Value::make_number(4));
    cls.set("growth_atk", Value::make_number(2));
    cls.set("growth_def", Value::make_number(1));
    return cls;
}

Value make_skill_default(const Value&, int ordinal) {
    Value skill = Value::make_object();
    skill.set("id", Value::make_string(std::format("new_skill_{}", ordinal)));
    skill.set("name", Value::make_string("New Skill"));
    skill.set("glyph", Value::make_string("*"));
    skill.set("kind", Value::make_string("active"));
    skill.set("target", Value::make_string("enemy"));
    skill.set("shape", Value::make_string("single"));
    skill.set("range", Value::make_number(1));
    skill.set("power", Value::make_number(5));
    skill.set("cost", Value::make_number(1));
    return skill;
}

Value make_achievement_default(const Value&, int ordinal) {
    Value achievement = Value::make_object();
    achievement.set("id", Value::make_string(std::format(
                               "new_achievement_{}", ordinal)));
    achievement.set("name", Value::make_string("New Achievement"));
    achievement.set("glyph", Value::make_string("*"));
    achievement.set("parent", Value::make_string(""));
    achievement.set("hidden", Value::make_bool(false));
    return achievement;
}

Value make_actor_default(const Value& manifest, int ordinal) {
    Value actor = Value::make_object();
    actor.set("id", Value::make_string(std::format("new_actor_{}", ordinal)));
    actor.set("name", Value::make_string("New Actor"));
    actor.set("glyph", Value::make_string("?"));
    actor.set("level", Value::make_number(1));
    actor.set("hp", Value::make_number(30));
    actor.set("atk", Value::make_number(4));
    actor.set("def", Value::make_number(2));
    actor.set("speed", Value::make_number(5));
    const std::string cls = first_class_id(manifest);
    if (!cls.empty()) {
        actor.set("class", Value::make_string(cls));
    }
    return actor;
}

Value make_encounter_default(const Value& manifest, int ordinal) {
    Value encounter = Value::make_object();
    encounter.set("id", Value::make_string(
                            std::format("new_encounter_{}", ordinal)));
    encounter.set("name", Value::make_string("New Encounter"));
    Value enemies = Value::make_array();
    const std::string enemy = first_enemy_id(manifest);
    if (!enemy.empty()) {
        enemies.push(Value::make_string(enemy));
    }
    encounter.set("enemies", std::move(enemies));
    return encounter;
}

std::vector<FormField> item_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        text_field(tr("studio.field.description"), "description"),
        heading_field(tr("studio.field.type")),
        enum_field(tr("studio.field.kind"), "kind",
                   {"heal", "mana", "key", "weapon", "armor", "accessory"}),
        int_field(tr("studio.field.amount"), "amount", 0, 9999),
        int_field(tr("studio.field.price"), "price", 0, 9999999),
        heading_field(tr("studio.field.equipment_bonuses")),
        int_field(tr("studio.field.bonus_hp"), "bonus_hp", -999, 9999),
        int_field(tr("studio.field.bonus_mp"), "bonus_mp", -999, 9999),
        int_field(tr("studio.field.bonus_atk"), "bonus_atk", -999, 9999),
        int_field(tr("studio.field.bonus_def"), "bonus_def", -999, 9999),
        int_field(tr("studio.field.bonus_speed"), "bonus_speed", -99, 999),
        list_field(tr("studio.field.granted_skills"), "skills"),
    };
}

std::vector<FormField> enemy_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        heading_field(tr("studio.field.combat")),
        int_field(tr("studio.field.hp"), "hp", 1, 999999),
        int_field(tr("studio.field.mp"), "mp", 0, 9999),
        int_field(tr("studio.field.atk"), "atk", 0, 99999),
        int_field(tr("studio.field.def"), "def", 0, 99999),
        int_field(tr("studio.field.speed"), "speed", 0, 999),
        int_field(tr("studio.field.move"), "move", 0, 20),
        int_field(tr("studio.field.range"), "range", 1, 20),
        int_field(tr("studio.field.xp"), "xp", 0, 9999999),
        int_field(tr("studio.field.gold"), "gold", 0, 9999999),
        list_field(tr("studio.field.skills"), "skills"),
    };
}

std::vector<FormField> class_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        text_field(tr("studio.field.description"), "description"),
        heading_field(tr("studio.field.class_bonuses")),
        int_field(tr("studio.field.bonus_hp"), "bonus_hp", -999, 9999),
        int_field(tr("studio.field.bonus_mp"), "bonus_mp", -999, 9999),
        int_field(tr("studio.field.bonus_atk"), "bonus_atk", -999, 9999),
        int_field(tr("studio.field.bonus_def"), "bonus_def", -999, 9999),
        int_field(tr("studio.field.bonus_speed"), "bonus_speed", -99, 999),
        heading_field(tr("studio.field.growth")),
        int_field(tr("studio.field.growth_hp"), "growth_hp", 0, 999),
        int_field(tr("studio.field.growth_mp"), "growth_mp", 0, 999),
        int_field(tr("studio.field.growth_atk"), "growth_atk", 0, 999),
        int_field(tr("studio.field.growth_def"), "growth_def", 0, 999),
        int_field(tr("studio.field.growth_speed"), "growth_speed", 0, 99),
        heading_field(tr("studio.field.battle_profile")),
        int_field(tr("studio.field.move"), "move", 1, 20),
        int_field(tr("studio.field.range"), "range", 1, 20),
        list_field(tr("studio.field.starting_skills"), "skills"),
    };
}

std::vector<FormField> skill_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        text_field(tr("studio.field.description"), "description"),
        heading_field(tr("studio.field.behaviour")),
        enum_field(tr("studio.field.kind"), "kind", {"active", "passive"}),
        enum_field(tr("studio.field.target"), "target", {"enemy", "ally", "self", "tile"}),
        enum_field(tr("studio.field.shape"), "shape", {"single", "radius", "line", "cross"}),
        int_field(tr("studio.field.range"), "range", 1, 20),
        int_field(tr("studio.field.area"), "area", 0, 5),
        int_field(tr("studio.field.power"), "power", -999, 9999),
        int_field(tr("studio.field.mp_cost"), "mp", 0, 9999),
        int_field(tr("studio.field.cooldown"), "cooldown", 0, 99),
        heading_field(tr("studio.field.skill_tree")),
        int_field(tr("studio.field.required_level"), "level", 1, 99),
        int_field(tr("studio.field.skill_cost"), "cost", 1, 99),
        list_field(tr("studio.field.requires"), "requires"),
        heading_field(tr("studio.field.passive_bonuses")),
        int_field(tr("studio.field.bonus_hp"), "bonus_hp", -999, 9999),
        int_field(tr("studio.field.bonus_mp"), "bonus_mp", -999, 9999),
        int_field(tr("studio.field.bonus_atk"), "bonus_atk", -999, 9999),
        int_field(tr("studio.field.bonus_def"), "bonus_def", -999, 9999),
        int_field(tr("studio.field.bonus_speed"), "bonus_speed", -99, 999),
    };
}

std::vector<FormField> achievement_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        text_field(tr("studio.field.description"), "description"),
        heading_field(tr("studio.field.tree")),
        text_field(tr("studio.field.parent"), "parent"),
        bool_field(tr("studio.field.hidden"), "hidden"),
    };
}

std::vector<FormField> actor_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.glyph"), "glyph"),
        text_field(tr("studio.field.color"), "color"),
        text_field(tr("studio.field.class_id"), "class"),
        text_field(tr("studio.field.description"), "description"),
        heading_field(tr("studio.field.stats")),
        int_field(tr("studio.field.level"), "level", 1, 99),
        int_field(tr("studio.field.hp"), "hp", 1, 9999),
        int_field(tr("studio.field.mp"), "mp", 0, 9999),
        int_field(tr("studio.field.atk"), "atk", 0, 9999),
        int_field(tr("studio.field.def"), "def", 0, 9999),
        int_field(tr("studio.field.speed"), "speed", 0, 999),
        list_field(tr("studio.field.skills"), "skills"),
    };
}

std::vector<FormField> encounter_fields() {
    return {
        heading_field(tr("studio.field.identity")),
        text_field(tr("studio.field.id"), "id"),
        text_field(tr("studio.field.name"), "name"),
        text_field(tr("studio.field.music"), "music"),
        heading_field(tr("studio.field.battle_setup")),
        list_field(tr("studio.field.enemies"), "enemies"),
        list_field(tr("studio.field.allies"), "allies"),
        bool_field(tr("studio.field.can_flee"), "can_flee"),
        int_field(tr("studio.field.escape_distance"), "escape_distance", 1, 30),
        list_field(tr("studio.field.terrain"),
                   "terrain"),
    };
}

std::vector<FormField> manifest_fields() {
    return {
        heading_field(tr("studio.field.metadata")),
        text_field(tr("studio.field.title"), "title"),
        text_field(tr("studio.field.subtitle"), "subtitle"),
        text_field(tr("studio.field.author"), "author"),
        text_field(tr("studio.field.version"), "version"),
        text_field(tr("studio.field.description"), "description"),
        text_field(tr("studio.field.credits"), "credits"),
        text_field(tr("studio.field.language"), "language"),
        enum_field(tr("studio.field.theme"), "theme", {"dark", "light"}),
        heading_field(tr("studio.field.start_position")),
        text_field(tr("studio.field.start_map"), "start.map"),
        int_field(tr("studio.field.start_x"), "start.x", 0, 255),
        int_field(tr("studio.field.start_y"), "start.y", 0, 255),
        enum_field(tr("studio.field.facing"), "start.facing", {"down", "up", "left", "right"}),
        heading_field(tr("studio.field.player")),
        text_field(tr("studio.field.name"), "player.name"),
        text_field(tr("studio.field.glyph"), "player.glyph"),
        int_field(tr("studio.field.level"), "player.level", 1, 999),
        int_field(tr("studio.field.hp"), "player.hp", 1, 9999),
        int_field(tr("studio.field.mp"), "player.mp", 0, 9999),
        int_field(tr("studio.field.atk"), "player.atk", 0, 9999),
        int_field(tr("studio.field.def"), "player.def", 0, 9999),
        int_field(tr("studio.field.gold"), "player.gold", 0, 9999999),
        int_field(tr("studio.field.xp"), "player.xp", 0, 9999999),
        int_field("Speed", "player.speed", 0, 999),
        text_field(tr("studio.field.class_id"), "player.class"),
        int_field(tr("studio.field.skill_points"), "player.skill_points", 0, 9999),
        list_field(tr("studio.field.starting_skills"), "player.skills"),
        heading_field(tr("studio.field.permissions")),
        bool_field(tr("studio.field.allow_exec"), "permissions.exec"),
        enum_field(tr("studio.field.file_access"), "permissions.files", {"none", "read", "write"}),
    };
}

std::vector<FormField> entity_fields(int kind) {
    if (kind == 0) { // npc
        return {
            heading_field(tr("studio.entity.npc")),
            text_field(tr("studio.field.id"), "id"),
            text_field(tr("studio.field.name"), "name"),
            text_field(tr("studio.field.glyph"), "glyph"),
            text_field(tr("studio.field.color"), "color"),
            int_field(tr("studio.field.x"), "x", 0, 255),
            int_field(tr("studio.field.y"), "y", 0, 255),
            enum_field(tr("studio.field.facing"), "facing", {"down", "up", "left", "right"}),
            bool_field(tr("studio.field.solid"), "solid"),
            text_field(tr("studio.field.script"), "script"),
        };
    }
    if (kind == 1) { // trigger
        return {
            heading_field(tr("studio.entity.trigger")),
            text_field(tr("studio.field.id"), "id"),
            int_field(tr("studio.field.x"), "x", 0, 255),
            int_field(tr("studio.field.y"), "y", 0, 255),
            enum_field(tr("studio.field.mode"), "mode", {"enter", "interact"}),
            bool_field(tr("studio.field.once"), "once"),
            text_field(tr("studio.field.script"), "script"),
        };
    }
    // exit
    return {
        heading_field(tr("studio.entity.exit")),
        int_field(tr("studio.field.x"), "x", 0, 255),
        int_field(tr("studio.field.y"), "y", 0, 255),
        text_field(tr("studio.field.target_map"), "to"),
        int_field(tr("studio.field.target_x"), "tx", 0, 255),
        int_field(tr("studio.field.target_y"), "ty", 0, 255),
        enum_field(tr("studio.field.facing"), "facing", {"down", "up", "left", "right"}),
    };
}

std::string entity_kind_name(int kind) {
    switch (kind) {
    case 0:
        return tr("studio.entity.npc");
    case 1:
        return tr("studio.entity.trigger");
    case 2:
        return tr("studio.entity.exit");
    default:
        return tr("studio.entity.entity");
    }
}

std::string entity_kind_array(int kind) {
    switch (kind) {
    case 0:
        return "npcs";
    case 1:
        return "triggers";
    case 2:
        return "exits";
    default:
        return "npcs";
    }
}

std::string value_edit_text(const Value& root, const FormField& field) {
    switch (field.kind) {
    case FieldKind::Int:
        return std::format("{}", dom_int(root, field.path, 0));
    case FieldKind::Bool:
        return dom_bool(root, field.path, false) ? tr("studio.value.yes")
                                                  : tr("studio.value.no");
    case FieldKind::StringList:
        return join_csv(dom_string_list(root, field.path));
    case FieldKind::Text:
    case FieldKind::Enum:
    case FieldKind::Heading:
    default:
        return dom_string(root, field.path, "");
    }
}

// ---------------------------------------------------------------------------
// Value factories used by the project template
// ---------------------------------------------------------------------------

Value project_template_manifest(const std::string& id, const std::string& title);

Value make_tiles_value(int width, int height) {
    Value tiles = Value::make_array();
    std::string row(static_cast<std::size_t>(width), '.');
    for (int y = 0; y < height; ++y) {
        std::string line = row;
        if (y == 0 || y == height - 1) {
            std::fill(line.begin(), line.end(), '#');
        } else {
            line.front() = '#';
            line.back() = '#';
        }
        tiles.push(Value::make_string(std::move(line)));
    }
    return tiles;
}

Value make_legend_value() {
    Value legend = Value::make_object();
    Value wall = Value::make_object();
    wall.set("glyph", Value::make_string("#"));
    wall.set("solid", Value::make_bool(true));
    wall.set("name", Value::make_string("Wall"));
    legend.set("#", std::move(wall));
    Value floor = Value::make_object();
    floor.set("glyph", Value::make_string("."));
    floor.set("solid", Value::make_bool(false));
    floor.set("name", Value::make_string("Floor"));
    legend.set(".", std::move(floor));
    return legend;
}

Value make_new_map_doc(const std::string& id, const std::string& name) {
    Value map = Value::make_object();
    map.set("format", Value::make_number(1));
    map.set("id", Value::make_string(id));
    map.set("name", Value::make_string(name));
    map.set("legend", make_legend_value());
    map.set("tiles", make_tiles_value(20, 12));
    map.set("exits", Value::make_array());
    map.set("npcs", Value::make_array());
    map.set("triggers", Value::make_array());
    return map;
}

} // namespace

namespace {

Value project_template_manifest(const std::string& id, const std::string& title) {
    Value manifest = Value::make_object();
    manifest.set("format", Value::make_number(1));
    manifest.set("id", Value::make_string(id));
    manifest.set("title", Value::make_string(title));
    manifest.set("subtitle", Value::make_string("A new GlyphForge scenario"));
    manifest.set("author", Value::make_string("Anonymous"));
    manifest.set("version", Value::make_string("1.0.0"));
    manifest.set("description",
                 Value::make_string("A small scenario made with GlyphForge "
                                    "Studio."));
    manifest.set("theme", Value::make_string("dark"));

    Value start = Value::make_object();
    start.set("map", Value::make_string("start"));
    start.set("x", Value::make_number(2));
    start.set("y", Value::make_number(2));
    start.set("facing", Value::make_string("down"));
    manifest.set("start", std::move(start));

    Value player = Value::make_object();
    player.set("name", Value::make_string("Wanderer"));
    player.set("glyph", Value::make_string("@"));
    player.set("level", Value::make_number(1));
    player.set("hp", Value::make_number(60));
    player.set("mp", Value::make_number(20));
    player.set("atk", Value::make_number(8));
    player.set("def", Value::make_number(4));
    player.set("gold", Value::make_number(10));
    player.set("xp", Value::make_number(0));
    player.set("speed", Value::make_number(5));
    Value starting_items = Value::make_object();
    starting_items.set("potion", Value::make_number(2));
    player.set("items", std::move(starting_items));
    manifest.set("player", std::move(player));

    Value items = Value::make_array();
    Value potion = Value::make_object();
    potion.set("id", Value::make_string("potion"));
    potion.set("name", Value::make_string("Potion"));
    potion.set("glyph", Value::make_string("!"));
    potion.set("description",
               Value::make_string("A simple draught. Restores 25 HP."));
    potion.set("price", Value::make_number(20));
    potion.set("kind", Value::make_string("heal"));
    potion.set("amount", Value::make_number(25));
    items.push(std::move(potion));
    manifest.set("items", std::move(items));

    manifest.set("enemies", Value::make_array());
    manifest.set("music", Value::make_object());

    Value permissions = Value::make_object();
    permissions.set("exec", Value::make_bool(false));
    permissions.set("files", Value::make_string("none"));
    manifest.set("permissions", std::move(permissions));
    return manifest;
}

Value project_template_map() {
    Value map = make_new_map_doc("start", "Start");
    Value tiles = Value::make_array();
    tiles.push(Value::make_string("################"));
    for (int y = 1; y < 9; ++y) {
        tiles.push(Value::make_string("#..............#"));
    }
    tiles.push(Value::make_string("################"));
    map.set("tiles", std::move(tiles));
    Value npcs = Value::make_array();
    Value guide = Value::make_object();
    guide.set("id", Value::make_string("guide"));
    guide.set("name", Value::make_string("Guide"));
    guide.set("glyph", Value::make_string("G"));
    guide.set("x", Value::make_number(4));
    guide.set("y", Value::make_number(2));
    guide.set("facing", Value::make_string("down"));
    guide.set("script", Value::make_string("scripts/intro.gfs"));
    npcs.push(std::move(guide));
    map.set("npcs", std::move(npcs));
    return map;
}

std::string project_template_script() {
    return "# scripts/intro.gfs\n"
           "# Talk to the Guide on the map to run this script.\n"
           "# Every line is one command; scripts/README in the docs lists them.\n"
           "say \"Narrator\" \"Welcome to your new scenario.\"\n"
           "say \"Narrator\" \"Edit this script in Studio's script editor.\"\n"
           "notify \"Tip: F3 validates, F4 packs, F5 playtests.\"\n";
}

} // namespace

// ---------------------------------------------------------------------------
// Studio::Impl
// ---------------------------------------------------------------------------

struct Studio::Impl {
    explicit Impl(StudioConfig config);

    // Host entry points.
    void draw(Canvas& canvas) const;
    void handle_key(const KeyEvent& event);
    void handle_mouse(const MouseEvent& event);
    void tick(int delta_ms);
    void set_terminal_size(int width, int height);
    StudioOutcome take_outcome();
    std::optional<std::filesystem::path> play_package() const;
    std::optional<std::filesystem::path> take_play_package();
    StudioScreen screen() const;
    std::string current_screen_name() const;
    bool has_project() const;
    std::optional<std::filesystem::path> project_path() const;
    bool dirty() const;
    bool last_action_ok() const;
    std::string last_action_message() const;

    // ---- project management ------------------------------------------------
    void refresh_projects();
    bool open_project(const std::filesystem::path& dir);
    void close_project();
    bool project_dirty() const;
    bool create_project(const std::string& id, const std::string& title);
    bool write_project_template(const std::filesystem::path& dir,
                                const std::string& id,
                                const std::string& title);

    // ---- persistence -------------------------------------------------------
    bool save_manifest();
    bool save_map(MapFile& map);
    bool save_script(ScriptFile& script);
    bool save_all();

    // ---- packaging ---------------------------------------------------------
    struct BuildResult {
        bool ok = false;
        std::string report;
        std::vector<zip::WriteEntry> entries;
        std::size_t map_count = 0;
        std::size_t script_count = 0;
    };
    BuildResult build_package_entries() const;
    BuildResult validate_project() const;
    void run_validate();
    void run_pack();
    void run_playtest();
    std::filesystem::path pack_output_path() const;
    std::filesystem::path playtest_output_path() const;
    void publish_result(bool ok, std::string message);

    // ---- navigation --------------------------------------------------------
    void open_overview();
    void open_manifest_form();
    void open_data_list();
    void open_category(int category);
    void open_entry_form(int category, int entry);
    void open_form(FormState form);

    // ---- form editing ------------------------------------------------------
    Value* form_root();
    const Value* form_root() const;
    void form_move(int delta);
    void form_edit_selected();
    bool apply_field_text(int field_index, std::string_view text);
    void form_mark_dirty();

    // ---- data list editors -------------------------------------------------
    Value* category_array(int category);
    const Value* category_array(int category) const;
    std::vector<std::string> entry_rows(int category) const;
    void add_entry(int category);
    void delete_entry(int category, int index);

    // ---- maps --------------------------------------------------------------
    MapFile* current_map();
    const MapFile* current_map() const;
    void load_maps();
    MapFile load_map_file(const std::filesystem::path& file) const;
    void open_map(int index);
    void add_map();
    void delete_map(int index);
    void ensure_map_arrays(MapFile& map);
    Value* entity_array(MapFile& map, int kind);
    const Value* entity_array(const MapFile& map, int kind) const;
    int entity_at(const MapFile& map, int kind, int x, int y) const;
    void map_activate();
    void map_add_entity(int kind);
    void map_edit_entity(int kind, int index);
    void map_delete_entity_at_cursor();
    void map_set_start();
    void map_paint();
    void clamp_map_cursor();
    void ensure_map_view();
    char32_t palette_key() const;

    // ---- scripts -----------------------------------------------------------
    void load_scripts();
    void add_script();
    void delete_script(int index);
    void open_script(int index);
    void script_insert_line();
    void script_edit_line();
    void script_delete_line();

    // ---- modals ------------------------------------------------------------
    void open_text_input(std::string title, std::string prompt,
                         std::string initial, std::string action, int a = 0,
                         int b = 0);
    void open_choice(std::string title, std::string prompt,
                     std::vector<std::string> choices, int current,
                     std::string action, int a = 0, int b = 0);
    void open_errors(std::string title, std::vector<std::string> lines);
    void open_help();
    void close_modal();
    void modal_move(int delta);
    void modal_confirm();
    void handle_modal_key(const KeyEvent& event);

    // ---- per-screen key handling ------------------------------------------
    void handle_project_list_key(const KeyEvent& event);
    void handle_overview_key(const KeyEvent& event);
    void handle_form_key(const KeyEvent& event);
    void handle_data_list_key(const KeyEvent& event);
    void handle_entry_list_key(const KeyEvent& event);
    void handle_map_list_key(const KeyEvent& event);
    void handle_map_editor_key(const KeyEvent& event);
    void handle_script_list_key(const KeyEvent& event);
    void handle_script_editor_key(const KeyEvent& event);
    void request_quit();
    void request_close_project();

    // ---- drawing -----------------------------------------------------------
    void draw_project_list(Canvas& canvas) const;
    void draw_overview(Canvas& canvas) const;
    void draw_form(Canvas& canvas) const;
    void draw_data_list(Canvas& canvas) const;
    void draw_entry_list(Canvas& canvas) const;
    void draw_map_list(Canvas& canvas) const;
    void draw_map_editor(Canvas& canvas) const;
    void draw_script_list(Canvas& canvas) const;
    void draw_script_editor(Canvas& canvas) const;
    void draw_modal(Canvas& canvas) const;
    void draw_header(Canvas& canvas) const;
    void draw_footer(Canvas& canvas) const;
    void draw_small_terminal(Canvas& canvas) const;
    void draw_status_line(Canvas& canvas) const;
    void draw_panel(Canvas& canvas, std::string_view title) const;
    std::vector<std::pair<std::string, int>> footer_hints() const;
    void draw_list(Canvas& canvas, int x, int y, int w, int h,
                   const std::vector<std::string>& rows, int selected,
                   int scroll, std::string_view empty_text) const;
    void draw_row(Canvas& canvas, int x, int y, int w, std::string_view text,
                  bool selected) const;
    void add_hitbox(int x, int y, int w, int h, std::string action, int a = 0,
                    int b = 0) const;

    // ---- misc --------------------------------------------------------------
    void toast(std::string message);
    void note_status(std::string message);
    bool terminal_too_small() const;
    int visible_list_rows() const;
    static void clamp_selection(int& selected, int& scroll, int count,
                                int visible);
    std::vector<std::string> project_rows() const;
    std::string project_label(int index) const;
    std::string overview_context() const;
    std::string script_edit_context() const;
    std::string map_line(const MapFile& map) const;
    void category_counts(std::string& summary) const;
    std::string entry_label(int category, const Value& entry) const;
    int find_entry_by_id(int category, std::string_view id) const;
    std::string unique_entity_id(MapFile& map, int kind,
                                 std::string_view base) const;
    std::vector<std::string> script_paths() const;

    // ---- members -----------------------------------------------------------
    StudioConfig config_;
    mutable int term_w_ = 80;
    mutable int term_h_ = 24;

    StudioOutcome outcome_ = StudioOutcome::None;
    std::optional<std::filesystem::path> play_path_;

    std::vector<ProjectEntry> projects_;
    int project_sel_ = 0;
    int project_scroll_ = 0;

    Screen screen_ = Screen::ProjectList;
    mutable std::vector<HitBox> hitboxes_;

    bool has_project_ = false;
    std::filesystem::path project_dir_;
    Value manifest_;
    bool manifest_dirty_ = false;
    std::vector<MapFile> maps_;
    std::vector<ScriptFile> scripts_;
    std::vector<CategoryDef> categories_;

    int overview_sel_ = 0;

    int data_sel_ = 0;
    int data_scroll_ = 0;
    int entry_sel_ = 0;
    int entry_scroll_ = 0;

    FormState form_;

    int map_sel_ = 0;
    int map_scroll_ = 0;
    int map_index_ = -1;
    int map_cursor_x_ = 0;
    int map_cursor_y_ = 0;
    int map_view_x_ = 0;
    int map_view_y_ = 0;
    int palette_index_ = 0;
    int map_tool_ = 0;

    int script_sel_ = 0;
    int script_scroll_ = 0;
    int script_index_ = -1;
    int script_line_ = 0;
    int script_scroll_line_ = 0;

    Modal modal_;

    std::string pending_project_id_;

    std::string status_text_ = tr("studio.ready");
    std::string toast_text_;
    int toast_ms_ = 0;
    bool last_action_ok_ = true;
    std::string last_action_message_;
};

// ---------------------------------------------------------------------------
// Construction and small accessors
// ---------------------------------------------------------------------------

Studio::Impl::Impl(StudioConfig config) : config_(std::move(config)) {
    if (config_.games_dir.empty() && !config_.root.empty()) {
        config_.games_dir = config_.root / "games";
    }
    if (config_.root.empty()) {
        config_.root = config_.games_dir.parent_path();
    }
    std::error_code code;
    if (!config_.games_dir.empty()) {
        std::filesystem::create_directories(config_.games_dir, code);
    }

    categories_ = {
        CategoryDef{tr("studio.category.items"), tr("studio.category.item"),
                    "items", item_fields(), &make_item_default},
        CategoryDef{tr("studio.category.enemies"),
                    tr("studio.category.enemy"), "enemies", enemy_fields(),
                    &make_enemy_default},
        CategoryDef{tr("studio.category.classes"),
                    tr("studio.category.class"), "classes", class_fields(),
                    &make_class_default},
        CategoryDef{tr("studio.category.skills"), tr("studio.category.skill"),
                    "skills", skill_fields(), &make_skill_default},
        CategoryDef{tr("studio.category.achievements"),
                    tr("studio.category.achievement"), "achievements",
                    achievement_fields(), &make_achievement_default},
        CategoryDef{tr("studio.category.actors"), tr("studio.category.actor"),
                    "actors", actor_fields(), &make_actor_default},
        CategoryDef{tr("studio.category.encounters"),
                    tr("studio.category.encounter"), "encounters",
                    encounter_fields(), &make_encounter_default},
    };

    refresh_projects();
    note_status(tr("studio.select_project_hint"));
}

void Studio::Impl::set_terminal_size(int width, int height) {
    term_w_ = std::max(1, width);
    term_h_ = std::max(1, height);
}

bool Studio::Impl::terminal_too_small() const {
    return term_w_ < kMinWidth || term_h_ < kMinHeight;
}

int Studio::Impl::visible_list_rows() const {
    return std::max(1, term_h_ - 8);
}

void Studio::Impl::clamp_selection(int& selected, int& scroll, int count,
                                   int visible) {
    if (count <= 0) {
        selected = 0;
        scroll = 0;
        return;
    }
    selected = std::clamp(selected, 0, count - 1);
    if (selected < scroll) {
        scroll = selected;
    }
    if (selected >= scroll + visible) {
        scroll = selected - visible + 1;
    }
    scroll = std::clamp(scroll, 0, std::max(0, count - visible));
}

void Studio::Impl::toast(std::string message) {
    toast_text_ = std::move(message);
    toast_ms_ = 2600;
}

void Studio::Impl::note_status(std::string message) {
    status_text_ = std::move(message);
}

std::string Studio::Impl::current_screen_name() const {
    switch (screen_) {
    case Screen::ProjectList:
        return "project list";
    case Screen::Overview:
        return "overview";
    case Screen::Form:
        return "form";
    case Screen::DataList:
        return "data";
    case Screen::EntryList:
        return "entries";
    case Screen::MapList:
        return "maps";
    case Screen::MapEditor:
        return "map editor";
    case Screen::ScriptList:
        return "scripts";
    case Screen::ScriptEditor:
        return "script editor";
    }
    return "unknown";
}

StudioScreen Studio::Impl::screen() const {
    switch (screen_) {
    case Screen::ProjectList:
        return StudioScreen::ProjectList;
    case Screen::Overview:
        return StudioScreen::Overview;
    case Screen::Form:
        return StudioScreen::Form;
    case Screen::DataList:
        return StudioScreen::DataList;
    case Screen::EntryList:
        return StudioScreen::EntryList;
    case Screen::MapList:
        return StudioScreen::MapList;
    case Screen::MapEditor:
        return StudioScreen::MapEditor;
    case Screen::ScriptList:
        return StudioScreen::ScriptList;
    case Screen::ScriptEditor:
        return StudioScreen::ScriptEditor;
    }
    return StudioScreen::ProjectList;
}

bool Studio::Impl::has_project() const {
    return has_project_;
}

std::optional<std::filesystem::path> Studio::Impl::project_path() const {
    if (!has_project_) {
        return std::nullopt;
    }
    return project_dir_;
}

bool Studio::Impl::dirty() const {
    return has_project_ && project_dirty();
}

bool Studio::Impl::last_action_ok() const {
    return last_action_ok_;
}

std::string Studio::Impl::last_action_message() const {
    return last_action_message_;
}

StudioOutcome Studio::Impl::take_outcome() {
    const StudioOutcome result = outcome_;
    outcome_ = StudioOutcome::None;
    return result;
}

std::optional<std::filesystem::path> Studio::Impl::play_package() const {
    return play_path_;
}

std::optional<std::filesystem::path> Studio::Impl::take_play_package() {
    auto result = play_path_;
    play_path_.reset();
    outcome_ = StudioOutcome::None;
    return result;
}

void Studio::Impl::tick(int delta_ms) {
    if (toast_ms_ > 0) {
        toast_ms_ -= std::max(0, delta_ms);
        if (toast_ms_ <= 0) {
            toast_text_.clear();
        }
    }
}

// ---------------------------------------------------------------------------
// Public Studio facade
// ---------------------------------------------------------------------------

Studio::Studio(StudioConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

Studio::~Studio() = default;
Studio::Studio(Studio&&) noexcept = default;
Studio& Studio::operator=(Studio&&) noexcept = default;

void Studio::draw(Canvas& canvas) const {
    impl_->draw(canvas);
}

void Studio::handle_key(const KeyEvent& event) {
    impl_->handle_key(event);
}

void Studio::handle_mouse(const MouseEvent& event) {
    impl_->handle_mouse(event);
}

void Studio::tick(int delta_ms) {
    impl_->tick(delta_ms);
}

void Studio::set_terminal_size(int width, int height) {
    impl_->set_terminal_size(width, height);
}

StudioOutcome Studio::take_outcome() {
    return impl_->take_outcome();
}

std::optional<std::filesystem::path> Studio::play_package() const {
    return impl_->play_package();
}

std::optional<std::filesystem::path> Studio::take_play_package() {
    return impl_->take_play_package();
}

StudioScreen Studio::screen() const {
    return impl_->screen();
}

std::string Studio::current_screen_name() const {
    return impl_->current_screen_name();
}

bool Studio::has_project() const {
    return impl_->has_project();
}

std::optional<std::filesystem::path> Studio::project_path() const {
    return impl_->project_path();
}

bool Studio::dirty() const {
    return impl_->dirty();
}

bool Studio::last_action_ok() const {
    return impl_->last_action_ok();
}

std::string Studio::last_action_message() const {
    return impl_->last_action_message();
}

// ---------------------------------------------------------------------------
// Project management
// ---------------------------------------------------------------------------

void Studio::Impl::refresh_projects() {
    projects_.clear();
    std::error_code code;
    if (config_.games_dir.empty()) {
        return;
    }
    std::filesystem::directory_iterator iterator(config_.games_dir, code);
    if (code) {
        return;
    }
    const std::filesystem::directory_iterator end;
    for (; iterator != end; iterator.increment(code)) {
        if (code) {
            break;
        }
        const std::filesystem::path dir = iterator->path();
        std::error_code type_code;
        if (!iterator->is_directory(type_code)) {
            continue;
        }
        const std::string folder = path_text(dir.filename());
        if (!folder.empty() && folder.front() == '.') {
            continue;
        }
        const std::filesystem::path game_json = dir / "game.json";
        if (!std::filesystem::is_regular_file(game_json, type_code)) {
            continue;
        }
        ProjectEntry project;
        project.dir = dir;
        project.id = folder;
        project.title = folder;
        std::string read_error;
        const auto text = read_text_file(game_json, &read_error);
        if (!text) {
            project.valid = false;
            projects_.push_back(std::move(project));
            continue;
        }
        auto parsed = json::parse(*text);
        if (!parsed || !parsed->is_object()) {
            project.valid = false;
            projects_.push_back(std::move(project));
            continue;
        }
        const Value* id = find_member(*parsed, "id");
        if (id && id->is_string() && !id->as_string().empty()) {
            project.id = std::string(id->as_string());
        }
        project.title = dom_string(*parsed, "title", project.id);
        projects_.push_back(std::move(project));
    }
    std::sort(projects_.begin(), projects_.end(),
              [](const ProjectEntry& left, const ProjectEntry& right) {
                  return left.id < right.id;
              });
    clamp_selection(project_sel_, project_scroll_,
                    static_cast<int>(projects_.size()),
                    visible_list_rows());
}

std::vector<std::string> Studio::Impl::project_rows() const {
    std::vector<std::string> rows;
    rows.reserve(projects_.size());
    for (const ProjectEntry& project : projects_) {
        if (!project.valid) {
            rows.push_back(trf("studio.unreadable_project", project.id));
        } else if (project.title != project.id) {
            rows.push_back(std::format("{}  \u2014  {}", project.id, project.title));
        } else {
            rows.push_back(project.id);
        }
    }
    return rows;
}

std::string Studio::Impl::project_label(int index) const {
    if (index < 0 || index >= static_cast<int>(projects_.size())) {
        return {};
    }
    return projects_[static_cast<std::size_t>(index)].id;
}

bool Studio::Impl::open_project(const std::filesystem::path& dir) {
    std::string read_error;
    const auto text = read_text_file(dir / "game.json", &read_error);
    if (!text) {
        publish_result(false,
                       trf("studio.open_failed", path_text(dir), read_error));
        return false;
    }
    auto parsed = json::parse(*text);
    if (!parsed) {
        open_errors(tr("studio.cannot_open_title"),
                    {trf("studio.json_error", parsed.error().format()),
                     tr("studio.fix_json_hint")});
        last_action_ok_ = false;
        last_action_message_ = tr("studio.game_json_not_json");
        return false;
    }
    if (!parsed->is_object()) {
        open_errors(tr("studio.cannot_open_title"),
                    {tr("studio.game_json_not_object")});
        last_action_ok_ = false;
        last_action_message_ = tr("studio.game_json_not_object");
        return false;
    }
    has_project_ = true;
    project_dir_ = dir;
    manifest_ = std::move(*parsed);
    manifest_dirty_ = false;
    maps_.clear();
    scripts_.clear();
    map_index_ = -1;
    script_index_ = -1;
    load_maps();
    load_scripts();
    screen_ = Screen::Overview;
    overview_sel_ = 0;
    note_status(trf("studio.opened",
                    dom_string(manifest_, "id", path_text(dir.filename())),
                    maps_.size(), scripts_.size()));
    return true;
}

void Studio::Impl::close_project() {
    has_project_ = false;
    project_dir_.clear();
    manifest_ = Value();
    manifest_dirty_ = false;
    maps_.clear();
    scripts_.clear();
    form_ = FormState{};
    map_index_ = -1;
    script_index_ = -1;
    screen_ = Screen::ProjectList;
    refresh_projects();
    note_status(tr("studio.closed"));
}

bool Studio::Impl::project_dirty() const {
    if (!has_project_) {
        return false;
    }
    if (manifest_dirty_) {
        return true;
    }
    for (const MapFile& map : maps_) {
        if (map.dirty) {
            return true;
        }
    }
    for (const ScriptFile& script : scripts_) {
        if (script.dirty) {
            return true;
        }
    }
    return false;
}

bool Studio::Impl::write_project_template(const std::filesystem::path& dir,
                                          const std::string& id,
                                          const std::string& title) {
    std::error_code code;
    std::filesystem::create_directories(dir / "maps", code);
    if (code) {
        publish_result(false,
                       trf("studio.cannot_create_dir", code.message()));
        return false;
    }
    std::filesystem::create_directories(dir / "scripts", code);
    if (code) {
        publish_result(false,
                       trf("studio.cannot_create_dir", code.message()));
        return false;
    }
    std::string error;
    const Value manifest = project_template_manifest(id, title);
    if (!write_text_file(dir / "game.json", json::dump(manifest) + "\n",
                         &error)) {
        publish_result(false,
                       trf("studio.cannot_write", "game.json", error));
        return false;
    }
    const Value map = project_template_map();
    if (!write_text_file(dir / "maps" / "start.json",
                         json::dump(map) + "\n", &error)) {
        publish_result(false,
                       trf("studio.cannot_write", "maps/start.json", error));
        return false;
    }
    if (!write_text_file(dir / "scripts" / "intro.gfs",
                         project_template_script(), &error)) {
        publish_result(false,
                       trf("studio.cannot_write", "scripts/intro.gfs", error));
        return false;
    }
    return true;
}

bool Studio::Impl::create_project(const std::string& id,
                                  const std::string& title) {
    if (!valid_project_slug(id)) {
        publish_result(false, tr("studio.project_slug_error"));
        return false;
    }
    if (is_blank(title)) {
        publish_result(false, tr("studio.project_title_empty"));
        return false;
    }
    const std::filesystem::path dir = config_.games_dir / id;
    std::error_code code;
    if (std::filesystem::exists(dir, code)) {
        publish_result(false,
                       trf("studio.dir_exists", path_text(dir)));
        return false;
    }
    if (!write_project_template(dir, id, title)) {
        return false;
    }
    refresh_projects();
    for (std::size_t index = 0; index < projects_.size(); ++index) {
        if (projects_[index].dir == dir) {
            project_sel_ = static_cast<int>(index);
            break;
        }
    }
    if (!open_project(dir)) {
        return false;
    }
    publish_result(true, trf("studio.created_project", id, title));
    return true;
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

bool Studio::Impl::save_manifest() {
    if (!has_project_) {
        return false;
    }
    std::string error;
    if (!write_text_file(project_dir_ / "game.json",
                         json::dump(manifest_) + "\n", &error)) {
        publish_result(false,
                       trf("studio.cannot_save_manifest", error));
        return false;
    }
    manifest_dirty_ = false;
    return true;
}

bool Studio::Impl::save_map(MapFile& map) {
    if (!map.valid) {
        publish_result(false,
                       trf("studio.cannot_save_map_invalid", map.relative));
        return false;
    }
    Value tiles = Value::make_array();
    for (const std::u32string& row : map.rows) {
        tiles.push(Value::make_string(utf8_encode(row)));
    }
    Value* tiles_member = find_member(map.doc, "tiles");
    if (!tiles_member) {
        map.doc.set("tiles", std::move(tiles));
    } else {
        *tiles_member = std::move(tiles);
    }
    std::string error;
    if (!write_text_file(map.file, json::dump(map.doc) + "\n", &error)) {
        publish_result(false,
                       trf("studio.cannot_save", map.relative, error));
        return false;
    }
    map.dirty = false;
    return true;
}

bool Studio::Impl::save_script(ScriptFile& script) {
    std::string error;
    if (!write_text_file(script.file, join_lines(script.lines), &error)) {
        publish_result(false,
                       trf("studio.cannot_save", script.relative, error));
        return false;
    }
    script.dirty = false;
    return true;
}

bool Studio::Impl::save_all() {
    if (!has_project_) {
        return false;
    }
    if (manifest_dirty_ && !save_manifest()) {
        return false;
    }
    for (MapFile& map : maps_) {
        if (map.dirty && !save_map(map)) {
            return false;
        }
    }
    for (ScriptFile& script : scripts_) {
        if (script.dirty && !save_script(script)) {
            return false;
        }
    }
    note_status(tr("studio.saved_all"));
    toast(tr("studio.saved_all"));
    last_action_ok_ = true;
    last_action_message_ = tr("studio.saved_all");
    return true;
}

// ---------------------------------------------------------------------------
// Packaging: validate / pack / playtest
// ---------------------------------------------------------------------------

std::filesystem::path Studio::Impl::pack_output_path() const {
    std::string id = dom_string(manifest_, "id");
    if (!valid_project_slug(id)) {
        id = path_text(project_dir_.filename());
    }
    return config_.games_dir / (id + ".zip");
}

std::filesystem::path Studio::Impl::playtest_output_path() const {
    std::string id = dom_string(manifest_, "id");
    if (!valid_project_slug(id)) {
        id = path_text(project_dir_.filename());
    }
    std::error_code code;
    std::filesystem::path temp = std::filesystem::temp_directory_path(code);
    if (code) {
        temp = config_.root / ".studio";
    }
    const std::filesystem::path dir = temp / "glyphforge-studio";
    std::filesystem::create_directories(dir, code);
    return dir / (id + ".zip");
}

Studio::Impl::BuildResult Studio::Impl::build_package_entries() const {
    BuildResult result;
    if (!has_project_) {
        result.report = tr("studio.no_project_open");
        return result;
    }
    auto disk = zip::collect_directory(project_dir_);
    if (!disk) {
        result.report = disk.error();
        return result;
    }
    std::vector<zip::WriteEntry> entries = std::move(*disk);

    std::map<std::string, std::vector<std::byte>> overrides;
    overrides.emplace("game.json", bytes_of(json::dump(manifest_) + "\n"));
    for (const MapFile& map : maps_) {
        if (map.valid) {
            overrides.emplace(map.relative,
                              bytes_of(json::dump(map.doc) + "\n"));
        }
    }
    for (const ScriptFile& script : scripts_) {
        overrides.emplace(script.relative, bytes_of(join_lines(script.lines)));
    }

    std::map<std::string, bool> used;
    for (zip::WriteEntry& entry : entries) {
        const auto found = overrides.find(entry.name);
        if (found != overrides.end()) {
            entry.data = found->second;
            used[found->first] = true;
        }
    }
    for (auto& [name, data] : overrides) {
        if (!used.contains(name)) {
            entries.push_back(zip::WriteEntry{name, std::move(data)});
        }
    }
    result.entries = std::move(entries);
    result.map_count = maps_.size();
    result.script_count = scripts_.size();
    result.ok = true;
    return result;
}

Studio::Impl::BuildResult Studio::Impl::validate_project() const {
    BuildResult result = build_package_entries();
    if (!result.ok) {
        return result;
    }
    // The entries are ready; the package itself is not validated yet.
    result.ok = false;
    auto archive = zip::build_archive(result.entries);
    if (!archive) {
        result.report =
            trf("studio.cannot_build_zip", archive.error());
        return result;
    }
    const std::string source = std::format(
        "studio:{}", dom_string(manifest_, "id", "scenario"));
    auto package = Package::load_bytes(std::move(*archive), source);
    if (!package) {
        result.report = package.error();
        return result;
    }
    auto compiled = script::compile_all(*package);
    if (!compiled) {
        result.report = compiled.error();
        return result;
    }
    result.map_count = package->maps().size();
    result.script_count = package->script_paths().size();
    result.ok = true;
    result.report = trf(
        "studio.validation_ok", result.map_count, result.script_count,
        package->manifest().items.size(), package->manifest().enemies.size(),
        package->manifest().skills.size());
    return result;
}

void Studio::Impl::publish_result(bool ok, std::string message) {
    last_action_ok_ = ok;
    last_action_message_ = message;
    if (ok) {
        note_status(message);
        toast(message);
        return;
    }
    std::vector<std::string> lines = split_lines(message);
    if (lines.empty()) {
        lines.push_back(tr("studio.unknown_error"));
    }
    note_status(lines.front());
    open_errors(tr("studio.problems_found"), std::move(lines));
}

void Studio::Impl::run_validate() {
    if (!has_project_) {
        publish_result(false, tr("studio.open_project_first"));
        return;
    }
    BuildResult result = validate_project();
    publish_result(result.ok, result.report);
}

void Studio::Impl::run_pack() {
    if (!has_project_) {
        publish_result(false, tr("studio.open_project_first"));
        return;
    }
    BuildResult result = validate_project();
    if (!result.ok) {
        publish_result(false, result.report);
        return;
    }
    const std::filesystem::path output = pack_output_path();
    auto written = zip::write_archive(output, std::move(result.entries));
    if (!written) {
        publish_result(false,
                       trf("studio.cannot_write", path_text(output),
                           written.error()));
        return;
    }
    std::error_code code;
    const auto size = std::filesystem::file_size(output, code);
    const std::string size_text =
        code ? std::string("?") : std::format("{}", size);
    publish_result(true,
                   trf("studio.packed", path_text(output), size_text));
}

void Studio::Impl::run_playtest() {
    if (!has_project_) {
        publish_result(false, tr("studio.open_project_first"));
        return;
    }
    BuildResult result = validate_project();
    if (!result.ok) {
        publish_result(false, result.report);
        return;
    }
    const std::filesystem::path output = playtest_output_path();
    auto written = zip::write_archive(output, std::move(result.entries));
    if (!written) {
        publish_result(false,
                       trf("studio.cannot_write_playtest", path_text(output),
                           written.error()));
        return;
    }
    play_path_ = output;
    outcome_ = StudioOutcome::PlayPackage;
    last_action_ok_ = true;
    last_action_message_ =
        trf("studio.playtest_ready", path_text(output));
    note_status(last_action_message_);
    toast(tr("studio.playtest_requested"));
}

// ---------------------------------------------------------------------------
// Map loading and map editor
// ---------------------------------------------------------------------------

namespace {

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

Rect body_rect(int width, int height) {
    return Rect{1, 2, std::max(1, width - 2), std::max(1, height - 5)};
}

constexpr int kMapPanelWidth = 28;

Rect map_grid_rect(int width, int height) {
    const Rect body = body_rect(width, height);
    const int panel = std::min(kMapPanelWidth, std::max(16, body.w / 3));
    Rect grid;
    grid.x = body.x;
    grid.y = body.y + 2;
    grid.w = std::max(1, body.w - panel - 1);
    grid.h = std::max(1, body.h - 2);
    return grid;
}

Rect map_panel_rect(int width, int height) {
    const Rect body = body_rect(width, height);
    const int panel = std::min(kMapPanelWidth, std::max(16, body.w / 3));
    Rect rect;
    rect.x = body.x + body.w - panel;
    rect.y = body.y;
    rect.w = panel;
    rect.h = body.h;
    return rect;
}

std::string title_from_slug(std::string_view slug) {
    std::string title;
    bool upcase = true;
    for (const char ch : slug) {
        if (ch == '_' || ch == '-') {
            title.push_back(' ');
            upcase = true;
        } else if (upcase) {
            title.push_back(static_cast<char>(
                std::toupper(static_cast<unsigned char>(ch))));
            upcase = false;
        } else {
            title.push_back(ch);
        }
    }
    return title;
}

std::string stem_of(const std::filesystem::path& file) {
    return path_text(file.stem());
}

} // namespace

void Studio::Impl::load_maps() {
    maps_.clear();
    std::error_code code;
    const std::filesystem::path dir = project_dir_ / "maps";
    if (!std::filesystem::is_directory(dir, code)) {
        return;
    }
    std::vector<std::filesystem::path> files;
    std::filesystem::directory_iterator iterator(dir, code);
    if (code) {
        return;
    }
    const std::filesystem::directory_iterator end;
    for (; iterator != end; iterator.increment(code)) {
        if (code) {
            break;
        }
        std::error_code type_code;
        if (!iterator->is_regular_file(type_code)) {
            continue;
        }
        const std::filesystem::path file = iterator->path();
        if (file.extension() == ".json") {
            files.push_back(file);
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& file : files) {
        maps_.push_back(load_map_file(file));
    }
    std::sort(maps_.begin(), maps_.end(),
              [](const MapFile& left, const MapFile& right) {
                  return left.id < right.id;
              });
    clamp_selection(map_sel_, map_scroll_, static_cast<int>(maps_.size()),
                    visible_list_rows());
}

MapFile Studio::Impl::load_map_file(const std::filesystem::path& file) const {
    MapFile map;
    map.file = file;
    map.id = stem_of(file);
    map.name = map.id;
    map.relative = "maps/" + path_text(file.filename());
    std::string read_error;
    const auto text = read_text_file(file, &read_error);
    if (!text) {
        map.valid = false;
        map.error = trf("studio.map_error.read", read_error);
        return map;
    }
    auto parsed = json::parse(*text);
    if (!parsed) {
        map.valid = false;
        map.error = parsed.error().format();
        return map;
    }
    if (!parsed->is_object()) {
        map.valid = false;
        map.error = tr("studio.map_error.root_object");
        return map;
    }
    map.doc = std::move(*parsed);
    map.id = dom_string(map.doc, "id", map.id);
    map.name = dom_string(map.doc, "name", map.id);

    const Value* legend = find_member(map.doc, "legend");
    if (!legend || !legend->is_object()) {
        map.valid = false;
        map.error = tr("studio.map_error.missing_legend");
        return map;
    }
    for (const auto& [key, value] : legend->object_items()) {
        const std::u32string decoded = utf8_decode(key);
        if (decoded.size() != 1) {
            map.valid = false;
            map.error = trf("studio.map_error.legend_key", key);
            return map;
        }
        TileInfo info;
        info.glyph = dom_string(value, "glyph", key);
        info.solid = dom_bool(value, "solid", false);
        info.name = dom_string(value, "name", "");
        map.legend[decoded.front()] = std::move(info);
        map.legend_keys.push_back(decoded.front());
    }
    if (map.legend_keys.empty()) {
        map.valid = false;
        map.error = tr("studio.map_error.legend_empty");
        return map;
    }

    const Value* tiles = find_member(map.doc, "tiles");
    if (!tiles || !tiles->is_array() || tiles->size() == 0) {
        map.valid = false;
        map.error = tr("studio.map_error.missing_tiles");
        return map;
    }
    std::size_t width = 0;
    for (std::size_t index = 0; index < tiles->size(); ++index) {
        const Value& row_value = (*tiles)[index];
        if (!row_value.is_string()) {
            map.valid = false;
            map.error = trf("studio.map_error.tile_string", index);
            return map;
        }
        std::u32string row = utf8_decode(row_value.as_string());
        if (row.empty()) {
            map.valid = false;
            map.error = trf("studio.map_error.tile_empty", index);
            return map;
        }
        if (width == 0) {
            width = row.size();
        } else if (row.size() != width) {
            map.valid = false;
            map.error =
                trf("studio.map_error.tile_width", index, row.size(), width);
            return map;
        }
        for (std::size_t x = 0; x < row.size(); ++x) {
            if (!map.legend.contains(row[x])) {
                map.valid = false;
                map.error = trf("studio.map_error.tile_glyph", index, x,
                                utf8_encode(row[x]));
                return map;
            }
        }
        map.rows.push_back(std::move(row));
    }
    if (map.rows.size() > 256 || map.rows.front().size() > 256) {
        map.valid = false;
        map.error = tr("studio.map_error.too_large");
        return map;
    }
    return map;
}

MapFile* Studio::Impl::current_map() {
    if (map_index_ < 0 || map_index_ >= static_cast<int>(maps_.size())) {
        return nullptr;
    }
    return &maps_[static_cast<std::size_t>(map_index_)];
}

const MapFile* Studio::Impl::current_map() const {
    if (map_index_ < 0 || map_index_ >= static_cast<int>(maps_.size())) {
        return nullptr;
    }
    return &maps_[static_cast<std::size_t>(map_index_)];
}

std::string Studio::Impl::map_line(const MapFile& map) const {
    if (!map.valid) {
        return trf("studio.map_line_invalid", map.relative, map.error);
    }
    std::string line = std::format("{}  \u2014  {}  ({}x{})", map.id, map.name,
                                   map.width(), map.height());
    if (map.dirty) {
        line += "  *";
    }
    return line;
}

void Studio::Impl::open_map(int index) {
    if (index < 0 || index >= static_cast<int>(maps_.size())) {
        return;
    }
    MapFile& map = maps_[static_cast<std::size_t>(index)];
    if (!map.valid) {
        open_errors(trf("studio.cannot_edit", map.relative),
                    {map.error, tr("studio.fix_map_json_hint")});
        last_action_ok_ = false;
        last_action_message_ = map.error;
        return;
    }
    map_index_ = index;
    map_tool_ = 0;
    map_view_x_ = 0;
    map_view_y_ = 0;
    int start_x = 1;
    int start_y = 1;
    if (dom_string(manifest_, "start.map") == map.id) {
        start_x = static_cast<int>(dom_int(manifest_, "start.x", 1));
        start_y = static_cast<int>(dom_int(manifest_, "start.y", 1));
    } else if (!map.rows.empty()) {
        bool found = false;
        for (int y = 0; y < map.height() && !found; ++y) {
            for (int x = 0; x < map.width(); ++x) {
                const auto found_tile = map.legend.find(map.rows[y][x]);
                if (found_tile != map.legend.end() && !found_tile->second.solid) {
                    start_x = x;
                    start_y = y;
                    found = true;
                    break;
                }
            }
        }
    }
    map_cursor_x_ = start_x;
    map_cursor_y_ = start_y;
    clamp_map_cursor();
    palette_index_ = 0;
    for (std::size_t i = 0; i < map.legend_keys.size(); ++i) {
        const auto found = map.legend.find(map.legend_keys[i]);
        if (found != map.legend.end() && !found->second.solid) {
            palette_index_ = static_cast<int>(i);
            break;
        }
    }
    screen_ = Screen::MapEditor;
    ensure_map_view();
    note_status(trf("studio.editing_map", map.id, map.width(),
                    map.height()));
}

void Studio::Impl::clamp_map_cursor() {
    MapFile* map = current_map();
    if (!map) {
        return;
    }
    map_cursor_x_ = std::clamp(map_cursor_x_, 0, std::max(0, map->width() - 1));
    map_cursor_y_ =
        std::clamp(map_cursor_y_, 0, std::max(0, map->height() - 1));
}

void Studio::Impl::ensure_map_view() {
    MapFile* map = current_map();
    if (!map) {
        map_view_x_ = 0;
        map_view_y_ = 0;
        return;
    }
    const Rect grid = map_grid_rect(term_w_, term_h_);
    if (map_cursor_x_ < map_view_x_) {
        map_view_x_ = map_cursor_x_;
    }
    if (map_cursor_x_ >= map_view_x_ + grid.w) {
        map_view_x_ = map_cursor_x_ - grid.w + 1;
    }
    if (map_cursor_y_ < map_view_y_) {
        map_view_y_ = map_cursor_y_;
    }
    if (map_cursor_y_ >= map_view_y_ + grid.h) {
        map_view_y_ = map_cursor_y_ - grid.h + 1;
    }
    map_view_x_ =
        std::clamp(map_view_x_, 0, std::max(0, map->width() - grid.w));
    map_view_y_ =
        std::clamp(map_view_y_, 0, std::max(0, map->height() - grid.h));
}

char32_t Studio::Impl::palette_key() const {
    const MapFile* map = current_map();
    if (!map || map->legend_keys.empty()) {
        return U'.';
    }
    const int index =
        std::clamp(palette_index_, 0, static_cast<int>(map->legend_keys.size()) - 1);
    return map->legend_keys[static_cast<std::size_t>(index)];
}

void Studio::Impl::map_paint() {
    MapFile* map = current_map();
    if (!map) {
        return;
    }
    if (map_cursor_y_ < 0 || map_cursor_y_ >= map->height() ||
        map_cursor_x_ < 0 || map_cursor_x_ >= map->width()) {
        return;
    }
    const char32_t key = palette_key();
    if (!map->legend.contains(key)) {
        return;
    }
    std::u32string& row = map->rows[static_cast<std::size_t>(map_cursor_y_)];
    if (row[static_cast<std::size_t>(map_cursor_x_)] == key) {
        return;
    }
    row[static_cast<std::size_t>(map_cursor_x_)] = key;
    map->dirty = true;
    last_action_ok_ = true;
    last_action_message_ = trf("studio.painted", map_cursor_x_,
                               map_cursor_y_, utf8_encode(key));
}

void Studio::Impl::map_set_start() {
    MapFile* map = current_map();
    if (!map) {
        return;
    }
    dom_set_string(manifest_, "start.map", map->id);
    dom_set_int(manifest_, "start.x", map_cursor_x_);
    dom_set_int(manifest_, "start.y", map_cursor_y_);
    manifest_dirty_ = true;
    note_status(trf("studio.start_set", map_cursor_x_, map_cursor_y_,
                    map->id));
    toast(tr("studio.start_moved"));
}

void Studio::Impl::ensure_map_arrays(MapFile& map) {
    ensure_array_member(map.doc, "npcs");
    ensure_array_member(map.doc, "triggers");
    ensure_array_member(map.doc, "exits");
}

Value* Studio::Impl::entity_array(MapFile& map, int kind) {
    return find_member(map.doc, entity_kind_array(kind));
}

const Value* Studio::Impl::entity_array(const MapFile& map, int kind) const {
    return find_member(map.doc, entity_kind_array(kind));
}

int Studio::Impl::entity_at(const MapFile& map, int kind, int x, int y) const {
    const Value* array = entity_array(map, kind);
    if (!array || !array->is_array()) {
        return -1;
    }
    for (std::size_t index = 0; index < array->size(); ++index) {
        const Value& entry = (*array)[index];
        if (!entry.is_object()) {
            continue;
        }
        if (static_cast<int>(dom_int(entry, "x", -1)) == x &&
            static_cast<int>(dom_int(entry, "y", -1)) == y) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

std::string Studio::Impl::unique_entity_id(MapFile& map, int kind,
                                           std::string_view base) const {
    const Value* array = entity_array(map, kind);
    std::string candidate;
    for (int suffix = 1; suffix < 10000; ++suffix) {
        candidate = std::format("{}_{}", base, suffix);
        bool taken = false;
        if (array && array->is_array()) {
            for (const Value& entry : array->array_items()) {
                if (!entry.is_object()) {
                    continue;
                }
                if (dom_string(entry, "id") == candidate) {
                    taken = true;
                    break;
                }
            }
        }
        if (!taken) {
            return candidate;
        }
    }
    return std::string(base);
}

std::vector<std::string> Studio::Impl::script_paths() const {
    std::vector<std::string> paths;
    paths.reserve(scripts_.size());
    for (const ScriptFile& script : scripts_) {
        paths.push_back(script.relative);
    }
    return paths;
}

void Studio::Impl::map_add_entity(int kind) {
    MapFile* map = current_map();
    if (!map) {
        return;
    }
    ensure_map_arrays(*map);
    Value* array = entity_array(*map, kind);
    if (!array) {
        return;
    }
    Value entry = Value::make_object();
    if (kind == 0) {
        const std::string id = unique_entity_id(*map, kind, "npc");
        entry.set("id", Value::make_string(id));
        entry.set("name", Value::make_string("New NPC"));
        entry.set("glyph", Value::make_string("?"));
        entry.set("x", Value::make_number(map_cursor_x_));
        entry.set("y", Value::make_number(map_cursor_y_));
        entry.set("facing", Value::make_string("down"));
        entry.set("solid", Value::make_bool(true));
        entry.set("script", Value::make_string(""));
    } else if (kind == 1) {
        const std::string id = unique_entity_id(*map, kind, "trigger");
        entry.set("id", Value::make_string(id));
        entry.set("x", Value::make_number(map_cursor_x_));
        entry.set("y", Value::make_number(map_cursor_y_));
        entry.set("mode", Value::make_string("enter"));
        entry.set("once", Value::make_bool(false));
        const std::vector<std::string> paths = script_paths();
        entry.set("script",
                  Value::make_string(paths.empty() ? "" : paths.front()));
    } else {
        entry.set("x", Value::make_number(map_cursor_x_));
        entry.set("y", Value::make_number(map_cursor_y_));
        std::string target = map->id;
        for (const MapFile& other : maps_) {
            if (other.id != map->id && other.valid) {
                target = other.id;
                break;
            }
        }
        entry.set("to", Value::make_string(target));
        int tx = 1;
        int ty = 1;
        for (const MapFile& other : maps_) {
            if (other.id == target && other.valid) {
                bool found = false;
                for (int y = 0; y < other.height() && !found; ++y) {
                    for (int x = 0; x < other.width(); ++x) {
                        const auto tile = other.legend.find(other.rows[y][x]);
                        if (tile != other.legend.end() && !tile->second.solid) {
                            tx = x;
                            ty = y;
                            found = true;
                            break;
                        }
                    }
                }
                break;
            }
        }
        entry.set("tx", Value::make_number(tx));
        entry.set("ty", Value::make_number(ty));
        entry.set("facing", Value::make_string("down"));
    }
    array->push(std::move(entry));
    map->dirty = true;
    const int index = static_cast<int>(array->size()) - 1;
    note_status(trf("studio.added_entity", entity_kind_name(kind),
                    map_cursor_x_, map_cursor_y_));
    map_edit_entity(kind, index);
}

void Studio::Impl::map_edit_entity(int kind, int index) {
    MapFile* map = current_map();
    if (!map || index < 0) {
        return;
    }
    FormState form;
    form.source = FormSource::MapEntity;
    form.map = map_index_;
    form.entity_kind = kind;
    form.entity = index;
    form.title = trf("studio.entity_form_title", entity_kind_name(kind),
                     index + 1, map->id);
    form.fields = entity_fields(kind);
    form.selected = 0;
    form.scroll = 0;
    open_form(std::move(form));
}

void Studio::Impl::map_delete_entity_at_cursor() {
    MapFile* map = current_map();
    if (!map || map_tool_ < 2) {
        return;
    }
    const int kind = map_tool_ - 2;
    const int index = entity_at(*map, kind, map_cursor_x_, map_cursor_y_);
    if (index < 0) {
        toast(trf("studio.no_entity_on_tile", entity_kind_name(kind)));
        return;
    }
    open_choice(trf("studio.remove_entity_title", entity_kind_name(kind)),
                trf("studio.remove_entity_prompt", entity_kind_name(kind),
                    map_cursor_x_, map_cursor_y_),
                {tr("studio.delete"), tr("studio.cancel")}, 0, "delete_entity", kind, index);
}

void Studio::Impl::map_activate() {
    MapFile* map = current_map();
    if (!map) {
        return;
    }
    if (map_tool_ == 0) {
        map_paint();
        return;
    }
    if (map_tool_ == 1) {
        map_set_start();
        return;
    }
    const int kind = map_tool_ - 2;
    const int index = entity_at(*map, kind, map_cursor_x_, map_cursor_y_);
    if (index >= 0) {
        map_edit_entity(kind, index);
    } else {
        map_add_entity(kind);
    }
}

void Studio::Impl::add_map() {
    open_text_input(tr("studio.new_map_title"), tr("studio.new_map_prompt"),
                    "", "new_map_id");
}

void Studio::Impl::delete_map(int index) {
    if (index < 0 || index >= static_cast<int>(maps_.size())) {
        return;
    }
    open_choice(
        tr("studio.delete_map_title"),
        trf("studio.delete_map_prompt",
            maps_[static_cast<std::size_t>(index)].id,
            maps_[static_cast<std::size_t>(index)].relative),
        {tr("studio.delete"), tr("studio.cancel")}, 0, "delete_map", index);
}

// ---------------------------------------------------------------------------
// Script loading and script editor
// ---------------------------------------------------------------------------

void Studio::Impl::load_scripts() {
    scripts_.clear();
    std::error_code code;
    const std::filesystem::path dir = project_dir_ / "scripts";
    if (!std::filesystem::is_directory(dir, code)) {
        return;
    }
    std::vector<std::filesystem::path> files;
    std::filesystem::directory_iterator iterator(dir, code);
    if (code) {
        return;
    }
    const std::filesystem::directory_iterator end;
    for (; iterator != end; iterator.increment(code)) {
        if (code) {
            break;
        }
        std::error_code type_code;
        if (!iterator->is_regular_file(type_code)) {
            continue;
        }
        const std::filesystem::path file = iterator->path();
        if (file.extension() == ".gfs") {
            files.push_back(file);
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& file : files) {
        ScriptFile script;
        script.file = file;
        script.relative = "scripts/" + path_text(file.filename());
        script.name = path_text(file.stem());
        std::string read_error;
        const auto text = read_text_file(file, &read_error);
        if (!text) {
            script.lines = {std::format("# cannot read file: {}", read_error)};
        } else {
            script.lines = split_lines(*text);
        }
        scripts_.push_back(std::move(script));
    }
    clamp_selection(script_sel_, script_scroll_,
                    static_cast<int>(scripts_.size()), visible_list_rows());
}

void Studio::Impl::open_script(int index) {
    if (index < 0 || index >= static_cast<int>(scripts_.size())) {
        return;
    }
    script_index_ = index;
    script_line_ = 0;
    script_scroll_line_ = 0;
    screen_ = Screen::ScriptEditor;
    note_status(trf("studio.editing_script",
                    scripts_[static_cast<std::size_t>(index)].relative));
}

void Studio::Impl::add_script() {
    open_text_input(tr("studio.new_script_title"),
                    tr("studio.new_script_prompt"), "", "new_script_id");
}

void Studio::Impl::delete_script(int index) {
    if (index < 0 || index >= static_cast<int>(scripts_.size())) {
        return;
    }
    open_choice(
        tr("studio.delete_script_title"),
        trf("studio.delete_script_prompt",
            scripts_[static_cast<std::size_t>(index)].relative),
        {tr("studio.delete"), tr("studio.cancel")}, 0, "delete_script", index);
}

void Studio::Impl::script_insert_line() {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        return;
    }
    ScriptFile& script = scripts_[static_cast<std::size_t>(script_index_)];
    const int at = script.lines.empty() ? 0 : script_line_ + 1;
    open_text_input(
        tr("studio.insert_line_title"),
        trf("studio.insert_line_prompt",
            std::min(at + 1,
                     static_cast<int>(script.lines.size()) + 1)),
        "", "insert_script_line", at);
}

void Studio::Impl::script_edit_line() {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        return;
    }
    ScriptFile& script = scripts_[static_cast<std::size_t>(script_index_)];
    if (script.lines.empty()) {
        script.lines.emplace_back();
    }
    script_line_ =
        std::clamp(script_line_, 0, static_cast<int>(script.lines.size()) - 1);
    open_text_input(
        tr("studio.edit_line_title"),
        trf("studio.edit_line_prompt", script_line_ + 1),
        script.lines[static_cast<std::size_t>(script_line_)],
        "edit_script_line", script_line_);
}

void Studio::Impl::script_delete_line() {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        return;
    }
    ScriptFile& script = scripts_[static_cast<std::size_t>(script_index_)];
    if (script.lines.empty()) {
        return;
    }
    script_line_ =
        std::clamp(script_line_, 0, static_cast<int>(script.lines.size()) - 1);
    open_choice(
        tr("studio.delete_line_title"),
        trf("studio.delete_line_prompt", script_line_ + 1),
        {tr("studio.delete"), tr("studio.cancel")}, 0, "delete_script_line", script_line_);
}

std::string Studio::Impl::script_edit_context() const {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        return tr("studio.no_script");
    }
    const ScriptFile& script = scripts_[static_cast<std::size_t>(script_index_)];
    return trf("studio.script_context", script.relative, script_line_ + 1,
               script.lines.size()) +
           (script.dirty ? "  *" : "");
}

// ---------------------------------------------------------------------------
// Data list editors
// ---------------------------------------------------------------------------

Value* Studio::Impl::category_array(int category) {
    if (category < 0 || category >= static_cast<int>(categories_.size())) {
        return nullptr;
    }
    return ensure_array_member(manifest_, categories_[static_cast<std::size_t>(
                                               category)]
                                               .list_key);
}

const Value* Studio::Impl::category_array(int category) const {
    if (category < 0 || category >= static_cast<int>(categories_.size())) {
        return nullptr;
    }
    return find_member(manifest_, categories_[static_cast<std::size_t>(category)]
                                      .list_key);
}

std::string Studio::Impl::entry_label(int category, const Value& entry) const {
    (void)category;
    if (!entry.is_object()) {
        return tr("studio.invalid_entry");
    }
    const std::string id = dom_string(entry, "id");
    const std::string name = dom_string(entry, "name");
    if (!id.empty() && !name.empty() && id != name) {
        return std::format("{}  \u2014  {}", id, name);
    }
    if (!id.empty()) {
        return id;
    }
    return name.empty() ? tr("studio.unnamed") : name;
}

std::vector<std::string> Studio::Impl::entry_rows(int category) const {
    std::vector<std::string> rows;
    const Value* array = category_array(category);
    if (!array || !array->is_array()) {
        return rows;
    }
    for (const Value& entry : array->array_items()) {
        rows.push_back(entry_label(category, entry));
    }
    return rows;
}

int Studio::Impl::find_entry_by_id(int category, std::string_view id) const {
    const Value* array = category_array(category);
    if (!array || !array->is_array()) {
        return -1;
    }
    for (std::size_t index = 0; index < array->size(); ++index) {
        if (dom_string((*array)[index], "id") == id) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void Studio::Impl::add_entry(int category) {
    if (category < 0 || category >= static_cast<int>(categories_.size())) {
        return;
    }
    Value* array = category_array(category);
    if (!array) {
        return;
    }
    const CategoryDef& def = categories_[static_cast<std::size_t>(category)];
    const int ordinal = static_cast<int>(array->size()) + 1;
    Value entry = def.make_default ? def.make_default(manifest_, ordinal)
                                   : Value::make_object();
    array->push(std::move(entry));
    manifest_dirty_ = true;
    entry_sel_ = static_cast<int>(array->size()) - 1;
    toast(trf("studio.added", def.singular));
    open_entry_form(category, entry_sel_);
}

void Studio::Impl::delete_entry(int category, int index) {
    if (category < 0 || category >= static_cast<int>(categories_.size())) {
        return;
    }
    Value* array = category_array(category);
    if (!array || !array->is_array() || index < 0 ||
        index >= static_cast<int>(array->size())) {
        return;
    }
    auto& items = array->array_items();
    items.erase(items.begin() + index);
    manifest_dirty_ = true;
    clamp_selection(entry_sel_, entry_scroll_, static_cast<int>(items.size()),
                    visible_list_rows());
    toast(trf("studio.deleted",
              categories_[static_cast<std::size_t>(category)].singular));
}

void Studio::Impl::open_data_list() {
    screen_ = Screen::DataList;
    clamp_selection(data_sel_, data_scroll_,
                    static_cast<int>(categories_.size()),
                    visible_list_rows());
}

void Studio::Impl::open_category(int category) {
    if (category < 0 || category >= static_cast<int>(categories_.size())) {
        return;
    }
    screen_ = Screen::EntryList;
    entry_sel_ = 0;
    entry_scroll_ = 0;
    data_sel_ = category;
    clamp_selection(entry_sel_, entry_scroll_,
                    static_cast<int>(entry_rows(category).size()),
                    visible_list_rows());
    note_status(trf("studio.editor_status",
                    categories_[static_cast<std::size_t>(category)].label));
}

void Studio::Impl::category_counts(std::string& summary) const {
    std::string text;
    for (const CategoryDef& category : categories_) {
        const Value* array = find_member(manifest_, category.list_key);
        const std::size_t count =
            (array && array->is_array()) ? array->size() : 0;
        if (!text.empty()) {
            text += "  ";
        }
        text += trf("studio.count_entry", category.label, count);
    }
    summary = std::move(text);
}

// ---------------------------------------------------------------------------
// Forms
// ---------------------------------------------------------------------------

Value* Studio::Impl::form_root() {
    switch (form_.source) {
    case FormSource::Manifest:
        return &manifest_;
    case FormSource::Entry: {
        const Value* array = category_array(form_.category);
        if (!array || !array->is_array() || form_.entry < 0 ||
            form_.entry >= static_cast<int>(array->size())) {
            return nullptr;
        }
        return &category_array(form_.category)->array_items()[static_cast<
            std::size_t>(form_.entry)];
    }
    case FormSource::MapEntity: {
        if (form_.map < 0 || form_.map >= static_cast<int>(maps_.size())) {
            return nullptr;
        }
        MapFile& map = maps_[static_cast<std::size_t>(form_.map)];
        Value* array = entity_array(map, form_.entity_kind);
        if (!array || !array->is_array() || form_.entity < 0 ||
            form_.entity >= static_cast<int>(array->size())) {
            return nullptr;
        }
        return &array->array_items()[static_cast<std::size_t>(form_.entity)];
    }
    case FormSource::None:
    default:
        return nullptr;
    }
}

const Value* Studio::Impl::form_root() const {
    switch (form_.source) {
    case FormSource::Manifest:
        return &manifest_;
    case FormSource::Entry: {
        const Value* array = category_array(form_.category);
        if (!array || !array->is_array()) {
            return nullptr;
        }
        return array->at(static_cast<std::size_t>(form_.entry));
    }
    case FormSource::MapEntity: {
        if (form_.map < 0 || form_.map >= static_cast<int>(maps_.size())) {
            return nullptr;
        }
        const MapFile& map = maps_[static_cast<std::size_t>(form_.map)];
        const Value* array = entity_array(map, form_.entity_kind);
        if (!array || !array->is_array()) {
            return nullptr;
        }
        return array->at(static_cast<std::size_t>(form_.entity));
    }
    case FormSource::None:
    default:
        return nullptr;
    }
}

void Studio::Impl::open_form(FormState form) {
    form_ = std::move(form);
    screen_ = Screen::Form;
    form_.selected = std::clamp(
        form_.selected, 0, std::max(0, static_cast<int>(form_.fields.size()) - 1));
    // Skip leading headings.
    while (form_.selected < static_cast<int>(form_.fields.size()) &&
           form_.fields[static_cast<std::size_t>(form_.selected)].kind ==
               FieldKind::Heading) {
        ++form_.selected;
    }
    if (form_.selected >= static_cast<int>(form_.fields.size())) {
        for (int index = static_cast<int>(form_.fields.size()) - 1; index >= 0;
             --index) {
            if (form_.fields[static_cast<std::size_t>(index)].kind !=
                FieldKind::Heading) {
                form_.selected = index;
                break;
            }
        }
    }
    form_.scroll = 0;
}

void Studio::Impl::form_mark_dirty() {
    switch (form_.source) {
    case FormSource::Manifest:
    case FormSource::Entry:
        manifest_dirty_ = true;
        break;
    case FormSource::MapEntity:
        if (form_.map >= 0 && form_.map < static_cast<int>(maps_.size())) {
            maps_[static_cast<std::size_t>(form_.map)].dirty = true;
        }
        break;
    case FormSource::None:
    default:
        break;
    }
}

void Studio::Impl::form_move(int delta) {
    if (form_.fields.empty()) {
        return;
    }
    const int direction = delta > 0 ? 1 : -1;
    int steps = std::abs(delta);
    int selected = form_.selected;
    while (steps > 0) {
        int candidate = selected + direction;
        while (candidate >= 0 && candidate < static_cast<int>(form_.fields.size()) &&
               form_.fields[static_cast<std::size_t>(candidate)].kind ==
                   FieldKind::Heading) {
            candidate += direction;
        }
        if (candidate < 0 || candidate >= static_cast<int>(form_.fields.size())) {
            break;
        }
        selected = candidate;
        --steps;
    }
    form_.selected = selected;
}

void Studio::Impl::form_edit_selected() {
    if (form_.fields.empty() || form_.selected < 0 ||
        form_.selected >= static_cast<int>(form_.fields.size())) {
        return;
    }
    const FormField& field =
        form_.fields[static_cast<std::size_t>(form_.selected)];
    if (field.kind == FieldKind::Heading) {
        return;
    }
    Value* root = form_root();
    if (!root) {
        publish_result(false, tr("studio.entry_missing"));
        return;
    }
    switch (field.kind) {
    case FieldKind::Bool: {
        const bool current = dom_bool(*root, field.path, false);
        dom_set_bool(*root, field.path, !current);
        form_mark_dirty();
        note_status(trf("studio.field_set", field.label,
                        !current ? tr("studio.value.yes")
                                 : tr("studio.value.no")));
        break;
    }
    case FieldKind::Enum: {
        const std::string current = dom_string(*root, field.path);
        int index = 0;
        for (std::size_t i = 0; i < field.choices.size(); ++i) {
            if (field.choices[i] == current) {
                index = static_cast<int>(i);
                break;
            }
        }
        open_choice(field.label, tr("studio.choose_value"), field.choices,
                    index, "form_enum", form_.selected);
        break;
    }
    case FieldKind::Int:
        open_text_input(field.label, tr("studio.integer_value"),
                        value_edit_text(*root, field), "form_int",
                        form_.selected);
        break;
    case FieldKind::StringList:
        open_text_input(field.label, tr("studio.comma_values"),
                        value_edit_text(*root, field), "form_list",
                        form_.selected);
        break;
    case FieldKind::Text:
        open_text_input(field.label, tr("studio.value"),
                        value_edit_text(*root, field), "form_text",
                        form_.selected);
        break;
    case FieldKind::Heading:
    default:
        break;
    }
}

bool Studio::Impl::apply_field_text(int field_index, std::string_view text) {
    if (field_index < 0 ||
        field_index >= static_cast<int>(form_.fields.size())) {
        return false;
    }
    const FormField& field =
        form_.fields[static_cast<std::size_t>(field_index)];
    Value* root = form_root();
    if (!root) {
        return false;
    }
    const std::string trimmed = trim_copy(text);
    switch (field.kind) {
    case FieldKind::Int: {
        int value = 0;
        const char* begin = trimmed.data();
        const char* end = begin + trimmed.size();
        const auto parsed = std::from_chars(begin, end, value);
        if (trimmed.empty() || parsed.ec != std::errc{} ||
            parsed.ptr != end) {
            toast(trf("studio.integer_required", field.label));
            return false;
        }
        value = std::clamp(value, field.min_value, field.max_value);
        dom_set_int(*root, field.path, value);
        form_mark_dirty();
        note_status(trf("studio.field_set", field.label, value));
        return true;
    }
    case FieldKind::StringList: {
        const std::vector<std::string> values = split_csv(trimmed);
        dom_set_string_list(*root, field.path, values);
        form_mark_dirty();
        note_status(
            trf("studio.field_value_count", field.label, values.size()));
        return true;
    }
    case FieldKind::Text:
        dom_set_string(*root, field.path, trimmed);
        form_mark_dirty();
        note_status(trf("studio.field_updated", field.label));
        return true;
    case FieldKind::Bool:
    case FieldKind::Enum:
    case FieldKind::Heading:
    default:
        return false;
    }
}

void Studio::Impl::open_entry_form(int category, int entry) {
    const Value* array = category_array(category);
    if (!array || !array->is_array() || entry < 0 ||
        entry >= static_cast<int>(array->size())) {
        return;
    }
    FormState form;
    form.source = FormSource::Entry;
    form.category = category;
    form.entry = entry;
    form.fields = categories_[static_cast<std::size_t>(category)].fields;
    const std::string label =
        entry_label(category, (*array)[static_cast<std::size_t>(entry)]);
    form.title = trf(
        "studio.entry_form_title",
        categories_[static_cast<std::size_t>(category)].singular, label);
    form.selected = 0;
    form.scroll = 0;
    open_form(std::move(form));
}

void Studio::Impl::open_manifest_form() {
    FormState form;
    form.source = FormSource::Manifest;
    form.fields = manifest_fields();
    form.title = tr("studio.manifest_editor");
    form.selected = 0;
    form.scroll = 0;
    open_form(std::move(form));
}

void Studio::Impl::open_overview() {
    screen_ = Screen::Overview;
    overview_sel_ = std::clamp(overview_sel_, 0, 8);
}

// ---------------------------------------------------------------------------
// Modal dialogs
// ---------------------------------------------------------------------------

void Studio::Impl::open_text_input(std::string title, std::string prompt,
                                   std::string initial, std::string action,
                                   int a, int b) {
    modal_ = Modal{};
    modal_.kind = ModalKind::TextInput;
    modal_.title = std::move(title);
    modal_.prompt = std::move(prompt);
    modal_.action = std::move(action);
    modal_.a = a;
    modal_.b = b;
    modal_.hint = tr("studio.hint.text_input");
    modal_.text = utf8_decode(initial);
    if (static_cast<int>(modal_.text.size()) > kMaxTextInput) {
        modal_.text.resize(static_cast<std::size_t>(kMaxTextInput));
    }
    modal_.cursor = modal_.text.size();
}

void Studio::Impl::open_choice(std::string title, std::string prompt,
                               std::vector<std::string> choices, int current,
                               std::string action, int a, int b) {
    modal_ = Modal{};
    modal_.kind = ModalKind::Choice;
    modal_.title = std::move(title);
    modal_.prompt = std::move(prompt);
    modal_.action = std::move(action);
    modal_.a = a;
    modal_.b = b;
    modal_.choices = std::move(choices);
    if (modal_.choices.empty()) {
        modal_.choices.push_back(tr("studio.ok"));
    }
    modal_.choice =
        std::clamp(current, 0, static_cast<int>(modal_.choices.size()) - 1);
    modal_.hint = tr("studio.hint.choice");
}

void Studio::Impl::open_errors(std::string title,
                               std::vector<std::string> lines) {
    modal_ = Modal{};
    modal_.kind = ModalKind::Errors;
    modal_.title = std::move(title);
    if (lines.empty()) {
        lines.push_back(tr("studio.unknown_error"));
    }
    modal_.lines = std::move(lines);
    modal_.hint = tr("studio.hint.errors");
}

void Studio::Impl::open_help() {
    modal_ = Modal{};
    modal_.kind = ModalKind::Help;
    modal_.title = tr("studio.help_title");
    modal_.lines = {
        tr("studio.help.intro"),
        "",
        tr("studio.help.global"),
        tr("studio.help.f1"),
        tr("studio.help.f2"),
        tr("studio.help.f3"),
        tr("studio.help.f4"),
        tr("studio.help.f5"),
        tr("studio.help.f678"),
        tr("studio.help.f10"),
        "",
        tr("studio.help.project_list"),
        tr("studio.help.project_keys"),
        tr("studio.help.project_rescan"),
        "",
        tr("studio.help.forms"),
        tr("studio.help.form_keys"),
        tr("studio.help.form_text1"),
        tr("studio.help.form_text2"),
        tr("studio.help.form_enum"),
        "",
        tr("studio.help.data_editors"),
        tr("studio.help.data_keys"),
        "",
        tr("studio.help.map_editor"),
        tr("studio.help.map_keys"),
        tr("studio.help.map_tab"),
        tr("studio.help.map_use"),
        tr("studio.help.map_delete"),
        tr("studio.help.map_save"),
        tr("studio.help.map_palette"),
        "",
        tr("studio.help.script_editor"),
        tr("studio.help.script_move"),
        tr("studio.help.script_enter"),
        tr("studio.help.script_delete"),
        "",
        tr("studio.help.mouse"),
        "",
        tr("studio.help.packages1"),
        tr("studio.help.packages2"),
    };
    modal_.hint = tr("studio.hint.errors");
}

void Studio::Impl::close_modal() {
    modal_ = Modal{};
}

void Studio::Impl::modal_move(int delta) {
    if (modal_.kind == ModalKind::Choice) {
        modal_.choice = std::clamp(modal_.choice + delta, 0,
                                   static_cast<int>(modal_.choices.size()) - 1);
        return;
    }
    const int max_scroll =
        std::max(0, static_cast<int>(modal_.lines.size()) - 1);
    modal_.scroll = std::clamp(modal_.scroll + delta, 0, max_scroll);
}

void Studio::Impl::handle_modal_key(const KeyEvent& event) {
    switch (modal_.kind) {
    case ModalKind::None:
        return;
    case ModalKind::TextInput: {
        switch (event.key) {
        case Key::Escape:
            close_modal();
            return;
        case Key::Enter:
            modal_confirm();
            return;
        case Key::Backspace:
            if (modal_.cursor > 0) {
                modal_.text.erase(modal_.cursor - 1, 1);
                --modal_.cursor;
            }
            return;
        case Key::Delete:
            if (modal_.cursor < modal_.text.size()) {
                modal_.text.erase(modal_.cursor, 1);
            }
            return;
        case Key::Left:
            if (modal_.cursor > 0) {
                --modal_.cursor;
            }
            return;
        case Key::Right:
            if (modal_.cursor < modal_.text.size()) {
                ++modal_.cursor;
            }
            return;
        case Key::Home:
            modal_.cursor = 0;
            return;
        case Key::End:
            modal_.cursor = modal_.text.size();
            return;
        case Key::Space:
            if (static_cast<int>(modal_.text.size()) < kMaxTextInput) {
                modal_.text.insert(modal_.text.begin() +
                                       static_cast<std::ptrdiff_t>(
                                           modal_.cursor),
                                   U' ');
                ++modal_.cursor;
            }
            return;
        case Key::Char: {
            const char32_t ch = event.ch;
            const bool valid =
                ch >= 32 && ch != 127 && ch <= 0x10FFFF &&
                !(ch >= 0xD800 && ch <= 0xDFFF);
            if (valid &&
                static_cast<int>(modal_.text.size()) < kMaxTextInput) {
                modal_.text.insert(modal_.text.begin() +
                                       static_cast<std::ptrdiff_t>(
                                           modal_.cursor),
                                   ch);
                ++modal_.cursor;
            }
            return;
        }
        default:
            return;
        }
    }
    case ModalKind::Choice: {
        if (event.key == Key::Escape) {
            close_modal();
            return;
        }
        if (event.key == Key::Enter) {
            modal_confirm();
            return;
        }
        if (event.key == Key::Up) {
            modal_move(-1);
        } else if (event.key == Key::Down) {
            modal_move(1);
        } else if (event.key == Key::PageUp) {
            modal_move(-5);
        } else if (event.key == Key::PageDown) {
            modal_move(5);
        } else if (event.key == Key::Home) {
            modal_.choice = 0;
        } else if (event.key == Key::End) {
            modal_.choice = static_cast<int>(modal_.choices.size()) - 1;
        }
        return;
    }
    case ModalKind::Errors:
    case ModalKind::Help: {
        if (event.key == Key::Escape || event.key == Key::Enter) {
            close_modal();
            return;
        }
        if (event.key == Key::Up) {
            modal_move(-1);
        } else if (event.key == Key::Down) {
            modal_move(1);
        } else if (event.key == Key::PageUp) {
            modal_move(-10);
        } else if (event.key == Key::PageDown) {
            modal_move(10);
        } else if (event.key == Key::Home) {
            modal_.scroll = 0;
        } else if (event.key == Key::End) {
            modal_.scroll = std::max(
                0, static_cast<int>(modal_.lines.size()) - 1);
        }
        return;
    }
    }
}

void Studio::Impl::modal_confirm() {
    switch (modal_.kind) {
    case ModalKind::TextInput: {
        const std::string text = utf8_encode(modal_.text);
        const std::string action = modal_.action;
        const int a = modal_.a;
        if (action == "new_project_id") {
            if (!valid_project_slug(trim_copy(text))) {
                toast(tr("studio.project_id_toast"));
                return;
            }
            pending_project_id_ = trim_copy(text);
            open_text_input(tr("studio.new_project_title"),
                            tr("studio.project_title_prompt"), "",
                            "new_project_title");
            return;
        }
        if (action == "new_project_title") {
            const std::string title = trim_copy(text);
            if (title.empty()) {
                toast(tr("studio.project_title_empty"));
                return;
            }
            const std::string id = pending_project_id_;
            pending_project_id_.clear();
            close_modal();
            create_project(id, title);
            return;
        }
        if (action == "new_map_id") {
            const std::string id = trim_copy(text);
            if (!valid_project_slug(id)) {
                toast(tr("studio.map_id_slug_toast"));
                return;
            }
            for (const MapFile& map : maps_) {
                if (map.id == id) {
                    toast(trf("studio.map_exists", id));
                    return;
                }
            }
            const std::filesystem::path file =
                project_dir_ / "maps" / (id + ".json");
            std::error_code code;
            if (std::filesystem::exists(file, code)) {
                toast(trf("studio.map_file_exists", id));
                return;
            }
            std::string error;
            const Value doc = make_new_map_doc(id, title_from_slug(id));
            if (!write_text_file(file, json::dump(doc) + "\n", &error)) {
                toast(trf("studio.cannot_create_map", error));
                return;
            }
            close_modal();
            maps_.push_back(load_map_file(file));
            std::sort(maps_.begin(), maps_.end(),
                      [](const MapFile& left, const MapFile& right) {
                          return left.id < right.id;
                      });
            for (std::size_t index = 0; index < maps_.size(); ++index) {
                if (maps_[index].id == id) {
                    map_sel_ = static_cast<int>(index);
                    break;
                }
            }
            open_map(map_sel_);
            toast(trf("studio.created_map", id));
            return;
        }
        if (action == "new_script_id") {
            const std::string id = trim_copy(text);
            if (!valid_project_slug(id)) {
                toast(tr("studio.script_slug_toast"));
                return;
            }
            for (const ScriptFile& script : scripts_) {
                if (script.name == id) {
                    toast(trf("studio.script_exists", id));
                    return;
                }
            }
            const std::filesystem::path file =
                project_dir_ / "scripts" / (id + ".gfs");
            std::error_code code;
            if (std::filesystem::exists(file, code)) {
                toast(trf("studio.script_file_exists", id));
                return;
            }
            const std::string contents =
                std::format("# scripts/{}.gfs\n"
                            "say \"Narrator\" \"A new scene begins.\"\n",
                            id);
            std::string error;
            if (!write_text_file(file, contents, &error)) {
                toast(trf("studio.cannot_create_script", error));
                return;
            }
            close_modal();
            ScriptFile script;
            script.file = file;
            script.relative = std::format("scripts/{}.gfs", id);
            script.name = id;
            script.lines = split_lines(contents);
            scripts_.push_back(std::move(script));
            std::sort(scripts_.begin(), scripts_.end(),
                      [](const ScriptFile& left, const ScriptFile& right) {
                          return left.name < right.name;
                      });
            for (std::size_t index = 0; index < scripts_.size(); ++index) {
                if (scripts_[index].name == id) {
                    script_sel_ = static_cast<int>(index);
                    break;
                }
            }
            open_script(script_sel_);
            toast(trf("studio.created_script", id));
            return;
        }
        if (action == "insert_script_line" || action == "edit_script_line") {
            if (script_index_ < 0 ||
                script_index_ >= static_cast<int>(scripts_.size())) {
                close_modal();
                return;
            }
            ScriptFile& script =
                scripts_[static_cast<std::size_t>(script_index_)];
            close_modal();
            if (action == "insert_script_line") {
                const int at = std::clamp(
                    a, 0, static_cast<int>(script.lines.size()));
                script.lines.insert(script.lines.begin() + at, text);
                script_line_ = at;
            } else {
                if (script.lines.empty()) {
                    return;
                }
                const int at = std::clamp(
                    a, 0, static_cast<int>(script.lines.size()) - 1);
                script.lines[static_cast<std::size_t>(at)] = text;
                script_line_ = at;
            }
            script.dirty = true;
            status_text_ = trf("studio.edited", script.relative);
            last_action_ok_ = true;
            last_action_message_ = status_text_;
            return;
        }
        if (action == "form_text" || action == "form_int" ||
            action == "form_list") {
            if (apply_field_text(a, text)) {
                close_modal();
            }
            return;
        }
        close_modal();
        return;
    }
    case ModalKind::Choice: {
        const std::string action = modal_.action;
        const int choice = modal_.choice;
        const int a = modal_.a;
        const int b = modal_.b;
        if (action == "form_enum") {
            if (a < 0 || a >= static_cast<int>(form_.fields.size())) {
                close_modal();
                return;
            }
            const FormField& field = form_.fields[static_cast<std::size_t>(a)];
            Value* root = form_root();
            const int index = std::clamp(
                choice, 0, static_cast<int>(field.choices.size()) - 1);
            if (root && !field.choices.empty()) {
                dom_set_string(*root, field.path, field.choices[
                                                       static_cast<std::size_t>(
                                                           index)]);
                form_mark_dirty();
                note_status(
                    trf("studio.field_set", field.label,
                        field.choices[static_cast<std::size_t>(index)]));
            }
            close_modal();
            return;
        }
        if (action == "choose_palette") {
            MapFile* map = current_map();
            if (map && choice >= 0 &&
                choice < static_cast<int>(map->legend_keys.size())) {
                palette_index_ = choice;
                note_status(trf("studio.palette_selected",
                                 utf8_encode(palette_key())));
            }
            close_modal();
            return;
        }
        if (action == "quit_confirm") {
            if (choice == 0) {
                if (!save_all()) {
                    return; // error modal is showing
                }
                close_modal();
                outcome_ = StudioOutcome::Quit;
                return;
            }
            if (choice == 1) {
                close_modal();
                outcome_ = StudioOutcome::Quit;
                return;
            }
            close_modal();
            return;
        }
        if (action == "close_project_confirm") {
            if (choice == 0) {
                if (!save_all()) {
                    return;
                }
                close_modal();
                close_project();
                return;
            }
            if (choice == 1) {
                close_modal();
                close_project();
                return;
            }
            close_modal();
            return;
        }
        if (action == "delete_entity") {
            if (choice != 0) {
                close_modal();
                return;
            }
            MapFile* map = current_map();
            if (map) {
                Value* array = entity_array(*map, a);
                if (array && array->is_array() && b >= 0 &&
                    b < static_cast<int>(array->size())) {
                    array->array_items().erase(array->array_items().begin() + b);
                    map->dirty = true;
                    toast(trf("studio.removed", entity_kind_name(a)));
                }
            }
            close_modal();
            return;
        }
        if (action == "delete_map") {
            if (choice != 0) {
                close_modal();
                return;
            }
            if (a >= 0 && a < static_cast<int>(maps_.size())) {
                std::error_code code;
                std::filesystem::remove(maps_[static_cast<std::size_t>(a)].file,
                                        code);
                maps_.erase(maps_.begin() + a);
                map_index_ = -1;
                clamp_selection(map_sel_, map_scroll_,
                                static_cast<int>(maps_.size()),
                                visible_list_rows());
                toast(tr("studio.map_deleted"));
            }
            close_modal();
            return;
        }
        if (action == "delete_script") {
            if (choice != 0) {
                close_modal();
                return;
            }
            if (a >= 0 && a < static_cast<int>(scripts_.size())) {
                std::error_code code;
                std::filesystem::remove(
                    scripts_[static_cast<std::size_t>(a)].file, code);
                scripts_.erase(scripts_.begin() + a);
                script_index_ = -1;
                clamp_selection(script_sel_, script_scroll_,
                                static_cast<int>(scripts_.size()),
                                visible_list_rows());
                toast(tr("studio.script_deleted"));
            }
            close_modal();
            return;
        }
        if (action == "delete_entry") {
            if (choice != 0) {
                close_modal();
                return;
            }
            close_modal();
            delete_entry(a, b);
            return;
        }
        if (action == "delete_script_line") {
            if (choice != 0) {
                close_modal();
                return;
            }
            close_modal();
            if (script_index_ >= 0 &&
                script_index_ < static_cast<int>(scripts_.size())) {
                ScriptFile& script =
                    scripts_[static_cast<std::size_t>(script_index_)];
                if (a >= 0 && a < static_cast<int>(script.lines.size())) {
                    script.lines.erase(script.lines.begin() + a);
                    script.dirty = true;
                    script_line_ = std::clamp(
                        script_line_, 0,
                        std::max(0, static_cast<int>(script.lines.size()) - 1));
                    toast(tr("studio.line_deleted"));
                }
            }
            return;
        }
        if (action == "script_back") {
            ScriptFile* script =
                (script_index_ >= 0 &&
                 script_index_ < static_cast<int>(scripts_.size()))
                    ? &scripts_[static_cast<std::size_t>(script_index_)]
                    : nullptr;
            if (choice == 0 && script) {
                if (!save_script(*script)) {
                    return;
                }
                close_modal();
                screen_ = Screen::ScriptList;
                toast(tr("studio.script_saved"));
                return;
            }
            if (choice == 1 && script) {
                std::error_code code;
                const auto text = read_text_file(script->file, nullptr);
                if (text) {
                    script->lines = split_lines(*text);
                }
                script->dirty = false;
                close_modal();
                screen_ = Screen::ScriptList;
                return;
            }
            close_modal();
            return;
        }
        if (action == "map_back") {
            MapFile* map = current_map();
            if (choice == 0 && map) {
                if (!save_map(*map)) {
                    return;
                }
                close_modal();
                screen_ = Screen::MapList;
                toast(tr("studio.map_saved"));
                return;
            }
            if (choice == 1 && map) {
                const std::filesystem::path file = map->file;
                *map = load_map_file(file);
                clamp_selection(map_sel_, map_scroll_,
                                static_cast<int>(maps_.size()),
                                visible_list_rows());
                close_modal();
                screen_ = Screen::MapList;
                return;
            }
            close_modal();
            return;
        }
        close_modal();
        return;
    }
    case ModalKind::Errors:
    case ModalKind::Help:
        close_modal();
        return;
    case ModalKind::None:
    default:
        return;
    }
}

// ---------------------------------------------------------------------------
// Global key dispatch and per-screen handlers
// ---------------------------------------------------------------------------

void Studio::Impl::request_quit() {
    if (has_project_ && project_dirty()) {
        open_choice(tr("studio.unsaved_title"),
                    tr("studio.quit_prompt"),
                    {tr("studio.quit_save"), tr("studio.quit_discard"), tr("studio.cancel")}, 0,
                    "quit_confirm");
        return;
    }
    outcome_ = StudioOutcome::Quit;
}

void Studio::Impl::request_close_project() {
    if (!has_project_) {
        screen_ = Screen::ProjectList;
        return;
    }
    if (project_dirty()) {
        open_choice(tr("studio.unsaved_title"),
                    tr("studio.close_prompt"),
                    {tr("studio.close_save"), tr("studio.close_discard"), tr("studio.cancel")}, 0,
                    "close_project_confirm");
        return;
    }
    close_project();
}

void Studio::Impl::handle_key(const KeyEvent& event) {
    if (modal_.kind != ModalKind::None) {
        handle_modal_key(event);
        return;
    }
    if (terminal_too_small()) {
        if (event.key == Key::F10 || event.is('q') ||
            event.key == Key::Escape) {
            request_quit();
        }
        return;
    }
    const bool editing_screen =
        screen_ == Screen::Form || screen_ == Screen::MapEditor ||
        screen_ == Screen::ScriptEditor;
    switch (event.key) {
    case Key::F1:
        open_help();
        return;
    case Key::F2:
        if (has_project_) {
            save_all();
        } else {
            toast(tr("studio.open_first"));
        }
        return;
    case Key::F3:
        run_validate();
        return;
    case Key::F4:
        run_pack();
        return;
    case Key::F5:
        run_playtest();
        return;
    case Key::F6:
        if (!has_project_) {
            toast(tr("studio.open_first"));
            return;
        }
        if (editing_screen) {
            toast(tr("studio.leave_editor"));
            return;
        }
        screen_ = Screen::MapList;
        clamp_selection(map_sel_, map_scroll_, static_cast<int>(maps_.size()),
                        visible_list_rows());
        note_status(tr("studio.map_list_status"));
        return;
    case Key::F7:
        if (!has_project_) {
            toast(tr("studio.open_first"));
            return;
        }
        if (editing_screen) {
            toast(tr("studio.leave_editor"));
            return;
        }
        screen_ = Screen::ScriptList;
        clamp_selection(script_sel_, script_scroll_,
                        static_cast<int>(scripts_.size()),
                        visible_list_rows());
        note_status(tr("studio.script_list_status"));
        return;
    case Key::F8:
        if (!has_project_) {
            toast(tr("studio.open_first"));
            return;
        }
        if (editing_screen) {
            toast(tr("studio.leave_editor"));
            return;
        }
        open_data_list();
        note_status(tr("studio.data_status"));
        return;
    case Key::F10:
        request_quit();
        return;
    default:
        break;
    }
    switch (screen_) {
    case Screen::ProjectList:
        handle_project_list_key(event);
        break;
    case Screen::Overview:
        handle_overview_key(event);
        break;
    case Screen::Form:
        handle_form_key(event);
        break;
    case Screen::DataList:
        handle_data_list_key(event);
        break;
    case Screen::EntryList:
        handle_entry_list_key(event);
        break;
    case Screen::MapList:
        handle_map_list_key(event);
        break;
    case Screen::MapEditor:
        handle_map_editor_key(event);
        break;
    case Screen::ScriptList:
        handle_script_list_key(event);
        break;
    case Screen::ScriptEditor:
        handle_script_editor_key(event);
        break;
    }
}

void Studio::Impl::handle_project_list_key(const KeyEvent& event) {
    const int count = static_cast<int>(projects_.size());
    const int visible = visible_list_rows();
    if (event.key == Key::Up || event.key == Key::PageUp) {
        project_sel_ -= event.key == Key::PageUp ? 5 : 1;
    } else if (event.key == Key::Down || event.key == Key::PageDown) {
        project_sel_ += event.key == Key::PageDown ? 5 : 1;
    } else if (event.key == Key::Home) {
        project_sel_ = 0;
    } else if (event.key == Key::End) {
        project_sel_ = count - 1;
    } else if (event.key == Key::Enter) {
        if (count == 0) {
            toast(tr("studio.no_projects_toast"));
            return;
        }
        clamp_selection(project_sel_, project_scroll_, count, visible);
        open_project(projects_[static_cast<std::size_t>(project_sel_)].dir);
    } else if (event.is('n')) {
        pending_project_id_.clear();
        open_text_input(tr("studio.new_project_title"),
                        tr("studio.project_id_prompt"), "",
                        "new_project_id");
    } else if (event.is('r')) {
        refresh_projects();
        toast(tr("studio.rescanned"));
    } else if (event.is('q') || event.key == Key::Escape) {
        request_quit();
    } else {
        return;
    }
    clamp_selection(project_sel_, project_scroll_, count, visible);
}

void Studio::Impl::handle_overview_key(const KeyEvent& event) {
    constexpr int kMenuCount = 9;
    if (event.key == Key::Up) {
        --overview_sel_;
    } else if (event.key == Key::Down) {
        ++overview_sel_;
    } else if (event.key == Key::PageUp) {
        overview_sel_ -= 3;
    } else if (event.key == Key::PageDown) {
        overview_sel_ += 3;
    } else if (event.key == Key::Home) {
        overview_sel_ = 0;
    } else if (event.key == Key::End) {
        overview_sel_ = kMenuCount - 1;
    } else if (event.key == Key::Escape) {
        request_close_project();
        return;
    } else if (event.key == Key::Enter) {
        switch (overview_sel_) {
        case 0:
            open_manifest_form();
            break;
        case 1:
            screen_ = Screen::MapList;
            clamp_selection(map_sel_, map_scroll_,
                            static_cast<int>(maps_.size()),
                            visible_list_rows());
            break;
        case 2:
            screen_ = Screen::ScriptList;
            clamp_selection(script_sel_, script_scroll_,
                            static_cast<int>(scripts_.size()),
                            visible_list_rows());
            break;
        case 3:
            open_data_list();
            break;
        case 4:
            run_validate();
            break;
        case 5:
            run_pack();
            break;
        case 6:
            run_playtest();
            break;
        case 7:
            save_all();
            break;
        case 8:
            request_close_project();
            break;
        default:
            break;
        }
        return;
    } else {
        return;
    }
    overview_sel_ = std::clamp(overview_sel_, 0, kMenuCount - 1);
}

void Studio::Impl::handle_form_key(const KeyEvent& event) {
    if (event.key == Key::Up) {
        form_move(-1);
    } else if (event.key == Key::Down) {
        form_move(1);
    } else if (event.key == Key::PageUp) {
        form_move(-8);
    } else if (event.key == Key::PageDown) {
        form_move(8);
    } else if (event.key == Key::Home || event.key == Key::End) {
        const int direction = event.key == Key::Home ? 1 : -1;
        int selected = event.key == Key::Home ? 0
                                             : static_cast<int>(
                                                   form_.fields.size()) -
                                                   1;
        while (selected >= 0 &&
               selected < static_cast<int>(form_.fields.size()) &&
               form_.fields[static_cast<std::size_t>(selected)].kind ==
                   FieldKind::Heading) {
            selected += direction;
        }
        if (selected >= 0 && selected < static_cast<int>(form_.fields.size())) {
            form_.selected = selected;
        }
    } else if (event.key == Key::Enter || event.key == Key::Space) {
        form_edit_selected();
    } else if (event.key == Key::Escape) {
        switch (form_.source) {
        case FormSource::Manifest:
            screen_ = Screen::Overview;
            break;
        case FormSource::Entry:
            screen_ = Screen::EntryList;
            break;
        case FormSource::MapEntity:
            screen_ = Screen::MapEditor;
            ensure_map_view();
            break;
        case FormSource::None:
        default:
            screen_ = Screen::Overview;
            break;
        }
    }
}

void Studio::Impl::handle_data_list_key(const KeyEvent& event) {
    const int count = static_cast<int>(categories_.size());
    const int visible = visible_list_rows();
    if (event.key == Key::Up) {
        --data_sel_;
    } else if (event.key == Key::Down) {
        ++data_sel_;
    } else if (event.key == Key::PageUp) {
        data_sel_ -= 5;
    } else if (event.key == Key::PageDown) {
        data_sel_ += 5;
    } else if (event.key == Key::Home) {
        data_sel_ = 0;
    } else if (event.key == Key::End) {
        data_sel_ = count - 1;
    } else if (event.key == Key::Enter) {
        clamp_selection(data_sel_, data_scroll_, count, visible);
        open_category(data_sel_);
    } else if (event.key == Key::Escape) {
        open_overview();
    } else {
        return;
    }
    clamp_selection(data_sel_, data_scroll_, count, visible);
}

void Studio::Impl::handle_entry_list_key(const KeyEvent& event) {
    const int category = data_sel_;
    const int count = static_cast<int>(entry_rows(category).size());
    const int visible = visible_list_rows();
    if (event.key == Key::Up) {
        --entry_sel_;
    } else if (event.key == Key::Down) {
        ++entry_sel_;
    } else if (event.key == Key::PageUp) {
        entry_sel_ -= 5;
    } else if (event.key == Key::PageDown) {
        entry_sel_ += 5;
    } else if (event.key == Key::Home) {
        entry_sel_ = 0;
    } else if (event.key == Key::End) {
        entry_sel_ = count - 1;
    } else if (event.key == Key::Enter) {
        if (count == 0) {
            toast(tr("studio.no_entries_toast"));
            return;
        }
        clamp_selection(entry_sel_, entry_scroll_, count, visible);
        open_entry_form(category, entry_sel_);
    } else if (event.is('a')) {
        add_entry(category);
    } else if (event.is('d')) {
        if (count == 0) {
            return;
        }
        clamp_selection(entry_sel_, entry_scroll_, count, visible);
        open_choice(
            trf("studio.delete_entry_title",
                categories_[static_cast<std::size_t>(category)].singular),
            trf("studio.delete_entry_prompt",
                entry_label(category,
                            (*category_array(category))[static_cast<std::size_t>(
                                entry_sel_)])),
                    {tr("studio.delete"), tr("studio.cancel")}, 0, "delete_entry", category,
                    entry_sel_);
    } else if (event.key == Key::Escape) {
        open_data_list();
    } else {
        return;
    }
    clamp_selection(entry_sel_, entry_scroll_, count, visible);
}

void Studio::Impl::handle_map_list_key(const KeyEvent& event) {
    const int count = static_cast<int>(maps_.size());
    const int visible = visible_list_rows();
    if (event.key == Key::Up) {
        --map_sel_;
    } else if (event.key == Key::Down) {
        ++map_sel_;
    } else if (event.key == Key::PageUp) {
        map_sel_ -= 5;
    } else if (event.key == Key::PageDown) {
        map_sel_ += 5;
    } else if (event.key == Key::Home) {
        map_sel_ = 0;
    } else if (event.key == Key::End) {
        map_sel_ = count - 1;
    } else if (event.key == Key::Enter) {
        if (count == 0) {
            toast(tr("studio.no_maps_toast"));
            return;
        }
        clamp_selection(map_sel_, map_scroll_, count, visible);
        open_map(map_sel_);
    } else if (event.is('a')) {
        add_map();
    } else if (event.is('d')) {
        if (count == 0) {
            return;
        }
        clamp_selection(map_sel_, map_scroll_, count, visible);
        delete_map(map_sel_);
    } else if (event.key == Key::Escape) {
        open_overview();
    } else {
        return;
    }
    clamp_selection(map_sel_, map_scroll_, count, visible);
}

void Studio::Impl::handle_map_editor_key(const KeyEvent& event) {
    MapFile* map = current_map();
    if (!map) {
        screen_ = Screen::MapList;
        return;
    }
    if (event.key == Key::Up) {
        --map_cursor_y_;
    } else if (event.key == Key::Down) {
        ++map_cursor_y_;
    } else if (event.key == Key::Left) {
        --map_cursor_x_;
    } else if (event.key == Key::Right) {
        ++map_cursor_x_;
    } else if (event.key == Key::Home) {
        map_cursor_x_ = 0;
    } else if (event.key == Key::End) {
        map_cursor_x_ = map->width() - 1;
    } else if (event.key == Key::PageUp) {
        map_cursor_y_ = 0;
    } else if (event.key == Key::PageDown) {
        map_cursor_y_ = map->height() - 1;
    } else if (event.key == Key::Tab) {
        map_tool_ = (map_tool_ + 1) % 5;
    } else if (event.key == Key::Char &&
               (event.ch >= U'1' && event.ch <= U'5')) {
        map_tool_ = static_cast<int>(event.ch - U'1');
    } else if (event.is('p')) {
        std::vector<std::string> choices;
        for (const char32_t key : map->legend_keys) {
            const auto info = map->legend.find(key);
            choices.push_back(std::format(
                "{}  {}  {}", utf8_encode(key),
                info == map->legend.end() ? "?" : info->second.glyph,
                info == map->legend.end() ? "" : info->second.name));
        }
        open_choice(tr("studio.legend_palette"), tr("studio.paint_tile"),
                    std::move(choices), palette_index_, "choose_palette");
    } else if (event.key == Key::Space || event.key == Key::Enter) {
        map_activate();
    } else if (event.key == Key::Delete || event.key == Key::Backspace) {
        if (map_tool_ >= 2) {
            map_delete_entity_at_cursor();
        } else {
            toast(tr("studio.remove_entity_tool"));
        }
    } else if (event.is('s')) {
        if (save_map(*map)) {
            toast(trf("studio.saved_file", map->relative));
        }
        return;
    } else if (event.key == Key::Escape) {
        if (map->dirty) {
            open_choice(tr("studio.unsaved_map_title"),
                        trf("studio.save_map_prompt", map->relative),
                        {tr("studio.save"), tr("studio.discard"), tr("studio.cancel")}, 0, "map_back");
        } else {
            screen_ = Screen::MapList;
        }
        return;
    } else if (event.key == Key::Char && (event.ch == U']' || event.ch == U'[')) {
        const int delta = event.ch == U']' ? 1 : -1;
        palette_index_ += delta;
        if (palette_index_ < 0) {
            palette_index_ =
                static_cast<int>(map->legend_keys.size()) - 1;
        }
        if (palette_index_ >= static_cast<int>(map->legend_keys.size())) {
            palette_index_ = 0;
        }
        note_status(trf("studio.palette_tile", utf8_encode(palette_key())));
        return;
    } else {
        return;
    }
    clamp_map_cursor();
    ensure_map_view();
}

void Studio::Impl::handle_script_list_key(const KeyEvent& event) {
    const int count = static_cast<int>(scripts_.size());
    const int visible = visible_list_rows();
    if (event.key == Key::Up) {
        --script_sel_;
    } else if (event.key == Key::Down) {
        ++script_sel_;
    } else if (event.key == Key::PageUp) {
        script_sel_ -= 5;
    } else if (event.key == Key::PageDown) {
        script_sel_ += 5;
    } else if (event.key == Key::Home) {
        script_sel_ = 0;
    } else if (event.key == Key::End) {
        script_sel_ = count - 1;
    } else if (event.key == Key::Enter) {
        if (count == 0) {
            toast(tr("studio.no_scripts_toast"));
            return;
        }
        clamp_selection(script_sel_, script_scroll_, count, visible);
        open_script(script_sel_);
    } else if (event.is('a')) {
        add_script();
    } else if (event.is('d')) {
        if (count == 0) {
            return;
        }
        clamp_selection(script_sel_, script_scroll_, count, visible);
        delete_script(script_sel_);
    } else if (event.key == Key::Escape) {
        open_overview();
    } else {
        return;
    }
    clamp_selection(script_sel_, script_scroll_, count, visible);
}

void Studio::Impl::handle_script_editor_key(const KeyEvent& event) {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        screen_ = Screen::ScriptList;
        return;
    }
    ScriptFile& script = scripts_[static_cast<std::size_t>(script_index_)];
    const int count = static_cast<int>(script.lines.size());
    if (event.key == Key::Up) {
        --script_line_;
    } else if (event.key == Key::Down) {
        ++script_line_;
    } else if (event.key == Key::PageUp) {
        script_line_ -= static_cast<int>(kScriptPageStep);
    } else if (event.key == Key::PageDown) {
        script_line_ += static_cast<int>(kScriptPageStep);
    } else if (event.key == Key::Home) {
        script_line_ = 0;
    } else if (event.key == Key::End) {
        script_line_ = count - 1;
    } else if (event.key == Key::Enter) {
        script_edit_line();
        return;
    } else if (event.is('i')) {
        script_insert_line();
        return;
    } else if (event.is('d')) {
        script_delete_line();
        return;
    } else if (event.is('s')) {
        if (save_script(script)) {
            toast(trf("studio.saved_file", script.relative));
        }
        return;
    } else if (event.key == Key::Escape) {
        if (script.dirty) {
            open_choice(tr("studio.unsaved_script_title"),
                        trf("studio.save_map_prompt", script.relative),
                        {tr("studio.save"), tr("studio.discard"), tr("studio.cancel")}, 0, "script_back");
        } else {
            screen_ = Screen::ScriptList;
        }
        return;
    } else {
        return;
    }
    script_line_ = std::clamp(script_line_, 0, std::max(0, count - 1));
}

// ---------------------------------------------------------------------------
// Mouse input
// ---------------------------------------------------------------------------

void Studio::Impl::add_hitbox(int x, int y, int w, int h, std::string action,
                              int a, int b) const {
    if (w <= 0 || h <= 0) {
        return;
    }
    HitBox box;
    box.x = x;
    box.y = y;
    box.w = w;
    box.h = h;
    box.action = std::move(action);
    box.a = a;
    box.b = b;
    hitboxes_.push_back(std::move(box));
}

void Studio::Impl::handle_mouse(const MouseEvent& event) {
    if (modal_.kind != ModalKind::None) {
        if (modal_.kind == ModalKind::Choice && !event.moved &&
            event.button == MouseButton::Left && event.pressed) {
            for (auto it = hitboxes_.rbegin(); it != hitboxes_.rend(); ++it) {
                const HitBox& box = *it;
                if (box.action != "modal_choice") {
                    continue;
                }
                if (event.x >= box.x && event.x < box.x + box.w &&
                    event.y >= box.y && event.y < box.y + box.h) {
                    if (modal_.choice == box.a) {
                        modal_confirm();
                    } else {
                        modal_.choice = box.a;
                    }
                    return;
                }
            }
        }
        return;
    }
    if (event.button == MouseButton::WheelUp ||
        event.button == MouseButton::WheelDown) {
        const bool up = event.button == MouseButton::WheelUp;
        handle_key(KeyEvent::special(up ? Key::Up : Key::Down));
        return;
    }
    if (event.moved || event.button != MouseButton::Left || !event.pressed) {
        return;
    }
    for (auto it = hitboxes_.rbegin(); it != hitboxes_.rend(); ++it) {
        const HitBox& box = *it;
        if (event.x >= box.x && event.x < box.x + box.w && event.y >= box.y &&
            event.y < box.y + box.h) {
            if (box.action == "footer") {
                if (box.a < 0) {
                    handle_key(KeyEvent::character(
                        static_cast<char32_t>(-box.a)));
                } else {
                    handle_key(KeyEvent::special(static_cast<Key>(box.a)));
                }
            } else if (box.action == "row") {
                int* selection = nullptr;
                switch (screen_) {
                case Screen::ProjectList:
                    selection = &project_sel_;
                    break;
                case Screen::Overview:
                    selection = &overview_sel_;
                    break;
                case Screen::DataList:
                    selection = &data_sel_;
                    break;
                case Screen::EntryList:
                    selection = &entry_sel_;
                    break;
                case Screen::MapList:
                    selection = &map_sel_;
                    break;
                case Screen::ScriptList:
                    selection = &script_sel_;
                    break;
                default:
                    break;
                }
                if (selection) {
                    const bool activate = *selection == box.a;
                    *selection = box.a;
                    if (activate) {
                        handle_key(KeyEvent::special(Key::Enter));
                    }
                }
            } else if (box.action == "cell") {
                const bool same =
                    map_cursor_x_ == box.a && map_cursor_y_ == box.b;
                map_cursor_x_ = box.a;
                map_cursor_y_ = box.b;
                clamp_map_cursor();
                if (same) {
                    map_activate();
                }
                ensure_map_view();
            } else if (box.action == "palette") {
                palette_index_ = box.a;
                note_status(
                    trf("studio.palette_tile", utf8_encode(palette_key())));
            } else if (box.action == "tool") {
                map_tool_ = box.a;
            } else if (box.action == "form_row") {
                const bool activate = form_.selected == box.a;
                form_.selected = box.a;
                if (activate) {
                    form_edit_selected();
                }
            } else if (box.action == "script_line") {
                script_line_ = box.a;
            } else if (box.action == "modal_choice") {
                if (modal_.kind == ModalKind::Choice) {
                    if (modal_.choice == box.a) {
                        modal_confirm();
                    } else {
                        modal_.choice = box.a;
                    }
                }
            }
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

void Studio::Impl::draw(Canvas& canvas) const {
    hitboxes_.clear();
    term_w_ = std::max(1, canvas.width());
    term_h_ = std::max(1, canvas.height());
    canvas.clear();
    if (terminal_too_small()) {
        draw_small_terminal(canvas);
        return;
    }
    draw_header(canvas);
    switch (screen_) {
    case Screen::ProjectList:
        draw_project_list(canvas);
        break;
    case Screen::Overview:
        draw_overview(canvas);
        break;
    case Screen::Form:
        draw_form(canvas);
        break;
    case Screen::DataList:
        draw_data_list(canvas);
        break;
    case Screen::EntryList:
        draw_entry_list(canvas);
        break;
    case Screen::MapList:
        draw_map_list(canvas);
        break;
    case Screen::MapEditor:
        draw_map_editor(canvas);
        break;
    case Screen::ScriptList:
        draw_script_list(canvas);
        break;
    case Screen::ScriptEditor:
        draw_script_editor(canvas);
        break;
    }
    draw_status_line(canvas);
    draw_footer(canvas);
    if (modal_.kind != ModalKind::None) {
        draw_modal(canvas);
    }
}

void Studio::Impl::draw_small_terminal(Canvas& canvas) const {
    const int width = term_w_;
    const int height = term_h_;
    const std::string line1 = tr("studio.small_needs");
    const std::string line2 = trf("studio.small_current", width, height);
    const std::string line3 = tr("studio.small_enlarge");
    const int y = std::max(0, height / 2 - 2);
    canvas.text(std::max(0, (width - static_cast<int>(line1.size())) / 2), y,
                line1);
    canvas.text(std::max(0, (width - static_cast<int>(line2.size())) / 2), y + 1,
                line2);
    canvas.text(std::max(0, (width - static_cast<int>(line3.size())) / 2), y + 2,
                line3);
}

void Studio::Impl::draw_header(Canvas& canvas) const {
    const int width = term_w_;
    const Style inverse = ink_style(false);
    const Style inverse_bold = ink_style(false, true);
    canvas.fill(0, 0, width, 1, " ", inverse);
    canvas.text(1, 0, tr("studio.header"), inverse_bold);
    std::string right;
    if (has_project_) {
        right = trf("studio.header_project", dom_string(manifest_, "id"));
        if (project_dirty()) {
            right += " *";
        }
    } else {
        right = tr("studio.header_authoring");
    }
    const int right_width = text_width(right);
    canvas.text(std::max(2, width - right_width - 2), 0, right, inverse);
}

void Studio::Impl::draw_status_line(Canvas& canvas) const {
    const int y = term_h_ - 2;
    canvas.fill(0, y, term_w_, 1, " ", Style{});
    std::string text = toast_text_;
    if (text.empty()) {
        text = status_text_;
    }
    if (!text.empty()) {
        canvas.text(1, y, truncate_to_width(text, term_w_ - 2), ink_style(true, true));
    }
    if (has_project_ && project_dirty()) {
        const std::string marker = tr("studio.status_unsaved");
        canvas.text(std::max(1, term_w_ - static_cast<int>(marker.size()) - 2), y,
                    marker, ink_style(true, true));
    }
}

std::vector<std::pair<std::string, int>> Studio::Impl::footer_hints() const {
    std::vector<std::pair<std::string, int>> hints;
    switch (screen_) {
    case Screen::ProjectList:
        hints = {{tr("studio.footer.help"), static_cast<int>(Key::F1)},
                 {tr("studio.footer.new_project"), -static_cast<int>('n')},
                 {tr("studio.footer.rescan"), -static_cast<int>('r')},
                 {tr("studio.footer.open"), 0},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::Overview:
        hints = {{tr("studio.footer.select"), 0},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.save"), static_cast<int>(Key::F2)},
                 {tr("studio.footer.validate"), static_cast<int>(Key::F3)},
                 {tr("studio.footer.pack"), static_cast<int>(Key::F4)},
                 {tr("studio.footer.playtest"), static_cast<int>(Key::F5)},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::Form:
        hints = {{tr("studio.footer.edit_field"), 0},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.save"), static_cast<int>(Key::F2)},
                 {tr("studio.footer.validate"), static_cast<int>(Key::F3)},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::DataList:
        hints = {{tr("studio.footer.open"), 0},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::EntryList:
        hints = {{tr("studio.footer.edit"), 0},
                 {tr("studio.footer.add"), -static_cast<int>('a')},
                 {tr("studio.footer.delete"), -static_cast<int>('d')},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::MapList:
        hints = {{tr("studio.footer.open"), 0},
                 {tr("studio.footer.add_map"), -static_cast<int>('a')},
                 {tr("studio.footer.delete"), -static_cast<int>('d')},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::MapEditor:
        hints = {{tr("studio.footer.move"), 0},
                 {tr("studio.footer.use"), 0},
                 {tr("studio.footer.tool"), 0},
                 {tr("studio.footer.palette"), -static_cast<int>('p')},
                 {tr("studio.footer.save"), -static_cast<int>('s')},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.help"), static_cast<int>(Key::F1)}};
        break;
    case Screen::ScriptList:
        hints = {{tr("studio.footer.open"), 0},
                 {tr("studio.footer.new_script"), -static_cast<int>('a')},
                 {tr("studio.footer.delete"), -static_cast<int>('d')},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.quit"), static_cast<int>(Key::F10)}};
        break;
    case Screen::ScriptEditor:
        hints = {{tr("studio.footer.edit"), 0},
                 {tr("studio.footer.insert"), -static_cast<int>('i')},
                 {tr("studio.footer.delete_line"), -static_cast<int>('d')},
                 {tr("studio.footer.save"), -static_cast<int>('s')},
                 {tr("studio.footer.back"), 0},
                 {tr("studio.footer.help"), static_cast<int>(Key::F1)}};
        break;
    }
    return hints;
}

void Studio::Impl::draw_footer(Canvas& canvas) const {
    const int y = term_h_ - 1;
    const Style inverse = ink_style(false);
    canvas.fill(0, y, term_w_, 1, " ", inverse);
    int x = 1;
    for (const auto& [label, code] : footer_hints()) {
        const int label_width = text_width(label);
        if (x + label_width + 1 > term_w_) {
            break;
        }
        const Style style =
            code == 0 ? inverse : ink_style(false, true);
        canvas.text(x, y, label, style);
        if (code != 0) {
            add_hitbox(x, y, label_width, 1, "footer", code);
        }
        x += label_width + 3;
    }
    const std::string quit = "";
    (void)quit;
}

void Studio::Impl::draw_panel(Canvas& canvas, std::string_view title) const {
    canvas.box(0, 1, term_w_, term_h_ - 3, Style{}, title, false);
}

void Studio::Impl::draw_row(Canvas& canvas, int x, int y, int w,
                             std::string_view text, bool selected) const {
    if (w <= 0) {
        return;
    }
    const Style style = ink_style(!selected, selected);
    if (selected) {
        canvas.fill(x, y, w, 1, " ", style);
    }
    canvas.text(x, y, truncate_to_width(text, w), style);
}

void Studio::Impl::draw_list(Canvas& canvas, int x, int y, int w, int h,
                              const std::vector<std::string>& rows,
                              int selected, int scroll,
                              std::string_view empty_text) const {
    if (h <= 0 || w <= 0) {
        return;
    }
    if (rows.empty()) {
        canvas.text(x, y, truncate_to_width(empty_text, w), Style{});
        return;
    }
    const int count = static_cast<int>(rows.size());
    const int begin = std::clamp(scroll, 0, std::max(0, count - 1));
    const int end = std::min(count, begin + h);
    for (int index = begin; index < end; ++index) {
        const int row_y = y + (index - begin);
        draw_row(canvas, x, row_y, w, rows[static_cast<std::size_t>(index)],
                 index == selected);
        add_hitbox(x, row_y, w, 1, "row", index);
    }
}

void Studio::Impl::draw_project_list(Canvas& canvas) const {
    draw_panel(canvas, tr("studio.panel.projects"));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    canvas.text(x, y,
                truncate_to_width(
                    trf("studio.scan_line", path_text(config_.games_dir)),
                    width),
                Style{});
    y += 2;
    draw_list(canvas, x, y, width, term_h_ - y - 3, project_rows(),
              project_sel_, project_scroll_,
              tr("studio.no_projects_hint"));
}

void Studio::Impl::draw_overview(Canvas& canvas) const {
    draw_panel(canvas, tr("studio.panel.overview"));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    const std::string id = dom_string(manifest_, "id");
    const std::string title = dom_string(manifest_, "title", id);
    canvas.text(x, y,
                truncate_to_width(
                    trf("studio.overview_title_line", title, id), width),
                ink_style(true, true));
    ++y;
    canvas.text(x, y,
                truncate_to_width(trf("studio.overview_source",
                                      native_path_for_message(project_dir_)),
                                  width),
                Style{});
    ++y;
    canvas.text(
        x, y,
        truncate_to_width(
            trf("studio.overview_meta",
                dom_string(manifest_, "theme", tr("app.theme.dark")),
                dom_string(manifest_, "language",
                           tr("studio.overview_unspecified")),
                dom_string(manifest_, "start.map"),
                dom_int(manifest_, "start.x"),
                dom_int(manifest_, "start.y")),
            width),
        Style{});
    ++y;
    std::string counts;
    category_counts(counts);
    canvas.text(x, y,
                truncate_to_width(trf("studio.overview_content", counts),
                                  width),
                Style{});
    ++y;
    canvas.text(
        x, y,
        truncate_to_width(
            trf("studio.overview_files", maps_.size(), scripts_.size(),
                project_dirty() ? tr("studio.overview_unsaved")
                                : std::string()),
            width),
        Style{});
    y += 2;

    const std::vector<std::string> menu = {
        tr("studio.menu.edit_manifest"), tr("studio.menu.edit_maps"),
        tr("studio.menu.edit_scripts"), tr("studio.menu.edit_data"),
        tr("studio.menu.validate"), tr("studio.menu.pack"),
        tr("studio.menu.playtest"), tr("studio.menu.save_all"),
        tr("studio.menu.close_project"),
    };
    const int menu_height = std::min(static_cast<int>(menu.size()),
                                     term_h_ - y - 4);
    draw_list(canvas, x, y, width, menu_height, menu, overview_sel_, 0, "");
    y += static_cast<int>(menu.size()) + 1;
    if (y < term_h_ - 3) {
        canvas.text(x, y,
                    truncate_to_width(tr("studio.overview_hint"), width),
                    Style{});
    }
}

void Studio::Impl::draw_data_list(Canvas& canvas) const {
    draw_panel(canvas, tr("studio.panel.data"));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    canvas.text(x, y,
                truncate_to_width(tr("studio.data_hint"), width),
                Style{});
    y += 2;
    std::vector<std::string> rows;
    rows.reserve(categories_.size());
    for (const CategoryDef& category : categories_) {
        const Value* array = find_member(manifest_, category.list_key);
        const std::size_t count =
            (array && array->is_array()) ? array->size() : 0;
        rows.push_back(trf("studio.data_row", category.label, count));
    }
    draw_list(canvas, x, y, width, term_h_ - y - 3, rows, data_sel_,
              data_scroll_, "");
}

void Studio::Impl::draw_entry_list(Canvas& canvas) const {
    if (data_sel_ < 0 || data_sel_ >= static_cast<int>(categories_.size())) {
        draw_data_list(canvas);
        return;
    }
    const CategoryDef& category =
        categories_[static_cast<std::size_t>(data_sel_)];
    draw_panel(canvas, trf("studio.panel.entries", category.label,
                           category.list_key));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    const std::vector<std::string> rows = entry_rows(data_sel_);
    canvas.text(x, y,
                truncate_to_width(
                    rows.size() == 1
                        ? trf("studio.entry_list_one", rows.size())
                        : trf("studio.entry_list_many", rows.size()),
                    width),
                Style{});
    y += 2;
    draw_list(canvas, x, y, width, term_h_ - y - 3, rows, entry_sel_,
              entry_scroll_, tr("studio.no_entries_toast"));
}

void Studio::Impl::draw_form(Canvas& canvas) const {
    draw_panel(canvas, form_.title);
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    const Value* root = form_root();
    if (!root) {
        canvas.text(x, y, tr("studio.entry_missing_esc"), Style{});
        return;
    }
    int label_width = 0;
    int selectable_count = 0;
    for (const FormField& field : form_.fields) {
        if (field.kind == FieldKind::Heading) {
            continue;
        }
        ++selectable_count;
        label_width = std::max(label_width, text_width(field.label));
    }
    label_width = std::min(label_width, 24);
    const int visible = std::max(1, term_h_ - y - 5);
    const int rows = static_cast<int>(form_.fields.size());
    int scroll = std::clamp(form_.scroll, 0, std::max(0, rows - visible));
    if (form_.selected < scroll) {
        scroll = form_.selected;
    }
    if (form_.selected >= scroll + visible) {
        scroll = form_.selected - visible + 1;
    }
    scroll = std::clamp(scroll, 0, std::max(0, rows - visible));
    const int value_x = x + label_width + 3;
    const int value_width = std::max(4, width - label_width - 3);
    for (int index = scroll; index < rows && index < scroll + visible; ++index) {
        const int row_y = y + (index - scroll);
        const FormField& field =
            form_.fields[static_cast<std::size_t>(index)];
        if (field.kind == FieldKind::Heading) {
            canvas.text(x, row_y, field.label, ink_style(true, true));
            continue;
        }
        const bool is_selected = index == form_.selected;
        if (is_selected) {
            canvas.fill(x, row_y, width, 1, " ", ink_style(false));
        }
        const Style style = ink_style(!is_selected, is_selected);
        canvas.text(x, row_y, truncate_to_width(field.label, label_width),
                    style);
        canvas.text(x + label_width + 1, row_y, ":", style);
        canvas.text(value_x, row_y,
                    truncate_to_width(value_edit_text(*root, field),
                                      value_width),
                    style);
        add_hitbox(x, row_y, width, 1, "form_row", index);
    }
    int selected_pos = 0;
    for (int index = 0; index <= form_.selected && index < rows; ++index) {
        if (form_.fields[static_cast<std::size_t>(index)].kind !=
            FieldKind::Heading) {
            ++selected_pos;
        }
    }
    const int footer_y = term_h_ - 3;
    canvas.text(x, footer_y,
                truncate_to_width(
                    trf("studio.form_footer", selected_pos, selectable_count),
                    width),
                Style{});
}

void Studio::Impl::draw_map_list(Canvas& canvas) const {
    draw_panel(canvas, tr("studio.panel.maps"));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    canvas.text(x, y,
                truncate_to_width(tr("studio.map_list_hint"), width),
                Style{});
    y += 2;
    std::vector<std::string> rows;
    rows.reserve(maps_.size());
    for (const MapFile& map : maps_) {
        rows.push_back(map_line(map));
    }
    draw_list(canvas, x, y, width, term_h_ - y - 3, rows, map_sel_,
              map_scroll_, tr("studio.no_maps_toast"));
}

void Studio::Impl::draw_map_editor(Canvas& canvas) const {
    const MapFile* map_ptr = current_map();
    if (!map_ptr) {
        draw_panel(canvas, tr("studio.panel.map_editor"));
        canvas.text(2, 2, tr("studio.map.no_map"), Style{});
        return;
    }
    const MapFile& map = *map_ptr;
    draw_panel(canvas,
               trf("studio.panel.map", map.id, map.name, map.width(),
                   map.height(), map.dirty ? " *" : ""));
    const Rect grid = map_grid_rect(term_w_, term_h_);
    const Rect panel = map_panel_rect(term_w_, term_h_);
    // Header line inside the body.
    const std::string tool_names[] = {tr("studio.map.tool_paint"),
                                      tr("studio.map.tool_start"),
                                      tr("studio.entity.npc"),
                                      tr("studio.entity.trigger"),
                                      tr("studio.entity.exit")};
    canvas.text(2, grid.y - 1,
                truncate_to_width(
                    trf("studio.map_header",
                        tool_names[std::clamp(map_tool_, 0, 4)], map_cursor_x_,
                        map_cursor_y_, utf8_encode(palette_key()),
                        map.legend_keys.size()),
                    grid.w + panel.w - 2),
                Style{});
    const int view_x = std::clamp(map_view_x_, 0,
                                  std::max(0, map.width() - grid.w));
    const int view_y = std::clamp(map_view_y_, 0,
                                  std::max(0, map.height() - grid.h));
    const int start_x = static_cast<int>(dom_int(manifest_, "start.x", -1));
    const int start_y = static_cast<int>(dom_int(manifest_, "start.y", -1));
    const bool start_on_map = dom_string(manifest_, "start.map") == map.id;
    for (int screen_y = 0; screen_y < grid.h; ++screen_y) {
        const int map_y = view_y + screen_y;
        if (map_y >= map.height()) {
            break;
        }
        for (int screen_x = 0; screen_x < grid.w; ++screen_x) {
            const int map_x = view_x + screen_x;
            if (map_x >= map.width()) {
                break;
            }
            const char32_t key = map.rows[static_cast<std::size_t>(map_y)]
                                         [static_cast<std::size_t>(map_x)];
            const auto tile = map.legend.find(key);
            const std::string glyph =
                tile == map.legend.end() ? utf8_encode(key) : tile->second.glyph;
            const int screen_cell_x = grid.x + screen_x;
            const int screen_cell_y = grid.y + screen_y;
            bool selected_cell =
                map_x == map_cursor_x_ && map_y == map_cursor_y_;
            Style style{};
            if (selected_cell) {
                style = ink_style(false);
                canvas.fill(screen_cell_x, screen_cell_y, 1, 1, " ", style);
                canvas.put(screen_cell_x, screen_cell_y,
                           glyph.empty() ? " " : glyph, style);
            } else {
                canvas.put(screen_cell_x, screen_cell_y,
                           glyph.empty() ? " " : glyph, style);
            }
            // Entity overlays.
            int npc_index = entity_at(map, 0, map_x, map_y);
            if (npc_index >= 0) {
                const Value* array = entity_array(map, 0);
                const Value& npc = (*array)[static_cast<std::size_t>(npc_index)];
                std::string npc_glyph = dom_string(npc, "glyph", "?");
                if (text_width(npc_glyph) != 1) {
                    npc_glyph = "?";
                }
                canvas.put(screen_cell_x, screen_cell_y, npc_glyph, style);
            }
            if (entity_at(map, 1, map_x, map_y) >= 0) {
                canvas.put(screen_cell_x, screen_cell_y, "!", Style{});
            }
            if (entity_at(map, 2, map_x, map_y) >= 0) {
                canvas.put(screen_cell_x, screen_cell_y, ">", Style{});
            }
            if (start_on_map && map_x == start_x && map_y == start_y) {
                canvas.put(screen_cell_x, screen_cell_y, "@",
                           selected_cell ? ink_style(false) : ink_style(true, true));
            }
            add_hitbox(screen_cell_x, screen_cell_y, 1, 1, "cell", map_x,
                       map_y);
        }
    }
    // Right panel: tools, palette and context.
    int py = panel.y;
    canvas.text(panel.x, py, tr("studio.map.tools"), ink_style(true, true));
    ++py;
    for (int tool = 0; tool < 5 && py < panel.y + panel.h; ++tool) {
        const bool selected = tool == map_tool_;
        if (selected) {
            canvas.fill(panel.x, py, panel.w, 1, " ", ink_style(false));
        }
        canvas.text(panel.x, py,
                    truncate_to_width(std::format("{} {}", tool + 1,
                                                  tool_names[tool]),
                                      panel.w),
                    ink_style(!selected, selected));
        add_hitbox(panel.x, py, panel.w, 1, "tool", tool);
        ++py;
    }
    py += 1;
    if (py < panel.y + panel.h) {
        canvas.text(panel.x, py, tr("studio.map.palette"),
                    ink_style(true, true));
        ++py;
    }
    for (std::size_t index = 0;
         index < map.legend_keys.size() && py < panel.y + panel.h; ++index) {
        const char32_t key = map.legend_keys[index];
        const auto info = map.legend.find(key);
        const bool selected = static_cast<int>(index) == palette_index_;
        if (selected) {
            canvas.fill(panel.x, py, panel.w, 1, " ", ink_style(false));
        }
        const std::string label = std::format(
            "{} {} {}", utf8_encode(key),
            info == map.legend.end() ? "?" : info->second.glyph,
            info == map.legend.end() ? "" : info->second.name);
        canvas.text(panel.x, py, truncate_to_width(label, panel.w),
                    ink_style(!selected, selected));
        add_hitbox(panel.x, py, panel.w, 1, "palette",
                   static_cast<int>(index));
        ++py;
    }
    if (py + 1 < panel.y + panel.h) {
        py += 1;
        canvas.text(panel.x, py, tr("studio.map.at_cursor"),
                    ink_style(true, true));
        ++py;
        const int npc_index = entity_at(map, 0, map_cursor_x_, map_cursor_y_);
        const int trigger_index =
            entity_at(map, 1, map_cursor_x_, map_cursor_y_);
        const int exit_index = entity_at(map, 2, map_cursor_x_, map_cursor_y_);
        if (npc_index >= 0) {
            const Value* array = entity_array(map, 0);
            const Value& npc = (*array)[static_cast<std::size_t>(npc_index)];
            canvas.text(panel.x, py,
                        truncate_to_width(
                            trf("studio.map.npc_line",
                                dom_string(npc, "id")),
                            panel.w),
                        Style{});
            ++py;
        }
        if (trigger_index >= 0) {
            const Value* array = entity_array(map, 1);
            const Value& trigger =
                (*array)[static_cast<std::size_t>(trigger_index)];
            canvas.text(panel.x, py,
                        truncate_to_width(
                            trf("studio.map.trigger_line",
                                dom_string(trigger, "id")),
                            panel.w),
                        Style{});
            ++py;
        }
        if (exit_index >= 0) {
            const Value* array = entity_array(map, 2);
            const Value& exit = (*array)[static_cast<std::size_t>(exit_index)];
            canvas.text(panel.x, py,
                        truncate_to_width(
                            trf("studio.map.exit_line",
                                dom_string(exit, "to")),
                            panel.w),
                        Style{});
            ++py;
        }
        if (py < panel.y + panel.h && npc_index < 0 && trigger_index < 0 &&
            exit_index < 0) {
            canvas.text(panel.x, py, tr("studio.map.empty_tile"), Style{});
        }
    }
}

void Studio::Impl::draw_script_list(Canvas& canvas) const {
    draw_panel(canvas, tr("studio.panel.scripts"));
    const int x = 2;
    int y = 2;
    const int width = term_w_ - 4;
    canvas.text(x, y,
                truncate_to_width(tr("studio.script_list_hint"), width),
                Style{});
    y += 2;
    std::vector<std::string> rows;
    rows.reserve(scripts_.size());
    for (const ScriptFile& script : scripts_) {
        rows.push_back(trf("studio.script_row", script.relative,
                           script.lines.size(),
                           script.dirty ? "  *" : ""));
    }
    draw_list(canvas, x, y, width, term_h_ - y - 3, rows, script_sel_,
              script_scroll_, tr("studio.no_scripts_hint"));
}

void Studio::Impl::draw_script_editor(Canvas& canvas) const {
    if (script_index_ < 0 ||
        script_index_ >= static_cast<int>(scripts_.size())) {
        draw_script_list(canvas);
        return;
    }
    const ScriptFile& script =
        scripts_[static_cast<std::size_t>(script_index_)];
    draw_panel(canvas, trf("studio.panel.script", script.relative,
                           script.dirty ? " *" : ""));
    const int x = 2;
    const int width = term_w_ - 4;
    const int top = 2;
    const int visible = std::max(1, term_h_ - top - 5);
    const int count = static_cast<int>(script.lines.size());
    int scroll = 0;
    if (count > visible) {
        scroll = std::clamp(script_line_ - visible / 2, 0, count - visible);
    }
    for (int row = 0; row < visible; ++row) {
        const int line = scroll + row;
        if (line >= count) {
            break;
        }
        const bool selected = line == script_line_;
        if (selected) {
            canvas.fill(x, top + row, width, 1, " ", ink_style(false));
        }
        const Style style = ink_style(!selected, selected);
        canvas.text(x, top + row, std::format("{:>4} ", line + 1), style);
        const std::string text = truncate_to_width(
            script.lines[static_cast<std::size_t>(line)], width - 6);
        canvas.text(x + 5, top + row, text, style);
        add_hitbox(x, top + row, width, 1, "script_line", line);
    }
    if (count == 0) {
        canvas.text(x, top, tr("studio.script_empty"), Style{});
    }
    const int footer_y = term_h_ - 3;
    canvas.text(x, footer_y,
                truncate_to_width(
                    trf("studio.script_footer", script_line_ + 1,
                        std::max(1, count)),
                    width),
                Style{});
}

void Studio::Impl::draw_modal(Canvas& canvas) const {
    int box_width = std::min(term_w_ - 4, 72);
    int box_height = 0;
    std::vector<std::string> lines;
    const char* title = modal_.title.c_str();
    if (modal_.kind == ModalKind::TextInput) {
        lines.push_back(modal_.prompt);
        lines.emplace_back();
        lines.emplace_back(); // text line drawn manually
        lines.emplace_back();
        lines.push_back(modal_.hint);
        box_height = static_cast<int>(lines.size()) + 4;
    } else if (modal_.kind == ModalKind::Choice) {
        lines.push_back(modal_.prompt);
        lines.emplace_back();
        for (const std::string& choice : modal_.choices) {
            lines.push_back("  " + choice);
        }
        lines.emplace_back();
        lines.push_back(modal_.hint);
        box_height = static_cast<int>(lines.size()) + 4;
    } else {
        lines = modal_.lines;
        box_height = std::min(term_h_ - 4, static_cast<int>(lines.size()) + 4);
    }
    box_height = std::clamp(box_height, 5, term_h_ - 2);
    box_width = std::clamp(box_width, 24, term_w_ - 2);
    const int box_x = std::max(0, (term_w_ - box_width) / 2);
    const int box_y = std::max(0, (term_h_ - box_height) / 2);
    canvas.box(box_x, box_y, box_width, box_height, Style{}, title, true);
    const int inner_x = box_x + 2;
    const int inner_y = box_y + 2;
    const int inner_width = box_width - 4;
    const int visible = box_height - 4;

    if (modal_.kind == ModalKind::TextInput) {
        canvas.text(inner_x, inner_y,
                    truncate_to_width(modal_.prompt, inner_width), Style{});
        const int text_y = inner_y + 2;
        canvas.fill(inner_x, text_y, inner_width, 1, " ", ink_style(false));
        const std::string text = utf8_encode(modal_.text);
        const std::string before =
            utf8_encode(std::u32string(modal_.text.begin(),
                                       modal_.text.begin() +
                                           static_cast<std::ptrdiff_t>(
                                               modal_.cursor)));
        const int caret = text_width(before);
        const std::string shown =
            truncate_to_width(text, std::max(1, inner_width - 1));
        canvas.text(inner_x, text_y, shown, ink_style(false));
        if (caret < inner_width) {
            std::string glyph = " ";
            const std::size_t codepoint = modal_.cursor;
            if (codepoint < modal_.text.size()) {
                glyph = utf8_encode(modal_.text[codepoint]);
            }
            canvas.put(inner_x + caret, text_y, glyph, ink_style(true));
        }
        canvas.text(inner_x, box_y + box_height - 2,
                    truncate_to_width(modal_.hint, inner_width), Style{});
        return;
    }
    if (modal_.kind == ModalKind::Choice) {
        canvas.text(inner_x, inner_y,
                    truncate_to_width(modal_.prompt, inner_width), Style{});
        const int top = inner_y + 2;
        const int choice_rows = box_height - 6;
        int scroll = 0;
        if (static_cast<int>(modal_.choices.size()) > choice_rows &&
            choice_rows > 0) {
            scroll = std::clamp(modal_.choice - choice_rows / 2, 0,
                                static_cast<int>(modal_.choices.size()) -
                                    choice_rows);
        }
        for (int row = 0; row < choice_rows; ++row) {
            const int index = scroll + row;
            if (index >= static_cast<int>(modal_.choices.size())) {
                break;
            }
            const bool selected = index == modal_.choice;
            if (selected) {
                canvas.fill(inner_x, top + row, inner_width, 1, " ",
                            ink_style(false));
            }
            canvas.text(inner_x, top + row,
                        truncate_to_width(
                            "  " + modal_.choices[static_cast<std::size_t>(
                                      index)],
                            inner_width),
                        ink_style(!selected, selected));
            add_hitbox(inner_x, top + row, inner_width, 1, "modal_choice",
                       index);
        }
        canvas.text(inner_x, box_y + box_height - 2,
                    truncate_to_width(modal_.hint, inner_width), Style{});
        return;
    }
    // Errors and help: scrollable text.
    const int scroll = std::clamp(modal_.scroll, 0,
                                  std::max(0, static_cast<int>(
                                                  modal_.lines.size()) -
                                                  visible));
    for (int row = 0; row < visible; ++row) {
        const int index = scroll + row;
        if (index >= static_cast<int>(modal_.lines.size())) {
            break;
        }
        canvas.text(inner_x, inner_y + row,
                    truncate_to_width(
                        modal_.lines[static_cast<std::size_t>(index)],
                        inner_width),
                    Style{});
    }
    canvas.text(inner_x, box_y + box_height - 2,
                truncate_to_width(modal_.hint, inner_width), Style{});
}

} // namespace gf::game
