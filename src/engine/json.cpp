#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace gf::json {
namespace {

struct ParseFailure : std::runtime_error {
    ParseFailure(std::string message, std::size_t line, std::size_t column)
        : std::runtime_error(std::move(message)), line(line), column(column) {}
    std::size_t line = 1;
    std::size_t column = 1;
};

class Parser {
public:
    explicit Parser(std::string_view source) : source_(source) {}

    Value run() {
        skip_space();
        Value value = parse_value(0);
        skip_space();
        if (pos_ != source_.size()) {
            fail("unexpected trailing characters");
        }
        return value;
    }

private:
    static constexpr int kMaxDepth = 256;

    [[noreturn]] void fail(const std::string& message) const {
        std::size_t line = 1;
        std::size_t column = 1;
        for (std::size_t i = 0; i < pos_ && i < source_.size(); ++i) {
            if (source_[i] == '\n') {
                ++line;
                column = 1;
            } else {
                ++column;
            }
        }
        throw ParseFailure(message, line, column);
    }

    bool eof() const { return pos_ >= source_.size(); }
    char peek() const { return eof() ? '\0' : source_[pos_]; }
    char take() {
        if (eof()) {
            fail("unexpected end of input");
        }
        return source_[pos_++];
    }
    void expect(char c) {
        if (eof() || source_[pos_] != c) {
            fail(std::string("expected '") + c + "'");
        }
        ++pos_;
    }

    void skip_space() {
        while (!eof()) {
            const char c = source_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else if (c == '/' && pos_ + 1 < source_.size() &&
                       source_[pos_ + 1] == '/') {
                pos_ += 2;
                while (!eof() && source_[pos_] != '\n') {
                    ++pos_;
                }
            } else if (c == '/' && pos_ + 1 < source_.size() &&
                       source_[pos_ + 1] == '*') {
                pos_ += 2;
                bool closed = false;
                while (!eof()) {
                    if (source_[pos_] == '*' && pos_ + 1 < source_.size() &&
                        source_[pos_ + 1] == '/') {
                        pos_ += 2;
                        closed = true;
                        break;
                    }
                    ++pos_;
                }
                if (!closed) {
                    fail("unterminated block comment");
                }
            } else {
                break;
            }
        }
    }

    Value parse_value(int depth) {
        if (depth > kMaxDepth) {
            fail("JSON nesting is too deep");
        }
        skip_space();
        if (eof()) {
            fail("unexpected end of input");
        }
        switch (peek()) {
        case '{':
            return parse_object(depth);
        case '[':
            return parse_array(depth);
        case '"':
            return Value(parse_string());
        case 't':
            literal("true");
            return Value(true);
        case 'f':
            literal("false");
            return Value(false);
        case 'n':
            literal("null");
            return Value();
        default:
            if (peek() == '-' || (peek() >= '0' && peek() <= '9')) {
                return Value(parse_number());
            }
            fail("expected a JSON value");
        }
    }

    void literal(std::string_view word) {
        if (source_.substr(pos_, word.size()) != word) {
            fail("invalid literal");
        }
        pos_ += word.size();
    }

    Value parse_object(int depth) {
        expect('{');
        Value object = Value::object();
        skip_space();
        if (!eof() && peek() == '}') {
            ++pos_;
            return object;
        }
        while (true) {
            skip_space();
            if (eof() || peek() != '"') {
                fail("expected an object key string");
            }
            std::string key = parse_string();
            if (object.has(key)) {
                fail("duplicate object key \"" + key + "\"");
            }
            skip_space();
            expect(':');
            Value value = parse_value(depth + 1);
            object.object_items().emplace_back(std::move(key), std::move(value));
            skip_space();
            if (eof()) {
                fail("unterminated object");
            }
            const char c = take();
            if (c == '}') {
                break;
            }
            if (c != ',') {
                fail("expected ',' or '}' in object");
            }
            skip_space();
            if (!eof() && peek() == '}') {
                fail("trailing comma in object");
            }
        }
        return object;
    }

    Value parse_array(int depth) {
        expect('[');
        Value array = Value::array();
        skip_space();
        if (!eof() && peek() == ']') {
            ++pos_;
            return array;
        }
        while (true) {
            array.push(parse_value(depth + 1));
            skip_space();
            if (eof()) {
                fail("unterminated array");
            }
            const char c = take();
            if (c == ']') {
                break;
            }
            if (c != ',') {
                fail("expected ',' or ']' in array");
            }
            skip_space();
            if (!eof() && peek() == ']') {
                fail("trailing comma in array");
            }
        }
        return array;
    }

