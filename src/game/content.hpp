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

struct ItemDef {
    enum class Kind { Heal, Mana, Key };

    std::string id;
    std::string name;
    std::string glyph = "!";
    std::string description;
    int price = 0;
    Kind kind = Kind::Key;
    int amount = 0;
};

struct EnemyDef {
    struct Drop {
        std::string item;
        double chance = 0.0;
    };

    std::string id;
    std::string name;
    std::string glyph = "?";
    int hp = 0;
    int atk = 0;
    int def = 0;
    int xp = 0;
    int gold = 0;
    std::vector<Drop> drops;
};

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
    std::string theme; // "dark" or "light"
    std::string credits;
    std::string start_map;
    int start_x = 0;
    int start_y = 0;
    Facing start_facing = Facing::Down;
    PlayerDef player;
    std::vector<ItemDef> items;
    std::vector<EnemyDef> enemies;
    std::vector<MusicDef> music;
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
bool validate_wav(std::span<const std::byte> bytes, std::string* error);

} // namespace gf::game
