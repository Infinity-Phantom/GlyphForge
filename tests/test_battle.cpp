// Tests for the tactical grid battle module.
#include "game/battle.hpp"

#include "framework.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using gf::game::Action;
using gf::game::AiRule;
using gf::game::BattleSetup;
using gf::game::BattleTheme;
using gf::game::BattleUnitSpec;
using gf::game::BattleUnitView;
using gf::game::BattleView;
using gf::game::EnemyDef;
using gf::game::ItemDef;
using gf::game::ItemKind;
using gf::game::SkillDef;
using gf::game::TacticalBattle;

// --- builders --------------------------------------------------------------

BattleSetup base_setup() {
    BattleSetup setup;
    setup.width = 14;
    setup.height = 8;
    setup.seed = 20260101;
    return setup;
}

BattleUnitSpec party_unit(std::string name, int hp, int atk, int defence,
                          int speed, int move, int range = 1,
                          std::vector<const SkillDef*> skills = {}) {
    BattleUnitSpec spec;
    spec.name = std::move(name);
    spec.glyph = "@";
    spec.party = true;
    spec.player_controlled = true;
    spec.max_hp = hp;
    spec.max_mp = 5;
    spec.atk = atk;
    spec.def = defence;
    spec.speed = speed;
    spec.move = move;
    spec.range = range;
    spec.skills = std::move(skills);
    return spec;
}

BattleUnitSpec enemy_unit(std::string name, int hp, int atk, int defence,
                          int speed, int move, int range = 1,
                          const EnemyDef* def_ptr = nullptr,
                          std::vector<const SkillDef*> skills = {}) {
    BattleUnitSpec spec;
    spec.name = std::move(name);
    spec.glyph = "w";
    spec.party = false;
    spec.player_controlled = false;
    spec.max_hp = hp;
    spec.max_mp = 5;
    spec.atk = atk;
    spec.def = defence;
    spec.speed = speed;
    spec.move = move;
    spec.range = range;
    spec.enemy = def_ptr;
    spec.skills = std::move(skills);
    return spec;
}

SkillDef skill_def(std::string id, std::string name, SkillDef::Target target,
                   SkillDef::Shape shape, int range, int area, int power,
                   int mp, int cooldown = 0) {
    SkillDef skill;
    skill.id = std::move(id);
    skill.name = std::move(name);
    skill.glyph = "*";
    skill.kind = SkillDef::Kind::Active;
    skill.target = target;
    skill.shape = shape;
    skill.range = range;
    skill.area = area;
    skill.power = power;
    skill.mp = mp;
    skill.cooldown = cooldown;
    return skill;
}

TacticalBattle create_battle(BattleSetup setup) {
    auto result = TacticalBattle::create(std::move(setup));
    if (!result) {
        gftest::fail(__FILE__, __LINE__,
                     "battle creation failed: " + result.error());
    }
    return std::move(*result);
}

// --- view helpers ----------------------------------------------------------

int nth_index(const BattleView& view, bool party, int nth) {
    int found = 0;
    for (int i = 0; i < static_cast<int>(view.units.size()); ++i) {
        if (view.units[static_cast<std::size_t>(i)].party == party) {
            if (found == nth) {
                return i;
            }
            ++found;
        }
    }
    return -1;
}

const BattleUnitView& unit(const BattleView& view, int index) {
    return view.units[static_cast<std::size_t>(index)];
}

int grid_distance(const BattleUnitView& left, const BattleUnitView& right) {
    const int dx = left.x > right.x ? left.x - right.x : right.x - left.x;
    const int dy = left.y > right.y ? left.y - right.y : right.y - left.y;
    return dx > dy ? dx : dy;
}

// --- action helpers --------------------------------------------------------

void skip_move(TacticalBattle& battle) {
    battle.handle(Action::Confirm); // cursor starts on the active unit
}

void select_menu(TacticalBattle& battle, int index) {
    for (int i = 0; i < index; ++i) {
        battle.handle(Action::Down);
    }
    battle.handle(Action::Confirm);
}

void move_cursor_to(TacticalBattle& battle, int x, int y) {
    for (int guard = 0; guard < 512; ++guard) {
        const BattleView view = battle.view();
        if (view.cursor_x == x && view.cursor_y == y) {
            return;
        }
        if (view.cursor_x < x) {
            battle.handle(Action::Right);
        } else if (view.cursor_x > x) {
            battle.handle(Action::Left);
        } else if (view.cursor_y < y) {
            battle.handle(Action::Down);
        } else {
            battle.handle(Action::Up);
        }
    }
    gftest::fail(__FILE__, __LINE__, "cursor did not reach the target cell");
}

void walk_to(TacticalBattle& battle, int x, int y) {
    move_cursor_to(battle, x, y);
    battle.handle(Action::Confirm);
}

void end_turn_with_defend(TacticalBattle& battle) {
    skip_move(battle);
    select_menu(battle, 3);
}

bool cells_contain(const std::vector<std::pair<int, int>>& cells, int x, int y) {
    for (const auto& cell : cells) {
        if (cell.first == x && cell.second == y) {
            return true;
        }
    }
    return false;
}

} // namespace

// ===========================================================================
// Turn order, rounds and dead-unit skipping
// ===========================================================================

GF_TEST(battle_turn_order_and_rounds) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Slow", 30, 3, 1, 5, 3));  // index 0
    setup.units.push_back(party_unit("Fast", 30, 3, 1, 9, 3));  // index 1
    setup.units.push_back(enemy_unit("Foe", 30, 3, 1, 7, 3));   // index 2

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    GF_CHECK_EQ(view.active_unit, 1); // highest speed acts first
    GF_CHECK_EQ(view.round, 1);
    GF_CHECK(view.awaiting_player);

    // Fast defends and ends the turn.
    end_turn_with_defend(battle);
    view = battle.view();
    GF_CHECK_EQ(view.active_unit, 2); // enemy is next (speed 7)
    GF_CHECK(!view.awaiting_player);

    // The enemy acts only after the AI delay.
    battle.tick(100);
    view = battle.view();
    GF_CHECK_EQ(view.active_unit, 2);
    battle.tick(300);
    view = battle.view();
    GF_CHECK_EQ(view.active_unit, 0); // Slow (speed 5)
    GF_CHECK(view.awaiting_player);

    // Ending the last unit's turn advances the round.
    end_turn_with_defend(battle);
    view = battle.view();
    GF_CHECK_EQ(view.round, 2);
    GF_CHECK_EQ(view.active_unit, 1); // Fast again next round
}

