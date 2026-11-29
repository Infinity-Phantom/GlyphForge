#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/utf8.hpp"
#include "game/content.hpp"
#include "game/script.hpp"
#include "game/save.hpp"
#include "game/session.hpp"
#include "ui/audio.hpp"
#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

namespace gf::app {
namespace {

constexpr const char* kVersion = "1.0.0";

struct Options {
    std::optional<std::string> package_path;
    std::optional<gf::Theme> theme_override;
    bool trust = false;
    bool deny = false;
    bool check = false;
    std::optional<std::string> replay_file;
    bool frames = false;
    bool instant = false;
    std::uint32_t seed = 0;
    std::filesystem::path saves_root = "saves";
    bool help = false;
    bool version = false;
    std::string error;
};

Options parse_options(int argc, char** argv) {
    Options options;
    auto parse_uint = [](const std::string& text,
                         std::uint32_t& out) -> bool {
        try {
            std::size_t consumed = 0;
            const unsigned long long value = std::stoull(text, &consumed);
            if (consumed != text.size() || value > 0xFFFFFFFFull) {
                return false;
            }
            out = static_cast<std::uint32_t>(value);
            return true;
        } catch (...) {
            return false;
        }
    };
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        auto next = [&](std::string& out) -> bool {
            if (index + 1 >= argc) {
                options.error = std::format("missing value for {}", argument);
                return false;
            }
            out = argv[++index];
            return true;
        };
        if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else if (argument == "--version" || argument == "-V") {
            options.version = true;
        } else if (argument == "--trust") {
            options.trust = true;
        } else if (argument == "--deny-dangerous") {
            options.deny = true;
        } else if (argument == "--check") {
            options.check = true;
        } else if (argument == "--frames") {
            options.frames = true;
        } else if (argument == "--instant") {
            options.instant = true;
        } else if (argument == "--theme") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            if (value == "dark") {
                options.theme_override = gf::Theme::Dark;
            } else if (value == "light") {
                options.theme_override = gf::Theme::Light;
            } else {
                options.error = "--theme must be dark or light";
            }
        } else if (argument == "--replay") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.replay_file = value;
        } else if (argument == "--seed") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            if (!parse_uint(value, options.seed)) {
                options.error = "--seed expects a non-negative integer";
            }
        } else if (argument == "--saves") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.saves_root = value;
        } else if (!argument.empty() && argument[0] == '-') {
            options.error = std::format("unknown option {}", argument);
        } else if (!options.package_path) {
            options.package_path = argument;
        } else {
            options.error = "only one scenario path can be given";
        }
    }
    return options;
}

void print_usage() {
    std::printf(
        "GlyphForge %s - a pure-terminal, monochrome 2D RPG engine\n"
        "\n"
        "Usage:\n"
        "  glyphforge [scenario.zip] [options]\n"
        "\n"
        "Options:\n"
        "  --theme dark|light   force the colour theme\n"
        "  --trust              automatically allow dangerous scenario actions\n"
        "  --deny-dangerous     deny dangerous actions without asking\n"
        "  --check [scenario]   validate a scenario package and exit\n"
        "  --replay FILE        headless: replay actions from FILE\n"
        "  --frames             with --replay, print a plain-text frame per step\n"
        "  --instant            disable typewriter/waits (used by --replay)\n"
        "  --seed N             deterministic RNG seed (battles)\n"
        "  --saves DIR          save/config directory (default: saves)\n"
        "  -h, --help           show this help\n"
        "  -V, --version        show the version\n"
        "\n"
        "Without a scenario path, GlyphForge scans ./games/ and ./ for *.zip\n"
        "packages and shows an interactive scenario picker.\n"
        "\n"
        "Scenario authoring documentation: docs/scenario-format.md,\n"
        "docs/script-reference.md and docs/cookbook.md.\n",
        kVersion);
}

// --- shared drawing helpers ------------------------------------------------

const gf::Style kNormal{};
const gf::Style kInverse{false, false, false};
const gf::Style kBold{true, true, false};
const gf::Style kInverseBold{false, true, false};

void draw_bar_line(gf::Canvas& canvas, int row, std::string_view left,
                   std::string_view right) {
    canvas.fill(0, row, canvas.width(), 1, kInverse);
    canvas.text(2, row, gf::truncate_to_width(left, canvas.width() - 6),
                kInverseBold);
    const int right_width = std::min(gf::text_width(right), canvas.width() / 2);
    canvas.text(canvas.width() - right_width - 2, row,
                gf::truncate_to_width(right, right_width), kInverse);
}

