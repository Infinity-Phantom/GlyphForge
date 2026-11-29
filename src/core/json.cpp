// GlyphForge - strict RFC 8259 JSON parser and serializer.
#include "core/json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace gf::json {

namespace detail {

// Read-only access to the exact integer form of a number, used by the dumper so
// that 64-bit integers survive a dump/parse round trip without going through a
// double. Not part of the public API.
struct ValueAccess {
    static bool is_integer(const Value& value) { return value.is_int_; }
    static std::int64_t integer(const Value& value) { return value.int_; }
};

} // namespace detail

namespace {

constexpr std::size_t kMaxDepth = 256;
constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";

bool has_bom(std::string_view text) {
    return text.size() >= kUtf8Bom.size() &&
           text.compare(0, kUtf8Bom.size(), kUtf8Bom) == 0;
}

bool is_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool is_nonzero_digit(char c) { return c >= '1' && c <= '9'; }

int hex_value(char c) {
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

bool is_continuation_byte(unsigned char byte) {
    return (byte & 0xC0U) == 0x80U;
}

struct Position {
    std::size_t line = 1;
    std::size_t column = 1;
};

// 1-based line/column for a byte offset. Columns count Unicode code points (a
// multi-byte sequence counts as one column); the leading UTF-8 BOM is
// zero-width, and '\n' starts a new line.
Position position_of(std::string_view text, std::size_t offset) {
    Position position;
    std::size_t start = has_bom(text) ? kUtf8Bom.size() : 0;
    offset = std::min(offset, text.size());
    if (offset < start) {
        offset = start;
    }
    for (std::size_t i = start; i < offset; ++i) {
        const unsigned char byte = static_cast<unsigned char>(text[i]);
        if (byte == '\n') {
            ++position.line;
            position.column = 1;
        } else if (!is_continuation_byte(byte)) {
            ++position.column;
        }
    }
    return position;
}

std::string describe_byte(unsigned char byte) {
    if (byte >= 0x20 && byte < 0x7F) {
        std::string text = "'";
        text.push_back(static_cast<char>(byte));
        text.push_back('\'');
        return text;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string text = "byte 0x";
    text.push_back(kHex[(byte >> 4) & 0x0F]);
    text.push_back(kHex[byte & 0x0F]);
    return text;
}

std::string quote_for_message(std::string_view text) {
    std::string out = "\"";
    for (const char raw : text) {
        const unsigned char byte = static_cast<unsigned char>(raw);
        if (byte == '"' || byte == '\\') {
            out.push_back('\\');
            out.push_back(raw);
        } else if (byte < 0x20) {
            static constexpr char kHex[] = "0123456789abcdef";
            out += "\\u00";
            out.push_back(kHex[(byte >> 4) & 0x0F]);
            out.push_back(kHex[byte & 0x0F]);
        } else {
            out.push_back(raw);
        }
    }
    out.push_back('"');
    return out;
}

// Length in bytes of the valid UTF-8 sequence starting at `pos`, or 0 when the
// bytes there are not a well-formed UTF-8 scalar value (overlong forms,
// surrogates, values above U+10FFFF and truncated sequences are rejected).
std::size_t utf8_sequence_length(std::string_view text, std::size_t pos) {
    const unsigned char lead = static_cast<unsigned char>(text[pos]);
    if (lead < 0x80) {
        return 1;
    }
    if (lead >= 0xC2 && lead <= 0xDF) {
        if (pos + 1 >= text.size() ||
            !is_continuation_byte(static_cast<unsigned char>(text[pos + 1]))) {
            return 0;
        }
        return 2;
    }
    if (lead >= 0xE0 && lead <= 0xEF) {
        if (pos + 2 >= text.size()) {
            return 0;
        }
        const unsigned char second = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char third = static_cast<unsigned char>(text[pos + 2]);
        if (!is_continuation_byte(third)) {
            return 0;
        }
        if (lead == 0xE0) {
            if (second < 0xA0 || second > 0xBF) {
                return 0;
            }
        } else if (lead == 0xED) {
            if (second < 0x80 || second > 0x9F) { // UTF-16 surrogate range
                return 0;
            }
        } else if (!is_continuation_byte(second)) {
            return 0;
        }
        return 3;
    }
    if (lead >= 0xF0 && lead <= 0xF4) {
        if (pos + 3 >= text.size()) {
            return 0;
        }
        const unsigned char second = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char third = static_cast<unsigned char>(text[pos + 2]);
        const unsigned char fourth = static_cast<unsigned char>(text[pos + 3]);
        if (!is_continuation_byte(third) || !is_continuation_byte(fourth)) {
            return 0;
        }
        if (lead == 0xF0) {
            if (second < 0x90 || second > 0xBF) {
                return 0;
            }
        } else if (lead == 0xF4) {
            if (second < 0x80 || second > 0x8F) {
                return 0;
            }
        } else if (!is_continuation_byte(second)) {
            return 0;
        }
        return 4;
    }
    return 0;
}

void append_utf8(std::string& out, char32_t code_point) {
    if (code_point <= 0x7F) {
        out.push_back(static_cast<char>(code_point));
    } else if (code_point <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0U | (code_point >> 6)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else if (code_point <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0U | (code_point >> 12)));
        out.push_back(
            static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (code_point >> 18)));
        out.push_back(
            static_cast<char>(0x80U | ((code_point >> 12) & 0x3FU)));
        out.push_back(
            static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    }
}

// Exact conversion of a decimal integer token to int64, or false if it does not
// fit. The token is already known to be a syntactically valid integer.
bool to_int64_exact(std::string_view token, std::int64_t& out) {
    std::size_t index = 0;
    bool negative = false;
    if (!token.empty() && token.front() == '-') {
        negative = true;
        index = 1;
    }
    const std::uint64_t limit =
        negative ? (std::uint64_t{1} << 63)
                 : static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    std::uint64_t value = 0;
    for (; index < token.size(); ++index) {
        const unsigned digit = static_cast<unsigned>(token[index] - '0');
        if (value > limit / 10) {
            return false;
        }
        value *= 10;
        if (value > limit - digit) {
            return false;
        }
        value += digit;
    }
    if (negative) {
        out = value == (std::uint64_t{1} << 63)
                  ? std::numeric_limits<std::int64_t>::min()
                  : -static_cast<std::int64_t>(value);
    } else {
        out = static_cast<std::int64_t>(value);
    }
    return true;
}

struct ParseError {
    std::size_t offset = 0;
    std::string message;
};

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    Value run() {
        if (has_bom(text_)) {
            pos_ = kUtf8Bom.size();
        }
        skip_whitespace();
        if (pos_ >= text_.size()) {
            fail(text_.size(), "unexpected end of input, expected a JSON value");
        }
        Value value = parse_value(1);
        skip_whitespace();
        if (pos_ != text_.size()) {
            fail(pos_, "unexpected trailing character " +
                           describe_byte(static_cast<unsigned char>(text_[pos_])) +
                           " after the top-level value");
        }
        return value;
    }

private:
    [[noreturn]] void fail(std::size_t offset, std::string message) {
        throw ParseError{offset, std::move(message)};
    }

    void skip_whitespace() {
        while (pos_ < text_.size() && is_whitespace(text_[pos_])) {
            ++pos_;
        }
    }

    char peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }

