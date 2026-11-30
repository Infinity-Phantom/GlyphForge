// GlyphForge - unit tests for the in-app Studio scenario authoring mode.
//
// These tests drive the real Studio screen state machine with synthetic key and
// mouse events, then assert on the scenario files it writes, on validation and
// packaging results, and on the host outcomes (Quit / PlayPackage).

#include "framework.hpp"

#include "core/json.hpp"
#include "core/utf8.hpp"
#include "game/content.hpp"
#include "game/script.hpp"
#include "game/studio.hpp"
#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace {

namespace fs = std::filesystem;
using gf::Canvas;
using gf::Key;
using gf::KeyEvent;
using gf::MouseButton;
using gf::MouseEvent;
using gf::game::Package;
using gf::game::Studio;
using gf::game::StudioOutcome;

int g_temp_counter = 0;

fs::path make_temp_root() {
    const fs::path root = fs::temp_directory_path() /
                          ("glyphforge-test-studio-" +
                           std::to_string(++g_temp_counter));
    std::error_code code;
    fs::remove_all(root, code);
    fs::create_directories(root);
    return root;
}

void remove_root(const fs::path& root) {
    std::error_code code;
    fs::remove_all(root, code);
}

void press(Studio& studio, char32_t ch) {
    studio.handle_key(KeyEvent::character(ch));
}

void type(Studio& studio, std::string_view text) {
    const std::u32string decoded = gf::utf8_decode(text);
    for (const char32_t ch : decoded) {
        press(studio, ch);
    }
}

void key(Studio& studio, Key value) {
    studio.handle_key(KeyEvent::special(value));
}

void draw(Studio& studio, Canvas& canvas, int width = 100, int height = 32) {
    canvas.resize(width, height);
    studio.set_terminal_size(width, height);
    canvas.clear();
    studio.draw(canvas);
}

std::optional<gf::json::Value> load_json(const fs::path& file) {
    auto parsed = gf::json::parse_file(file);
    if (!parsed) {
        return std::nullopt;
    }
    return std::move(*parsed);
}

void save_json(const fs::path& file, const gf::json::Value& value) {
    std::ofstream output(file, std::ios::binary | std::ios::trunc);
    output << gf::json::dump(value) << "\n";
}

void create_project(Studio& studio, const std::string& id,
                    const std::string& title) {
    press(studio, U'n');
    type(studio, id);
    key(studio, Key::Enter);
    type(studio, title);
    key(studio, Key::Enter);
}

void click(Studio& studio, int x, int y) {
    MouseEvent event;
    event.x = x;
    event.y = y;
    event.button = MouseButton::Left;
    event.pressed = true;
    studio.handle_mouse(event);
}

void click_twice(Studio& studio, int x, int y) {
    click(studio, x, y);
    click(studio, x, y);
}

} // namespace

