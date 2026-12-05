// GlyphForge 1.1 - application shell (CLI, picker, consent, studio host).
#include "app.hpp"

#include "version.hpp"

#include "core/json.hpp"
#include "core/lang.hpp"
#include "core/utf8.hpp"
#include "game/content.hpp"
#include "game/installer.hpp"
#include "game/pack.hpp"
#include "game/script.hpp"
#include "game/save.hpp"
#include "game/session.hpp"
#include "game/studio.hpp"
#include "ui/audio.hpp"
#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace gf::app {
namespace {

struct Options {
    std::optional<std::string> package_path;
    std::optional<gf::Theme> theme_override;
    std::optional<std::string> language;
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
    bool studio = false;
    std::optional<std::filesystem::path> pack_source;
    std::optional<std::filesystem::path> pack_output;
    std::optional<std::filesystem::path> installer_dist;
    std::optional<std::filesystem::path> installer_stub;
    std::optional<std::filesystem::path> installer_output;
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
        } else if (argument == "--studio") {
            options.studio = true;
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
        } else if (argument == "--lang") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.language = value;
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
        } else if (argument == "--pack") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.pack_source = value;
        } else if (argument == "--out") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.pack_output = value;
        } else if (argument == "--dist") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.installer_dist = value;
        } else if (argument == "--stub") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            options.installer_stub = value;
        } else if (argument == "--build-installer") {
            options.installer_output = std::filesystem::path("-");
        } else if (argument == "--output" || argument == "-o") {
            std::string value;
            if (!next(value)) {
                return options;
            }
            if (options.installer_output) {
                options.installer_output = value;
            } else if (!options.pack_source) {
                options.pack_output = value;
            }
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
        "GlyphForge %s - a pure-terminal, colored 2D RPG engine\n"
        "\n"
        "Usage:\n"
        "  glyphforge [scenario.zip] [options]\n"
        "  glyphforge --studio                 open the built-in scenario editor\n"
        "  glyphforge --pack <source-dir> [--out file.zip]\n"
        "  glyphforge --build-installer --dist <dir> --stub <setup-stub.exe> "
        "--output <setup.exe>\n"
        "\n"
        "Options:\n"
        "  --lang en|zh|ja      UI language (lang/*.json)\n"
        "  --theme dark|light   force the colour theme\n"
        "  --trust              automatically allow dangerous scenario actions\n"
        "  --deny-dangerous     deny dangerous actions without asking\n"
        "  --check [scenario]   validate a scenario package and exit\n"
        "  --replay FILE        headless: replay actions from FILE\n"
        "  --frames             with --replay, print a plain-text frame per step\n"
        "  --instant            disable typewriter/waits (used by --replay)\n"
        "  --seed N             deterministic RNG seed\n"
        "  --saves DIR          save/config directory (default: saves)\n"
        "  --pack DIR           validate a scenario source directory and build a ZIP\n"
        "  --studio             in-app scenario authoring\n"
        "  -h, --help           show this help\n"
        "  -V, --version        show the version\n"
        "\n"
        "Without a scenario path, GlyphForge scans ./games/ and ./ for *.zip\n"
        "packages and shows an interactive scenario picker.\n"
        "\n"
        "Documentation: docs/ (English) and docs/*.zh-CN.md (Chinese).\n",
        gf::kVersion);
}

// --- executable/language helpers ------------------------------------------

std::filesystem::path executable_path(const char* argv0) {
#ifdef _WIN32
    wchar_t buffer[32768] = {};
    const DWORD length =
        GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length > 0) {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, buffer,
                                               static_cast<int>(length),
                                               nullptr, 0, nullptr, nullptr);
        if (needed > 0) {
            std::string utf8(static_cast<std::size_t>(needed), '\0');
            WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length),
                                utf8.data(), needed, nullptr, nullptr);
            return std::filesystem::path(utf8);
        }
    }
#else
    std::error_code error;
    const auto resolved = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) {
        return resolved;
    }
#endif
    return std::filesystem::path(argv0 ? argv0 : "glyphforge");
}

