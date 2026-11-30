// Tests for persistent profiles, derived stats, skill tree and achievements.
//
// The scenario content model is constructed directly (Manifest + structs); the
// tests link only profile.cpp + core/json.cpp, never content.cpp.
#include "framework.hpp"

#include "core/json.hpp"
#include "game/profile.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

using namespace gf;
using game::AchievementDef;
using game::ActorDef;
using game::ClassDef;
using game::DerivedStats;
using game::ItemDef;
using game::ItemKind;
using game::Manifest;
using game::PlayerDef;
using game::ProfileData;
using game::ProfileStore;
using game::ProgressionState;
using game::SkillDef;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Unique directory under the system temp dir; removed on scope exit.
struct TempDir {
    std::filesystem::path path;

    TempDir() {
        static std::atomic<std::uint64_t> counter{0};
        const auto stamp =
            std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path() /
               std::format("glyphforge_profile_test_{}_{}", stamp,
                           ++counter);
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

void write_text(const std::filesystem::path& path, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        gftest::fail(__FILE__, __LINE__,
                     "cannot write " + path.string());
    }
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    output.flush();
    if (!output) {
        gftest::fail(__FILE__, __LINE__,
                     "cannot flush " + path.string());
    }
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        gftest::fail(__FILE__, __LINE__,
                     "cannot read " + path.string());
    }
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

void require_saved(const std::expected<void, std::string>& result) {
    if (!result) {
        gftest::fail(__FILE__, __LINE__,
                     "save failed: " + result.error());
    }
}

SkillDef make_skill(std::string id, std::string name, SkillDef::Kind kind) {
    SkillDef skill;
    skill.id = std::move(id);
    skill.name = std::move(name);
    skill.kind = kind;
    return skill;
}

ItemDef make_item(std::string id, std::string name, ItemKind kind) {
    ItemDef item;
    item.id = std::move(id);
    item.name = std::move(name);
    item.kind = kind;
    return item;
}

// A small but complete scenario content model used by most tests.
//
// Player base: 40 hp, 10 mp, 6 atk, 3 def, 5 speed.
// Warrior: +15 hp +2 mp +4 atk +3 def +1 speed; growth 8/4/2/1/1, move 4,
// range 1.
// Mage:    +0 hp +20 mp +1 atk; growth 4/6/1/1/0; move 3 range 2.
Manifest make_manifest() {
    Manifest manifest;
    manifest.id = "testland";
    manifest.title = "Testland";

    manifest.player.name = "Hero";
    manifest.player.hp = 40;
    manifest.player.mp = 10;
    manifest.player.atk = 6;
    manifest.player.def = 3;
    manifest.player.speed = 5;

    // Items: an equipment item per slot (with bonuses and granted skills), a
    // consumed item and a couple of edge cases.
    ItemDef potion = make_item("potion", "Potion", ItemKind::Heal);
    potion.amount = 20;

    ItemDef sword = make_item("sword", "Sword", ItemKind::Weapon);
    sword.bonus_atk = 3;

    ItemDef plate = make_item("plate", "Plate", ItemKind::Armor);
    plate.bonus_hp = 10;
    plate.bonus_def = 4;
    plate.skills = {"cleave"};

    ItemDef amulet = make_item("amulet", "Amulet", ItemKind::Accessory);
    amulet.bonus_mp = 5;
    amulet.bonus_speed = 2;
    amulet.skills = {"meditate"};

    ItemDef broken_charm =
        make_item("broken_charm", "Broken Charm", ItemKind::Accessory);
    broken_charm.skills = {"skill_that_does_not_exist"};

    manifest.items = {potion, sword, plate, amulet, broken_charm};

    // Skills: a short active tree, passives, and a free starter skill.
    SkillDef slash = make_skill("slash", "Slash", SkillDef::Kind::Active);
    slash.cost = 1;

    SkillDef cleave = make_skill("cleave", "Cleave", SkillDef::Kind::Active);
    cleave.level = 2;
    cleave.cost = 2;
    cleave.prerequisites = {"slash"};

    SkillDef whirlwind =
        make_skill("whirlwind", "Whirlwind", SkillDef::Kind::Active);
    whirlwind.level = 5;
    whirlwind.cost = 3;
    whirlwind.prerequisites = {"cleave"};

    SkillDef meditate =
        make_skill("meditate", "Meditate", SkillDef::Kind::Passive);
    meditate.bonus_mp = 8;
    meditate.bonus_def = 1;

    SkillDef toughness =
        make_skill("toughness", "Toughness", SkillDef::Kind::Passive);
    toughness.bonus_hp = 12;
    toughness.bonus_atk = 2;

    SkillDef focus = make_skill("focus", "Focus", SkillDef::Kind::Passive);
    focus.bonus_speed = 1;
    focus.bonus_mp = 3;

    SkillDef basic = make_skill("basic", "Basic", SkillDef::Kind::Active);
    basic.cost = 0; // defensive: zero-cost skills stay learnable at 0 points

    manifest.skills = {slash,   cleave,    whirlwind, meditate,
                       toughness, focus,   basic};

    // Classes.
    ClassDef warrior;
    warrior.id = "warrior";
    warrior.name = "Warrior";
    warrior.bonus_hp = 15;
    warrior.bonus_mp = 2;
    warrior.bonus_atk = 4;
    warrior.bonus_def = 3;
    warrior.bonus_speed = 1;
    warrior.growth_hp = 8;
    warrior.growth_mp = 4;
    warrior.growth_atk = 2;
    warrior.growth_def = 1;
    warrior.growth_speed = 1;
    warrior.move = 4;
    warrior.range = 1;
    warrior.skills = {"slash"};

    ClassDef mage;
    mage.id = "mage";
    mage.name = "Mage";
    mage.bonus_mp = 20;
    mage.bonus_atk = 1;
    mage.bonus_speed = 2;
    mage.growth_hp = 4;
    mage.growth_mp = 6;
    mage.growth_atk = 1;
    mage.growth_def = 1;
    mage.growth_speed = 0;
    mage.move = 3;
    mage.range = 2;
    mage.skills = {"meditate"};

    manifest.classes = {warrior, mage};

    // Achievement tree: first_win -> five_wins -> ten_wins, plus a second root.
    AchievementDef first_win;
    first_win.id = "first_win";
    first_win.name = "First Blood";

    AchievementDef five_wins;
    five_wins.id = "five_wins";
    five_wins.name = "Seasoned";
    five_wins.parent = "first_win";

    AchievementDef ten_wins;
    ten_wins.id = "ten_wins";
    ten_wins.name = "Veteran";
    ten_wins.parent = "five_wins";

    AchievementDef explorer;
    explorer.id = "explorer";
    explorer.name = "Explorer";

    manifest.achievements = {first_win, five_wins, ten_wins, explorer};

    ActorDef lyra;
    lyra.id = "lyra";
    lyra.name = "Lyra";
    lyra.class_id = "mage";
    lyra.level = 1;
    lyra.hp = 25;
    lyra.mp = 10;
    lyra.atk = 4;
    lyra.def = 2;
    lyra.speed = 6;
    lyra.skills = {"meditate"};
    manifest.actors = {lyra};

    return manifest;
}

// Convenience: build the fully equipped + passive progression used by the
// derived-stat math test.
ProgressionState fully_equipped_progression() {
    ProgressionState progression;
    progression.class_id = "warrior";
    progression.skill_points = 4;
    progression.learned_skills = {"focus", "meditate", "slash", "toughness"};
    progression.equipment = {
        {"accessory", "amulet"},
        {"armor", "plate"},
        {"weapon", "sword"},
    };
    return progression;
}

// ---------------------------------------------------------------------------
// ProfileStore: path, defaults, roundtrip and robust I/O
// ---------------------------------------------------------------------------

GF_TEST(profile_path_layout) {
    TempDir temp;
    const ProfileStore store(temp.path, "emberfall");
    GF_CHECK_EQ(store.path(), temp.path / "profiles" / "emberfall.json");
    // An empty game id falls back to a stable file name (no hidden ".json").
    const ProfileStore fallback(temp.path, "");
    GF_CHECK_EQ(fallback.path(), temp.path / "profiles" / "unknown.json");
}

GF_TEST(profile_load_missing_uses_defaults) {
    TempDir temp;
    const ProfileStore store(temp.path, "fresh");
    const ProfileData data = store.load();
    GF_CHECK_EQ(data.playthroughs, 0);
    GF_CHECK_EQ(data.total_playtime_ms, std::int64_t{0});
    GF_CHECK_EQ(data.steps, 0);
    GF_CHECK_EQ(data.battles_won, 0);
    GF_CHECK_EQ(data.battles_lost, 0);
    GF_CHECK_EQ(data.battles_fled, 0);
    GF_CHECK_EQ(data.items_used, 0);
    GF_CHECK_EQ(data.deaths, 0);
    GF_CHECK(data.achievements.empty());
    // Loading must not create the profile directory as a side effect.
    GF_CHECK(!std::filesystem::exists(temp.path / "profiles"));
}

GF_TEST(profile_save_load_roundtrip) {
    TempDir temp;
    const ProfileStore store(temp.path, "roundtrip");
    ProfileData data;
    data.playthroughs = 3;
    data.total_playtime_ms = 1234567890123;
    data.steps = 4242;
    data.battles_won = 7;
    data.battles_lost = 2;
    data.battles_fled = 1;
    data.items_used = 9;
    data.deaths = 4;
    data.achievements = {"explorer", "first_win", "ten_wins"};
    require_saved(store.save(data));

    GF_CHECK(std::filesystem::is_regular_file(store.path()));
    // The temp file used for the atomic replace must be gone.
    GF_CHECK(!std::filesystem::exists(store.path().string() + ".tmp"));
    GF_CHECK(read_text(store.path()).find("\"playthroughs\"") !=
             std::string::npos);

    const ProfileData loaded = store.load();
    GF_CHECK_EQ(loaded.playthroughs, 3);
    GF_CHECK_EQ(loaded.total_playtime_ms, std::int64_t{1234567890123});
    GF_CHECK_EQ(loaded.steps, 4242);
    GF_CHECK_EQ(loaded.battles_won, 7);
    GF_CHECK_EQ(loaded.battles_lost, 2);
    GF_CHECK_EQ(loaded.battles_fled, 1);
    GF_CHECK_EQ(loaded.items_used, 9);
    GF_CHECK_EQ(loaded.deaths, 4);
    GF_CHECK_EQ(loaded.achievements.size(), std::size_t{3});
    GF_CHECK(loaded.achievements.contains("explorer"));
    GF_CHECK(loaded.achievements.contains("first_win"));
    GF_CHECK(loaded.achievements.contains("ten_wins"));
}

GF_TEST(profile_save_writes_all_fields) {
    TempDir temp;
    const ProfileStore store(temp.path, "fields");
    ProfileData data;
    data.playthroughs = 1;
    data.total_playtime_ms = 987654321;
    data.steps = 11;
    data.battles_won = 2;
    data.battles_lost = 3;
    data.battles_fled = 4;
    data.items_used = 5;
    data.deaths = 6;
    data.achievements = {"b", "a"};
    require_saved(store.save(data));

    const auto parsed = json::parse_file(store.path());
    GF_CHECK(parsed.has_value());
    if (!parsed || !parsed->is_object()) {
        gftest::fail(__FILE__, __LINE__, "saved profile is not a JSON object");
    }
    const auto int_field = [&parsed](std::string_view key) {
        const json::Value* value = parsed->find(key);
        if (value == nullptr || !value->is_number()) {
            return std::int64_t{-999999};
        }
        return value->as_int(-999999);
    };
    GF_CHECK_EQ(int_field("playthroughs"), std::int64_t{1});
    GF_CHECK_EQ(int_field("total_playtime_ms"), std::int64_t{987654321});
    GF_CHECK_EQ(int_field("steps"), std::int64_t{11});
    GF_CHECK_EQ(int_field("battles_won"), std::int64_t{2});
    GF_CHECK_EQ(int_field("battles_lost"), std::int64_t{3});
    GF_CHECK_EQ(int_field("battles_fled"), std::int64_t{4});
    GF_CHECK_EQ(int_field("items_used"), std::int64_t{5});
    GF_CHECK_EQ(int_field("deaths"), std::int64_t{6});
    const json::Value* achievements = parsed->find("achievements");
    GF_CHECK(achievements != nullptr && achievements->is_array());
    if (achievements != nullptr && achievements->is_array()) {
        GF_CHECK_EQ(achievements->size(), std::size_t{2});
        // std::set iteration order: lexicographic.
        GF_CHECK_EQ(std::string((*achievements)[0].as_string()), "a");
        GF_CHECK_EQ(std::string((*achievements)[1].as_string()), "b");
    }
}

GF_TEST(profile_save_creates_directories) {
    TempDir temp;
    const std::filesystem::path saves = temp.path / "nested" / "saves";
    const ProfileStore store(saves, "deep_game");
    require_saved(store.save(ProfileData{}));
    GF_CHECK(std::filesystem::is_directory(saves / "profiles"));
    GF_CHECK(std::filesystem::is_regular_file(store.path()));
}

GF_TEST(profile_save_replaces_existing_file) {
    TempDir temp;
    const ProfileStore store(temp.path, "replace");
    ProfileData first;
    first.playthroughs = 1;
    first.steps = 10;
    require_saved(store.save(first));

    ProfileData second;
    second.playthroughs = 2;
    second.steps = 20;
    require_saved(store.save(second));

    const ProfileData loaded = store.load();
    GF_CHECK_EQ(loaded.playthroughs, 2);
    GF_CHECK_EQ(loaded.steps, 20);
    GF_CHECK(!std::filesystem::exists(store.path().string() + ".tmp"));
}

GF_TEST(profile_load_corrupt_file_uses_defaults) {
    TempDir temp;
    const ProfileStore store(temp.path, "corrupt");
    write_text(store.path(), "{ this is not json");
    GF_CHECK_EQ(store.load().playthroughs, 0);
    GF_CHECK(store.load().achievements.empty());

    write_text(store.path(), "");
    GF_CHECK_EQ(store.load().steps, 0);

    write_text(store.path(), "[1, 2, 3]"); // valid JSON, wrong shape
    GF_CHECK_EQ(store.load().battles_won, 0);

    write_text(store.path(), "\"just a string\"");
    GF_CHECK_EQ(store.load().items_used, 0);
}

GF_TEST(profile_load_ignores_unknown_and_bad_fields) {
    TempDir temp;
    const ProfileStore store(temp.path, "unknown");
    write_text(store.path(),
               "{\n"
               "  \"playthroughs\": 2,\n"
               "  \"total_playtime_ms\": 5000,\n"
               "  \"steps\": -9,\n"
               "  \"battles_won\": \"seven\",\n"
               "  \"battles_lost\": 3.5,\n"
               "  \"battles_fled\": 9,\n"
               "  \"items_used\": 4,\n"
               "  \"deaths\": 0,\n"
               "  \"achievements\": [\"a\", 3, \"\", \"b\", \"a\", null],\n"
               "  \"future_field\": {\"nested\": [true, null]},\n"
               "  \"format\": 99\n"
               "}\n");
    const ProfileData data = store.load();
    GF_CHECK_EQ(data.playthroughs, 2);
    GF_CHECK_EQ(data.total_playtime_ms, std::int64_t{5000});
    GF_CHECK_EQ(data.steps, 0);        // negative -> default
    GF_CHECK_EQ(data.battles_won, 0);  // wrong type -> default
    GF_CHECK_EQ(data.battles_lost, 0); // non-integer number -> default
    GF_CHECK_EQ(data.battles_fled, 9);
    GF_CHECK_EQ(data.items_used, 4);
    GF_CHECK_EQ(data.deaths, 0);
    GF_CHECK_EQ(data.achievements.size(), std::size_t{2});
    GF_CHECK(data.achievements.contains("a"));
    GF_CHECK(data.achievements.contains("b"));
}

GF_TEST(profile_load_achievements_wrong_type) {
    TempDir temp;
    const ProfileStore store(temp.path, "bad_achievements");
    write_text(store.path(),
               "{\"playthroughs\": 1, \"achievements\": \"first_win\"}");
    const ProfileData data = store.load();
    GF_CHECK_EQ(data.playthroughs, 1);
    GF_CHECK(data.achievements.empty());
}

GF_TEST(profile_save_errors_are_reported) {
    TempDir temp;
    // A regular file where the profile directory should be makes
    // create_directories fail; save() must report it instead of crashing.
    write_text(temp.path / "profiles", "not a directory");
    const ProfileStore store(temp.path, "blocked");
    const auto result = store.save(ProfileData{});
    GF_CHECK(!result.has_value());
    if (result) {
        gftest::fail(__FILE__, __LINE__, "expected save to fail");
    }
    GF_CHECK(!result.error().empty());
}

GF_TEST(profile_can_overwrite_corrupt_file) {
    TempDir temp;
    const ProfileStore store(temp.path, "recover");
    write_text(store.path(), "{ corrupt");
    ProfileData data;
    data.playthroughs = 5;
    require_saved(store.save(data));
    GF_CHECK_EQ(store.load().playthroughs, 5);
}

// ---------------------------------------------------------------------------
// Class lookup helpers
// ---------------------------------------------------------------------------

GF_TEST(class_lookup_and_display_name) {
    const Manifest manifest = make_manifest();
    const ClassDef* warrior = game::find_effective_class(manifest, "warrior");
    GF_CHECK(warrior != nullptr);
    if (warrior != nullptr) {
        GF_CHECK_EQ(warrior->name, "Warrior");
        GF_CHECK(warrior == &manifest.classes[0]);
    }
    GF_CHECK(game::find_effective_class(manifest, "mage") != nullptr);
    GF_CHECK(game::find_effective_class(manifest, "") == nullptr);
    GF_CHECK(game::find_effective_class(manifest, "unknown") == nullptr);

    GF_CHECK_EQ(game::class_display_name(manifest, "warrior"), "Warrior");
    GF_CHECK_EQ(game::class_display_name(manifest, "mage"), "Mage");
    GF_CHECK_EQ(game::class_display_name(manifest, ""), "Wanderer");
    GF_CHECK_EQ(game::class_display_name(manifest, "unknown"), "Wanderer");

    // A class with an empty display name also falls back.
    Manifest unnamed = make_manifest();
    unnamed.classes[0].name.clear();
    GF_CHECK_EQ(game::class_display_name(unnamed, "warrior"), "Wanderer");
}

// ---------------------------------------------------------------------------
// Derived player stats
// ---------------------------------------------------------------------------

GF_TEST(derived_player_base_stats_without_class) {
    const Manifest manifest = make_manifest();
    const ProgressionState progression; // empty => builtin wanderer
    const DerivedStats stats =
        game::derive_player_stats(manifest, manifest.player, progression, 1);
    GF_CHECK_EQ(stats.max_hp, 40);
    GF_CHECK_EQ(stats.max_mp, 10);
    GF_CHECK_EQ(stats.atk, 6);
    GF_CHECK_EQ(stats.def, 3);
    GF_CHECK_EQ(stats.speed, 5);
    GF_CHECK_EQ(stats.move, 3); // builtin wanderer default
    GF_CHECK_EQ(stats.range, 1);
}

GF_TEST(derived_player_class_bonuses_and_growth) {
    const Manifest manifest = make_manifest();
    ProgressionState progression;
    progression.class_id = "warrior";

    const DerivedStats level_one =
        game::derive_player_stats(manifest, manifest.player, progression, 1);
    GF_CHECK_EQ(level_one.max_hp, 55); // 40 + 15
    GF_CHECK_EQ(level_one.max_mp, 12); // 10 + 2
    GF_CHECK_EQ(level_one.atk, 10);    // 6 + 4
    GF_CHECK_EQ(level_one.def, 6);     // 3 + 3
    GF_CHECK_EQ(level_one.speed, 6);   // 5 + 1
    GF_CHECK_EQ(level_one.move, 4);
    GF_CHECK_EQ(level_one.range, 1);

    // Level 3 applies two growth steps: 8/4/2/1/1 per level.
    const DerivedStats level_three =
        game::derive_player_stats(manifest, manifest.player, progression, 3);
    GF_CHECK_EQ(level_three.max_hp, 71); // 55 + 16
    GF_CHECK_EQ(level_three.max_mp, 20); // 12 + 8
    GF_CHECK_EQ(level_three.atk, 14);    // 10 + 4
    GF_CHECK_EQ(level_three.def, 8);     // 6 + 2
    GF_CHECK_EQ(level_three.speed, 8);   // 6 + 2
    GF_CHECK_EQ(level_three.move, 4);
    GF_CHECK_EQ(level_three.range, 1);
}

GF_TEST(derived_player_equipment_and_passive_bonuses) {
    const Manifest manifest = make_manifest();
    const ProgressionState progression = fully_equipped_progression();
    const DerivedStats stats =
        game::derive_player_stats(manifest, manifest.player, progression, 3);
    // 40 hp + 15 class + 16 growth + 10 plate + 12 toughness
    GF_CHECK_EQ(stats.max_hp, 93);
    // 10 mp + 2 class + 8 growth + 5 amulet + 8 meditate + 3 focus
    GF_CHECK_EQ(stats.max_mp, 36);
    // 6 atk + 4 class + 4 growth + 3 sword + 2 toughness
    GF_CHECK_EQ(stats.atk, 19);
    // 3 def + 3 class + 2 growth + 4 plate + 1 meditate
    GF_CHECK_EQ(stats.def, 13);
    // 5 speed + 1 class + 2 growth + 2 amulet + 1 focus
    GF_CHECK_EQ(stats.speed, 11);
    GF_CHECK_EQ(stats.move, 4);
    GF_CHECK_EQ(stats.range, 1);
}

GF_TEST(derived_player_active_skills_contribute_nothing) {
    const Manifest manifest = make_manifest();
    ProgressionState progression;
    progression.class_id = "warrior";
    progression.learned_skills = {"slash", "cleave", "whirlwind"};
    const DerivedStats stats =
        game::derive_player_stats(manifest, manifest.player, progression, 3);
    GF_CHECK_EQ(stats.max_hp, 71);
    GF_CHECK_EQ(stats.max_mp, 20);
    GF_CHECK_EQ(stats.atk, 14);
    GF_CHECK_EQ(stats.def, 8);
    GF_CHECK_EQ(stats.speed, 8);
}

GF_TEST(derived_player_equipment_edges_are_ignored) {
    const Manifest manifest = make_manifest();
    ProgressionState progression;
    progression.equipment = {
        {"weapon", "potion"},     // not equipment -> ignored
        {"armor", "missing"},     // unknown item -> ignored
        {"accessory", "amulet"},  // +5 mp, +2 speed
    };
    const DerivedStats stats =
        game::derive_player_stats(manifest, manifest.player, progression, 1);
    GF_CHECK_EQ(stats.max_hp, 40);
    GF_CHECK_EQ(stats.max_mp, 15);
    GF_CHECK_EQ(stats.atk, 6);
    GF_CHECK_EQ(stats.def, 3);
    GF_CHECK_EQ(stats.speed, 7);

    // The same item id in two slots is only counted once.
    ProgressionState duplicated;
    duplicated.equipment = {{"weapon", "sword"}, {"armor", "sword"}};
    const DerivedStats once =
        game::derive_player_stats(manifest, manifest.player, duplicated, 1);
    GF_CHECK_EQ(once.atk, 9); // 6 + 3, not 12
}

GF_TEST(derived_player_class_fallbacks) {
    Manifest manifest = make_manifest();

    // Progression class overrides the manifest's initial class.
    PlayerDef player = manifest.player;
    player.class_id = "mage";
    ProgressionState progression;
    progression.class_id = "warrior";
    const DerivedStats warrior =
        game::derive_player_stats(manifest, player, progression, 1);
    GF_CHECK_EQ(warrior.max_hp, 55);
    GF_CHECK_EQ(warrior.move, 4);

    // Empty progression class falls back to the player's starting class.
    const ProgressionState empty;
    const DerivedStats mage =
        game::derive_player_stats(manifest, player, empty, 1);
    GF_CHECK_EQ(mage.max_hp, 40);
    GF_CHECK_EQ(mage.max_mp, 30); // 10 + 20
    GF_CHECK_EQ(mage.atk, 7);     // 6 + 1
    GF_CHECK_EQ(mage.speed, 7);   // 5 + 2
    GF_CHECK_EQ(mage.move, 3);
    GF_CHECK_EQ(mage.range, 2);

    // Unknown progression class id => builtin wanderer growth/bonuses.
    progression.class_id = "does_not_exist";
    const DerivedStats builtin =
        game::derive_player_stats(manifest, player, progression, 2);
    GF_CHECK_EQ(builtin.max_hp, 48); // 40 + 1 * 8
    GF_CHECK_EQ(builtin.max_mp, 14); // 10 + 1 * 4
    GF_CHECK_EQ(builtin.atk, 8);     // 6 + 1 * 2
    GF_CHECK_EQ(builtin.def, 4);     // 3 + 1 * 1
    GF_CHECK_EQ(builtin.speed, 5);   // no builtin growth
    GF_CHECK_EQ(builtin.move, 3);
    GF_CHECK_EQ(builtin.range, 1);
}

GF_TEST(derived_player_bounds_are_clamped) {
    Manifest manifest = make_manifest();
    ClassDef cursed;
    cursed.id = "cursed";
    cursed.name = "Cursed";
    cursed.bonus_hp = -999;
    cursed.bonus_mp = -999;
    cursed.bonus_atk = -999;
    cursed.bonus_def = -999;
    cursed.bonus_speed = -999;
    cursed.growth_hp = 0;
    cursed.growth_mp = 0;
    cursed.growth_atk = 0;
    cursed.growth_def = 0;
    cursed.growth_speed = 0;
    cursed.move = 0;
    cursed.range = 0;
    manifest.classes.push_back(cursed);

    PlayerDef player = manifest.player;
    player.hp = 10;
    player.mp = 5;
    player.atk = 3;
    player.def = 2;
    player.speed = 1;
    ProgressionState progression;
    progression.class_id = "cursed";

    const DerivedStats stats =
        game::derive_player_stats(manifest, player, progression, 0);
    GF_CHECK_EQ(stats.max_hp, 1);  // clamped from -989
    GF_CHECK_EQ(stats.max_mp, 0);  // clamped from -994
    GF_CHECK_EQ(stats.atk, 0);
    GF_CHECK_EQ(stats.def, 0);
    GF_CHECK_EQ(stats.speed, 0);
    GF_CHECK_EQ(stats.move, 0);
    GF_CHECK_EQ(stats.range, 1); // range always >= 1
}

// ---------------------------------------------------------------------------
// Derived actor stats
// ---------------------------------------------------------------------------

GF_TEST(derived_actor_base_stats_without_class) {
    const Manifest manifest = make_manifest();
    ActorDef actor = manifest.actors[0];
    actor.class_id.clear();
    const DerivedStats stats = game::derive_actor_stats(manifest, actor, 1);
    GF_CHECK_EQ(stats.max_hp, 25);
    GF_CHECK_EQ(stats.max_mp, 10);
    GF_CHECK_EQ(stats.atk, 4);
    GF_CHECK_EQ(stats.def, 2);
    GF_CHECK_EQ(stats.speed, 6);
    GF_CHECK_EQ(stats.move, 3);
    GF_CHECK_EQ(stats.range, 1);
}

GF_TEST(derived_actor_class_bonuses_and_growth) {
    const Manifest manifest = make_manifest();
    const DerivedStats stats =
        game::derive_actor_stats(manifest, manifest.actors[0], 3);
    // mage growth 4/6/1/1/0 over two steps + bonuses 0/20/1/0/2
    GF_CHECK_EQ(stats.max_hp, 33); // 25 + 8
    GF_CHECK_EQ(stats.max_mp, 42); // 10 + 20 + 12
    GF_CHECK_EQ(stats.atk, 7);     // 4 + 1 + 2
    GF_CHECK_EQ(stats.def, 4);     // 2 + 0 + 2
    GF_CHECK_EQ(stats.speed, 8);   // 6 + 2
    GF_CHECK_EQ(stats.move, 3);
    GF_CHECK_EQ(stats.range, 2);

    // Unknown class falls back to builtin defaults.
    ActorDef lonely = manifest.actors[0];
    lonely.class_id = "nope";
    const DerivedStats builtin = game::derive_actor_stats(manifest, lonely, 2);
    GF_CHECK_EQ(builtin.max_hp, 33); // 25 + 1 * 8
    GF_CHECK_EQ(builtin.max_mp, 14); // 10 + 1 * 4
    GF_CHECK_EQ(builtin.atk, 6);     // 4 + 1 * 2
    GF_CHECK_EQ(builtin.def, 3);     // 2 + 1 * 1
    GF_CHECK_EQ(builtin.speed, 6);
    GF_CHECK_EQ(builtin.move, 3);
    GF_CHECK_EQ(builtin.range, 1);

    // Defensive clamps: hp >= 1, mp/atk/def/speed >= 0, range >= 1.
    ActorDef fragile = manifest.actors[0];
    fragile.class_id.clear();
    fragile.hp = 0;
    fragile.mp = 0;
    fragile.atk = 0;
    fragile.def = 0;
    fragile.speed = 0;
    const DerivedStats clamped =
        game::derive_actor_stats(manifest, fragile, 1);
    GF_CHECK_EQ(clamped.max_hp, 1);
    GF_CHECK_EQ(clamped.max_mp, 0);
    GF_CHECK_EQ(clamped.atk, 0);
    GF_CHECK_EQ(clamped.def, 0);
    GF_CHECK_EQ(clamped.speed, 0);
    GF_CHECK_EQ(clamped.range, 1);
}

// ---------------------------------------------------------------------------
// Skill tree: can_learn_skill / learn_skill
// ---------------------------------------------------------------------------

GF_TEST(skill_can_learn_success) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.skill_points = 2;
    std::string reason;
    GF_CHECK(game::can_learn_skill(manifest, state, "slash", 1, &reason));
    GF_CHECK(reason.empty());
    GF_CHECK(game::can_learn_skill(manifest, state, "slash", 1, nullptr));
}

