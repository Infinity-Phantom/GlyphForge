// GlyphForge - tactical grid battle (many-vs-many, movement, AoE, AI).
#pragma once

#include "action.hpp"
#include "content.hpp"
#include "ui/canvas.hpp"

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game {

struct BattleTheme {
    std::optional<Rgb> text;
    std::optional<Rgb> panel;
    std::optional<Rgb> border;
    std::optional<Rgb> grid;
    std::optional<Rgb> cursor;
    std::optional<Rgb> range;
    std::optional<Rgb> area;
    std::optional<Rgb> party;
    std::optional<Rgb> enemy;
    std::optional<Rgb> hp;
    std::optional<Rgb> mp;
    std::optional<Rgb> damage;
    std::optional<Rgb> heal;
    std::optional<Rgb> accent;
};

// A party member or enemy slot for the battle. Built by Session from the
// package (player + actors + encounter enemies).
struct BattleUnitSpec {
    std::string name;
    std::string glyph;
    std::string color; // hex, optional
    bool party = false;
    bool player_controlled = false;
    int level = 1;
    int max_hp = 1;
    int max_mp = 0;
    int atk = 0;
    int def = 0;
    int speed = 5;
    int move = 3;
    int range = 1;
    std::vector<const SkillDef*> skills;
    const EnemyDef* enemy = nullptr;
    const ActorDef* actor = nullptr;
};

struct BattleSetup {
    std::vector<BattleUnitSpec> units; // party then enemies (order irrelevant)
    int width = 14;
    int height = 8;
    std::vector<std::string> terrain; // optional rows of '#'/'.'
    bool can_flee = true;
    int escape_distance = 7;
    std::uint32_t seed = 0;
    std::string title; // encounter name, optional
    std::function<std::vector<std::pair<const ItemDef*, int>>()> list_items;
    std::function<bool(const ItemDef&)> use_item;
};

struct BattleUnitView {
    std::string name;
    std::string glyph;
    std::string color;
    bool party = false;
    bool alive = true;
    int hp = 0;
    int max_hp = 1;
    int mp = 0;
    int max_mp = 0;
    int x = 0;
    int y = 0;
    bool active = false;
    bool defending = false;
};

struct BattleView {
    int width = 0;
    int height = 0;
    int round = 1;
    int cursor_x = 0;
    int cursor_y = 0;
    int active_unit = -1;
    bool awaiting_player = false;
    std::vector<BattleUnitView> units;
    std::vector<std::string> log;
    // Preview cells for movement range, attack range and area of effect.
    std::vector<std::pair<int, int>> move_cells;
    std::vector<std::pair<int, int>> target_cells;
    std::vector<std::pair<int, int>> area_cells;
    std::string phase_label; // optional, already localized by the battle
};

class TacticalBattle {
public:
    static std::expected<TacticalBattle, std::string> create(BattleSetup setup);

    TacticalBattle(const TacticalBattle&) = delete;
    TacticalBattle& operator=(const TacticalBattle&) = delete;
    TacticalBattle(TacticalBattle&&) noexcept;
    TacticalBattle& operator=(TacticalBattle&&) noexcept;
    ~TacticalBattle();

    void handle(Action action);
    void handle_mouse(int x, int y, bool click);
    void tick(int elapsed_ms);

    bool finished() const;
    std::string result() const; // "win", "defeat", "flee"
    int rounds() const;
    int damage_dealt() const;
    int damage_taken() const;
    std::vector<const EnemyDef*> defeated_enemies() const;

    BattleView view() const;

    // Full-screen battle UI (session calls this from its draw dispatch).
    void draw(Canvas& canvas, const BattleTheme& theme) const;

private:
    struct Impl;
    explicit TacticalBattle(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace gf::game
