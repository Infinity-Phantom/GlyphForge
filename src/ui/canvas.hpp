// GlyphForge - monochrome terminal cell canvas.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gf {

// A monochrome drawing style. `ink` selects which of the two theme colours the
// glyph uses: true = "foreground", false = "background" (inverse). The terminal
// maps these roles to pure white / pure black per theme, so content is
// theme-independent.
struct Style {
    bool ink = true;
    bool bold = false;
    bool underline = false;

    bool operator==(const Style&) const = default;
};

struct Cell {
    std::string glyph = " "; // UTF-8, display width 1 (or 2 for wide glyphs)
    Style style;
    bool continuation = false; // right half of a double-width glyph
};

// Fixed-size grid of terminal cells. All writes are clipped. Wide glyphs occupy
// two cells; text wrapping is left to callers via utf8.hpp.
class Canvas {
public:
    Canvas() = default;
    Canvas(int width, int height);

    int width() const;
    int height() const;
    void resize(int width, int height);
    void clear(const Style& style = {});

    void put(int x, int y, std::string_view glyph, const Style& style = {});
    void text(int x, int y, std::string_view text, const Style& style = {});
    void fill(int x, int y, int width, int height, const Style& style = {});
    void fill(int x, int y, int width, int height, std::string_view glyph,
              const Style& style = {});
    void hline(int x, int y, int width, std::string_view glyph,
               const Style& style = {});
    void vline(int x, int y, int height, std::string_view glyph,
               const Style& style = {});

    // Draws a panel border (single or double line) and clears its interior to
    // `style`. The title is placed on the top border using `title_style`, which
    // defaults to the inverse of `style`.
    void box(int x, int y, int width, int height, const Style& style = {},
             std::string_view title = {}, bool double_line = false,
             const Style* title_style = nullptr);

    // Out-of-range coordinates return a blank cell.
    const Cell& cell(int x, int y) const;

    // Plain text dump for tests and headless diagnostics: rows joined by '\n',
    // trailing spaces trimmed, and a final newline after the last row.
    std::string to_plain() const;

private:
    Cell& mutable_cell(int x, int y);
    void blank(int x, int y, const Style& style);

    int width_ = 0;
    int height_ = 0;
    std::vector<Cell> cells_;
};

} // namespace gf