GF_TEST(battle_dead_units_are_skipped) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 100, 0, 10, 0));
    setup.units.push_back(enemy_unit("FoeA", 5, 1, 0, 1, 0));
    setup.units.push_back(enemy_unit("FoeB", 5, 1, 0, 1, 0));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe_a = nth_index(view, false, 0);
    const int foe_b = nth_index(view, false, 1);
    GF_CHECK_EQ(view.active_unit, hero);

    skip_move(battle);
    select_menu(battle, 0); // attack (nearest = FoeA)
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK(!view.units[static_cast<std::size_t>(foe_a)].alive);
    GF_CHECK_EQ(view.active_unit, foe_b); // dead FoeA skipped in the turn order
}

// ===========================================================================
// Movement (BFS, diagonal steps, blocked cells)
// ===========================================================================

GF_TEST(battle_movement_bfs_and_path) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 1, 10, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    const int start_x = unit(view, hero).x;
    const int start_y = unit(view, hero).y;

    GF_CHECK(!view.move_cells.empty());
    for (const auto& cell : view.move_cells) {
        // Other living units block movement.
        GF_CHECK(!(cell.first == unit(view, foe).x &&
                   cell.second == unit(view, foe).y));
        // Range preview is limited to the `move` budget (Chebyshev steps).
        const int dx = cell.first > start_x ? cell.first - start_x
                                            : start_x - cell.first;
        const int dy = cell.second > start_y ? cell.second - start_y
                                             : start_y - cell.second;
        GF_CHECK((dx > dy ? dx : dy) <= 3);
    }

    // Diagonal walking uses BFS neighbour steps.
    walk_to(battle, start_x - 2, start_y - 2);
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, start_x - 2);
    GF_CHECK_EQ(unit(view, hero).y, start_y - 2);
    GF_CHECK(view.awaiting_player);
    GF_CHECK_EQ(view.phase_label, std::string("Action"));
}

