// GlyphForge 1.1 - session integration tests.
//
// Sessions are driven exactly like the app does it (action()/tick()/
// mouse_click()), against small 1.1 fixture packages built in memory. Demo
// packages (games/*.zip) are only used for a content smoke test so the tests
// keep working while the demo scenarios are being authored.
#include "game/content.hpp"
#include "game/script.hpp"
#include "game/session.hpp"
#include "game/save.hpp"

#include "core/json.hpp"
#include "core/zip_writer.hpp"
#include "ui/canvas.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "framework.hpp"

namespace {

using gf::game::Action;
using gf::game::Session;
using gf::game::SessionState;

int next_temp_number() {
    static int counter = 0;
    return ++counter;
}

// Unique throw-away directory (removed on destruction). Every test gets its own
// saves root so profile/save persistence cannot leak between tests.
struct TempDir {
    std::filesystem::path path;

    explicit TempDir(std::string_view name) {
        path = std::filesystem::temp_directory_path() /
               std::format("glyphforge_test_{}_{}", name, next_temp_number());
        std::error_code error;
        std::filesystem::remove_all(path, error);
        error.clear();
        std::filesystem::create_directories(path, error);
    }
    ~TempDir() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

struct SourceFile {
    std::string path;
    std::string text;
};
using Files = std::vector<SourceFile>;

std::vector<std::byte> to_bytes(std::string_view text) {
    std::vector<std::byte> bytes(text.size());
    if (!bytes.empty()) {
        std::memcpy(bytes.data(), text.data(), bytes.size());
    }
    return bytes;
}

// A loaded scenario package plus its compiled scripts. `config` points into the
// fixture, so the fixture must outlive every Session built from it.
struct Fixture {
    TempDir saves;
    std::unique_ptr<gf::game::Package> package;
    std::map<std::string, gf::game::script::ProgramPtr, std::less<>> programs;
    gf::game::SessionConfig config;

    Fixture(Files files, std::uint32_t seed) : saves("saves") {
        std::vector<gf::zip::WriteEntry> entries;
        entries.reserve(files.size());
        for (auto& file : files) {
            entries.push_back(
                gf::zip::WriteEntry{file.path, to_bytes(file.text)});
        }
        auto archive = gf::zip::build_archive(std::move(entries));
        if (!archive) {
            gftest::fail(__FILE__, __LINE__,
                         "fixture ZIP build failed: " + archive.error());
        }
        auto loaded = gf::game::Package::load_bytes(std::move(*archive),
                                                   "fixture.zip");
        if (!loaded) {
            gftest::fail(__FILE__, __LINE__,
                         "fixture package rejected:\n" + loaded.error());
        }
        package =
            std::make_unique<gf::game::Package>(std::move(*loaded));
        auto compiled = gf::game::script::compile_all(*package);
        if (!compiled) {
            gftest::fail(__FILE__, __LINE__,
                         "fixture scripts failed to compile:\n" +
                             compiled.error());
        }
        programs = std::move(*compiled);
        config.package = package.get();
        config.programs = &programs;
        config.saves_root = saves.path;
        config.instant_text = true;
        config.seed = seed;
    }
};

std::unique_ptr<Fixture> make_fixture(Files files,
                                      std::uint32_t seed = 20260101) {
    return std::make_unique<Fixture>(std::move(files), seed);
}

// Shared 10x7 map with a solid border and a plain floor. No triggers, so
// walking tests stay deterministic.
std::string room_map(std::string_view map_id, std::string_view map_name,
                     std::string_view on_enter) {
    std::string json = "{\n  \"format\": 1,\n  \"id\": \"" +
                       std::string(map_id) + "\",\n  \"name\": \"" +
                       std::string(map_name) + "\",\n";
    if (!on_enter.empty()) {
        json += "  \"on_enter\": \"" + std::string(on_enter) + "\",\n";
    }
    json += R"json(  "legend": {
    "#": { "glyph": "#", "solid": true },
    ".": { "glyph": ".", "solid": false }
  },
  "tiles": [
    "##########",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "##########"
  ],
  "exits": [],
  "npcs": [],
  "triggers": []
})json";
    return json;
}

// ---------------------------------------------------------------------------
// Fixture packages
// ---------------------------------------------------------------------------

// Movement/inventory/mouse fixture: one map, zero classes, an on_enter script
// that unlocks a flag, lowers the player's HP and shows two dialogue lines.
Files explore_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "sessionexplore",
  "title": "Session Explore",
  "theme": "dark",
  "start": { "map": "room", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Tester",
    "glyph": "@",
    "hp": 40,
    "mp": 10,
    "atk": 8,
    "def": 4,
    "gold": 3,
    "xp": 0,
    "items": { "potion": 2, "sword": 1 }
  },
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 20 },
    { "id": "sword", "name": "Sword", "glyph": "/", "kind": "weapon", "bonus_atk": 5 },
    { "id": "armor", "name": "Armor", "glyph": "[", "kind": "armor", "bonus_def": 3 }
  ]
})json"},
        {"maps/room.json", room_map("room", "Test Room", "scripts/intro.gfs")},
        {"scripts/intro.gfs",
         R"json(set flag.intro_done = true
set player.hp = 15
say "Narrator" "The room is quiet."
say "Narrator" "The second line of the introduction."
)json"},
    };
}

