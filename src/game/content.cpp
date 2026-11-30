#include "content.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/utf8.hpp"

namespace gf::game {
namespace {

constexpr std::size_t kMaxPackageBytes = 512ull * 1024 * 1024;
constexpr std::size_t kMaxScriptBytes = 8ull * 1024 * 1024;
constexpr std::size_t kMaxMusicBytes = 16ull * 1024 * 1024;

struct Errors {
    std::vector<std::string> items;

    void add(std::string_view file, std::string_view message) {
        items.push_back(std::format("{}: {}", file, message));
    }
    bool ok() const { return items.empty(); }
    std::string report() const {
        std::string out =
            std::format("scenario validation failed with {} error(s):\n",
                        items.size());
        for (const auto& item : items) {
            out += "  - " + item + "\n";
        }
        return out;
    }
};

const json::Value* raw_member(const json::Value& object, std::string_view key) {
    if (!object.is_object()) {
        return nullptr;
    }
    return object.find(key);
}

std::string quote_text(std::string_view text) {
    return std::format("\"{}\"", text);
}

// Small typed accessor around one JSON object with error collection.
class Obj {
public:
    Obj(const json::Value& value, std::string file, std::string context,
        Errors& errors)
        : value_(value), file_(std::move(file)), context_(std::move(context)),
          errors_(errors) {}

    bool valid() const { return value_.is_object(); }
    const json::Value& value() const { return value_; }
    Errors& errors() const { return errors_; }
    const std::string& file() const { return file_; }
    const std::string& context() const { return context_; }

    void error(std::string_view message) const {
        std::string full;
        if (!context_.empty()) {
            full = context_ + ": ";
        }
        full += message;
        errors_.add(file_, full);
    }

    bool allow(std::initializer_list<std::string_view> allowed) const {
        if (!valid()) {
            return false;
        }
        bool clean = true;
        for (const auto& [key, ignored] : value_.object_items()) {
            const bool known =
                std::find(allowed.begin(), allowed.end(), key) != allowed.end();
            if (!known) {
                error(std::format("unknown field {}", quote_text(key)));
                clean = false;
            }
        }
        return clean;
    }

    const json::Value* raw(std::string_view key) const {
        return raw_member(value_, key);
    }

    bool get_string(std::string_view key, std::string& out, bool required,
                    std::string_view fallback = {}) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            out.assign(fallback);
            return true;
        }
        if (!found->is_string()) {
            error(std::format("field {} must be a string", quote_text(key)));
            return false;
        }
        out = std::string(found->as_string());
        return true;
    }

    bool get_optional_string(std::string_view key,
                             std::optional<std::string>& out) const {
        const json::Value* found = raw(key);
        if (!found) {
            out.reset();
            return true;
        }
        if (!found->is_string()) {
            error(std::format("field {} must be a string", quote_text(key)));
            return false;
        }
        out = std::string(found->as_string());
        return true;
    }

    bool get_int(std::string_view key, int& out, bool required, int minimum,
                 int maximum) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            return true;
        }
        if (!found->is_number()) {
            error(std::format("field {} must be an integer", quote_text(key)));
            return false;
        }
        const double number = found->as_number();
        if (!std::isfinite(number) || std::floor(number) != number) {
            error(std::format("field {} must be an integer", quote_text(key)));
            return false;
        }
        if (number < static_cast<double>(minimum) ||
            number > static_cast<double>(maximum)) {
            error(std::format("field {} must be between {} and {}", quote_text(key),
                              minimum, maximum));
            return false;
        }
        out = static_cast<int>(number);
        return true;
    }

    bool get_optional_int(std::string_view key, std::optional<int>& out,
                          int minimum, int maximum) const {
        const json::Value* found = raw(key);
        if (!found) {
            out.reset();
            return true;
        }
        int value = 0;
        if (!get_int(key, value, true, minimum, maximum)) {
            return false;
        }
        out = value;
        return true;
    }

    bool get_number(std::string_view key, double& out, bool required,
                    double minimum, double maximum) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            return true;
        }
        if (!found->is_number()) {
            error(std::format("field {} must be a number", quote_text(key)));
            return false;
        }
        const double number = found->as_number();
        if (!std::isfinite(number) || number < minimum || number > maximum) {
            error(std::format("field {} is out of range", quote_text(key)));
            return false;
        }
        out = number;
        return true;
    }

    bool get_bool(std::string_view key, bool& out, bool required,
                  bool fallback) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            out = fallback;
            return true;
        }
        if (!found->is_bool()) {
            error(std::format("field {} must be true or false", quote_text(key)));
            return false;
        }
        out = found->as_bool();
        return true;
    }

    bool get_array(std::string_view key, const json::Value*& out,
                   bool required) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            out = nullptr;
            return true;
        }
        if (!found->is_array()) {
            error(std::format("field {} must be an array", quote_text(key)));
            return false;
        }
        out = found;
        return true;
    }

    bool get_object(std::string_view key, const json::Value*& out,
                    bool required) const {
        const json::Value* found = raw(key);
        if (!found) {
            if (required) {
                error(std::format("missing required field {}", quote_text(key)));
                return false;
            }
            out = nullptr;
            return true;
        }
        if (!found->is_object()) {
            error(std::format("field {} must be an object", quote_text(key)));
            return false;
        }
        out = found;
        return true;
    }

private:
    const json::Value& value_;
    std::string file_;
    std::string context_;
    Errors& errors_;
};

bool is_one_cell_glyph(std::string_view glyph) {
    return !glyph.empty() && text_width(glyph) == 1;
}

bool is_script_path(std::string_view path) {
    return path.starts_with("scripts/") && path.ends_with(".gfs") &&
           !path.empty();
}

bool read_string_array(const Obj& obj, std::string_view key,
                        std::vector<std::string>& out, bool required) {
    const json::Value* raw = nullptr;
    if (!obj.get_array(key, raw, required)) {
        return false;
    }
    if (!raw) {
        return true;
    }
    out.clear();
    for (std::size_t index = 0; index < raw->size(); ++index) {
        const json::Value& value = (*raw)[index];
        if (!value.is_string()) {
            obj.error(std::format("field {} entries must be strings",
                                  quote_text(key)));
            return false;
        }
        if (value.as_string().empty()) {
            obj.error(std::format("field {} entries must not be empty",
                                  quote_text(key)));
            return false;
        }
        out.emplace_back(value.as_string());
    }
    return true;
}

