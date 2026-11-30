// GlyphForge - terminal input event helpers and pure input-decoding tests.
//
// Interactive console behaviour cannot be exercised from a unit test, so this
// file covers the platform-independent pieces: KeyEvent/MouseEvent/InputEvent
// helpers and the SGR mouse report parser used by the POSIX input decoder.
#include "framework.hpp"

#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <expected>
#include <optional>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

using gf::InputEvent;
using gf::Key;
using gf::KeyEvent;
using gf::MouseButton;
using gf::MouseEvent;
using gf::Terminal;
using gf::Theme;

// True when stdout is a real console/TTY. In that case Terminal::init() would
// legitimately take over the screen, so the redirected-stdio test is skipped.
bool stdout_is_interactive() {
#ifdef _WIN32
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == INVALID_HANDLE_VALUE || out == nullptr) {
        return false;
    }
    DWORD mode = 0;
    return GetConsoleMode(out, &mode) != 0;
#else
    return ::isatty(STDOUT_FILENO) != 0;
#endif
}

void check_mouse(const std::optional<MouseEvent>& mouse, int x, int y,
                 MouseButton button, bool pressed, bool moved) {
    GF_CHECK(mouse.has_value());
    if (!mouse) {
        return;
    }
    GF_CHECK_EQ(mouse->x, x);
    GF_CHECK_EQ(mouse->y, y);
    GF_CHECK(mouse->button == button);
    GF_CHECK_EQ(mouse->pressed, pressed);
    GF_CHECK_EQ(mouse->moved, moved);
}

} // namespace

GF_TEST(key_event_helpers) {
    const KeyEvent letter = KeyEvent::character(U'A');
    GF_CHECK(letter.key == Key::Char);
    GF_CHECK(letter.ch == U'A');
    GF_CHECK(letter.is(U'a'));
    GF_CHECK(letter.is(U'A'));
    GF_CHECK(!letter.is(U'b'));

    const KeyEvent digit = KeyEvent::character(U'7');
    GF_CHECK(digit.is(U'7'));
    GF_CHECK(!digit.is(U'0'));

    const KeyEvent enter = KeyEvent::special(Key::Enter);
    GF_CHECK(enter.key == Key::Enter);
    GF_CHECK(enter.ch == 0);
    GF_CHECK(!enter.is(U'\r'));

    // The Insert key was added for the v1.1 editors.
    GF_CHECK(KeyEvent::special(Key::Insert).key == Key::Insert);
}

GF_TEST(mouse_event_defaults) {
    const MouseEvent mouse;
    GF_CHECK_EQ(mouse.x, 0);
    GF_CHECK_EQ(mouse.y, 0);
    GF_CHECK(mouse.button == MouseButton::None);
    GF_CHECK(!mouse.pressed);
    GF_CHECK(!mouse.moved);
}

GF_TEST(input_event_wraps_key) {
    const InputEvent event = InputEvent::from_key(KeyEvent::character(U'q'));
    GF_CHECK(event.kind == InputEvent::Kind::Key);
    GF_CHECK(event.key.key == Key::Char);
    GF_CHECK(event.key.ch == U'q');
    // The unused payload keeps its defaults.
    GF_CHECK(event.mouse.button == MouseButton::None);
    GF_CHECK(!event.mouse.pressed);
    GF_CHECK(!event.mouse.moved);
}

GF_TEST(input_event_wraps_mouse) {
    MouseEvent mouse;
    mouse.x = 3;
    mouse.y = 4;
    mouse.button = MouseButton::Left;
    mouse.pressed = true;
    mouse.moved = false;
    const InputEvent event = InputEvent::from_mouse(mouse);
    GF_CHECK(event.kind == InputEvent::Kind::Mouse);
    GF_CHECK_EQ(event.mouse.x, 3);
    GF_CHECK_EQ(event.mouse.y, 4);
    GF_CHECK(event.mouse.button == MouseButton::Left);
    GF_CHECK(event.mouse.pressed);
    GF_CHECK(!event.mouse.moved);
    GF_CHECK(event.key.key == Key::None);

    // A high-level semantic distinction: key vs mouse.
    GF_CHECK(InputEvent::from_key(KeyEvent::special(Key::Escape)).kind !=
             InputEvent::Kind::Mouse);
}

GF_TEST(parse_sgr_mouse_buttons) {
    // Press and release, 1-based SGR coordinates become 0-based cells.
    check_mouse(gf::parse_sgr_mouse("\x1b[<0;12;5M"), 11, 4,
                MouseButton::Left, true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<0;12;5m"), 11, 4,
                MouseButton::Left, false, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<1;1;1M"), 0, 0,
                MouseButton::Middle, true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<1;2;3m"), 1, 2,
                MouseButton::Middle, false, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<2;80;24M"), 79, 23,
                MouseButton::Right, true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<2;9;7m"), 8, 6, MouseButton::Right,
                false, false);
}

