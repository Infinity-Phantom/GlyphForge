#include "canvas.hpp"

#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>
#include <unordered_map>

namespace gf {
namespace {

std::string lower_copy(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

const std::unordered_map<std::string, Color>& named_colors() {
    static const std::unordered_map<std::string, Color> colors = {
        {"black", Color::rgb(0, 0, 0)},
        {"ink", Color::rgb(12, 14, 20)},
        {"charcoal", Color::rgb(34, 38, 48)},
        {"dark_gray", Color::rgb(72, 78, 92)},
        {"dark_grey", Color::rgb(72, 78, 92)},
        {"gray", Color::rgb(138, 144, 158)},
        {"grey", Color::rgb(138, 144, 158)},
        {"silver", Color::rgb(190, 195, 205)},
        {"light_gray", Color::rgb(205, 209, 218)},
        {"light_grey", Color::rgb(205, 209, 218)},
        {"white", Color::rgb(240, 242, 248)},
        {"snow", Color::rgb(250, 250, 255)},
        {"red", Color::rgb(211, 72, 72)},
        {"bright_red", Color::rgb(255, 96, 96)},
        {"crimson", Color::rgb(190, 48, 78)},
        {"green", Color::rgb(86, 180, 110)},
        {"bright_green", Color::rgb(128, 230, 138)},
        {"lime", Color::rgb(160, 230, 96)},
        {"mint", Color::rgb(132, 224, 190)},
        {"forest", Color::rgb(52, 116, 82)},
        {"yellow", Color::rgb(222, 200, 88)},
        {"bright_yellow", Color::rgb(250, 225, 110)},
        {"gold", Color::rgb(242, 196, 84)},
        {"orange", Color::rgb(232, 150, 68)},
        {"brown", Color::rgb(142, 96, 64)},
        {"blue", Color::rgb(82, 132, 220)},
        {"bright_blue", Color::rgb(112, 172, 255)},
        {"navy", Color::rgb(44, 62, 110)},
        {"sky", Color::rgb(126, 198, 232)},
        {"cyan", Color::rgb(80, 200, 200)},
        {"teal", Color::rgb(68, 160, 148)},
        {"magenta", Color::rgb(196, 102, 196)},
        {"bright_magenta", Color::rgb(235, 134, 235)},
        {"purple", Color::rgb(142, 102, 200)},
        {"lavender", Color::rgb(188, 168, 232)},
        {"pink", Color::rgb(240, 150, 190)},
    };
    return colors;
}

std::string sgr_for(const Style& style) {
    std::string out = "\x1b[0";
    if (style.bold) {
        out += ";1";
    }
    if (style.dim) {
        out += ";2";
    }
    if (style.underline) {
        out += ";4";
    }
    if (style.fg.defined) {
        out += ";38;2;" + std::to_string(style.fg.r) + ";" +
               std::to_string(style.fg.g) + ";" + std::to_string(style.fg.b);
    }
    if (style.bg.defined) {
        out += ";48;2;" + std::to_string(style.bg.r) + ";" +
               std::to_string(style.bg.g) + ";" + std::to_string(style.bg.b);
    }
    out += "m";
    return out;
}

} // namespace

std::optional<Color> parse_color(std::string_view text, std::string* error) {
    std::string value = lower_copy(text);
    const auto first = value.find_first_not_of(" \t");
    const auto last = value.find_last_not_of(" \t");
    if (first == std::string::npos) {
        if (error) {
            *error = "color name is empty";
        }
        return std::nullopt;
    }
    value = value.substr(first, last - first + 1);
    if (value == "default" || value == "none" || value == "reset") {
        return Color{};
    }

    if (!value.empty() && value.front() == '#') {
        std::string hex = value.substr(1);
        if (hex.size() == 3) {
            hex = {hex[0], hex[0], hex[1], hex[1], hex[2], hex[2]};
        }
        if (hex.size() == 6) {
            const int r1 = hex_digit(hex[0]);
            const int r2 = hex_digit(hex[1]);
            const int g1 = hex_digit(hex[2]);
            const int g2 = hex_digit(hex[3]);
            const int b1 = hex_digit(hex[4]);
            const int b2 = hex_digit(hex[5]);
            if (r1 >= 0 && r2 >= 0 && g1 >= 0 && g2 >= 0 && b1 >= 0 &&
                b2 >= 0) {
                return Color::rgb(static_cast<std::uint8_t>(r1 * 16 + r2),
                                  static_cast<std::uint8_t>(g1 * 16 + g2),
                                  static_cast<std::uint8_t>(b1 * 16 + b2));
            }
        }
        if (error) {
            *error = "invalid hex color '" + std::string(text) + "'";
        }
        return std::nullopt;
    }

    const auto it = named_colors().find(value);
    if (it != named_colors().end()) {
        return it->second;
    }
    if (error) {
        *error = "unknown color '" + std::string(text) + "'";
    }
    return std::nullopt;
}

std::optional<Color> parse_color(std::string_view text) {
    return parse_color(text, nullptr);
}

Canvas::Canvas(int width, int height) {
    resize(width, height);
}

void Canvas::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    cells_.assign(static_cast<std::size_t>(width_ * height_), Cell{});
}

void Canvas::blank_cell(int x, int y, const Style& style) {
    if (!inside(x, y)) {
        return;
    }
    Cell& cell = at(x, y);
    if (cell.continuation) {
        if (x > 0) {
            at(x - 1, y).glyph = " ";
        }
        cell.continuation = false;
    } else if (cell.glyph != " " && x + 1 < width_ && at(x + 1, y).continuation) {
        at(x + 1, y).continuation = false;
        at(x + 1, y).glyph = " ";
    }
    cell.glyph = " ";
    cell.style = style;
    cell.continuation = false;
}

void Canvas::clear(const Style& style) {
    for (auto& cell : cells_) {
        cell.glyph = " ";
        cell.style = style;
        cell.continuation = false;
    }
}

void Canvas::put(int x, int y, std::string_view glyph, const Style& style) {
    if (!inside(x, y)) {
        return;
    }
    const int w = display_width(glyph);
    if (w <= 0) {
        return;
    }
    // Reject content that could smuggle terminal control sequences.
    bool safe = true;
    for (char32_t cp : utf8_decode(glyph)) {
        if (cp < 0x20 || cp == 0x7F) {
            safe = false;
            break;
        }
    }
    if (!safe) {
        blank_cell(x, y, style);
        return;
    }
    if (w == 1) {
        blank_cell(x, y, style);
        at(x, y).glyph = std::string(glyph);
        at(x, y).style = style;
        return;
    }
    if (x + 1 >= width_) {
        // A double-width glyph cannot be split across the right edge.
        blank_cell(x, y, style);
        return;
    }
    blank_cell(x, y, style);
    blank_cell(x + 1, y, style);
    at(x, y).glyph = std::string(glyph);
    at(x, y).style = style;
    at(x, y).continuation = false;
    at(x + 1, y).glyph = " ";
    at(x + 1, y).style = style;
    at(x + 1, y).continuation = true;
}

void Canvas::put_text(int x, int y, std::string_view text, const Style& style) {
    if (y < 0 || y >= height_) {
        return;
    }
    int cursor = x;
    int last_x = -1;
    for (char32_t cp : utf8_decode(text)) {
        const int w = glyph_width(cp);
        if (cp == '\n' || cp == '\r') {
            continue;
        }
        if (cp < 0x20 || cp == 0x7F) {
            continue;
        }
        if (w == 0) {
            if (last_x >= 0) {
                at(last_x, y).glyph += utf8_encode(cp);
            }
            continue;
        }
        if (cursor + w > width_) {
            break;
        }
        if (cursor >= 0) {
            if (w == 1) {
                blank_cell(cursor, y, style);
                at(cursor, y).glyph = utf8_encode(cp);
                at(cursor, y).style = style;
                last_x = cursor;
            } else {
                blank_cell(cursor, y, style);
                blank_cell(cursor + 1, y, style);
                at(cursor, y).glyph = utf8_encode(cp);
                at(cursor, y).style = style;
                at(cursor + 1, y).style = style;
                at(cursor + 1, y).continuation = true;
                last_x = cursor;
            }
        }
        cursor += w;
    }
}

void Canvas::fill(int x, int y, int w, int h, const Style& style) {
    fill(x, y, w, h, " ", style);
}

void Canvas::fill(int x, int y, int w, int h, std::string_view glyph,
                  const Style& style) {
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            if (inside(xx, yy)) {
                blank_cell(xx, yy, style);
                if (glyph != " ") {
                    put(xx, yy, glyph, style);
                }
            }
        }
    }
}

