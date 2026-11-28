#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gf {

struct Color {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    bool defined = false;

    static Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        return Color{r, g, b, true};
    }
    bool operator==(const Color& other) const {
        return defined == other.defined && r == other.r && g == other.g &&
               b == other.b;
    }
};

// Parses "#rgb", "#rrggbb", a small named palette, or "default".
// Returns nullopt for an invalid color and stores a reason in `error`.
std::optional<Color> parse_color(std::string_view text, std::string* error);
std::optional<Color> parse_color(std::string_view text);

struct Style {
    Color fg;
    Color bg;
    bool bold = false;
    bool dim = false;
    bool underline = false;

    Style with_fg(Color color) const {
        Style copy = *this;
        copy.fg = color;
        return copy;
    }
    Style with_bg(Color color) const {
        Style copy = *this;
        copy.bg = color;
        return copy;
    }
    bool operator==(const Style& other) const {
        return fg == other.fg && bg == other.bg && bold == other.bold &&
               dim == other.dim && underline == other.underline;
    }
    bool operator!=(const Style& other) const { return !(*this == other); }
};

// A size-fixed grid of terminal cells. Text is written with UTF-8 aware
// clipping and wide-character handling. The canvas never emits ANSI escapes
// from content: control characters are discarded.
class Canvas {
public:
    Canvas(int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }
    void resize(int width, int height);
    void set_ascii_borders(bool ascii) { ascii_borders_ = ascii; }
    bool ascii_borders() const { return ascii_borders_; }

    void clear(const Style& style);
    // Draw one glyph in one cell. Glyphs should have a display width of 1.
    void put(int x, int y, std::string_view glyph, const Style& style);
    // Draw text starting at (x, y), clipped to the canvas and handled for
    // double-width glyphs.
    void put_text(int x, int y, std::string_view text, const Style& style);
    // Fill with spaces (or a one-cell glyph).
    void fill(int x, int y, int w, int h, const Style& style);
    void fill(int x, int y, int w, int h, std::string_view glyph,
              const Style& style);
    void hline(int x, int y, int w, std::string_view glyph,
               const Style& style);
    void vline(int x, int y, int h, std::string_view glyph,
               const Style& style);
    // A panel. Fills the interior with style.bg and draws a border using
    // `border_style` (defaults to style). Title is placed on the top edge.
    void box(int x, int y, int w, int h, const Style& style,
             std::string_view title = {},
             const Style* title_style = nullptr,
             const Style* border_style = nullptr);

    // Serialize. `color` false produces plain text (used by tests).
    std::string to_ansi(bool color = true) const;
    std::string to_plain() const;

private:
    struct Cell {
        std::string glyph = " ";
        Style style;
        bool continuation = false;
    };

    bool inside(int x, int y) const {
        return x >= 0 && y >= 0 && x < width_ && y < height_;
    }
    Cell& at(int x, int y) { return cells_[static_cast<std::size_t>(y * width_ + x)]; }
    const Cell& at(int x, int y) const {
        return cells_[static_cast<std::size_t>(y * width_ + x)];
    }
    void blank_cell(int x, int y, const Style& style);

    int width_ = 0;
    int height_ = 0;
    bool ascii_borders_ = false;
    std::vector<Cell> cells_;
};

} // namespace gf