void set_window_identity() {
#ifdef _WIN32
    if (HWND console = GetConsoleWindow()) {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        if (HICON icon = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0,
                LR_DEFAULTSIZE | LR_SHARED))) {
            SendMessageW(console, WM_SETICON, ICON_BIG,
                         reinterpret_cast<LPARAM>(icon));
            SendMessageW(console, WM_SETICON, ICON_SMALL,
                         reinterpret_cast<LPARAM>(icon));
        }
        const std::string title = std::string("GlyphForge ") + gf::kVersion;
        SetConsoleTitleW(std::wstring(title.begin(), title.end()).c_str());
    }
#endif
}

void init_language(const Options& options, const std::filesystem::path& exe) {
    auto& lang = gf::Lang::instance();
    (void)lang.discover(exe);
    const auto config = gf::game::load_config(options.saves_root);
    std::string code = "en";
    if (options.language) {
        code = *options.language;
    } else if (config.has_language) {
        code = config.language;
    }
    if (!lang.set_language(code)) {
        (void)lang.set_language("en");
    }
}

// --- shared drawing helpers ------------------------------------------------

const gf::Style kNormal{};
const gf::Style kInverse{.ink = false};
const gf::Style kBold{.bold = true};
const gf::Style kInverseBold{.ink = false, .bold = true};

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
                gf::truncate_to_width(gf::tr("app.continue_hint"), box_width - 4),
                kNormal);
}

std::optional<gf::game::Action> action_from_key(const gf::KeyEvent& key) {
    using gf::game::Action;
    switch (key.key) {
    case gf::Key::Up:
        return Action::Up;
    case gf::Key::Down:
        return Action::Down;
    case gf::Key::Left:
        return Action::Left;
    case gf::Key::Right:
        return Action::Right;
    case gf::Key::Enter:
    case gf::Key::Space:
        return Action::Confirm;
    case gf::Key::Escape:
        return Action::Menu;
    case gf::Key::PageUp:
        return Action::PageUp;
    case gf::Key::PageDown:
        return Action::PageDown;
    case gf::Key::Char: {
        char32_t ch = key.ch;
        if (ch >= U'A' && ch <= U'Z') {
            ch += 32;
        }
        switch (ch) {
        case U'w':
            return Action::Up;
        case U's':
            return Action::Down;
        case U'a':
            return Action::Left;
        case U'd':
            return Action::Right;
        case U't':
            return Action::ToggleTheme;
        case U'e':
            return Action::Inventory;
        case U'k':
            return Action::Skills;
        case U'y':
            return Action::Achievements;
        case U' ':
            return Action::Confirm;
        default:
            return std::nullopt;
        }
    }
    default:
        return std::nullopt;
    }
}

