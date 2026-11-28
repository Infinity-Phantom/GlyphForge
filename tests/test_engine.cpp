// Headless tests for the GlyphForge engine. No terminal is required.
#include "engine/canvas.hpp"
#include "engine/content.hpp"
#include "engine/game.hpp"
#include "engine/json.hpp"
#include "engine/terminal.hpp"
#include "engine/utf8.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(condition)) {                                                  \
            ++g_failures;                                                    \
            std::cerr << "CHECK FAILED " << __FILE__ << ":" << __LINE__     \
                      << "  " #condition "\n";                               \
        }                                                                    \
    } while (0)

#define CHECK_EQ(actual, expected)                                           \
    do {                                                                     \
        ++g_checks;                                                          \
        const auto& actual_value = (actual);                                 \
        const auto& expected_value = (expected);                             \
        if (!(actual_value == expected_value)) {                             \
            ++g_failures;                                                    \
            std::cerr << "CHECK_EQ FAILED " << __FILE__ << ":" << __LINE__  \
                      << "  " #actual " == " #expected "\n";                 \
        }                                                                    \
    } while (0)

void press(gf::Game& game, gf::Key key) {
    game.handle_key(gf::KeyEvent::special(key));
}

void type(gf::Game& game, char32_t ch) {
    game.handle_key(gf::KeyEvent::character(ch));
}

void walk(gf::Game& game, gf::Key key, int steps) {
    for (int i = 0; i < steps; ++i) {
        press(game, key);
    }
}

int healing_items(const gf::Game& game) {
    return game.item_count("herb") + game.item_count("tonic");
}

void auto_battle(gf::Game& game) {
    int guard = 0;
    while (game.mode() == gf::GameMode::Battle && guard++ < 200) {
        if (game.battle().awaiting_finish) {
            press(game, gf::Key::Enter);
            break;
        }
        if (game.player().hp <= 10 && healing_items(game) > 0) {
            while (game.battle().selection != 2) {
                press(game, gf::Key::Right);
            }
            press(game, gf::Key::Enter);
        } else {
            while (game.battle().selection != 0) {
                press(game, gf::Key::Left);
            }
            press(game, gf::Key::Enter);
        }
    }
}

std::string render(const gf::Game& game, int width = 100, int height = 30) {
    gf::Canvas canvas(width, height);
    game.draw(canvas);
    return canvas.to_plain();
}

void test_utf8() {
    CHECK_EQ(gf::display_width("abc"), 3);
    CHECK_EQ(gf::display_width("中文"), 4);
    CHECK_EQ(gf::display_width("a中b"), 4);
    CHECK_EQ(gf::display_width("e\u0301"), 1);
    CHECK_EQ(gf::display_width(gf::utf8_encode(0x1F600)), 2);
    CHECK_EQ(gf::utf8_decode("中").size(), 1u);
    CHECK_EQ(gf::utf8_encode(gf::utf8_decode("混合 text")), "混合 text");

    const auto wrapped = gf::wrap_text("abcdef", 3);
    CHECK_EQ(wrapped.size(), 2u);
    CHECK(wrapped.size() == 2 && wrapped[0] == "abc" && wrapped[1] == "def");

    const auto cjk = gf::wrap_text("一二三四五", 4);
    CHECK(cjk.size() >= 2);
    for (const auto& line : cjk) {
        CHECK(gf::display_width(line) <= 4);
    }

    const auto paragraphs = gf::wrap_text("a\n\nb", 10);
    CHECK_EQ(paragraphs.size(), 3u);
    CHECK(paragraphs[1].empty());

    CHECK_EQ(gf::display_width(gf::truncate_width("中文测试", 6, true)), 6);
    CHECK_EQ(gf::display_width(gf::pad_width("a中", 6)), 6);
    CHECK_EQ(gf::truncate_width("abcdef", 4, false), "abcd");
}

