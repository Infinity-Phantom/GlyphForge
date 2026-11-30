// GlyphForge 1.1 - scenario package loader/validator tests.
//
// Fixture packages are built as in-memory ZIPs with gf::zip::build_archive() so
// every test case is self-contained and no manual .zip fixture has to be
// maintained for the invalid-reference matrix.
#include "game/content.hpp"
#include "game/script.hpp"

#include "core/zip_writer.hpp"
#include "ui/canvas.hpp"

#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "framework.hpp"

namespace {

struct File {
    std::string path;
    std::string text;
};
using Files = std::vector<File>;

std::vector<std::byte> to_bytes(std::string_view text) {
    std::vector<std::byte> bytes(text.size());
    if (!bytes.empty()) {
        std::memcpy(bytes.data(), text.data(), bytes.size());
    }
    return bytes;
}

gf::game::Package load_files(const Files& files) {
    std::vector<gf::zip::WriteEntry> entries;
    entries.reserve(files.size());
    for (const auto& file : files) {
        entries.push_back(gf::zip::WriteEntry{file.path, to_bytes(file.text)});
    }
    auto archive = gf::zip::build_archive(std::move(entries));
    if (!archive) {
        gftest::fail(__FILE__, __LINE__,
                     "test ZIP build failed: " + archive.error());
    }
    auto package = gf::game::Package::load_bytes(std::move(*archive),
                                                "fixture.zip");
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     "fixture package rejected:\n" + package.error());
    }
    return std::move(*package);
}

gf::game::Package load_or_fail(const char* path) {
    auto package = gf::game::Package::load(path);
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("failed to load ") + path + ":\n" +
                         package.error());
    }
    return std::move(*package);
}

void replace_once(std::string& text, std::string_view from,
                  std::string_view to) {
    const std::size_t position = text.find(from);
    if (position == std::string::npos) {
        gftest::fail(__FILE__, __LINE__,
                     "test fixture does not contain: " + std::string(from));
    }
    text.replace(position, from.size(), to);
}

// Expects the package to be rejected with an error mentioning `needle`.
void expect_invalid(Files files, std::string_view needle) {
    std::vector<gf::zip::WriteEntry> entries;
    entries.reserve(files.size());
    for (const auto& file : files) {
        entries.push_back(gf::zip::WriteEntry{file.path, to_bytes(file.text)});
    }
    auto archive = gf::zip::build_archive(std::move(entries));
    if (!archive) {
        gftest::fail(__FILE__, __LINE__,
                     "test ZIP build failed: " + archive.error());
    }
    auto package =
        gf::game::Package::load_bytes(std::move(*archive), "invalid.zip");
    if (package) {
        gftest::fail(__FILE__, __LINE__,
                     "invalid package was accepted");
    }
    if (package.error().find(needle) == std::string::npos) {
        gftest::fail(__FILE__, __LINE__,
                     "error does not mention \"" + std::string(needle) +
                         "\":\n" + package.error());
    }
}

// ---------------------------------------------------------------------------
// 1.0 style minimal package (backward compatibility)
// ---------------------------------------------------------------------------
Files legacy_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "legacy",
  "title": "Legacy Scenario",
  "theme": "light",
  "start": { "map": "field", "x": 1, "y": 1 },
  "player": { "name": "Old Timer", "hp": 20, "atk": 4, "def": 1 },
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 5 }
  ],
  "enemies": [
    { "id": "slime", "name": "Slime", "glyph": "s", "hp": 5, "atk": 1, "def": 0 }
  ]
})json"},
        {"maps/field.json",
         R"json({
  "format": 1,
  "id": "field",
  "name": "Field",
  "legend": {
    "#": { "glyph": "#", "solid": true },
    ".": { "glyph": ".", "solid": false }
  },
  "tiles": [
    "#####",
    "#...#",
    "#...#",
    "#####"
  ],
  "exits": [],
  "npcs": [],
  "triggers": []
})json"},
    };
}

