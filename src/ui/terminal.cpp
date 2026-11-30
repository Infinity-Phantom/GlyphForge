// GlyphForge - cross-platform interactive terminal (Windows console / POSIX).
#include "terminal.hpp"

#include "core/utf8.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace gf {
namespace {

#ifdef _WIN32

constexpr DWORD kWriteChunk = 32767;

// Converts UTF-8 (escape sequences are plain ASCII) to UTF-16 for WriteConsoleW.
std::wstring utf8_to_utf16(std::string_view text) {
    std::wstring out;
    out.reserve(text.size());
    for (char32_t cp : utf8_decode(text)) {
        if (cp <= 0xFFFF) {
            if (cp >= 0xD800 && cp <= 0xDFFF) {
                out.push_back(static_cast<wchar_t>(0xFFFD));
            } else {
                out.push_back(static_cast<wchar_t>(cp));
            }
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

std::optional<KeyEvent> translate_key_event(const KEY_EVENT_RECORD& key) {
    switch (key.wVirtualKeyCode) {
    case VK_UP:
        return KeyEvent::special(Key::Up);
    case VK_DOWN:
        return KeyEvent::special(Key::Down);
    case VK_LEFT:
        return KeyEvent::special(Key::Left);
    case VK_RIGHT:
        return KeyEvent::special(Key::Right);
    case VK_HOME:
        return KeyEvent::special(Key::Home);
    case VK_END:
        return KeyEvent::special(Key::End);
    case VK_PRIOR:
        return KeyEvent::special(Key::PageUp);
    case VK_NEXT:
        return KeyEvent::special(Key::PageDown);
    case VK_RETURN:
        return KeyEvent::special(Key::Enter);
    case VK_ESCAPE:
        return KeyEvent::special(Key::Escape);
    case VK_SPACE:
        return KeyEvent{Key::Space, U' '};
    case VK_TAB:
        return KeyEvent{Key::Tab, U'\t'};
    case VK_BACK:
        return KeyEvent::special(Key::Backspace);
    case VK_DELETE:
        return KeyEvent::special(Key::Delete);
    case VK_INSERT:
        return KeyEvent::special(Key::Insert);
    case VK_F1:
        return KeyEvent::special(Key::F1);
    case VK_F2:
        return KeyEvent::special(Key::F2);
    case VK_F3:
        return KeyEvent::special(Key::F3);
    case VK_F4:
        return KeyEvent::special(Key::F4);
    case VK_F5:
        return KeyEvent::special(Key::F5);
    case VK_F6:
        return KeyEvent::special(Key::F6);
    case VK_F7:
        return KeyEvent::special(Key::F7);
    case VK_F8:
        return KeyEvent::special(Key::F8);
    case VK_F9:
        return KeyEvent::special(Key::F9);
    case VK_F10:
        return KeyEvent::special(Key::F10);
    case VK_F11:
        return KeyEvent::special(Key::F11);
    case VK_F12:
        return KeyEvent::special(Key::F12);
    default:
        break;
    }
    const wchar_t ch = key.uChar.UnicodeChar;
    if (ch >= 0x20 && ch != 0x7F && !(ch >= 0xD800 && ch <= 0xDFFF)) {
        return KeyEvent::character(static_cast<char32_t>(ch));
    }
    return std::nullopt;
}

// Translates one console MOUSE_EVENT_RECORD into a MouseEvent. `previous_buttons`
// tracks the console button bitmask so press/release transitions can be
// classified; `window_left`/`window_top` convert buffer cell coordinates into
// 0-based window-relative cells. Returns nullopt for events MouseEvent cannot
// represent (horizontal wheel, unmapped buttons).
std::optional<MouseEvent> translate_mouse_event(const MOUSE_EVENT_RECORD& mouse,
                                                DWORD& previous_buttons,
                                                int window_left,
                                                int window_top) {
    MouseEvent event;
    event.x = static_cast<int>(mouse.dwMousePosition.X) - window_left;
    event.y = static_cast<int>(mouse.dwMousePosition.Y) - window_top;

    const DWORD flags = mouse.dwEventFlags;
    if ((flags & MOUSE_MOVED) != 0) {
        // Pointer motion: reported as hover/drag motion that never carries a
        // press transition (so hover highlight does not also fire a click).
        // A held button is still reported to allow drag detection.
        event.moved = true;
        const DWORD held = mouse.dwButtonState;
        if ((held & FROM_LEFT_1ST_BUTTON_PRESSED) != 0) {
            event.button = MouseButton::Left;
        } else if ((held & FROM_LEFT_2ND_BUTTON_PRESSED) != 0) {
            event.button = MouseButton::Middle;
        } else if ((held & RIGHTMOST_BUTTON_PRESSED) != 0) {
            event.button = MouseButton::Right;
        }
        return event;
    }
    if ((flags & MOUSE_WHEELED) != 0) {
        const short delta = static_cast<short>(HIWORD(mouse.dwButtonState));
        if (delta > 0) {
            event.button = MouseButton::WheelUp;
        } else if (delta < 0) {
            event.button = MouseButton::WheelDown;
        } else {
            return std::nullopt;
        }
        event.pressed = true; // a wheel notch is a discrete action
        return event;
    }
    if ((flags & MOUSE_HWHEELED) != 0) {
        return std::nullopt; // no horizontal wheel in MouseEvent
    }

    // Press/release (and double-click, which is a press with a flag): find the
    // button whose state changed since the previous event.
    const DWORD current = mouse.dwButtonState;
    const DWORD changed = current ^ previous_buttons;
    previous_buttons = current;
    if (changed == 0) {
        return std::nullopt;
    }
    if ((changed & FROM_LEFT_1ST_BUTTON_PRESSED) != 0) {
        event.button = MouseButton::Left;
        event.pressed = (current & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
    } else if ((changed & FROM_LEFT_2ND_BUTTON_PRESSED) != 0) {
        event.button = MouseButton::Middle;
        event.pressed = (current & FROM_LEFT_2ND_BUTTON_PRESSED) != 0;
    } else if ((changed & RIGHTMOST_BUTTON_PRESSED) != 0) {
        event.button = MouseButton::Right;
        event.pressed = (current & RIGHTMOST_BUTTON_PRESSED) != 0;
    } else {
        return std::nullopt;
    }
    return event;
}

#else // POSIX

volatile std::sig_atomic_t g_resize_signal = 0;

void handle_sigwinch(int /*signal*/) {
    g_resize_signal = 1;
}

KeyEvent map_csi_sequence(const std::string& params, char final) {
    int number = 0;
    for (char c : params) {
        if (c >= '0' && c <= '9') {
            number = number * 10 + (c - '0');
        } else {
            break;
        }
    }
    switch (final) {
    case 'A':
        return KeyEvent::special(Key::Up);
    case 'B':
        return KeyEvent::special(Key::Down);
    case 'C':
        return KeyEvent::special(Key::Right);
    case 'D':
        return KeyEvent::special(Key::Left);
    case 'H':
        return KeyEvent::special(Key::Home);
    case 'F':
        return KeyEvent::special(Key::End);
    case 'P':
        return KeyEvent::special(Key::F1);
    case 'Q':
        return KeyEvent::special(Key::F2);
    case 'R':
        return KeyEvent::special(Key::F3);
    case 'S':
        return KeyEvent::special(Key::F4);
    case '~':
        switch (number) {
        case 1:
        case 7:
            return KeyEvent::special(Key::Home);
        case 2:
            return KeyEvent::special(Key::Insert);
        case 3:
            return KeyEvent::special(Key::Delete);
        case 4:
        case 8:
            return KeyEvent::special(Key::End);
        case 5:
            return KeyEvent::special(Key::PageUp);
        case 6:
            return KeyEvent::special(Key::PageDown);
        case 11:
            return KeyEvent::special(Key::F1);
        case 12:
            return KeyEvent::special(Key::F2);
        case 13:
            return KeyEvent::special(Key::F3);
        case 14:
            return KeyEvent::special(Key::F4);
        case 15:
            return KeyEvent::special(Key::F5);
        case 17:
            return KeyEvent::special(Key::F6);
        case 18:
            return KeyEvent::special(Key::F7);
        case 19:
            return KeyEvent::special(Key::F8);
        case 20:
            return KeyEvent::special(Key::F9);
        case 21:
            return KeyEvent::special(Key::F10);
        case 23:
            return KeyEvent::special(Key::F11);
        case 24:
            return KeyEvent::special(Key::F12);
        default:
            return KeyEvent::special(Key::None);
        }
    default:
        return KeyEvent::special(Key::None);
    }
}

#endif // _WIN32

std::string cursor_position(int x, int y) {
    std::string out = "\x1b[";
    out += std::to_string(y + 1);
    out += ';';
    out += std::to_string(x + 1);
    out += 'H';
    return out;
}

bool cell_equal(const Cell& left, const Cell& right) {
    return left.glyph == right.glyph && left.style == right.style &&
           left.continuation == right.continuation;
}

// Parses a non-negative decimal integer at `position`, advancing it. Refuses
// absurdly large values so malformed sequences cannot overflow.
bool parse_sgr_number(std::string_view text, std::size_t& position,
                      int& value) {
    const std::size_t start = position;
    int number = 0;
    while (position < text.size() && text[position] >= '0' &&
           text[position] <= '9') {
        number = number * 10 + (text[position] - '0');
        if (number > 1'000'000) {
            return false;
        }
        ++position;
    }
    if (position == start) {
        return false;
    }
    value = number;
    return true;
}

} // namespace

KeyEvent KeyEvent::special(Key key) {
    return KeyEvent{key, 0};
}

KeyEvent KeyEvent::character(char32_t ch) {
    return KeyEvent{Key::Char, ch};
}

bool KeyEvent::is(char32_t wanted) const {
    if (key != Key::Char) {
        return false;
    }
    const auto fold = [](char32_t value) -> char32_t {
        if (value >= U'A' && value <= U'Z') {
            return value + (U'a' - U'A');
        }
        return value;
    };
    return fold(ch) == fold(wanted);
}

InputEvent InputEvent::from_key(KeyEvent event) {
    InputEvent input;
    input.kind = Kind::Key;
    input.key = event;
    return input;
}

InputEvent InputEvent::from_mouse(MouseEvent event) {
    InputEvent input;
    input.kind = Kind::Mouse;
    input.mouse = event;
    return input;
}

std::optional<MouseEvent> parse_sgr_mouse(std::string_view sequence) {
    // ESC [ < b ; x ; y (M|m) with 1-based coordinates.
    if (sequence.size() < 9) {
        return std::nullopt;
    }
    if (sequence[0] != '\x1b' || sequence[1] != '[' || sequence[2] != '<') {
        return std::nullopt;
    }
    const char final_char = sequence.back();
    if (final_char != 'M' && final_char != 'm') {
        return std::nullopt;
    }
    const std::string_view body = sequence.substr(3, sequence.size() - 4);
    std::size_t position = 0;
    int code = 0;
    int x = 0;
    int y = 0;
    if (!parse_sgr_number(body, position, code)) {
        return std::nullopt;
    }
    if (position >= body.size() || body[position] != ';') {
        return std::nullopt;
    }
    ++position;
    if (!parse_sgr_number(body, position, x)) {
        return std::nullopt;
    }
    if (position >= body.size() || body[position] != ';') {
        return std::nullopt;
    }
    ++position;
    if (!parse_sgr_number(body, position, y)) {
        return std::nullopt;
    }
    if (position != body.size()) {
        return std::nullopt;
    }
    // SGR coordinates are 1-based terminal cells; MouseEvent is 0-based.
    if (x < 1 || y < 1) {
        return std::nullopt;
    }

    MouseEvent event;
    event.x = x - 1;
    event.y = y - 1;
    const bool motion = (code & 32) != 0; // bit 5: pointer motion
    const bool wheel = (code & 64) != 0;  // bit 6: wheel
    const int low = code & 3;
    if (wheel) {
        if (low == 0) {
            event.button = MouseButton::WheelUp;
        } else if (low == 1) {
            event.button = MouseButton::WheelDown;
        } else {
            return std::nullopt;
        }
        event.pressed = true; // a wheel notch is a discrete action
        return event;
    }
    if (low == 0) {
        event.button = MouseButton::Left;
    } else if (low == 1) {
        event.button = MouseButton::Middle;
    } else if (low == 2) {
        event.button = MouseButton::Right;
    } else if (!motion) {
        return std::nullopt; // button 3 without motion is not an SGR report
    }
    // Modifier bits (2/3/4) are ignored: MouseEvent has no modifier fields.
    if (motion) {
        event.moved = true;
        // Motion never reports a press transition, so hover/click consumers do
        // not treat every drag step as a click. The held button (if any) is
        // still reported so drag gestures can be recognised.
        event.pressed = false;
    } else if (final_char == 'm') {
        event.pressed = false; // release
    } else {
        event.pressed = true; // press
    }
    return event;
}

struct Terminal::Impl {
    bool active = false;
    int width = 0;
    int height = 0;
    bool resize_pending = false;
    std::deque<InputEvent> pending;

    // Previous frame cache for diff rendering (full Style including RGB).
    std::vector<Cell> prev_cells;
    int prev_width = 0;
    int prev_height = 0;
    Theme prev_theme = Theme::Dark;
    bool cache_valid = false;

    void flush(std::string_view utf8_bytes);
    bool refresh_size();
    // Builds the escape-sequence output for a frame and updates the diff cache.
    // Returns an empty string when nothing changed. Split from render() so the
    // serialisation can be exercised by headless harnesses.
    std::string render_frame(const Canvas& canvas, Theme theme);
    void render(const Canvas& canvas, Theme theme);

#ifdef _WIN32
    HANDLE in = INVALID_HANDLE_VALUE;
    HANDLE out = INVALID_HANDLE_VALUE;
    DWORD saved_in_mode = 0;
    DWORD saved_out_mode = 0;
    bool have_in_mode = false;
    bool have_out_mode = false;
    UINT saved_in_cp = 0;
    UINT saved_out_cp = 0;
    bool have_cp = false;
    int window_left = 0;
    int window_top = 0;
    DWORD mouse_buttons = 0;

    void restore_console();
#else
    struct termios saved_termios {};
    bool have_termios = false;
    struct sigaction old_winch {};
    bool have_winch = false;
    std::string inbuf;

    std::optional<InputEvent> parse_buffered();
#endif
};

#ifdef _WIN32

void Terminal::Impl::restore_console() {
    if (have_out_mode && out != INVALID_HANDLE_VALUE && out != nullptr) {
        SetConsoleMode(out, saved_out_mode);
        have_out_mode = false;
    }
    if (have_in_mode && in != INVALID_HANDLE_VALUE && in != nullptr) {
        SetConsoleMode(in, saved_in_mode);
        have_in_mode = false;
    }
    if (have_cp) {
        SetConsoleCP(saved_in_cp);
        SetConsoleOutputCP(saved_out_cp);
        have_cp = false;
    }
}

void Terminal::Impl::flush(std::string_view utf8_bytes) {
    if (utf8_bytes.empty() || out == INVALID_HANDLE_VALUE ||
        out == nullptr) {
        return;
    }
    const std::wstring wide = utf8_to_utf16(utf8_bytes);
    std::size_t offset = 0;
    while (offset < wide.size()) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(wide.size() - offset, kWriteChunk));
        DWORD written = 0;
        if (!WriteConsoleW(out, wide.data() + offset, chunk, &written,
                           nullptr) ||
            written == 0) {
            break;
        }
        offset += written;
    }
}

bool Terminal::Impl::refresh_size() {
    if (out == INVALID_HANDLE_VALUE || out == nullptr) {
        return false;
    }
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (!GetConsoleScreenBufferInfo(out, &info)) {
        return false;
    }
    window_left = static_cast<int>(info.srWindow.Left);
    window_top = static_cast<int>(info.srWindow.Top);
    const int new_width =
        static_cast<int>(info.srWindow.Right - info.srWindow.Left) + 1;
    const int new_height =
        static_cast<int>(info.srWindow.Bottom - info.srWindow.Top) + 1;
    if (new_width <= 0 || new_height <= 0) {
        return false;
    }
    if (new_width == width && new_height == height) {
        return false;
    }
    width = new_width;
    height = new_height;
    resize_pending = true;
    return true;
}

#else // POSIX

void Terminal::Impl::flush(std::string_view utf8_bytes) {
    const char* data = utf8_bytes.data();
    std::size_t left = utf8_bytes.size();
    while (left > 0) {
        const ssize_t written = ::write(STDOUT_FILENO, data, left);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        data += written;
        left -= static_cast<std::size_t>(written);
    }
}

bool Terminal::Impl::refresh_size() {
    struct winsize size {};
    int new_width = 0;
    int new_height = 0;
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0) {
        new_width = size.ws_col;
        new_height = size.ws_row;
    }
    if (new_width <= 0 || new_height <= 0) {
        new_width = 80;
        new_height = 24;
    }
    if (new_width == width && new_height == height) {
        return false;
    }
    width = new_width;
    height = new_height;
    resize_pending = true;
    return true;
}

std::optional<InputEvent> Terminal::Impl::parse_buffered() {
    if (inbuf.empty()) {
        return std::nullopt;
    }
    const auto byte = [this](std::size_t index) {
        return static_cast<unsigned char>(inbuf[index]);
    };
    const unsigned char first = byte(0);
    if (first == 0x1B) {
        if (inbuf.size() == 1) {
            return std::nullopt; // caller decides whether it is a lone ESC
        }
        const char second = inbuf[1];
        if (second == '[') {
            std::size_t end = 2;
            while (end < inbuf.size() &&
                   !(byte(end) >= 0x40 && byte(end) <= 0x7E)) {
                ++end;
            }
            if (end >= inbuf.size()) {
                if (inbuf.size() > 32) {
                    // Malformed sequence; drop the ESC and report Escape.
                    inbuf.erase(0, 1);
                    return InputEvent::from_key(KeyEvent::special(Key::Escape));
                }
                return std::nullopt;
            }
            const std::string params = inbuf.substr(2, end - 2);
            const char final_char = inbuf[end];
            // SGR mouse report: ESC [ < b ; x ; y (M|m).
            if (!params.empty() && params.front() == '<' &&
                (final_char == 'M' || final_char == 'm')) {
                const std::string sequence = inbuf.substr(0, end + 1);
                inbuf.erase(0, end + 1);
                if (const std::optional<MouseEvent> mouse =
                        parse_sgr_mouse(sequence)) {
                    return InputEvent::from_mouse(*mouse);
                }
                return InputEvent::from_key(KeyEvent::special(Key::None));
            }
            inbuf.erase(0, end + 1);
            return InputEvent::from_key(
                map_csi_sequence(params, final_char));
        }
        if (second == 'O') {
            if (inbuf.size() < 3) {
                return std::nullopt;
            }
            const char final_char = inbuf[2];
            inbuf.erase(0, 3);
            switch (final_char) {
            case 'P':
                return InputEvent::from_key(KeyEvent::special(Key::F1));
            case 'Q':
                return InputEvent::from_key(KeyEvent::special(Key::F2));
            case 'R':
                return InputEvent::from_key(KeyEvent::special(Key::F3));
            case 'S':
                return InputEvent::from_key(KeyEvent::special(Key::F4));
            case 'A':
                return InputEvent::from_key(KeyEvent::special(Key::Up));
            case 'B':
                return InputEvent::from_key(KeyEvent::special(Key::Down));
            case 'C':
                return InputEvent::from_key(KeyEvent::special(Key::Right));
            case 'D':
                return InputEvent::from_key(KeyEvent::special(Key::Left));
            case 'H':
                return InputEvent::from_key(KeyEvent::special(Key::Home));
            case 'F':
                return InputEvent::from_key(KeyEvent::special(Key::End));
            default:
                return InputEvent::from_key(KeyEvent::special(Key::None));
            }
        }
        inbuf.erase(0, 1);
        return InputEvent::from_key(KeyEvent::special(Key::Escape));
    }
    if (first == 0x0D || first == 0x0A) {
        inbuf.erase(0, 1);
        return InputEvent::from_key(KeyEvent::special(Key::Enter));
    }
    if (first == 0x09) {
        inbuf.erase(0, 1);
        return InputEvent::from_key(KeyEvent{Key::Tab, U'\t'});
    }
    if (first == 0x7F || first == 0x08) {
        inbuf.erase(0, 1);
        return InputEvent::from_key(KeyEvent::special(Key::Backspace));
    }
    if (first == 0x20) {
        inbuf.erase(0, 1);
        return InputEvent::from_key(KeyEvent{Key::Space, U' '});
    }
    if (first < 0x20) {
        inbuf.erase(0, 1);
        // Other control keys are ignored.
        return InputEvent::from_key(KeyEvent::special(Key::None));
    }
    std::size_t length = 1;
    if (first >= 0xF0) {
        length = 4;
    } else if (first >= 0xE0) {
        length = 3;
    } else if (first >= 0xC0) {
        length = 2;
    }
    if (inbuf.size() < length) {
        return std::nullopt;
    }
    const std::string sequence = inbuf.substr(0, length);
    inbuf.erase(0, length);
    const std::u32string decoded = utf8_decode(sequence);
    if (decoded.empty() || decoded.front() == 0xFFFD) {
        return InputEvent::from_key(KeyEvent::special(Key::None));
    }
    return InputEvent::from_key(KeyEvent::character(decoded.front()));
}

#endif // _WIN32

std::string Terminal::Impl::render_frame(const Canvas& canvas, Theme theme) {
    const int canvas_width = canvas.width();
    const int canvas_height = canvas.height();
    const bool size_changed =
        canvas_width != prev_width || canvas_height != prev_height;
    const bool full = !cache_valid || size_changed || theme != prev_theme;

    const auto append_truecolor = [](std::string& out, int layer,
                                     const Rgb& color) {
        // layer 38 = foreground, 48 = background.
        out += ';';
        out += std::to_string(layer);
        out += ";2;";
        out += std::to_string(static_cast<int>(color.r));
        out += ';';
        out += std::to_string(static_cast<int>(color.g));
        out += ';';
        out += std::to_string(static_cast<int>(color.b));
    };

    const auto style_sgr = [theme, &append_truecolor](const Style& style) {
        // Monochrome theme roles supply any channel without an explicit RGB
        // override; both fg and bg are always set so state cannot leak between
        // cells. Dark: ink = white on black, inverse = black on white.
        // Light: swapped.
        int fg_role = 0;
        int bg_role = 0;
        if (theme == Theme::Dark) {
            fg_role = style.ink ? 97 : 30;
            bg_role = style.ink ? 40 : 107;
        } else {
            fg_role = style.ink ? 30 : 97;
            bg_role = style.ink ? 107 : 40;
        }
        std::string out = "\x1b[0";
        if (style.fg) {
            append_truecolor(out, 38, *style.fg);
        } else {
            out += ';';
            out += std::to_string(fg_role);
        }
        if (style.bg) {
            append_truecolor(out, 48, *style.bg);
        } else {
            out += ';';
            out += std::to_string(bg_role);
        }
        if (style.bold) {
            out += ";1";
        }
        if (style.underline) {
            out += ";4";
        }
        out += 'm';
        return out;
    };

    std::string frame;
    frame.reserve(static_cast<std::size_t>(canvas_width) *
                      static_cast<std::size_t>(canvas_height) * 3 +
                  32);
    Style current_style{};
    bool have_current_style = false;

    if (full) {
        // Clear the whole screen using the theme's background colour so stale
        // cells from an old frame cannot survive a resize or invalidate.
        frame += style_sgr(Style{});
        frame += "\x1b[2J\x1b[H";
        current_style = Style{};
        have_current_style = true;
    }

    for (int y = 0; y < canvas_height; ++y) {
        bool in_run = false;
        for (int x = 0; x < canvas_width; ++x) {
            const Cell& cell = canvas.cell(x, y);
            bool changed = full;
            if (!full) {
                const Cell& previous =
                    prev_cells[static_cast<std::size_t>(y) *
                                   static_cast<std::size_t>(prev_width) +
                               static_cast<std::size_t>(x)];
                changed = !cell_equal(cell, previous);
            }
            if (!changed) {
                in_run = false;
                continue;
            }
            if (cell.continuation) {
                // Continuation cells are covered by their head glyph and are
                // never emitted on their own.
                in_run = false;
                continue;
            }
            if (!in_run) {
                frame += cursor_position(x, y);
            }
            if (!have_current_style || !(cell.style == current_style)) {
                frame += style_sgr(cell.style);
                current_style = cell.style;
                have_current_style = true;
            }
            const int glyph_width = text_width(cell.glyph);
            if (glyph_width >= 2 && x + 1 >= canvas_width) {
                // Defensive: never emit half a wide glyph in the last column.
                frame += ' ';
            } else {
                frame += cell.glyph;
            }
            in_run = true;
            if (x + 1 < canvas_width &&
                canvas.cell(x + 1, y).continuation) {
                ++x; // the head glyph already advanced the cursor over it
            }
        }
    }

    if (!frame.empty()) {
        frame += "\x1b[0m"; // reset attributes at the end of every frame
    }

    prev_cells.resize(static_cast<std::size_t>(canvas_width) *
                      static_cast<std::size_t>(canvas_height));
    for (int y = 0; y < canvas_height; ++y) {
        for (int x = 0; x < canvas_width; ++x) {
            prev_cells[static_cast<std::size_t>(y) *
                           static_cast<std::size_t>(canvas_width) +
                       static_cast<std::size_t>(x)] = canvas.cell(x, y);
        }
    }
    prev_width = canvas_width;
    prev_height = canvas_height;
    prev_theme = theme;
    cache_valid = true;
    return frame;
}

void Terminal::Impl::render(const Canvas& canvas, Theme theme) {
    const std::string frame = render_frame(canvas, theme);
    if (!frame.empty()) {
        flush(frame);
    }
}

Terminal::Terminal() : impl_(std::make_unique<Impl>()) {}

Terminal::~Terminal() {
    shutdown();
}

std::expected<void, std::string> Terminal::init() {
    if (!impl_) {
        impl_ = std::make_unique<Impl>();
    }
    Impl& state = *impl_;
    if (state.active) {
        return {};
    }

#ifdef _WIN32
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    const auto invalid = [](HANDLE handle) {
        return handle == INVALID_HANDLE_VALUE || handle == nullptr;
    };
    if (invalid(in) || invalid(out)) {
        return std::unexpected(std::string(
            "GlyphForge needs an interactive terminal: stdin/stdout are not "
            "console handles"));
    }
    DWORD in_mode = 0;
    DWORD out_mode = 0;
    if (!GetConsoleMode(in, &in_mode) || !GetConsoleMode(out, &out_mode)) {
        return std::unexpected(std::string(
            "GlyphForge needs an interactive terminal: stdin/stdout are not "
            "consoles"));
    }
    state.in = in;
    state.out = out;
    state.saved_in_mode = in_mode;
    state.saved_out_mode = out_mode;
    state.have_in_mode = true;
    state.have_out_mode = true;
    state.saved_in_cp = GetConsoleCP();
    state.saved_out_cp = GetConsoleOutputCP();
    state.have_cp = true;

    // Raw input: no line buffering, echo, processed keys or quick-edit. Window
    // events are needed so resizes are observable, and mouse input so hover and
    // clicks arrive as MOUSE_EVENT records.
    const DWORD new_in_mode = ENABLE_EXTENDED_FLAGS | ENABLE_WINDOW_INPUT |
                              ENABLE_MOUSE_INPUT;
    if (!SetConsoleMode(in, new_in_mode)) {
        state.restore_console();
        return std::unexpected(
            std::string("failed to configure the console input mode"));
    }
    // VT output lets us use ANSI SGR/cursor/alternate-screen sequences.
    const DWORD new_out_mode =
        (out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) &
        ~ENABLE_WRAP_AT_EOL_OUTPUT;
    if (!SetConsoleMode(out, new_out_mode)) {
        state.restore_console();
        return std::unexpected(std::string(
            "this console does not support ANSI/VT output (Windows 10+ is "
            "required)"));
    }
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
#else
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        return std::unexpected(std::string(
            "GlyphForge needs an interactive terminal: stdin/stdout are not "
            "TTYs"));
    }
    if (tcgetattr(STDIN_FILENO, &state.saved_termios) != 0) {
        return std::unexpected(
            std::string("failed to read the terminal attributes"));
    }
    state.have_termios = true;
    struct termios raw = state.saved_termios;
    raw.c_iflag &= static_cast<tcflag_t>(
        ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON));
    raw.c_oflag &= static_cast<tcflag_t>(~OPOST);
    raw.c_lflag &=
        static_cast<tcflag_t>(~(ECHO | ECHONL | ICANON | ISIG | IEXTEN));
    raw.c_cflag &= static_cast<tcflag_t>(~(CSIZE | PARENB));
    raw.c_cflag |= static_cast<tcflag_t>(CS8);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
        state.have_termios = false;
        return std::unexpected(
            std::string("failed to enable raw terminal mode"));
    }
    struct sigaction action {};
    action.sa_handler = handle_sigwinch;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGWINCH, &action, &state.old_winch) == 0) {
        state.have_winch = true;
    }
    g_resize_signal = 0;