GF_TEST(skill_can_learn_failures) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.skill_points = 5;
    std::string reason;

    // Unknown skill.
    GF_CHECK(!game::can_learn_skill(manifest, state, "no_such_skill", 9,
                                    &reason));
    GF_CHECK(reason.find("unknown") != std::string::npos);

    // Already learned.
    state.learned_skills = {"slash"};
    GF_CHECK(!game::can_learn_skill(manifest, state, "slash", 9, &reason));
    GF_CHECK(reason.find("already") != std::string::npos);

    // Missing prerequisite (cleave requires slash, state has only slash here:
    // remove it first).
    state.learned_skills.clear();
    GF_CHECK(!game::can_learn_skill(manifest, state, "cleave", 9, &reason));
    GF_CHECK(reason.find("requires") != std::string::npos);
    GF_CHECK(reason.find("slash") != std::string::npos);

    // Level requirement.
    state.learned_skills = {"slash"};
    GF_CHECK(!game::can_learn_skill(manifest, state, "cleave", 1, &reason));
    GF_CHECK(reason.find("level") != std::string::npos);

    // Skill points requirement.
    state.skill_points = 1;
    GF_CHECK(!game::can_learn_skill(manifest, state, "cleave", 2, &reason));
    GF_CHECK(reason.find("point") != std::string::npos);

    // Transitive prerequisite: whirlwind needs cleave.
    state.skill_points = 10;
    GF_CHECK(!game::can_learn_skill(manifest, state, "whirlwind", 9, &reason));
    GF_CHECK(reason.find("cleave") != std::string::npos);
}