// ---------------------------------------------------------------------------
// Full 1.1 package: classes, skills, achievements, actors, party, encounters,
// UI palette, equipment, AI and per-tile colours.
// ---------------------------------------------------------------------------
Files content_11_files() {
    return {
        {"game.json",
         R"json({
  "format": 1,
  "id": "content11",
  "title": "Content 1.1 Fixture",
  "subtitle": "schema coverage",
  "author": "GlyphForge tests",
  "version": "1.1.0",
  "description": "Exercises every 1.1 data field.",
  "language": "zh",
  "theme": "dark",
  "credits": "tests",
  "start": { "map": "camp", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Hero",
    "glyph": "@",
    "level": 1,
    "hp": 40,
    "mp": 10,
    "atk": 8,
    "def": 4,
    "gold": 5,
    "xp": 0,
    "speed": 6,
    "class": "warrior",
    "skill_points": 2,
    "skills": ["cleave"],
    "equipment": { "weapon": "iron_sword" },
    "items": { "potion": 2 }
  },
  "classes": [
    {
      "id": "warrior", "name": "Warrior", "glyph": "W", "color": "#e0a050",
      "description": "Front line fighter.",
      "bonus_hp": 15, "bonus_mp": 0, "bonus_atk": 4, "bonus_def": 3, "bonus_speed": 1,
      "growth_hp": 8, "growth_mp": 4, "growth_atk": 2, "growth_def": 1, "growth_speed": 0,
      "move": 3, "range": 1, "skills": ["cleave"]
    },
    {
      "id": "mage", "name": "Mage", "glyph": "M", "color": "#60a0ff",
      "bonus_hp": 0, "bonus_mp": 10, "bonus_atk": -2, "bonus_def": 0, "bonus_speed": 2,
      "skills": ["spark"]
    }
  ],
  "skills": [
    {
      "id": "cleave", "name": "Cleave", "glyph": "*", "color": "#ff8040",
      "description": "Hits a small radius.", "kind": "active", "target": "enemy",
      "shape": "radius", "range": 2, "area": 1, "power": 8, "mp": 0,
      "cooldown": 1, "level": 1, "cost": 1,
      "bonus_hp": 0, "bonus_mp": 0, "bonus_atk": 0, "bonus_def": 0, "bonus_speed": 0
    },
    {
      "id": "spark", "name": "Spark", "glyph": "s", "color": "#80c0ff",
      "kind": "active", "target": "enemy", "shape": "single", "range": 3,
      "area": 0, "power": 5, "mp": 2, "cooldown": 0, "level": 1, "cost": 1,
      "requires": ["cleave"]
    },
    {
      "id": "tough", "name": "Tough", "glyph": "t", "kind": "passive",
      "target": "self", "shape": "single", "range": 1, "power": 0,
      "bonus_hp": 10, "bonus_def": 2
    }
  ],
  "achievements": [
    {
      "id": "first_win", "name": "First Win", "glyph": "*", "color": "#ffd060",
      "description": "Win a battle.", "parent": ""
    },
    {
      "id": "boss_slayer", "name": "Boss Slayer", "glyph": "B",
      "parent": "first_win", "hidden": true
    }
  ],
  "actors": [
    {
      "id": "lyra", "name": "Lyra", "glyph": "L", "color": "#80c0ff",
      "class": "mage", "level": 1, "hp": 30, "mp": 20, "atk": 4, "def": 2,
      "speed": 7, "skills": ["spark"], "description": "An ally."
    }
  ],
  "party": ["lyra"],
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 20, "price": 10 },
    {
      "id": "iron_sword", "name": "Iron Sword", "glyph": "/", "color": "#c0c0ff",
      "kind": "weapon", "bonus_hp": 0, "bonus_mp": 0, "bonus_atk": 4,
      "bonus_def": 0, "bonus_speed": 0, "price": 45, "skills": ["cleave"]
    },
    { "id": "leather_armor", "name": "Leather Armor", "glyph": "[", "kind": "armor", "bonus_def": 3 }
  ],
  "enemies": [
    {
      "id": "wisp", "name": "Wisp", "glyph": "w", "color": "#80c0ff",
      "hp": 10, "mp": 5, "atk": 3, "def": 1, "speed": 6, "move": 3,
      "range": 2, "xp": 4, "gold": 2, "skills": ["spark"],
      "ai": [
        { "when": "self.hp_pct < 30", "action": "flee" },
        { "when": "distance > 2", "action": "move", "target": "nearest" },
        { "action": "skill", "skill": "spark", "target": "weakest", "priority": 2 },
        { "action": "attack", "target": "nearest" }
      ],
      "drops": [ { "item": "potion", "chance": 0.3 } ]
    }
  ],
  "encounters": [
    {
      "id": "wisp_swarm", "name": "Wisp Swarm", "enemies": ["wisp", "wisp"],
      "allies": ["lyra"], "can_flee": true, "escape_distance": 7,
      "terrain": [
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        ".............."
      ]
    }
  ],
  "music": {},
  "ui": {
    "borders": "double",
    "map_frame": "single",
    "dialogue_position": "top",
    "show_hud": false,
    "show_hints": false,
    "show_playtime": false,
    "cursor_glyph": "*",
    "title_art": ["  CONTENT  ", "  FIXTURE  "],
    "palette": {
      "text": "#ffffff", "dim": "#808080", "border": "#e0e0e0",
      "panel": "#000000", "title": "#ffd060", "accent": "#60c0ff",
      "player": "#ffffff", "npc": "#a0ffa0", "enemy": "#ff8080",
      "item": "#ffd060", "hp": "#60ff60", "mp": "#60a0ff",
      "gold": "#ffd060", "damage": "#ff6060", "heal": "#60ff60",
      "dialogue": "#ffffff", "speaker": "#ffd060", "toast": "#ffffff",
      "cursor": "#ffffff", "map_bg": "#000000", "range": "#404080",
      "area": "#802020", "grid": "#303030"
    }
  },
  "permissions": { "exec": false, "files": "none" }
})json"},
        {"maps/camp.json",
         R"json({
  "format": 1,
  "id": "camp",
  "name": "Camp",
  "legend": {
    "#": { "glyph": "#", "solid": true, "name": "Wall", "fg": "#808080", "bg": "#000000" },
    ".": { "glyph": ".", "solid": false, "name": "Ground", "fg": "#a0a0a0", "bg": "#101010" }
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
  "npcs": [
    {
      "id": "guide", "name": "Guide", "glyph": "G", "color": "#a0ffa0",
      "x": 2, "y": 2, "facing": "down", "solid": true,
      "script": "scripts/guide.gfs"
    }
  ],
  "triggers": [
    {
      "id": "bell", "x": 4, "y": 2, "mode": "enter", "once": true,
      "script": "scripts/bell.gfs"
    }
  ],
  "on_enter": "scripts/intro.gfs"
})json"},
        {"scripts/intro.gfs",
         R"json(say "Guide" "The content fixture is ready."
)json"},
        {"scripts/guide.gfs",
         R"json(say "Guide" "Training begins."
join lyra
equip leather_armor
achievement first_win
learn_skill spark
gain_skill_points 1
set_class mage
battle wisp_swarm
)json"},
        {"scripts/bell.gfs",
         R"json(notify "The bell rings."
)json"},
    };
}

} // namespace