#endif

    (void)state.refresh_size();
    state.resize_pending = false;
    state.cache_valid = false;
    state.pending.clear();
#ifdef _WIN32
    state.mouse_buttons = 0; // no buttons held before the first mouse record
#else
    state.inbuf.clear();
#endif
    state.active = true;
    // Enter the alternate screen, clear it, home the cursor, hide the cursor.
    state.flush("\x1b[?1049h\x1b[2J\x1b[H\x1b[?25l");
#ifndef _WIN32
    // SGR mouse coordinates (1006) plus any-motion tracking (1003), so hover
    // moves are reported as well as button presses.
    state.flush("\x1b[?1006h\x1b[?1003h");
#endif
    return {};
}

void Terminal::shutdown() {
    if (!impl_ || !impl_->active) {
        return;
    }
    Impl& state = *impl_;
    // Disable mouse tracking, leave the alternate screen, show the cursor and
    // reset attributes.
#ifdef _WIN32
    state.flush("\x1b[0m\x1b[?25h\x1b[?1049l");
#else
    state.flush("\x1b[0m\x1b[?1006l\x1b[?1003l\x1b[?25h\x1b[?1049l");
#endif
    state.active = false;
    state.cache_valid = false;
    state.resize_pending = false;
    state.pending.clear();
    state.prev_cells.clear();
    state.prev_width = 0;
    state.prev_height = 0;
    state.width = 0;
    state.height = 0;
#ifdef _WIN32
    state.mouse_buttons = 0;
    state.restore_console();
    state.in = INVALID_HANDLE_VALUE;
    state.out = INVALID_HANDLE_VALUE;
#else
    if (state.have_termios) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &state.saved_termios);
        state.have_termios = false;
    }
    if (state.have_winch) {
        sigaction(SIGWINCH, &state.old_winch, nullptr);
        state.have_winch = false;
    }
    state.inbuf.clear();
    g_resize_signal = 0;
