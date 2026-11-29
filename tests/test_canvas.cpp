// GlyphForge - Canvas and key-event unit tests.
#include "framework.hpp"

#include "core/utf8.hpp"
#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <string>
#include <string_view>

namespace {

using gf::Canvas;
using gf::Key;
using gf::KeyEvent;
using gf::Style;
using gf::Theme;

// Returns `unit` repeated `count` times (small helper for border expectations).
std::string copied(std::string_view unit, int count) {
    std::string out;
    out.reserve(unit.size() * static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        out += unit;
    }
    return out;
}

} // namespace

GF_TEST(canvas_plain_frame) {
    Canvas canvas(5, 2);
    GF_CHECK_EQ(canvas.width(), 5);
    GF_CHECK_EQ(canvas.height(), 2);
    GF_CHECK_EQ(canvas.to_plain(), std::string("\n\n"));
    GF_CHECK_EQ(canvas.cell(0, 0).glyph, std::string(" "));
    GF_CHECK(!canvas.cell(0, 0).continuation);

    canvas.text(0, 0, "Hi");
    canvas.text(2, 1, "yo");
    GF_CHECK_EQ(canvas.to_plain(), std::string("Hi\n  yo\n"));
    GF_CHECK_EQ(canvas.cell(0, 0).glyph, std::string("H"));
    GF_CHECK_EQ(canvas.cell(1, 0).glyph, std::string("i"));
    GF_CHECK_EQ(canvas.cell(2, 1).glyph, std::string("y"));
}

GF_TEST(canvas_put_and_text_basics) {
    Canvas canvas(4, 1);
    canvas.put(0, 0, "@");
    canvas.put(1, 0, "!");
    GF_CHECK_EQ(canvas.to_plain(), std::string("@!\n"));

    // put() ignores an empty glyph instead of touching the cell.
    canvas.put(2, 0, "");
    GF_CHECK_EQ(canvas.cell(2, 0).glyph, std::string(" "));

    // text() overwrites forward, clipping at the right edge.
    canvas.text(0, 0, "abcd");
    GF_CHECK_EQ(canvas.to_plain(), std::string("abcd\n"));
    canvas.text(0, 0, "xyz");
    GF_CHECK_EQ(canvas.to_plain(), std::string("xyzd\n"));

    // The default style is ink, no emphasis.
    GF_CHECK(canvas.cell(0, 0).style == Style{});
}

GF_TEST(canvas_clipping) {
    Canvas canvas(3, 2);
    canvas.put(-1, 0, "X");
    canvas.put(3, 0, "X");
    canvas.put(0, -1, "X");
    canvas.put(0, 2, "X");
    GF_CHECK_EQ(canvas.to_plain(), std::string("\n\n"));

    canvas.text(0, 0, "abcdef");
    GF_CHECK_EQ(canvas.to_plain(), std::string("abc\n\n"));

    Canvas off_left(4, 1);
    off_left.text(-2, 0, "ab");
    GF_CHECK_EQ(off_left.to_plain(), std::string("\n"));

    Canvas partial(4, 1);
    partial.text(-1, 0, "ab");
    GF_CHECK_EQ(partial.to_plain(), std::string("b\n"));
}

GF_TEST(canvas_styles) {
    Style inverse;
    inverse.ink = false;
    inverse.bold = true;
    inverse.underline = true;

    Canvas canvas(3, 1);
    canvas.put(0, 0, "#", inverse);
    GF_CHECK(canvas.cell(0, 0).style == inverse);
    GF_CHECK(canvas.cell(0, 0).style.bold);
    GF_CHECK(canvas.cell(0, 0).style.underline);
    GF_CHECK(!canvas.cell(0, 0).style.ink);
    GF_CHECK(canvas.cell(1, 0).style == Style{});

    Style underlined;
    underlined.underline = true;
    canvas.text(0, 0, "abc", underlined);
    for (int x = 0; x < 3; ++x) {
        GF_CHECK(canvas.cell(x, 0).style == underlined);
    }

    canvas.clear(inverse);
    GF_CHECK(canvas.cell(1, 0).style == inverse);
    GF_CHECK_EQ(canvas.to_plain(), std::string("\n"));
}