// ===========================================================================
// Demo packages
// ===========================================================================

GF_TEST(content_loads_demo_packages) {
    struct Demo {
        const char* path;
        const char* game_id;
    };
    const Demo demos[] = {
        {"games/tutorial.zip", "tutorial"},
        {"games/emberfall.zip", "emberfall"},
    };
    for (const Demo& demo : demos) {
        auto package = load_or_fail(demo.path);
        GF_CHECK_EQ(package.game_id(), std::string(demo.game_id));
        GF_CHECK_EQ(package.manifest().id, std::string(demo.game_id));
        GF_CHECK(!package.manifest().title.empty());
        GF_CHECK(!package.maps().empty());
        GF_CHECK(package.find_map(package.manifest().start_map) != nullptr);
        GF_CHECK(package.start_map().walkable(package.manifest().start_x,
                                              package.manifest().start_y));

        // Every script reference resolves and compiles.
        const auto programs = gf::game::script::compile_all(package);
        GF_CHECK(programs.has_value());
        if (!programs) {
            gftest::fail(__FILE__, __LINE__, programs.error());
        }
        GF_CHECK_EQ(programs->size(), package.script_paths().size());
        for (const auto& [map_id, map] : package.maps()) {
            GF_CHECK(!map_id.empty());
            GF_CHECK(map.width > 0 && map.height > 0);
            if (!map.on_enter.empty()) {
                GF_CHECK(programs->contains(map.on_enter));
            }
            for (const auto& npc : map.npcs) {
                if (!npc.script.empty()) {
                    GF_CHECK(programs->contains(npc.script));
                }
                if (!npc.color.empty()) {
                    GF_CHECK(gf::game::is_hex_color(npc.color));
                }
            }
            for (const auto& trigger : map.triggers) {
                if (!trigger.script.empty()) {
                    GF_CHECK(programs->contains(trigger.script));
                }
            }
            for (const auto& tile : map.tiles) {
                if (!tile.fg.empty()) {
                    GF_CHECK(gf::game::is_hex_color(tile.fg));
                }
                if (!tile.bg.empty()) {
                    GF_CHECK(gf::game::is_hex_color(tile.bg));
                }
            }
        }

        // Music bytes are present and are valid WAV files.
        for (const auto& music : package.manifest().music) {
            const auto* data = package.music_data(music.name);
            GF_CHECK(data != nullptr);
            if (data) {
                std::string wav_error;
                GF_CHECK(gf::game::validate_wav(*data, &wav_error));
            }
        }
    }
}

