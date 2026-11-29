#include "game/content.hpp"
#include "game/script.hpp"
#include "game/session.hpp"
#include "game/save.hpp"
#include "core/json.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "framework.hpp"

namespace {

struct Fixture {
    Fixture(gf::game::Package loaded_package,
            std::map<std::string, gf::game::script::ProgramPtr, std::less<>>
                loaded_programs,
            std::filesystem::path root)
        : package(std::move(loaded_package)),
          programs(std::move(loaded_programs)),
          saves_root(std::move(root)) {}

    gf::game::Package package;
    std::map<std::string, gf::game::script::ProgramPtr, std::less<>> programs;
    std::filesystem::path saves_root;
    gf::game::SessionConfig config;
};

std::unique_ptr<Fixture> make_fixture(const char* package_path, bool trust_exec,
                                      std::uint32_t seed) {
    auto package = gf::game::Package::load(package_path);
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("failed to load ") + package_path + ":\n" +
                         package.error());
    }
    auto programs = gf::game::script::compile_all(*package);
    if (!programs) {
        gftest::fail(__FILE__, __LINE__, programs.error());
    }
    auto root =
        std::filesystem::temp_directory_path() / "glyphforge_test_saves";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    auto fixture = std::make_unique<Fixture>(
        std::move(*package), std::move(*programs), std::move(root));
    fixture->config.package = &fixture->package;
    fixture->config.programs = &fixture->programs;
    fixture->config.saves_root = fixture->saves_root;
    fixture->config.instant_text = true;
    fixture->config.seed = seed;
    fixture->config.trust.exec = trust_exec;
    return fixture;
}

std::optional<gf::game::Action> parse_action(std::string_view name) {
    if (name == "up") {
        return gf::game::Action::Up;
    }
    if (name == "down") {
        return gf::game::Action::Down;
    }
    if (name == "left") {
        return gf::game::Action::Left;
    }
    if (name == "right") {
        return gf::game::Action::Right;
    }
    if (name == "confirm" || name == "enter") {
        return gf::game::Action::Confirm;
    }
    if (name == "cancel" || name == "esc") {
        return gf::game::Action::Cancel;
    }
    if (name == "menu" || name == "pause") {
        return gf::game::Action::Menu;
    }
    if (name == "pageup") {
        return gf::game::Action::PageUp;
    }
    if (name == "pagedown") {
        return gf::game::Action::PageDown;
    }
    if (name == "theme") {
        return gf::game::Action::ToggleTheme;
    }
    return std::nullopt;
}

std::vector<gf::game::Action> read_replay(const char* path) {
    std::ifstream input(path);
    if (!input) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("cannot open replay ") + path);
    }
    std::vector<gf::game::Action> actions;
    std::string line;
    while (std::getline(input, line)) {
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos) {
            continue;
        }
        const auto last = line.find_last_not_of(" \t\r");
        line = line.substr(first, last - first + 1);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const auto space = line.find(' ');
        const std::string name =
            space == std::string::npos ? line : line.substr(0, space);
        const auto action = parse_action(name);
        if (!action) {
            gftest::fail(__FILE__, __LINE__,
                         std::string("unknown replay action ") + name);
        }
        actions.push_back(*action);
    }
    return actions;
}

void play_actions(gf::game::Session& session,
                  const std::vector<gf::game::Action>& actions) {
    for (const auto action : actions) {
        session.action(action);
        session.tick(1000);
    }
}

void confirm_n(gf::game::Session& session, int count) {
    for (int index = 0; index < count; ++index) {
        session.action(gf::game::Action::Confirm);
        session.tick(100);
    }
}

} // namespace

GF_TEST(session_new_game_runs_intro) {
    auto fixture = make_fixture("games/tutorial.zip", false, 42);
    gf::game::Session session(fixture->config);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Title));
    session.new_game();
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Dialogue));
    GF_CHECK_EQ(session.current_map().id, std::string("garden"));
    GF_CHECK_EQ(session.player_x(), 4);
    GF_CHECK_EQ(session.player_y(), 6);
    confirm_n(session, 3);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Explore));
    GF_CHECK(session.flags().contains("intro_seen"));
}