// Two-class fixture: class selection, derived stats, skill tree, achievements,
// party joining and starting equipment all in one package.
Files class_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "sessionclass",
  "title": "Session Class",
  "theme": "dark",
  "start": { "map": "hall", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Hero",
    "glyph": "@",
    "hp": 40,
    "mp": 10,
    "atk": 8,
    "def": 4,
    "gold": 0,
    "xp": 0,
    "speed": 5,
    "skill_points": 1,
    "equipment": { "weapon": "sword" },
    "items": { "potion": 1 }
  },
  "classes": [
    {
      "id": "warrior", "name": "Warrior", "glyph": "W",
      "bonus_hp": 10, "bonus_atk": 2, "skills": ["cleave"]
    },
    {
      "id": "mage", "name": "Mage", "glyph": "M",
      "bonus_mp": 10, "bonus_atk": -2, "skills": ["spark"]
    }
  ],
  "skills": [
    { "id": "learn_me", "name": "Learn Me", "kind": "active", "target": "enemy", "power": 3 },
    { "id": "cleave", "name": "Cleave", "kind": "active", "target": "enemy", "power": 4 },
    { "id": "spark", "name": "Spark", "kind": "active", "target": "enemy", "range": 3, "power": 3 },
    { "id": "advanced", "name": "Advanced", "kind": "active", "target": "enemy", "level": 2, "power": 10 }
  ],
  "achievements": [
    { "id": "first_steps", "name": "First Steps" },
    { "id": "did_a_thing", "name": "Did A Thing", "parent": "first_steps" }
  ],
  "actors": [
    {
      "id": "lyra", "name": "Lyra", "glyph": "L", "class": "mage",
      "hp": 25, "mp": 12, "atk": 5, "def": 3, "speed": 7, "skills": ["spark"]
    }
  ],
  "party": [],
  "items": [
    { "id": "sword", "name": "Sword", "glyph": "/", "kind": "weapon", "bonus_atk": 4 },
    { "id": "armor", "name": "Armor", "glyph": "[", "kind": "armor", "bonus_def": 2 },
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 10 }
  ]
})json"},
        {"maps/hall.json", room_map("hall", "Test Hall", "scripts/setup.gfs")},
        {"scripts/setup.gfs",
         R"json(if flag.setup_done
    return
end
set flag.setup_done = true
achievement first_steps
achievement did_a_thing
gain_skill_points 1
join lyra
give armor 1
equip armor
say "Mentor" "Your training begins."
)json"},
    };
}

// Small ending fixture: the opening script shows one line and ends the game.
Files ending_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "sessionending",
  "title": "Session Ending",
  "theme": "dark",
  "start": { "map": "room", "x": 1, "y": 1, "facing": "down" },
  "player": { "name": "Tester", "glyph": "@", "hp": 10, "mp": 0, "atk": 2, "def": 1 }
})json"},
        {"maps/room.json",
         room_map("room", "Ending Room", "scripts/ending.gfs")},
        {"scripts/ending.gfs",
         R"json(say "Narrator" "The story ends here."
end_game "The End."
)json"},
    };
}

// Variant of the class fixture whose on_enter script exercises the 1.1
// progression script commands (set_class/learn_skill/equip/unequip/join/leave).
Files script_command_files() {
    Files files = class_files();
    files[2].text = R"json(set_class warrior
gain_skill_points 2
learn_skill learn_me
join lyra
give armor 1
equip sword
equip armor
unequip weapon
leave lyra
set flag.scripted = true
say "Mentor" "The scripted commands were applied."
)json";
    return files;
}

// Battle fixture: a single ranged class that one-shots a very weak encounter,
// then the script records a flag and an achievement.
Files battle_win_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "sessionbattle",
  "title": "Session Battle",
  "theme": "dark",
  "start": { "map": "arena", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Champion", "glyph": "@", "hp": 50, "mp": 0,
    "atk": 25, "def": 5, "speed": 9
  },
  "classes": [
    { "id": "ranger", "name": "Ranger", "glyph": "R", "range": 20, "move": 3 }
  ],
  "enemies": [
    { "id": "weakling", "name": "Weakling", "glyph": "w", "hp": 5,
      "atk": 0, "def": 0, "speed": 1, "xp": 10, "gold": 7 }
  ],
  "encounters": [
    { "id": "weak_fight", "name": "Weak Fight", "enemies": ["weakling"],
      "can_flee": false, "escape_distance": 7 }
  ],
  "achievements": [
    { "id": "first_win", "name": "First Win" }
  ]
})json"},
        {"maps/arena.json", room_map("arena", "Test Arena", "scripts/arena.gfs")},
        {"scripts/arena.gfs",
         R"json(if flag.battle_done
    return
end
say "Narrator" "A weakling blocks the way."
battle weak_fight
if battle.result == "win"
    set flag.battle_done = true
    achievement first_win
    notify "Victory!"
else
    set flag.battle_lost = true
    notify "The weakling won."
end
)json"},
    };
}