void draw_wrapped(gf::Canvas& canvas, int x, int y, int width,
                  std::string_view text, const gf::Style& style,
                  int max_lines = 1000) {
    int row = y;
    int count = 0;
    for (const auto& line : gf::wrap_text(text, width)) {
        if (count >= max_lines || row >= canvas.height()) {
            break;
        }
        canvas.text(x, row, line, style);
        ++row;
        ++count;
    }
}

// --- interactive helpers ---------------------------------------------------

void draw_small_message(gf::Canvas& canvas, std::string_view title,
                        std::string_view message) {
    canvas.clear(kNormal);
    const int width = canvas.width();
    const int height = canvas.height();
    if (width < 40 || height < 10) {
        canvas.text(1, 1, gf::truncate_to_width(message, width - 2), kNormal);
        return;
    }
    const int box_width = std::min(width - 6, 76);
    const int box_height = std::min(height - 4, 16);
    const int x = (width - box_width) / 2;
    const int y = (height - box_height) / 2;
    canvas.box(x, y, box_width, box_height, kNormal, title, false);
    draw_wrapped(canvas, x + 3, y + 2, box_width - 6, message, kNormal,
                 box_height - 4);
    canvas.text(x + 2, y + box_height - 2,
                gf::truncate_to_width("Enter / Esc to continue", box_width - 4),
                kNormal);
}

std::optional<gf::game::Action> action_from_key(const gf::KeyEvent& key) {
    switch (key.key) {
    case gf::Key::Up:
        return gf::game::Action::Up;
    case gf::Key::Down:
        return gf::game::Action::Down;
    case gf::Key::Left:
        return gf::game::Action::Left;
    case gf::Key::Right:
        return gf::game::Action::Right;
    case gf::Key::Enter:
    case gf::Key::Space:
        return gf::game::Action::Confirm;
    case gf::Key::Escape:
        return gf::game::Action::Menu;
    case gf::Key::PageUp:
        return gf::game::Action::PageUp;
    case gf::Key::PageDown:
        return gf::game::Action::PageDown;
    case gf::Key::Char: {
        char32_t ch = key.ch;
        if (ch >= U'A' && ch <= U'Z') {
            ch += 32;
        }
        switch (ch) {
        case U'w':
        case U'k':
            return gf::game::Action::Up;
        case U's':
        case U'j':
            return gf::game::Action::Down;
        case U'a':
        case U'h':
            return gf::game::Action::Left;
        case U'd':
        case U'l':
            return gf::game::Action::Right;
        case U't':
            return gf::game::Action::ToggleTheme;
        case U' ':
            return gf::game::Action::Confirm;
        default:
            return std::nullopt;
        }
    }
    default:
        return std::nullopt;
    }
}

std::string options_theme_name(gf::Theme theme) {
    return theme == gf::Theme::Dark ? "dark" : "light";
}

gf::Theme theme_from_name(std::string_view name) {
    return name == "light" ? gf::Theme::Light : gf::Theme::Dark;
}

void show_error_screen(gf::Terminal& terminal, gf::Canvas& canvas,
                       gf::Theme theme, std::string_view title,
                       std::string_view message) {
    for (;;) {
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        draw_small_message(canvas, title, message);
        terminal.present(canvas, theme);
        const auto key = terminal.read_key(50);
        if (!key || key->key == gf::Key::Enter ||
            key->key == gf::Key::Escape || key->key == gf::Key::Space) {
            return;
        }
    }
}

// --- scenario picker -------------------------------------------------------