    Value parse_value(std::size_t depth) {
        if (pos_ >= text_.size()) {
            fail(text_.size(), "unexpected end of input while parsing a value");
        }
        const char c = text_[pos_];
        switch (c) {
        case '{': {
            if (depth > kMaxDepth) {
                fail(pos_, "nesting depth exceeds 256");
            }
            ++pos_;
            return parse_object(depth);
        }
        case '[': {
            if (depth > kMaxDepth) {
                fail(pos_, "nesting depth exceeds 256");
            }
            ++pos_;
            return parse_array(depth);
        }
        case '"':
            return Value::make_string(parse_string());
        case 't':
            expect_literal("true");
            return Value::make_bool(true);
        case 'f':
            expect_literal("false");
            return Value::make_bool(false);
        case 'n':
            expect_literal("null");
            return Value();
        default:
            if (c == '-' || is_digit(c)) {
                return parse_number();
            }
            fail(pos_, "unexpected character " +
                           describe_byte(static_cast<unsigned char>(c)) +
                           " while parsing a value");
        }
    }

    void expect_literal(std::string_view literal) {
        for (std::size_t i = 0; i < literal.size(); ++i) {
            if (pos_ + i >= text_.size()) {
                fail(text_.size(), "unexpected end of input while parsing '" +
                                       std::string(literal) + "'");
            }
            if (text_[pos_ + i] != literal[i]) {
                fail(pos_ + i, "invalid literal, expected '" +
                                   std::string(literal) + "'");
            }
        }
        pos_ += literal.size();
    }