GF_TEST(battle_movement_blocked_by_terrain) {
    BattleSetup setup = base_setup();
    setup.terrain.assign(8, std::string(14, '.'));
    for (int y = 0; y < 8; ++y) {
        setup.terrain[static_cast<std::size_t>(y)][5] = '#';
    }
    setup.units.push_back(party_unit("Hero", 30, 3, 1, 10, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int start_x = unit(view, hero).x;
    const int start_y = unit(view, hero).y;

    GF_CHECK(!view.move_cells.empty());
    for (const auto& cell : view.move_cells) {
        // The solid column at x=5 walls off everything to its left.
        GF_CHECK(cell.first >= 6);
    }

    const int log_size = static_cast<int>(view.log.size());
    walk_to(battle, 4, 3); // cursor can roam, movement itself is rejected
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, start_x);
    GF_CHECK_EQ(unit(view, hero).y, start_y);
    GF_CHECK_EQ(view.phase_label, std::string("Movement"));
    GF_CHECK(static_cast<int>(view.log.size()) > log_size);
}

// ===========================================================================
// Damage
// ===========================================================================

GF_TEST(battle_melee_damage) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 5, 1, 10, 3, 1));
    setup.units.push_back(enemy_unit("Foe", 40, 3, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    GF_CHECK_EQ(grid_distance(unit(view, hero), unit(view, foe)), 1);

    skip_move(battle);
    select_menu(battle, 0); // Attack
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Target"));
    GF_CHECK_EQ(view.cursor_x, unit(view, foe).x);
    GF_CHECK_EQ(view.cursor_y, unit(view, foe).y);

    battle.handle(Action::Confirm);
    view = battle.view();
    // damage = max(1, atk*2 - def + variance(-1..1)) = 8..10
    const int lost = unit(view, foe).max_hp - unit(view, foe).hp;
    GF_CHECK(lost >= 8 && lost <= 10);
    GF_CHECK_EQ(battle.damage_dealt(), lost);
    GF_CHECK_EQ(battle.damage_taken(), 0);
    GF_CHECK(!battle.finished());
}

GF_TEST(battle_out_of_range_attack_stays_in_menu) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Archer", 30, 4, 1, 10, 3, 1));
    setup.units.push_back(enemy_unit("Foe", 30, 2, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    const int hero_x = unit(view, hero).x;
    const int hero_y = unit(view, hero).y;

    // Move two cells away so the enemy is outside melee range.
    walk_to(battle, hero_x - 2, hero_y);
    select_menu(battle, 0); // Attack: no target in range
    view = battle.view();
    // No empty target phase: the action menu stays open so the player can
    // choose another action or cancel back to movement.
    GF_CHECK_EQ(view.phase_label, std::string("Action"));
    GF_CHECK(view.awaiting_player);
    GF_CHECK(std::find(view.log.begin(), view.log.end(),
                       "No target in range.") != view.log.end());
    GF_CHECK_EQ(unit(view, foe).hp, unit(view, foe).max_hp);
    GF_CHECK_EQ(battle.damage_dealt(), 0);
}

GF_TEST(battle_ranged_attack_in_range) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Archer", 30, 4, 1, 10, 3, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 2, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);

    walk_to(battle, unit(view, hero).x - 1, unit(view, hero).y);
    view = battle.view();
    GF_CHECK_EQ(grid_distance(unit(view, hero), unit(view, foe)), 2);

    select_menu(battle, 0); // Attack
    view = battle.view();
    GF_CHECK_EQ(view.cursor_x, unit(view, foe).x); // auto-target in range
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK(unit(view, foe).hp < unit(view, foe).max_hp);
    GF_CHECK(battle.damage_dealt() > 0);
}

// ===========================================================================
// AoE shapes
// ===========================================================================

GF_TEST(battle_aoe_radius_hits_multiple) {
    static const SkillDef fireball =
        skill_def("fireball", "Fireball", SkillDef::Target::Enemy,
                  SkillDef::Shape::Radius, 2, 1, 3, 2);
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Mage", 30, 5, 1, 10, 3, 1, {&fireball}));
    setup.units.push_back(enemy_unit("FoeA", 40, 1, 1, 1, 3));
    setup.units.push_back(enemy_unit("FoeB", 40, 1, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int mage = nth_index(view, true, 0);
    const int foe_a = nth_index(view, false, 0);
    const int foe_b = nth_index(view, false, 1);

    skip_move(battle);
    select_menu(battle, 1); // Skills
    battle.handle(Action::Confirm); // first (only) skill
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Target"));
    GF_CHECK(view.area_cells.size() > 1);
    battle.handle(Action::Confirm);

    view = battle.view();
    GF_CHECK(unit(view, foe_a).hp < unit(view, foe_a).max_hp);
    GF_CHECK(unit(view, foe_b).hp < unit(view, foe_b).max_hp);
    GF_CHECK_EQ(unit(view, mage).mp, 3); // 5 - 2
    GF_CHECK(battle.damage_dealt() >= 2);
}

GF_TEST(battle_aoe_cross_hits_multiple) {
    static const SkillDef cross_skill =
        skill_def("cross", "Cross Burst", SkillDef::Target::Enemy,
                  SkillDef::Shape::Cross, 2, 1, 3, 0);
    BattleSetup setup = base_setup();
    setup.units.push_back(
        party_unit("Mage", 30, 5, 1, 10, 3, 1, {&cross_skill}));
    setup.units.push_back(enemy_unit("FoeA", 40, 1, 1, 1, 3));
    setup.units.push_back(enemy_unit("FoeB", 40, 1, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int foe_a = nth_index(view, false, 0);
    const int foe_b = nth_index(view, false, 1);
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm);
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK(unit(view, foe_a).hp < unit(view, foe_a).max_hp);
    GF_CHECK(unit(view, foe_b).hp < unit(view, foe_b).max_hp);
}

GF_TEST(battle_aoe_line_hits_corridor) {
    static const SkillDef beam =
        skill_def("beam", "Beam", SkillDef::Target::Enemy,
                  SkillDef::Shape::Line, 3, 0, 4, 0);
    BattleSetup setup = base_setup();
    // Wall off columns 7 and 8 except row 3 so two enemies stand in a row.
    setup.terrain.assign(8, std::string(14, '.'));
    for (int y = 0; y < 8; ++y) {
        if (y == 3) {
            continue;
        }
        setup.terrain[static_cast<std::size_t>(y)][7] = '#';
        setup.terrain[static_cast<std::size_t>(y)][8] = '#';
    }
    setup.units.push_back(party_unit("Mage", 30, 5, 1, 10, 3, 1, {&beam}));
    setup.units.push_back(enemy_unit("FoeA", 40, 1, 1, 1, 3));
    setup.units.push_back(enemy_unit("FoeB", 40, 1, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int foe_a = nth_index(view, false, 0);
    const int foe_b = nth_index(view, false, 1);
    GF_CHECK_EQ(unit(view, foe_a).y, unit(view, foe_b).y);

    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm); // enter target phase (cursor on FoeA)
    move_cursor_to(battle, unit(view, foe_b).x, unit(view, foe_b).y);
    view = battle.view();
    GF_CHECK(cells_contain(view.area_cells, unit(view, foe_a).x,
                           unit(view, foe_a).y));
    GF_CHECK(cells_contain(view.area_cells, unit(view, foe_b).x,
                           unit(view, foe_b).y));
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK(unit(view, foe_a).hp < unit(view, foe_a).max_hp);
    GF_CHECK(unit(view, foe_b).hp < unit(view, foe_b).max_hp);
}

// ===========================================================================
// Defend
// ===========================================================================

GF_TEST(battle_defend_halves_damage) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 2, 10, 3, 1));
    setup.units.push_back(enemy_unit("Foe", 30, 5, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    end_turn_with_defend(battle);
    view = battle.view();
    GF_CHECK(view.units[static_cast<std::size_t>(hero)].defending);
    GF_CHECK(!view.awaiting_player);

    battle.tick(400);
    view = battle.view();
    const int lost = unit(view, hero).max_hp - unit(view, hero).hp;
    // Raw damage is atk*2 - def + (-1..1) = 7..9, halved -> 4..5.
    GF_CHECK(lost >= 4 && lost <= 5);
    GF_CHECK_EQ(battle.damage_taken(), lost);
    // The flag clears when the unit's next turn begins.
    GF_CHECK_EQ(view.active_unit, hero);
    GF_CHECK(!view.units[static_cast<std::size_t>(hero)].defending);
}

// ===========================================================================
// Items
// ===========================================================================

GF_TEST(battle_item_hook_consumption) {
    static const ItemDef potion = [] {
        ItemDef item;
        item.id = "potion";
        item.name = "Potion";
        item.kind = ItemKind::Heal;
        item.amount = 10;
        return item;
    }();
    static const ItemDef sword = [] {
        ItemDef item;
        item.id = "sword";
        item.name = "Sword";
        item.kind = ItemKind::Weapon;
        return item;
    }();

    std::vector<std::string> consumed;
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 2, 1, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 5, 1, 10, 3));
    setup.list_items = [] {
        return std::vector<std::pair<const ItemDef*, int>>{
            {&potion, 2}, {&sword, 1}};
    };
    setup.use_item = [&consumed](const ItemDef& item) {
        consumed.push_back(item.id);
        return true;
    };

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    GF_CHECK_EQ(view.active_unit, foe); // enemy is faster
    battle.tick(400);
    view = battle.view();
    const int wounded = unit(view, hero).hp;
    GF_CHECK(wounded < unit(view, hero).max_hp);

    skip_move(battle);
    select_menu(battle, 2); // Items
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Items"));
    battle.handle(Action::Confirm); // use the potion

    view = battle.view();
    GF_CHECK(unit(view, hero).hp > wounded);
    GF_CHECK_EQ(consumed.size(), 1U);
    GF_CHECK_EQ(consumed.front(), std::string("potion"));

    // Weapons are not usable in battle: the item menu does not open.
    BattleSetup weapon_setup = base_setup();
    weapon_setup.units.push_back(party_unit("Hero", 30, 3, 2, 10, 3));
    weapon_setup.units.push_back(enemy_unit("Foe", 30, 3, 1, 1, 3));
    weapon_setup.list_items = [] {
        return std::vector<std::pair<const ItemDef*, int>>{{&sword, 1}};
    };
    TacticalBattle weapon_battle = create_battle(std::move(weapon_setup));
    skip_move(weapon_battle);
    select_menu(weapon_battle, 2);
    GF_CHECK_EQ(weapon_battle.view().phase_label, std::string("Action"));
}

// ===========================================================================
// Skills: target types, MP and cooldown
// ===========================================================================

GF_TEST(battle_skill_self_and_ally_heal) {
    static const SkillDef self_mend =
        skill_def("self_mend", "Mend", SkillDef::Target::Self,
                  SkillDef::Shape::Single, 0, 0, 8, 2);
    static const SkillDef ally_heal =
        skill_def("ally_heal", "Heal", SkillDef::Target::Ally,
                  SkillDef::Shape::Single, 3, 0, 8, 2);

    // Self-target skills resolve immediately (no target phase).
    {
        BattleSetup setup = base_setup();
        setup.units.push_back(
            party_unit("Healer", 30, 3, 2, 1, 3, 1, {&self_mend}));
        setup.units.push_back(enemy_unit("Foe", 30, 5, 1, 10, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        BattleView view = battle.view();
        const int healer = nth_index(view, true, 0);
        battle.tick(400); // enemy attacks first
        view = battle.view();
        const int wounded = unit(view, healer).hp;
        GF_CHECK(wounded < unit(view, healer).max_hp);
        skip_move(battle);
        select_menu(battle, 1); // Skills
        battle.handle(Action::Confirm); // cast self heal immediately
        view = battle.view();
        GF_CHECK(unit(view, healer).hp > wounded);
        GF_CHECK_EQ(unit(view, healer).mp, 3); // 5 - 2
        GF_CHECK(!view.awaiting_player);
    }
    // Ally-target skills enter a target phase and heal the chosen ally.
    {
        BattleSetup setup = base_setup();
        setup.units.push_back(
            party_unit("Healer", 30, 3, 2, 1, 3, 1, {&ally_heal}));
        setup.units.push_back(enemy_unit("Foe", 30, 5, 1, 10, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        BattleView view = battle.view();
        const int healer = nth_index(view, true, 0);
        battle.tick(400);
        view = battle.view();
        const int wounded = unit(view, healer).hp;
        skip_move(battle);
        select_menu(battle, 1);
        battle.handle(Action::Confirm); // enter target phase
        view = battle.view();
        GF_CHECK_EQ(view.phase_label, std::string("Target"));
        GF_CHECK_EQ(view.cursor_x, unit(view, healer).x);
        battle.handle(Action::Confirm); // heal nearest ally (self)
        view = battle.view();
        GF_CHECK(unit(view, healer).hp > wounded);
        GF_CHECK_EQ(unit(view, healer).mp, 3);
    }
}

GF_TEST(battle_skill_tile_damage) {
    static const SkillDef quake =
        skill_def("quake", "Quake", SkillDef::Target::Tile,
                  SkillDef::Shape::Single, 2, 0, 5, 0);
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Mage", 30, 3, 1, 10, 3, 1, {&quake}));
    setup.units.push_back(enemy_unit("Foe", 30, 2, 1, 1, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int foe = nth_index(view, false, 0);
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm); // target phase, cursor on the enemy tile
    view = battle.view();
    GF_CHECK_EQ(view.cursor_x, unit(view, foe).x);
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK(unit(view, foe).hp < unit(view, foe).max_hp);
}

GF_TEST(battle_skill_mp_and_cooldown) {
    static const SkillDef bolt =
        skill_def("bolt", "Bolt", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 3, 0, 4, 2, 2);
    BattleSetup setup = base_setup();
    setup.units.push_back(
        party_unit("Mage", 30, 4, 0, 10, 3, 1, {&bolt}));
    setup.units.push_back(enemy_unit("Foe", 60, 1, 0, 1, 0));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int mage = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);

    // Round 1: cast.
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm); // target phase
    battle.handle(Action::Confirm); // cast
    view = battle.view();
    GF_CHECK_EQ(unit(view, mage).mp, 3);
    const int foe_hp_after_first = unit(view, foe).hp;
    GF_CHECK(foe_hp_after_first < unit(view, foe).max_hp);

    // Enemy turn.
    battle.tick(400);
    view = battle.view();
    GF_CHECK_EQ(view.active_unit, mage);

    // Round 2: the skill is still cooling down and must be rejected.
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm); // rejected: still in Skills phase
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Skills"));
    GF_CHECK_EQ(unit(view, mage).mp, 3);
    GF_CHECK_EQ(unit(view, foe).hp, foe_hp_after_first);

    // Back to the action menu, defend to advance the round.
    battle.handle(Action::Cancel); // Skills -> Menu (index 1)
    battle.handle(Action::Down);   // 2
    battle.handle(Action::Down);   // 3 (Defend)
    battle.handle(Action::Confirm);
    battle.tick(400); // enemy turn

    // Round 3: cooldown 2 skips two of the caster's turns.
    view = battle.view();
    GF_CHECK_EQ(view.round, 3);
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm); // still rejected
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Skills"));
    GF_CHECK_EQ(unit(view, mage).mp, 3);
    GF_CHECK_EQ(unit(view, foe).hp, foe_hp_after_first);
    battle.handle(Action::Cancel);
    battle.handle(Action::Down);
    battle.handle(Action::Down);
    battle.handle(Action::Confirm);
    battle.tick(400); // enemy turn

    // Round 4: the cooldown has expired and the skill works again.
    view = battle.view();
    GF_CHECK_EQ(view.round, 4);
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm);
    battle.handle(Action::Confirm);
    view = battle.view();
    GF_CHECK_EQ(unit(view, mage).mp, 1);
    GF_CHECK(unit(view, foe).hp < foe_hp_after_first);
}

// ===========================================================================
// AI: default behaviour, delay, rules, conditions, targets
// ===========================================================================

GF_TEST(battle_ai_default_attack_after_delay) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 1, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 5, 0, 10, 3));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    GF_CHECK_EQ(view.active_unit, foe);
    GF_CHECK_EQ(unit(view, hero).hp, 30);

    battle.tick(100); // less than the AI delay
    GF_CHECK_EQ(unit(battle.view(), hero).hp, 30);
    battle.tick(300); // delay elapsed -> default attack nearest
    view = battle.view();
    GF_CHECK(unit(view, hero).hp < 30);
    GF_CHECK_EQ(battle.damage_taken(), 30 - unit(view, hero).hp);
}

