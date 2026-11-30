// GlyphForge - in-app scenario authoring mode ("Studio").
//
// Studio is a self-contained TUI screen state machine. It draws on a gf::Canvas
// and consumes gf::KeyEvent / gf::MouseEvent values; it never writes to the
// terminal itself and never loads a Package into the running session. It edits
// a scenario SOURCE DIRECTORY (a folder containing game.json, maps/, scripts/
// and music/) as a json::Value DOM plus UTF-8 text files, and it packages that
// directory with the C++ zip_writer for validation/pack/playtest.
//
// Host integration (exact loop):
//
//   #include "game/studio.hpp"
//
//   gf::Terminal terminal;
//   if (!terminal.init()) { /* report terminal.init() error */ }
//   gf::Canvas canvas(terminal.width(), terminal.height());
//   gf::game::Studio studio(gf::game::StudioConfig{
//       .root = executable_dir,                     // workspace root
//       .games_dir = executable_dir / "games",      // scenario source trees
//   });
//   studio.set_terminal_size(canvas.width(), canvas.height());
//
//   bool running = true;
//   while (running) {
//       while (auto event = terminal.read_event(16)) {
//           if (event->kind == gf::InputEvent::Kind::Key) {
//               studio.handle_key(event->key);
//           } else {
//               studio.handle_mouse(event->mouse);
//           }
//           auto outcome = studio.take_outcome();
//           if (outcome == StudioOutcome::Quit) { running = false; break; }
//           if (outcome == StudioOutcome::PlayPackage) {
//               auto package = studio.take_play_package();
//               // Run the scenario in the normal Session host, then come back
//               // to Studio (the Studio object and its unsaved state survive).
//               if (package) { /* Package::load(*package) / session loop */ }
//           }
//       }
//       if (!running) break;
//       if (terminal.consume_resize()) {
//           canvas.resize(terminal.width(), terminal.height());
//           studio.set_terminal_size(canvas.width(), canvas.height());
//           terminal.invalidate();
//       }
//       studio.tick(16);
//       canvas.clear();
//       studio.draw(canvas);
//       terminal.present(canvas, gf::Theme::Dark);
//   }
//   // Destroy the Studio object before terminal.shutdown()/destruction.
//
// The host may call studio.draw() with any canvas size; Studio is terminal-size
// aware and displays a "terminal too small" notice below 80x24. mouse events
// are optional (the UI is fully keyboard driven); when passed, clicks on footer
// actions, list rows, menu entries, palette/tool rows and map cells work.

#pragma once

#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace gf::game {

struct StudioConfig {
    // Workspace root; used for human-facing paths. May be empty.
    std::filesystem::path root;
    // Directory whose sub-directories are scenario source trees (game.json).
    std::filesystem::path games_dir;
};

enum class StudioOutcome {
    None,       // still editing
    Quit,       // host should leave Studio (state already discarded/confirmed)
    PlayPackage // host should load/run the package returned by play_package()
};

enum class StudioScreen : std::uint8_t {
    ProjectList,
    Overview,
    Form,
    DataList,
    EntryList,
    MapList,
    MapEditor,
    ScriptList,
    ScriptEditor
};

// One Studio instance == one open screen state machine. The object is
// heap-pimpl'd so the public header stays stable while the editor grows.
class Studio {
public:
    explicit Studio(StudioConfig config);
    ~Studio();
    Studio(Studio&&) noexcept;
    Studio& operator=(Studio&&) noexcept;
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;

    // Draw the complete screen into `canvas`. The canvas size defines the
    // terminal size used by this frame; call set_terminal_size() as well so
    // mouse hit-testing matches before the first frame is drawn.
    void draw(Canvas& canvas) const;

    // Input. handle_key() may change screens, open modals, mutate the scenario
    // documents in memory and request an outcome. handle_mouse() accepts
    // terminal coordinates (0-based) and only acts on left-button presses,
    // wheel scrolling and hover-free clicks.
    void handle_key(const KeyEvent& event);
    void handle_mouse(const MouseEvent& event);

    // Milliseconds since the previous tick; drives status-toast expiry only.
    void tick(int delta_ms);

    // Host should call after console init and after every resize.
    void set_terminal_size(int width, int height);

    // Pending host requests. take_outcome() clears the pending outcome value
    // but keeps play_package() readable; take_play_package() clears both.
    StudioOutcome take_outcome();
    std::optional<std::filesystem::path> play_package() const;
    std::optional<std::filesystem::path> take_play_package();

    // Introspection used by the host's status line and by tests.
    StudioScreen screen() const;
    std::string current_screen_name() const;
    bool has_project() const;
    std::optional<std::filesystem::path> project_path() const;
    bool dirty() const;
    bool last_action_ok() const;
    std::string last_action_message() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gf::game