    Value parse_array(std::size_t depth) {
        Value array = Value::make_array();
        skip_whitespace();
        if (peek() == ']') {
            ++pos_;
            return array;
        }
        while (true) {
            skip_whitespace();
            array.push(parse_value(depth + 1));
            skip_whitespace();
            if (pos_ >= text_.size()) {
                fail(text_.size(),
                     "unterminated array, expected ',' or ']'");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return array;
            }
            fail(pos_, "expected ',' or ']' in array, found " +
                           describe_byte(static_cast<unsigned char>(text_[pos_])));
        }
    }

    Value parse_object(std::size_t depth) {
        Value object = Value::make_object();
        skip_whitespace();
        if (peek() == '}') {
            ++pos_;
            return object;
        }
        while (true) {
            skip_whitespace();
            if (pos_ >= text_.size()) {
                fail(text_.size(),
                     "unterminated object, expected a string key or '}'");
            }
            if (text_[pos_] != '"') {
                fail(pos_, "expected a string object key, found " +
                               describe_byte(
                                   static_cast<unsigned char>(text_[pos_])));
            }
            const std::size_t key_offset = pos_;
            std::string key = parse_string();
            for (const auto& [existing, ignored] : object.object_items()) {
                (void)ignored;
                if (existing == key) {
                    fail(key_offset, "duplicate object key " +
                                         quote_for_message(key));
                }
            }
            skip_whitespace();
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unterminated object, expected ':'");
            }
            if (text_[pos_] != ':') {
                fail(pos_, "expected ':' after object key, found " +
                               describe_byte(
                                   static_cast<unsigned char>(text_[pos_])));
            }
            ++pos_;
            skip_whitespace();
            Value value = parse_value(depth + 1);
            object.set(std::move(key), std::move(value));
            skip_whitespace();
            if (pos_ >= text_.size()) {
                fail(text_.size(),
                     "unterminated object, expected ',' or '}'");
            }
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return object;
            }
            fail(pos_, "expected ',' or '}' in object, found " +
                           describe_byte(static_cast<unsigned char>(text_[pos_])));
        }
    }

    std::string parse_string() {
        ++pos_; // opening quote
        std::string out;
        while (true) {
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unterminated string");
            }
            const unsigned char byte = static_cast<unsigned char>(text_[pos_]);
            if (byte == '"') {
                ++pos_;
                return out;
            }
            if (byte == '\\') {
                ++pos_;
                parse_escape(out);
                continue;
            }
            if (byte < 0x20) {
                fail(pos_, "unescaped control character " + describe_byte(byte) +
                               " in string");
            }
            if (byte < 0x80) {
                out.push_back(static_cast<char>(byte));
                ++pos_;
                continue;
            }
            const std::size_t length = utf8_sequence_length(text_, pos_);
            if (length == 0) {
                fail(pos_, "invalid UTF-8 sequence in string (lead byte " +
                               describe_byte(byte) + ")");
            }
            out.append(text_.substr(pos_, length));
            pos_ += length;
        }
    }

    void parse_escape(std::string& out) {
        if (pos_ >= text_.size()) {
            fail(text_.size(), "unterminated escape sequence in string");
        }
        const std::size_t escape_offset = pos_;
        const char escape = text_[pos_];
        switch (escape) {
        case '"':
            out.push_back('"');
            ++pos_;
            return;
        case '\\':
            out.push_back('\\');
            ++pos_;
            return;
        case '/':
            out.push_back('/');
            ++pos_;
            return;
        case 'b':
            out.push_back('\b');
            ++pos_;
            return;
        case 'f':
            out.push_back('\f');
            ++pos_;
            return;
        case 'n':
            out.push_back('\n');
            ++pos_;
            return;
        case 'r':
            out.push_back('\r');
            ++pos_;
            return;
        case 't':
            out.push_back('\t');
            ++pos_;
            return;
        case 'u':
            ++pos_;
            append_unicode_escape(out, escape_offset);
            return;
        default:
            fail(escape_offset, "invalid escape character " +
                                    describe_byte(static_cast<unsigned char>(
                                        escape)) +
                                    " in string");
        }
    }

    char32_t parse_hex4(std::string_view what) {
        char32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unterminated " + std::string(what) +
                                       " escape, expected 4 hex digits");
            }
            const int digit = hex_value(text_[pos_]);
            if (digit < 0) {
                fail(pos_, "invalid hex digit " +
                               describe_byte(static_cast<unsigned char>(
                                   text_[pos_])) +
                               " in " + std::string(what) + " escape");
            }
            value = value * 16 + static_cast<char32_t>(digit);
            ++pos_;
        }
        return value;
    }

    void append_unicode_escape(std::string& out, std::size_t escape_offset) {
        char32_t code_point = parse_hex4("\\u");
        if (code_point >= 0xD800 && code_point <= 0xDBFF) {
            if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' ||
                text_[pos_ + 1] != 'u') {
                fail(escape_offset, "lone high surrogate in \\u escape");
            }
            pos_ += 2; // consume "\\u"
            const char32_t low = parse_hex4("\\u");
            if (low < 0xDC00 || low > 0xDFFF) {
                fail(escape_offset,
                     "lone high surrogate in \\u escape");
            }
            code_point =
                0x10000 + ((code_point - 0xD800) << 10) + (low - 0xDC00);
        } else if (code_point >= 0xDC00 && code_point <= 0xDFFF) {
            fail(escape_offset, "lone low surrogate in \\u escape");
        }
        append_utf8(out, code_point);
    }

    Value parse_number() {
        const std::size_t start = pos_;
        if (text_[pos_] == '-') {
            ++pos_;
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unexpected end of input in number");
            }
        }
        if (text_[pos_] == '0') {
            ++pos_;
            if (pos_ < text_.size() && is_digit(text_[pos_])) {
                fail(pos_, "invalid number: leading zero");
            }
        } else if (is_nonzero_digit(text_[pos_])) {
            while (pos_ < text_.size() && is_digit(text_[pos_])) {
                ++pos_;
            }
        } else {
            fail(pos_, "invalid number, expected a digit, found " +
                           describe_byte(static_cast<unsigned char>(text_[pos_])));
        }
        bool integral = true;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            integral = false;
            ++pos_;
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unexpected end of input in number");
            }
            if (!is_digit(text_[pos_])) {
                fail(pos_, "invalid number, expected a digit after '.', found " +
                               describe_byte(
                                   static_cast<unsigned char>(text_[pos_])));
            }
            while (pos_ < text_.size() && is_digit(text_[pos_])) {
                ++pos_;
            }
        }
        if (pos_ < text_.size() &&
            (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            integral = false;
            ++pos_;
            if (pos_ < text_.size() &&
                (text_[pos_] == '+' || text_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= text_.size()) {
                fail(text_.size(), "unexpected end of input in number");
            }
            if (!is_digit(text_[pos_])) {
                fail(pos_, "invalid number, expected a digit in exponent, found " +
                               describe_byte(
                                   static_cast<unsigned char>(text_[pos_])));
            }
            while (pos_ < text_.size() && is_digit(text_[pos_])) {
                ++pos_;
            }
        }

        const std::string_view token =
            text_.substr(start, pos_ - start);
        if (integral) {
            if (token == "-0") {
                return Value::make_number(-0.0); // preserve the sign of -0
            }
            std::int64_t exact = 0;
            if (to_int64_exact(token, exact)) {
                return Value::make_number(exact);
            }
        }
        // Anything else becomes a double; out-of-range magnitudes become
        // infinite, which the dumper renders as `null`.
        double number = 0.0;
        const auto result = std::from_chars(token.data(), token.data() + token.size(), number);
        if (result.ec == std::errc::result_out_of_range) {
            std::string copy(token);
            char* end = nullptr;
            number = std::strtod(copy.c_str(), &end);
            if (end != copy.c_str() + copy.size()) {
                fail(start, "invalid number " + quote_for_message(token));
            }
            return Value::make_number(number);
        }
        if (result.ec != std::errc() ||
            result.ptr != token.data() + token.size()) {
            fail(start, "invalid number " + quote_for_message(token));
        }
        return Value::make_number(number);
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

std::expected<Value, Error> parse_document(std::string_view text) {
    Parser parser(text);
    try {
        return parser.run();
    } catch (const ParseError& error) {
        const Position position = position_of(text, error.offset);
        return std::unexpected(
            Error{position.line, position.column, error.message});
    }
}

// ---------------------------------------------------------------------------
// Serialization
// ---------------------------------------------------------------------------

std::string number_to_text(const Value& value) {
    if (detail::ValueAccess::is_integer(value)) {
        return std::to_string(detail::ValueAccess::integer(value));
    }
    const double number = value.as_number();
    if (!std::isfinite(number)) {
        return "null";
    }
    std::array<char, 64> buffer{};
    const auto result = std::to_chars(buffer.data(),
                                      buffer.data() + buffer.size(), number,
                                      std::chars_format::general);
    if (result.ec != std::errc()) {
        char fallback[64] = {};
        std::snprintf(fallback, sizeof(fallback), "%.17g", number);
        return std::string(fallback);
    }
    return std::string(buffer.data(), result.ptr);
}

void append_escaped_string(std::string& out, std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (const char raw : text) {
        const unsigned char byte = static_cast<unsigned char>(raw);
        switch (byte) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (byte < 0x20) {
                out += "\\u00";
                out.push_back(kHex[(byte >> 4) & 0x0F]);
                out.push_back(kHex[byte & 0x0F]);
            } else {
                out.push_back(raw);
            }
            break;
        }
    }
    out.push_back('"');
}

void dump_value(const Value& value, std::string& out, int indent,
                std::size_t depth) {
    const bool pretty = indent >= 0;
    switch (value.kind()) {
    case Value::Kind::Null:
        out += "null";
        break;
    case Value::Kind::Bool:
        out += value.as_bool() ? "true" : "false";
        break;
    case Value::Kind::Number:
        out += number_to_text(value);
        break;
    case Value::Kind::String:
        append_escaped_string(out, value.as_string());
        break;
    case Value::Kind::Array: {
        const Value::ArrayItems& items = value.array_items();
        if (items.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        if (pretty) {
            out.push_back('\n');
        }
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (pretty) {
                out.append(static_cast<std::size_t>(indent) * (depth + 1), ' ');
            }
            dump_value(items[i], out, indent, depth + 1);
            if (i + 1 < items.size()) {
                out.push_back(',');
            }
            if (pretty) {
                out.push_back('\n');
            }
        }
        if (pretty) {
            out.append(static_cast<std::size_t>(indent) * depth, ' ');
        }
        out.push_back(']');
        break;
    }
    case Value::Kind::Object: {
        const Value::ObjectMembers& members = value.object_items();
        if (members.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        if (pretty) {
            out.push_back('\n');
        }
        for (std::size_t i = 0; i < members.size(); ++i) {
            if (pretty) {
                out.append(static_cast<std::size_t>(indent) * (depth + 1), ' ');
            }
            append_escaped_string(out, members[i].first);
            out.push_back(':');
            if (pretty) {
                out.push_back(' ');
            }
            dump_value(members[i].second, out, indent, depth + 1);
            if (i + 1 < members.size()) {
                out.push_back(',');
            }
            if (pretty) {
                out.push_back('\n');
            }
        }
        if (pretty) {
            out.append(static_cast<std::size_t>(indent) * depth, ' ');
        }
        out.push_back('}');
        break;
    }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Error
// ---------------------------------------------------------------------------

std::string Error::format() const {
    std::ostringstream out;
    out << "line " << line << ", column " << column << ": " << message;
    return out.str();
}

// ---------------------------------------------------------------------------
// Value
// ---------------------------------------------------------------------------

Value::Value() = default;

Value Value::make_bool(bool value) {
    Value result;
    result.kind_ = Kind::Bool;
    result.bool_ = value;
    return result;
}

Value Value::make_number(double value) {
    Value result;
    result.kind_ = Kind::Number;
    result.number_ = value;
    return result;
}

Value Value::make_number(std::int64_t value) {
    Value result;
    result.kind_ = Kind::Number;
    result.is_int_ = true;
    result.int_ = value;
    result.number_ = static_cast<double>(value);
    return result;
}

Value Value::make_number(int value) {
    return Value::make_number(static_cast<std::int64_t>(value));
}

Value Value::make_string(std::string value) {
    Value result;
    result.kind_ = Kind::String;
    result.string_ = std::move(value);
    return result;
}

Value Value::make_array() {
    Value result;
    result.kind_ = Kind::Array;
    return result;
}

Value Value::make_object() {
    Value result;
    result.kind_ = Kind::Object;
    return result;
}

Value::Kind Value::kind() const { return kind_; }

bool Value::is_null() const { return kind_ == Kind::Null; }
bool Value::is_bool() const { return kind_ == Kind::Bool; }
bool Value::is_number() const { return kind_ == Kind::Number; }
bool Value::is_string() const { return kind_ == Kind::String; }
bool Value::is_array() const { return kind_ == Kind::Array; }
bool Value::is_object() const { return kind_ == Kind::Object; }

bool Value::as_bool(bool fallback) const {
    return kind_ == Kind::Bool ? bool_ : fallback;
}

double Value::as_number(double fallback) const {
    if (kind_ != Kind::Number) {
        return fallback;
    }
    return is_int_ ? static_cast<double>(int_) : number_;
}

std::int64_t Value::as_int(std::int64_t fallback) const {
    if (kind_ != Kind::Number) {
        return fallback;
    }
    if (is_int_) {
        return int_;
    }
    if (!std::isfinite(number_)) {
        return fallback;
    }
    // [-2^63, 2^63) is the exactly representable int64 bound check; 2^63 itself
    // is not a valid int64 value.
    if (number_ < -9223372036854775808.0 || number_ >= 9223372036854775808.0) {
        return fallback;
    }
    if (std::trunc(number_) != number_) {
        return fallback;
    }
    return static_cast<std::int64_t>(number_);
}

std::string_view Value::as_string(std::string_view fallback) const {
    return kind_ == Kind::String ? std::string_view(string_) : fallback;
}

std::size_t Value::size() const {
    switch (kind_) {
    case Kind::Array:
        return array_.size();
    case Kind::Object:
        return members_.size();
    default:
        return 0;
    }
}

namespace {
const Value& null_value() {
    static const Value value;
    return value;
}
} // namespace

const Value& Value::operator[](std::size_t index) const {
    if (kind_ == Kind::Array && index < array_.size()) {
        return array_[index];
    }
    return null_value();
}

const Value* Value::find(std::string_view key) const {
    if (kind_ != Kind::Object) {
        return nullptr;
    }
    for (const auto& [member_key, member_value] : members_) {
        if (member_key == key) {
            return &member_value;
        }
    }
    return nullptr;
}

const Value* Value::at(std::size_t index) const {
    if (kind_ == Kind::Array && index < array_.size()) {
        return &array_[index];
    }
    return nullptr;
}

const Value::ArrayItems& Value::array_items() const { return array_; }

const Value::ObjectMembers& Value::object_items() const { return members_; }

Value::ArrayItems& Value::array_items() {
    if (kind_ != Kind::Array) {
        kind_ = Kind::Array;
        array_.clear();
    }
    return array_;
}

Value::ObjectMembers& Value::object_items() {
    if (kind_ != Kind::Object) {
        kind_ = Kind::Object;
        members_.clear();
    }
    return members_;
}

void Value::push(Value value) { array_items().push_back(std::move(value)); }

void Value::set(std::string key, Value value) {
    if (kind_ != Kind::Object) {
        kind_ = Kind::Object;
        members_.clear();
    }
    for (auto& [member_key, member_value] : members_) {
        if (member_key == key) {
            member_value = std::move(value);
            return;
        }
    }
    members_.emplace_back(std::move(key), std::move(value));
}

// ---------------------------------------------------------------------------
// Public parse / dump entry points
// ---------------------------------------------------------------------------

std::expected<Value, Error> parse(std::string_view text) {
    return parse_document(text);
}

std::expected<Value, Error> parse_file(const std::filesystem::path& path) {
    const std::string name = path.string();
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(Error{1, 1, "cannot open file '" + name + "'"});
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    if (file.bad()) {
        return std::unexpected(Error{1, 1, "cannot read file '" + name + "'"});
    }
    std::string text = buffer.str();
    std::expected<Value, Error> result = parse_document(text);
    if (!result) {
        Error error = std::move(result.error());
        error.message = name + ": " + error.message;
        return std::unexpected(std::move(error));
    }
    return result;
}

std::string dump(const Value& value, int indent) {
    std::string out;
    dump_value(value, out, indent, 0);
    return out;
}

std::string dump_compact(const Value& value) { return dump(value, -1); }

} // namespace gf::json
