#pragma once

#include "canvas.hpp"

#include <cstdint>
#include <string>

namespace gf {

enum class Key {
    None,
    Up,
    Down,
    Left,
    Right,
    Enter,
    Escape,
    Space,
    Tab,
    Backspace,
    F5,
    F9,
    Char,
    Quit,
};

struct KeyEvent {
    Key key = Key::None;
    char32_t ch = 0;

    static KeyEvent special(Key key) {
        KeyEvent event;
        event.key = key;
        return event;
    }
    static KeyEvent character(char32_t ch) {
        KeyEvent event;
        event.key = Key::Char;
        event.ch = ch;
        return event;
    }
    bool is_char(char32_t wanted) const {
        return key == Key::Char && (ch == wanted ||
                                    (ch >= U'A' && ch <= U'Z' &&
                                     ch + 32 == wanted));
    }
};

// RAII terminal: enables UTF-8 + ANSI output, alternate screen, cursor hiding,
// raw-ish keyboard input, and restores everything on destruction.
class Terminal {
public:
    Terminal(bool color, bool ascii_borders);
    ~Terminal();
    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    // Returns false and sets `error` when terminal setup fails.
    bool init(std::string* error);
    KeyEvent read_key();
    void present(const Canvas& canvas);
    int width() const;
    int height() const;
    int min_width() const { return 50; }
    int min_height() const { return 14; }

private:
    void refresh_size();
    void restore();

    bool color_ = true;
    bool ascii_borders_ = false;
    bool initialized_ = false;
    int width_ = 80;
    int height_ = 24;
    int last_width_ = 0;
    int last_height_ = 0;

#ifdef _WIN32
    unsigned long saved_output_mode_ = 0;
    unsigned long saved_input_mode_ = 0;
    unsigned int saved_output_cp_ = 0;
    unsigned int saved_input_cp_ = 0;
    void* output_handle_ = nullptr;
    void* input_handle_ = nullptr;
#else
    bool raw_enabled_ = false;
    // Opaque storage for struct termios and winsize to avoid leaking platform
    // headers into the interface.
    unsigned char termios_storage_[512] = {};
    bool has_saved_termios_ = false;
#endif
};

} // namespace gf