    std::string parse_string() {
        expect('"');
        std::string out;
        while (true) {
            if (eof()) {
                fail("unterminated string");
            }
            const unsigned char c = static_cast<unsigned char>(take());
            if (c == '"') {
                break;
            }
            if (c == '\\') {
                if (eof()) {
                    fail("unterminated escape sequence");
                }
                const char esc = take();
                switch (esc) {
                case '"':
                    out.push_back('"');
                    break;
                case '\\':
                    out.push_back('\\');
                    break;
                case '/':
                    out.push_back('/');
                    break;
                case 'b':
                    out.push_back('\b');
                    break;
                case 'f':
                    out.push_back('\f');
                    break;
                case 'n':
                    out.push_back('\n');
                    break;
                case 'r':
                    out.push_back('\r');
                    break;
                case 't':
                    out.push_back('\t');
                    break;
                case 'u': {
                    char32_t cp = parse_hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 1 >= source_.size() || source_[pos_] != '\\' ||
                            source_[pos_ + 1] != 'u') {
                            fail("unpaired high surrogate in string");
                        }
                        pos_ += 2;
                        const char32_t low = parse_hex4();
                        if (low < 0xDC00 || low > 0xDFFF) {
                            fail("invalid low surrogate in string");
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        fail("unpaired low surrogate in string");
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    fail("invalid escape sequence");
                }
            } else if (c < 0x20) {
                fail("raw control character in string");
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return out;
    }

    char32_t parse_hex4() {
        char32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            if (eof()) {
                fail("truncated unicode escape");
            }
            const char c = take();
            value <<= 4;
            if (c >= '0' && c <= '9') {
                value |= static_cast<char32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                value |= static_cast<char32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                value |= static_cast<char32_t>(c - 'A' + 10);
            } else {
                fail("invalid unicode escape");
            }
        }
        return value;
    }

    static void append_utf8(std::string& out, char32_t cp) {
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
    }

    double parse_number() {
        const std::size_t begin = pos_;
        if (!eof() && peek() == '-') {
            ++pos_;
        }
        if (eof()) {
            fail("truncated number");
        }
        if (peek() == '0') {
            ++pos_;
        } else if (peek() >= '1' && peek() <= '9') {
            while (!eof() && peek() >= '0' && peek() <= '9') {
                ++pos_;
            }
        } else {
            fail("invalid number");
        }
        if (!eof() && peek() == '.') {
            ++pos_;
            if (eof() || peek() < '0' || peek() > '9') {
                fail("invalid fraction in number");
            }
            while (!eof() && peek() >= '0' && peek() <= '9') {
                ++pos_;
            }
        }
        if (!eof() && (peek() == 'e' || peek() == 'E')) {
            ++pos_;
            if (!eof() && (peek() == '+' || peek() == '-')) {
                ++pos_;
            }
            if (eof() || peek() < '0' || peek() > '9') {
                fail("invalid exponent in number");
            }
            while (!eof() && peek() >= '0' && peek() <= '9') {
                ++pos_;
            }
        }

        const std::string token(source_.substr(begin, pos_ - begin));
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (end == nullptr || *end != '\0' || !std::isfinite(value)) {
            fail("number is out of range");
        }
        return value;
    }

    std::string_view source_;
    std::size_t pos_ = 0;
};

std::string escape_json(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 2);
    for (const char raw : text) {
        const unsigned char c = static_cast<unsigned char>(raw);
        switch (c) {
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
            if (c < 0x20) {
                static const char* hex = "0123456789abcdef";
                out += "\\u00";
                out.push_back(hex[(c >> 4) & 0xF]);
                out.push_back(hex[c & 0xF]);
            } else {
                out.push_back(raw);
            }
        }
    }
    return out;
}

void dump_impl(const Value& value, std::string& out, int indent, int level,
               bool pretty) {
    auto newline = [&](int depth) {
        if (!pretty) {
            return;
        }
        out.push_back('\n');
        out.append(static_cast<std::size_t>(depth * indent), ' ');
    };
    auto colon = [&] {
        if (pretty) {
            out += ": ";
        } else {
            out.push_back(':');
        }
    };

    switch (value.type()) {
    case Value::Type::Null:
        out += "null";
        break;
    case Value::Type::Bool:
        out += value.as_bool() ? "true" : "false";
        break;
    case Value::Type::Number: {
        const double d = value.as_double();
        if (std::isfinite(d) && d == std::floor(d) &&
            std::abs(d) < 1e15) {
            out += std::to_string(static_cast<long long>(d));
        } else {
            std::ostringstream ss;
            ss.precision(15);
            ss << d;
            out += ss.str();
        }
        break;
    }
    case Value::Type::String:
        out.push_back('"');
        out += escape_json(value.as_string());
        out.push_back('"');
        break;
    case Value::Type::Array: {
        const auto& items = value.array_items();
        if (items.empty()) {
            out += "[]";
            break;
        }
        out.push_back('[');
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i != 0) {
                out.push_back(',');
            }
            newline(level + 1);
            dump_impl(items[i], out, indent, level + 1, pretty);
        }
        newline(level);
        out.push_back(']');
        break;
    }
    case Value::Type::Object: {
        const auto& items = value.object_items();
        if (items.empty()) {
            out += "{}";
            break;
        }
        out.push_back('{');
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i != 0) {
                out.push_back(',');
            }
            newline(level + 1);
            out.push_back('"');
            out += escape_json(items[i].first);
            out.push_back('"');
            colon();
            dump_impl(items[i].second, out, indent, level + 1, pretty);
        }
        newline(level);
        out.push_back('}');
        break;
    }
    }
}

} // namespace