std::vector<std::filesystem::path> scan_scenarios() {
    std::vector<std::filesystem::path> result;
    std::error_code error;
    auto scan_directory = [&](const std::filesystem::path& directory) {
        if (!std::filesystem::is_directory(directory, error)) {
            return;
        }
        for (std::filesystem::directory_iterator iterator(directory, error),
             end;
             iterator != end && !error; iterator.increment(error)) {
            const auto& entry = *iterator;
            if (!entry.is_regular_file(error)) {
                continue;
            }
            if (entry.path().extension() != ".zip") {
                continue;
            }
            result.push_back(entry.path());
        }
    };
    scan_directory(std::filesystem::current_path());
    scan_directory(std::filesystem::current_path() / "games");
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

void draw_picker(gf::Canvas& canvas, gf::Theme theme,
                 const std::vector<std::filesystem::path>& packages,
                 int selected, std::string_view message) {
    canvas.clear(kNormal);
    const int width = canvas.width();
    const int height = canvas.height();
    draw_bar_line(canvas, 0, " GLYPHFORGE ",
                  std::format("theme: {}", options_theme_name(theme)));

    const int box_x = 2;
    const int box_y = 2;
    const int box_width = width - 4;
    const int box_height = height - 5;
    canvas.box(box_x, box_y, box_width, box_height, kNormal,
               " SELECT A SCENARIO ", false);
    canvas.text(box_x + 3, box_y + 2,
                "Packages found in ./games/ and the current directory:",
                kNormal);
    int row = box_y + 4;
    if (packages.empty()) {
        draw_wrapped(
            canvas, box_x + 3, row, box_width - 6,
            "No .zip scenarios found.\n\n"
            "Create a package (see docs/) and run: python "
            "tools/pack_game.py games/mygame\n\n"
            "Or launch with an explicit path: glyphforge path/to/game.zip",
            kNormal, box_height - 6);
    } else {
        const int visible = box_height - 7;
        const int start =
            std::clamp(selected - visible + 1, 0,
                       std::max(0, static_cast<int>(packages.size()) - visible));
        for (int offset = 0; offset < visible; ++offset) {
            const int index = start + offset;
            if (index >= static_cast<int>(packages.size())) {
                break;
            }
            const bool is_selected = index == selected;
            const gf::Style style = is_selected ? kInverse : kNormal;
            if (is_selected) {
                canvas.fill(box_x + 2, row, box_width - 4, 1, style);
            }
            const auto& path = packages[static_cast<std::size_t>(index)];
            std::string label =
                (is_selected ? "▸ " : "  ") + path.string();
            canvas.text(box_x + 3, row,
                        gf::truncate_to_width(label, box_width - 6), style);
            ++row;
        }
    }
    if (!message.empty()) {
        const int message_row = box_y + box_height - 3;
        canvas.fill(box_x + 2, message_row, box_width - 4, 1, kInverse);
        canvas.text(box_x + 3, message_row,
                    gf::truncate_to_width(message, box_width - 6), kInverse);
    }
    canvas.text(
        box_x + 2, box_y + box_height - 1,
        gf::truncate_to_width(
            "Enter load   Up/Down select   R rescan   Q quit", box_width - 4),
        kNormal);
}

std::optional<std::filesystem::path> run_picker(
    gf::Terminal& terminal, gf::Canvas& canvas, gf::Theme theme,
    std::string_view initial_message) {
    std::vector<std::filesystem::path> packages = scan_scenarios();
    int selected = 0;
    std::string message(initial_message);
    for (;;) {
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        if (selected >= static_cast<int>(packages.size())) {
            selected = std::max(0, static_cast<int>(packages.size()) - 1);
        }
        draw_picker(canvas, theme, packages, selected, message);
        terminal.present(canvas, theme);
        const auto key = terminal.read_key(60);
        if (!key) {
            continue;
        }
        if (key->key == gf::Key::Escape ||
            (key->key == gf::Key::Char &&
             (key->ch == U'q' || key->ch == U'Q'))) {
            return std::nullopt;
        }
        if (key->key == gf::Key::Up) {
            if (!packages.empty()) {
                selected = (selected - 1 + static_cast<int>(packages.size())) %
                           static_cast<int>(packages.size());
            }
            message.clear();
        } else if (key->key == gf::Key::Down) {
            if (!packages.empty()) {
                selected = (selected + 1) % static_cast<int>(packages.size());
            }
            message.clear();
        } else if (key->key == gf::Key::Char &&
                   (key->ch == U'r' || key->ch == U'R')) {
            packages = scan_scenarios();
            selected = 0;
            message.clear();
        } else if (key->key == gf::Key::Enter ||
                   key->key == gf::Key::Space) {
            if (!packages.empty()) {
                return packages[static_cast<std::size_t>(selected)];
            }
        }
    }
}

// --- consent screen --------------------------------------------------------

gf::game::TrustPolicy full_trust(const gf::game::Permissions& permissions) {
    gf::game::TrustPolicy trust;
    trust.exec = permissions.exec;
    trust.files_read =
        permissions.files == gf::game::Permissions::Files::Read ||
        permissions.files == gf::game::Permissions::Files::Write;
    trust.files_write =
        permissions.files == gf::game::Permissions::Files::Write;
    return trust;
}

gf::game::TrustPolicy deny_trust() {
    return {};
}

gf::game::TrustPolicy run_consent(gf::Terminal& terminal, gf::Canvas& canvas,
                                  gf::Theme theme,
                                  const gf::game::Package& package) {
    const auto& manifest = package.manifest();
    const auto permissions = manifest.permissions.describe();
    int selected = 1; // default to the safe choice
    const std::vector<std::string> choices = {
        "Allow dangerous actions for this session (unsafe)",
        "Deny dangerous actions and play sandboxed (recommended)"};
    for (;;) {
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        canvas.clear(kNormal);
        const int width = canvas.width();
        const int height = canvas.height();
        draw_bar_line(canvas, 0, " TRUST REQUIRED ", manifest.title);
        const int box_width = std::min(width - 6, 84);
        const int box_height = std::min(height - 4, 24);
        const int x = (width - box_width) / 2;
        const int y = (height - box_height) / 2;
        canvas.box(x, y, box_width, box_height, kNormal, "", false);
        int row = y + 2;
        canvas.text(x + 3, row,
                    gf::truncate_to_width(manifest.title, box_width - 6),
                    kBold);
        ++row;
        canvas.text(
            x + 3, row,
            gf::truncate_to_width(
                std::format("by {}  ·  {}",
                            manifest.author.empty() ? "unknown"
                                                    : manifest.author,
                            package.source_name()),
                box_width - 6),
            kNormal);
        row += 2;
        canvas.text(x + 3, row, "This scenario requests:", kBold);
        ++row;
        for (const auto& permission : permissions) {
            if (row >= y + box_height - 9) {
                break;
            }
            canvas.text(x + 5, row,
                        gf::truncate_to_width("• " + permission,
                                              box_width - 8),
                        kNormal);
            ++row;
        }
        row += 1;
        draw_wrapped(
            canvas, x + 3, row, box_width - 6,
            "Dangerous actions run with your user privileges. A malicious "
            "scenario could read, modify or delete your files, run arbitrary "
            "programs, or contact the network. Only allow scenarios you trust.",
            kNormal, 5);
        row = y + box_height - 6;
        for (int index = 0; index < 2; ++index) {
            const bool is_selected = index == selected;
            const gf::Style style = is_selected ? kInverse : kNormal;
            if (is_selected) {
                canvas.fill(x + 2, row, box_width - 4, 1, style);
            }
            canvas.text(x + 3, row,
                        gf::truncate_to_width(
                            choices[static_cast<std::size_t>(index)],
                            box_width - 6),
                        style);
            ++row;
        }
        canvas.text(x + 2, y + box_height - 2,
                    gf::truncate_to_width(
                        "Up/Down select   Enter confirm   Esc = sandboxed",
                        box_width - 4),
                    kNormal);
        terminal.present(canvas, theme);
        const auto key = terminal.read_key(60);
        if (!key) {
            continue;
        }
        if (key->key == gf::Key::Escape) {
            return deny_trust();
        }
        if (key->key == gf::Key::Up || key->key == gf::Key::Down) {
            selected = 1 - selected;
        } else if (key->key == gf::Key::Enter ||
                   key->key == gf::Key::Space) {
            return selected == 0 ? full_trust(manifest.permissions)
                                 : deny_trust();
        }
    }
}

// --- session loop ----------------------------------------------------------

enum class SessionOutcome { Quit, ScenarioMenu };

SessionOutcome run_session(gf::Terminal& terminal, gf::Canvas& canvas,
                           gf::game::Session& session,
                           const gf::game::Package& package, gf::Theme& theme,
                           gf::MusicPlayer& audio,
                           const std::filesystem::path& saves_root) {
    std::string active_music;
    auto apply_music = [&]() {
        while (auto command = session.take_music_command()) {
            if (command->kind == gf::game::MusicCommand::Kind::Stop) {
                audio.stop();
                active_music.clear();
                continue;
            }
            if (command->name == active_music && audio.playing()) {
                continue;
            }
            const auto* data = package.music_data(command->name);
            if (!data) {
                continue;
            }
            audio.stop();
            if (auto result = audio.play(*data, command->name); result) {
                active_music = command->name;
            } else {
                active_music.clear();
            }
        }
    };
    apply_music();

    using clock = std::chrono::steady_clock;
    auto last = clock::now();
    for (;;) {
        const auto now = clock::now();
        int elapsed = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now - last)
                .count());
        elapsed = std::clamp(elapsed, 0, 250);
        last = now;
        session.tick(elapsed);
        apply_music();
        if (session.consume_theme_change()) {
            theme = session.theme();
            gf::game::AppConfig config;
            config.theme = options_theme_name(theme);
            gf::game::save_config(saves_root, config);
            terminal.invalidate();
        }
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        session.draw(canvas);
        terminal.present(canvas, theme);
        const auto key = terminal.read_key(24);
        if (key) {
            if (key->key == gf::Key::Escape &&
                session.state() == gf::game::SessionState::Title) {
                return SessionOutcome::ScenarioMenu;
            }
            if (const auto action = action_from_key(*key)) {
                session.action(*action);
            }
        }
        if (terminal.consume_resize()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        if (session.quit_requested()) {
            return SessionOutcome::Quit;
        }
        if (session.scenario_menu_requested()) {
            return SessionOutcome::ScenarioMenu;
        }
    }
}