void test_json() {
    std::string error;
    auto value = gf::json::parse(R"({
        // comment
        "name": "灯",
        "count": 3,
        "flag": true,
        "list": [1, 2, 3.5, null],
        "escaped": "a\nb"
    })",
                                &error);
    CHECK(value.has_value());
    if (value) {
        CHECK(value->is_object());
        CHECK_EQ(value->find("name")->as_string(), "灯");
        CHECK_EQ(value->find("count")->as_int(), 3);
        CHECK_EQ(value->find("list")->size(), 4u);
        CHECK_EQ(value->find("escaped")->as_string(), "a\nb");
        const std::string dumped = gf::json::dump(*value, 2);
        auto roundtrip = gf::json::parse(dumped, &error);
        CHECK(roundtrip.has_value());
        if (roundtrip) {
            CHECK_EQ(roundtrip->find("name")->as_string(), "灯");
            CHECK_EQ(roundtrip->find("list")->size(), 4u);
        }
    }

    auto duplicate = gf::json::parse(R"({"a": 1, "a": 2})", &error);
    CHECK(!duplicate.has_value());
    CHECK(error.find("duplicate") != std::string::npos);

    auto trailing = gf::json::parse("[1, 2,]", &error);
    CHECK(!trailing.has_value());

    auto unicode = gf::json::parse(R"("\u4e2d\u6587")", &error);
    CHECK(unicode.has_value());
    CHECK(unicode && unicode->as_string() == "中文");

    auto bad = gf::json::parse("{", &error);
    CHECK(!bad.has_value());
    CHECK(error.find("line") != std::string::npos);
}

void test_canvas() {
    gf::Style style;
    style.fg = gf::Color::rgb(255, 255, 255);
    style.bg = gf::Color::rgb(0, 0, 0);
    gf::Canvas canvas(20, 5);
    canvas.clear(style);
    canvas.put_text(1, 1, "中文abc", style);
    canvas.box(0, 3, 20, 2, style);
    const std::string plain = canvas.to_plain();
    std::size_t line_start = 0;
    int line_number = 0;
    while (line_start <= plain.size()) {
        const std::size_t line_end = plain.find('\n', line_start);
        const std::string line = plain.substr(
            line_start, line_end == std::string::npos
                            ? std::string::npos
                            : line_end - line_start);
        CHECK_EQ(gf::display_width(line), 20);
        ++line_number;
        if (line_end == std::string::npos) {
            break;
        }
        line_start = line_end + 1;
    }
    CHECK_EQ(line_number, 5);
    CHECK(plain.find("中文abc") != std::string::npos);

    // Overwriting half of a wide glyph must not leave a broken continuation.
    canvas.put(2, 1, "X", style);
    const std::string plain2 = canvas.to_plain();
    CHECK(plain2.find("中") == std::string::npos);
    CHECK(plain2.find("X文abc") != std::string::npos);
    CHECK_EQ(gf::display_width(plain2.substr(0, plain2.find('\n'))), 20);
}

gf::LoadResult load_demo() {
    return gf::load_game("games/demo");
}

void test_content() {
    auto loaded = load_demo();
    CHECK(loaded.ok());
    if (!loaded.data) {
        return;
    }
    CHECK_EQ(loaded.data->id, "emberfall");
    CHECK_EQ(loaded.data->maps.size(), 3u);
    CHECK_EQ(loaded.data->items.size(), 4u);
    CHECK_EQ(loaded.data->enemies.size(), 3u);
    CHECK(loaded.data->map("village") != nullptr);
    CHECK(loaded.data->tile_at(*loaded.data->map("village"), 12, 7) != nullptr);
    CHECK(loaded.data->tile_at(*loaded.data->map("village"), 12, 7)->walkable);
    CHECK(!loaded.data->tile_at(*loaded.data->map("village"), 0, 0)->walkable);
    CHECK(!loaded.errors.size());

    auto missing = gf::load_game("games/does-not-exist");
    CHECK(!missing.ok());
    CHECK(!missing.errors.empty());
}