// Battle fixture for the defeat path: the enemy is faster, outranges the
// player and kills the 1 HP hero before the player ever acts.
Files battle_defeat_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "sessiondefeat",
  "title": "Session Defeat",
  "theme": "dark",
  "start": { "map": "arena", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Frail", "glyph": "@", "hp": 1, "mp": 0,
    "atk": 1, "def": 0, "speed": 1
  },
  "enemies": [
    { "id": "brute", "name": "Brute", "glyph": "B", "hp": 999,
      "atk": 50, "def": 0, "speed": 10, "range": 20, "xp": 0, "gold": 0 }
  ],
  "encounters": [
    { "id": "defeat_fight", "name": "Defeat Fight", "enemies": ["brute"],
      "can_flee": false, "escape_distance": 7 }
  ]
})json"},
        {"maps/arena.json", room_map("arena", "Test Arena", "scripts/arena.gfs")},
        {"scripts/arena.gfs",
         R"json(say "Narrator" "A brute charges!"
battle brute
if battle.result == "defeat"
    set flag.defeat_seen = true
    heal 999
    notify "You survive the beating."
end
)json"},
    };
}

// ---------------------------------------------------------------------------
// Session drivers
// ---------------------------------------------------------------------------

// Confirms through any opening dialogue/choices until the session reaches a
// stable screen (Explore, Battle, Ending...). Never presses buttons blindly
// after Explore so movement tests stay deterministic.
void finish_opening(Session& session) {
    for (int guard = 0; guard < 80; ++guard) {
        switch (session.state()) {
        case SessionState::Dialogue:
        case SessionState::Choice:
            session.action(Action::Confirm);
            break;
        case SessionState::Wait:
            session.tick(250);
            break;
        default:
            return;
        }
    }
}

// New game, optionally choosing the first class, then advance the opening.
void start_new_game(Session& session, bool choose_first_class = true) {
    session.new_game();
    if (session.state() == SessionState::ClassSelect && choose_first_class) {
        session.action(Action::Confirm);
    }
    finish_opening(session);
}

// Selects item `index` from the pause menu, starting from the Explore screen so
// the pause cursor is always at 0 regardless of earlier navigation. Leaves the
// session on whatever screen that entry opens.
void open_pause_item(Session& session, int index) {
    for (int guard = 0;
         guard < 8 && session.state() != SessionState::Explore; ++guard) {
        session.action(Action::Cancel);
    }
    if (session.state() != SessionState::Explore) {
        gftest::fail(__FILE__, __LINE__,
                     "could not return to the explore screen");
    }
    session.action(Action::Menu);
    if (session.state() != SessionState::Pause) {
        gftest::fail(__FILE__, __LINE__,
                     "expected the pause menu to open");
    }
    for (int step = 0; step < index; ++step) {
        session.action(Action::Down);
    }
    session.action(Action::Confirm);
}

void drive_battle(Session& session) {
    for (int guard = 0; guard < 80 && session.battle_active(); ++guard) {
        session.action(Action::Confirm);
        session.tick(500);
    }
}

std::string draw_plain(Session& session, int width = 80, int height = 24) {
    gf::Canvas canvas(width, height);
    session.draw(canvas);
    return canvas.to_plain();
}

std::optional<std::pair<int, int>> find_glyph(const gf::Canvas& canvas,
                                              std::string_view glyph) {
    for (int y = 0; y < canvas.height(); ++y) {
        for (int x = 0; x < canvas.width(); ++x) {
            if (canvas.cell(x, y).glyph == glyph) {
                return std::make_pair(x, y);
            }
        }
    }
    return std::nullopt;
}

bool contains_text(const std::string& haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

std::int64_t snapshot_number(const gf::json::Value& root,
                             std::string_view key) {
    const gf::json::Value* value = root.find(key);
    return value != nullptr && value->is_number() ? value->as_int(-1) : -1;
}

} // namespace

// ===========================================================================
// Title screen / new game / dialogue
// ===========================================================================