#endif
}

bool Terminal::active() const {
    return impl_ && impl_->active;
}

int Terminal::width() const {
    return impl_ ? impl_->width : 0;
}

int Terminal::height() const {
    return impl_ ? impl_->height : 0;
}

std::optional<InputEvent> Terminal::read_event(int timeout_ms) {
    if (!impl_ || !impl_->active) {
        return std::nullopt;
    }
    Impl& state = *impl_;
    if (!state.pending.empty()) {
        const InputEvent event = state.pending.front();
        state.pending.pop_front();
        return event;
    }

#ifdef _WIN32
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        DWORD wait_ms = INFINITE;
        if (timeout_ms == 0) {
            wait_ms = 0;
        } else if (timeout_ms > 0) {
            const auto elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count();
            if (elapsed >= timeout_ms) {
                return std::nullopt;
            }
            wait_ms = static_cast<DWORD>(timeout_ms - elapsed);
        }
        const DWORD wait_result = WaitForSingleObject(state.in, wait_ms);
        if (wait_result == WAIT_TIMEOUT) {
            return std::nullopt;
        }
        if (wait_result != WAIT_OBJECT_0) {
            return std::nullopt;
        }
        INPUT_RECORD record{};
        DWORD read = 0;
        if (!ReadConsoleInputW(state.in, &record, 1, &read) || read == 0) {
            return std::nullopt;
        }
        switch (record.EventType) {
        case WINDOW_BUFFER_SIZE_EVENT:
            (void)state.refresh_size();
            state.resize_pending = true;
            return std::nullopt;
        case KEY_EVENT: {
            const KEY_EVENT_RECORD& key = record.Event.KeyEvent;
            if (!key.bKeyDown) {
                break;
            }
            const std::optional<KeyEvent> event = translate_key_event(key);
            if (!event) {
                break;
            }
            for (WORD repeat = 1; repeat < key.wRepeatCount; ++repeat) {
                state.pending.push_back(InputEvent::from_key(*event));
            }
            return InputEvent::from_key(*event);
        }
        case MOUSE_EVENT: {
            const std::optional<MouseEvent> mouse = translate_mouse_event(
                record.Event.MouseEvent, state.mouse_buttons, state.window_left,
                state.window_top);
            if (!mouse) {
                break;
            }
            return InputEvent::from_mouse(*mouse);
        }
        default:
            break; // focus and other console events are ignored
        }
    }