GF_TEST(skill_learn_success_and_state_changes) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.skill_points = 5;
    std::string error;
    GF_CHECK(game::learn_skill(manifest, state, "slash", 1, &error));
    GF_CHECK(error.empty());
    GF_CHECK_EQ(state.skill_points, 4);
    GF_CHECK(state.learned_skills.contains("slash"));

    // cleave needs level 2 and 2 points.
    GF_CHECK(game::learn_skill(manifest, state, "cleave", 2, &error));
    GF_CHECK_EQ(state.skill_points, 2);
    GF_CHECK(state.learned_skills.contains("cleave"));
    GF_CHECK_EQ(state.learned_skills.size(), std::size_t{2});

    // Second learn of the same skill fails without side effects.
    GF_CHECK(!game::learn_skill(manifest, state, "cleave", 9, &error));
    GF_CHECK(error.find("already") != std::string::npos);
    GF_CHECK_EQ(state.skill_points, 2);
    GF_CHECK_EQ(state.learned_skills.size(), std::size_t{2});
}

GF_TEST(skill_learn_failure_leaves_state_unchanged) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.skill_points = 1;
    std::string error;
    // Level too low.
    GF_CHECK(!game::learn_skill(manifest, state, "cleave", 1, &error));
    GF_CHECK(!error.empty());
    GF_CHECK_EQ(state.skill_points, 1);
    GF_CHECK(state.learned_skills.empty());

    // Not enough points.
    state.learned_skills = {"slash"};
    GF_CHECK(!game::learn_skill(manifest, state, "cleave", 2, &error));
    GF_CHECK(error.find("point") != std::string::npos);
    GF_CHECK_EQ(state.skill_points, 1);
    GF_CHECK_EQ(state.learned_skills.size(), std::size_t{1});

    // Unknown skill.
    GF_CHECK(!game::learn_skill(manifest, state, "missing", 9, &error));
    GF_CHECK(error.find("unknown") != std::string::npos);
    GF_CHECK_EQ(state.skill_points, 1);
}