// ===========================================================================
// Backward compatibility and 1.1 schema
// ===========================================================================

GF_TEST(content_accepts_minimal_1_0_package) {
    const auto package = load_files(legacy_files());
    GF_CHECK_EQ(package.manifest().format, 1);
    GF_CHECK_EQ(package.manifest().theme, std::string("light"));
    GF_CHECK(package.manifest().classes.empty());
    GF_CHECK(package.manifest().skills.empty());
    GF_CHECK(package.manifest().actors.empty());
    GF_CHECK(package.manifest().encounters.empty());
    GF_CHECK_EQ(package.manifest().player.speed, 5); // default
    GF_CHECK_EQ(package.manifest().ui.borders, std::string("single"));
    GF_CHECK_EQ(package.manifest().ui.map_frame, std::string("none"));
    GF_CHECK_EQ(package.start_map().id, std::string("field"));
    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    GF_CHECK(programs->empty());
}

GF_TEST(content_parses_1_1_manifest) {
    const auto package = load_files(content_11_files());
    const auto& manifest = package.manifest();

    GF_CHECK_EQ(manifest.language, std::string("zh"));
    GF_CHECK_EQ(manifest.theme, std::string("dark"));
    GF_CHECK_EQ(manifest.version, std::string("1.1.0"));
    GF_CHECK_EQ(manifest.credits, std::string("tests"));
    GF_CHECK_EQ(manifest.start_map, std::string("camp"));
    GF_CHECK_EQ(manifest.start_x, 1);
    GF_CHECK_EQ(manifest.start_y, 1);
    GF_CHECK_EQ(static_cast<int>(manifest.start_facing),
                static_cast<int>(gf::game::Facing::Down));

    // Player progression fields.
    GF_CHECK_EQ(manifest.player.name, std::string("Hero"));
    GF_CHECK_EQ(manifest.player.speed, 6);
    GF_CHECK_EQ(manifest.player.class_id, std::string("warrior"));
    GF_CHECK_EQ(manifest.player.skill_points, 2);
    GF_CHECK_EQ(manifest.player.skills.size(), static_cast<std::size_t>(1));
    GF_CHECK(manifest.player.starting_equipment.contains("weapon"));
    if (manifest.player.starting_equipment.contains("weapon")) {
        GF_CHECK_EQ(manifest.player.starting_equipment.at("weapon"),
                    std::string("iron_sword"));
    }
    GF_CHECK_EQ(manifest.player.items.size(), static_cast<std::size_t>(1));
    if (!manifest.player.items.empty()) {
        GF_CHECK_EQ(manifest.player.items.front().first, std::string("potion"));
        GF_CHECK_EQ(manifest.player.items.front().second, 2);
    }

    // Classes.
    GF_CHECK_EQ(manifest.classes.size(), static_cast<std::size_t>(2));
    const auto* warrior = package.find_class("warrior");
    GF_CHECK(warrior != nullptr);
    if (warrior) {
        GF_CHECK_EQ(warrior->name, std::string("Warrior"));
        GF_CHECK_EQ(warrior->color, std::string("#e0a050"));
        GF_CHECK_EQ(warrior->bonus_hp, 15);
        GF_CHECK_EQ(warrior->bonus_atk, 4);
        GF_CHECK_EQ(warrior->growth_hp, 8);
        GF_CHECK_EQ(warrior->growth_speed, 0);
        GF_CHECK_EQ(warrior->move, 3);
        GF_CHECK_EQ(warrior->range, 1);
        GF_CHECK_EQ(warrior->skills.size(), static_cast<std::size_t>(1));
    }
    const auto* mage = package.find_class("mage");
    GF_CHECK(mage != nullptr);
    if (mage) {
        GF_CHECK_EQ(mage->bonus_mp, 10);
        GF_CHECK_EQ(mage->bonus_atk, -2);
    }

    // Skill tree.
    const auto* cleave = package.find_skill("cleave");
    GF_CHECK(cleave != nullptr);
    if (cleave) {
        GF_CHECK(cleave->kind == gf::game::SkillDef::Kind::Active);
        GF_CHECK(cleave->target == gf::game::SkillDef::Target::Enemy);
        GF_CHECK(cleave->shape == gf::game::SkillDef::Shape::Radius);
        GF_CHECK_EQ(cleave->range, 2);
        GF_CHECK_EQ(cleave->area, 1);
        GF_CHECK_EQ(cleave->power, 8);
        GF_CHECK_EQ(cleave->cooldown, 1);
        GF_CHECK_EQ(cleave->cost, 1);
    }
    const auto* spark = package.find_skill("spark");
    GF_CHECK(spark != nullptr);
    if (spark) {
        GF_CHECK_EQ(spark->prerequisites.size(), static_cast<std::size_t>(1));
        if (!spark->prerequisites.empty()) {
            GF_CHECK_EQ(spark->prerequisites.front(), std::string("cleave"));
        }
    }
    const auto* tough = package.find_skill("tough");
    GF_CHECK(tough != nullptr);
    if (tough) {
        GF_CHECK(tough->kind == gf::game::SkillDef::Kind::Passive);
        GF_CHECK_EQ(tough->bonus_hp, 10);
        GF_CHECK_EQ(tough->bonus_def, 2);
    }

    // Achievement tree.
    GF_CHECK_EQ(manifest.achievements.size(), static_cast<std::size_t>(2));
    const auto* first_win = package.find_achievement("first_win");
    GF_CHECK(first_win != nullptr);
    if (first_win) {
        GF_CHECK(first_win->parent.empty());
    }
    const auto* boss = package.find_achievement("boss_slayer");
    GF_CHECK(boss != nullptr);
    if (boss) {
        GF_CHECK_EQ(boss->parent, std::string("first_win"));
        GF_CHECK(boss->hidden);
    }

    // Actors and party.
    const auto* lyra = package.find_actor("lyra");
    GF_CHECK(lyra != nullptr);
    if (lyra) {
        GF_CHECK_EQ(lyra->class_id, std::string("mage"));
        GF_CHECK_EQ(lyra->hp, 30);
        GF_CHECK_EQ(lyra->speed, 7);
        GF_CHECK_EQ(lyra->skills.size(), static_cast<std::size_t>(1));
    }
    GF_CHECK_EQ(manifest.party.size(), static_cast<std::size_t>(1));
    if (!manifest.party.empty()) {
        GF_CHECK_EQ(manifest.party.front(), std::string("lyra"));
    }

    // Items / equipment.
    const auto* sword = package.find_item("iron_sword");
    GF_CHECK(sword != nullptr);
    if (sword) {
        GF_CHECK(sword->is_equipment());
        GF_CHECK(sword->slot() == gf::game::EquipSlot::Weapon);
        GF_CHECK_EQ(sword->bonus_atk, 4);
        GF_CHECK_EQ(sword->skills.size(), static_cast<std::size_t>(1));
    }
    const auto* armor = package.find_item("leather_armor");
    GF_CHECK(armor != nullptr);
    if (armor) {
        GF_CHECK(armor->slot() == gf::game::EquipSlot::Armor);
    }
    const auto* potion = package.find_item("potion");
    GF_CHECK(potion != nullptr);
    if (potion) {
        GF_CHECK(potion->consumable());
        GF_CHECK_EQ(potion->amount, 20);
        GF_CHECK_EQ(potion->price, 10);
    }

    // Enemy AI and drops.
    const auto* wisp = package.find_enemy("wisp");
    GF_CHECK(wisp != nullptr);
    if (wisp) {
        GF_CHECK_EQ(wisp->speed, 6);
        GF_CHECK_EQ(wisp->move, 3);
        GF_CHECK_EQ(wisp->range, 2);
        GF_CHECK_EQ(wisp->ai.size(), static_cast<std::size_t>(4));
        if (wisp->ai.size() == 4U) {
            GF_CHECK_EQ(wisp->ai[0].when, std::string("self.hp_pct < 30"));
            GF_CHECK_EQ(wisp->ai[0].action, std::string("flee"));
            GF_CHECK_EQ(wisp->ai[2].action, std::string("skill"));
            GF_CHECK_EQ(wisp->ai[2].skill, std::string("spark"));
            GF_CHECK_EQ(wisp->ai[2].target, std::string("weakest"));
            GF_CHECK_EQ(wisp->ai[2].priority, 2);
            GF_CHECK_EQ(wisp->ai[3].action, std::string("attack"));
        }
        GF_CHECK_EQ(wisp->drops.size(), static_cast<std::size_t>(1));
        if (!wisp->drops.empty()) {
            GF_CHECK_EQ(wisp->drops.front().item, std::string("potion"));
            GF_CHECK_NEAR(wisp->drops.front().chance, 0.3, 1e-9);
        }
    }

    // Encounters.
    const auto* encounter = package.find_encounter("wisp_swarm");
    GF_CHECK(encounter != nullptr);
    if (encounter) {
        GF_CHECK_EQ(encounter->enemies.size(), static_cast<std::size_t>(2));
        GF_CHECK_EQ(encounter->allies.size(), static_cast<std::size_t>(1));
        GF_CHECK(encounter->can_flee);
        GF_CHECK_EQ(encounter->escape_distance, 7);
        GF_CHECK_EQ(encounter->terrain.size(), static_cast<std::size_t>(8));
        for (const auto& row : encounter->terrain) {
            GF_CHECK_EQ(row.size(), static_cast<std::size_t>(14));
        }
    }

    // UI customization.
    GF_CHECK_EQ(manifest.ui.borders, std::string("double"));
    GF_CHECK_EQ(manifest.ui.map_frame, std::string("single"));
    GF_CHECK_EQ(manifest.ui.dialogue_position, std::string("top"));
    GF_CHECK(!manifest.ui.show_hud);
    GF_CHECK(!manifest.ui.show_hints);
    GF_CHECK(!manifest.ui.show_playtime);
    GF_CHECK_EQ(manifest.ui.cursor_glyph, std::string("*"));
    GF_CHECK_EQ(manifest.ui.title_art.size(), static_cast<std::size_t>(2));
    GF_CHECK_EQ(manifest.ui.palette.size(), static_cast<std::size_t>(23));
    GF_CHECK_EQ(manifest.ui.palette.at("accent"), std::string("#60c0ff"));
    GF_CHECK(gf::parse_rgb(manifest.ui.palette.at("hp")) ==
             (gf::Rgb{0x60, 0xff, 0x60}));
    GF_CHECK(gf::parse_rgb(manifest.ui.palette.at("grid")) ==
             (gf::Rgb{0x30, 0x30, 0x30}));
}

