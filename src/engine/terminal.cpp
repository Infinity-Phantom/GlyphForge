#include "terminal.hpp"

#include "utf8.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#include <cerrno>
#include <cstring>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace gf {
namespace {

void write_stdout(const std::string& text) {
    if (text.empty()) {
        return;
    }
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

[[maybe_unused]] char32_t utf8_decode_first(const std::string& bytes) {
    if (bytes.empty()) {
        return 0;
    }
    return utf8_decode(bytes).front();
}

#ifdef _WIN32
KeyEvent key_from_scan(unsigned int scan) {
    switch (scan) {
    case 72:
        return KeyEvent::special(Key::Up);
    case 80:
        return KeyEvent::special(Key::Down);
    case 75:
        return KeyEvent::special(Key::Left);
    case 77:
        return KeyEvent::special(Key::Right);
    case 63:
        return KeyEvent::special(Key::F5);
    case 67:
        return KeyEvent::special(Key::F9);
    default:
        return KeyEvent::special(Key::None);
    }
}
#else
KeyEvent parse_escape_sequence() {
    // We already consumed ESC. Read the remainder if it is immediately
    // available; a bare ESC is returned as Escape after a short wait.
    fd_set set;
    FD_ZERO(&set);
    FD_SET(STDIN_FILENO, &set);
    timeval timeout{};
    timeout.tv_usec = 35000;
    if (select(STDIN_FILENO + 1, &set, nullptr, nullptr, &timeout) <= 0) {
        return KeyEvent::special(Key::Escape);
    }
    char first = 0;
    if (read(STDIN_FILENO, &first, 1) != 1) {
        return KeyEvent::special(Key::Escape);
    }
    if (first != '[' && first != 'O') {
        return KeyEvent::special(Key::Escape);
    }
    std::string tail;
    while (tail.size() < 8) {
        fd_set inner;
        FD_ZERO(&inner);
        FD_SET(STDIN_FILENO, &inner);
        timeval inner_timeout{};
        inner_timeout.tv_usec = 35000;
        if (select(STDIN_FILENO + 1, &inner, nullptr, nullptr,
                   &inner_timeout) <= 0) {
            break;
        }
        char c = 0;
        if (read(STDIN_FILENO, &c, 1) != 1) {
            break;
        }
        tail.push_back(c);
        if ((c >= 'A' && c <= 'Z') || c == '~') {
            break;
        }
    }
    if (tail.empty()) {
        return KeyEvent::special(Key::Escape);
    }
    switch (tail[0]) {
    case 'A':
        return KeyEvent::special(Key::Up);
    case 'B':
        return KeyEvent::special(Key::Down);
    case 'C':
        return KeyEvent::special(Key::Right);
    case 'D':
        return KeyEvent::special(Key::Left);
    default:
        break;
    }
    if (tail == "15~") {
        return KeyEvent::special(Key::F5);
    }
    if (tail == "20~") {
        return KeyEvent::special(Key::F9);
    }
    return KeyEvent::special(Key::None);
}
#endif

} // namespace

Terminal::Terminal(bool color, bool ascii_borders)
    : color_(color), ascii_borders_(ascii_borders) {}

Terminal::~Terminal() {
    restore();
}

bool Terminal::init(std::string* error) {
    if (initialized_) {
        return true;
    }
#ifdef _WIN32
    output_handle_ = GetStdHandle(STD_OUTPUT_HANDLE);
    input_handle_ = GetStdHandle(STD_INPUT_HANDLE);
    if (output_handle_ == INVALID_HANDLE_VALUE ||
        input_handle_ == INVALID_HANDLE_VALUE) {
        if (error) {
            *error = "standard console handles are unavailable";
        }
        return false;
    }

    saved_output_cp_ = GetConsoleOutputCP();
    saved_input_cp_ = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    if (!GetConsoleMode(output_handle_, &saved_output_mode_)) {
        if (error) {
            *error = "this process is not attached to a Windows console";
        }
        return false;
    }
    unsigned long out_mode = saved_output_mode_;
    out_mode |= ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(output_handle_, out_mode);

    if (GetConsoleMode(input_handle_, &saved_input_mode_)) {
        unsigned long in_mode = saved_input_mode_;
        in_mode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT |
                     ENABLE_PROCESSED_INPUT);
        in_mode |= ENABLE_EXTENDED_FLAGS;
        SetConsoleMode(input_handle_, in_mode);
    }

    refresh_size();
    write_stdout("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H");
    SetConsoleTitleW(L"GlyphForge");
    initialized_ = true;
#else
    refresh_size();
    if (isatty(STDIN_FILENO)) {
        struct termios raw {};
        if (tcgetattr(STDIN_FILENO, &raw) != 0) {
            if (error) {
                *error = std::string("tcgetattr failed: ") + std::strerror(errno);
            }
            return false;
        }
        static_assert(sizeof(raw) <= sizeof(termios_storage_),
                      "termios storage is too small");
        std::memcpy(termios_storage_, &raw, sizeof(raw));
        has_saved_termios_ = true;
        struct termios mode = raw;
        mode.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR |
                          ICRNL | IXON);
        mode.c_oflag &= ~OPOST;
        mode.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
        mode.c_cflag &= ~(CSIZE | PARENB);
        mode.c_cflag |= CS8;
        mode.c_cc[VMIN] = 1;
        mode.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &mode) != 0) {
            if (error) {
                *error = std::string("tcsetattr failed: ") + std::strerror(errno);
            }
            return false;
        }
        raw_enabled_ = true;
    }
    write_stdout("\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H");
    initialized_ = true;