GF_TEST(canvas_wide_glyph_cells) {
    // U+65E5 (CJK "sun") is a double-width glyph.
    Canvas canvas(4, 1);
    canvas.put(0, 0, "\u65E5");
    GF_CHECK_EQ(canvas.cell(0, 0).glyph, std::string("\u65E5"));
    GF_CHECK(!canvas.cell(0, 0).continuation);
    GF_CHECK(canvas.cell(1, 0).continuation);
    GF_CHECK_EQ(canvas.to_plain(), std::string("\u65E5\n"));

    // A wide glyph must not be drawn clipped at the right edge.
    Canvas clipped(3, 1);
    clipped.put(2, 0, "\u65E5");
    GF_CHECK(!clipped.cell(2, 0).continuation);
    GF_CHECK_EQ(clipped.cell(2, 0).glyph, std::string(" "));
    GF_CHECK_EQ(clipped.to_plain(), std::string("\n"));

    // put() clipping leaves previously drawn content untouched.
    Canvas existing(3, 1);
    existing.text(0, 0, "ab");
    existing.put(2, 0, "\u65E5");
    GF_CHECK_EQ(existing.to_plain(), std::string("ab\n"));

    // Two adjacent wide glyphs tile correctly.
    Canvas tiled(5, 1);
    tiled.put(0, 0, "\u65E5");
    tiled.put(2, 0, "\u672C");
    GF_CHECK_EQ(tiled.to_plain(), std::string("\u65E5\u672C\n"));
}

GF_TEST(canvas_wide_text) {
    // 日本語 needs 6 cells; only the first two wide glyphs fit into 5 cells.
    Canvas canvas(5, 1);
    canvas.text(0, 0, "\u65E5\u672C\u8A9E");
    GF_CHECK_EQ(canvas.to_plain(), std::string("\u65E5\u672C\n"));
    GF_CHECK(!canvas.cell(4, 0).continuation);
    GF_CHECK_EQ(canvas.cell(4, 0).glyph, std::string(" "));

    // The clipped last cell is cleared instead of keeping stale content.
    Canvas stale(5, 1);
    stale.text(0, 0, "abcde");
    stale.text(0, 0, "\u65E5\u672C\u8A9E");
    GF_CHECK_EQ(stale.to_plain(), std::string("\u65E5\u672C\n"));
}

GF_TEST(canvas_wide_overwrite) {
    // Overwriting the right half of a wide glyph blanks its head.
    Canvas continuation(3, 1);
    continuation.put(0, 0, "\u65E5");
    continuation.put(1, 0, "X");
    GF_CHECK(!continuation.cell(0, 0).continuation);
    GF_CHECK(!continuation.cell(1, 0).continuation);
    GF_CHECK_EQ(continuation.to_plain(), std::string(" X\n"));

    // Overwriting the head of a wide glyph clears its continuation.
    Canvas head(3, 1);
    head.put(0, 0, "\u65E5");
    head.put(0, 0, "Y");
    GF_CHECK(!head.cell(1, 0).continuation);
    GF_CHECK_EQ(head.to_plain(), std::string("Y\n"));

    // Wide over wide.
    Canvas replace(4, 1);
    replace.put(0, 0, "\u65E5");
    replace.put(0, 0, "\u672C");
    GF_CHECK_EQ(replace.cell(0, 0).glyph, std::string("\u672C"));
    GF_CHECK(replace.cell(1, 0).continuation);
    GF_CHECK_EQ(replace.to_plain(), std::string("\u672C\n"));
}

GF_TEST(canvas_fill_hline_vline) {
    Canvas canvas(6, 3);
    canvas.hline(0, 0, 6, "-");
    GF_CHECK_EQ(canvas.to_plain(), std::string("------\n\n\n"));

    canvas.vline(0, 0, 3, "|");
    GF_CHECK_EQ(canvas.to_plain(), std::string("|-----\n|\n|\n"));

    Canvas filled(6, 3);
    filled.fill(1, 0, 3, 2, "#");
    GF_CHECK_EQ(filled.to_plain(), std::string(" ###\n ###\n\n"));
    filled.fill(4, 2, 10, 10, "*"); // clipped at the right and bottom
    GF_CHECK_EQ(filled.to_plain(), std::string(" ###\n ###\n    **\n"));

    Style inverse;
    inverse.ink = false;
    Canvas blanked(3, 2);
    blanked.fill(0, 0, 3, 2, inverse);
    GF_CHECK(blanked.cell(1, 1).style == inverse);
    GF_CHECK_EQ(blanked.to_plain(), std::string("\n\n"));
}