GF_TEST(content_parses_1_1_map_and_scripts) {
    const auto package = load_files(content_11_files());
    const auto* map = package.find_map("camp");
    GF_CHECK(map != nullptr);
    if (map) {
        GF_CHECK_EQ(map->width, 10);
        GF_CHECK_EQ(map->height, 7);
        GF_CHECK(map->walkable(1, 1));
        GF_CHECK(!map->walkable(0, 0));
        GF_CHECK_EQ(map->tile(1, 1).fg, std::string("#a0a0a0"));
        GF_CHECK_EQ(map->tile(1, 1).bg, std::string("#101010"));
        GF_CHECK_EQ(map->on_enter, std::string("scripts/intro.gfs"));
        const auto* npc = map->npc_at(2, 2);
        GF_CHECK(npc != nullptr);
        if (npc) {
            GF_CHECK_EQ(npc->id, std::string("guide"));
            GF_CHECK_EQ(npc->color, std::string("#a0ffa0"));
            GF_CHECK(npc->solid);
            GF_CHECK_EQ(npc->script, std::string("scripts/guide.gfs"));
        }
        const auto* trigger = map->trigger_at(4, 2);
        GF_CHECK(trigger != nullptr);
        if (trigger) {
            GF_CHECK(trigger->mode == gf::game::TriggerDef::Mode::Enter);
            GF_CHECK(trigger->once);
            GF_CHECK_EQ(trigger->script, std::string("scripts/bell.gfs"));
        }
        GF_CHECK(map->npc_at(1, 1) == nullptr);
    }
    GF_CHECK_EQ(package.script_paths().size(), static_cast<std::size_t>(3));
    GF_CHECK(package.script_source("scripts/intro.gfs") != nullptr);
    GF_CHECK(!package.source_name().empty());
    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK_EQ(programs->size(), static_cast<std::size_t>(3));
    GF_CHECK(programs->contains("scripts/intro.gfs"));
    GF_CHECK(programs->contains("scripts/guide.gfs"));
    GF_CHECK(programs->contains("scripts/bell.gfs"));
}