GF_TEST(session_tutorial_new_game_and_intro) {
    TempDir saves("tutorial");
    auto package = gf::game::Package::load("games/tutorial.zip");
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     "cannot load games/tutorial.zip:\n" + package.error());
    }
    auto programs = gf::game::script::compile_all(*package);
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    gf::game::SessionConfig config;
    config.package = &*package;
    config.programs = &*programs;
    config.saves_root = saves.path;
    config.instant_text = true;
    config.seed = 42;

    Session session(config);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Title));
    GF_CHECK(session.has_saves() == false);

    // The title snapshot is the same JSON the CLI replays consume.
    const auto title_snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(title_snapshot.has_value());
    if (title_snapshot) {
        const auto* state = title_snapshot->find("state");
        GF_CHECK(state != nullptr && state->is_string());
        GF_CHECK_EQ(state->as_string(), std::string_view("title"));
    }

    session.new_game();
    if (session.state() == SessionState::ClassSelect) {
        // Demo content may offer classes; the fixture below covers that path in
        // detail, here we just accept the first one.
        GF_CHECK(package->manifest().classes.size() >= 2U);
        session.action(Action::Confirm);
    }
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK_EQ(session.current_map().id, package->manifest().start_map);
    GF_CHECK_EQ(session.player_x(), package->manifest().start_x);
    GF_CHECK_EQ(session.player_y(), package->manifest().start_y);
    GF_CHECK(!session.script_active());

    const auto explore_snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(explore_snapshot.has_value());
    if (explore_snapshot) {
        GF_CHECK_EQ(explore_snapshot->find("state")->as_string(),
                    std::string_view("explore"));
        GF_CHECK(explore_snapshot->find("map") != nullptr);
        GF_CHECK(explore_snapshot->find("player") != nullptr);
        GF_CHECK(explore_snapshot->find("inventory") != nullptr);
        GF_CHECK(explore_snapshot->find("progression") != nullptr);
        GF_CHECK(explore_snapshot->find("party") != nullptr);
        GF_CHECK(explore_snapshot->find("profile") != nullptr);
    }
}

GF_TEST(session_intro_dialogue_advances_to_explore) {
    auto fixture = make_fixture(explore_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Dialogue));

    const auto first = gf::json::parse(session.debug_snapshot());
    GF_CHECK(first.has_value());
    if (first) {
        const auto* dialogue = first->find("dialogue");
        GF_CHECK(dialogue != nullptr && dialogue->is_string());
        GF_CHECK(!dialogue->as_string().empty());
    }

    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK(session.flags().contains("intro_done"));
    GF_CHECK_EQ(session.player().hp, 15);
    GF_CHECK_EQ(session.player().max_hp, 40);
    GF_CHECK(!session.script_active());
}

// ===========================================================================
// Exploration / movement / mouse auto-walk
// ===========================================================================