void test_game_flow(const std::filesystem::path& temp_root) {
    auto loaded = load_demo();
    CHECK(loaded.ok());
    if (!loaded.ok()) {
        return;
    }
    const auto save_dir = temp_root / "saves";
    gf::Game game(loaded.data, save_dir);
    game.set_viewport(100, 30);
    game.set_random_seed(1234);

    CHECK_EQ(game.mode(), gf::GameMode::Title);
    CHECK_EQ(game.title_selection(), 0);
    CHECK(render(game).find("GLYPHFORGE") != std::string::npos);

    game.start_new();
    CHECK_EQ(game.mode(), gf::GameMode::Explore);
    CHECK(game.map() != nullptr);
    CHECK_EQ(game.map_id(), "village");
    CHECK_EQ(game.player().x, 12);
    CHECK_EQ(game.player().y, 7);
    CHECK_EQ(game.item_count("herb"), 2);

    std::string frame = render(game);
    CHECK(frame.find('@') != std::string::npos);
    CHECK(frame.find("灰烬村") != std::string::npos);

    // Inventory overlay.
    type(game, 'i');
    CHECK_EQ(game.mode(), gf::GameMode::Inventory);
    frame = render(game);
    CHECK(frame.find("行囊") != std::string::npos);
    CHECK(frame.find("苦叶草") != std::string::npos);
    press(game, gf::Key::Escape);
    CHECK_EQ(game.mode(), gf::GameMode::Explore);

    // Move three north, face the elder, and interact.
    press(game, gf::Key::Up);
    press(game, gf::Key::Up);
    press(game, gf::Key::Up);
    CHECK_EQ(game.player().x, 12);
    CHECK_EQ(game.player().y, 4);
    press(game, gf::Key::Left); // elder at 11,4 blocks the move
    CHECK_EQ(game.mode(), gf::GameMode::Explore);
    type(game, 'e');
    CHECK_EQ(game.mode(), gf::GameMode::Dialogue);
    CHECK(game.dialogue().speaker == "守灯人·弥拉");
    frame = render(game);
    CHECK(frame.find("守灯人·弥拉") != std::string::npos);

    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Dialogue);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Choice);
    frame = render(game);
    CHECK(frame.find("答应她") != std::string::npos);
    CHECK(frame.find("再考虑一下") != std::string::npos);

    press(game, gf::Key::Enter); // accept the first option
    CHECK_EQ(game.mode(), gf::GameMode::Dialogue);
    CHECK(game.flag_set("quest_started"));
    CHECK_EQ(game.variable("quest_stage"), 1);
    CHECK_EQ(game.item_count("herb"), 4);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Explore);
    CHECK(!game.event_running());

    // Pause menu renders.
    press(game, gf::Key::Escape);
    CHECK_EQ(game.mode(), gf::GameMode::Pause);
    frame = render(game);
    CHECK(frame.find("暂停") != std::string::npos);
    press(game, gf::Key::Escape);
    CHECK_EQ(game.mode(), gf::GameMode::Explore);

    // Walk through the east door to the forest.
    press(game, gf::Key::Down); // 12,5
    for (int i = 0; i < 10; ++i) {
        press(game, gf::Key::Right); // to 22,5
    }
    CHECK_EQ(game.player().x, 22);
    CHECK_EQ(game.player().y, 5);
    press(game, gf::Key::Down);  // 22,6
    press(game, gf::Key::Right); // exit tile -> emberwood
    CHECK_EQ(game.map_id(), "emberwood");
    CHECK_EQ(game.mode(), gf::GameMode::Explore);
    CHECK_EQ(game.player().x, 2);
    CHECK_EQ(game.player().y, 9);

    frame = render(game);
    CHECK(frame.find("余烬林") != std::string::npos);

    // Save, move, then load back.
    CHECK(game.save_progress());
    CHECK(game.has_save());
    CHECK(std::filesystem::exists(game.save_path()));
    const int saved_x = game.player().x;
    const int saved_y = game.player().y;
    press(game, gf::Key::Right);
    press(game, gf::Key::Right);
    CHECK_EQ(game.player().x, saved_x + 2);
    CHECK(game.load_progress());
    CHECK_EQ(game.player().x, saved_x);
    CHECK_EQ(game.player().y, saved_y);
    CHECK_EQ(game.map_id(), "emberwood");

    // Walk to the mossling encounter; encounter triggers fire on entry.
    for (int i = 0; i < 6; ++i) {
        press(game, gf::Key::Up); // 2,9 -> 2,3
    }
    CHECK_EQ(game.player().x, 2);
    CHECK_EQ(game.player().y, 3);
    for (int i = 0; i < 6; ++i) {
        press(game, gf::Key::Right); // enter the trigger tile at 8,3
    }
    CHECK_EQ(game.player().x, 8);
    CHECK_EQ(game.mode(), gf::GameMode::Battle);
    CHECK(game.battle().active);
    CHECK_EQ(game.battle().enemy_id, "mossling");
    frame = render(game);
    CHECK(frame.find("苔藓团子") != std::string::npos);
    CHECK(frame.find("攻击") != std::string::npos);

    for (int i = 0; i < 12 && game.mode() == gf::GameMode::Battle; ++i) {
        if (game.battle().awaiting_finish) {
            press(game, gf::Key::Enter);
            break;
        }
        press(game, gf::Key::Enter); // attack
    }
    CHECK_EQ(game.mode(), gf::GameMode::Explore);
    CHECK(game.flag_set("defeated:mossling"));
    CHECK(game.player().xp > 0 || game.player().level > 1);

    // Save the post-battle state, then continue from the title screen.
    CHECK(game.save_progress());
    CHECK(game.has_save());
    gf::Game resumed(loaded.data, save_dir);
    resumed.set_viewport(100, 30);
    press(resumed, gf::Key::Down); // select "continue"
    CHECK_EQ(resumed.title_selection(), 1);
    press(resumed, gf::Key::Enter);
    CHECK_EQ(resumed.mode(), gf::GameMode::Explore);
    CHECK_EQ(resumed.map_id(), "emberwood");
    CHECK(resumed.flag_set("quest_started"));
    CHECK(resumed.flag_set("defeated:mossling"));
    const auto entries = resumed.item_count("herb") +
                         resumed.item_count("tonic") +
                         resumed.item_count("charm");
    CHECK(entries >= 0);

    // Rendering at the minimum supported size must not crash.
    gf::Canvas small(50, 14);
    resumed.draw(small);
    CHECK(!small.to_plain().empty());
}