// ===========================================================================
// Invalid references / colours / data
// ===========================================================================

GF_TEST(content_rejects_unknown_cross_references) {
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"move\": 3, \"range\": 1, \"skills\": [\"cleave\"]",
                     "\"move\": 3, \"range\": 1, \"skills\": [\"ghost_skill\"]");
        expect_invalid(files, "unknown skill");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"class\": \"mage\"",
                     "\"class\": \"ghost_class\"");
        expect_invalid(files, "unknown class");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"party\": [\"lyra\"]",
                     "\"party\": [\"ghost_actor\"]");
        expect_invalid(files, "unknown actor");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"enemies\": [\"wisp\", \"wisp\"]",
                     "\"enemies\": [\"ghost_enemy\", \"wisp\"]");
        expect_invalid(files, "unknown enemy");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"allies\": [\"lyra\"]",
                     "\"allies\": [\"ghost_ally\"]");
        expect_invalid(files, "unknown actor");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"action\": \"skill\", \"skill\": \"spark\"",
                     "\"action\": \"skill\", \"skill\": \"ghost_spark\"");
        expect_invalid(files, "unknown skill");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"item\": \"potion\", \"chance\": 0.3",
                     "\"item\": \"ghost_item\", \"chance\": 0.3");
        expect_invalid(files, "unknown item");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"parent\": \"first_win\"",
                     "\"parent\": \"ghost_parent\"");
        expect_invalid(files, "unknown parent");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"weapon\": \"iron_sword\"",
                     "\"weapon\": \"leather_armor\"");
        expect_invalid(files, "starting equipment");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"allies\": [\"lyra\"]",
                     "\"allies\": [\"lyra\"], \"music\": \"ghost_track\"");
        expect_invalid(files, "unknown music");
    }
    {
        Files files = content_11_files();
        replace_once(files[1].text, "\"script\": \"scripts/bell.gfs\"",
                     "\"script\": \"scripts/missing.gfs\"");
        expect_invalid(files, "references missing script");
    }
}