bool load_manifest(const json::Value& root, Manifest& manifest, Errors& errors) {
    constexpr std::string_view kFile = "game.json";
    if (!root.is_object()) {
        errors.add(kFile, "root must be a JSON object");
        return false;
    }
    Obj obj(root, std::string(kFile), "", errors);
    obj.allow({"format", "id", "title", "subtitle", "author", "version",
               "description", "language", "theme", "start", "player", "items",
               "enemies", "skills", "classes", "achievements", "actors",
               "party", "encounters", "music", "ui", "permissions",
               "credits"});

    std::optional<int> format;
    if (!obj.get_optional_int("format", format, 1, 1)) {
        return false;
    }
    manifest.format = format.value_or(1);

    if (!obj.get_string("id", manifest.id, true) ||
        !obj.get_string("title", manifest.title, true) ||
        !obj.get_string("subtitle", manifest.subtitle, false) ||
        !obj.get_string("author", manifest.author, false) ||
        !obj.get_string("version", manifest.version, false) ||
        !obj.get_string("description", manifest.description, false) ||
        !obj.get_string("language", manifest.language, false) ||
        !obj.get_string("theme", manifest.theme, false, "dark") ||
        !obj.get_string("credits", manifest.credits, false)) {
        return false;
    }
    if (!is_slug(manifest.id)) {
        obj.error("field \"id\" must be a slug ([a-z0-9_-]+)");
    }
    if (manifest.title.empty()) {
        obj.error("field \"title\" must not be empty");
    }
    if (manifest.theme != "dark" && manifest.theme != "light") {
        obj.error("field \"theme\" must be \"dark\" or \"light\"");
    }
    if (manifest.language.size() > 16) {
        obj.error("field \"language\" is too long");
    }

    // start
    const json::Value* start_raw = nullptr;
    if (!obj.get_object("start", start_raw, true) || !start_raw) {
        return false;
    }
    Obj start(*start_raw, std::string(kFile), "start", errors);
    start.allow({"map", "x", "y", "facing"});
    if (!start.get_string("map", manifest.start_map, true) ||
        !start.get_int("x", manifest.start_x, true, 0, 255) ||
        !start.get_int("y", manifest.start_y, true, 0, 255)) {
        return false;
    }
    if (!is_slug(manifest.start_map)) {
        start.error("field \"map\" must be a slug");
    }
    std::string facing_text;
    if (!start.get_string("facing", facing_text, false, "down")) {
        return false;
    }
    if (const auto facing = parse_facing(facing_text)) {
        manifest.start_facing = *facing;
    } else {
        start.error("field \"facing\" must be up, down, left or right");
    }

    // player
    const json::Value* player_raw = nullptr;
    if (!obj.get_object("player", player_raw, true) || !player_raw) {
        return false;
    }
    Obj player(*player_raw, std::string(kFile), "player", errors);
    player.allow({"name", "glyph", "level", "hp", "mp", "atk", "def", "gold",
                  "xp", "speed", "class", "skills", "equipment",
                  "skill_points", "items"});
    auto& p = manifest.player;
    if (!player.get_string("name", p.name, true) ||
        !player.get_string("glyph", p.glyph, false, "@") ||
        !player.get_int("level", p.level, false, 1, 999) ||
        !player.get_int("hp", p.hp, true, 1, 9999) ||
        !player.get_int("mp", p.mp, false, 0, 9999) ||
        !player.get_int("atk", p.atk, true, 0, 9999) ||
        !player.get_int("def", p.def, true, 0, 9999) ||
        !player.get_int("gold", p.gold, false, 0, 9999999) ||
        !player.get_int("xp", p.xp, false, 0, 9999999) ||
        !player.get_int("speed", p.speed, false, 0, 999) ||
        !player.get_string("class", p.class_id, false) ||
        !player.get_int("skill_points", p.skill_points, false, 0, 9999)) {
        return false;
    }
    if (p.name.empty()) {
        player.error("field \"name\" must not be empty");
    }
    if (!is_one_cell_glyph(p.glyph)) {
        player.error("field \"glyph\" must be exactly one terminal cell wide");
    }
    if (!p.class_id.empty() && !is_slug(p.class_id)) {
        player.error("field \"class\" must be a class slug");
    }
    if (!read_string_array(player, "skills", p.skills, false)) {
        return false;
    }
    const json::Value* equipment_raw = nullptr;
    if (!player.get_object("equipment", equipment_raw, false)) {
        return false;
    }
    if (equipment_raw) {
        for (const auto& [slot, value] : equipment_raw->object_items()) {
            if (!parse_equip_slot(slot)) {
                player.error(std::format(
                    "unknown equipment slot {} (use weapon, armor, accessory)",
                    quote_text(slot)));
                continue;
            }
            if (!value.is_string() || value.as_string().empty()) {
                player.error(std::format(
                    "equipment slot {} must name an item", quote_text(slot)));
                continue;
            }
            p.starting_equipment.emplace(slot, std::string(value.as_string()));
        }
    }
    const json::Value* items_obj = nullptr;
    if (!player.get_object("items", items_obj, false)) {
        return false;
    }
    if (items_obj) {
        for (const auto& [item_id, count_value] : items_obj->object_items()) {
            if (!count_value.is_number() || count_value.as_number() < 1 ||
                std::floor(count_value.as_number()) != count_value.as_number()) {
                player.error(
                    std::format("starting item {} must have a positive count",
                                quote_text(item_id)));
                continue;
            }
            p.items.emplace_back(item_id,
                                 static_cast<int>(count_value.as_number()));
        }
    }

    // items
    const json::Value* items_raw = nullptr;
    if (!obj.get_array("items", items_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> item_ids;
    if (items_raw) {
        for (std::size_t index = 0; index < items_raw->size(); ++index) {
            const auto& item_value = (*items_raw)[index];
            Obj item(item_value, std::string(kFile),
                     std::format("items[{}]", index), errors);
            if (!item.valid()) {
                item.error("must be an object");
                continue;
            }
            item.allow({"id", "name", "glyph", "color", "description",
                        "price", "kind", "amount", "bonus_hp", "bonus_mp",
                        "bonus_atk", "bonus_def", "bonus_speed", "skills"});
            ItemDef def;
            std::string kind_text;
            if (!item.get_string("id", def.id, true) ||
                !item.get_string("name", def.name, true) ||
                !item.get_string("glyph", def.glyph, false, "!") ||
                !item.get_string("color", def.color, false) ||
                !item.get_string("description", def.description, false) ||
                !item.get_int("price", def.price, false, 0, 9999999) ||
                !item.get_string("kind", kind_text, false, "key") ||
                !item.get_int("amount", def.amount, false, 0, 9999) ||
                !item.get_int("bonus_hp", def.bonus_hp, false, -999, 9999) ||
                !item.get_int("bonus_mp", def.bonus_mp, false, -999, 9999) ||
                !item.get_int("bonus_atk", def.bonus_atk, false, -999, 9999) ||
                !item.get_int("bonus_def", def.bonus_def, false, -999, 9999) ||
                !item.get_int("bonus_speed", def.bonus_speed, false, -99,
                              999)) {
                continue;
            }
            if (!is_slug(def.id)) {
                item.error("field \"id\" must be a slug");
                continue;
            }
            if (!item_ids.insert(def.id).second) {
                item.error(
                    std::format("duplicate item id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                item.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                item.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                item.error("field \"color\" must be a #rrggbb colour");
            }
            const auto kind = parse_item_kind(kind_text);
            if (!kind) {
                item.error("field \"kind\" must be heal, mana, key, weapon, "
                           "armor or accessory");
                continue;
            }
            def.kind = *kind;
            if ((def.kind == ItemKind::Heal || def.kind == ItemKind::Mana) &&
                def.amount < 1) {
                item.error("heal/mana items need a positive \"amount\"");
            }
            if (!read_string_array(item, "skills", def.skills, false)) {
                continue;
            }
            manifest.items.push_back(std::move(def));
        }
    }

    // enemies
    const json::Value* enemies_raw = nullptr;
    if (!obj.get_array("enemies", enemies_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> enemy_ids;
    if (enemies_raw) {
        for (std::size_t index = 0; index < enemies_raw->size(); ++index) {
            const auto& enemy_value = (*enemies_raw)[index];
            Obj enemy(enemy_value, std::string(kFile),
                      std::format("enemies[{}]", index), errors);
            if (!enemy.valid()) {
                enemy.error("must be an object");
                continue;
            }
            enemy.allow({"id", "name", "glyph", "color", "hp", "mp", "atk",
                         "def", "speed", "move", "range", "xp", "gold",
                         "skills", "ai", "drops"});
            EnemyDef def;
            if (!enemy.get_string("id", def.id, true) ||
                !enemy.get_string("name", def.name, true) ||
                !enemy.get_string("glyph", def.glyph, false, "?") ||
                !enemy.get_string("color", def.color, false) ||
                !enemy.get_int("hp", def.hp, true, 1, 999999) ||
                !enemy.get_int("mp", def.mp, false, 0, 9999) ||
                !enemy.get_int("atk", def.atk, true, 0, 99999) ||
                !enemy.get_int("def", def.def, true, 0, 99999) ||
                !enemy.get_int("speed", def.speed, false, 0, 999) ||
                !enemy.get_int("move", def.move, false, 0, 20) ||
                !enemy.get_int("range", def.range, false, 1, 20) ||
                !enemy.get_int("xp", def.xp, false, 0, 9999999) ||
                !enemy.get_int("gold", def.gold, false, 0, 9999999)) {
                continue;
            }
            if (!is_slug(def.id)) {
                enemy.error("field \"id\" must be a slug");
                continue;
            }
            if (!enemy_ids.insert(def.id).second) {
                enemy.error(
                    std::format("duplicate enemy id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                enemy.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                enemy.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                enemy.error("field \"color\" must be a #rrggbb colour");
            }
            if (!read_string_array(enemy, "skills", def.skills, false)) {
                continue;
            }
            const json::Value* ai_raw = nullptr;
            if (!enemy.get_array("ai", ai_raw, false)) {
                continue;
            }
            if (ai_raw) {
                for (std::size_t rule_index = 0; rule_index < ai_raw->size();
                     ++rule_index) {
                    Obj rule((*ai_raw)[rule_index], std::string(kFile),
                             std::format("enemies[{}].ai[{}]", index,
                                         rule_index),
                             errors);
                    if (!rule.valid()) {
                        rule.error("must be an object");
                        continue;
                    }
                    rule.allow({"when", "action", "target", "skill",
                                "priority"});
                    AiRule parsed;
                    if (!rule.get_string("when", parsed.when, false) ||
                        !rule.get_string("action", parsed.action, true) ||
                        !rule.get_string("target", parsed.target, false,
                                         "nearest") ||
                        !rule.get_string("skill", parsed.skill, false) ||
                        !rule.get_int("priority", parsed.priority, false,
                                      -999, 999)) {
                        continue;
                    }
                    if (parsed.action != "attack" && parsed.action != "skill" &&
                        parsed.action != "move" && parsed.action != "flee" &&
                        parsed.action != "wait") {
                        rule.error("field \"action\" must be attack, skill, "
                                   "move, flee or wait");
                        continue;
                    }
                    if (parsed.target != "nearest" &&
                        parsed.target != "weakest" &&
                        parsed.target != "random" &&
                        parsed.target != "self") {
                        rule.error("field \"target\" must be nearest, weakest, "
                                   "random or self");
                        continue;
                    }
                    def.ai.push_back(std::move(parsed));
                }
            }
            const json::Value* drops_raw = nullptr;
            if (!enemy.get_array("drops", drops_raw, false)) {
                continue;
            }
            if (drops_raw) {
                for (std::size_t drop_index = 0; drop_index < drops_raw->size();
                     ++drop_index) {
                    Obj drop((*drops_raw)[drop_index], std::string(kFile),
                             std::format("enemies[{}].drops[{}]", index,
                                         drop_index),
                             errors);
                    if (!drop.valid()) {
                        drop.error("must be an object");
                        continue;
                    }
                    drop.allow({"item", "chance"});
                    EnemyDef::Drop parsed;
                    if (!drop.get_string("item", parsed.item, true) ||
                        !drop.get_number("chance", parsed.chance, true, 0.0,
                                         1.0)) {
                        continue;
                    }
                    if (parsed.item.empty()) {
                        drop.error("field \"item\" must not be empty");
                    }
                    def.drops.push_back(std::move(parsed));
                }
            }
            manifest.enemies.push_back(std::move(def));
        }
    }

    // skills
    const json::Value* skills_raw = nullptr;
    if (!obj.get_array("skills", skills_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> skill_ids;
    if (skills_raw) {
        for (std::size_t index = 0; index < skills_raw->size(); ++index) {
            Obj skill((*skills_raw)[index], std::string(kFile),
                      std::format("skills[{}]", index), errors);
            if (!skill.valid()) {
                skill.error("must be an object");
                continue;
            }
            skill.allow({"id", "name", "glyph", "color", "description",
                         "kind", "target", "shape", "range", "area", "power",
                         "mp", "cooldown", "level", "cost", "requires",
                         "bonus_hp", "bonus_mp", "bonus_atk", "bonus_def",
                         "bonus_speed"});
            SkillDef def;
            std::string kind_text;
            std::string target_text;
            std::string shape_text;
            if (!skill.get_string("id", def.id, true) ||
                !skill.get_string("name", def.name, true) ||
                !skill.get_string("glyph", def.glyph, false, "*") ||
                !skill.get_string("color", def.color, false) ||
                !skill.get_string("description", def.description, false) ||
                !skill.get_string("kind", kind_text, false, "active") ||
                !skill.get_string("target", target_text, false, "enemy") ||
                !skill.get_string("shape", shape_text, false, "single") ||
                !skill.get_int("range", def.range, false, 1, 20) ||
                !skill.get_int("area", def.area, false, 0, 5) ||
                !skill.get_int("power", def.power, false, -999, 9999) ||
                !skill.get_int("mp", def.mp, false, 0, 9999) ||
                !skill.get_int("cooldown", def.cooldown, false, 0, 99) ||
                !skill.get_int("level", def.level, false, 1, 99) ||
                !skill.get_int("cost", def.cost, false, 1, 99) ||
                !skill.get_int("bonus_hp", def.bonus_hp, false, -999, 9999) ||
                !skill.get_int("bonus_mp", def.bonus_mp, false, -999, 9999) ||
                !skill.get_int("bonus_atk", def.bonus_atk, false, -999,
                               9999) ||
                !skill.get_int("bonus_def", def.bonus_def, false, -999,
                               9999) ||
                !skill.get_int("bonus_speed", def.bonus_speed, false, -99,
                               999)) {
                continue;
            }
            if (!is_slug(def.id)) {
                skill.error("field \"id\" must be a slug");
                continue;
            }
            if (!skill_ids.insert(def.id).second) {
                skill.error(
                    std::format("duplicate skill id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                skill.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                skill.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                skill.error("field \"color\" must be a #rrggbb colour");
            }
            if (kind_text == "active") {
                def.kind = SkillDef::Kind::Active;
            } else if (kind_text == "passive") {
                def.kind = SkillDef::Kind::Passive;
            } else {
                skill.error("field \"kind\" must be active or passive");
                continue;
            }
            if (target_text == "enemy") {
                def.target = SkillDef::Target::Enemy;
            } else if (target_text == "ally") {
                def.target = SkillDef::Target::Ally;
            } else if (target_text == "self") {
                def.target = SkillDef::Target::Self;
            } else if (target_text == "tile") {
                def.target = SkillDef::Target::Tile;
            } else {
                skill.error(
                    "field \"target\" must be enemy, ally, self or tile");
                continue;
            }
            if (shape_text == "single") {
                def.shape = SkillDef::Shape::Single;
            } else if (shape_text == "radius") {
                def.shape = SkillDef::Shape::Radius;
            } else if (shape_text == "line") {
                def.shape = SkillDef::Shape::Line;
            } else if (shape_text == "cross") {
                def.shape = SkillDef::Shape::Cross;
            } else {
                skill.error(
                    "field \"shape\" must be single, radius, line or cross");
                continue;
            }
            if (!read_string_array(skill, "requires", def.prerequisites, false)) {
                continue;
            }
            manifest.skills.push_back(std::move(def));
        }
    }

    // classes
    const json::Value* classes_raw = nullptr;
    if (!obj.get_array("classes", classes_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> class_ids;
    if (classes_raw) {
        for (std::size_t index = 0; index < classes_raw->size(); ++index) {
            Obj cls((*classes_raw)[index], std::string(kFile),
                    std::format("classes[{}]", index), errors);
            if (!cls.valid()) {
                cls.error("must be an object");
                continue;
            }
            cls.allow({"id", "name", "glyph", "color", "description",
                       "bonus_hp", "bonus_mp", "bonus_atk", "bonus_def",
                       "bonus_speed", "growth_hp", "growth_mp", "growth_atk",
                       "growth_def", "growth_speed", "move", "range",
                       "skills"});
            ClassDef def;
            if (!cls.get_string("id", def.id, true) ||
                !cls.get_string("name", def.name, true) ||
                !cls.get_string("glyph", def.glyph, false, "?") ||
                !cls.get_string("color", def.color, false) ||
                !cls.get_string("description", def.description, false) ||
                !cls.get_int("bonus_hp", def.bonus_hp, false, -999, 9999) ||
                !cls.get_int("bonus_mp", def.bonus_mp, false, -999, 9999) ||
                !cls.get_int("bonus_atk", def.bonus_atk, false, -999, 9999) ||
                !cls.get_int("bonus_def", def.bonus_def, false, -999, 9999) ||
                !cls.get_int("bonus_speed", def.bonus_speed, false, -99,
                             999) ||
                !cls.get_int("growth_hp", def.growth_hp, false, 0, 999) ||
                !cls.get_int("growth_mp", def.growth_mp, false, 0, 999) ||
                !cls.get_int("growth_atk", def.growth_atk, false, 0, 999) ||
                !cls.get_int("growth_def", def.growth_def, false, 0, 999) ||
                !cls.get_int("growth_speed", def.growth_speed, false, 0, 99) ||
                !cls.get_int("move", def.move, false, 1, 20) ||
                !cls.get_int("range", def.range, false, 1, 20)) {
                continue;
            }
            if (!is_slug(def.id)) {
                cls.error("field \"id\" must be a slug");
                continue;
            }
            if (!class_ids.insert(def.id).second) {
                cls.error(
                    std::format("duplicate class id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                cls.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                cls.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                cls.error("field \"color\" must be a #rrggbb colour");
            }
            if (!read_string_array(cls, "skills", def.skills, false)) {
                continue;
            }
            manifest.classes.push_back(std::move(def));
        }
    }

    // achievements
    const json::Value* achievements_raw = nullptr;
    if (!obj.get_array("achievements", achievements_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> achievement_ids;
    if (achievements_raw) {
        for (std::size_t index = 0; index < achievements_raw->size(); ++index) {
            Obj achievement((*achievements_raw)[index], std::string(kFile),
                            std::format("achievements[{}]", index), errors);
            if (!achievement.valid()) {
                achievement.error("must be an object");
                continue;
            }
            achievement.allow({"id", "name", "glyph", "color", "description",
                               "parent", "hidden"});
            AchievementDef def;
            if (!achievement.get_string("id", def.id, true) ||
                !achievement.get_string("name", def.name, true) ||
                !achievement.get_string("glyph", def.glyph, false, "*") ||
                !achievement.get_string("color", def.color, false) ||
                !achievement.get_string("description", def.description,
                                        false) ||
                !achievement.get_string("parent", def.parent, false) ||
                !achievement.get_bool("hidden", def.hidden, false, false)) {
                continue;
            }
            if (!is_slug(def.id)) {
                achievement.error("field \"id\" must be a slug");
                continue;
            }
            if (!achievement_ids.insert(def.id).second) {
                achievement.error(std::format(
                    "duplicate achievement id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                achievement.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                achievement.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                achievement.error("field \"color\" must be a #rrggbb colour");
            }
            if (!def.parent.empty() && !is_slug(def.parent)) {
                achievement.error("field \"parent\" must be an achievement id");
            }
            manifest.achievements.push_back(std::move(def));
        }
    }

    // actors
    const json::Value* actors_raw = nullptr;
    if (!obj.get_array("actors", actors_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> actor_ids;
    if (actors_raw) {
        for (std::size_t index = 0; index < actors_raw->size(); ++index) {
            Obj actor((*actors_raw)[index], std::string(kFile),
                      std::format("actors[{}]", index), errors);
            if (!actor.valid()) {
                actor.error("must be an object");
                continue;
            }
            actor.allow({"id", "name", "glyph", "color", "class",
                         "description", "level", "hp", "mp", "atk", "def",
                         "speed", "skills"});
            ActorDef def;
            if (!actor.get_string("id", def.id, true) ||
                !actor.get_string("name", def.name, true) ||
                !actor.get_string("glyph", def.glyph, false, "?") ||
                !actor.get_string("color", def.color, false) ||
                !actor.get_string("class", def.class_id, false) ||
                !actor.get_string("description", def.description, false) ||
                !actor.get_int("level", def.level, false, 1, 99) ||
                !actor.get_int("hp", def.hp, false, 1, 9999) ||
                !actor.get_int("mp", def.mp, false, 0, 9999) ||
                !actor.get_int("atk", def.atk, false, 0, 9999) ||
                !actor.get_int("def", def.def, false, 0, 9999) ||
                !actor.get_int("speed", def.speed, false, 0, 999) ||
                !read_string_array(actor, "skills", def.skills, false)) {
                continue;
            }
            if (!is_slug(def.id)) {
                actor.error("field \"id\" must be a slug");
                continue;
            }
            if (!actor_ids.insert(def.id).second) {
                actor.error(
                    std::format("duplicate actor id {}", quote_text(def.id)));
                continue;
            }
            if (def.name.empty()) {
                actor.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                actor.error(
                    "field \"glyph\" must be exactly one terminal cell wide");
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                actor.error("field \"color\" must be a #rrggbb colour");
            }
            if (!def.class_id.empty() && !is_slug(def.class_id)) {
                actor.error("field \"class\" must be a class slug");
            }
            manifest.actors.push_back(std::move(def));
        }
    }

    // party
    const json::Value* party_raw = nullptr;
    if (!obj.get_array("party", party_raw, false)) {
        return false;
    }
    if (party_raw && !read_string_array(obj, "party", manifest.party, false)) {
        return false;
    }

    // encounters
    const json::Value* encounters_raw = nullptr;
    if (!obj.get_array("encounters", encounters_raw, false)) {
        return false;
    }
    std::set<std::string, std::less<>> encounter_ids;
    if (encounters_raw) {
        for (std::size_t index = 0; index < encounters_raw->size(); ++index) {
            Obj encounter((*encounters_raw)[index], std::string(kFile),
                          std::format("encounters[{}]", index), errors);
            if (!encounter.valid()) {
                encounter.error("must be an object");
                continue;
            }
            encounter.allow({"id", "name", "music", "enemies", "allies",
                             "can_flee", "escape_distance", "terrain"});
            EncounterDef def;
            if (!encounter.get_string("id", def.id, true) ||
                !encounter.get_string("name", def.name, false) ||
                !encounter.get_string("music", def.music, false) ||
                !encounter.get_bool("can_flee", def.can_flee, false, true) ||
                !encounter.get_int("escape_distance", def.escape_distance,
                                   false, 1, 30) ||
                !read_string_array(encounter, "enemies", def.enemies, true) ||
                !read_string_array(encounter, "allies", def.allies, false) ||
                !read_string_array(encounter, "terrain", def.terrain, false)) {
                continue;
            }
            if (!is_slug(def.id)) {
                encounter.error("field \"id\" must be a slug");
                continue;
            }
            if (!encounter_ids.insert(def.id).second) {
                encounter.error(std::format(
                    "duplicate encounter id {}", quote_text(def.id)));
                continue;
            }
            if (def.enemies.empty()) {
                encounter.error("field \"enemies\" must list at least one enemy");
            }
            if (!def.terrain.empty()) {
                const std::size_t width = def.terrain.front().size();
                if (width == 0 || width > 30 || def.terrain.size() > 14) {
                    encounter.error(
                        "field \"terrain\" must be at most 30x14 cells");
                }
                for (std::size_t row = 0; row < def.terrain.size(); ++row) {
                    if (def.terrain[row].size() != width) {
                        encounter.error(std::format(
                            "terrain row {} has an inconsistent width", row));
                    }
                    for (const char ch : def.terrain[row]) {
                        if (ch != '#' && ch != '.') {
                            encounter.error(
                                "terrain may only contain '#' and '.'");
                            break;
                        }
                    }
                }
            }
            manifest.encounters.push_back(std::move(def));
        }
    }

    // music table
    const json::Value* music_raw = nullptr;
    if (!obj.get_object("music", music_raw, false)) {
        return false;
    }
    if (music_raw) {
        for (const auto& [name, path_value] : music_raw->object_items()) {
            if (!is_slug(name)) {
                obj.error(
                    std::format("music name {} must be a slug", quote_text(name)));
                continue;
            }
            if (!path_value.is_string()) {
                obj.error(std::format("music {} must map to a path string",
                                      quote_text(name)));
                continue;
            }
            MusicDef def{name, std::string(path_value.as_string())};
            if (def.path.empty()) {
                obj.error(
                    std::format("music {} has an empty path", quote_text(name)));
                continue;
            }
            manifest.music.push_back(std::move(def));
        }
    }

    // UI customization
    const json::Value* ui_raw = nullptr;
    if (!obj.get_object("ui", ui_raw, false)) {
        return false;
    }
    if (ui_raw) {
        Obj ui(*ui_raw, std::string(kFile), "ui", errors);
        ui.allow({"borders", "map_frame", "dialogue_position", "show_hud",
                  "show_hints", "show_playtime", "cursor_glyph", "title_art",
                  "palette"});
        auto& config = manifest.ui;
        if (!ui.get_string("borders", config.borders, false, "single") ||
            !ui.get_string("map_frame", config.map_frame, false, "none") ||
            !ui.get_string("dialogue_position", config.dialogue_position,
                           false, "bottom") ||
            !ui.get_bool("show_hud", config.show_hud, false, true) ||
            !ui.get_bool("show_hints", config.show_hints, false, true) ||
            !ui.get_bool("show_playtime", config.show_playtime, false, true) ||
            !ui.get_string("cursor_glyph", config.cursor_glyph, false, "+")) {
            return false;
        }
        if (config.borders != "single" && config.borders != "double" &&
            config.borders != "none") {
            ui.error("field \"borders\" must be single, double or none");
        }
        if (config.map_frame != "none" && config.map_frame != "single" &&
            config.map_frame != "double") {
            ui.error("field \"map_frame\" must be none, single or double");
        }
        if (config.dialogue_position != "bottom" &&
            config.dialogue_position != "top") {
            ui.error(
                "field \"dialogue_position\" must be bottom or top");
        }
        if (!is_one_cell_glyph(config.cursor_glyph)) {
            ui.error(
                "field \"cursor_glyph\" must be exactly one terminal cell wide");
        }
        const json::Value* palette_raw = nullptr;
        if (!ui.get_object("palette", palette_raw, false)) {
            return false;
        }
        if (palette_raw) {
            static constexpr std::string_view kRoles[] = {
                "text",    "dim",     "border",  "panel",   "title",
                "accent",  "player",  "npc",     "enemy",   "item",
                "hp",      "mp",      "gold",    "damage",  "heal",
                "dialogue", "speaker", "toast",  "cursor",  "map_bg",
                "range",   "area",    "grid"};
            for (const auto& [role, value] : palette_raw->object_items()) {
                bool known = false;
                for (const auto candidate : kRoles) {
                    if (role == candidate) {
                        known = true;
                        break;
                    }
                }
                if (!known) {
                    ui.error(std::format("unknown ui palette role {}",
                                         quote_text(role)));
                    continue;
                }
                if (!value.is_string() ||
                    !is_hex_color(value.as_string())) {
                    ui.error(std::format(
                        "ui palette role {} must be a #rrggbb colour",
                        quote_text(role)));
                    continue;
                }
                config.palette.emplace(role, std::string(value.as_string()));
            }
        }
        if (!read_string_array(ui, "title_art", config.title_art, false)) {
            return false;
        }
        if (config.title_art.size() > 12) {
            ui.error("field \"title_art\" supports at most 12 lines");
        }
        for (const auto& line : config.title_art) {
            if (line.size() > 160) {
                ui.error("title_art lines are limited to 160 bytes");
                break;
            }
        }
    }

    // permissions
    const json::Value* permissions_raw = nullptr;
    if (!obj.get_object("permissions", permissions_raw, false)) {
        return false;
    }
    if (permissions_raw) {
        Obj permissions(*permissions_raw, std::string(kFile), "permissions",
                        errors);
        permissions.allow({"exec", "files"});
        std::string files_text;
        if (!permissions.get_bool("exec", manifest.permissions.exec, false,
                                  false) ||
            !permissions.get_string("files", files_text, false, "none")) {
            return false;
        }
        if (files_text == "none") {
            manifest.permissions.files = Permissions::Files::None;
        } else if (files_text == "read") {
            manifest.permissions.files = Permissions::Files::Read;
        } else if (files_text == "write") {
            manifest.permissions.files = Permissions::Files::Write;
        } else {
            permissions.error(
                "field \"files\" must be \"none\", \"read\" or \"write\"");
        }
    }

    return true;
}


std::optional<MapDef> load_map(const json::Value& root, std::string stem,
                               const std::string& file, Errors& errors) {
    if (!root.is_object()) {
        errors.add(file, "root must be a JSON object");
        return std::nullopt;
    }
    Obj obj(root, file, "", errors);
    obj.allow({"format", "id", "name", "music", "legend", "tiles", "exits",
               "npcs", "triggers", "on_enter"});

    std::optional<int> format;
    if (!obj.get_optional_int("format", format, 1, 1)) {
        return std::nullopt;
    }
    if (format && *format != 1) {
        obj.error("unsupported format version (expected 1)");
        return std::nullopt;
    }

    MapDef map;
    if (!obj.get_string("id", map.id, true) ||
        !obj.get_string("name", map.name, true) ||
        !obj.get_string("music", map.music, false) ||
        !obj.get_string("on_enter", map.on_enter, false)) {
        return std::nullopt;
    }
    if (!is_slug(map.id)) {
        obj.error("field \"id\" must be a slug");
    }
    if (map.id != stem) {
        obj.error(std::format(
            "field \"id\" must match the file name (expected {})",
            quote_text(stem)));
    }
    if (map.name.empty()) {
        obj.error("field \"name\" must not be empty");
    }
    if (!map.music.empty() && !is_slug(map.music)) {
        obj.error("field \"music\" must be a music name slug");
    }
    if (!map.on_enter.empty() && !is_script_path(map.on_enter)) {
        obj.error("field \"on_enter\" must be a package script path "
                  "(scripts/....gfs)");
    }

    // legend
    const json::Value* legend_raw = nullptr;
    if (!obj.get_object("legend", legend_raw, true) || !legend_raw) {
        return std::nullopt;
    }
    std::map<char32_t, TileDef, std::less<>> legend;
    for (const auto& [key, value] : legend_raw->object_items()) {
        const auto decoded = utf8_decode(key);
        Obj entry(value, file, std::format("legend {}", quote_text(key)), errors);
        if (decoded.size() != 1) {
            entry.error("legend keys must be exactly one code point");
            continue;
        }
        if (!entry.valid()) {
            entry.error("must be an object");
            continue;
        }
        entry.allow({"glyph", "solid", "name", "fg", "bg"});
        TileDef tile;
        if (!entry.get_string("glyph", tile.glyph, false, key) ||
            !entry.get_bool("solid", tile.solid, false, false) ||
            !entry.get_string("name", tile.name, false) ||
            !entry.get_string("fg", tile.fg, false) ||
            !entry.get_string("bg", tile.bg, false)) {
            continue;
        }
        if (!tile.fg.empty() && !is_hex_color(tile.fg)) {
            entry.error("field \"fg\" must be a #rrggbb colour");
        }
        if (!tile.bg.empty() && !is_hex_color(tile.bg)) {
            entry.error("field \"bg\" must be a #rrggbb colour");
        }
        if (!is_one_cell_glyph(tile.glyph)) {
            entry.error("field \"glyph\" must be exactly one terminal cell wide");
            continue;
        }
        legend.emplace(decoded.front(), std::move(tile));
    }
    if (legend.empty()) {
        obj.error("field \"legend\" must define at least one tile");
    }

    // tiles
    const json::Value* tiles_raw = nullptr;
    if (!obj.get_array("tiles", tiles_raw, true) || !tiles_raw) {
        return std::nullopt;
    }
    if (tiles_raw->size() == 0 || tiles_raw->size() > 256) {
        obj.error("field \"tiles\" must have between 1 and 256 rows");
        return std::nullopt;
    }
    std::vector<std::u32string> rows;
    std::size_t width = 0;
    bool rows_ok = true;
    for (std::size_t index = 0; index < tiles_raw->size(); ++index) {
        const auto& row_value = (*tiles_raw)[index];
        if (!row_value.is_string()) {
            obj.error(std::format("tiles[{}] must be a string", index));
            rows_ok = false;
            continue;
        }
        std::u32string row = utf8_decode(row_value.as_string());
        if (row.empty() || row.size() > 256) {
            obj.error(std::format(
                "tiles[{}] must have between 1 and 256 columns", index));
            rows_ok = false;
            continue;
        }
        if (width == 0) {
            width = row.size();
        } else if (row.size() != width) {
            obj.error(std::format(
                "tiles[{}] has {} columns, expected {}", index, row.size(),
                width));
            rows_ok = false;
        }
        rows.push_back(std::move(row));
    }
    if (!rows_ok || rows.empty()) {
        return std::nullopt;
    }
    map.width = static_cast<int>(width);
    map.height = static_cast<int>(rows.size());
    map.tiles.reserve(static_cast<std::size_t>(map.width) * map.height);
    for (std::size_t y = 0; y < rows.size(); ++y) {
        for (std::size_t x = 0; x < rows[y].size(); ++x) {
            const auto found = legend.find(rows[y][x]);
            if (found == legend.end()) {
                obj.error(std::format("tiles[{}][{}] uses undefined tile glyph {}",
                                      y, x,
                                      quote_text(utf8_encode(rows[y][x]))));
                map.tiles.push_back(TileDef{});
                continue;
            }
            map.tiles.push_back(found->second);
        }
    }

    auto check_position = [&](int x, int y, std::string_view what) {
        if (!map.in_bounds(x, y)) {
            obj.error(std::format("{} at ({}, {}) is outside the map", what, x,
                                  y));
            return false;
        }
        return true;
    };

    // exits
    const json::Value* exits_raw = nullptr;
    if (!obj.get_array("exits", exits_raw, false)) {
        return std::nullopt;
    }
    std::set<std::pair<int, int>> occupied;
    if (exits_raw) {
        for (std::size_t index = 0; index < exits_raw->size(); ++index) {
            Obj exit((*exits_raw)[index], file,
                     std::format("exits[{}]", index), errors);
            if (!exit.valid()) {
                exit.error("must be an object");
                continue;
            }
            exit.allow({"x", "y", "to", "tx", "ty", "facing"});
            ExitDef def;
            std::string facing_text;
            if (!exit.get_int("x", def.x, true, 0, 255) ||
                !exit.get_int("y", def.y, true, 0, 255) ||
                !exit.get_string("to", def.to, true) ||
                !exit.get_int("tx", def.tx, true, 0, 255) ||
                !exit.get_int("ty", def.ty, true, 0, 255) ||
                !exit.get_string("facing", facing_text, false, "down")) {
                continue;
            }
            if (!is_slug(def.to)) {
                exit.error("field \"to\" must be a map id slug");
            }
            const auto facing = parse_facing(facing_text);
            if (!facing) {
                exit.error("field \"facing\" must be up, down, left or right");
                continue;
            }
            def.facing = *facing;
            if (!check_position(def.x, def.y, "exit")) {
                continue;
            }
            if (!map.walkable(def.x, def.y)) {
                exit.error("exit tile must be walkable");
            }
            if (!occupied.insert({def.x, def.y}).second) {
                exit.error("another exit/trigger already occupies this tile");
            }
            map.exits.push_back(std::move(def));
        }
    }

    // npcs
    const json::Value* npcs_raw = nullptr;
    if (!obj.get_array("npcs", npcs_raw, false)) {
        return std::nullopt;
    }
    std::set<std::string, std::less<>> npc_ids;
    std::set<std::pair<int, int>> npc_tiles;
    if (npcs_raw) {
        for (std::size_t index = 0; index < npcs_raw->size(); ++index) {
            Obj npc((*npcs_raw)[index], file, std::format("npcs[{}]", index),
                    errors);
            if (!npc.valid()) {
                npc.error("must be an object");
                continue;
            }
            npc.allow({"id", "name", "glyph", "color", "x", "y", "facing",
                       "solid", "script"});
            NpcDef def;
            std::string facing_text;
            if (!npc.get_string("id", def.id, true) ||
                !npc.get_string("name", def.name, true) ||
                !npc.get_string("glyph", def.glyph, false, "?") ||
                !npc.get_string("color", def.color, false) ||
                !npc.get_int("x", def.x, true, 0, 255) ||
                !npc.get_int("y", def.y, true, 0, 255) ||
                !npc.get_string("facing", facing_text, false, "down") ||
                !npc.get_bool("solid", def.solid, false, true) ||
                !npc.get_string("script", def.script, false)) {
                continue;
            }
            if (!def.color.empty() && !is_hex_color(def.color)) {
                npc.error("field \"color\" must be a #rrggbb colour");
            }
            if (!is_slug(def.id)) {
                npc.error("field \"id\" must be a slug");
                continue;
            }
            if (!npc_ids.insert(def.id).second) {
                npc.error(std::format("duplicate npc id {}", quote_text(def.id)));
            }
            if (def.name.empty()) {
                npc.error("field \"name\" must not be empty");
            }
            if (!is_one_cell_glyph(def.glyph)) {
                npc.error("field \"glyph\" must be exactly one terminal cell wide");
            }
            const auto facing = parse_facing(facing_text);
            if (!facing) {
                npc.error("field \"facing\" must be up, down, left or right");
                continue;
            }
            def.facing = *facing;
            if (!check_position(def.x, def.y, "npc")) {
                continue;
            }
            if (!map.walkable(def.x, def.y)) {
                npc.error("npc tile must be walkable");
            }
            if (!npc_tiles.insert({def.x, def.y}).second) {
                npc.error("another npc already occupies this tile");
            }
            if (!def.script.empty() && !is_script_path(def.script)) {
                npc.error("field \"script\" must be a package script path");
            }
            map.npcs.push_back(std::move(def));
        }
    }

    // triggers
    const json::Value* triggers_raw = nullptr;
    if (!obj.get_array("triggers", triggers_raw, false)) {
        return std::nullopt;
    }
    std::set<std::string, std::less<>> trigger_ids;
    if (triggers_raw) {
        for (std::size_t index = 0; index < triggers_raw->size(); ++index) {
            Obj trigger((*triggers_raw)[index], file,
                        std::format("triggers[{}]", index), errors);
            if (!trigger.valid()) {
                trigger.error("must be an object");
                continue;
            }
            trigger.allow({"id", "x", "y", "mode", "once", "script"});
            TriggerDef def;
            std::string mode_text;
            if (!trigger.get_string("id", def.id, true) ||
                !trigger.get_int("x", def.x, true, 0, 255) ||
                !trigger.get_int("y", def.y, true, 0, 255) ||
                !trigger.get_string("mode", mode_text, false, "enter") ||
                !trigger.get_bool("once", def.once, false, false) ||
                !trigger.get_string("script", def.script, true)) {
                continue;
            }
            if (!is_slug(def.id)) {
                trigger.error("field \"id\" must be a slug");
                continue;
            }
            if (!trigger_ids.insert(def.id).second) {
                trigger.error(
                    std::format("duplicate trigger id {}", quote_text(def.id)));
            }
            if (mode_text == "enter") {
                def.mode = TriggerDef::Mode::Enter;
            } else if (mode_text == "interact") {
                def.mode = TriggerDef::Mode::Interact;
            } else {
                trigger.error("field \"mode\" must be \"enter\" or \"interact\"");
                continue;
            }
            if (!is_script_path(def.script)) {
                trigger.error("field \"script\" must be a package script path");
            }
            if (!check_position(def.x, def.y, "trigger")) {
                continue;
            }
            if (!map.walkable(def.x, def.y)) {
                trigger.error("trigger tile must be walkable");
            }
            if (!occupied.insert({def.x, def.y}).second) {
                trigger.error("another exit/trigger already occupies this tile");
            }
            if (npc_tiles.contains({def.x, def.y})) {
                trigger.error("an npc already occupies this tile");
            }
            map.triggers.push_back(std::move(def));
        }
    }

    return map;
}

bool validate_wav_impl(std::span<const std::byte> bytes, std::string* error) {
    auto fail = [&](std::string message) {
        if (error) {
            *error = std::move(message);
        }
        return false;
    };
    auto read_u16 = [&](std::size_t offset) -> std::uint16_t {
        return static_cast<std::uint16_t>(
            std::to_integer<unsigned>(bytes[offset]) |
            (std::to_integer<unsigned>(bytes[offset + 1]) << 8));
    };
    auto read_u32 = [&](std::size_t offset) -> std::uint32_t {
        return static_cast<std::uint32_t>(
            std::to_integer<unsigned>(bytes[offset]) |
            (std::to_integer<unsigned>(bytes[offset + 1]) << 8) |
            (std::to_integer<unsigned>(bytes[offset + 2]) << 16) |
            (std::to_integer<unsigned>(bytes[offset + 3]) << 24));
    };
    if (bytes.size() < 12) {
        return fail("file is too small to be a RIFF WAVE file");
    }
    if (std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        return fail("not a RIFF WAVE file");
    }
    const std::uint32_t riff_size = read_u32(4);
    if (static_cast<std::uint64_t>(riff_size) + 8 > bytes.size()) {
        return fail("RIFF size exceeds file size");
    }
    std::size_t offset = 12;
    bool have_format = false;
    bool have_data = false;
    bool format_ok = false;
    while (offset + 8 <= bytes.size()) {
        char chunk_id[5] = {0};
        std::memcpy(chunk_id, bytes.data() + offset, 4);
        const std::uint32_t chunk_size = read_u32(offset + 4);
        const std::size_t body = offset + 8;
        if (static_cast<std::uint64_t>(body) + chunk_size > bytes.size()) {
            return fail(std::format("truncated {} chunk", chunk_id));
        }
        if (std::string_view(chunk_id) == "fmt ") {
            if (chunk_size < 16) {
                return fail("fmt chunk is too small");
            }
            have_format = true;
            const std::uint16_t audio_format = read_u16(body);
            const std::uint16_t channels = read_u16(body + 2);
            const std::uint32_t sample_rate = read_u32(body + 4);
            const std::uint16_t bits = read_u16(body + 14);
            if (audio_format != 1) {
                return fail("only PCM WAV files are supported");
            }
            if (channels != 1 && channels != 2) {
                return fail("WAV must be mono or stereo");
            }
            if (sample_rate == 0) {
                return fail("WAV sample rate must be positive");
            }
            if (bits != 8 && bits != 16) {
                return fail("WAV must use 8-bit or 16-bit samples");
            }
            format_ok = true;
        } else if (std::string_view(chunk_id) == "data") {
            if (chunk_size == 0) {
                return fail("WAV has an empty data chunk");
            }
            have_data = true;
        }
        offset = body + chunk_size + (chunk_size & 1u);
    }
    if (!have_format || !format_ok) {
        return fail("WAV has no usable fmt chunk");
    }
    if (!have_data) {
        return fail("WAV has no data chunk");
    }
    return true;
}

} // namespace

bool is_slug(std::string_view text) {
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

bool validate_wav(std::span<const std::byte> bytes, std::string* error) {
    return validate_wav_impl(bytes, error);
}

std::optional<Facing> parse_facing(std::string_view text) {
    if (text == "down") {
        return Facing::Down;
    }
    if (text == "up") {
        return Facing::Up;
    }
    if (text == "left") {
        return Facing::Left;
    }
    if (text == "right") {
        return Facing::Right;
    }
    return std::nullopt;
}

std::string_view facing_name(Facing facing) {
    switch (facing) {
    case Facing::Down:
        return "down";
    case Facing::Up:
        return "up";
    case Facing::Left:
        return "left";
    case Facing::Right:
        return "right";
    }
    return "down";
}

int facing_dx(Facing facing) {
    if (facing == Facing::Left) {
        return -1;
    }
    if (facing == Facing::Right) {
        return 1;
    }
    return 0;
}

int facing_dy(Facing facing) {
    if (facing == Facing::Up) {
        return -1;
    }
    if (facing == Facing::Down) {
        return 1;
    }
    return 0;
}

const TileDef& MapDef::tile(int x, int y) const {
    static const TileDef kBlank{};
    if (!in_bounds(x, y)) {
        return kBlank;
    }
    return tiles[static_cast<std::size_t>(y) * width + x];
}

const NpcDef* MapDef::npc_at(int x, int y) const {
    for (const auto& npc : npcs) {
        if (npc.x == x && npc.y == y) {
            return &npc;
        }
    }
    return nullptr;
}

const TriggerDef* MapDef::trigger_at(int x, int y) const {
    for (const auto& trigger : triggers) {
        if (trigger.x == x && trigger.y == y) {
            return &trigger;
        }
    }
    return nullptr;
}

const ExitDef* MapDef::exit_at(int x, int y) const {
    for (const auto& exit : exits) {
        if (exit.x == x && exit.y == y) {
            return &exit;
        }
    }
    return nullptr;
}

std::vector<std::string> Permissions::describe() const {
    std::vector<std::string> result;
    if (exec) {
        result.emplace_back("Run system commands (exec)");
    }
    if (files == Files::Read) {
        result.emplace_back("Read files (read_file)");
    } else if (files == Files::Write) {
        result.emplace_back("Read and write files (read_file, write_file)");
    }
    return result;
}

const MapDef* Package::find_map(std::string_view id) const {
    const auto found = maps_.find(id);
    return found == maps_.end() ? nullptr : &found->second;
}

const MapDef& Package::start_map() const {
    return maps_.at(start_map_id_);
}

const ItemDef* Package::find_item(std::string_view id) const {
    for (const auto& item : manifest_.items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const EnemyDef* Package::find_enemy(std::string_view id) const {
    for (const auto& enemy : manifest_.enemies) {
        if (enemy.id == id) {
            return &enemy;
        }
    }
    return nullptr;
}

const MusicDef* Package::find_music(std::string_view name) const {
    for (const auto& music : manifest_.music) {
        if (music.name == name) {
            return &music;
        }
    }
    return nullptr;
}

const std::string* Package::script_source(std::string_view path) const {
    const auto found = scripts_.find(path);
    return found == scripts_.end() ? nullptr : &found->second;
}

const std::vector<std::byte>* Package::music_data(
    std::string_view name) const {
    const auto found = music_data_.find(name);
    return found == music_data_.end() ? nullptr : &found->second;
}

std::expected<Package, std::string> Package::load(
    const std::filesystem::path& zip_path) {
    std::error_code code;
    if (!std::filesystem::is_regular_file(zip_path, code)) {
        return std::unexpected(
            std::format("package not found: {}", zip_path.string()));
    }
    const auto size = std::filesystem::file_size(zip_path, code);
    if (code) {
        return std::unexpected(std::format("cannot stat package {}: {}",
                                           zip_path.string(), code.message()));
    }
    if (size > kMaxPackageBytes) {
        return std::unexpected(
            std::format("package is too large ({} bytes, limit {})", size,
                        kMaxPackageBytes));
    }
    std::ifstream input(zip_path, std::ios::binary);
    if (!input) {
        return std::unexpected(
            std::format("cannot open package: {}", zip_path.string()));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    input.read(reinterpret_cast<char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!input && !bytes.empty()) {
        return std::unexpected(
            std::format("failed to read package: {}", zip_path.string()));
    }
    return load_bytes(std::move(bytes), zip_path.filename().string());
}

std::expected<Package, std::string> Package::load_bytes(
    std::vector<std::byte> zip_bytes, std::string source_name) {
    auto archive_result = zip::Archive::open(std::move(zip_bytes));
    if (!archive_result) {
        return std::unexpected(
            std::format("{}: cannot open ZIP archive: {}", source_name,
                        archive_result.error()));
    }
    zip::Archive archive = std::move(*archive_result);
    Errors errors;
    Package package;
    package.source_name_ = std::move(source_name);

    // game.json
    if (!archive.contains("game.json")) {
        return std::unexpected(
            std::format("{}: ZIP archive is missing game.json", source_name));
    }
    auto game_text = archive.read_text("game.json");
    if (!game_text) {
        return std::unexpected(std::format("{}: cannot read game.json: {}",
                                           source_name, game_text.error()));
    }
    auto game_json = json::parse(*game_text);
    if (!game_json) {
        return std::unexpected(
            std::format("game.json: {}", game_json.error().format()));
    }
    if (!load_manifest(*game_json, package.manifest_, errors)) {
        return std::unexpected(errors.report());
    }

    // Music assets (validated early so maps can reference them).
    for (const auto& music : package.manifest_.music) {
        auto bytes = archive.read(music.path);
        if (!bytes) {
            errors.add("game.json",
                       std::format("music {}: cannot read {}: {}",
                                   quote_text(music.name), quote_text(music.path),
                                   bytes.error()));
            continue;
        }
        if (bytes->size() > kMaxMusicBytes) {
            errors.add("game.json",
                       std::format("music {}: file is larger than {} bytes",
                                   quote_text(music.name), kMaxMusicBytes));
            continue;
        }
        std::string wav_error;
        if (!validate_wav_impl(*bytes, &wav_error)) {
            errors.add("game.json",
                       std::format("music {}: {}: {}", quote_text(music.name),
                                   quote_text(music.path), wav_error));
            continue;
        }
        package.music_data_.emplace(music.name, std::move(*bytes));
    }

    // Maps.
    const std::vector<std::string> map_files = archive.list("maps/");
    if (map_files.empty()) {
        errors.add("game.json", "package contains no maps/ files");
    }
    if (map_files.size() > 256) {
        errors.add("game.json", "package contains more than 256 maps");
    }
    for (const auto& file : map_files) {
        if (!file.ends_with(".json")) {
            continue;
        }
        const std::string stem =
            file.substr(file.rfind('/') + 1, file.size() - file.rfind('/') - 1 -
                                               std::string(".json").size());
        auto text = archive.read_text(file);
        if (!text) {
            errors.add(file, std::format("cannot read file: {}", text.error()));
            continue;
        }
        auto parsed = json::parse(*text);
        if (!parsed) {
            errors.add(file, parsed.error().format());
            continue;
        }
        auto map = load_map(*parsed, stem, file, errors);
        if (!map) {
            continue;
        }
        if (package.maps_.contains(map->id)) {
            errors.add(file, std::format("duplicate map id {}", quote_text(map->id)));
            continue;
        }
        if (!map->music.empty() &&
            package.find_music(map->music) == nullptr) {
            errors.add(file, std::format("unknown music {}", quote_text(map->music)));
        }
        package.maps_.emplace(map->id, std::move(*map));
    }

    // Scripts.
    std::size_t script_total = 0;
    for (const auto& file : archive.list("scripts/")) {
        if (!file.ends_with(".gfs")) {
            continue;
        }
        auto text = archive.read_text(file);
        if (!text) {
            errors.add(file, std::format("cannot read file: {}", text.error()));
            continue;
        }
        script_total += text->size();
        if (script_total > kMaxScriptBytes) {
            errors.add(file, "package scripts exceed the 8 MiB limit");
            break;
        }
        package.scripts_.emplace(file, std::move(*text));
        package.script_paths_.push_back(file);
    }

    // Cross references: scripts.
    auto require_script = [&](const std::string& owner, std::string_view path,
                              std::string_view field) {
        if (!is_script_path(path)) {
            return;
        }
        if (!package.scripts_.contains(path)) {
            errors.add(owner, std::format("{} references missing script {}",
                                           field, quote_text(path)));
        }
    };
    for (const auto& [id, map] : package.maps_) {
        const std::string owner = std::format("maps/{}.json", id);
        require_script(owner, map.on_enter, "on_enter");
        for (const auto& npc : map.npcs) {
            require_script(owner, npc.script,
                           std::format("npc {} script", quote_text(npc.id)));
        }
        for (const auto& trigger : map.triggers) {
            require_script(owner, trigger.script,
                           std::format("trigger {} script", quote_text(trigger.id)));
        }
        for (const auto& exit : map.exits) {
            const MapDef* target = package.find_map(exit.to);
            if (!target) {
                errors.add(owner,
                           std::format("exit at ({}, {}) targets unknown map {}",
                                       exit.x, exit.y, quote_text(exit.to)));
                continue;
            }
            if (!target->in_bounds(exit.tx, exit.ty)) {
                errors.add(owner,
                           std::format("exit at ({}, {}) has destination ({}, "
                                       "{}) outside map {}",
                                       exit.x, exit.y, exit.tx, exit.ty,
                                       quote_text(exit.to)));
            } else if (!target->walkable(exit.tx, exit.ty)) {
                errors.add(owner,
                           std::format("exit at ({}, {}) lands on a solid tile",
                                       exit.x, exit.y));
            }
        }
    }

    // Cross references: items and enemies.
    for (const auto& [item_id, count] : package.manifest_.player.items) {
        if (!package.find_item(item_id)) {
            errors.add("game.json",
                       std::format("player starting item {} is not defined",
                                   quote_text(item_id)));
        }
    }
    for (const auto& enemy : package.manifest_.enemies) {
        for (const auto& drop : enemy.drops) {
            if (!package.find_item(drop.item)) {
                errors.add("game.json",
                           std::format("enemy {} drops unknown item {}",
                                       quote_text(enemy.id), quote_text(drop.item)));
            }
        }
    }

    // Cross references: equipment, skills, classes, actors, party, encounters,
    // achievements and battle AI skills.
    auto require_skill = [&](std::string_view owner, std::string_view skill) {
        if (!package.find_skill(skill)) {
            errors.add("game.json",
                       std::format("{} references unknown skill {}",
                                   owner, quote_text(skill)));
        }
    };
    auto require_class = [&](std::string_view owner, std::string_view cls) {
        if (!cls.empty() && !package.find_class(cls)) {
            errors.add("game.json",
                       std::format("{} references unknown class {}",
                                   owner, quote_text(cls)));
        }
    };
    auto require_actor = [&](std::string_view owner, std::string_view actor) {
        if (!package.find_actor(actor)) {
            errors.add("game.json",
                       std::format("{} references unknown actor {}",
                                   owner, quote_text(actor)));
        }
    };

    for (const auto& [slot, item_id] :
         package.manifest_.player.starting_equipment) {
        const ItemDef* item = package.find_item(item_id);
        if (!item) {
            errors.add("game.json",
                       std::format("starting equipment {} references unknown "
                                   "item {}",
                                   quote_text(slot), quote_text(item_id)));
            continue;
        }
        const auto item_slot = item->slot();
        if (!item_slot || std::string(equip_slot_name(*item_slot)) != slot) {
            errors.add("game.json",
                       std::format("starting equipment {} must be a {} item",
                                   quote_text(slot), quote_text(slot)));
        }
    }
    require_class("player", package.manifest_.player.class_id);
    for (const auto& skill : package.manifest_.player.skills) {
        require_skill("player", skill);
    }
    for (const auto& item : package.manifest_.items) {
        for (const auto& skill : item.skills) {
            require_skill(std::format("item {}", quote_text(item.id)), skill);
        }
        if (item.is_equipment() && item.amount > 0) {
            errors.add("game.json",
                       std::format("equipment item {} cannot have an \"amount\"",
                                   quote_text(item.id)));
        }
    }
    for (const auto& skill : package.manifest_.skills) {
        for (const auto& requirement : skill.prerequisites) {
            require_skill(std::format("skill {}", quote_text(skill.id)),
                          requirement);
        }
    }
    for (const auto& cls : package.manifest_.classes) {
        for (const auto& skill : cls.skills) {
            require_skill(std::format("class {}", quote_text(cls.id)), skill);
        }
    }
    for (const auto& enemy : package.manifest_.enemies) {
        for (const auto& skill : enemy.skills) {
            require_skill(std::format("enemy {}", quote_text(enemy.id)), skill);
        }
        for (const auto& rule : enemy.ai) {
            if (rule.action == "skill") {
                if (rule.skill.empty()) {
                    errors.add("game.json",
                               std::format("enemy {} AI rule uses skill but "
                                           "has no skill id",
                                           quote_text(enemy.id)));
                } else {
                    require_skill(
                        std::format("enemy {} AI", quote_text(enemy.id)),
                        rule.skill);
                }
            }
        }
    }
    for (const auto& actor : package.manifest_.actors) {
        require_class(std::format("actor {}", quote_text(actor.id)),
                      actor.class_id);
        for (const auto& skill : actor.skills) {
            require_skill(std::format("actor {}", quote_text(actor.id)), skill);
        }
    }
    for (const auto& actor : package.manifest_.party) {
        require_actor("party", actor);
    }
    for (const auto& encounter : package.manifest_.encounters) {
        for (const auto& enemy : encounter.enemies) {
            if (!package.find_enemy(enemy)) {
                errors.add("game.json",
                           std::format("encounter {} references unknown enemy "
                                       "{}",
                                       quote_text(encounter.id),
                                       quote_text(enemy)));
            }
        }
        for (const auto& ally : encounter.allies) {
            require_actor(std::format("encounter {}",
                                      quote_text(encounter.id)),
                          ally);
        }
        if (!encounter.music.empty() &&
            !package.find_music(encounter.music)) {
            errors.add("game.json",
                       std::format("encounter {} references unknown music {}",
                                   quote_text(encounter.id),
                                   quote_text(encounter.music)));
        }
    }
    for (const auto& achievement : package.manifest_.achievements) {
        if (!achievement.parent.empty() &&
            !package.find_achievement(achievement.parent)) {
            errors.add("game.json",
                       std::format("achievement {} has unknown parent {}",
                                   quote_text(achievement.id),
                                   quote_text(achievement.parent)));
        }
    }

    // Start position.
    package.start_map_id_ = package.manifest_.start_map;
    const MapDef* start = package.find_map(package.start_map_id_);
    if (!start) {
        errors.add("game.json",
                   std::format("start map {} is not defined",
                               quote_text(package.start_map_id_)));
    } else {
        if (!start->in_bounds(package.manifest_.start_x,
                              package.manifest_.start_y)) {
            errors.add("game.json", "start position is outside the start map");
        } else {
            if (!start->walkable(package.manifest_.start_x,
                                 package.manifest_.start_y)) {
                errors.add("game.json", "start position must be walkable");
            }
            if (start->npc_at(package.manifest_.start_x,
                              package.manifest_.start_y)) {
                errors.add("game.json",
                           "start position is occupied by an npc");
            }
        }
    }

    if (!errors.ok()) {
        return std::unexpected(errors.report());
    }
    if (package.maps_.empty()) {
        return std::unexpected(
            std::format("{}: package contains no usable maps", source_name));
    }
    return package;
}

std::optional<ItemKind> parse_item_kind(std::string_view text) {
    if (text == "heal") {
        return ItemKind::Heal;
    }
    if (text == "mana") {
        return ItemKind::Mana;
    }
    if (text == "key") {
        return ItemKind::Key;
    }
    if (text == "weapon") {
        return ItemKind::Weapon;
    }
    if (text == "armor") {
        return ItemKind::Armor;
    }
    if (text == "accessory") {
        return ItemKind::Accessory;
    }
    return std::nullopt;
}

std::string_view item_kind_name(ItemKind kind) {
    switch (kind) {
    case ItemKind::Heal:
        return "heal";
    case ItemKind::Mana:
        return "mana";
    case ItemKind::Key:
        return "key";
    case ItemKind::Weapon:
        return "weapon";
    case ItemKind::Armor:
        return "armor";
    case ItemKind::Accessory:
        return "accessory";
    }
    return "key";
}

std::optional<EquipSlot> parse_equip_slot(std::string_view text) {
    if (text == "weapon") {
        return EquipSlot::Weapon;
    }
    if (text == "armor") {
        return EquipSlot::Armor;
    }
    if (text == "accessory") {
        return EquipSlot::Accessory;
    }
    return std::nullopt;
}

std::string_view equip_slot_name(EquipSlot slot) {
    switch (slot) {
    case EquipSlot::Weapon:
        return "weapon";
    case EquipSlot::Armor:
        return "armor";
    case EquipSlot::Accessory:
        return "accessory";
    }
    return "weapon";
}

bool ItemDef::is_equipment() const {
    return kind == ItemKind::Weapon || kind == ItemKind::Armor ||
           kind == ItemKind::Accessory;
}

std::optional<EquipSlot> ItemDef::slot() const {
    switch (kind) {
    case ItemKind::Weapon:
        return EquipSlot::Weapon;
    case ItemKind::Armor:
        return EquipSlot::Armor;
    case ItemKind::Accessory:
        return EquipSlot::Accessory;
    default:
        return std::nullopt;
    }
}

bool ItemDef::consumable() const {
    return kind == ItemKind::Heal || kind == ItemKind::Mana;
}

bool is_hex_color(std::string_view text) {
    auto hex = [](char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
               (ch >= 'A' && ch <= 'F');
    };
    if (text.size() == 4) {
        return text[0] == '#' && hex(text[1]) && hex(text[2]) && hex(text[3]);
    }
    if (text.size() == 7) {
        if (text[0] != '#') {
            return false;
        }
        for (std::size_t index = 1; index < text.size(); ++index) {
            if (!hex(text[index])) {
                return false;
            }
        }
        return true;
    }
    return false;
}

const SkillDef* Package::find_skill(std::string_view id) const {
    for (const auto& skill : manifest_.skills) {
        if (skill.id == id) {
            return &skill;
        }
    }
    return nullptr;
}

const ClassDef* Package::find_class(std::string_view id) const {
    for (const auto& cls : manifest_.classes) {
        if (cls.id == id) {
            return &cls;
        }
    }
    return nullptr;
}

const AchievementDef* Package::find_achievement(std::string_view id) const {
    for (const auto& achievement : manifest_.achievements) {
        if (achievement.id == id) {
            return &achievement;
        }
    }
    return nullptr;
}

const ActorDef* Package::find_actor(std::string_view id) const {
    for (const auto& actor : manifest_.actors) {
        if (actor.id == id) {
            return &actor;
        }
    }
    return nullptr;
}

const EncounterDef* Package::find_encounter(std::string_view id) const {
    for (const auto& encounter : manifest_.encounters) {
        if (encounter.id == id) {
            return &encounter;
        }
    }
    return nullptr;
}

} // namespace gf::game