void Canvas::hline(int x, int y, int w, std::string_view glyph,
                   const Style& style) {
    for (int i = 0; i < w; ++i) {
        put(x + i, y, glyph, style);
    }
}

void Canvas::vline(int x, int y, int h, std::string_view glyph,
                   const Style& style) {
    for (int i = 0; i < h; ++i) {
        put(x, y + i, glyph, style);
    }
}

void Canvas::box(int x, int y, int w, int h, const Style& style,
                 std::string_view title, const Style* title_style,
                 const Style* border_style) {
    if (w <= 0 || h <= 0) {
        return;
    }
    const Style& border = border_style ? *border_style : style;
    fill(x, y, w, h, " ", style);
    const bool ascii = ascii_borders_;
    const std::string tl = ascii ? "+" : "\u250C";
    const std::string tr = ascii ? "+" : "\u2510";
    const std::string bl = ascii ? "+" : "\u2514";
    const std::string br = ascii ? "+" : "\u2518";
    const std::string horizontal = ascii ? "-" : "\u2500";
    const std::string vertical = ascii ? "|" : "\u2502";

    hline(x + 1, y, w - 2, horizontal, border);
    hline(x + 1, y + h - 1, w - 2, horizontal, border);
    vline(x, y + 1, h - 2, vertical, border);
    vline(x + w - 1, y + 1, h - 2, vertical, border);
    put(x, y, tl, border);
    put(x + w - 1, y, tr, border);
    put(x, y + h - 1, bl, border);
    put(x + w - 1, y + h - 1, br, border);

    if (!title.empty() && w > 6) {
        const std::string fitted = truncate_width(title, w - 6, true);
        put_text(x + 2, y, " " + fitted + " ",
                 title_style ? *title_style : border);
    }
}

std::string Canvas::to_ansi(bool color) const {
    std::string out;
    out.reserve(static_cast<std::size_t>(width_ * height_ * 4));
    for (int y = 0; y < height_; ++y) {
        Style active;
        bool have_style = false;
        for (int x = 0; x < width_; ++x) {
            const Cell& cell = at(x, y);
            if (cell.continuation) {
                continue;
            }
            if (color) {
                if (!have_style || cell.style != active) {
                    out += "\x1b[0m";
                    if (cell.style != Style{}) {
                        out += sgr_for(cell.style);
                    }
                    active = cell.style;
                    have_style = true;
                }
            }
            out += cell.glyph.empty() ? " " : cell.glyph;
        }
        if (color) {
            out += "\x1b[0m";
        }
        if (y + 1 < height_) {
            out += "\r\n";
        }
    }
    return out;
}

std::string Canvas::to_plain() const {
    std::string out;
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const Cell& cell = at(x, y);
            if (cell.continuation) {
                continue;
            }
            out += cell.glyph.empty() ? " " : cell.glyph;
        }
        if (y + 1 < height_) {
            out.push_back('\n');
        }
    }
    return out;
}

} // namespace gf