GF_TEST(session_movement_and_steps) {
    auto fixture = make_fixture(explore_files());
    Session session(fixture->config);
    start_new_game(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK_EQ(session.player_x(), 1);
    GF_CHECK_EQ(session.player_y(), 1);
    const int start_steps = session.profile().steps;

    // North is the solid border: the step is counted but the move is blocked.
    session.action(Action::Up);
    GF_CHECK_EQ(session.player_x(), 1);
    GF_CHECK_EQ(session.player_y(), 1);
    GF_CHECK_EQ(static_cast<int>(session.facing()),
                static_cast<int>(gf::game::Facing::Up));
    GF_CHECK_EQ(session.profile().steps, start_steps + 1);

    session.action(Action::Right);
    GF_CHECK_EQ(session.player_x(), 2);
    GF_CHECK_EQ(session.player_y(), 1);
    session.action(Action::Down);
    GF_CHECK_EQ(session.player_x(), 2);
    GF_CHECK_EQ(session.player_y(), 2);
    GF_CHECK_EQ(session.profile().steps, start_steps + 3);
    GF_CHECK(session.playtime_ms() >= 0);
    GF_CHECK(!draw_plain(session).empty());
}

GF_TEST(session_mouse_click_auto_walks) {
    auto fixture = make_fixture(explore_files());
    Session session(fixture->config);
    start_new_game(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    // Draw once so the session caches the map viewport used for mouse mapping.
    gf::Canvas canvas(80, 24);
    session.draw(canvas);
    const auto player_screen = find_glyph(canvas, session.player().glyph);
    GF_CHECK(player_screen.has_value());
    if (!player_screen) {
        return;
    }

    // Difference in screen coordinates equals the difference in map tiles, so
    // this works regardless of how the renderer centres the map.
    const int target_x = 5;
    const int target_y = 4;
    const int screen_x =
        player_screen->first + (target_x - session.player_x());
    const int screen_y =
        player_screen->second + (target_y - session.player_y());
    GF_CHECK(screen_x > 0 && screen_x < 79);
    GF_CHECK(screen_y > 0 && screen_y < 23);

    session.mouse_move(screen_x, screen_y);
    session.draw(canvas);
    GF_CHECK_EQ(canvas.cell(screen_x, screen_y).glyph, std::string("+"));

    session.mouse_click(screen_x, screen_y);
    for (int guard = 0; guard < 120; ++guard) {
        if (session.player_x() == target_x &&
            session.player_y() == target_y) {
            break;
        }
        session.tick(120);
    }
    GF_CHECK_EQ(session.player_x(), target_x);
    GF_CHECK_EQ(session.player_y(), target_y);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK(session.profile().steps >= 7); // Manhattan distance
}

// ===========================================================================
// Inventory / equipment
// ===========================================================================

GF_TEST(session_inventory_use_and_equip) {
    auto fixture = make_fixture(explore_files());
    Session session(fixture->config);
    start_new_game(session);
    GF_CHECK_EQ(session.player().hp, 15);

    session.action(Action::Inventory);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Inventory));
    GF_CHECK(!draw_plain(session).empty());
    GF_CHECK_EQ(session.inventory_count("potion"), 2);
    GF_CHECK_EQ(session.inventory_count("sword"), 1);

    // Potions are first in manifest item order: drink both.
    session.action(Action::Confirm);
    GF_CHECK_EQ(session.player().hp, 35);
    GF_CHECK_EQ(session.inventory_count("potion"), 1);
    GF_CHECK_EQ(session.profile().items_used, 1);
    session.action(Action::Confirm);
    GF_CHECK_EQ(session.player().hp, 40);
    GF_CHECK_EQ(session.inventory_count("potion"), 0);
    GF_CHECK_EQ(session.profile().items_used, 2);

    // Only the sword is left: Confirm equips it, Confirm again unequips it.
    GF_CHECK(session.progression().equipment.empty());
    session.action(Action::Confirm);
    GF_CHECK(session.progression().equipment.contains("weapon"));
    if (session.progression().equipment.contains("weapon")) {
        GF_CHECK_EQ(session.progression().equipment.at("weapon"),
                    std::string("sword"));
    }
    GF_CHECK_EQ(session.player().atk, 13); // base 8 + sword 5
    GF_CHECK_EQ(session.inventory_count("sword"), 1); // still owned
    session.action(Action::Confirm);
    GF_CHECK(session.progression().equipment.empty());
    GF_CHECK_EQ(session.player().atk, 8);

    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
}

// ===========================================================================
// Classes / derived stats / progression screens
// ===========================================================================

GF_TEST(session_class_select_and_derived_stats) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::ClassSelect));
    const std::string class_screen = draw_plain(session);
    GF_CHECK(contains_text(class_screen, "Warrior"));
    GF_CHECK(contains_text(class_screen, "Mage"));

    // Pick the second class (mage) explicitly.
    session.action(Action::Down);
    session.action(Action::Confirm);
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    GF_CHECK_EQ(session.progression().class_id, std::string("mage"));
    GF_CHECK(session.progression().learned_skills.contains("spark"));
    GF_CHECK_EQ(session.progression().skill_points, 2); // 1 + scripted 1
    // Base 40/10/8/4 + mage mp +10, atk -2, starting sword atk +4.
    GF_CHECK_EQ(session.player().max_hp, 40);
    GF_CHECK_EQ(session.player().max_mp, 20);
    GF_CHECK_EQ(session.player().atk, 10);
    // Script equips the armor: def 4 + 2.
    GF_CHECK_EQ(session.player().def, 6);
    GF_CHECK_EQ(session.progression().equipment.at("weapon"),
                std::string("sword"));
    GF_CHECK_EQ(session.progression().equipment.at("armor"),
                std::string("armor"));

    GF_CHECK_EQ(session.party().size(), static_cast<std::size_t>(1));
    if (!session.party().empty()) {
        GF_CHECK_EQ(session.party().front(), std::string("lyra"));
    }
    GF_CHECK(session.profile().achievements.contains("first_steps"));
    GF_CHECK(session.profile().achievements.contains("did_a_thing"));
    GF_CHECK_EQ(session.profile().playthroughs, 1);
    GF_CHECK(session.flags().contains("setup_done"));
    GF_CHECK_EQ(session.inventory_count("armor"), 1);
}

GF_TEST(session_skills_screen_learns_from_tree) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::ClassSelect));
    session.action(Action::Down); // mage
    session.action(Action::Confirm);
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    session.action(Action::Skills);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Skills));
    GF_CHECK(!draw_plain(session).empty());
    GF_CHECK_EQ(session.progression().skill_points, 2);

    // learn_me (first skill) costs one point and is learnable.
    session.action(Action::Confirm);
    GF_CHECK(session.progression().learned_skills.contains("learn_me"));
    GF_CHECK_EQ(session.progression().skill_points, 1);
    // cleave costs the second point.
    session.action(Action::Down);
    session.action(Action::Confirm);
    GF_CHECK(session.progression().learned_skills.contains("cleave"));
    GF_CHECK_EQ(session.progression().skill_points, 0);
    // spark is already known through the mage class.
    session.action(Action::Down);
    session.action(Action::Confirm);
    // advanced requires level 2: rejected, nothing changes.
    session.action(Action::Down);
    session.action(Action::Confirm);
    GF_CHECK(!session.progression().learned_skills.contains("advanced"));
    GF_CHECK_EQ(session.progression().skill_points, 0);

    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
}