void test_demo_playthrough(const std::filesystem::path& temp_root) {
    auto loaded = load_demo();
    CHECK(loaded.ok());
    if (!loaded.ok()) {
        return;
    }
    gf::Game game(loaded.data, temp_root / "playthrough_saves");
    game.set_viewport(100, 30);
    game.set_random_seed(20261128);
    game.start_new();

    walk(game, gf::Key::Up, 3);
    press(game, gf::Key::Left);
    type(game, 'e');
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    CHECK(game.flag_set("quest_started"));

    press(game, gf::Key::Down);
    walk(game, gf::Key::Right, 10);
    press(game, gf::Key::Down);
    press(game, gf::Key::Right);
    CHECK_EQ(game.map_id(), "emberwood");

    walk(game, gf::Key::Up, 6);
    walk(game, gf::Key::Right, 6);
    CHECK_EQ(game.mode(), gf::GameMode::Battle);
    auto_battle(game);
    CHECK_EQ(game.mode(), gf::GameMode::Explore);

    walk(game, gf::Key::Down, 2);
    walk(game, gf::Key::Right, 3);
    type(game, 'e');
    CHECK_EQ(game.mode(), gf::GameMode::Dialogue);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Choice);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.item_count("charm"), 1);

    walk(game, gf::Key::Down, 5);
    walk(game, gf::Key::Right, 9);
    CHECK_EQ(game.mode(), gf::GameMode::Battle);
    auto_battle(game);
    CHECK_EQ(game.mode(), gf::GameMode::Explore);

    walk(game, gf::Key::Left, 7);
    walk(game, gf::Key::Up, 11);
    CHECK_EQ(game.map_id(), "ruins");

    walk(game, gf::Key::Up, 8);
    type(game, 'e');
    CHECK_EQ(game.mode(), gf::GameMode::Dialogue);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Battle);
    auto_battle(game);

    int guard = 0;
    while ((game.mode() == gf::GameMode::Dialogue ||
            game.mode() == gf::GameMode::Battle) &&
           guard++ < 20) {
        press(game, gf::Key::Enter);
    }
    CHECK_EQ(game.mode(), gf::GameMode::Ending);
    CHECK(game.flag_set("shade_defeated"));
    CHECK_EQ(game.item_count("ember_lantern"), 1);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Title);
}

