#include "engine/canvas.hpp"
#include "engine/content.hpp"
#include "engine/game.hpp"
#include "engine/terminal.hpp"
#include "engine/utf8.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr const char* kEngineVersion = "0.1.0";

struct Options {
    std::filesystem::path game_dir;
    std::filesystem::path save_dir = "saves";
    bool color = true;
    bool ascii = false;
    bool validate = false;
    bool self_test = false;
    bool help = false;
    bool version = false;
};

std::filesystem::path executable_dir(const char* argv0) {
    std::error_code error;
    const auto path = std::filesystem::absolute(argv0, error);
    if (error) {
        return std::filesystem::current_path();
    }
    return path.parent_path();
}

std::filesystem::path default_game_dir(const char* argv0) {
    std::error_code error;
    const std::filesystem::path cwd = std::filesystem::current_path(error);
    const std::vector<std::filesystem::path> candidates = {
        cwd / "games" / "demo",
        cwd / "demo",
        executable_dir(argv0) / "games" / "demo",
        executable_dir(argv0) / ".." / "games" / "demo",
        executable_dir(argv0).parent_path() / "games" / "demo",
    };
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate / "game.json", error)) {
            return candidate;
        }
    }
    return cwd / "games" / "demo";
}

void print_usage(const char* argv0) {
    std::cout
        << "GlyphForge " << kEngineVersion
        << " - a data-driven 2D character terminal RPG engine\n\n"
        << "Usage:\n"
        << "  " << argv0 << " [options]\n\n"
        << "Options:\n"
        << "  --game <dir>     Game package directory (default: games/demo)\n"
        << "  --save-dir <dir> Directory for save files (default: saves)\n"
        << "  --no-color       Disable ANSI color (plain monochrome output)\n"
        << "  --ascii          Use ASCII box borders\n"
        << "  --validate       Validate the game package and exit\n"
        << "  --self-test      Run a headless startup/rendering smoke test and exit\n"
        << "  -h, --help       Show this help\n"
        << "  -v, --version    Show engine version\n\n"
        << "Controls:\n"
        << "  Arrows / WASD    Move or select\n"
        << "  E / Space        Interact or confirm\n"
        << "  I / Tab          Open inventory\n"
        << "  Esc              Menu or back\n"
        << "  F5 / F9          Quick save / quick load\n";
}

bool parse_options(int argc, char** argv, Options& options, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--game" || arg == "--save-dir") {
            if (i + 1 >= argc) {
                error = arg + " requires a directory argument";
                return false;
            }
            const std::filesystem::path value = argv[++i];
            if (arg == "--game") {
                options.game_dir = value;
            } else {
                options.save_dir = value;
            }
        } else if (arg == "--no-color") {
            options.color = false;
        } else if (arg == "--ascii") {
            options.ascii = true;
        } else if (arg == "--validate") {
            options.validate = true;
        } else if (arg == "--self-test") {
            options.self_test = true;
        } else if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--version" || arg == "-v") {
            options.version = true;
        } else {
            error = "unknown argument: " + arg;
            return false;
        }
    }
    return true;
}

void print_diagnostics(const gf::LoadResult& result) {
    for (const auto& warning : result.warnings) {
        std::cerr << "warning: " << warning << "\n";
    }
    for (const auto& error : result.errors) {
        std::cerr << "error: " << error << "\n";
    }
}

bool run_headless_smoke(gf::Game& game) {
    game.set_viewport(100, 30);
    game.set_random_seed(7);
    if (game.mode() != gf::GameMode::Title) {
        std::cerr << "self-test: expected title mode\n";
        return false;
    }
    gf::Canvas title(100, 30);
    game.draw(title);
    if (title.to_plain().empty()) {
        std::cerr << "self-test: title render is empty\n";
        return false;
    }

    game.start_new();
    if (game.mode() != gf::GameMode::Explore || !game.map()) {
        std::cerr << "self-test: new game did not enter explore mode\n";
        return false;
    }
    gf::Canvas world(100, 30);
    game.draw(world);
    const std::string frame = world.to_plain();
    if (frame.find('@') == std::string::npos) {
        std::cerr << "self-test: player glyph missing from render\n";
        return false;
    }

    game.handle_key(gf::KeyEvent::special(gf::Key::Escape));
    if (game.mode() != gf::GameMode::Pause) {
        std::cerr << "self-test: escape did not open pause menu\n";
        return false;
    }
    gf::Canvas pause(100, 30);
    game.draw(pause);
    game.handle_key(gf::KeyEvent::special(gf::Key::Escape));
    if (game.mode() != gf::GameMode::Explore) {
        std::cerr << "self-test: escape did not close pause menu\n";
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    std::string option_error;
    if (!parse_options(argc, argv, options, option_error)) {
        std::cerr << "glyphforge: " << option_error << "\n\n";
        print_usage(argv[0]);
        return 2;
    }
    if (options.help) {
        print_usage(argv[0]);
        return 0;
    }
    if (options.version) {
        std::cout << "GlyphForge " << kEngineVersion << "\n";
        return 0;
    }

    if (options.game_dir.empty()) {
        options.game_dir = default_game_dir(argv[0]);
    }

    gf::LoadResult loaded = gf::load_game(options.game_dir);
    print_diagnostics(loaded);
    if (!loaded.ok()) {
        std::cerr << "glyphforge: failed to load game package: "
                  << options.game_dir.string() << "\n";
        return 1;
    }
    if (options.validate) {
        std::cout << "OK: " << loaded.data->title << " (" << loaded.data->id
                  << ") at " << loaded.data->root << "\n";
        std::cout << "maps: " << loaded.data->maps.size()
                  << ", items: " << loaded.data->items.size()
                  << ", enemies: " << loaded.data->enemies.size() << "\n";
        return 0;
    }

    if (options.self_test) {
        gf::Game game(loaded.data, options.save_dir);
        if (!run_headless_smoke(game)) {
            std::cerr << "self-test: FAILED\n";
            return 1;
        }
        std::cout << "self-test: OK (" << loaded.data->title << ", "
                  << loaded.data->maps.size() << " maps)\n";
        return 0;
    }

    try {
        gf::Terminal terminal(options.color, options.ascii);
        std::string terminal_error;
        if (!terminal.init(&terminal_error)) {
            std::cerr << "glyphforge: terminal setup failed: " << terminal_error
                      << "\n";
            return 1;
        }
        gf::Game game(loaded.data, options.save_dir);

        while (!game.quit_requested()) {
            int width = terminal.width();
            int height = terminal.height();
            game.set_viewport(width, height);
            gf::Canvas canvas(std::max(width, 20), std::max(height, 8));
            canvas.set_ascii_borders(options.ascii);
            game.draw(canvas);
            terminal.present(canvas);
            const gf::KeyEvent key = terminal.read_key();
            game.set_viewport(terminal.width(), terminal.height());
            game.handle_key(key);
        }
    } catch (const std::exception& exception) {
        std::cerr << "glyphforge: fatal error: " << exception.what() << "\n";
        return 1;
    }
    return 0;
}
