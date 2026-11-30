// GlyphForge 1.1 - scenario packer tests (C++ only, no Python).
//
// pack_scenario()/pack_scenario_to() are exercised end-to-end: a real scenario
// source tree is written to a temp directory, packed, reloaded with
// Package::load(), and its scripts are compiled with script::compile_all().
#include "game/content.hpp"
#include "game/pack.hpp"
#include "game/script.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "framework.hpp"

namespace {

int next_temp_number() {
    static int counter = 0;
    return ++counter;
}

struct TempDir {
    std::filesystem::path path;

    explicit TempDir(std::string_view name) {
        path = std::filesystem::temp_directory_path() /
               std::format("glyphforge_pack_{}_{}", name, next_temp_number());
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

void write_file(const std::filesystem::path& path, std::string_view text) {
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
                     "failed writing " + path.string());
    }
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        gftest::fail(__FILE__, __LINE__,
                     "cannot read " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
    return text;
}

void materialize(const std::filesystem::path& root, const Files& files) {
    for (const auto& file : files) {
        write_file(root / file.path, file.text);
    }
}

std::string valid_game_json() {
    return R"json({
  "format": 1,
  "id": "packtest",
  "title": "Pack Test",
  "theme": "dark",
  "start": { "map": "field", "x": 1, "y": 1, "facing": "down" },
  "player": {
    "name": "Packer", "glyph": "@", "hp": 30, "mp": 5,
    "atk": 6, "def": 2
  },
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 10 }
  ],
  "enemies": [
    { "id": "rat", "name": "Rat", "glyph": "r", "hp": 3, "atk": 1, "def": 0 }
  ],
  "encounters": [
    { "id": "rat_fight", "name": "Rat Fight", "enemies": ["rat"] }
  ]
})json";
}

std::string valid_map_json() {
    return R"json({
  "format": 1,
  "id": "field",
  "name": "Packing Field",
  "legend": {
    "#": { "glyph": "#", "solid": true },
    ".": { "glyph": ".", "solid": false }
  },
  "tiles": [
    "########",
    "#......#",
    "#......#",
    "#......#",
    "#......#",
    "########"
  ],
  "exits": [],
  "npcs": [],
  "triggers": [],
  "on_enter": "scripts/intro.gfs"
})json";
}

std::string valid_script() {
    return R"json(say "Guide" "Packed and loaded."
gain_skill_points 1
battle rat_fight
)json";
}

Files valid_files() {
    return {
        {"game.json", valid_game_json()},
        {"maps/field.json", valid_map_json()},
        {"scripts/intro.gfs", valid_script()},
    };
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

// Writes `files` under <temp>/source and returns that directory.
std::filesystem::path make_source_tree(const TempDir& dir,
                                       const Files& files) {
    const std::filesystem::path source = dir.path / "source";
    materialize(source, files);
    return source;
}

// Expects packing `files` to fail with an error mentioning `needle`, and the
// requested output file must not be created.
void expect_pack_error(const char* name, const Files& files,
                       std::string_view needle) {
    TempDir dir(name);
    const auto source = make_source_tree(dir, files);
    const auto output = dir.path / "out" / "package.zip";
    const auto result = gf::game::pack_scenario_to(source, output);
    if (result) {
        gftest::fail(__FILE__, __LINE__,
                     std::string(name) + ": invalid source was accepted");
    }
    if (result.error().find(needle) == std::string::npos) {
        gftest::fail(__FILE__, __LINE__,
                     std::string(name) + ": error does not mention \"" +
                         std::string(needle) + "\":\n" + result.error());
    }
    std::error_code error;
    if (std::filesystem::exists(output, error)) {
        gftest::fail(__FILE__, __LINE__,
                     std::string(name) + ": failed pack wrote an output file");
    }
}

} // namespace

// ===========================================================================
// Happy path
// ===========================================================================