GF_TEST(parse_sgr_mouse_modifiers) {
    // Modifier bits 2/3/4 (shift/meta/ctrl) are ignored for classification.
    check_mouse(gf::parse_sgr_mouse("\x1b[<4;3;4M"), 2, 3, MouseButton::Left,
                true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<9;3;4M"), 2, 3,
                MouseButton::Middle, true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<18;3;4M"), 2, 3, MouseButton::Right,
                true, false);
}

GF_TEST(parse_sgr_mouse_motion) {
    // Bit 5 set with no held button: plain hover, no button action.
    check_mouse(gf::parse_sgr_mouse("\x1b[<35;7;9M"), 6, 8, MouseButton::None,
                false, true);
    // Bit 5 set while holding left: drag motion carries the held button but no
    // press transition, so hover consumers do not treat each step as a click.
    check_mouse(gf::parse_sgr_mouse("\x1b[<32;7;9M"), 6, 8, MouseButton::Left,
                false, true);
    // Modifier + hover is still a plain hover.
    check_mouse(gf::parse_sgr_mouse("\x1b[<39;2;2M"), 1, 1, MouseButton::None,
                false, true);
}

GF_TEST(parse_sgr_mouse_wheel) {
    check_mouse(gf::parse_sgr_mouse("\x1b[<64;3;3M"), 2, 2,
                MouseButton::WheelUp, true, false);
    check_mouse(gf::parse_sgr_mouse("\x1b[<65;3;3M"), 2, 2,
                MouseButton::WheelDown, true, false);
    // Wheel bit combined with a shift modifier.
    check_mouse(gf::parse_sgr_mouse("\x1b[<68;3;3M"), 2, 2,
                MouseButton::WheelUp, true, false);
}

GF_TEST(parse_sgr_mouse_coordinates) {
    // Large but plausible terminal coordinates.
    check_mouse(gf::parse_sgr_mouse("\x1b[<0;300;120M"), 299, 119,
                MouseButton::Left, true, false);
    // Absurd coordinates are rejected instead of overflowing.
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1000001;1M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;1000001M").has_value());
}

GF_TEST(parse_sgr_mouse_rejects_malformed) {
    GF_CHECK(!gf::parse_sgr_mouse("").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("hello").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;1").has_value());  // no final byte
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;1X").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1M").has_value());   // missing y
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<;1;1M").has_value());  // missing b
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;;1M").has_value());  // missing x
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;;M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;1;2M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;1Mx").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0; 1;1M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[?0;1;1M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;0;1M").has_value());  // 1-based
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<0;1;0M").has_value());
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<3;1;1M").has_value());  // no button
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<66;1;1M").has_value()); // bad wheel
    GF_CHECK(!gf::parse_sgr_mouse("\x1b[<99;1;1M").has_value());
}

GF_TEST(terminal_safe_without_init) {
    // Without a console the terminal must stay inert and destruct safely.
    Terminal terminal;
    GF_CHECK(!terminal.active());
    GF_CHECK_EQ(terminal.width(), 0);
    GF_CHECK_EQ(terminal.height(), 0);
    GF_CHECK(!terminal.consume_resize());
    GF_CHECK(!terminal.read_key(0).has_value());
    GF_CHECK(!terminal.read_event(0).has_value());

    gf::Canvas canvas(4, 2);
    terminal.present(canvas, Theme::Dark); // no-op while inactive
    terminal.invalidate();
    terminal.shutdown();
    terminal.shutdown(); // idempotent
    GF_CHECK(!terminal.active());
}

GF_TEST(terminal_init_rejects_redirected_stdio) {
    if (stdout_is_interactive()) {
        // Interactive runs would legitimately switch to the alternate screen;
        // this case only makes sense with redirected stdio (CI/test runners).
        return;
    }
    Terminal terminal;
    const std::expected<void, std::string> result = terminal.init();
    GF_CHECK(!result.has_value());
    GF_CHECK(!result.error().empty());
    GF_CHECK(!terminal.active());
    GF_CHECK_EQ(terminal.width(), 0);
    GF_CHECK_EQ(terminal.height(), 0);
    GF_CHECK(!terminal.read_event(0).has_value());
    GF_CHECK(!terminal.read_key(0).has_value());

    // A failed init must leave no mode changes behind: shutdown is a safe no-op
    // (and repeatable) and a second init fails again without side effects.
    terminal.shutdown();
    GF_CHECK(!terminal.active());
    GF_CHECK(!terminal.init().has_value());
    terminal.shutdown();
}