GF_TEST(studio_project_template_edits_packs_and_plays) {
    const fs::path root = make_temp_root();
    const fs::path games = root / "games";
    Canvas canvas(100, 32);
    Studio studio(gf::game::StudioConfig{.root = root, .games_dir = games});
    draw(studio, canvas);

    GF_CHECK_EQ(studio.current_screen_name(), std::string("project list"));
    GF_CHECK(!studio.has_project());

    create_project(studio, "demo", "Demo Game");
    GF_CHECK(studio.has_project());
    GF_CHECK_EQ(studio.current_screen_name(), std::string("overview"));
    GF_CHECK(fs::is_regular_file(games / "demo" / "game.json"));
    GF_CHECK(fs::is_regular_file(games / "demo" / "maps" / "start.json"));
    GF_CHECK(fs::is_regular_file(games / "demo" / "scripts" / "intro.gfs"));
    draw(studio, canvas);
    GF_CHECK(canvas.to_plain().find("Demo Game") != std::string::npos);

    // Manifest form: append to the title, then save everything.
    key(studio, Key::Enter); // overview row 0: Edit manifest
    GF_CHECK_EQ(studio.current_screen_name(), std::string("form"));
    key(studio, Key::Enter); // first field: Title
    type(studio, " Deluxe");
    key(studio, Key::Enter);
    key(studio, Key::F2);
    GF_CHECK(!studio.dirty());
    {
        const auto manifest = load_json(games / "demo" / "game.json");
        GF_CHECK(manifest.has_value());
        if (manifest) {
            const auto* title = manifest->find("title");
            GF_CHECK(title != nullptr &&
                     title->as_string() == "Demo Game Deluxe");
        }
    }
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("overview"));

    // Data editor: add an item entry through the generic list editor.
    key(studio, Key::F8);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("data"));
    key(studio, Key::Enter); // Items
    GF_CHECK_EQ(studio.current_screen_name(), std::string("entries"));
    press(studio, U'a');
    GF_CHECK_EQ(studio.current_screen_name(), std::string("form"));
    key(studio, Key::Escape);
    key(studio, Key::F2);
    {
        const auto manifest = load_json(games / "demo" / "game.json");
        GF_CHECK(manifest.has_value());
        if (manifest) {
            const auto* items = manifest->find("items");
            GF_CHECK(items != nullptr && items->is_array() &&
                     items->size() == 2);
        }
    }
    key(studio, Key::Escape);
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("overview"));

    // Map editor: paint the start tile solid, then back to floor; add an NPC.
    key(studio, Key::F6);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("maps"));
    key(studio, Key::Enter);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("map editor"));
    draw(studio, canvas);
    press(studio, U']'); // palette "." -> "#"
    key(studio, Key::Space);
    press(studio, U's'); // save the map
    {
        const auto map = load_json(games / "demo" / "maps" / "start.json");
        GF_CHECK(map.has_value());
        if (map) {
            const auto* tiles = map->find("tiles");
            GF_CHECK(tiles != nullptr && tiles->is_array() &&
                     tiles->size() == 10);
            if (tiles && tiles->size() == 10) {
                const std::string row = std::string((*tiles)[2].as_string());
                GF_CHECK_EQ(row.size(), std::size_t{16});
                GF_CHECK_EQ(row[2], '#');
            }
        }
    }
    press(studio, U'['); // palette "#" -> "."
    key(studio, Key::Space);
    press(studio, U's');
    {
        const auto map = load_json(games / "demo" / "maps" / "start.json");
        if (map) {
            const auto* tiles = map->find("tiles");
            if (tiles && tiles->size() == 10) {
                const std::string row = std::string((*tiles)[2].as_string());
                GF_CHECK_EQ(row[2], '.');
            }
        }
    }
    press(studio, U'3'); // NPC tool
    key(studio, Key::Right);
    key(studio, Key::Right);
    key(studio, Key::Right);
    key(studio, Key::Enter); // add NPC at (5, 2) -> opens the entity form
    GF_CHECK_EQ(studio.current_screen_name(), std::string("form"));
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("map editor"));
    press(studio, U's');
    {
        const auto map = load_json(games / "demo" / "maps" / "start.json");
        GF_CHECK(map.has_value());
        if (map) {
            const auto* npcs = map->find("npcs");
            GF_CHECK(npcs != nullptr && npcs->is_array() && npcs->size() == 2);
            if (npcs && npcs->size() == 2) {
                const auto& added = (*npcs)[1];
                GF_CHECK(added.find("x") != nullptr &&
                         added.find("x")->as_int() == 5);
            }
        }
    }
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("maps"));
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("overview"));

    // Script editor: insert a line and save.
    key(studio, Key::F7);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("scripts"));
    key(studio, Key::Enter);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("script editor"));
    draw(studio, canvas);
    press(studio, U'i');
    type(studio, "say \"Narrator\" \"Written by the test.\"");
    key(studio, Key::Enter);
    press(studio, U's');
    {
        std::ifstream input(games / "demo" / "scripts" / "intro.gfs",
                            std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(input)),
                               std::istreambuf_iterator<char>());
        GF_CHECK(text.find("Written by the test.") != std::string::npos);
    }
    key(studio, Key::Escape);
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("overview"));

    // Validate, pack and load the result with the real content packager.
    key(studio, Key::F3);
    GF_CHECK(studio.last_action_ok());
    key(studio, Key::F4);
    GF_CHECK(studio.last_action_ok());
    const fs::path packed = games / "demo.zip";
    GF_CHECK(fs::is_regular_file(packed));
    {
        auto loaded = Package::load(packed);
        GF_CHECK(loaded.has_value());
        if (loaded) {
            GF_CHECK_EQ(loaded->manifest().title,
                        std::string("Demo Game Deluxe"));
            GF_CHECK_EQ(loaded->manifest().items.size(), std::size_t{2});
            auto compiled = gf::game::script::compile_all(*loaded);
            GF_CHECK(compiled.has_value());
        }
    }

    // Playtest hand-off: outcome plus a loadable package path.
    key(studio, Key::F5);
    GF_CHECK(studio.last_action_ok());
    GF_CHECK(studio.take_outcome() == StudioOutcome::PlayPackage);
    const auto play = studio.take_play_package();
    GF_CHECK(play.has_value() && fs::is_regular_file(*play));
    if (play) {
        auto loaded = Package::load(*play);
        GF_CHECK(loaded.has_value());
    }
    GF_CHECK(studio.take_outcome() == StudioOutcome::None);

    remove_root(root);
}