int run_check(const Options& options) {
    if (!options.package_path) {
        std::fprintf(stderr, "error: --check needs a scenario .zip path\n");
        return 2;
    }
    const auto package = gf::game::Package::load(*options.package_path);
    if (!package) {
        std::fprintf(stderr, "CHECK FAILED\n%s\n", package.error().c_str());
        return 1;
    }
    const auto programs = gf::game::script::compile_all(*package);
    std::printf("GlyphForge scenario check\n");
    std::printf("  package : %s\n", options.package_path->c_str());
    std::printf("  id      : %s\n", package->manifest().id.c_str());
    std::printf("  title   : %s\n", package->manifest().title.c_str());
    std::printf("  version : %s\n",
                package->manifest().version.empty()
                    ? "?"
                    : package->manifest().version.c_str());
    std::printf("  maps    : %zu\n", package->maps().size());
    std::printf("  scripts : %zu\n", package->script_paths().size());
    std::printf("  music   : %zu\n", package->manifest().music.size());
    std::printf("  items   : %zu\n", package->manifest().items.size());
    std::printf("  enemies : %zu\n", package->manifest().enemies.size());
    std::printf("  perms   : %s\n",
                package->manifest().permissions.dangerous()
                    ? "DANGEROUS (exec or file access requested)"
                    : "safe");
    if (!programs) {
        std::fprintf(stderr, "SCRIPT CHECK FAILED\n%s\n",
                     programs.error().c_str());
        return 1;
    }
    std::printf("  compiled: %zu programs\n", programs->size());
    std::printf("OK\n");
    return 0;
}