GF_TEST(session_progression_script_commands) {
    auto fixture = make_fixture(script_command_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::ClassSelect));
    session.action(Action::Down); // mage first, the script switches to warrior
    session.action(Action::Confirm);
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    GF_CHECK(session.flags().contains("scripted"));
    GF_CHECK_EQ(session.progression().class_id, std::string("warrior"));
    // Class skills are added on set_class; skills from the mage start remain.
    GF_CHECK(session.progression().learned_skills.contains("cleave"));
    GF_CHECK(session.progression().learned_skills.contains("spark"));
    GF_CHECK(session.progression().learned_skills.contains("learn_me"));
    // 1 starting point + 2 scripted - 1 for learn_me.
    GF_CHECK_EQ(session.progression().skill_points, 2);
    // Script: equip sword + armor, then unequip the weapon; only armor remains.
    GF_CHECK_EQ(session.progression().equipment.size(),
                static_cast<std::size_t>(1));
    if (session.progression().equipment.contains("armor")) {
        GF_CHECK_EQ(session.progression().equipment.at("armor"),
                    std::string("armor"));
    }
    GF_CHECK(!session.progression().equipment.contains("weapon"));
    // join lyra then leave lyra: the party is empty again.
    GF_CHECK(session.party().empty());
    // Derived stats: warrior bonus_hp 10, no weapon atk bonus, armor def +2.
    GF_CHECK_EQ(session.player().max_hp, 50);
    GF_CHECK_EQ(session.player().atk, 10);
    GF_CHECK_EQ(session.player().def, 6);
    GF_CHECK_EQ(session.player().max_mp, 10);
}

GF_TEST(session_achievements_screen_is_reachable) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    start_new_game(session);
    GF_CHECK_EQ(session.profile().achievements.size(),
                static_cast<std::size_t>(2));

    session.action(Action::Achievements);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Achievements));
    GF_CHECK(!draw_plain(session).empty());
    session.action(Action::Down);
    session.action(Action::PageDown);
    session.action(Action::Up);
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
}

GF_TEST(session_stats_and_status_screens_from_pause) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    start_new_game(session);
    // Some playtime/steps so the statistics screen has data.
    session.action(Action::Right);
    session.tick(1500);

    // Pause menu order: Resume, Inventory, Skills, Achievements, Stats, Status,
    // Save, Load, Theme, Language, Info, Title.
    open_pause_item(session, 4); // Statistics
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Stats));
    GF_CHECK(!draw_plain(session).empty());
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));

    open_pause_item(session, 5); // Status
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Status));
    GF_CHECK(!draw_plain(session).empty());
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));

    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK(session.profile().steps >= 1);
    GF_CHECK(session.profile().total_playtime_ms > 0);
}

GF_TEST(session_pause_screens_theme_save_load_info) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    start_new_game(session);

    // Save menu is reachable and saving works.
    open_pause_item(session, 6); // Save
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::SaveMenu));
    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));
    gf::game::SaveStore store(fixture->saves.path, "sessionclass");
    GF_CHECK(store.any_save());
    const auto slots = store.slots();
    GF_CHECK(!slots.empty() && slots.front().exists);
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    // Load menu is reachable and loading restores the position.
    session.action(Action::Down); // move south first
    GF_CHECK_EQ(session.player_y(), 2);
    open_pause_item(session, 7); // Load
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::LoadMenu));
    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK_EQ(session.player_y(), 1);

    // Theme toggle from the pause menu.
    const auto before = session.theme();
    open_pause_item(session, 8); // Toggle Theme
    GF_CHECK(session.theme() != before);
    GF_CHECK(session.consume_theme_change());
    session.action(Action::Cancel); // back to explore

    // Scenario info from the pause menu.
    open_pause_item(session, 10);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Info));
    GF_CHECK(!draw_plain(session).empty());
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));

    // Quit to title, then open the title screen's scenario info.
    open_pause_item(session, 11);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Title));
    session.action(Action::Down);
    session.action(Action::Down);
    session.action(Action::Down);
    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Info));
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Title));
}

// ===========================================================================
// Save / load roundtrip (progression, equipment, party, flags)
// ===========================================================================

