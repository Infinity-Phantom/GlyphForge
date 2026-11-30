// GlyphForge - cross-platform interactive terminal (Windows console / POSIX).
#pragma once

#include "canvas.hpp"

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace gf {

enum class Theme { Dark, Light };

enum class Key : std::uint8_t {
    None,
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,
    Enter,
    Escape,
    Space,
    Tab,
    Backspace,
    Delete,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    Char,
    Insert,
};

struct KeyEvent {
    Key key = Key::None;
    char32_t ch = 0;

    static KeyEvent special(Key key);
    static KeyEvent character(char32_t ch);
    // Case-insensitive ASCII letter / digit match.
    bool is(char32_t wanted) const;
};

enum class MouseButton : std::uint8_t {
    None,
    Left,
    Middle,
    Right,
    WheelUp,
    WheelDown,
};

struct MouseEvent {
    int x = 0; // 0-based terminal column
    int y = 0; // 0-based terminal row
    MouseButton button = MouseButton::None;
    bool pressed = false;
    bool moved = false; // hover motion without a button action
};

struct InputEvent {
    enum class Kind { Key, Mouse };
    Kind kind = Kind::Key;
    KeyEvent key;
    MouseEvent mouse;

    static InputEvent from_key(KeyEvent event);
    static InputEvent from_mouse(MouseEvent event);
};

// Parses one SGR mouse report ("\x1b[<b;x;yM" for press/motion or
// "\x1b[<b;x;ym" for release; coordinates are 1-based) into a MouseEvent with
// 0-based x/y. Returns nullopt for malformed or unsupported reports. Exposed so
// the byte-level decoder can be unit-tested without a terminal.
std::optional<MouseEvent> parse_sgr_mouse(std::string_view sequence);

// RAII terminal controller: alternate screen, hidden cursor, UTF-8 output,
// unbuffered key/mouse input, and a diff-based renderer. On destruction (or
// explicit shutdown) the original console state is restored.
class Terminal {
public:
    Terminal();
    ~Terminal();
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    // Returns an error when stdout/stdin are not an interactive console.
    std::expected<void, std::string> init();
    void shutdown();
    bool active() const;

    int width() const;
    int height() const;

    // Waits up to timeout_ms for input. Returns nullopt on timeout. Resize is
    // surfaced through consume_resize(); read_event/read_key return nullopt and
    // set the flag when only a resize happened.
    std::optional<InputEvent> read_event(int timeout_ms);
    std::optional<KeyEvent> read_key(int timeout_ms);

    // Draws the canvas using only the cells that changed since the previous
    // present() with the same theme. Explicit RGB cell colours are emitted as
    // truecolor; cells without explicit colours use the monochrome theme.
    void present(const Canvas& canvas, Theme theme);
    void invalidate();

    // Returns true once after the terminal was resized.
    bool consume_resize();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gf
