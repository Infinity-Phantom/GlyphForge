// GlyphForge - scenario package model and loader/validator.
#pragma once

#include "core/json.hpp"
#include "core/zip.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gf::game {

enum class Facing { Down, Up, Left, Right };

std::optional<Facing> parse_facing(std::string_view text);
std::string_view facing_name(Facing facing);
int facing_dx(Facing facing);
int facing_dy(Facing facing);

// ---------------------------------------------------------------------------
// Items and equipment
// ---------------------------------------------------------------------------

enum class ItemKind { Heal, Mana, Key, Weapon, Armor, Accessory };
enum class EquipSlot { Weapon, Armor, Accessory };

std::optional<ItemKind> parse_item_kind(std::string_view text);
std::string_view item_kind_name(ItemKind kind);
std::optional<EquipSlot> parse_equip_slot(std::string_view text);
std::string_view equip_slot_name(EquipSlot slot);

struct ItemDef {
    std::string id;
    std::string name;
    std::string glyph = "!";
    std::string color; // "#rrggbb", optional
    std::string description;
    int price = 0;
    ItemKind kind = ItemKind::Key;
    int amount = 0; // heal/mana amount
    // Equipment stat bonuses (weapon/armor/accessory).
    int bonus_hp = 0;
    int bonus_mp = 0;
    int bonus_atk = 0;
    int bonus_def = 0;
    int bonus_speed = 0;
    std::vector<std::string> skills; // skills granted while equipped

    bool is_equipment() const;
    std::optional<EquipSlot> slot() const;
    bool consumable() const;
};

// ---------------------------------------------------------------------------
// Skills, classes, achievements, actors
// ---------------------------------------------------------------------------

struct SkillDef {
    enum class Kind { Active, Passive };
    enum class Target { Enemy, Ally, Self, Tile };
    enum class Shape { Single, Radius, Line, Cross };

    std::string id;
    std::string name;
    std::string glyph = "*";
    std::string color;
    std::string description;
    Kind kind = Kind::Active;
    Target target = Target::Enemy;
    Shape shape = Shape::Single;
    int range = 1;
    int area = 0;     // radius/line/cross size
    int power = 0;    // added to attack when resolving damage
    int mp = 0;       // MP cost in battle
    int cooldown = 0; // rounds between uses
    int level = 1;    // required player level to learn
    int cost = 1;     // skill points
    std::vector<std::string> prerequisites;
    // Passive bonuses applied while learned.
    int bonus_hp = 0;
    int bonus_mp = 0;
    int bonus_atk = 0;
    int bonus_def = 0;
    int bonus_speed = 0;
};

struct ClassDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    std::string color;
    std::string description;
    // Bonuses added over the player's base stats.
    int bonus_hp = 0;
    int bonus_mp = 0;
    int bonus_atk = 0;
    int bonus_def = 0;
    int bonus_speed = 0;
    // Per-level growth.
    int growth_hp = 8;
    int growth_mp = 4;
    int growth_atk = 2;
    int growth_def = 1;
    int growth_speed = 0;
    int move = 3;  // battle movement budget
    int range = 1; // basic attack range
    std::vector<std::string> skills; // starting skills
};

struct AchievementDef {
    std::string id;
    std::string name;
    std::string glyph = "*";
    std::string color;
    std::string description;
    std::string parent; // empty = root
    bool hidden = false;
};

struct ActorDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    std::string color;
    std::string class_id;
    std::string description;
    int level = 1;
    int hp = 30;
    int mp = 0;
    int atk = 4;
    int def = 2;
    int speed = 5;
    std::vector<std::string> skills;
};

// ---------------------------------------------------------------------------
// Enemies and encounters
// ---------------------------------------------------------------------------

struct AiRule {
    std::string when;   // optional expression, empty = always
    std::string action; // attack|skill|move|flee|wait
    std::string target; // nearest|weakest|random|self
    std::string skill;
    int priority = 0;
};

struct EnemyDef {
    struct Drop {
        std::string item;
        double chance = 0.0;
    };

    std::string id;
    std::string name;
    std::string glyph = "?";
    std::string color;
    int hp = 0;
    int atk = 0;
    int def = 0;
    int mp = 0;
    int speed = 4;
    int move = 3;
    int range = 1;
    int xp = 0;
    int gold = 0;
    std::vector<std::string> skills;
    std::vector<AiRule> ai;
    std::vector<Drop> drops;
};

struct EncounterDef {
    std::string id;
    std::string name;
    std::string music;
    std::vector<std::string> enemies;
    std::vector<std::string> allies; // additional actor ids (beyond party)
    bool can_flee = true;
    int escape_distance = 7;
    std::vector<std::string> terrain; // optional rows, '#' solid, '.' floor
};

// ---------------------------------------------------------------------------
// Player, maps, UI
// ---------------------------------------------------------------------------

struct PlayerDef {
    std::string name = "Wanderer";
    std::string glyph = "@";
    int level = 1;
    int hp = 60;
    int mp = 20;
    int atk = 8;
    int def = 4;
    int gold = 0;
    int xp = 0;
    int speed = 5;
    std::string class_id;
    int skill_points = 0;
    std::vector<std::string> skills;
    std::map<std::string, std::string, std::less<>> starting_equipment;
    std::vector<std::pair<std::string, int>> items;
};