GF_TEST(content_rejects_invalid_colours_and_palette) {
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"accent\": \"#60c0ff\"",
                     "\"accent\": \"#zzzzzz\"");
        expect_invalid(files, "#rrggbb");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"grid\": \"#303030\"",
                     "\"grid\": \"#303030\", \"sparkle\": \"#ffffff\"");
        expect_invalid(files, "unknown ui palette role");
    }
    {
        Files files = content_11_files();
        replace_once(files[1].text, "\"fg\": \"#a0a0a0\"",
                     "\"fg\": \"#12345\"");
        expect_invalid(files, "#rrggbb");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"color\": \"#e0a050\"",
                     "\"color\": \"orange\"");
        expect_invalid(files, "#rrggbb");
    }
}

GF_TEST(content_rejects_invalid_map_and_encounter_data) {
    {
        Files files = content_11_files();
        replace_once(files[1].text, "\"#........#\"", "\"#.......#\"");
        expect_invalid(files, "columns");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"..............\"",
                     "\".....x........\"");
        expect_invalid(files, "terrain may only contain");
    }
    {
        Files files = content_11_files();
        replace_once(files[1].text, "\"mode\": \"enter\"",
                     "\"mode\": \"sometimes\"");
        expect_invalid(files, "mode");
    }
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"id\": \"spark\"",
                     "\"id\": \"cleave\"");
        expect_invalid(files, "duplicate skill id");
    }
}

