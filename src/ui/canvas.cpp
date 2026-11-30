// GlyphForge - colored terminal cell canvas (monochrome themes by default).
#include "canvas.hpp"

#include "core/utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace gf {
namespace {

const Cell& blank_cell() {
    static const Cell cell{};
    return cell;
}

// Value of one hexadecimal digit, or -1 when `c` is not a hex digit.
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

// Expands one hex digit to its full 8-bit value ("f" -> 0xFF).
constexpr std::uint8_t hex_expand(int digit) {
    return static_cast<std::uint8_t>(digit * 0x11);
}

// Normalises `glyph` to the bytes of a single drawable cell glyph and reports
// its display width. A multi-code-point string wider than two cells (which is
// outside the Cell contract) degrades to its first code point.
std::string normalize_glyph(std::string_view glyph, int& width) {
    std::string out(glyph);
    width = text_width(out);
    if (width <= 0) {
        return {};
    }
    if (width <= 2) {
        return out;
    }
    const std::u32string cps = utf8_decode(out);
    if (cps.empty()) {
        width = 0;
        return {};
    }
    width = char_width(cps.front());
    if (width <= 0) {
        return {};
    }
    return utf8_encode(cps.front());
}

} // namespace

std::optional<Rgb> parse_rgb(std::string_view text) {
    // Accepted forms: "#rgb" (each nibble doubled) and "#rrggbb".
    if (text.size() != 4 && text.size() != 7) {
        return std::nullopt;
    }
    if (text.front() != '#') {
        return std::nullopt;
    }
    const std::string_view digits = text.substr(1);
    if (digits.size() == 3) {
        const int r = hex_digit(digits[0]);
        const int g = hex_digit(digits[1]);
        const int b = hex_digit(digits[2]);
        if (r < 0 || g < 0 || b < 0) {
            return std::nullopt;
        }
        return Rgb{hex_expand(r), hex_expand(g), hex_expand(b)};
    }
    const int r_hi = hex_digit(digits[0]);
    const int r_lo = hex_digit(digits[1]);
    const int g_hi = hex_digit(digits[2]);
    const int g_lo = hex_digit(digits[3]);
    const int b_hi = hex_digit(digits[4]);
    const int b_lo = hex_digit(digits[5]);
    if (r_hi < 0 || r_lo < 0 || g_hi < 0 || g_lo < 0 || b_hi < 0 ||
        b_lo < 0) {
        return std::nullopt;
    }
    return Rgb{static_cast<std::uint8_t>((r_hi << 4) | r_lo),
               static_cast<std::uint8_t>((g_hi << 4) | g_lo),
               static_cast<std::uint8_t>((b_hi << 4) | b_lo)};
}

std::string rgb_to_hex(Rgb color) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(7);
    out.push_back('#');
    for (const std::uint8_t channel : {color.r, color.g, color.b}) {
        out.push_back(kDigits[channel >> 4]);
        out.push_back(kDigits[channel & 0x0F]);
    }
    return out;
}

Canvas::Canvas(int width, int height)
    : width_(std::max(0, width)),
      height_(std::max(0, height)),
      cells_(static_cast<std::size_t>(width_) *
             static_cast<std::size_t>(height_)) {}

int Canvas::width() const {
    return width_;
}

int Canvas::height() const {
    return height_;
}

void Canvas::resize(int width, int height) {
    const int w = std::max(0, width);
    const int h = std::max(0, height);
    if (w == width_ && h == height_) {
        return;
    }
    width_ = w;
    height_ = h;
    cells_.assign(static_cast<std::size_t>(width_) *
                      static_cast<std::size_t>(height_),
                  Cell{});
}

void Canvas::clear(const Style& style) {
    for (Cell& cell : cells_) {
        cell = Cell{" ", style, false};
    }
}

Cell& Canvas::mutable_cell(int x, int y) {
    return cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                  static_cast<std::size_t>(x)];
}

const Cell& Canvas::cell(int x, int y) const {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return blank_cell();
    }
    return cells_[static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                  static_cast<std::size_t>(x)];
}