void test_invalid_package(const std::filesystem::path& temp_root) {
    const auto dir = temp_root / "bad_game";
    std::filesystem::create_directories(dir);
    {
        std::ofstream out(dir / "game.json");
        out << R"({"id": "broken", "title": "Broken"})";
    }
    auto loaded = gf::load_game(dir);
    CHECK(!loaded.ok());
    CHECK(!loaded.errors.empty());
    CHECK(std::filesystem::exists(dir / "game.json"));
}

void write_file(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

void test_ending_and_custom_package(const std::filesystem::path& temp_root) {
    const auto dir = temp_root / "ending_game";
    write_file(dir / "game.json", R"({
        "format": 1,
        "id": "endingtest",
        "title": "结局预览",
        "start_map": "test",
        "start_pos": [1, 1],
        "tiles": {
            ".": { "glyph": ".", "color": "gray", "bg": "#0d1117", "walkable": true },
            "#": { "glyph": "#", "color": "gray", "bg": "#171d26", "walkable": false }
        },
        "player": { "name": "旅人", "glyph": "@", "max_hp": 10, "atk": 2, "def": 1 }
    })");
    write_file(dir / "maps" / "test.json", R"({
        "id": "test",
        "name": "测试地图",
        "tiles": ["###", "#.#", "###"],
        "on_enter": [
            {
                "op": "ending",
                "title": "灯火重燃",
                "text": "你带着余烬灯走出遗迹。\n\n冬天不会把村子吹灭了。"
            }
        ]
    })");

    auto loaded = gf::load_game(dir);
    CHECK(loaded.ok());
    if (!loaded.ok()) {
        return;
    }
    gf::Game game(loaded.data, temp_root / "ending_saves");
    game.set_viewport(76, 24);
    game.start_new();
    CHECK_EQ(game.mode(), gf::GameMode::Ending);
    const std::string frame = render(game, 76, 24);
    CHECK(frame.find("灯火重燃") != std::string::npos);
    CHECK(frame.find("旅程结束") != std::string::npos);
    CHECK(frame.find("冬天不会把村子吹灭了") != std::string::npos);
    press(game, gf::Key::Enter);
    CHECK_EQ(game.mode(), gf::GameMode::Title);
}

} // namespace

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp_root =
        std::filesystem::temp_directory_path() /
        ("glyphforge_tests_" + std::to_string(stamp));
    std::error_code error;
    std::filesystem::remove_all(temp_root, error);
    std::filesystem::create_directories(temp_root, error);

    test_utf8();
    test_json();
    test_canvas();
    test_content();
    test_game_flow(temp_root);
    test_demo_playthrough(temp_root);
    test_invalid_package(temp_root);
    test_ending_and_custom_package(temp_root);

    std::filesystem::remove_all(temp_root, error);
    std::cout << (g_failures == 0 ? "PASS" : "FAIL") << ": " << g_checks
              << " checks, " << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