std::optional<gf::game::Action> parse_action_name(std::string_view name) {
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
    if (name == "confirm" || name == "enter" || name == "space") {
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

int run_replay(const Options& options) {
    if (!options.package_path) {
        std::fprintf(stderr, "error: --replay needs a scenario .zip path\n");
        return 2;
    }
    if (!options.replay_file) {
        std::fprintf(stderr, "error: --replay needs an actions file\n");
        return 2;
    }
    const auto package = gf::game::Package::load(*options.package_path);
    if (!package) {
        std::fprintf(stderr, "load failed:\n%s\n", package.error().c_str());
        return 1;
    }
    const auto programs = gf::game::script::compile_all(*package);
    if (!programs) {
        std::fprintf(stderr, "script check failed:\n%s\n",
                     programs.error().c_str());
        return 1;
    }

    gf::game::TrustPolicy trust;
    if (options.trust) {
        trust = full_trust(package->manifest().permissions);
    }

    gf::game::SessionConfig config;
    config.package = &*package;
    config.programs = &*programs;
    config.trust = trust;
    config.saves_root = options.saves_root;
    const auto stored_config = gf::game::load_config(options.saves_root);
    if (options.theme_override) {
        config.theme = *options.theme_override;
    } else if (stored_config.has_theme) {
        config.theme = theme_from_name(stored_config.theme);
    } else {
        config.theme = theme_from_name(package->manifest().theme);
    }
    config.instant_text = true;
    config.seed = options.seed;

    std::ifstream input(*options.replay_file);
    if (!input) {
        std::fprintf(stderr, "error: cannot open replay file %s\n",
                     options.replay_file->c_str());
        return 2;
    }

    gf::game::Session session(config);
    auto print_frame = [&](std::string_view label) {
        gf::Canvas frame(100, 30);
        session.draw(frame);
        std::printf("--- %s ---\n%s", std::string(label).c_str(),
                    frame.to_plain().c_str());
    };
    if (options.frames) {
        print_frame("initial");
    }

    std::string line;
    int step = 0;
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
        std::string action_name = line;
        const auto space = line.find(' ');
        if (space != std::string::npos) {
            action_name = line.substr(0, space);
        }
        const auto action = parse_action_name(action_name);
        if (!action) {
            std::fprintf(stderr, "error: unknown action \"%s\" (line %d)\n",
                         action_name.c_str(), step + 1);
            return 2;
        }
        session.action(*action);
        session.tick(1000);
        ++step;
        if (options.frames) {
            print_frame(std::format("step {} {}", step, action_name));
        }
        if (session.quit_requested() || session.scenario_menu_requested()) {
            break;
        }
    }
    std::printf("%s\n", session.debug_snapshot().c_str());
    return 0;
}

// --- interactive application ----------------------------------------------

int run_interactive(const Options& options) {
    gf::Terminal terminal;
    if (auto initialized = terminal.init(); !initialized) {
        std::fprintf(stderr,
                     "error: %s\n"
                     "GlyphForge needs an interactive terminal. Use --check or "
                     "--replay for headless runs.\n",
                     initialized.error().c_str());
        return 1;
    }
    gf::Canvas canvas(terminal.width(), terminal.height());

    gf::game::AppConfig app_config =
        gf::game::load_config(options.saves_root);
    gf::Theme theme = options.theme_override.value_or(
        theme_from_name(app_config.theme));
    gf::MusicPlayer audio;

    std::optional<std::filesystem::path> selected = std::nullopt;
    if (options.package_path) {
        selected = std::filesystem::path(*options.package_path);
    }
    std::string message;
    for (;;) {
        if (!selected) {
            auto picked = run_picker(terminal, canvas, theme, message);
            if (!picked) {
                audio.stop();
                return 0;
            }
            selected = *picked;
        }
        const auto package = gf::game::Package::load(*selected);
        if (!package) {
            message = "Failed to load " + selected->filename().string() +
                      ". See the error screen.";
            show_error_screen(terminal, canvas, theme, "SCENARIO ERROR",
                              package.error());
            selected.reset();
            continue;
        }
        const auto programs = gf::game::script::compile_all(*package);
        if (!programs) {
            show_error_screen(terminal, canvas, theme, "SCRIPT ERROR",
                              programs.error());
            selected.reset();
            continue;
        }

        // Theme precedence: CLI override > stored player preference > the
        // scenario's own default theme.
        gf::Theme session_theme = theme;
        if (options.theme_override) {
            session_theme = *options.theme_override;
        } else if (!app_config.has_theme) {
            session_theme = theme_from_name(package->manifest().theme);
        }

        gf::game::TrustPolicy trust;
        if (package->manifest().permissions.dangerous()) {
            if (options.trust) {
                trust = full_trust(package->manifest().permissions);
            } else if (options.deny) {
                trust = deny_trust();
            } else {
                trust = run_consent(terminal, canvas, session_theme, *package);
            }
        }

        gf::game::SessionConfig config;
        config.package = &*package;
        config.programs = &*programs;
        config.trust = trust;
        config.saves_root = options.saves_root;
        config.theme = session_theme;
        config.instant_text = options.instant;
        config.seed = options.seed;
        gf::game::Session session(config);
        const auto outcome =
            run_session(terminal, canvas, session, *package, session_theme,
                        audio, options.saves_root);
        theme = session_theme;
        app_config.theme = options_theme_name(theme);
        audio.stop();
        message.clear();
        if (session.quit_requested()) {
            return 0;
        }
        if (outcome == SessionOutcome::Quit) {
            return 0;
        }
        selected.reset();
    }
}

} // namespace

int run(int argc, char** argv) {
    const Options options = parse_options(argc, argv);
    if (!options.error.empty()) {
        std::fprintf(stderr, "error: %s\n\n", options.error.c_str());
        print_usage();
        return 2;
    }
    if (options.help) {
        print_usage();
        return 0;
    }
    if (options.version) {
        std::printf("GlyphForge %s (C++23)\n", kVersion);
        return 0;
    }
    if (options.check) {
        return run_check(options);
    }
    if (options.replay_file) {
        return run_replay(options);
    }
    return run_interactive(options);
}

} // namespace gf::app