GF_TEST(battle_ai_skill_rule_and_conditions) {
    static const SkillDef spark =
        skill_def("spark", "Spark", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 2, 0, 5, 2);
    static EnemyDef caster;
    caster = EnemyDef{};
    caster.id = "caster";
    caster.name = "Caster";
    // Condition exercise: comparison, `and`, `or`, parentheses, literals.
    caster.ai = {AiRule{"(self.hp_pct >= 50 && enemies_alive > 0) || round > 9",
                        "skill", "nearest", "spark"},
                 AiRule{"", "attack", "nearest", ""}};

    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 40, 3, 0, 1, 3));
    setup.units.push_back(
        enemy_unit("Caster", 30, 1, 0, 10, 3, 1, &caster, {&spark}));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int enemy = nth_index(view, false, 0);
    battle.tick(400);
    view = battle.view();
    GF_CHECK(unit(view, hero).hp < 40);          // skill fired
    GF_CHECK_EQ(unit(view, enemy).mp, 3);        // 5 - 2
}

GF_TEST(battle_ai_false_condition_falls_through) {
    static const SkillDef spark =
        skill_def("spark", "Spark", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 2, 0, 5, 2);
    static EnemyDef caster;
    caster = EnemyDef{};
    caster.id = "caster";
    caster.name = "Caster";
    // False condition -> first rule skipped; second rule is a plain attack.
    caster.ai = {AiRule{"self.hp_pct < 50", "skill", "nearest", "spark"},
                 AiRule{"", "attack", "nearest", ""}};

    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 40, 3, 0, 1, 3));
    setup.units.push_back(
        enemy_unit("Caster", 30, 1, 0, 10, 3, 1, &caster, {&spark}));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int enemy = nth_index(view, false, 0);
    battle.tick(400);
    view = battle.view();
    GF_CHECK(unit(view, hero).hp < 40);
    GF_CHECK_EQ(unit(view, enemy).mp, 5); // no skill cast
}

