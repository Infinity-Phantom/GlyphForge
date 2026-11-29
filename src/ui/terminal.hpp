// GlyphForge - cross-platform interactive terminal (Windows console / POSIX).
#pragma once

#include "canvas.hpp"

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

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
};

struct KeyEvent {
    Key key = Key::None;
    char32_t ch = 0;

    static KeyEvent special(Key key);
    static KeyEvent character(char32_t ch);
    // Case-insensitive ASCII letter / digit match.
    bool is(char32_t wanted) const;
};

// RAII terminal controller: alternate screen, hidden cursor, UTF-8 output,
// unbuffered key input, and a diff-based renderer. On destruction (or explicit
// shutdown) the original console state is restored.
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

    // Waits up to timeout_ms for a key. Returns nullopt on timeout. A resize
    // event is reported as Key::None? No: resize is surfaced via
    // consume_resize(); read_key returns nullopt and sets the flag.
    std::optional<KeyEvent> read_key(int timeout_ms);

    // Draws the canvas using only the cells that changed since the previous
    // present() with the same theme. Call invalidate() after external terminal
    // output or a theme change.
    void present(const Canvas& canvas, Theme theme);
    void invalidate();

    // Returns true once after the terminal was resized.
    bool consume_resize();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gf
