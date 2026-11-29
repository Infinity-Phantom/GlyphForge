// GlyphForge - UTF-8 and terminal cell-width utilities.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gf {

// Lenient UTF-8 decoding. Malformed bytes decode to U+FFFD (one byte consumed).
std::u32string utf8_decode(std::string_view text);

// Encodes one code point. Invalid code points become U+FFFD.
std::string utf8_encode(char32_t cp);
std::string utf8_encode(std::u32string_view text);

// Terminal cell width of a code point: 0 (combining/zero width), 1 or 2 (wide).
// Control characters have width 0.
int char_width(char32_t cp);

// Width of a UTF-8 string in terminal cells (lenient).
int text_width(std::string_view text);

// Cuts text to at most `width` cells. When truncation happens and the ellipsis
// fits, the ellipsis is appended at the end (included in `width`).
std::string truncate_to_width(std::string_view text, int width,
                              std::string_view ellipsis = "...");

// Appends spaces until the text occupies exactly `width` cells.
std::string pad_to_width(std::string_view text, int width);

// Greedy cell-aware word wrap. Explicit newlines are preserved. Latin words are
// kept together where possible; CJK runs hard-break per character. Empty input
// yields one empty line.
std::vector<std::string> wrap_text(std::string_view text, int width);

// Replaces C0/C1 control characters (and newlines/tabs) with spaces so text is
// safe to draw in a cell grid.
std::string sanitize_text(std::string_view text);

} // namespace gf