GF_TEST(skill_zero_cost_can_be_learned_without_points) {
    const Manifest manifest = make_manifest();
    ProgressionState state; // 0 skill points
    std::string error;
    GF_CHECK(game::learn_skill(manifest, state, "basic", 1, &error));
    GF_CHECK(error.empty());
    GF_CHECK_EQ(state.skill_points, 0);
    GF_CHECK(state.learned_skills.contains("basic"));
}

GF_TEST(skill_reason_pointer_optional) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    // Null reason/error pointers must be safe on both paths.
    GF_CHECK(!game::can_learn_skill(manifest, state, "missing", 1, nullptr));
    GF_CHECK(!game::learn_skill(manifest, state, "missing", 1, nullptr));
    state.skill_points = 1;
    GF_CHECK(game::learn_skill(manifest, state, "slash", 1, nullptr));
}

// ---------------------------------------------------------------------------
// Skill tree: known_skills / equipment_skills
// ---------------------------------------------------------------------------

GF_TEST(skill_known_skills_order_and_dedup) {
    const Manifest manifest = make_manifest();
    // Learned order is the std::set (lexicographic) order; equipment skills are
    // appended after the learned ones and de-duplicated.
    ProgressionState state;
    state.learned_skills = {"focus", "meditate"};
    state.equipment = {
        {"accessory", "amulet"}, // grants meditate (already learned)
        {"armor", "plate"},      // grants cleave (new)
        {"weapon", "sword"},     // grants nothing
    };
    const auto skills = game::known_skills(manifest, state);
    GF_CHECK_EQ(skills.size(), std::size_t{3});
    if (skills.size() == 3) {
        GF_CHECK_EQ(skills[0]->id, "focus");
        GF_CHECK_EQ(skills[1]->id, "meditate");
        GF_CHECK_EQ(skills[2]->id, "cleave");
    }
}

