#include "content.hpp"

#include "utf8.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <unordered_set>

namespace gf {
namespace {

constexpr std::size_t kMaxErrors = 80;
constexpr int kMaxScriptDepth = 24;
constexpr int kMaxConditionDepth = 24;

Theme default_theme() {
    Theme theme;
    theme.bg = *parse_color("#0b0e14");
    theme.panel = *parse_color("#151b26");
    theme.panel_alt = *parse_color("#1e2736");
    theme.border = *parse_color("#3a4a60");
    theme.text = *parse_color("#d8deea");
    theme.dim = *parse_color("#78869b");
    theme.accent = *parse_color("#e9c46a");
    theme.danger = *parse_color("#e07a7a");
    theme.success = *parse_color("#85d18c");
    theme.hp = *parse_color("#7ecc92");
    theme.gold = *parse_color("#e9c46a");
    theme.title = *parse_color("#f2d38a");
    return theme;
}

bool is_printable_glyph(const std::string& glyph) {
    const auto cps = utf8_decode(glyph);
    if (cps.size() != 1) {
        return false;
    }
    const char32_t cp = cps.front();
    if (cp < 0x20 || cp == 0x7F) {
        return false;
    }
    return glyph_width(cp) == 1;
}

std::string sanitize_for_diagnostic(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (static_cast<unsigned char>(c) < 0x20) {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

class Loader {
public:
    LoadResult run(const std::filesystem::path& directory) {
        result_.data = std::make_shared<GameData>();
        data_ = result_.data.get();
        data_->theme = default_theme();

        std::error_code ec;
        if (!std::filesystem::exists(directory, ec)) {
            error("game", "directory does not exist: " + directory.string());
            return finish();
        }
        if (!std::filesystem::is_directory(directory, ec)) {
            error("game", "not a directory: " + directory.string());
            return finish();
        }
        root_ = std::filesystem::absolute(directory, ec);
        if (ec) {
            root_ = directory;
        }
        data_->root = root_.string();

        const auto manifest_path = root_ / "game.json";
        std::string parse_error;
        auto manifest = json::parse_file(manifest_path, &parse_error);
        if (!manifest) {
            error("game.json", parse_error);
            return finish();
        }
        if (!manifest->is_object()) {
            error("game.json", "top-level value must be an object");
            return finish();
        }

        load_manifest(*manifest);
        if (error_count_ >= static_cast<int>(kMaxErrors)) {
            return finish();
        }
        load_maps(*manifest);
        validate_cross_references();
        return finish();
    }

private:
    void error(const std::string& path, const std::string& message) {
        if (error_count_ >= static_cast<int>(kMaxErrors)) {
            return;
        }
        result_.errors.push_back(make_diagnostic(path, message));
        ++error_count_;
        if (error_count_ == static_cast<int>(kMaxErrors)) {
            result_.errors.push_back(
                "too many errors; remaining problems were not reported");
        }
    }

    void warning(const std::string& path, const std::string& message) {
        result_.warnings.push_back(make_diagnostic(path, message));
    }

    LoadResult finish() {
        if (data_) {
            data_->map_order.clear();
            for (const auto& [id, unused] : data_->maps) {
                (void)unused;
                data_->map_order.push_back(id);
            }
            std::sort(data_->map_order.begin(), data_->map_order.end());
        }
        return result_;
    }

    std::optional<std::string> string_field(const json::Value& object,
                                            std::string_view key,
                                            const std::string& path,
                                            bool required) {
        const json::Value* value = object.find(key);
        if (!value) {
            if (required) {
                error(path, "missing required field '" + std::string(key) + "'");
            }
            return std::nullopt;
        }
        if (!value->is_string()) {
            error(path + "." + std::string(key),
                  "expected string, got " + json::type_name(*value));
            return std::nullopt;
        }
        return value->as_string();
    }

    std::optional<int> integer_value(const json::Value& value,
                                     const std::string& path) {
        if (!value.is_number()) {
            error(path, "expected a number, got " + json::type_name(value));
            return std::nullopt;
        }
        const double number = value.as_double();
        if (number != std::floor(number)) {
            error(path, "expected an integer");
            return std::nullopt;
        }
        return value.as_int();
    }

    std::optional<int> int_field(const json::Value& object,
                                 std::string_view key, const std::string& path,
                                 bool required) {
        const json::Value* value = object.find(key);
        if (!value) {
            if (required) {
                error(path, "missing required field '" + std::string(key) + "'");
            }
            return std::nullopt;
        }
        return integer_value(*value, path + "." + std::string(key));
    }

    std::optional<bool> bool_field(const json::Value& object,
                                   std::string_view key,
                                   const std::string& path) {
        const json::Value* value = object.find(key);
        if (!value) {
            return std::nullopt;
        }
        if (!value->is_bool()) {
            error(path + "." + std::string(key),
                  "expected boolean, got " + json::type_name(*value));
            return std::nullopt;
        }
        return value->as_bool();
    }

    Style style_from(const json::Value& object, const std::string& path,
                     const Style& base, bool allow_background = true) {
        Style style = base;
        const json::Value* fg = object.find("color");
        if (!fg) {
            fg = object.find("fg");
        }
        if (fg) {
            if (!fg->is_string()) {
                error(path + ".color", "expected a color string");
            } else {
                std::string color_error;
                const auto parsed = parse_color(fg->as_string(), &color_error);
                if (!parsed) {
                    error(path + ".color", color_error);
                } else {
                    style.fg = *parsed;
                }
            }
        }
        if (allow_background) {
            if (const auto* bg = object.find("bg")) {
                if (!bg->is_string()) {
                    error(path + ".bg", "expected a color string");
                } else {
                    std::string color_error;
                    const auto parsed = parse_color(bg->as_string(), &color_error);
                    if (!parsed) {
                        error(path + ".bg", color_error);
                    } else {
                        style.bg = *parsed;
                    }
                }
            }
        }
        if (const auto bold = bool_field(object, "bold", path)) {
            style.bold = *bold;
        }
        if (const auto dim = bool_field(object, "dim", path)) {
            style.dim = *dim;
        }
        if (const auto underline = bool_field(object, "underline", path)) {
            style.underline = *underline;
        }
        return style;
    }

    void load_theme(const json::Value& manifest) {
        const json::Value* theme = manifest.find("theme");
        if (!theme) {
            return;
        }
        if (!theme->is_object()) {
            error("game.json.theme", "expected an object");
            return;
        }
        struct ThemeField {
            const char* key;
            Color Theme::*member;
        };
        const ThemeField fields[] = {
            {"bg", &Theme::bg},
            {"panel", &Theme::panel},
            {"panel_alt", &Theme::panel_alt},
            {"border", &Theme::border},
            {"text", &Theme::text},
            {"dim", &Theme::dim},
            {"accent", &Theme::accent},
            {"danger", &Theme::danger},
            {"success", &Theme::success},
            {"hp", &Theme::hp},
            {"gold", &Theme::gold},
            {"title", &Theme::title},
        };
        for (const auto& [key, member] : fields) {
            const json::Value* value = theme->find(key);
            if (!value) {
                continue;
            }
            if (!value->is_string()) {
                error(std::string("game.json.theme.") + key,
                      "expected a color string");
                continue;
            }
            std::string color_error;
            const auto parsed = parse_color(value->as_string(), &color_error);
            if (!parsed) {
                error(std::string("game.json.theme.") + key, color_error);
            } else {
                data_->theme.*member = *parsed;
            }
        }
    }

    void load_manifest(const json::Value& manifest) {
        if (const auto format = int_field(manifest, "format", "game.json", false)) {
            data_->format = *format;
            if (*format != 1) {
                error("game.json.format",
                      "unsupported format version " + std::to_string(*format) +
                          " (this engine reads format 1)");
            }
        }
        data_->id = string_field(manifest, "id", "game.json", true).value_or("game");
        data_->title =
            string_field(manifest, "title", "game.json", true).value_or("GlyphForge");
        data_->subtitle = string_field(manifest, "subtitle", "game.json", false)
                              .value_or("");
        data_->author =
            string_field(manifest, "author", "game.json", false).value_or("");
        data_->version =
            string_field(manifest, "version", "game.json", false).value_or("");

        std::string save_key =
            string_field(manifest, "save_key", "game.json", false)
                .value_or(data_->id);
        bool invalid_key = save_key.empty();
        for (char c : save_key) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (!(std::isalnum(uc) || c == '_' || c == '-')) {
                invalid_key = true;
                break;
            }
        }
        if (invalid_key) {
            warning("game.json.save_key",
                    "save_key must use only letters, digits, '-' and '_'; "
                    "falling back to the game id");
            save_key = "save";
            for (char c : data_->id) {
                const unsigned char uc = static_cast<unsigned char>(c);
                if (std::isalnum(uc) || c == '_' || c == '-') {
                    save_key.push_back(c);
                }
            }
        }
        data_->save_key = save_key;

        load_theme(manifest);

        const json::Value* tiles = manifest.find("tiles");
        if (!tiles || !tiles->is_object()) {
            error("game.json.tiles", "missing required object 'tiles'");
        } else {
            load_tiles(*tiles);
        }
        if (const json::Value* items = manifest.find("items")) {
            if (!items->is_object()) {
                error("game.json.items", "expected an object");
            } else {
                load_items(*items);
            }
        }
        if (const json::Value* enemies = manifest.find("enemies")) {
            if (!enemies->is_object()) {
                error("game.json.enemies", "expected an object");
            } else {
                load_enemies(*enemies);
            }
        }

        load_player(manifest);

        data_->start_map =
            string_field(manifest, "start_map", "game.json", true).value_or("");
        const json::Value* start_pos = manifest.find("start_pos");
        if (!start_pos) {
            error("game.json", "missing required field 'start_pos'");
        } else if (start_pos->is_object()) {
            const auto x = int_field(*start_pos, "x", "game.json.start_pos", true);
            const auto y = int_field(*start_pos, "y", "game.json.start_pos", true);
            if (x && y) {
                data_->start_pos = {*x, *y};
            }
        } else if (start_pos->is_array() && start_pos->size() == 2) {
            const auto x = integer_value((*start_pos)[0], "game.json.start_pos[0]");
            const auto y = integer_value((*start_pos)[1], "game.json.start_pos[1]");
            if (x && y) {
                data_->start_pos = {*x, *y};
            }
        } else {
            error("game.json.start_pos", "expected {x, y} or [x, y]");
        }
    }

    void load_tiles(const json::Value& tiles) {
        if (tiles.object_items().empty()) {
            error("game.json.tiles", "tile palette must not be empty");
        }
        for (const auto& [key, value] : tiles.object_items()) {
            const std::string path = "game.json.tiles[" + key + "]";
            if (!is_printable_glyph(key)) {
                error(path, "tile key must be exactly one printable character "
                            "with display width 1");
                continue;
            }
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            TileDef tile;
            tile.key = key;
            tile.glyph = string_field(value, "glyph", path, false).value_or(key);
            if (!is_printable_glyph(tile.glyph)) {
                error(path + ".glyph",
                      "glyph must be exactly one printable character with "
                      "display width 1");
            }
            tile.name = string_field(value, "name", path, false).value_or("");
            tile.walkable = bool_field(value, "walkable", path).value_or(false);
            Style base;
            base.fg = data_->theme.text;
            base.bg = data_->theme.bg;
            tile.style = style_from(value, path, base);
            data_->tiles[key] = tile;
        }
    }

    void load_items(const json::Value& items) {
        for (const auto& [id, value] : items.object_items()) {
            const std::string path = "game.json.items[" + id + "]";
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            ItemDef item;
            item.id = id;
            item.name = string_field(value, "name", path, true).value_or(id);
            item.glyph =
                string_field(value, "glyph", path, true).value_or("?");
            if (!is_printable_glyph(item.glyph)) {
                error(path + ".glyph",
                      "glyph must be exactly one printable character with "
                      "display width 1");
            }
            item.description =
                string_field(value, "description", path, false).value_or("");
            item.heal = int_field(value, "heal", path, false).value_or(0);
            if (item.heal < 0) {
                error(path + ".heal", "must not be negative");
                item.heal = 0;
            }
            item.key_item = bool_field(value, "key_item", path).value_or(false);
            Style base;
            base.fg = data_->theme.accent;
            item.style = style_from(value, path, base);
            data_->items[id] = item;
        }
    }

    void load_enemies(const json::Value& enemies) {
        for (const auto& [id, value] : enemies.object_items()) {
            const std::string path = "game.json.enemies[" + id + "]";
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            EnemyDef enemy;
            enemy.id = id;
            enemy.name = string_field(value, "name", path, true).value_or(id);
            enemy.glyph =
                string_field(value, "glyph", path, true).value_or("?");
            if (!is_printable_glyph(enemy.glyph)) {
                error(path + ".glyph",
                      "glyph must be exactly one printable character with "
                      "display width 1");
            }
            enemy.hp = int_field(value, "hp", path, true).value_or(10);
            enemy.atk = int_field(value, "atk", path, false).value_or(3);
            enemy.defense = int_field(value, "def", path, false).value_or(0);
            enemy.xp = int_field(value, "xp", path, false).value_or(5);
            enemy.gold = int_field(value, "gold", path, false).value_or(3);
            if (enemy.hp < 1) {
                error(path + ".hp", "must be at least 1");
                enemy.hp = 1;
            }
            if (enemy.atk < 0 || enemy.defense < 0) {
                error(path, "atk and def must not be negative");
                enemy.atk = std::max(0, enemy.atk);
                enemy.defense = std::max(0, enemy.defense);
            }
            if (enemy.xp < 0 || enemy.gold < 0) {
                error(path, "xp and gold must not be negative");
                enemy.xp = std::max(0, enemy.xp);
                enemy.gold = std::max(0, enemy.gold);
            }
            enemy.intro =
                string_field(value, "intro", path, false).value_or("");
            enemy.defeat_text =
                string_field(value, "defeat_text", path, false).value_or("");
            if (const json::Value* drop = value.find("drop")) {
                if (!drop->is_object()) {
                    error(path + ".drop", "expected an object");
                } else {
                    enemy.drop_item = string_field(*drop, "item", path + ".drop", true)
                                          .value_or("");
                    enemy.drop_count =
                        int_field(*drop, "count", path + ".drop", false).value_or(1);
                    enemy.drop_chance =
                        int_field(*drop, "chance", path + ".drop", false)
                            .value_or(100);
                    if (enemy.drop_count < 1) {
                        error(path + ".drop.count", "must be at least 1");
                        enemy.drop_count = 1;
                    }
                    if (enemy.drop_chance < 0 || enemy.drop_chance > 100) {
                        error(path + ".drop.chance", "must be in 0..100");
                        enemy.drop_chance =
                            std::clamp(enemy.drop_chance, 0, 100);
                    }
                }
            }
            Style base;
            base.fg = data_->theme.danger;
            enemy.style = style_from(value, path, base, false);
            data_->enemies[id] = enemy;
        }
    }

    void load_player(const json::Value& manifest) {
        data_->player.style.fg = data_->theme.title;
        const json::Value* player = manifest.find("player");
        if (!player) {
            return;
        }
        if (!player->is_object()) {
            error("game.json.player", "expected an object");
            return;
        }
        data_->player.name =
            string_field(*player, "name", "game.json.player", false)
                .value_or(data_->player.name);
        data_->player.glyph =
            string_field(*player, "glyph", "game.json.player", false)
                .value_or(data_->player.glyph);
        if (!is_printable_glyph(data_->player.glyph)) {
            error("game.json.player.glyph",
                  "glyph must be exactly one printable character with display "
                  "width 1");
        }
        data_->player.max_hp =
            int_field(*player, "max_hp", "game.json.player", false)
                .value_or(data_->player.max_hp);
        if (const auto hp = int_field(*player, "hp", "game.json.player", false)) {
            data_->player.max_hp = *hp;
        }
        data_->player.attack =
            int_field(*player, "atk", "game.json.player", false)
                .value_or(data_->player.attack);
        data_->player.defense =
            int_field(*player, "def", "game.json.player", false)
                .value_or(data_->player.defense);
        data_->player.gold =
            int_field(*player, "gold", "game.json.player", false)
                .value_or(data_->player.gold);
        if (data_->player.max_hp < 1) {
            error("game.json.player.max_hp", "must be at least 1");
            data_->player.max_hp = 1;
        }
        if (data_->player.attack < 0 || data_->player.defense < 0 ||
            data_->player.gold < 0) {
            error("game.json.player", "atk, def and gold must not be negative");
        }
        const json::Value* inventory = player->find("inventory");
        if (inventory) {
            if (!inventory->is_array()) {
                error("game.json.player.inventory", "expected an array");
            } else {
                for (std::size_t i = 0; i < inventory->size(); ++i) {
                    const json::Value& entry = (*inventory)[i];
                    const std::string path = "game.json.player.inventory[" +
                                             std::to_string(i) + "]";
                    std::string item_id;
                    int count = 1;
                    if (entry.is_string()) {
                        item_id = entry.as_string();
                    } else if (entry.is_object()) {
                        item_id = string_field(entry, "item", path, true).value_or("");
                        count = int_field(entry, "count", path, false).value_or(1);
                        if (count < 1) {
                            error(path + ".count", "must be at least 1");
                            count = 1;
                        }
                    } else {
                        error(path, "expected a string or {item, count}");
                        continue;
                    }
                    if (!item_id.empty()) {
                        data_->player.inventory[item_id] += count;
                    }
                }
            }
        }
        Style base;
        base.fg = data_->theme.title;
        data_->player.style = style_from(*player, "game.json.player", base, false);
    }

    void load_maps(const json::Value& manifest) {
        std::vector<std::filesystem::path> map_files;
        const json::Value* listed = manifest.find("maps");
        if (listed) {
            if (!listed->is_array() || listed->size() == 0) {
                error("game.json.maps", "expected a non-empty array of filenames");
                return;
            }
            for (std::size_t i = 0; i < listed->size(); ++i) {
                if (!(*listed)[i].is_string()) {
                    error("game.json.maps[" + std::to_string(i) + "]",
                          "expected a filename string");
                    continue;
                }
                map_files.push_back(root_ / "maps" /
                                    (*listed)[i].as_string());
            }
        } else {
            const auto maps_dir = root_ / "maps";
            std::error_code ec;
            if (!std::filesystem::exists(maps_dir, ec) ||
                !std::filesystem::is_directory(maps_dir, ec)) {
                error("maps", "missing maps directory");
                return;
            }
            for (const auto& entry :
                 std::filesystem::directory_iterator(maps_dir, ec)) {
                if (ec) {
                    break;
                }
                if (!entry.is_regular_file()) {
                    continue;
                }
                if (entry.path().extension() == ".json") {
                    map_files.push_back(entry.path());
                }
            }
            std::sort(map_files.begin(), map_files.end());
        }

        if (map_files.empty()) {
            error("maps", "no map JSON files found");
            return;
        }
        for (const auto& path : map_files) {
            load_map_file(path);
        }
    }

    std::string relative_path(const std::filesystem::path& path) const {
        std::error_code ec;
        const auto rel = std::filesystem::relative(path, root_, ec);
        return ec ? path.string() : rel.generic_string();
    }

    void load_map_file(const std::filesystem::path& path) {
        const std::string rel = relative_path(path);
        std::string parse_error;
        auto parsed = json::parse_file(path, &parse_error);
        if (!parsed) {
            error(rel, parse_error);
            return;
        }
        if (!parsed->is_object()) {
            error(rel, "top-level value must be an object");
            return;
        }
        const json::Value& map_json = *parsed;
        MapData map;
        map.id = string_field(map_json, "id", rel, false)
                     .value_or(path.stem().string());
        if (map.id.empty()) {
            error(rel + ".id", "map id must not be empty");
            map.id = path.stem().string();
        }
        if (data_->maps.count(map.id)) {
            error(rel, "duplicate map id '" + map.id + "'");
            return;
        }
        map.name =
            string_field(map_json, "name", rel, false).value_or(map.id);

        const json::Value* rows = map_json.find("tiles");
        if (!rows || !rows->is_array() || rows->size() == 0) {
            error(rel + ".tiles", "expected a non-empty array of strings");
            return;
        }
        int inferred_width = -1;
        std::unordered_set<std::string> missing_tiles;
        for (std::size_t y = 0; y < rows->size(); ++y) {
            if (!(*rows)[y].is_string()) {
                error(rel + ".tiles[" + std::to_string(y) + "]",
                      "expected a string");
                return;
            }
            const auto codepoints = utf8_decode((*rows)[y].as_string());
            if (codepoints.empty()) {
                error(rel + ".tiles[" + std::to_string(y) + "]",
                      "map rows must not be empty");
                return;
            }
            if (inferred_width < 0) {
                inferred_width = static_cast<int>(codepoints.size());
            } else if (static_cast<int>(codepoints.size()) != inferred_width) {
                error(rel + ".tiles[" + std::to_string(y) + "]",
                      "all map rows must have the same width");
                return;
            }
            std::vector<std::string> row;
            row.reserve(codepoints.size());
            for (char32_t cp : codepoints) {
                const std::string symbol = utf8_encode(cp);
                if (glyph_width(cp) != 1 || cp < 0x20 || cp == 0x7F) {
                    error(rel + ".tiles[" + std::to_string(y) + "]",
                          "map cells must be single-width printable characters");
                    return;
                }
                if (!data_->tiles.count(symbol) &&
                    missing_tiles.insert(symbol).second) {
                    error(rel + ".tiles",
                          "unknown tile symbol '" + symbol +
                              "' (not in game.json tiles)");
                }
                row.push_back(symbol);
            }
            map.cells.push_back(std::move(row));
        }
        map.height = static_cast<int>(map.cells.size());
        map.width = inferred_width;
        if (const auto width = int_field(map_json, "width", rel, false)) {
            if (*width != map.width) {
                error(rel + ".width",
                      "declared width " + std::to_string(*width) +
                          " does not match row width " +
                          std::to_string(map.width));
            }
        }
        if (const auto height = int_field(map_json, "height", rel, false)) {
            if (*height != map.height) {
                error(rel + ".height",
                      "declared height " + std::to_string(*height) +
                          " does not match row count " +
                          std::to_string(map.height));
            }
        }

        if (const json::Value* entities = map_json.find("entities")) {
            load_entities(*entities, map, rel);
        }
        if (const json::Value* triggers = map_json.find("triggers")) {
            load_triggers(*triggers, map, rel);
        }
        if (const json::Value* exits = map_json.find("exits")) {
            load_exits(*exits, map, rel);
        }
        if (const json::Value* on_enter = map_json.find("on_enter")) {
            load_script(*on_enter, rel + ".on_enter", map.on_enter, 0);
        }

        data_->maps[map.id] = std::move(map);
    }

    void load_entities(const json::Value& entities, MapData& map,
                       const std::string& rel) {
        if (!entities.is_array()) {
            error(rel + ".entities", "expected an array");
            return;
        }
        std::set<std::string> ids;
        for (std::size_t i = 0; i < entities.size(); ++i) {
            const std::string path =
                rel + ".entities[" + std::to_string(i) + "]";
            const json::Value& value = entities[i];
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            EntityDef entity;
            entity.id = string_field(value, "id", path, false)
                            .value_or("entity_" + std::to_string(i));
            if (!ids.insert(entity.id).second) {
                error(path + ".id",
                      "duplicate entity id '" + entity.id + "' in map");
            }
            entity.name =
                string_field(value, "name", path, false).value_or(entity.id);
            entity.glyph =
                string_field(value, "glyph", path, true).value_or("?");
            if (!is_printable_glyph(entity.glyph)) {
                error(path + ".glyph",
                      "glyph must be exactly one printable character with "
                      "display width 1");
            }
            const auto x = int_field(value, "x", path, true);
            const auto y = int_field(value, "y", path, true);
            if (!x || !y) {
                continue;
            }
            entity.x = *x;
            entity.y = *y;
            if (!map.cells.empty() && (entity.x < 0 || entity.y < 0 ||
                                       entity.x >= map.width ||
                                       entity.y >= map.height)) {
                error(path, "entity position is outside the map");
                continue;
            }
            entity.solid = bool_field(value, "solid", path).value_or(true);
            if (const json::Value* condition = value.find("show_if")) {
                if (auto parsed = load_condition(*condition, path + ".show_if", 0)) {
                    entity.show_if = std::move(*parsed);
                }
            }
            if (const json::Value* condition = value.find("hide_if")) {
                if (auto parsed = load_condition(*condition, path + ".hide_if", 0)) {
                    entity.hide_if = std::move(*parsed);
                }
            }
            if (const json::Value* script = value.find("script")) {
                load_script(*script, path + ".script", entity.script, 0);
            }
            Style base;
            base.fg = data_->theme.text;
            entity.style = style_from(value, path, base, false);
            if (const TileDef* tile = data_->tile_at(map, entity.x, entity.y)) {
                if (!tile->walkable && entity.solid) {
                    warning(path, "solid entity is placed on a non-walkable tile");
                }
            }
            map.entities.push_back(std::move(entity));
        }
    }

    void load_triggers(const json::Value& triggers, MapData& map,
                       const std::string& rel) {
        if (!triggers.is_array()) {
            error(rel + ".triggers", "expected an array");
            return;
        }
        std::set<std::string> ids;
        for (std::size_t i = 0; i < triggers.size(); ++i) {
            const std::string path =
                rel + ".triggers[" + std::to_string(i) + "]";
            const json::Value& value = triggers[i];
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            TriggerDef trigger;
            trigger.id = string_field(value, "id", path, false)
                             .value_or("trigger_" + std::to_string(i));
            if (!ids.insert(trigger.id).second) {
                error(path + ".id",
                      "duplicate trigger id '" + trigger.id + "' in map");
            }
            const auto x = int_field(value, "x", path, true);
            const auto y = int_field(value, "y", path, true);
            const int w = int_field(value, "w", path, false).value_or(1);
            const int h = int_field(value, "h", path, false).value_or(1);
            if (!x || !y) {
                continue;
            }
            trigger.area = {*x, *y, w, h};
            if (w < 1 || h < 1) {
                error(path, "trigger width and height must be at least 1");
                continue;
            }
            if (!map.cells.empty() &&
                (trigger.area.x < 0 || trigger.area.y < 0 ||
                 trigger.area.x + trigger.area.w > map.width ||
                 trigger.area.y + trigger.area.h > map.height)) {
                error(path, "trigger area is outside the map");
                continue;
            }
            trigger.once = bool_field(value, "once", path).value_or(true);
            if (const json::Value* condition = value.find("require")) {
                if (auto parsed = load_condition(*condition, path + ".require", 0)) {
                    trigger.require = std::move(*parsed);
                }
            }
            if (const json::Value* script = value.find("script")) {
                load_script(*script, path + ".script", trigger.script, 0);
            } else {
                error(path, "missing required field 'script'");
            }
            trigger.glyph =
                string_field(value, "glyph", path, false).value_or("");
            if (!trigger.glyph.empty() && !is_printable_glyph(trigger.glyph)) {
                error(path + ".glyph",
                      "glyph must be a single-width printable character");
            }
            Style base;
            base.fg = data_->theme.accent;
            trigger.style = style_from(value, path, base, false);
            map.triggers.push_back(std::move(trigger));
        }
    }

    void load_exits(const json::Value& exits, MapData& map,
                    const std::string& rel) {
        if (!exits.is_array()) {
            error(rel + ".exits", "expected an array");
            return;
        }
        std::set<std::pair<int, int>> occupied;
        for (std::size_t i = 0; i < exits.size(); ++i) {
            const std::string path =
                rel + ".exits[" + std::to_string(i) + "]";
            const json::Value& value = exits[i];
            if (!value.is_object()) {
                error(path, "expected an object");
                continue;
            }
            ExitDef exit;
            const auto x = int_field(value, "x", path, true);
            const auto y = int_field(value, "y", path, true);
            if (!x || !y) {
                continue;
            }
            exit.x = *x;
            exit.y = *y;
            if (!map.cells.empty() &&
                (exit.x < 0 || exit.y < 0 || exit.x >= map.width ||
                 exit.y >= map.height)) {
                error(path, "exit position is outside the map");
                continue;
            }
            if (!occupied.insert({exit.x, exit.y}).second) {
                error(path, "two exits occupy the same tile");
            }
            exit.to_map = string_field(value, "to", path, true).value_or("");
            const json::Value* at = value.find("at");
            if (!at) {
                error(path, "missing required field 'at' (destination [x, y])");
            } else if (at->is_array() && at->size() == 2) {
                const auto tx = integer_value((*at)[0], path + ".at[0]");
                const auto ty = integer_value((*at)[1], path + ".at[1]");
                if (tx && ty) {
                    exit.to_x = *tx;
                    exit.to_y = *ty;
                }
            } else if (at->is_object()) {
                exit.to_x = int_field(*at, "x", path + ".at", true).value_or(0);
                exit.to_y = int_field(*at, "y", path + ".at", true).value_or(0);
            } else {
                error(path + ".at", "expected [x, y] or {x, y}");
            }
            if (const json::Value* condition = value.find("require")) {
                if (auto parsed = load_condition(*condition, path + ".require", 0)) {
                    exit.require = std::move(*parsed);
                }
            }
            exit.locked_message =
                string_field(value, "locked_message", path, false).value_or("");
            exit.glyph =
                string_field(value, "glyph", path, false).value_or("");
            if (!exit.glyph.empty() && !is_printable_glyph(exit.glyph)) {
                error(path + ".glyph",
                      "glyph must be a single-width printable character");
            }
            Style base;
            base.fg = data_->theme.dim;
            exit.style = style_from(value, path, base, false);
            map.exits.push_back(std::move(exit));
        }
    }

    std::optional<Condition> load_condition(const json::Value& value,
                                            const std::string& path,
                                            int depth) {
        if (depth > kMaxConditionDepth) {
            error(path, "condition nesting is too deep");
            return std::nullopt;
        }
        if (!value.is_object()) {
            error(path, "expected a condition object");
            return std::nullopt;
        }
        static const std::set<std::string> primary_keys = {
            "always", "all",       "any",     "not",     "flag",
            "not_flag", "has_item", "var",    "gold",    "hp_below"};
        std::set<std::string> present;
        for (const auto& [key, unused] : value.object_items()) {
            (void)unused;
            if (primary_keys.count(key)) {
                present.insert(key);
            }
        }
        if (present.size() != 1) {
            error(path, present.empty()
                            ? "condition needs one of: always, all, any, not, "
                              "flag, not_flag, has_item, var, gold, hp_below"
                            : "condition must use exactly one primary key");
            return std::nullopt;
        }

        const std::string& kind = *present.begin();
        Condition condition;
        if (kind == "always") {
            condition.kind = ConditionKind::Always;
            if (!value.find("always")->as_bool(false)) {
                error(path + ".always", "only 'always: true' is supported");
                return std::nullopt;
            }
            return condition;
        }
        if (kind == "flag" || kind == "not_flag") {
            condition.kind = kind == "flag" ? ConditionKind::Flag
                                            : ConditionKind::NotFlag;
            auto key = string_field(value, kind, path, true);
            if (!key) {
                return std::nullopt;
            }
            condition.key = *key;
            return condition;
        }
        if (kind == "has_item") {
            condition.kind = ConditionKind::HasItem;
            auto item = string_field(value, "has_item", path, true);
            if (!item) {
                return std::nullopt;
            }
            condition.key = *item;
            condition.value = int_field(value, "count", path, false).value_or(1);
            if (condition.value < 1) {
                error(path + ".count", "must be at least 1");
                condition.value = 1;
            }
            return condition;
        }
        if (kind == "var" || kind == "gold") {
            condition.kind =
                kind == "var" ? ConditionKind::Var : ConditionKind::Gold;
            if (kind == "var") {
                auto key = string_field(value, "var", path, true);
                if (!key) {
                    return std::nullopt;
                }
                condition.key = *key;
            }
            condition.compare =
                string_field(value, "op", path, false).value_or(">=");
            static const std::set<std::string> ops = {"==", "!=", ">", ">=",
                                                     "<", "<="};
            if (!ops.count(condition.compare)) {
                error(path + ".op",
                      "expected one of ==, !=, >, >=, <, <=");
                condition.compare = ">=";
            }
            auto number = int_field(value, "value", path, true);
            if (!number) {
                return std::nullopt;
            }
            condition.value = *number;
            return condition;
        }
        if (kind == "hp_below") {
            condition.kind = ConditionKind::HpBelow;
            auto number = int_field(value, "hp_below", path, true);
            if (!number) {
                return std::nullopt;
            }
            condition.value = *number;
            return condition;
        }
        if (kind == "not") {
            condition.kind = ConditionKind::Not;
            auto child = load_condition(*value.find("not"), path + ".not",
                                        depth + 1);
            if (!child) {
                return std::nullopt;
            }
            condition.children.push_back(std::move(*child));
            return condition;
        }
        // all / any
        condition.kind =
            kind == "all" ? ConditionKind::All : ConditionKind::Any;
        const json::Value* list = value.find(kind);
        if (!list->is_array()) {
            error(path + "." + kind, "expected an array of conditions");
            return std::nullopt;
        }
        for (std::size_t i = 0; i < list->size(); ++i) {
            auto child = load_condition((*list)[i],
                                        path + "." + kind + "[" +
                                            std::to_string(i) + "]",
                                        depth + 1);
            if (child) {
                condition.children.push_back(std::move(*child));
            }
        }
        return condition;
    }

    bool load_script(const json::Value& value, const std::string& path,
                     std::vector<Step>& out, int depth) {
        if (depth > kMaxScriptDepth) {
            error(path, "script nesting is too deep");
            return false;
        }
        if (!value.is_array()) {
            error(path, "expected an array of steps");
            return false;
        }
        bool ok = true;
        for (std::size_t i = 0; i < value.size(); ++i) {
            auto step = load_step(value[i], path + "[" + std::to_string(i) + "]",
                                  depth);
            if (step) {
                out.push_back(std::move(*step));
            } else {
                ok = false;
            }
        }
        return ok;
    }

    bool load_sub_script(const json::Value& object, std::string_view key,
                         const std::string& path, std::vector<Step>& out,
                         int depth) {
        const json::Value* script = object.find(key);
        if (!script) {
            return true;
        }
        return load_script(*script, path + "." + std::string(key), out,
                           depth + 1);
    }

    std::optional<Step> load_step(const json::Value& value,
                                  const std::string& path, int depth) {
        if (!value.is_object()) {
            error(path, "expected a step object");
            return std::nullopt;
        }
        const auto op_name = string_field(value, "op", path, true);
        if (!op_name) {
            return std::nullopt;
        }
        Step step;
        if (*op_name == "say") {
            step.op = StepOp::Say;
            auto text = string_field(value, "text", path, true);
            if (!text) {
                return std::nullopt;
            }
            step.text = *text;
            step.speaker =
                string_field(value, "speaker", path, false).value_or("");
            return step;
        }
        if (*op_name == "log") {
            step.op = StepOp::Log;
            auto text = string_field(value, "text", path, true);
            if (!text) {
                return std::nullopt;
            }
            step.text = *text;
            return step;
        }
        if (*op_name == "choice") {
            step.op = StepOp::Choice;
            step.text =
                string_field(value, "prompt", path, false).value_or("");
            const json::Value* options = value.find("options");
            if (!options || !options->is_array() || options->size() == 0) {
                error(path + ".options",
                      "choice needs a non-empty options array");
                return std::nullopt;
            }
            for (std::size_t i = 0; i < options->size(); ++i) {
                const json::Value& option_value = (*options)[i];
                const std::string option_path =
                    path + ".options[" + std::to_string(i) + "]";
                if (!option_value.is_object()) {
                    error(option_path, "expected an object");
                    continue;
                }
                ChoiceOption option;
                auto label =
                    string_field(option_value, "label", option_path, true);
                if (!label || label->empty()) {
                    error(option_path + ".label", "label must not be empty");
                    continue;
                }
                option.label = *label;
                if (const json::Value* steps = option_value.find("steps")) {
                    load_script(*steps, option_path + ".steps", option.steps,
                                depth + 1);
                }
                step.options.push_back(std::move(option));
            }
            if (step.options.empty()) {
                return std::nullopt;
            }
            return step;
        }
        if (*op_name == "if") {
            step.op = StepOp::If;
            const json::Value* condition = value.find("condition");
            if (!condition) {
                error(path, "missing required field 'condition'");
                return std::nullopt;
            }
            auto parsed =
                load_condition(*condition, path + ".condition", 0);
            if (!parsed) {
                return std::nullopt;
            }
            step.condition = std::move(*parsed);
            load_sub_script(value, "then", path, step.then_steps, depth);
            load_sub_script(value, "else", path, step.else_steps, depth);
            return step;
        }
        if (*op_name == "set") {
            step.op = StepOp::Set;
            auto key = string_field(value, "flag", path, true);
            if (!key) {
                return std::nullopt;
            }
            step.key = *key;
            step.boolean = bool_field(value, "value", path).value_or(true);
            return step;
        }
        if (*op_name == "set_var" || *op_name == "add_var") {
            step.op = *op_name == "set_var" ? StepOp::SetVar : StepOp::AddVar;
            auto key = string_field(value, "var", path, true);
            if (!key) {
                return std::nullopt;
            }
            step.key = *key;
            if (step.op == StepOp::SetVar) {
                auto number = int_field(value, "value", path, true);
                if (!number) {
                    return std::nullopt;
                }
                step.amount = *number;
            } else {
                step.amount =
                    int_field(value, "amount", path, false).value_or(1);
            }
            return step;
        }
        if (*op_name == "give" || *op_name == "take") {
            step.op = *op_name == "give" ? StepOp::Give : StepOp::Take;
            auto item = string_field(value, "item", path, true);
            if (!item) {
                return std::nullopt;
            }
            step.item = *item;
            step.count = int_field(value, "count", path, false).value_or(1);
            if (step.count < 1) {
                error(path + ".count", "must be at least 1");
                step.count = 1;
            }
            return step;
        }
        if (*op_name == "heal" || *op_name == "damage" ||
            *op_name == "gold") {
            step.op = *op_name == "heal"
                          ? StepOp::Heal
                          : (*op_name == "damage" ? StepOp::Damage
                                                  : StepOp::Gold);
            auto amount = int_field(value, "amount", path, true);
            if (!amount) {
                return std::nullopt;
            }
            if (*amount < 1) {
                error(path + ".amount", "must be at least 1");
                return std::nullopt;
            }
            step.amount = *amount;
            return step;
        }
        if (*op_name == "teleport") {
            step.op = StepOp::Teleport;
            auto map = string_field(value, "map", path, true);
            if (!map) {
                return std::nullopt;
            }
            step.map = *map;
            const auto x = int_field(value, "x", path, true);
            const auto y = int_field(value, "y", path, true);
            if (!x || !y) {
                return std::nullopt;
            }
            step.x = *x;
            step.y = *y;
            return step;
        }
        if (*op_name == "battle") {
            step.op = StepOp::Battle;
            auto enemy = string_field(value, "enemy", path, true);
            if (!enemy) {
                return std::nullopt;
            }
            step.enemy = *enemy;
            load_sub_script(value, "on_win", path, step.on_win, depth);
            load_sub_script(value, "on_lose", path, step.on_lose, depth);
            load_sub_script(value, "on_flee", path, step.on_flee, depth);
            return step;
        }
        if (*op_name == "ending") {
            step.op = StepOp::Ending;
            step.title =
                string_field(value, "title", path, false).value_or("旅程结束");
            auto text = string_field(value, "text", path, true);
            if (!text) {
                return std::nullopt;
            }
            step.text = *text;
            return step;
        }
        error(path + ".op",
              "unknown step op '" + *op_name +
                  "' (expected say, log, choice, if, set, set_var, add_var, "
                  "give, take, heal, damage, gold, teleport, battle, ending)");
        return std::nullopt;
    }

    void validate_cross_references() {
        if (data_->start_map.empty()) {
            return;
        }
        const MapData* start = data_->map(data_->start_map);
        if (!start) {
            error("game.json.start_map",
                  "unknown map '" + data_->start_map + "'");
        } else if (start->width > 0) {
            if (data_->start_pos.x < 0 || data_->start_pos.y < 0 ||
                data_->start_pos.x >= start->width ||
                data_->start_pos.y >= start->height) {
                error("game.json.start_pos", "start position is outside map '" +
                                                 start->id + "'");
            } else {
                const TileDef* tile =
                    data_->tile_at(*start, data_->start_pos.x, data_->start_pos.y);
                if (tile && !tile->walkable) {
                    error("game.json.start_pos",
                          "start position is on non-walkable tile '" +
                              tile->key + "'");
                }
            }
        }

        for (const auto& [id, count] : data_->player.inventory) {
            (void)count;
            if (!data_->items.count(id)) {
                error("game.json.player.inventory",
                      "unknown item '" + id + "'");
            }
        }

        for (const auto& [map_id, map] : data_->maps) {
            (void)map_id;
            validate_map_references(map);
        }
        for (const auto& [id, enemy] : data_->enemies) {
            (void)id;
            if (!enemy.drop_item.empty() && !data_->items.count(enemy.drop_item)) {
                error("game.json.enemies[" + enemy.id + "].drop.item",
                      "unknown item '" + enemy.drop_item + "'");
            }
        }
    }

    void validate_map_references(const MapData& map) {
        const std::string prefix = "map '" + map.id + "'";
        for (const auto& entity : map.entities) {
            validate_condition(entity.show_if, prefix + " entity '" + entity.id +
                                                     "' show_if");
            validate_condition(entity.hide_if, prefix + " entity '" + entity.id +
                                                     "' hide_if");
            validate_script(entity.script,
                            prefix + " entity '" + entity.id + "' script");
        }
        for (const auto& trigger : map.triggers) {
            validate_condition(trigger.require,
                               prefix + " trigger '" + trigger.id + "' require");
            validate_script(trigger.script,
                            prefix + " trigger '" + trigger.id + "' script");
        }
        for (const auto& exit : map.exits) {
            validate_condition(exit.require,
                               prefix + " exit (" + std::to_string(exit.x) +
                                   "," + std::to_string(exit.y) + ") require");
            const MapData* target = data_->map(exit.to_map);
            if (!target) {
                error(prefix, "exit targets unknown map '" + exit.to_map + "'");
                continue;
            }
            if (exit.to_x < 0 || exit.to_y < 0 || exit.to_x >= target->width ||
                exit.to_y >= target->height) {
                error(prefix,
                      "exit destination (" + std::to_string(exit.to_x) + "," +
                          std::to_string(exit.to_y) + ") is outside map '" +
                          target->id + "'");
                continue;
            }
            const TileDef* tile =
                data_->tile_at(*target, exit.to_x, exit.to_y);
            if (tile && !tile->walkable) {
                error(prefix,
                      "exit destination (" + std::to_string(exit.to_x) + "," +
                          std::to_string(exit.to_y) +
                          ") is not walkable in map '" + target->id + "'");
            }
        }
        validate_script(map.on_enter, prefix + " on_enter");
    }

    void validate_condition(const std::optional<Condition>& condition,
                            const std::string& path) {
        if (!condition) {
            return;
        }
        validate_condition(*condition, path);
    }

    void validate_condition(const Condition& condition,
                            const std::string& path) {
        if (condition.kind == ConditionKind::HasItem &&
            !data_->items.count(condition.key)) {
            error(path, "condition references unknown item '" + condition.key +
                            "'");
        }
        for (const auto& child : condition.children) {
            validate_condition(child, path);
        }
    }

    void validate_script(const std::vector<Step>& steps,
                         const std::string& path) {
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const Step& step = steps[i];
            const std::string step_path = path + " step " + std::to_string(i);
            switch (step.op) {
            case StepOp::Give:
            case StepOp::Take:
                if (!data_->items.count(step.item)) {
                    error(step_path,
                          "unknown item '" + step.item + "'");
                }
                break;
            case StepOp::Battle:
                if (!data_->enemies.count(step.enemy)) {
                    error(step_path,
                          "unknown enemy '" + step.enemy + "'");
                }
                validate_script(step.on_win, step_path + " on_win");
                validate_script(step.on_lose, step_path + " on_lose");
                validate_script(step.on_flee, step_path + " on_flee");
                break;
            case StepOp::Teleport: {
                const MapData* target = data_->map(step.map);
                if (!target) {
                    error(step_path, "teleport targets unknown map '" +
                                         step.map + "'");
                } else if (step.x < 0 || step.y < 0 || step.x >= target->width ||
                           step.y >= target->height) {
                    error(step_path, "teleport destination is outside map '" +
                                         target->id + "'");
                } else {
                    const TileDef* tile = data_->tile_at(*target, step.x, step.y);
                    if (tile && !tile->walkable) {
                        error(step_path,
                              "teleport destination is not walkable in map '" +
                                  target->id + "'");
                    }
                }
                break;
            }
            case StepOp::If:
                validate_condition(step.condition, step_path + " condition");
                validate_script(step.then_steps, step_path + " then");
                validate_script(step.else_steps, step_path + " else");
                break;
            case StepOp::Choice:
                for (std::size_t j = 0; j < step.options.size(); ++j) {
                    validate_script(step.options[j].steps,
                                    step_path + " option " + std::to_string(j));
                }
                break;
            default:
                break;
            }
        }
    }

    std::filesystem::path root_;
    GameData* data_ = nullptr;
    LoadResult result_;
    int error_count_ = 0;
};

} // namespace

std::string make_diagnostic(const std::string& path, const std::string& message) {
    if (path.empty()) {
        return sanitize_for_diagnostic(message);
    }
    return sanitize_for_diagnostic(path) + ": " + sanitize_for_diagnostic(message);
}

LoadResult load_game(const std::filesystem::path& directory) {
    Loader loader;
    return loader.run(directory);
}

} // namespace gf
