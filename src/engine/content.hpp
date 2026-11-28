#pragma once

#include "canvas.hpp"
#include "json.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gf {

struct Position {
    int x = 0;
    int y = 0;
};

struct Rect {
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;

    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

enum class ConditionKind {
    Always,
    All,
    Any,
    Not,
    Flag,
    NotFlag,
    HasItem,
    Var,
    Gold,
    HpBelow,
};

struct Condition {
    ConditionKind kind = ConditionKind::Always;
    std::string key;
    std::string compare = ">=";
    int value = 0;
    std::vector<Condition> children;
};

enum class StepOp {
    Say,
    Choice,
    If,
    Set,
    SetVar,
    AddVar,
    Give,
    Take,
    Heal,
    Damage,
    Gold,
    Teleport,
    Battle,
    Ending,
    Log,
};

struct Step;

struct ChoiceOption {
    std::string label;
    std::vector<Step> steps;
};

struct Step {
    StepOp op = StepOp::Log;
    std::string text;
    std::string speaker;
    std::string key;
    std::string item;
    std::string map;
    std::string enemy;
    std::string title;
    int count = 1;
    int amount = 0;
    int value = 1;
    bool boolean = true;
    int x = 0;
    int y = 0;
    Condition condition;
    std::vector<ChoiceOption> options;
    std::vector<Step> then_steps;
    std::vector<Step> else_steps;
    std::vector<Step> on_win;
    std::vector<Step> on_lose;
    std::vector<Step> on_flee;
};

struct TileDef {
    std::string key;
    std::string glyph = "?";
    std::string name;
    Style style;
    bool walkable = false;
};

struct ItemDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    std::string description;
    Style style;
    int heal = 0;
    bool key_item = false;
};

struct EnemyDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    Style style;
    int hp = 10;
    int atk = 3;
    int defense = 0;
    int xp = 5;
    int gold = 3;
    std::string intro;
    std::string defeat_text;
    std::string drop_item;
    int drop_count = 1;
    int drop_chance = 100;
};

struct EntityDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    Style style;
    int x = 0;
    int y = 0;
    bool solid = true;
    std::optional<Condition> show_if;
    std::optional<Condition> hide_if;
    std::vector<Step> script;
};

struct TriggerDef {
    std::string id;
    Rect area;
    bool once = true;
    std::optional<Condition> require;
    std::vector<Step> script;
    std::string glyph;
    Style style;
};

struct ExitDef {
    int x = 0;
    int y = 0;
    std::string to_map;
    int to_x = 0;
    int to_y = 0;
    std::optional<Condition> require;
    std::string locked_message;
    std::string glyph;
    Style style;
};

struct MapData {
    std::string id;
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<std::vector<std::string>> cells;
    std::vector<EntityDef> entities;
    std::vector<TriggerDef> triggers;
    std::vector<ExitDef> exits;
    std::vector<Step> on_enter;
};

struct Theme {
    Color bg;
    Color panel;
    Color panel_alt;
    Color border;
    Color text;
    Color dim;
    Color accent;
    Color danger;
    Color success;
    Color hp;
    Color gold;
    Color title;
};

struct PlayerTemplate {
    std::string name = "Wanderer";
    std::string glyph = "@";
    Style style;
    int max_hp = 20;
    int attack = 4;
    int defense = 1;
    int gold = 0;
    std::map<std::string, int> inventory;
};

struct GameData {
    int format = 1;
    std::string id;
    std::string title = "GlyphForge";
    std::string subtitle;
    std::string author;
    std::string version;
    std::string root;
    std::string start_map;
    Position start_pos;
    std::string save_key;
    Theme theme;
    PlayerTemplate player;
    std::map<std::string, TileDef> tiles;
    std::map<std::string, ItemDef> items;
    std::map<std::string, EnemyDef> enemies;
    std::map<std::string, MapData> maps;
    std::vector<std::string> map_order;

    const TileDef* tile(const std::string& key) const {
        const auto it = tiles.find(key);
        return it == tiles.end() ? nullptr : &it->second;
    }
    const ItemDef* item(const std::string& key) const {
        const auto it = items.find(key);
        return it == items.end() ? nullptr : &it->second;
    }
    const EnemyDef* enemy(const std::string& key) const {
        const auto it = enemies.find(key);
        return it == enemies.end() ? nullptr : &it->second;
    }
    const MapData* map(const std::string& key) const {
        const auto it = maps.find(key);
        return it == maps.end() ? nullptr : &it->second;
    }
    const TileDef* tile_at(const MapData& map, int x, int y) const {
        if (x < 0 || y < 0 || x >= map.width || y >= map.height) {
            return nullptr;
        }
        return tile(map.cells[static_cast<std::size_t>(y)]
                         [static_cast<std::size_t>(x)]);
    }
};

struct LoadResult {
    std::shared_ptr<GameData> data;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    bool ok() const { return data != nullptr && errors.empty(); }
};

LoadResult load_game(const std::filesystem::path& directory);

// Shared formatting helper for loader diagnostics: "path: message".
std::string make_diagnostic(const std::string& path, const std::string& message);

} // namespace gf