GF_TEST(skill_equipment_skills) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.learned_skills = {"slash"};
    state.equipment = {
        {"accessory", "amulet"}, // meditate
        {"armor", "plate"},      // cleave
        {"weapon", "sword"},     // no skills
    };
    const auto skills = game::equipment_skills(manifest, state);
    GF_CHECK_EQ(skills.size(), std::size_t{2});
    if (skills.size() == 2) {
        // std::map iteration order: accessory before armor.
        GF_CHECK_EQ(skills[0]->id, "meditate");
        GF_CHECK_EQ(skills[1]->id, "cleave");
    }
    // Learned skills are not equipment skills.
    for (const SkillDef* skill : skills) {
        GF_CHECK(skill->id != "slash");
    }
}

GF_TEST(skill_equipment_skills_skip_unknown_and_invalid) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.equipment = {
        {"weapon", "potion"},       // not equipment
        {"armor", "missing_item"},  // unknown item
        {"accessory", "broken_charm"}, // grants an unknown skill id
    };
    GF_CHECK(game::equipment_skills(manifest, state).empty());
    GF_CHECK(game::known_skills(manifest, state).empty());

    // A stale learned-skill id is skipped rather than crashing.
    state.learned_skills = {"ghost", "slash"};
    const auto known = game::known_skills(manifest, state);
    GF_CHECK_EQ(known.size(), std::size_t{1});
    if (!known.empty()) {
        GF_CHECK_EQ(known[0]->id, "slash");
    }
}