GF_TEST(canvas_box_single) {
    Canvas canvas(10, 3);
    canvas.box(0, 0, 10, 3);
    std::string expected;
    expected += "\u250C";
    expected += copied("\u2500", 8);
    expected += "\u2510\n";
    expected += "\u2502";
    expected += copied(" ", 8);
    expected += "\u2502\n";
    expected += "\u2514";
    expected += copied("\u2500", 8);
    expected += "\u2518\n";
    GF_CHECK_EQ(canvas.to_plain(), expected);
    GF_CHECK(canvas.cell(0, 0).style == Style{});
}

GF_TEST(canvas_box_double) {
    Canvas canvas(6, 3);
    canvas.box(0, 0, 6, 3, Style{}, "", true);
    std::string expected;
    expected += "\u2554";
    expected += copied("\u2550", 4);
    expected += "\u2557\n";
    expected += "\u2551";
    expected += copied(" ", 4);
    expected += "\u2551\n";
    expected += "\u255A";
    expected += copied("\u2550", 4);
    expected += "\u255D\n";
    GF_CHECK_EQ(canvas.to_plain(), expected);
}

GF_TEST(canvas_box_title) {
    Canvas canvas(12, 3);
    canvas.box(0, 0, 12, 3, Style{}, "Hi");
    std::string expected;
    expected += "\u250C Hi ";
    expected += copied("\u2500", 6);
    expected += "\u2510\n";
    expected += "\u2502";
    expected += copied(" ", 10);
    expected += "\u2502\n";
    expected += "\u2514";
    expected += copied("\u2500", 10);
    expected += "\u2518\n";
    GF_CHECK_EQ(canvas.to_plain(), expected);
    // The title uses the inverse of the border style by default.
    GF_CHECK_EQ(canvas.cell(2, 0).glyph, std::string("H"));
    GF_CHECK(!canvas.cell(2, 0).style.ink);
    GF_CHECK(canvas.cell(1, 0).style.ink); // border-gap space keeps box style

    // Long titles are truncated to fit the top border.
    Canvas narrow(8, 3);
    narrow.box(0, 0, 8, 3, Style{}, "LongTitle");
    GF_CHECK_EQ(narrow.cell(2, 0).glyph, std::string("L"));
    GF_CHECK_EQ(narrow.to_plain(),
                std::string("\u250C L... \u2510\n"
                            "\u2502      \u2502\n"
                            "\u2514\u2500\u2500\u2500\u2500\u2500\u2500\u2518\n"));
}

GF_TEST(canvas_box_interior_and_styles) {
    Style box_style;
    box_style.ink = false;
    box_style.bold = true;

    Canvas canvas(6, 4);
    canvas.text(2, 1, "XXX"); // will be cleared by the box interior
    canvas.box(0, 0, 6, 4, box_style, "T");
    GF_CHECK(canvas.cell(0, 0).style == box_style);
    GF_CHECK(canvas.cell(1, 1).style == box_style);
    GF_CHECK_EQ(canvas.cell(2, 1).glyph, std::string(" "));
    GF_CHECK_EQ(canvas.cell(2, 0).glyph, std::string("T"));
    GF_CHECK(canvas.cell(2, 0).style.ink); // default title style is inverse
    GF_CHECK(canvas.cell(2, 0).style.bold);

    // An explicit title style overrides the default.
    Style title_style;
    title_style.underline = true;
    Canvas explicit_canvas(6, 4);
    explicit_canvas.box(0, 0, 6, 4, Style{}, "T", false, &title_style);
    GF_CHECK(explicit_canvas.cell(2, 0).style == title_style);
    GF_CHECK_EQ(explicit_canvas.to_plain(),
                std::string("\u250C T \u2500\u2510\n"
                            "\u2502    \u2502\n"
                            "\u2502    \u2502\n"
                            "\u2514\u2500\u2500\u2500\u2500\u2518\n"));
}

