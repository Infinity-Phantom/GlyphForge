#include "utf8.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace gf {
namespace {

constexpr char32_t kReplacement = 0xFFFD;
constexpr std::u32string_view kNoLineStart =
    U"，。！？；：、）》」』】〕〉…—～·,.!?;:)]}";
constexpr std::u32string_view kNoLineEnd = U"（《「『【〔〈“‘([{";

bool is_continuation(unsigned char byte) { return (byte & 0xC0) == 0x80; }

char32_t first_codepoint(std::string_view text) {
    if (text.empty()) {
        return 0;
    }
    return utf8_decode(text).front();
}

char32_t last_codepoint(std::string_view text) {
    if (text.empty()) {
        return 0;
    }
    const auto cps = utf8_decode(text);
    return cps.empty() ? 0 : cps.back();
}

void erase_first_codepoint(std::string& text) {
    if (text.empty()) {
        return;
    }
    std::size_t index = 1;
    while (index < text.size() &&
           is_continuation(static_cast<unsigned char>(text[index]))) {
        ++index;
    }
    text.erase(0, index);
}

// Remove and return the final code point of a UTF-8 string.
std::string pop_last_codepoint(std::string& text) {
    if (text.empty()) {
        return {};
    }
    std::size_t index = text.size() - 1;
    while (index > 0 &&
           is_continuation(static_cast<unsigned char>(text[index]))) {
        --index;
    }
    std::string last = text.substr(index);
    text.erase(index);
    return last;
}

int codepoint_count(std::string_view text) {
    return static_cast<int>(utf8_decode(text).size());
}

// Basic CJK line-breaking rules: avoid starting a line with closing
// punctuation and avoid ending a line with opening punctuation.
void apply_line_break_rules(std::vector<std::string>& lines, int width) {
    for (std::size_t i = 1; i < lines.size(); ++i) {
        std::string& line = lines[i];
        std::string& previous = lines[i - 1];
        int guard = 0;
        while (!line.empty() && guard++ < 8) {
            const char32_t first = first_codepoint(line);
            if (kNoLineStart.find(first) == std::u32string_view::npos) {
                break;
            }
            const int first_width = glyph_width(first);
            const int previous_width = display_width(previous);
            if (!previous.empty() && previous_width + first_width <= width) {
                previous += utf8_encode(first);
                erase_first_codepoint(line);
                continue;
            }
            if (codepoint_count(previous) >= 2) {
                const std::string moved = pop_last_codepoint(previous);
                if (display_width(moved) + display_width(line) <= width) {
                    line = moved + line;
                    break;
                }
                previous += moved;
            }
            break;
        }
        if (!previous.empty()) {
            const char32_t last = last_codepoint(previous);
            if (kNoLineEnd.find(last) != std::u32string_view::npos &&
                display_width(previous) - glyph_width(last) > 0 &&
                display_width(line) + glyph_width(last) <= width) {
                std::string moved = pop_last_codepoint(previous);
                line = moved + line;
            }
        }
    }
}

bool in_range(char32_t cp, char32_t lo, char32_t hi) {
    return cp >= lo && cp <= hi;
}

bool is_combining(char32_t cp) {
    return in_range(cp, 0x0300, 0x036F) || in_range(cp, 0x0483, 0x0489) ||
           in_range(cp, 0x0591, 0x05BD) || cp == 0x05BF ||
           in_range(cp, 0x05C1, 0x05C2) || in_range(cp, 0x05C4, 0x05C5) ||
           cp == 0x05C7 || in_range(cp, 0x0610, 0x061A) ||
           in_range(cp, 0x064B, 0x065F) || cp == 0x0670 ||
           in_range(cp, 0x06D6, 0x06DC) || in_range(cp, 0x06DF, 0x06E4) ||
           in_range(cp, 0x06E7, 0x06E8) || in_range(cp, 0x06EA, 0x06ED) ||
           in_range(cp, 0x0711, 0x0711) || in_range(cp, 0x0730, 0x074A) ||
           in_range(cp, 0x07A6, 0x07B0) || in_range(cp, 0x07EB, 0x07F3) ||
           in_range(cp, 0x0816, 0x0819) || in_range(cp, 0x081B, 0x0823) ||
           in_range(cp, 0x0825, 0x0827) || in_range(cp, 0x0829, 0x082D) ||
           in_range(cp, 0x0859, 0x085B) || in_range(cp, 0x08D4, 0x08E1) ||
           in_range(cp, 0x08E3, 0x0903) || in_range(cp, 0x093A, 0x094F) ||
           in_range(cp, 0x0951, 0x0957) || in_range(cp, 0x0962, 0x0963) ||
           in_range(cp, 0x0981, 0x0983) || in_range(cp, 0x09BC, 0x09CD) ||
           in_range(cp, 0x0A01, 0x0A03) || in_range(cp, 0x0A3C, 0x0A4D) ||
           in_range(cp, 0x0E31, 0x0E31) || in_range(cp, 0x0E34, 0x0E3A) ||
           in_range(cp, 0x0E47, 0x0E4E) || in_range(cp, 0x0EB1, 0x0EB1) ||
           in_range(cp, 0x0EB4, 0x0EBC) || in_range(cp, 0x0EC8, 0x0ECD) ||
           in_range(cp, 0x0F71, 0x0F84) || in_range(cp, 0x0F86, 0x0F87) ||
           in_range(cp, 0x0F8D, 0x0FBC) || in_range(cp, 0x102B, 0x103E) ||
           in_range(cp, 0x1056, 0x1059) || in_range(cp, 0x135D, 0x135F) ||
           in_range(cp, 0x1712, 0x1714) || in_range(cp, 0x1732, 0x1734) ||
           in_range(cp, 0x1752, 0x1753) || in_range(cp, 0x1772, 0x1773) ||
           in_range(cp, 0x17B4, 0x17D3) || in_range(cp, 0x180B, 0x180D) ||
           in_range(cp, 0x18A9, 0x18A9) || in_range(cp, 0x1920, 0x192B) ||
           in_range(cp, 0x1930, 0x193B) || in_range(cp, 0x1A17, 0x1A1B) ||
           in_range(cp, 0x1AB0, 0x1AFF) || in_range(cp, 0x1DC0, 0x1DFF) ||
           in_range(cp, 0x20D0, 0x20FF) || in_range(cp, 0x2CEF, 0x2CF1) ||
           in_range(cp, 0x2DE0, 0x2DFF) || in_range(cp, 0x302A, 0x302F) ||
           in_range(cp, 0x3099, 0x309A) || in_range(cp, 0xA66F, 0xA672) ||
           in_range(cp, 0xA674, 0xA67D) || in_range(cp, 0xA69E, 0xA69F) ||
           in_range(cp, 0xA6F0, 0xA6F1) || in_range(cp, 0xA802, 0xA802) ||
           in_range(cp, 0xA806, 0xA806) || in_range(cp, 0xA80B, 0xA80B) ||
           in_range(cp, 0xA823, 0xA827) || in_range(cp, 0xA880, 0xA881) ||
           in_range(cp, 0xA8B4, 0xA8C5) || in_range(cp, 0xA8E0, 0xA8F1) ||
           in_range(cp, 0xA926, 0xA92D) || in_range(cp, 0xA947, 0xA953) ||
           in_range(cp, 0xA980, 0xA983) || in_range(cp, 0xA9B3, 0xA9C0) ||
           in_range(cp, 0xAA29, 0xAA36) || in_range(cp, 0xAA43, 0xAA43) ||
           in_range(cp, 0xAA4C, 0xAA4D) || in_range(cp, 0xAA7B, 0xAA7D) ||
           in_range(cp, 0xAAB0, 0xAAB0) || in_range(cp, 0xAAB2, 0xAAB4) ||
           in_range(cp, 0xAAB7, 0xAAB8) || in_range(cp, 0xAABE, 0xAABF) ||
           in_range(cp, 0xAAC1, 0xAAC1) || in_range(cp, 0xAAEB, 0xAAEF) ||
           in_range(cp, 0xAAF5, 0xAAF6) || in_range(cp, 0xABE3, 0xABEA) ||
           in_range(cp, 0xABEC, 0xABED) || in_range(cp, 0xFB1E, 0xFB1E) ||
           in_range(cp, 0xFE00, 0xFE0F) || in_range(cp, 0xFE20, 0xFE2F) ||
           in_range(cp, 0x101FD, 0x101FD) || in_range(cp, 0x102E0, 0x102E0) ||
           in_range(cp, 0x10376, 0x1037A) || in_range(cp, 0x10A01, 0x10A0F) ||
           in_range(cp, 0x10A38, 0x10A3F) || in_range(cp, 0x10AE5, 0x10AE6) ||
           in_range(cp, 0x11000, 0x11002) || in_range(cp, 0x11038, 0x11046) ||
           in_range(cp, 0x1107F, 0x11082) || in_range(cp, 0x110B0, 0x110BA) ||
           in_range(cp, 0x11100, 0x11102) || in_range(cp, 0x11127, 0x11134) ||
           in_range(cp, 0x11173, 0x11173) || in_range(cp, 0x11180, 0x11182) ||
           in_range(cp, 0x111B3, 0x111C0) || in_range(cp, 0x1122C, 0x11237) ||
           in_range(cp, 0x1123E, 0x1123E) || in_range(cp, 0x112DF, 0x112EA) ||
           in_range(cp, 0x11300, 0x11303) || in_range(cp, 0x1133C, 0x1134D) ||
           in_range(cp, 0x11357, 0x11357) || in_range(cp, 0x11362, 0x11374) ||
           in_range(cp, 0x11435, 0x11446) || in_range(cp, 0x114B0, 0x114C3) ||
           in_range(cp, 0x115AF, 0x115C0) || in_range(cp, 0x11630, 0x11640) ||
           in_range(cp, 0x116AB, 0x116B7) || in_range(cp, 0x1171D, 0x1172B) ||
           in_range(cp, 0x11C2F, 0x11C3F) || in_range(cp, 0x16AF0, 0x16AF4) ||
           in_range(cp, 0x16B30, 0x16B36) || in_range(cp, 0x16F51, 0x16F92) ||
           in_range(cp, 0x1BC9D, 0x1BC9E) || in_range(cp, 0x1D165, 0x1D169) ||
           in_range(cp, 0x1D16D, 0x1D182) || in_range(cp, 0x1D185, 0x1D18B) ||
           in_range(cp, 0x1D1AA, 0x1D1AD) || in_range(cp, 0x1D242, 0x1D244) ||
           in_range(cp, 0x1DA00, 0x1DA36) || in_range(cp, 0x1DA3B, 0x1DA6C) ||
           in_range(cp, 0x1DA75, 0x1DA75) || in_range(cp, 0x1DA84, 0x1DA84) ||
           in_range(cp, 0x1DA9B, 0x1DA9F) || in_range(cp, 0x1DAA1, 0x1DAAF) ||
           in_range(cp, 0x1E000, 0x1E02A) || in_range(cp, 0x1E8D0, 0x1E8D6) ||
           in_range(cp, 0x1E944, 0x1E94A) || in_range(cp, 0xE0100, 0xE01EF);
}

bool is_wide(char32_t cp) {
    return cp == 0x2329 || cp == 0x232A || in_range(cp, 0x1100, 0x115F) ||
           in_range(cp, 0x2E80, 0x303E) || in_range(cp, 0x3041, 0x33FF) ||
           in_range(cp, 0x3400, 0x4DBF) || in_range(cp, 0x4E00, 0x9FFF) ||
           in_range(cp, 0xA000, 0xA4CF) || in_range(cp, 0xA960, 0xA97F) ||
           in_range(cp, 0xAC00, 0xD7A3) || in_range(cp, 0xF900, 0xFAFF) ||
           in_range(cp, 0xFE10, 0xFE19) || in_range(cp, 0xFE30, 0xFE6F) ||
           in_range(cp, 0xFF00, 0xFF60) || in_range(cp, 0xFFE0, 0xFFE6) ||
           in_range(cp, 0x1B000, 0x1B2FF) || in_range(cp, 0x1F300, 0x1FAFF) ||
           in_range(cp, 0x20000, 0x2FFFD) || in_range(cp, 0x30000, 0x3FFFD);
}

} // namespace