#else
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        for (;;) {
            const std::optional<InputEvent> parsed = state.parse_buffered();
            if (!parsed) {
                break;
            }
            if (parsed->kind == InputEvent::Kind::Mouse) {
                return parsed;
            }
            if (parsed->key.key != Key::None) {
                return parsed;
            }
        }
        if (g_resize_signal != 0) {
            g_resize_signal = 0;
            (void)state.refresh_size();
            state.resize_pending = true;
            return std::nullopt;
        }
        int wait_ms = -1;
        const bool lone_escape = state.inbuf == "\x1b";
        if (lone_escape || !state.inbuf.empty()) {
            wait_ms = 20; // wait briefly for the rest of an escape sequence
        } else if (timeout_ms == 0) {
            return std::nullopt;
        } else if (timeout_ms > 0) {
            const auto elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count();
            if (elapsed >= timeout_ms) {
                return std::nullopt;
            }
            wait_ms = static_cast<int>(timeout_ms - elapsed);
        }
        struct pollfd descriptor {};
        descriptor.fd = STDIN_FILENO;
        descriptor.events = POLLIN;
        const int poll_result = ::poll(&descriptor, 1, wait_ms);
        if (poll_result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::nullopt;
        }
        if (poll_result == 0) {
            if (lone_escape) {
                state.inbuf.clear();
                return InputEvent::from_key(KeyEvent::special(Key::Escape));
            }
            return std::nullopt;
        }
        char buffer[64];
        const ssize_t count = ::read(STDIN_FILENO, buffer, sizeof(buffer));
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            return std::nullopt;
        }
        if (count == 0) {
            return std::nullopt; // EOF
        }
        state.inbuf.append(buffer, static_cast<std::size_t>(count));
    }