struct MusicDef {
    std::string name;
    std::string path;
};

struct ExitDef {
    int x = 0;
    int y = 0;
    std::string to;
    int tx = 0;
    int ty = 0;
    Facing facing = Facing::Down;
};

struct NpcDef {
    std::string id;
    std::string name;
    std::string glyph = "?";
    std::string color;
    int x = 0;
    int y = 0;
    Facing facing = Facing::Down;
    bool solid = true;
    std::string script;
};

struct TriggerDef {
    enum class Mode { Enter, Interact };

    std::string id;
    int x = 0;
    int y = 0;
    Mode mode = Mode::Enter;
    bool once = false;
    std::string script;
};

struct TileDef {
    std::string glyph = " ";
    bool solid = false;
    std::string name;
    std::string fg; // optional "#rrggbb"
    std::string bg;
};

struct MapDef {
    std::string id;
    std::string name;
    std::string music;
    std::string on_enter;
    int width = 0;
    int height = 0;
    std::vector<TileDef> tiles;
    std::vector<ExitDef> exits;
    std::vector<NpcDef> npcs;
    std::vector<TriggerDef> triggers;

    bool in_bounds(int x, int y) const {
        return x >= 0 && y >= 0 && x < width && y < height;
    }
    const TileDef& tile(int x, int y) const;
    bool walkable(int x, int y) const { return in_bounds(x, y) && !tile(x, y).solid; }
    const NpcDef* npc_at(int x, int y) const;
    const TriggerDef* trigger_at(int x, int y) const;
    const ExitDef* exit_at(int x, int y) const;
};

// Scenario-defined UI customization. All fields optional; defaults reproduce
// the monochrome 1.0 look.
struct UiConfig {
    std::string borders = "single";          // single|double|none
    std::string map_frame = "none";          // none|single|double
    std::string dialogue_position = "bottom"; // bottom|top
    bool show_hud = true;
    bool show_hints = true;
    bool show_playtime = true;
    std::string cursor_glyph = "+";
    std::vector<std::string> title_art; // replaces the default title logo
    std::map<std::string, std::string, std::less<>> palette; // role -> #rrggbb
};

struct Permissions {
    enum class Files { None, Read, Write };

    bool exec = false;
    Files files = Files::None;

    bool dangerous() const { return exec || files != Files::None; }
    std::vector<std::string> describe() const;
};

struct Manifest {
    int format = 1;
    std::string id;
    std::string title;
    std::string subtitle;
    std::string author;
    std::string version;
    std::string description;
    std::string language; // content language metadata (en/zh/ja/...)
    std::string theme;    // "dark" or "light"
    std::string credits;
    std::string start_map;
    int start_x = 0;
    int start_y = 0;
    Facing start_facing = Facing::Down;
    PlayerDef player;
    std::vector<ItemDef> items;
    std::vector<EnemyDef> enemies;
    std::vector<SkillDef> skills;
    std::vector<ClassDef> classes;
    std::vector<AchievementDef> achievements;
    std::vector<ActorDef> actors;
    std::vector<std::string> party;
    std::vector<EncounterDef> encounters;
    std::vector<MusicDef> music;
    UiConfig ui;
    Permissions permissions;
};

// A fully validated scenario package. Construction either succeeds with all
// content parsed and cross-referenced, or fails with a multi-line error report.
class Package {
public:
    static std::expected<Package, std::string> load(
        const std::filesystem::path& zip_path);
    static std::expected<Package, std::string> load_bytes(
        std::vector<std::byte> zip_bytes, std::string source_name);

    const Manifest& manifest() const { return manifest_; }
    const std::string& source_name() const { return source_name_; }
    const std::string& game_id() const { return manifest_.id; }

    const MapDef* find_map(std::string_view id) const;
    const MapDef& start_map() const;
    const ItemDef* find_item(std::string_view id) const;
    const EnemyDef* find_enemy(std::string_view id) const;
    const SkillDef* find_skill(std::string_view id) const;
    const ClassDef* find_class(std::string_view id) const;
    const AchievementDef* find_achievement(std::string_view id) const;
    const ActorDef* find_actor(std::string_view id) const;
    const EncounterDef* find_encounter(std::string_view id) const;
    const MusicDef* find_music(std::string_view name) const;

    // Script sources, keyed by package path (e.g. "scripts/elder.gfs").
    const std::string* script_source(std::string_view path) const;
    const std::vector<std::string>& script_paths() const { return script_paths_; }

    // Music bytes for a named track (validated at load time).
    const std::vector<std::byte>* music_data(std::string_view name) const;

    const std::map<std::string, MapDef, std::less<>>& maps() const {
        return maps_;
    }

private:
    Package() = default;

    Manifest manifest_;
    std::map<std::string, MapDef, std::less<>> maps_;
    std::map<std::string, std::string, std::less<>> scripts_;
    std::map<std::string, std::vector<std::byte>, std::less<>> music_data_;
    std::vector<std::string> script_paths_;
    std::string source_name_;
    std::string start_map_id_;
};

// Case/format helpers shared with the script compiler and save system.
bool is_slug(std::string_view text);
bool is_hex_color(std::string_view text);
bool validate_wav(std::span<const std::byte> bytes, std::string* error);

} // namespace gf::game