GF_TEST(session_save_and_load_restores_position) {
    auto fixture = make_fixture("games/tutorial.zip", false, 42);
    gf::game::Session session(fixture->config);
    session.new_game();
    confirm_n(session, 3);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Explore));

    // Walk two tiles north.
    session.action(gf::game::Action::Up);
    session.action(gf::game::Action::Up);
    GF_CHECK_EQ(session.player_y(), 4);

    // Pause -> Save -> slot 1.
    session.action(gf::game::Action::Menu);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Pause));
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::SaveMenu));
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Pause));

    gf::game::SaveStore store(fixture->saves_root, "tutorial");
    GF_CHECK(store.any_save());
    GF_CHECK(store.slots()[0].exists);

    // Resume, walk back south, then load slot 1: position must be restored.
    session.action(gf::game::Action::Menu);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Explore));
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    GF_CHECK_EQ(session.player_y(), 6);

    session.action(gf::game::Action::Menu);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::LoadMenu));
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Explore));
    GF_CHECK_EQ(session.player_y(), 4);
    GF_CHECK_EQ(session.player_x(), 4);
}

GF_TEST(session_pause_menu_and_status_screens_are_reachable) {
    auto fixture = make_fixture("games/tutorial.zip", false, 42);
    gf::game::Session session(fixture->config);
    session.new_game();
    confirm_n(session, 3);
    session.action(gf::game::Action::Menu);
    // Items
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Items));
    session.action(gf::game::Action::Menu);
    // Status
    session.action(gf::game::Action::Down);
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Status));
    session.action(gf::game::Action::Menu);
    // Theme toggle works from the pause menu.
    const auto before = session.theme();
    session.action(gf::game::Action::ToggleTheme);
    GF_CHECK(session.theme() != before);
    GF_CHECK(session.consume_theme_change());
}

GF_TEST(session_replay_completes_tutorial) {
    auto fixture = make_fixture("games/tutorial.zip", false, 3);
    gf::game::Session session(fixture->config);
    play_actions(session, read_replay("tests/replay/tutorial_full.txt"));
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Title));
    GF_CHECK(session.flags().contains("slime_beaten"));
    GF_CHECK_EQ(session.last_battle_result(), std::string("win"));
    const auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        const auto* state = snapshot->find("state");
        GF_CHECK(state != nullptr && state->is_string());
    }
}

GF_TEST(session_replay_completes_emberfall_quest) {
    auto fixture = make_fixture("games/emberfall.zip", true, 7);
    gf::game::Session session(fixture->config);
    play_actions(session, read_replay("tests/replay/emberfall_full.txt"));
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Title));
    GF_CHECK(session.flags().contains("quest_done"));
    GF_CHECK(session.flags().contains("warden_defeated"));
    GF_CHECK(session.player().level >= 2);
    GF_CHECK_EQ(session.player().hp, session.player().max_hp);
}

GF_TEST(session_exec_runs_with_permission) {
    auto fixture = make_fixture("games/emberfall.zip", true, 13);
    gf::game::Session session(fixture->config);
    session.new_game();
    confirm_n(session, 3);
    for (int index = 0; index < 4; ++index) {
        session.action(gf::game::Action::Left);
    }
    session.action(gf::game::Action::Up);
    session.action(gf::game::Action::Confirm);
    confirm_n(session, 2); // two lines, then exec output
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::CommandOutput));
    session.action(gf::game::Action::Confirm); // close output -> verdict line
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Dialogue));
    session.action(gf::game::Action::Confirm); // finish script
    const auto snapshot = gf::json::parse(session.debug_snapshot());
    GF_CHECK(snapshot.has_value());
    if (snapshot) {
        const auto* exit_code = snapshot->find("exec_exit");
        GF_CHECK(exit_code != nullptr && exit_code->is_number());
        GF_CHECK_EQ(exit_code->as_int(-1), static_cast<std::int64_t>(0));
    }
}

GF_TEST(session_exec_is_blocked_without_permission) {
    auto fixture = make_fixture("games/emberfall.zip", false, 11);
    gf::game::Session session(fixture->config);
    session.new_game();
    confirm_n(session, 3); // intro narration
    // Walk from (12,9) to (8,9), face north at the Oracle (8,8), talk.
    for (int index = 0; index < 4; ++index) {
        session.action(gf::game::Action::Left);
    }
    session.action(gf::game::Action::Up); // blocked by the Oracle, faces north
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Dialogue));
    confirm_n(session, 2); // two Oracle lines, then the blocked exec
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::CommandOutput));
    // Dismissing the output continues into the harmless fallback dialogue.
    session.action(gf::game::Action::Confirm);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Dialogue));
    confirm_n(session, 1);
    GF_CHECK_EQ(static_cast<int>(session.state()),
                static_cast<int>(gf::game::SessionState::Explore));
}