GF_TEST(battle_ai_invalid_rules_fall_back_to_default) {
    static EnemyDef broken;
    broken = EnemyDef{};
    broken.id = "broken";
    broken.name = "Broken";
    broken.ai = {
        AiRule{"self.hp_pct <", "flee", "nearest", ""},   // malformed condition
        AiRule{"", "dance", "nearest", ""},               // unknown action
        AiRule{"", "skill", "nearest", "missing_skill"},  // unknown skill
        AiRule{"bogus", "attack", "nonsense", ""},        // bad target selector
    };

    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 40, 3, 0, 1, 3));
    setup.units.push_back(enemy_unit("Broken", 30, 5, 0, 10, 3, 1, &broken));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    battle.tick(400);
    view = battle.view();
    GF_CHECK(unit(view, hero).hp < 40); // default attack nearest happened
}

GF_TEST(battle_ai_targets_weakest) {
    static EnemyDef hunter;
    hunter = EnemyDef{};
    hunter.id = "hunter";
    hunter.name = "Hunter";
    hunter.ai = {AiRule{"", "attack", "weakest", ""}};

    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Tank", 30, 3, 0, 1, 3));
    setup.units.push_back(party_unit("Squishy", 10, 3, 0, 1, 3));
    setup.units.push_back(enemy_unit("Hunter", 30, 5, 0, 10, 3, 1, &hunter));

    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int tank = nth_index(view, true, 0);
    const int squishy = nth_index(view, true, 1);
    battle.tick(400);
    view = battle.view();
    GF_CHECK(unit(view, squishy).hp < unit(view, squishy).max_hp);
    GF_CHECK_EQ(unit(view, tank).hp, unit(view, tank).max_hp);
}

GF_TEST(battle_ai_self_heal) {
    static const SkillDef self_mend =
        skill_def("self_mend", "Mend", SkillDef::Target::Self,
                  SkillDef::Shape::Single, 0, 0, 6, 0);
    static EnemyDef healer;
    healer = EnemyDef{};
    healer.id = "healer";
    healer.name = "Healer";
    healer.ai = {
        AiRule{"self.hp_pct < 50", "skill", "self", "self_mend"},
        AiRule{"", "attack", "nearest", ""}};

    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 4, 0, 10, 0, 1));
    setup.units.push_back(
        enemy_unit("Healer", 10, 1, 0, 1, 3, 1, &healer, {&self_mend}));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int enemy = nth_index(view, false, 0);

    skip_move(battle);
    select_menu(battle, 0); // hero attacks the healer
    battle.handle(Action::Confirm);
    view = battle.view();
    const int wounded = unit(view, enemy).hp;
    GF_CHECK(wounded < 5); // hp_pct < 50
    GF_CHECK(!battle.finished());

    battle.tick(400); // healer heals itself
    view = battle.view();
    GF_CHECK(unit(view, enemy).hp > wounded);
}