GF_TEST(skill_equipment_skill_appended_to_known) {
    const Manifest manifest = make_manifest();
    ProgressionState state;
    state.learned_skills = {"slash"};
    state.equipment = {{"accessory", "amulet"}};
    const auto known = game::known_skills(manifest, state);
    GF_CHECK_EQ(known.size(), std::size_t{2});
    if (known.size() == 2) {
        GF_CHECK_EQ(known[0]->id, "slash");
        GF_CHECK_EQ(known[1]->id, "meditate");
    }
}

// ---------------------------------------------------------------------------
// Achievements
// ---------------------------------------------------------------------------

GF_TEST(achievements_roots_and_children) {
    const Manifest manifest = make_manifest();
    const auto roots = game::achievement_roots(manifest);
    GF_CHECK_EQ(roots.size(), std::size_t{2});
    if (roots.size() == 2) {
        GF_CHECK_EQ(roots[0]->id, "first_win");
        GF_CHECK_EQ(roots[1]->id, "explorer");
    }

    const auto first_children =
        game::achievement_children(manifest, "first_win");
    GF_CHECK_EQ(first_children.size(), std::size_t{1});
    if (!first_children.empty()) {
        GF_CHECK_EQ(first_children[0]->id, "five_wins");
    }
    const auto second_children =
        game::achievement_children(manifest, "five_wins");
    GF_CHECK_EQ(second_children.size(), std::size_t{1});
    if (!second_children.empty()) {
        GF_CHECK_EQ(second_children[0]->id, "ten_wins");
    }
    GF_CHECK(game::achievement_children(manifest, "ten_wins").empty());
    GF_CHECK(game::achievement_children(manifest, "missing").empty());
    // Empty parent is the pseudo-root: its children are the roots.
    GF_CHECK_EQ(game::achievement_children(manifest, "").size(),
                roots.size());
}