#endif
    return true;
}

void Terminal::restore() {
    if (!initialized_) {
        return;
    }
    write_stdout("\x1b[0m\x1b[?25h\x1b[?1049l");
#ifdef _WIN32
    if (output_handle_) {
        SetConsoleMode(output_handle_, saved_output_mode_);
    }
    if (input_handle_) {
        SetConsoleMode(input_handle_, saved_input_mode_);
    }
    SetConsoleOutputCP(saved_output_cp_);
    SetConsoleCP(saved_input_cp_);
#else
    if (raw_enabled_ && has_saved_termios_) {
        struct termios saved {};
        std::memcpy(&saved, termios_storage_, sizeof(saved));
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
    }
#endif
    initialized_ = false;
}

void Terminal::refresh_size() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleScreenBufferInfo(handle, &info)) {
        width_ = std::max<int>(info.srWindow.Right - info.srWindow.Left + 1, 20);
        height_ = std::max<int>(info.srWindow.Bottom - info.srWindow.Top + 1, 8);
    } else {
        width_ = 80;
        height_ = 24;
    }
#else
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 &&
        size.ws_row > 0) {
        width_ = std::max<int>(size.ws_col, 20);
        height_ = std::max<int>(size.ws_row, 8);
    } else {
        width_ = 80;
        height_ = 24;
    }
#endif
}

int Terminal::width() const { return width_; }
int Terminal::height() const { return height_; }

KeyEvent Terminal::read_key() {
#ifdef _WIN32
    while (true) {
        const int first = _getwch();
        if (first == -1) {
            return KeyEvent::special(Key::Quit);
        }
        if (first == 0 || first == 0xE0) {
            const int scan = _getwch();
            if (scan == -1) {
                return KeyEvent::special(Key::Quit);
            }
            const KeyEvent mapped = key_from_scan(static_cast<unsigned int>(scan));
            if (mapped.key != Key::None) {
                return mapped;
            }
            continue;
        }
        char32_t cp = static_cast<char32_t>(first);
        if (first >= 0xD800 && first <= 0xDBFF) {
            const int second = _getwch();
            if (second >= 0xDC00 && second <= 0xDFFF) {
                cp = 0x10000 + ((static_cast<char32_t>(first) - 0xD800) << 10) +
                     (static_cast<char32_t>(second) - 0xDC00);
            }
        }
        switch (cp) {
        case 3:
            return KeyEvent::special(Key::Quit);
        case 27:
            return KeyEvent::special(Key::Escape);
        case 13:
            return KeyEvent::special(Key::Enter);
        case 10:
            return KeyEvent::special(Key::Enter);
        case 9:
            return KeyEvent::special(Key::Tab);
        case 8:
            return KeyEvent::special(Key::Backspace);
        case 32:
            return KeyEvent::special(Key::Space);
        default:
            if (cp >= 32) {
                return KeyEvent::character(cp);
            }
            break;
        }
    }
#else
    char first = 0;
    const ssize_t n = read(STDIN_FILENO, &first, 1);
    if (n <= 0) {
        return KeyEvent::special(Key::Quit);
    }
    if (static_cast<unsigned char>(first) == 3) {
        return KeyEvent::special(Key::Quit);
    }
    if (first == 27) {
        return parse_escape_sequence();
    }
    if (first == '\r' || first == '\n') {
        return KeyEvent::special(Key::Enter);
    }
    if (first == '\t') {
        return KeyEvent::special(Key::Tab);
    }
    if (first == 127 || first == 8) {
        return KeyEvent::special(Key::Backspace);
    }
    if (first == ' ') {
        return KeyEvent::special(Key::Space);
    }

    std::string bytes(1, first);
    const unsigned char lead = static_cast<unsigned char>(first);
    std::size_t extra = 0;
    if ((lead & 0xE0) == 0xC0) {
        extra = 1;
    } else if ((lead & 0xF0) == 0xE0) {
        extra = 2;
    } else if ((lead & 0xF8) == 0xF0) {
        extra = 3;
    }
    for (std::size_t i = 0; i < extra; ++i) {
        char next = 0;
        if (read(STDIN_FILENO, &next, 1) != 1) {
            break;
        }
        bytes.push_back(next);
    }
    const char32_t cp = utf8_decode_first(bytes);
    if (cp >= 32) {
        return KeyEvent::character(cp);
    }
    return KeyEvent::special(Key::None);
#endif
}

void Terminal::present(const Canvas& canvas) {
    refresh_size();
    const int new_width = width_;
    const int new_height = height_;
    if (last_width_ != new_width || last_height_ != new_height) {
        write_stdout("\x1b[2J");
        last_width_ = new_width;
        last_height_ = new_height;
    }
    std::string frame;
    frame.reserve(static_cast<std::size_t>(canvas.width() * canvas.height() * 3));
    frame += "\x1b[H";
    frame += canvas.to_ansi(color_);
    frame += "\x1b[0m";
    write_stdout(frame);
}

} // namespace gf