GF_TEST(studio_mouse_click_paints_map_cells) {
    const fs::path root = make_temp_root();
    const fs::path games = root / "games";
    Canvas canvas(100, 32);
    Studio studio(gf::game::StudioConfig{.root = root, .games_dir = games});
    draw(studio, canvas);
    create_project(studio, "clicky", "Clicky");
    draw(studio, canvas);

    key(studio, Key::F6);
    key(studio, Key::Enter);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("map editor"));
    draw(studio, canvas);
    // The map grid starts at terminal (1, 4) for a 100x32 canvas. Cell (3, 4)
    // maps to map tile (2, 0), a wall. The initial palette tile is the first
    // non-solid legend entry ("."), so clicking twice paints a floor tile and
    // unsaved changes appear.
    click_twice(studio, 3, 4);
    GF_CHECK(studio.dirty());
    key(studio, Key::Escape); // unsaved map -> confirm
    key(studio, Key::Down);   // Discard
    key(studio, Key::Enter);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("maps"));
    GF_CHECK(!studio.dirty());

    remove_root(root);
}

GF_TEST(studio_unsaved_changes_quit_confirmation) {
    const fs::path root = make_temp_root();
    const fs::path games = root / "games";
    Canvas canvas(100, 32);
    Studio studio(gf::game::StudioConfig{.root = root, .games_dir = games});
    draw(studio, canvas);
    create_project(studio, "dirty", "Dirty");
    key(studio, Key::F7);
    key(studio, Key::Enter);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("script editor"));
    press(studio, U'i');
    type(studio, "notify \"unsaved\"");
    key(studio, Key::Enter);
    GF_CHECK(studio.dirty());

    key(studio, Key::F10);   // unsaved changes dialog
    key(studio, Key::Escape); // cancel
    GF_CHECK(studio.take_outcome() == StudioOutcome::None);
    GF_CHECK(studio.dirty());
    GF_CHECK(studio.has_project());

    key(studio, Key::F10);
    key(studio, Key::Down); // "Discard and quit"
    key(studio, Key::Enter);
    GF_CHECK(studio.take_outcome() == StudioOutcome::Quit);
    GF_CHECK(studio.take_outcome() == StudioOutcome::None);

    remove_root(root);
}

GF_TEST(studio_rejects_invalid_project_id) {
    const fs::path root = make_temp_root();
    const fs::path games = root / "games";
    Canvas canvas(100, 32);
    Studio studio(gf::game::StudioConfig{.root = root, .games_dir = games});
    draw(studio, canvas);

    press(studio, U'n');
    type(studio, "Bad Id");
    key(studio, Key::Enter);
    GF_CHECK(!studio.has_project());
    // The id prompt stays open; cancelling it leaves the project list intact.
    key(studio, Key::Escape);
    GF_CHECK_EQ(studio.current_screen_name(), std::string("project list"));

    create_project(studio, "good_id", "Good");
    GF_CHECK(studio.has_project());
    GF_CHECK(fs::is_regular_file(games / "good_id" / "game.json"));
    GF_CHECK(!fs::exists(games / "Bad Id"));

    remove_root(root);
}

GF_TEST(studio_validation_errors_are_reported) {
    const fs::path root = make_temp_root();
    const fs::path games = root / "games";
    Canvas canvas(100, 32);
    {
        Studio studio(gf::game::StudioConfig{.root = root,
                                            .games_dir = games});
        draw(studio, canvas);
        create_project(studio, "broken", "Broken");
        key(studio, Key::F10); // clean project -> quit
        GF_CHECK(studio.take_outcome() == StudioOutcome::Quit);
    }
    // Remove the only starting item definition but keep the player's count.
    {
        auto manifest = load_json(games / "broken" / "game.json");
        GF_CHECK(manifest.has_value());
        if (manifest) {
            for (auto& [name, value] : manifest->object_items()) {
                if (name == "items") {
                    value = gf::json::Value::make_array();
                }
            }
            save_json(games / "broken" / "game.json", *manifest);
        }
    }
    {
        Studio studio(gf::game::StudioConfig{.root = root,
                                            .games_dir = games});
        draw(studio, canvas);
        key(studio, Key::Enter); // open the only project
        GF_CHECK(studio.has_project());
        key(studio, Key::F3);
        GF_CHECK(!studio.last_action_ok());
        GF_CHECK(studio.last_action_message().find("not defined") !=
                 std::string::npos);
        draw(studio, canvas);
        GF_CHECK(canvas.to_plain().find("Problems found") !=
                 std::string::npos);
        key(studio, Key::Escape);
    }
    remove_root(root);
}