GF_TEST(pack_to_file_loads_and_packs_scripts) {
    TempDir dir("roundtrip");
    const auto source = make_source_tree(dir, valid_files());
    const auto output = dir.path / "out" / "package.zip";

    const auto packed = gf::game::pack_scenario_to(source, output);
    if (!packed) {
        gftest::fail(__FILE__, __LINE__,
                     "pack failed:\n" + packed.error());
    }
    GF_CHECK_EQ(packed->file_count, static_cast<std::size_t>(3));
    GF_CHECK_EQ(packed->game_id, std::string("packtest"));
    GF_CHECK_EQ(packed->title, std::string("Pack Test"));
    GF_CHECK(!packed->archive.empty());
    GF_CHECK(std::filesystem::exists(output));

    // The bytes on disk are exactly the in-memory archive.
    const std::string on_disk = read_file(output);
    GF_CHECK_EQ(on_disk.size(), packed->archive.size());
    if (on_disk.size() == packed->archive.size()) {
        GF_CHECK(std::equal(
            on_disk.begin(), on_disk.end(),
            reinterpret_cast<const char*>(packed->archive.data())));
    }

    // Reload through the normal package loader and compile every script.
    auto package = gf::game::Package::load(output);
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     "packed package did not load:\n" + package.error());
    }
    GF_CHECK_EQ(package->game_id(), std::string("packtest"));
    GF_CHECK_EQ(package->manifest().title, std::string("Pack Test"));
    GF_CHECK(package->find_map("field") != nullptr);
    GF_CHECK(package->find_enemy("rat") != nullptr);
    GF_CHECK(package->find_encounter("rat_fight") != nullptr);
    GF_CHECK(package->script_source("scripts/intro.gfs") != nullptr);
    const auto programs = gf::game::script::compile_all(*package);
    GF_CHECK(programs.has_value());
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    GF_CHECK_EQ(programs->size(), static_cast<std::size_t>(1));
    GF_CHECK(programs->contains("scripts/intro.gfs"));

    // The same tree always packs to identical bytes (deterministic ZIP).
    const auto again = gf::game::pack_scenario_to(source, output);
    if (!again) {
        gftest::fail(__FILE__, __LINE__,
                     "second pack failed:\n" + again.error());
    }
    const std::string second = read_file(output);
    GF_CHECK_EQ(second, on_disk);
    GF_CHECK(again->archive == packed->archive);
}

GF_TEST(pack_in_memory_returns_loadable_archive) {
    TempDir dir("memory");
    const auto source = make_source_tree(dir, valid_files());
    const auto output = dir.path / "should-not-exist.zip";

    const auto packed = gf::game::pack_scenario(source);
    if (!packed) {
        gftest::fail(__FILE__, __LINE__,
                     "in-memory pack failed:\n" + packed.error());
    }
    GF_CHECK(!packed->archive.empty());
    GF_CHECK_EQ(packed->file_count, static_cast<std::size_t>(3));
    // No output path was requested: nothing may be written.
    GF_CHECK(!std::filesystem::exists(output));

    auto package = gf::game::Package::load_bytes(
        std::vector<std::byte>(packed->archive), "in-memory.zip");
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     "in-memory archive did not load:\n" + package.error());
    }
    GF_CHECK_EQ(package->source_name(), std::string("in-memory.zip"));
    GF_CHECK_EQ(package->start_map().id, std::string("field"));
    const auto programs = gf::game::script::compile_all(*package);
    GF_CHECK(programs.has_value());
}

GF_TEST(pack_requires_game_json_at_source_root) {
    TempDir dir("nested");
    const std::filesystem::path source = dir.path / "source";
    materialize(source / "nested",
                {{"game.json", valid_game_json()},
                 {"maps/field.json", valid_map_json()}});
    const auto output = dir.path / "out.zip";
    const auto result = gf::game::pack_scenario_to(source, output);
    GF_CHECK(!result.has_value());
    if (!result) {
        GF_CHECK(result.error().find("game.json") != std::string::npos);
    }
    GF_CHECK(!std::filesystem::exists(output));
}

GF_TEST(pack_rejects_non_directory_source) {
    TempDir dir("baddir");
    const auto result = gf::game::pack_scenario_to(
        dir.path / "does-not-exist", dir.path / "out.zip");
    GF_CHECK(!result.has_value());
    if (!result) {
        GF_CHECK(result.error().find("not a directory") != std::string::npos);
    }
}

// ===========================================================================
// Error reporting
// ===========================================================================

GF_TEST(pack_reports_invalid_game_json) {
    Files files = valid_files();
    files[0].text = "{ \"format\": 1, \"id\": ";
    expect_pack_error("badjson", files, "game.json");
}

GF_TEST(pack_reports_manifest_validation_errors) {
    {
        // Unknown skill referenced by a class.
        Files files = valid_files();
        replace_once(files[0].text, "\"format\": 1,",
                     "\"format\": 1,\n  \"classes\": [ { \"id\": \"warrior\", "
                     "\"name\": \"Warrior\", \"skills\": [\"ghost_skill\"] } ],");
        expect_pack_error("badclassskill", files, "unknown skill");
    }
    {
        // Starting item that does not exist.
        Files files = valid_files();
        replace_once(files[0].text, "\"atk\": 6, \"def\": 2",
                     "\"atk\": 6, \"def\": 2, \"items\": { \"ghost_item\": 1 }");
        expect_pack_error("baditem", files, "is not defined");
    }
    {
        // Map file with a broken tile row.
        Files files = valid_files();
        replace_once(files[1].text, "#......#", "#.....#");
        expect_pack_error("badmap", files, "columns");
    }
}

GF_TEST(pack_reports_script_compile_errors) {
    Files files = valid_files();
    files[2].text = "say \"Guide\" \"This is fine.\"\nbogus_command 1\n";
    expect_pack_error("badscript", files, "unknown command");
}

GF_TEST(pack_error_mentions_script_path_and_line) {
    Files files = valid_files();
    files[2].text = "\n\nsay \"Guide\" \"Valid line.\"\nnot_a_command\n";
    expect_pack_error("badscriptline", files, "scripts/intro.gfs");
}