std::vector<char32_t> utf8_decode(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 < 0x80) {
            out.push_back(b0);
            ++i;
            continue;
        }

        std::size_t len = 0;
        char32_t cp = kReplacement;
        if ((b0 & 0xE0) == 0xC0) {
            len = 2;
            cp = b0 & 0x1F;
        } else if ((b0 & 0xF0) == 0xE0) {
            len = 3;
            cp = b0 & 0x0F;
        } else if ((b0 & 0xF8) == 0xF0) {
            len = 4;
            cp = b0 & 0x07;
        }

        bool valid = len != 0 && i + len <= text.size();
        if (valid) {
            for (std::size_t k = 1; k < len; ++k) {
                const unsigned char bx = static_cast<unsigned char>(text[i + k]);
                if (!is_continuation(bx)) {
                    valid = false;
                    break;
                }
                cp = (cp << 6) | (bx & 0x3F);
            }
        }

        static constexpr char32_t min_cp[] = {0, 0, 0x80, 0x800, 0x10000};
        if (valid) {
            if (cp < min_cp[len] || cp > 0x10FFFF ||
                (cp >= 0xD800 && cp <= 0xDFFF)) {
                valid = false;
            }
        }

        if (!valid) {
            out.push_back(kReplacement);
            ++i;
        } else {
            out.push_back(cp);
            i += len;
        }
    }
    return out;
}