Value Value::array() {
    Value value;
    value.type_ = Type::Array;
    return value;
}

Value Value::object() {
    Value value;
    value.type_ = Type::Object;
    return value;
}

int Value::as_int(int fallback) const {
    if (type_ != Type::Number) {
        return fallback;
    }
    if (!std::isfinite(number_) || number_ < std::numeric_limits<int>::min() ||
        number_ > std::numeric_limits<int>::max()) {
        return fallback;
    }
    return static_cast<int>(number_);
}

std::size_t Value::size() const {
    if (type_ == Type::Array) {
        return array_.size();
    }
    if (type_ == Type::Object) {
        return object_.size();
    }
    if (type_ == Type::String) {
        return string_.size();
    }
    return 0;
}

const Value& Value::operator[](std::size_t index) const {
    static const Value empty;
    if (type_ != Type::Array || index >= array_.size()) {
        return empty;
    }
    return array_[index];
}

Value& Value::operator[](std::size_t index) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        array_.clear();
    }
    if (index >= array_.size()) {
        array_.resize(index + 1);
    }
    return array_[index];
}

const Value* Value::find(std::string_view key) const {
    if (type_ != Type::Object) {
        return nullptr;
    }
    for (const auto& [name, value] : object_) {
        if (name == key) {
            return &value;
        }
    }
    return nullptr;
}

Value* Value::find(std::string_view key) {
    if (type_ != Type::Object) {
        return nullptr;
    }
    for (auto& [name, value] : object_) {
        if (name == key) {
            return &value;
        }
    }
    return nullptr;
}

void Value::set(std::string key, Value value) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        object_.clear();
    }
    for (auto& [name, existing] : object_) {
        if (name == key) {
            existing = std::move(value);
            return;
        }
    }
    object_.emplace_back(std::move(key), std::move(value));
}

std::string type_name(const Value& value) {
    switch (value.type()) {
    case Value::Type::Null:
        return "null";
    case Value::Type::Bool:
        return "boolean";
    case Value::Type::Number:
        return "number";
    case Value::Type::String:
        return "string";
    case Value::Type::Array:
        return "array";
    case Value::Type::Object:
        return "object";
    }
    return "unknown";
}

std::optional<Value> parse(std::string_view text, std::string* error) {
    std::size_t start = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        start = 3;
    }
    try {
        Parser parser(text.substr(start));
        return parser.run();
    } catch (const ParseFailure& failure) {
        if (error) {
            *error = "line " + std::to_string(failure.line) + ", column " +
                     std::to_string(failure.column) + ": " + failure.what();
        }
        return std::nullopt;
    }
}

std::optional<Value> parse_file(const std::filesystem::path& path,
                                std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) {
            *error = "cannot open file '" + path.string() + "'";
        }
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        if (error) {
            *error = "cannot read file '" + path.string() + "'";
        }
        return std::nullopt;
    }
    return parse(buffer.str(), error);
}

std::string dump(const Value& value, int indent) {
    std::string out;
    dump_impl(value, out, std::max(0, indent), 0, true);
    out.push_back('\n');
    return out;
}

std::string dump_compact(const Value& value) {
    std::string out;
    dump_impl(value, out, 0, 0, false);
    return out;
}

} // namespace gf::json