std::string theme_name(gf::Theme theme) {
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
        const auto event = terminal.read_event(60);
        if (!event) {
            continue;
        }
        if (event->kind == gf::InputEvent::Kind::Mouse) {
            continue;
        }
        const auto& key = event->key;
        if (key.key == gf::Key::Enter || key.key == gf::Key::Escape ||
            key.key == gf::Key::Space ||
            (key.key == gf::Key::Char && (key.ch == U'q' || key.ch == U'Q'))) {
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
            if (!entry.is_regular_file(error) ||
                entry.path().extension() != ".zip") {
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
    draw_bar_line(canvas, 0, gf::tr("picker.title_bar"),
                  gf::trf("picker.status",
                          gf::tr(theme_name(theme) == "dark" ? "app.theme.dark"
                                                             : "app.theme.light"),
                          gf::Lang::instance().code()));
    const int box_x = 2;
    const int box_y = 2;
    const int box_width = width - 4;
    const int box_height = height - 5;
    canvas.box(box_x, box_y, box_width, box_height, kNormal,
               gf::tr("picker.title"), false);
    canvas.text(box_x + 3, box_y + 2,
                gf::tr("picker.scan_hint"), kNormal);
    int row = box_y + 4;
    if (packages.empty()) {
        draw_wrapped(canvas, box_x + 3, row, box_width - 6,
                     gf::tr("picker.empty"),
                     kNormal, box_height - 6);
    } else {
        const int visible = box_height - 7;
        const int start = std::clamp(
            selected - visible + 1, 0,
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
            const std::string label =
                (is_selected ? "> " : "  ") + path.string();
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
            gf::tr("picker.footer"),
            box_width - 4),
        kNormal);
}

std::optional<std::filesystem::path> run_picker(
    gf::Terminal& terminal, gf::Canvas& canvas, gf::Theme theme,
    const std::filesystem::path& saves_root, std::string_view initial_message,
    bool& studio_requested) {
    std::vector<std::filesystem::path> packages = scan_scenarios();
    int selected = 0;
    std::string message(initial_message);
    studio_requested = false;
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
        const auto event = terminal.read_event(60);
        if (!event) {
            continue;
        }
        if (event->kind == gf::InputEvent::Kind::Mouse) {
            continue;
        }
        const auto& key = event->key;
        if (key.key == gf::Key::Escape ||
            (key.key == gf::Key::Char &&
             (key.ch == U'q' || key.ch == U'Q'))) {
            return std::nullopt;
        }
        if (key.key == gf::Key::Up) {
            if (!packages.empty()) {
                selected = (selected - 1 + static_cast<int>(packages.size())) %
                           static_cast<int>(packages.size());
            }
            message.clear();
        } else if (key.key == gf::Key::Down) {
            if (!packages.empty()) {
                selected = (selected + 1) % static_cast<int>(packages.size());
            }
            message.clear();
        } else if (key.key == gf::Key::Char &&
                   (key.ch == U'r' || key.ch == U'R')) {
            packages = scan_scenarios();
            selected = 0;
            message.clear();
        } else if (key.key == gf::Key::Char &&
                   (key.ch == U'l' || key.ch == U'L')) {
            const auto& languages = gf::Lang::instance().languages();
            if (!languages.empty()) {
                std::string current(gf::Lang::instance().code());
                std::size_t index = 0;
                for (std::size_t i = 0; i < languages.size(); ++i) {
                    if (languages[i].code == current) {
                        index = i;
                        break;
                    }
                }
                index = (index + 1) % languages.size();
                if (gf::Lang::instance().set_language(languages[index].code)) {
                    auto config = gf::game::load_config(saves_root);
                    config.language = languages[index].code;
                    config.has_language = true;
                    gf::game::save_config(saves_root, config);
                    message = gf::trf("picker.language_set",
                                      languages[index].native);
                }
            } else {
                message = gf::tr("picker.no_languages");
            }
        } else if (key.key == gf::Key::Char &&
                   (key.ch == U'n' || key.ch == U'N')) {
            studio_requested = true;
            return std::nullopt;
        } else if (key.key == gf::Key::Enter || key.key == gf::Key::Space) {
            if (!packages.empty()) {
                return packages[static_cast<std::size_t>(selected)];
            }
            message = gf::tr("picker.no_scenarios");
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

gf::game::TrustPolicy run_consent(gf::Terminal& terminal, gf::Canvas& canvas,
                                  gf::Theme theme,
                                  const gf::game::Package& package) {
    const auto& manifest = package.manifest();
    const auto permissions = manifest.permissions.describe();
    int selected = 1;
    const std::vector<std::string> choices = {
        gf::tr("consent.allow"), gf::tr("consent.deny")};
    for (;;) {
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            terminal.invalidate();
        }
        canvas.clear(kNormal);
        const int width = canvas.width();
        const int height = canvas.height();
        draw_bar_line(canvas, 0, gf::tr("consent.title_bar"), manifest.title);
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
                gf::trf("consent.by",
                        manifest.author.empty() ? gf::tr("consent.unknown")
                                                : manifest.author,
                        package.source_name()),
                box_width - 6),
            kNormal);
        row += 2;
        canvas.text(x + 3, row, gf::tr("consent.requests"), kBold);
        ++row;
        for (const auto& permission : permissions) {
            if (row >= y + box_height - 9) {
                break;
            }
            canvas.text(x + 5, row,
                        gf::truncate_to_width(
                            gf::trf("consent.permission", permission),
                            box_width - 8),
                        kNormal);
            ++row;
        }
        row += 1;
        draw_wrapped(
            canvas, x + 3, row, box_width - 6,
            gf::tr("consent.warning"),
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
                        gf::tr("consent.footer"),
                        box_width - 4),
                    kNormal);
        terminal.present(canvas, theme);
        const auto event = terminal.read_event(60);
        if (!event) {
            continue;
        }
        if (event->kind == gf::InputEvent::Kind::Mouse) {
            continue;
        }
        const auto& key = event->key;
        if (key.key == gf::Key::Escape) {
            return {};
        }
        if (key.key == gf::Key::Up || key.key == gf::Key::Down) {
            selected = 1 - selected;
        } else if (key.key == gf::Key::Enter ||
                   key.key == gf::Key::Space) {
            return selected == 0 ? full_trust(manifest.permissions)
                                 : gf::game::TrustPolicy{};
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
            auto config = gf::game::load_config(saves_root);
            config.theme = theme_name(theme);
            config.has_theme = true;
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
        const auto event = terminal.read_event(24);
        if (event) {
            if (event->kind == gf::InputEvent::Kind::Key) {
                const auto& key = event->key;
                if (key.key == gf::Key::Escape &&
                    session.state() == gf::game::SessionState::Title) {
                    return SessionOutcome::ScenarioMenu;
                }
                if (const auto action = action_from_key(key)) {
                    session.action(*action);
                }
            } else if (event->kind == gf::InputEvent::Kind::Mouse) {
                const auto& mouse = event->mouse;
                if (mouse.moved) {
                    session.mouse_move(mouse.x, mouse.y);
                }
                if (mouse.button == gf::MouseButton::Left && mouse.pressed) {
                    session.mouse_click(mouse.x, mouse.y);
                }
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

// --- Studio host -----------------------------------------------------------

enum class StudioLoopResult { Quit };

gf::game::TrustPolicy deny_trust() {
    return {};
}

StudioLoopResult run_studio_loop(gf::Terminal& terminal, gf::Canvas& canvas,
                                 gf::Theme theme,
                                 const Options& options,
                                 gf::MusicPlayer& audio) {
    audio.stop();
    gf::game::Studio studio(gf::game::StudioConfig{
        .root = std::filesystem::current_path(),
        .games_dir = std::filesystem::current_path() / "games",
    });
    studio.set_terminal_size(canvas.width(), canvas.height());
    for (;;) {
        if (canvas.width() != terminal.width() ||
            canvas.height() != terminal.height()) {
            canvas.resize(terminal.width(), terminal.height());
            studio.set_terminal_size(canvas.width(), canvas.height());
            terminal.invalidate();
        }
        studio.tick(16);
        studio.draw(canvas);
        terminal.present(canvas, theme);
        if (const auto event = terminal.read_event(30)) {
            if (event->kind == gf::InputEvent::Kind::Key) {
                studio.handle_key(event->key);
            } else {
                studio.handle_mouse(event->mouse);
            }
        }
        if (terminal.consume_resize()) {
            canvas.resize(terminal.width(), terminal.height());
            studio.set_terminal_size(canvas.width(), canvas.height());
            terminal.invalidate();
        }
        const auto outcome = studio.take_outcome();
        if (outcome == gf::game::StudioOutcome::Quit) {
            return StudioLoopResult::Quit;
        }
        if (outcome == gf::game::StudioOutcome::PlayPackage) {
            const auto package_path = studio.take_play_package();
            if (!package_path) {
                continue;
            }
            const auto package = gf::game::Package::load(*package_path);
            if (!package) {
                show_error_screen(terminal, canvas, theme, gf::tr("error.scenario_title"),
                                  package.error());
                continue;
            }
            const auto programs = gf::game::script::compile_all(*package);
            if (!programs) {
                show_error_screen(terminal, canvas, theme, gf::tr("error.script_title"),
                                  programs.error());
                continue;
            }
            gf::game::TrustPolicy trust;
            if (package->manifest().permissions.dangerous()) {
                if (options.trust) {
                    trust = full_trust(package->manifest().permissions);
                } else if (options.deny) {
                    trust = deny_trust();
                } else {
                    trust = run_consent(terminal, canvas, theme, *package);
                }
            }
            gf::game::SessionConfig config;
            config.package = &*package;
            config.programs = &*programs;
            config.trust = trust;
            config.saves_root = options.saves_root;
            config.theme = options.theme_override.value_or(theme);
            config.instant_text = options.instant;
            config.seed = options.seed;
            gf::game::Session session(config);
            (void)run_session(terminal, canvas, session, *package, theme, audio,
                              options.saves_root);
            audio.stop();
            terminal.invalidate();
        }
    }
}

// --- headless modes --------------------------------------------------------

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
    std::printf("GlyphForge %s scenario check\n", gf::kVersion);
    std::printf("  package  : %s\n", options.package_path->c_str());
    std::printf("  id       : %s\n", package->manifest().id.c_str());
    std::printf("  title    : %s\n", package->manifest().title.c_str());
    std::printf("  version  : %s\n",
                package->manifest().version.empty()
                    ? "?"
                    : package->manifest().version.c_str());
    std::printf("  language : %s\n",
                package->manifest().language.empty()
                    ? "(unspecified)"
                    : package->manifest().language.c_str());
    std::printf("  maps     : %zu\n", package->maps().size());
    std::printf("  scripts  : %zu\n", package->script_paths().size());
    std::printf("  music    : %zu\n", package->manifest().music.size());
    std::printf("  items    : %zu\n", package->manifest().items.size());
    std::printf("  enemies  : %zu\n", package->manifest().enemies.size());
    std::printf("  skills   : %zu\n", package->manifest().skills.size());
    std::printf("  classes  : %zu\n", package->manifest().classes.size());
    std::printf("  actors   : %zu\n", package->manifest().actors.size());
    std::printf("  achieves : %zu\n",
                package->manifest().achievements.size());
    std::printf("  encounters: %zu\n",
                package->manifest().encounters.size());
    std::printf("  perms    : %s\n",
                package->manifest().permissions.dangerous()
                    ? "DANGEROUS (exec or file access requested)"
                    : "safe");
    if (!programs) {
        std::fprintf(stderr, "SCRIPT CHECK FAILED\n%s\n",
                     programs.error().c_str());
        return 1;
    }
    std::printf("  compiled : %zu programs\n", programs->size());
    std::printf("OK\n");
    return 0;
}

std::optional<gf::game::Action> parse_action_name(std::string_view name) {
    using gf::game::Action;
    if (name == "up") {
        return Action::Up;
    }
    if (name == "down") {
        return Action::Down;
    }
    if (name == "left") {
        return Action::Left;
    }
    if (name == "right") {
        return Action::Right;
    }
    if (name == "confirm" || name == "enter" || name == "space") {
        return Action::Confirm;
    }
    if (name == "cancel" || name == "esc") {
        return Action::Cancel;
    }
    if (name == "menu" || name == "pause") {
        return Action::Menu;
    }
    if (name == "pageup") {
        return Action::PageUp;
    }
    if (name == "pagedown") {
        return Action::PageDown;
    }
    if (name == "theme") {
        return Action::ToggleTheme;
    }
    if (name == "inventory") {
        return Action::Inventory;
    }
    if (name == "skills") {
        return Action::Skills;
    }
    if (name == "achievements") {
        return Action::Achievements;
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
    const auto stored = gf::game::load_config(options.saves_root);
    if (options.theme_override) {
        config.theme = *options.theme_override;
    } else if (stored.has_theme) {
        config.theme = theme_from_name(stored.theme);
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

int run_pack(const Options& options) {
    if (!options.pack_source) {
        return 2;
    }
    std::filesystem::path output;
    if (options.pack_output) {
        output = *options.pack_output;
    } else {
        output = options.pack_source->parent_path() /
                 (options.pack_source->filename().string() + ".zip");
    }
    const auto result =
        gf::game::pack_scenario_to(*options.pack_source, output);
    if (!result) {
        std::fprintf(stderr, "PACK FAILED\n%s\n", result.error().c_str());
        return 1;
    }
    std::printf("Packed %s (%zu files) -> %s\n",
                result->game_id.c_str(), result->file_count,
                output.string().c_str());
    return 0;
}

int run_installer(const Options& options) {
    if (!options.installer_dist || !options.installer_stub ||
        !options.installer_output ||
        options.installer_output->string() == "-") {
        std::fprintf(stderr,
                     "error: --build-installer needs --dist DIR --stub FILE "
                     "--output FILE\n");
        return 2;
    }
    gf::game::InstallerOptions build;
    build.dist_directory = *options.installer_dist;
    build.stub_path = *options.installer_stub;
    build.output_path = *options.installer_output;
    build.product_name = "GlyphForge";
    build.version = gf::kVersion;
    const auto result = gf::game::build_installer(build);
    if (!result) {
        std::fprintf(stderr, "INSTALLER FAILED\n%s\n", result.error().c_str());
        return 1;
    }
    std::printf("Built installer: %s\n",
                options.installer_output->string().c_str());
    return 0;
}

int run_interactive(const Options& options) {
    gf::Terminal terminal;
    if (auto initialized = terminal.init(); !initialized) {
        std::fprintf(stderr,
                     "error: %s\n"
                     "GlyphForge needs an interactive terminal. Use --check, "
                     "--replay or --pack for headless runs.\n",
                     initialized.error().c_str());
        return 1;
    }
    gf::Canvas canvas(terminal.width(), terminal.height());
    auto app_config = gf::game::load_config(options.saves_root);
    gf::Theme theme = options.theme_override.value_or(
        theme_from_name(app_config.theme));
    gf::MusicPlayer audio;
    app_config.language = std::string(gf::Lang::instance().code());
    app_config.has_language = true;
    app_config.theme = theme_name(theme);
    app_config.has_theme = app_config.has_theme || options.theme_override.has_value();
    gf::game::save_config(options.saves_root, app_config);

    if (options.studio) {
        (void)run_studio_loop(terminal, canvas, theme, options, audio);
        audio.stop();
        return 0;
    }

    std::optional<std::filesystem::path> selected;
    if (options.package_path) {
        selected = std::filesystem::path(*options.package_path);
    }
    std::string message;
    for (;;) {
        bool studio_requested = false;
        if (!selected) {
            auto picked = run_picker(terminal, canvas, theme, options.saves_root,
                                     message, studio_requested);
            if (studio_requested) {
                (void)run_studio_loop(terminal, canvas, theme, options, audio);
                message.clear();
                continue;
            }
            if (!picked) {
                audio.stop();
                return 0;
            }
            selected = *picked;
        }
        const auto package = gf::game::Package::load(*selected);
        if (!package) {
            message = gf::trf("picker.load_failed",
                          selected->filename().string());
            show_error_screen(terminal, canvas, theme, gf::tr("error.scenario_title"),
                              package.error());
            selected.reset();
            continue;
        }
        const auto programs = gf::game::script::compile_all(*package);
        if (!programs) {
            show_error_screen(terminal, canvas, theme, gf::tr("error.script_title"),
                              programs.error());
            selected.reset();
            continue;
        }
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
                trust = {};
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
        const auto outcome = run_session(terminal, canvas, session, *package,
                                         session_theme, audio,
                                         options.saves_root);
        theme = session_theme;
        app_config.theme = theme_name(theme);
        app_config.has_theme = true;
        app_config.language = std::string(gf::Lang::instance().code());
        app_config.has_language = true;
        gf::game::save_config(options.saves_root, app_config);
        audio.stop();
        message.clear();
        if (session.quit_requested() ||
            outcome == SessionOutcome::Quit) {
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
        std::printf("GlyphForge %s (C++23)\n", gf::kVersion);
        return 0;
    }
    set_window_identity();
    init_language(options, executable_path(argc > 0 ? argv[0] : nullptr));
    if (options.pack_source) {
        return run_pack(options);
    }
    if (options.installer_output) {
        return run_installer(options);
    }
    if (options.studio) {
        return run_interactive(options);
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