#endif
}

std::optional<KeyEvent> Terminal::read_key(int timeout_ms) {
    if (!impl_ || !impl_->active) {
        return std::nullopt;
    }
    // Key-only compatibility wrapper: mouse events are skipped, and the timeout
    // budget is shared across the skipped events.
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        int wait_ms = timeout_ms;
        if (timeout_ms > 0) {
            const auto elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count();
            if (elapsed >= timeout_ms) {
                return std::nullopt;
            }
            wait_ms = static_cast<int>(timeout_ms - elapsed);
        }
        const std::optional<InputEvent> event = read_event(wait_ms);
        if (!event) {
            return std::nullopt; // timeout, resize, or no more input
        }
        if (event->kind == InputEvent::Kind::Key) {
            return event->key;
        }
    }
}

void Terminal::present(const Canvas& canvas, Theme theme) {
    if (!impl_ || !impl_->active) {
        return;
    }
    if (impl_->refresh_size()) {
        impl_->cache_valid = false; // force a full repaint at the new size
    }
    impl_->render(canvas, theme);
}

void Terminal::invalidate() {
    if (impl_) {
        impl_->cache_valid = false;
    }
}

bool Terminal::consume_resize() {
    if (!impl_ || !impl_->resize_pending) {
        return false;
    }
    impl_->resize_pending = false;
    return true;
}

} // namespace gf