GF_TEST(content_rejects_unknown_fields) {
    {
        Files files = content_11_files();
        replace_once(files[0].text, "\"format\": 1,",
                     "\"format\": 1,\n  \"bogus\": true,");
        expect_invalid(files, "unknown field");
    }
    {
        Files files = content_11_files();
        replace_once(files[1].text, "\"format\": 1,",
                     "\"format\": 1,\n  \"bogus\": 5,");
        expect_invalid(files, "unknown field");
    }
}

GF_TEST(content_rejects_invalid_zip_and_missing_package) {
    const auto package =
        gf::game::Package::load("games/definitely-not-a-package.zip");
    GF_CHECK(!package.has_value());
    GF_CHECK(package.error().find("package not found") != std::string::npos);

    std::vector<std::byte> bytes(64, std::byte{0x41});
    const auto garbage =
        gf::game::Package::load_bytes(std::move(bytes), "garbage.zip");
    GF_CHECK(!garbage.has_value());
    GF_CHECK(garbage.error().find("ZIP") != std::string::npos);
}

GF_TEST(content_file_permission_fixture_compiles) {
    auto package = load_or_fail("tests/data/files_permission.zip");
    GF_CHECK_EQ(package.manifest().id, std::string("filepermissions"));
    GF_CHECK(package.manifest().permissions.files ==
             gf::game::Permissions::Files::Write);
    const auto programs = gf::game::script::compile_all(package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK(programs->contains("scripts/files.gfs"));
}