GF_TEST(session_save_load_roundtrip_preserves_progression) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::ClassSelect));
    session.action(Action::Down); // mage
    session.action(Action::Confirm);
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    // Learn one more skill through the skill screen.
    session.action(Action::Skills);
    session.action(Action::Confirm); // learn_me
    session.action(Action::Cancel);
    GF_CHECK(session.progression().learned_skills.contains("learn_me"));
    GF_CHECK_EQ(session.progression().skill_points, 1);

    // Move, then save slot 1.
    session.action(Action::Right);
    session.action(Action::Right);
    GF_CHECK_EQ(session.player_x(), 3);
    open_pause_item(session, 6);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::SaveMenu));
    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));
    session.action(Action::Cancel);

    // Mutate the live state after saving.
    session.action(Action::Down);
    session.action(Action::Down);
    GF_CHECK_EQ(session.player_y(), 3);

    // Load slot 1 through the load menu.
    open_pause_item(session, 7);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::LoadMenu));
    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    GF_CHECK_EQ(session.player_x(), 3);
    GF_CHECK_EQ(session.player_y(), 1);
    GF_CHECK_EQ(session.progression().class_id, std::string("mage"));
    GF_CHECK(session.progression().learned_skills.contains("spark"));
    GF_CHECK(session.progression().learned_skills.contains("learn_me"));
    GF_CHECK_EQ(session.progression().skill_points, 1);
    GF_CHECK_EQ(session.progression().equipment.at("weapon"),
                std::string("sword"));
    GF_CHECK_EQ(session.progression().equipment.at("armor"),
                std::string("armor"));
    GF_CHECK_EQ(session.party().size(), static_cast<std::size_t>(1));
    GF_CHECK_EQ(session.inventory_count("armor"), 1);
    GF_CHECK_EQ(session.inventory_count("potion"), 1);
    GF_CHECK(session.flags().contains("setup_done"));

    const auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        const auto* progression = snapshot->find("progression");
        GF_CHECK(progression != nullptr && progression->is_object());
        if (progression != nullptr) {
            const auto* cls = progression->find("class");
            GF_CHECK(cls != nullptr && cls->is_string());
            GF_CHECK_EQ(cls->as_string(), std::string_view("mage"));
        }
        const auto* party = snapshot->find("party");
        GF_CHECK(party != nullptr && party->is_array() && party->size() == 1U);
        GF_CHECK(snapshot->find("profile") != nullptr);
    }
}

// ===========================================================================
// Tactical battle integration
// ===========================================================================

GF_TEST(session_battle_win_and_script_continuation) {
    auto fixture = make_fixture(battle_win_files());
    {
        Session session(fixture->config);
        start_new_game(session);
        // The script's `battle` command leaves the session in the battle state.
        GF_CHECK_EQ(static_cast<int>(session.state()),
                    static_cast<int>(SessionState::Battle));
        GF_CHECK(session.battle_active());
        const auto battle_snapshot = gf::json::parse(session.debug_snapshot());
        GF_CHECK(battle_snapshot.has_value());
        if (battle_snapshot) {
            const auto* active = battle_snapshot->find("battle_active");
            GF_CHECK(active != nullptr && active->as_bool(false));
        }
        GF_CHECK(!draw_plain(session).empty());

        // Position the unit during the movement phase (away from the enemy),
        // then let the helper press Confirm (move/skip, Attack, target) until
        // the battle ends. Left is safe whether the party starts far left or
        // right next to the enemy: when the cursor cannot move, Confirm skips
        // the movement phase instead.
        session.action(Action::Left);
        drive_battle(session);

        GF_CHECK(!session.battle_active());
        GF_CHECK_EQ(static_cast<int>(session.state()),
                    static_cast<int>(SessionState::Explore));
        GF_CHECK_EQ(session.last_battle_result(), std::string("win"));
        // Script continuation after the battle ran.
        GF_CHECK(session.flags().contains("battle_done"));
        GF_CHECK(!session.flags().contains("battle_lost"));
        GF_CHECK_EQ(session.player().xp, 10);
        GF_CHECK_EQ(session.player().gold, 7);
        GF_CHECK_EQ(session.player().level, 1);
        GF_CHECK_EQ(session.profile().battles_won, 1);
        GF_CHECK_EQ(session.profile().battles_lost, 0);
        GF_CHECK(session.profile().achievements.contains("first_win"));

        session.action(Action::Right); // a step for the persisted profile
        session.tick(1000);
    }

    // The profile is persisted outside the save slots: a fresh session sees it.
    GF_CHECK(std::filesystem::exists(fixture->saves.path / "profiles" /
                                     "sessionbattle.json"));
    Session resumed(fixture->config);
    GF_CHECK_EQ(static_cast<int>(resumed.state()),
                static_cast<int>(SessionState::Title));
    GF_CHECK_EQ(resumed.profile().playthroughs, 1);
    GF_CHECK_EQ(resumed.profile().battles_won, 1);
    GF_CHECK_EQ(resumed.profile().battles_lost, 0);
    GF_CHECK(resumed.profile().steps >= 1);
    GF_CHECK(resumed.profile().total_playtime_ms > 0);
    GF_CHECK(resumed.profile().achievements.contains("first_win"));
}

