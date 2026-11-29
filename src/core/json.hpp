// GlyphForge - minimal strict JSON parser.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::json {

namespace detail {
struct ValueAccess; // serialization access to the exact integer representation
} // namespace detail

struct Error {
    std::size_t line = 1;
    std::size_t column = 1;
    std::string message;

    // "line 3, column 12: unexpected character"
    std::string format() const;
};

// Immutable-ish JSON value. Arrays/objects can be built through push()/set()
// and the non-const accessors, which makes it usable for save files too.
class Value {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    using ArrayItems = std::vector<Value>;
    using ObjectMembers = std::vector<std::pair<std::string, Value>>;

    Value();

    static Value make_bool(bool value);
    static Value make_number(double value);
    static Value make_number(std::int64_t value);
    static Value make_number(int value);
    static Value make_string(std::string value);
    static Value make_array();
    static Value make_object();

    Kind kind() const;
    bool is_null() const;
    bool is_bool() const;
    bool is_number() const;
    bool is_string() const;
    bool is_array() const;
    bool is_object() const;

    bool as_bool(bool fallback = false) const;
    double as_number(double fallback = 0.0) const;
    std::int64_t as_int(std::int64_t fallback = 0) const;
    std::string_view as_string(std::string_view fallback = {}) const;

    std::size_t size() const;
    const Value& operator[](std::size_t index) const;
    const Value* find(std::string_view key) const;
    const Value* at(std::size_t index) const;

    const ArrayItems& array_items() const;
    const ObjectMembers& object_items() const;
    ArrayItems& array_items();
    ObjectMembers& object_items();

    void push(Value value);
    void set(std::string key, Value value);

private:
    friend struct detail::ValueAccess;

    Kind kind_ = Kind::Null;
    bool bool_ = false;
    bool is_int_ = false;
    std::int64_t int_ = 0;
    double number_ = 0.0;
    std::string string_;
    ArrayItems array_;
    ObjectMembers members_;
};

// Strict RFC 8259 JSON. Rejects comments, trailing commas, duplicate object
// keys, unescaped control characters, and nesting deeper than 256 levels.
// A UTF-8 BOM at the start is skipped. `parse_file` reports the file name in
// error messages.
std::expected<Value, Error> parse(std::string_view text);
std::expected<Value, Error> parse_file(const std::filesystem::path& path);

// Pretty / compact serialization. Non-finite numbers are written as `null`.
std::string dump(const Value& value, int indent = 2);
std::string dump_compact(const Value& value);

} // namespace gf::json