std::string utf8_encode(char32_t cp) {
    std::string out;
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        cp = kReplacement;
    }
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}

std::string utf8_encode(const std::vector<char32_t>& cps) {
    std::string out;
    out.reserve(cps.size());
    for (char32_t cp : cps) {
        out += utf8_encode(cp);
    }
    return out;
}

int glyph_width(char32_t cp) {
    if (cp == 0 || cp == '\n' || cp == '\r' || cp == '\t') {
        return 0;
    }
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) {
        return 0;
    }
    if (is_combining(cp)) {
        return 0;
    }
    if (is_wide(cp)) {
        return 2;
    }
    return 1;
}

int display_width(std::string_view text) {
    int width = 0;
    for (char32_t cp : utf8_decode(text)) {
        width += glyph_width(cp);
    }
    return width;
}

std::string truncate_width(std::string_view text, int width, bool ellipsis) {
    if (width <= 0) {
        return {};
    }
    const auto cps = utf8_decode(text);
    const int total = [&] {
        int w = 0;
        for (char32_t cp : cps) {
            w += glyph_width(cp);
        }
        return w;
    }();
    if (total <= width) {
        return std::string(text);
    }

    std::string out;
    int used = 0;
    const int limit = ellipsis && width >= 3 ? width - 3 : width;
    for (char32_t cp : cps) {
        const int w = glyph_width(cp);
        if (used + w > limit) {
            break;
        }
        out += utf8_encode(cp);
        used += w;
    }
    if (ellipsis && width >= 3) {
        out += "...";
        used += 3;
    }
    while (used < width) {
        out.push_back(' ');
        ++used;
    }
    return out;
}