void Canvas::blank(int x, int y, const Style& style) {
    if (x < 0 || x >= width_ || y < 0 || y >= height_) {
        return;
    }
    Cell& target = mutable_cell(x, y);
    const bool was_continuation = target.continuation;
    target = Cell{" ", style, false};
    if (was_continuation) {
        // This cell was the right half of a wide glyph: blank its head so the
        // wide glyph does not outlive one of its cells.
        if (x > 0) {
            mutable_cell(x - 1, y) = Cell{" ", style, false};
        }
    } else if (x + 1 < width_ && mutable_cell(x + 1, y).continuation) {
        // This cell was the head of a wide glyph: blank its continuation.
        mutable_cell(x + 1, y) = Cell{" ", style, false};
    }
}

void Canvas::put(int x, int y, std::string_view glyph, const Style& style) {
    if (glyph.empty() || y < 0 || y >= height_) {
        return;
    }
    int width = 0;
    std::string glyph_bytes = normalize_glyph(glyph, width);
    if (width <= 0) {
        return;
    }
    // A wide glyph that would be clipped by the right edge is not drawn at all
    // (drawing only its left half would corrupt the grid).
    if (x < 0 || x >= width_ || x + width > width_) {
        return;
    }

    if (mutable_cell(x, y).continuation && x > 0) {
        // We are overwriting the right half of a wide glyph.
        mutable_cell(x - 1, y) = Cell{" ", style, false};
    }
    if (width == 1) {
        if (x + 1 < width_ && mutable_cell(x + 1, y).continuation) {
            mutable_cell(x + 1, y) = Cell{" ", style, false};
        }
    } else if (x + 2 < width_ && mutable_cell(x + 2, y).continuation) {
        // A wide glyph was to our right and its head is being overwritten.
        mutable_cell(x + 2, y) = Cell{" ", style, false};
    }

    mutable_cell(x, y) = Cell{std::move(glyph_bytes), style, false};
    if (width == 2) {
        mutable_cell(x + 1, y) = Cell{" ", style, true};
    }
}

void Canvas::text(int x, int y, std::string_view value, const Style& style) {
    if (y < 0 || y >= height_ || width_ <= 0) {
        return;
    }
    const std::u32string cps = utf8_decode(value);
    int cx = x;
    int last_head_x = -1;
    for (char32_t cp : cps) {
        const int width = char_width(cp);
        if (width == 0) {
            const bool combining =
                cp >= 0x20 && cp != 0x7F && !(cp >= 0x7F && cp < 0xA0);
            if (combining && last_head_x >= 0) {
                mutable_cell(last_head_x, y).glyph += utf8_encode(cp);
            }
            continue;
        }
        if (cx >= width_) {
            break;
        }
        if (width == 2 && cx == width_ - 1) {
            // Do not draw half of a wide glyph at the right edge; clear the
            // remaining cell instead so no stale content shows through.
            blank(cx, y, style);
            break;
        }
        if (cx >= 0) {
            put(cx, y, utf8_encode(cp), style);
            last_head_x = cx;
        } else {
            last_head_x = -1;
        }
        cx += width;
    }
}

void Canvas::fill(int x, int y, int width, int height, const Style& style) {
    if (width <= 0 || height <= 0) {
        return;
    }
    const int x0 = std::max(0, x);
    const int x1 = std::min(width_, x + width);
    const int y0 = std::max(0, y);
    const int y1 = std::min(height_, y + height);
    for (int yy = y0; yy < y1; ++yy) {
        for (int xx = x0; xx < x1; ++xx) {
            blank(xx, yy, style);
        }
    }
}