GF_TEST(session_battle_defeat_path) {
    auto fixture = make_fixture(battle_defeat_files());
    Session session(fixture->config);
    start_new_game(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Battle));
    GF_CHECK(session.battle_active());

    drive_battle(session);
    GF_CHECK(!session.battle_active());
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    GF_CHECK_EQ(session.last_battle_result(), std::string("defeat"));
    GF_CHECK(session.flags().contains("defeat_seen"));
    GF_CHECK_EQ(session.profile().battles_lost, 1);
    GF_CHECK_EQ(session.profile().deaths, 1);
    GF_CHECK_EQ(session.profile().battles_won, 0);
    // The script heals the player after the defeat, so the game continues.
    GF_CHECK_EQ(session.player().hp, session.player().max_hp);
    GF_CHECK(session.player().hp >= 1);

    const auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        const auto* result = snapshot->find("last_battle_result");
        GF_CHECK(result != nullptr && result->is_string());
        GF_CHECK_EQ(result->as_string(), std::string_view("defeat"));
        GF_CHECK_EQ(snapshot_number(*snapshot, "last_battle_rounds") >= 1, true);
    }
}

// ===========================================================================
// Other screens / snapshot shape
// ===========================================================================

GF_TEST(session_debug_snapshot_parses_on_every_core_screen) {
    auto fixture = make_fixture(class_files());
    Session session(fixture->config);
    // Title.
    auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    // Class selection.
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::ClassSelect));
    snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    session.action(Action::Confirm);
    // Opening dialogue.
    if (session.state() == SessionState::Dialogue) {
        snapshot = gf::json::parse(session.debug_snapshot());
        GF_CHECK(snapshot.has_value());
    }
    finish_opening(session);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));
    session.action(Action::Menu);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Pause));
    session.action(Action::Cancel);
    session.action(Action::Inventory);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Inventory));
    session.action(Action::Confirm); // use the potion
    session.action(Action::Cancel);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Explore));

    snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        GF_CHECK_EQ(snapshot->find("state")->as_string(),
                    std::string_view("explore"));
        const auto* player = snapshot->find("player");
        GF_CHECK(player != nullptr && player->is_object());
        if (player != nullptr) {
            const auto* name = player->find("name");
            GF_CHECK(name != nullptr && name->is_string());
            GF_CHECK_EQ(name->as_string(), std::string_view("Hero"));
        }
        const auto* flags = snapshot->find("flags");
        GF_CHECK(flags != nullptr && flags->is_object());
        GF_CHECK(flags->find("setup_done") != nullptr);
        const auto* inventory = snapshot->find("inventory");
        GF_CHECK(inventory != nullptr && inventory->is_object());
        GF_CHECK(inventory->find("potion") != nullptr);
        GF_CHECK_EQ(snapshot_number(*snapshot, "playtime_ms") >= 0, true);
        GF_CHECK_EQ(snapshot_number(*snapshot, "exec_exit"), -1);
    }
}

GF_TEST(session_ending_screen_returns_to_title) {
    auto fixture = make_fixture(ending_files());
    Session session(fixture->config);
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Dialogue));
    session.action(Action::Confirm); // finish the line -> end_game
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Ending));
    GF_CHECK(!session.script_active());
    GF_CHECK(!draw_plain(session).empty());

    const auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        const auto* ending = snapshot->find("ending");
        GF_CHECK(ending != nullptr && ending->is_string());
        GF_CHECK_EQ(ending->as_string(), std::string_view("The End."));
    }
    GF_CHECK_EQ(session.profile().playthroughs, 1);

    session.action(Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(SessionState::Title));
    GF_CHECK(!session.quit_requested());
}

GF_TEST(session_theme_toggle_and_music_commands) {
    auto fixture = make_fixture(explore_files());
    Session session(fixture->config);
    start_new_game(session);
    const auto before = session.theme();
    session.action(Action::ToggleTheme);
    GF_CHECK(session.theme() != before);
    GF_CHECK(session.consume_theme_change());
    GF_CHECK(!session.consume_theme_change());
    session.set_theme(gf::Theme::Dark);
    GF_CHECK_EQ(static_cast<int>(session.theme()),
                static_cast<int>(gf::Theme::Dark));
    // The fixture has no music, so a pending stop command is queued.
    const auto command = session.take_music_command();
    GF_CHECK(command.has_value());
    if (command) {
        GF_CHECK_EQ(static_cast<int>(command->kind),
                    static_cast<int>(gf::game::MusicCommand::Kind::Stop));
    }
}