GF_TEST(battle_ai_flee_and_approach) {
    static EnemyDef coward;
    coward = EnemyDef{};
    coward.id = "coward";
    coward.name = "Coward";
    coward.ai = {AiRule{"self.hp_pct < 50", "flee", "nearest", ""},
                 AiRule{"", "attack", "nearest", ""}};

    {
        BattleSetup setup = base_setup();
        setup.units.push_back(party_unit("Hero", 30, 4, 0, 10, 0, 1));
        setup.units.push_back(enemy_unit("Coward", 10, 1, 0, 1, 3, 1, &coward));
        TacticalBattle battle = create_battle(std::move(setup));
        BattleView view = battle.view();
        const int enemy = nth_index(view, false, 0);
        const int old_x = unit(view, enemy).x;
        const int old_y = unit(view, enemy).y;
        skip_move(battle);
        select_menu(battle, 0);
        battle.handle(Action::Confirm); // drop the coward below 50% hp
        battle.tick(400);               // coward flees
        view = battle.view();
        GF_CHECK(unit(view, enemy).x != old_x || unit(view, enemy).y != old_y);
    }
    {
        // Default attack closes the distance before striking.
        BattleSetup setup = base_setup();
        setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3, 1));
        setup.units.push_back(enemy_unit("Foe", 30, 5, 0, 1, 3, 1));
        TacticalBattle battle = create_battle(std::move(setup));
        BattleView view = battle.view();
        const int hero = nth_index(view, true, 0);
        const int foe = nth_index(view, false, 0);
        const int hero_x = unit(view, hero).x;
        const int hero_y = unit(view, hero).y;
        walk_to(battle, hero_x - 3, hero_y); // retreat
        select_menu(battle, 3);              // defend -> end turn
        view = battle.view();
        const int foe_old_x = unit(view, foe).x;
        battle.tick(400);
        view = battle.view();
        GF_CHECK(unit(view, foe).x < foe_old_x);       // approached
        GF_CHECK(unit(view, hero).hp < unit(view, hero).max_hp); // attacked
    }
}

// ===========================================================================
// Flee and disengage
// ===========================================================================

GF_TEST(battle_flee_auto_success_at_distance) {
    BattleSetup setup = base_setup();
    setup.escape_distance = 1;
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    GF_CHECK(grid_distance(unit(view, hero), unit(view, foe)) >= 1);

    skip_move(battle);
    select_menu(battle, 4); // Leave
    GF_CHECK(battle.finished());
    GF_CHECK_EQ(battle.result(), std::string("flee"));
}

GF_TEST(battle_flee_disabled) {
    BattleSetup setup = base_setup();
    setup.can_flee = false;
    setup.escape_distance = 10;
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));
    skip_move(battle);
    select_menu(battle, 4);
    GF_CHECK(!battle.finished());
    GF_CHECK(battle.view().awaiting_player);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));
}

GF_TEST(battle_auto_disengage_when_all_party_far) {
    BattleSetup setup = base_setup();
    setup.escape_distance = 3;
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 6));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int hero_x = unit(view, hero).x;
    const int hero_y = unit(view, hero).y;
    walk_to(battle, hero_x - 4, hero_y);
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, hero_x - 4);
    select_menu(battle, 3); // defend -> turn end triggers the disengage check
    GF_CHECK(battle.finished());
    GF_CHECK_EQ(battle.result(), std::string("flee"));
}

GF_TEST(battle_disengage_requires_every_party_unit_far) {
    BattleSetup setup = base_setup();
    setup.escape_distance = 3;
    setup.units.push_back(party_unit("Runner", 30, 3, 0, 10, 6));
    setup.units.push_back(party_unit("Anchor", 30, 3, 0, 5, 0));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int runner = nth_index(view, true, 0);
    const int runner_x = unit(view, runner).x;
    const int runner_y = unit(view, runner).y;
    walk_to(battle, runner_x - 4, runner_y);
    select_menu(battle, 3); // one party unit is still close: no disengage
    GF_CHECK(!battle.finished());
}

GF_TEST(battle_flee_random_outcome_covers_both) {
    int successes = 0;
    int failures = 0;
    for (int seed = 1; seed <= 60; ++seed) {
        BattleSetup setup = base_setup();
        setup.seed = static_cast<std::uint32_t>(seed);
        setup.escape_distance = 10; // distance 1 < 10 -> 50% chance
        setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3));
        setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        skip_move(battle);
        select_menu(battle, 4);
        if (battle.finished()) {
            GF_CHECK_EQ(battle.result(), std::string("flee"));
            ++successes;
        } else {
            ++failures;
        }
    }
    GF_CHECK(successes > 0);
    GF_CHECK(failures > 0);
}

// ===========================================================================
// Victory / defeat
// ===========================================================================