GF_TEST(canvas_box_clipped) {
    Canvas canvas(5, 3);
    canvas.box(0, 0, 20, 10); // clipped on the right and bottom
    GF_CHECK_EQ(canvas.to_plain(),
                std::string("\u250C\u2500\u2500\u2500\u2500\n"
                            "\u2502\n"
                            "\u2502\n"));

    Canvas offscreen(4, 2);
    offscreen.box(-2, -1, 6, 4); // clipped on the left and top
    GF_CHECK_EQ(offscreen.to_plain(), std::string("   \u2502\n   \u2502\n"));
}

GF_TEST(canvas_box_degenerate) {
    Canvas one_row(3, 1);
    one_row.box(0, 0, 3, 1);
    GF_CHECK_EQ(one_row.to_plain(), std::string("\u2500\u2500\u2500\n"));

    Canvas one_column(1, 3);
    one_column.box(0, 0, 1, 3);
    GF_CHECK_EQ(one_column.to_plain(),
                std::string("\u250C\n\u2502\n\u2514\n"));

    Canvas tiny(2, 2);
    tiny.box(0, 0, 2, 2);
    GF_CHECK_EQ(tiny.to_plain(),
                std::string("\u250C\u2510\n\u2514\u2518\n"));
}

GF_TEST(canvas_to_plain_trim) {
    Canvas canvas(5, 2);
    canvas.text(0, 0, "ab");
    canvas.put(2, 1, "c");
    GF_CHECK_EQ(canvas.to_plain(), std::string("ab\n  c\n"));

    // Only trailing ASCII spaces are trimmed; interior spaces are preserved.
    Canvas spaced(4, 1);
    spaced.text(0, 0, "a  b");
    GF_CHECK_EQ(spaced.to_plain(), std::string("a  b\n"));
}

GF_TEST(canvas_cell_out_of_range) {
    Canvas canvas(2, 2);
    GF_CHECK_EQ(canvas.cell(-1, 0).glyph, std::string(" "));
    GF_CHECK_EQ(canvas.cell(2, 0).glyph, std::string(" "));
    GF_CHECK_EQ(canvas.cell(0, 5).glyph, std::string(" "));
    GF_CHECK(!canvas.cell(-1, -1).continuation);
    GF_CHECK(canvas.cell(99, 99).style == Style{});
}

GF_TEST(canvas_resize) {
    Canvas canvas(2, 1);
    canvas.text(0, 0, "ab");
    canvas.resize(4, 2);
    GF_CHECK_EQ(canvas.width(), 4);
    GF_CHECK_EQ(canvas.height(), 2);
    GF_CHECK_EQ(canvas.to_plain(), std::string("\n\n"));

    canvas.resize(-3, -4);
    GF_CHECK_EQ(canvas.width(), 0);
    GF_CHECK_EQ(canvas.height(), 0);
    GF_CHECK_EQ(canvas.to_plain(), std::string(""));

    Canvas constructed(3, 2);
    GF_CHECK_EQ(constructed.to_plain(), std::string("\n\n"));
}

GF_TEST(canvas_combining_marks) {
    // "e" + U+0301 (combining acute) occupies a single cell.
    Canvas canvas(3, 1);
    canvas.text(0, 0, "e\u0301x");
    GF_CHECK_EQ(gf::text_width(canvas.cell(0, 0).glyph), 1);
    GF_CHECK_EQ(canvas.cell(0, 0).glyph, std::string("e\u0301"));
    GF_CHECK_EQ(canvas.cell(1, 0).glyph, std::string("x"));
    GF_CHECK_EQ(canvas.to_plain(), std::string("e\u0301x\n"));
}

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
}

GF_TEST(terminal_safe_without_init) {
    // Without a console the terminal must stay inert and destruct safely.
    gf::Terminal terminal;
    GF_CHECK(!terminal.active());
    GF_CHECK_EQ(terminal.width(), 0);
    GF_CHECK_EQ(terminal.height(), 0);
    GF_CHECK(!terminal.consume_resize());
    GF_CHECK(!terminal.read_key(0).has_value());

    Canvas canvas(4, 2);
    terminal.present(canvas, Theme::Dark); // no-op while inactive
    terminal.invalidate();
    terminal.shutdown();
    terminal.shutdown(); // idempotent
    GF_CHECK(!terminal.active());
}