GF_TEST(achievement_unlock_rules) {
    const Manifest manifest = make_manifest();
    ProfileData profile;
    std::string error;

    GF_CHECK(game::unlock_achievement(manifest, profile, "explorer", &error));
    GF_CHECK(error.empty());
    GF_CHECK(game::achievement_unlocked(profile, "explorer"));
    GF_CHECK_EQ(profile.achievements.size(), std::size_t{1});

    // Idempotent: unlocking again still succeeds and does not duplicate.
    GF_CHECK(game::unlock_achievement(manifest, profile, "explorer", &error));
    GF_CHECK_EQ(profile.achievements.size(), std::size_t{1});

    // Unknown achievement.
    GF_CHECK(!game::unlock_achievement(manifest, profile, "ghost", &error));
    GF_CHECK(error.find("unknown") != std::string::npos);
    GF_CHECK(!game::achievement_unlocked(profile, "ghost"));
    GF_CHECK(!game::achievement_unlocked(profile, ""));
}

GF_TEST(achievement_unlock_requires_parent) {
    const Manifest manifest = make_manifest();
    ProfileData profile;
    std::string error;

    // five_wins requires first_win first.
    GF_CHECK(!game::unlock_achievement(manifest, profile, "five_wins", &error));
    GF_CHECK(error.find("first_win") != std::string::npos);
    GF_CHECK(profile.achievements.empty());
    GF_CHECK(!game::achievement_unlocked(profile, "five_wins"));

    GF_CHECK(game::unlock_achievement(manifest, profile, "first_win", &error));
    GF_CHECK(game::unlock_achievement(manifest, profile, "five_wins", &error));
    GF_CHECK(game::achievement_unlocked(profile, "five_wins"));

    // ten_wins still requires five_wins (which is now unlocked).
    GF_CHECK(game::unlock_achievement(manifest, profile, "ten_wins", &error));
    GF_CHECK_EQ(profile.achievements.size(), std::size_t{3});
}

GF_TEST(achievement_unlock_rejects_broken_parent) {
    Manifest manifest = make_manifest();
    AchievementDef orphan;
    orphan.id = "orphan";
    orphan.name = "Orphan";
    orphan.parent = "missing_parent";
    manifest.achievements.push_back(orphan);

    ProfileData profile;
    std::string error;
    GF_CHECK(!game::unlock_achievement(manifest, profile, "orphan", &error));
    GF_CHECK(error.find("missing_parent") != std::string::npos);
    GF_CHECK(profile.achievements.empty());
    // Null error pointer is safe.
    GF_CHECK(!game::unlock_achievement(manifest, profile, "orphan", nullptr));
    GF_CHECK(!game::unlock_achievement(manifest, profile, "", nullptr));
}

GF_TEST(achievement_unlocked_checks_profile_only) {
    const ProfileData profile;
    GF_CHECK(!game::achievement_unlocked(profile, "first_win"));
    ProfileData unlocked;
    unlocked.achievements = {"first_win"};
    GF_CHECK(game::achievement_unlocked(unlocked, "first_win"));
    GF_CHECK(!game::achievement_unlocked(unlocked, "five_wins"));
}

} // namespace