GF_TEST(battle_victory_and_defeat) {
    static EnemyDef fallen;
    fallen = EnemyDef{};
    fallen.id = "fallen";
    fallen.name = "Fallen";

    {
        BattleSetup setup = base_setup();
        setup.units.push_back(party_unit("Hero", 30, 100, 0, 10, 0, 1));
        setup.units.push_back(enemy_unit("Fallen", 5, 1, 0, 1, 0, 1, &fallen));
        TacticalBattle battle = create_battle(std::move(setup));
        BattleView view = battle.view();
        const int foe = nth_index(view, false, 0);
        skip_move(battle);
        select_menu(battle, 0);
        battle.handle(Action::Confirm);
        GF_CHECK(battle.finished());
        GF_CHECK_EQ(battle.result(), std::string("win"));
        GF_CHECK_EQ(battle.damage_dealt(), 5); // capped by the target's HP
        GF_CHECK_EQ(battle.damage_taken(), 0);
        GF_CHECK(battle.rounds() >= 1);
        GF_CHECK_EQ(battle.defeated_enemies().size(), 1U);
        GF_CHECK(battle.defeated_enemies().front() == &fallen);
        GF_CHECK(view.units[static_cast<std::size_t>(foe)].max_hp == 5);
        // Input after the battle ends is ignored safely.
        battle.handle(Action::Confirm);
        battle.handle_mouse(0, 0, true);
        battle.tick(1000);
        GF_CHECK(battle.finished());
    }
    {
        BattleSetup setup = base_setup();
        setup.units.push_back(party_unit("Hero", 1, 1, 0, 1, 0, 1));
        setup.units.push_back(enemy_unit("Brute", 30, 100, 0, 10, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        GF_CHECK(!battle.finished());
        battle.tick(400);
        GF_CHECK(battle.finished());
        GF_CHECK_EQ(battle.result(), std::string("defeat"));
        GF_CHECK_EQ(battle.damage_taken(), 1);
        GF_CHECK(battle.defeated_enemies().empty());
        GF_CHECK(!battle.view().awaiting_player);
    }
}

// ===========================================================================
// Invalid / edge setups
// ===========================================================================

GF_TEST(battle_invalid_setups_are_rejected) {
    {
        BattleSetup setup; // no units
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
        GF_CHECK(!result.error().empty());
    }
    {
        BattleSetup setup = base_setup();
        setup.width = 0;
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
    {
        BattleSetup setup = base_setup();
        setup.width = 1000;
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
    {
        BattleSetup setup = base_setup();
        setup.terrain = {"..", ".."}; // wrong row count
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        setup.units.push_back(enemy_unit("Foe", 10, 1, 0, 5, 3));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
    {
        BattleSetup setup = base_setup();
        setup.terrain.assign(8, std::string(5, '.')); // wrong row width
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        setup.units.push_back(enemy_unit("Foe", 10, 1, 0, 5, 3));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
    {
        BattleSetup setup = base_setup();
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        GF_CHECK(battle.finished());
        GF_CHECK_EQ(battle.result(), std::string("win"));
    }
    {
        BattleSetup setup = base_setup();
        setup.units.push_back(enemy_unit("Foe", 10, 1, 0, 5, 3));
        TacticalBattle battle = create_battle(std::move(setup));
        GF_CHECK(battle.finished());
        GF_CHECK_EQ(battle.result(), std::string("defeat"));
    }
    {
        BattleSetup setup = base_setup();
        setup.width = 2;
        setup.height = 2;
        setup.units.push_back(party_unit("A", 10, 1, 0, 5, 1));
        setup.units.push_back(party_unit("B", 10, 1, 0, 5, 1));
        setup.units.push_back(enemy_unit("C", 10, 1, 0, 5, 1));
        setup.units.push_back(enemy_unit("D", 10, 1, 0, 5, 1));
        setup.units.push_back(enemy_unit("E", 10, 1, 0, 5, 1));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
    {
        BattleSetup setup = base_setup();
        setup.terrain.assign(8, std::string(14, '#'));
        setup.units.push_back(party_unit("Hero", 10, 1, 0, 5, 3));
        setup.units.push_back(enemy_unit("Foe", 10, 1, 0, 5, 3));
        auto result = TacticalBattle::create(std::move(setup));
        GF_CHECK(!result.has_value());
    }
}

GF_TEST(battle_edge_stats_and_drawing) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Weird", -5, -10, -3, 10, -2, -4,
                                     {nullptr}));
    setup.units.back().max_mp = -4;
    setup.units.push_back(enemy_unit("Odd", -1, 1, 1, 1, 1));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    GF_CHECK_EQ(unit(view, hero).hp, 1);
    GF_CHECK_EQ(unit(view, hero).mp, 0);
    GF_CHECK_EQ(unit(view, hero).max_hp, 1);

    // Drawing works on normal, wide and tiny canvases, themed and monochrome.
    gf::Canvas canvas(80, 24);
    BattleTheme monochrome;
    battle.draw(canvas, monochrome);
    GF_CHECK(!canvas.to_plain().empty());
    GF_CHECK(canvas.to_plain().find("Weird") != std::string::npos);
    // The battle screen shows the explicit action order, with the active unit
    // bracketed and ordered by initiative.
    GF_CHECK(canvas.to_plain().find("Turn order:") != std::string::npos);
    GF_CHECK(canvas.to_plain().find("[1 Weird]") != std::string::npos);

    BattleTheme colored;
    colored.text = gf::Rgb{200, 200, 200};
    colored.panel = gf::Rgb{0, 0, 0};
    colored.border = gf::Rgb{150, 150, 150};
    colored.grid = gf::Rgb{90, 90, 90};
    colored.cursor = gf::Rgb{255, 255, 0};
    colored.range = gf::Rgb{60, 60, 180};
    colored.area = gf::Rgb{200, 60, 60};
    colored.party = gf::Rgb{90, 200, 255};
    colored.enemy = gf::Rgb{255, 90, 90};
    colored.hp = gf::Rgb{90, 255, 90};
    colored.mp = gf::Rgb{90, 160, 255};
    colored.damage = gf::Rgb{255, 60, 60};
    colored.heal = gf::Rgb{60, 255, 60};
    colored.accent = gf::Rgb{255, 210, 90};
    gf::Canvas wide(120, 40);
    battle.draw(wide, colored);
    GF_CHECK(!wide.to_plain().empty());
    gf::Canvas tiny(10, 5);
    battle.draw(tiny, colored);
    GF_CHECK(!tiny.to_plain().empty());

    // The skills menu knows there are no active skills and stays on the menu.
    skip_move(battle);
    select_menu(battle, 1);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));
    // Attack with a clamped range of 0 is out of reach but must not crash.
    battle.handle(Action::Cancel); // back to move phase (not moved yet)
    select_menu(battle, 0);
    battle.handle(Action::Confirm);
    GF_CHECK(battle.view().awaiting_player);
}

GF_TEST(battle_huge_damage_is_clamped) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, std::numeric_limits<int>::max(),
                                     0, 10, 0, 1));
    setup.units.push_back(enemy_unit("Foe", 10, 1, 0, 1, 0));
    static const SkillDef overkill =
        skill_def("overkill", "Overkill", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 1, 0,
                  std::numeric_limits<int>::max(), 0);
    // Replace the hero's loadout with a single absurd skill.
    setup.units.front().skills = {&overkill};
    TacticalBattle battle = create_battle(std::move(setup));
    skip_move(battle);
    select_menu(battle, 1);
    battle.handle(Action::Confirm);
    battle.handle(Action::Confirm);
    GF_CHECK(battle.finished());
    GF_CHECK_EQ(battle.result(), std::string("win"));
    GF_CHECK_EQ(battle.damage_dealt(), 10); // capped by the enemy's HP
}