void Canvas::fill(int x, int y, int width, int height, std::string_view glyph,
                  const Style& style) {
    if (width <= 0 || height <= 0) {
        return;
    }
    int glyph_width = text_width(glyph);
    if (glyph_width <= 0) {
        fill(x, y, width, height, style);
        return;
    }
    if (glyph_width > 2) {
        glyph_width = 1; // put() will reduce the glyph to its first code point
    }
    const int x0 = std::max(0, x);
    const int x1 = std::min(width_, x + width);
    const int y0 = std::max(0, y);
    const int y1 = std::min(height_, y + height);
    for (int yy = y0; yy < y1; ++yy) {
        int xx = x;
        while (xx < x1) {
            if (xx + glyph_width > x1) {
                // The final glyph would cross the fill rectangle: blank it.
                if (xx >= x0) {
                    blank(xx, yy, style);
                }
                ++xx;
            } else {
                if (xx >= x0) {
                    put(xx, yy, glyph, style);
                }
                xx += glyph_width;
            }
        }
    }
}

void Canvas::hline(int x, int y, int width, std::string_view glyph,
                   const Style& style) {
    fill(x, y, width, 1, glyph, style);
}

void Canvas::vline(int x, int y, int height, std::string_view glyph,
                   const Style& style) {
    fill(x, y, 1, height, glyph, style);
}

void Canvas::box(int x, int y, int width, int height, const Style& style,
                 std::string_view title, bool double_line,
                 const Style* title_style) {
    if (width <= 0 || height <= 0) {
        return;
    }
    const std::string_view top_left = double_line ? "\u2554" : "\u250C";
    const std::string_view top_right = double_line ? "\u2557" : "\u2510";
    const std::string_view bottom_left = double_line ? "\u255A" : "\u2514";
    const std::string_view bottom_right = double_line ? "\u255D" : "\u2518";
    const std::string_view horizontal = double_line ? "\u2550" : "\u2500";
    const std::string_view vertical = double_line ? "\u2551" : "\u2502";

    const int left = x;
    const int top = y;
    const int right = x + width - 1;
    const int bottom = y + height - 1;

    if (height == 1) {
        hline(left, top, width, horizontal, style);
        return;
    }
    if (width == 1) {
        for (int yy = top; yy <= bottom; ++yy) {
            put(left, yy, yy == top ? top_left
                                    : (yy == bottom ? bottom_left : vertical),
                style);
        }
        return;
    }

    if (width >= 3 && height >= 3) {
        fill(left + 1, top + 1, width - 2, height - 2, style);
    }
    put(left, top, top_left, style);
    put(right, top, top_right, style);
    put(left, bottom, bottom_left, style);
    put(right, bottom, bottom_right, style);
    if (width > 2) {
        hline(left + 1, top, width - 2, horizontal, style);
        hline(left + 1, bottom, width - 2, horizontal, style);
    }
    if (height > 2) {
        vline(left, top + 1, height - 2, vertical, style);
        vline(right, top + 1, height - 2, vertical, style);
    }

    if (!title.empty() && width >= 5) {
        Style default_title;
        default_title.ink = !style.ink;
        default_title.bold = style.bold;
        default_title.underline = style.underline;
        if (style.fg || style.bg) {
            // The inverse of explicit colours swaps the two channels.
            default_title.fg = style.bg;
            default_title.bg = style.fg;
        }
        const Style title_on_border =
            title_style ? *title_style : default_title;
        const std::string clean = sanitize_text(title);
        const std::string shown = truncate_to_width(clean, width - 4);
        const int shown_width = text_width(shown);
        if (shown_width > 0) {
            put(left + 1, top, " ", style);
            text(left + 2, top, shown, title_on_border);
            const int after = left + 2 + shown_width;
            if (after <= right - 1) {
                put(after, top, " ", style);
            }
        }
    }
}

std::string Canvas::to_plain() const {
    std::string out;
    out.reserve(static_cast<std::size_t>(width_) *
                    static_cast<std::size_t>(height_) +
                static_cast<std::size_t>(height_));
    for (int y = 0; y < height_; ++y) {
        std::string row;
        row.reserve(static_cast<std::size_t>(width_) * 2);
        for (int x = 0; x < width_; ++x) {
            const Cell& current = cell(x, y);
            if (current.continuation) {
                continue; // the wide glyph's head already produced these cells
            }
            row += current.glyph;
        }
        while (!row.empty() && row.back() == ' ') {
            row.pop_back();
        }
        out += row;
        out.push_back('\n');
    }
    return out;
}

} // namespace gf
