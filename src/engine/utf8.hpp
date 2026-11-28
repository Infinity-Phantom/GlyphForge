#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace gf {

// Decode UTF-8 leniently: malformed sequences become U+FFFD.
std::vector<char32_t> utf8_decode(std::string_view text);
std::string utf8_encode(char32_t cp);
std::string utf8_encode(const std::vector<char32_t>& cps);

// Terminal cell width of one code point (0, 1, or 2).
int glyph_width(char32_t cp);

// Width in terminal cells.
int display_width(std::string_view text);

// Cut to at most `width` cells. If `ellipsis` is true, "..." is appended when
// content is removed (and there is room for it).
std::string truncate_width(std::string_view text, int width, bool ellipsis = false);

// Append spaces until the text occupies exactly `width` cells. Text that is
// already wider is returned unchanged.
std::string pad_width(std::string_view text, int width);

// Greedy cell-aware word wrap. Explicit newlines are preserved. Latin words are
// kept together when possible; CJK text wraps per character.
std::vector<std::string> wrap_text(std::string_view text, int width);

} // namespace gf
