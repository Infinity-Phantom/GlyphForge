#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    explicit Value(bool value) : type_(Type::Bool), bool_(value) {}
    explicit Value(double value) : type_(Type::Number), number_(value) {}
    explicit Value(int value) : type_(Type::Number), number_(value) {}
    explicit Value(std::string value)
        : type_(Type::String), string_(std::move(value)) {}

    static Value array();
    static Value object();

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool fallback = false) const {
        return type_ == Type::Bool ? bool_ : fallback;
    }
    double as_double(double fallback = 0.0) const {
        return type_ == Type::Number ? number_ : fallback;
    }
    int as_int(int fallback = 0) const;
    const std::string& as_string() const { return string_; }

    std::size_t size() const;
    const Value& operator[](std::size_t index) const;
    Value& operator[](std::size_t index);

    // Object access. Returns nullptr when absent or when this is not an object.
    const Value* find(std::string_view key) const;
    Value* find(std::string_view key);
    bool has(std::string_view key) const { return find(key) != nullptr; }
    const std::vector<std::pair<std::string, Value>>& object_items() const {
        return object_;
    }
    std::vector<std::pair<std::string, Value>>& object_items() { return object_; }
    const std::vector<Value>& array_items() const { return array_; }
    std::vector<Value>& array_items() { return array_; }

    void push(Value value) { array_.push_back(std::move(value)); }
    void set(std::string key, Value value);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Value> array_;
    std::vector<std::pair<std::string, Value>> object_;
};

// Parses strict JSON plus // and /* */ comments. Returns nullopt and fills
// `error` (line/column included) on failure. Duplicate keys are rejected.
std::optional<Value> parse(std::string_view text, std::string* error);
std::optional<Value> parse_file(const std::filesystem::path& path,
                                std::string* error);
std::string dump(const Value& value, int indent = 2);
std::string dump_compact(const Value& value);

// Convenience used by loaders: returns an error string for a missing/wrong
// typed member.
std::string type_name(const Value& value);

} // namespace gf::json