std::string pad_width(std::string_view text, int width) {
    const int w = display_width(text);
    if (w >= width) {
        return std::string(text);
    }
    return std::string(text) + std::string(static_cast<std::size_t>(width - w), ' ');
}

std::vector<std::string> wrap_text(std::string_view text, int width) {
    std::vector<std::string> lines;
    if (width <= 0) {
        lines.emplace_back();
        return lines;
    }

    // Split on explicit newlines first so blank lines survive.
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = text.find('\n', start);
        std::string_view paragraph = nl == std::string_view::npos
                                         ? text.substr(start)
                                         : text.substr(start, nl - start);
        if (!paragraph.empty() && paragraph.back() == '\r') {
            paragraph.remove_suffix(1);
        }

        const auto cps = utf8_decode(paragraph);
        std::string current;
        int used = 0;

        for (std::size_t i = 0; i < cps.size(); ++i) {
            const char32_t cp = cps[i];
            const int w = glyph_width(cp);
            if (w == 0) {
                // Combining marks attach to the preceding glyph.
                if (!current.empty() && cp != 0) {
                    current += utf8_encode(cp);
                }
                continue;
            }
            if (used + w > width && !current.empty()) {
                // Try to break on the last ASCII space for Latin text.
                const std::size_t last_space = current.find_last_of(' ');
                if (last_space != std::string::npos && last_space > 0) {
                    std::string rest = current.substr(last_space + 1);
                    current.erase(last_space);
                    while (!current.empty() && current.back() == ' ') {
                        current.pop_back();
                    }
                    lines.push_back(current);
                    current = rest;
                    used = display_width(current);
                } else {
                    lines.push_back(current);
                    current.clear();
                    used = 0;
                }
            }
            if (cp == ' ' && current.empty()) {
                continue;
            }
            current += utf8_encode(cp);
            used += w;
        }
        if (!current.empty() || lines.empty() || nl != std::string_view::npos ||
            paragraph.empty()) {
            while (!current.empty() && current.back() == ' ') {
                current.pop_back();
            }
            lines.push_back(current);
        }

        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
        if (start > text.size()) {
            break;
        }
        if (start == text.size()) {
            lines.emplace_back();
            break;
        }
    }
    if (lines.empty()) {
        lines.emplace_back();
    }
    apply_line_break_rules(lines, width);
    return lines;
}

} // namespace gf