// ===========================================================================
// Mouse and view
// ===========================================================================

GF_TEST(battle_mouse_and_view) {
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));
    BattleView view = battle.view();
    GF_CHECK_EQ(view.width, 14);
    GF_CHECK_EQ(view.height, 8);
    GF_CHECK_EQ(view.units.size(), 2U);
    GF_CHECK(!view.log.empty());
    GF_CHECK(!view.phase_label.empty());
    GF_CHECK(view.awaiting_player);
    GF_CHECK_EQ(view.round, 1);

    const int hero = nth_index(view, true, 0);
    const int hero_x = unit(view, hero).x;
    const int hero_y = unit(view, hero).y;

    // Hover follows the mouse (canvas grid origin is (2,2)).
    battle.handle_mouse(2 + hero_x - 2, 2 + hero_y, false);
    view = battle.view();
    GF_CHECK_EQ(view.cursor_x, hero_x - 2);
    GF_CHECK_EQ(view.cursor_y, hero_y);

    // Click on a reachable cell walks the unit there.
    battle.handle_mouse(2 + hero_x - 2, 2 + hero_y, true);
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, hero_x - 2);
    GF_CHECK_EQ(view.phase_label, std::string("Action"));

    // Out-of-grid and non-grid coordinates are ignored safely.
    battle.handle_mouse(-100, -100, true);
    battle.handle_mouse(1000, 1000, true);
    battle.handle_mouse(0, 0, false);
    GF_CHECK(battle.view().awaiting_player);

    // Mouse input is ignored during the enemy's turn.
    select_menu(battle, 3); // defend -> enemy turn
    GF_CHECK(!battle.view().awaiting_player);
    battle.handle_mouse(2 + hero_x, 2 + hero_y, true);
}

// ===========================================================================
// Cancel navigation
// ===========================================================================

GF_TEST(battle_cancel_navigation) {
    static const SkillDef jab =
        skill_def("jab", "Jab", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 1, 0, 1, 0);
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3, 1, {&jab}));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));

    // Movement -> Menu -> back to Movement (no movement used yet).
    GF_CHECK_EQ(battle.view().phase_label, std::string("Movement"));
    battle.handle(Action::Cancel);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));
    battle.handle(Action::Cancel);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Movement"));

    // Confirm on the unit itself skips movement.
    battle.handle(Action::Confirm);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));

    // Attack -> Target -> Cancel back to Menu.
    select_menu(battle, 0);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Target"));
    battle.handle(Action::Cancel);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));

    // Menu -> Skills -> Cancel back to Menu; Items without hook stays in Menu.
    battle.handle(Action::Down); // index 1 (Skills)
    battle.handle(Action::Confirm);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Skills"));
    battle.handle(Action::Cancel);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));
    battle.handle(Action::Down); // index 2 (Items)
    battle.handle(Action::Confirm);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));
}

GF_TEST(battle_no_target_attack_and_move_undo) {
    static const SkillDef jab =
        skill_def("jab", "Jab", SkillDef::Target::Enemy,
                  SkillDef::Shape::Single, 1, 0, 1, 0);
    BattleSetup setup = base_setup();
    setup.units.push_back(party_unit("Hero", 30, 3, 0, 10, 3, 1, {&jab}));
    setup.units.push_back(enemy_unit("Foe", 30, 3, 0, 1, 3));
    TacticalBattle battle = create_battle(std::move(setup));

    BattleView view = battle.view();
    const int hero = nth_index(view, true, 0);
    const int foe = nth_index(view, false, 0);
    const int start_x = unit(view, hero).x;
    const int start_y = unit(view, hero).y;
    const int away_x = start_x - 3;
    GF_CHECK(away_x >= 0);
    GF_CHECK(grid_distance(unit(view, hero), unit(view, foe)) == 1);

    // Move three cells away: the enemy is now out of melee range.
    walk_to(battle, away_x, start_y);
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, away_x);
    GF_CHECK_EQ(unit(view, hero).y, start_y);
    GF_CHECK_EQ(view.phase_label, std::string("Action"));
    GF_CHECK(grid_distance(unit(view, hero), unit(view, foe)) > 1);

    // Attack with no target must stay in the action menu instead of opening
    // an empty target-selection phase.
    select_menu(battle, 0);
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Action"));
    GF_CHECK(view.awaiting_player);
    GF_CHECK(std::find(view.log.begin(), view.log.end(),
                       "No target in range.") != view.log.end());

    // The player can still switch to a skill from the same menu.
    battle.handle(Action::Down); // Skills
    battle.handle(Action::Confirm);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Skills"));
    battle.handle(Action::Confirm); // cast jab, no target in range
    GF_CHECK_EQ(battle.view().phase_label, std::string("Skills"));
    battle.handle(Action::Cancel);
    GF_CHECK_EQ(battle.view().phase_label, std::string("Action"));

    // Cancelling again undoes the move and returns to the movement phase.
    battle.handle(Action::Cancel);
    view = battle.view();
    GF_CHECK_EQ(view.phase_label, std::string("Movement"));
    GF_CHECK_EQ(unit(view, hero).x, start_x);
    GF_CHECK_EQ(unit(view, hero).y, start_y);
    GF_CHECK(view.awaiting_player);

    // The restored movement can be spent on a different cell.
    walk_to(battle, away_x, start_y);
    view = battle.view();
    GF_CHECK_EQ(unit(view, hero).x, away_x);
    GF_CHECK_EQ(view.phase_label, std::string("Action"));
}

