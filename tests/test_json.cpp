// GlyphForge - tests for the strict JSON parser and serializer.
#include "core/json.hpp"
#include "framework.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

namespace {

using gf::json::Error;
using gf::json::Value;

[[noreturn]] void fail_test(const std::string& message) {
    ::gftest::fail(__FILE__, __LINE__, message);
}

Value parse_ok(std::string_view text) {
    auto result = gf::json::parse(text);
    if (!result) {
        fail_test("expected valid JSON, got error: " + result.error().format());
    }
    return std::move(*result);
}

Error parse_error(std::string_view text) {
    auto result = gf::json::parse(text);
    if (result) {
        fail_test("expected invalid JSON to be rejected, but it parsed to: " +
                  gf::json::dump_compact(*result));
    }
    return result.error();
}

void expect_error(std::string_view text, std::size_t line,
                  std::size_t column) {
    const Error error = parse_error(text);
    if (error.line != line || error.column != column) {
        fail_test("expected line " + std::to_string(line) + ", column " +
                  std::to_string(column) + " for input [" + std::string(text) +
                  "] but got: " + error.format());
    }
}

void expect_error_contains(std::string_view text, std::string_view needle) {
    const Error error = parse_error(text);
    if (error.message.find(needle) == std::string::npos) {
        fail_test("expected the error message for [" + std::string(text) +
                  "] to contain [" + std::string(needle) + "], got: " +
                  error.format());
    }
}

void expect_string(const Value& value, std::string_view expected) {
    GF_CHECK(value.is_string());
    GF_CHECK(value.as_string() == expected);
}

std::filesystem::path temp_file(const std::string& name) {
    return std::filesystem::temp_directory_path() / name;
}

void write_file(const std::filesystem::path& path, std::string_view contents) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        fail_test("could not create test file " + path.string());
    }
    file.write(contents.data(),
               static_cast<std::streamsize>(contents.size()));
    file.close();
    if (!file) {
        fail_test("could not write test file " + path.string());
    }
}

} // namespace

GF_TEST(parse_scalars) {
    const Value null_value = parse_ok("null");
    GF_CHECK(null_value.is_null());
    GF_CHECK(!null_value.is_bool());
    GF_CHECK(!null_value.is_number());
    GF_CHECK(!null_value.is_string());
    GF_CHECK(parse_ok("true").is_bool());
    GF_CHECK(parse_ok("true").as_bool(false));
    GF_CHECK(!parse_ok("false").as_bool(true));
    GF_CHECK(parse_ok("  false \r\n\t").as_bool(true) == false);
    GF_CHECK(parse_ok("0").is_number());
    GF_CHECK_EQ(parse_ok("0").as_int(-7), 0);
    GF_CHECK_EQ(parse_ok("123").as_int(), 123);
    GF_CHECK(parse_ok("\"hello\"").is_string());
    GF_CHECK(parse_ok("\"hello\"").as_string() == "hello");
    GF_CHECK(parse_ok("\"\"").as_string().empty());
    GF_CHECK(parse_ok("[]").is_array());
    GF_CHECK_EQ(parse_ok("[]").size(), 0u);
    GF_CHECK(parse_ok("{}").is_object());
    GF_CHECK_EQ(parse_ok("{}").size(), 0u);
    GF_CHECK_EQ(parse_ok("\t\r\n 42 \n").as_int(), 42);
    GF_CHECK(Value().is_null());
}

GF_TEST(parse_containers) {
    const std::string text =
        "{\n"
        "  \"name\": \"GlyphForge\",\n"
        "  \"version\": 1,\n"
        "  \"tags\": [\"rpg\", \"terminal\"],\n"
        "  \"nested\": {\"ok\": true, \"none\": null, "
        "\"list\": [1, 2, {\"deep\": \"yes\"}]},\n"
        "  \"empty_array\": [],\n"
        "  \"empty_object\": {}\n"
        "}";
    const Value root = parse_ok(text);
    GF_CHECK(root.is_object());
    GF_CHECK_EQ(root.size(), 6u);
    GF_CHECK(root.find("name") != nullptr);
    expect_string(*root.find("name"), "GlyphForge");
    GF_CHECK(root.find("version") != nullptr);
    GF_CHECK_EQ(root.find("version")->as_int(), 1);

    const Value* tags = root.find("tags");
    GF_CHECK(tags != nullptr);
    GF_CHECK(tags->is_array());
    GF_CHECK_EQ(tags->size(), 2u);
    GF_CHECK(tags->at(0) != nullptr);
    GF_CHECK(tags->at(0)->as_string() == "rpg");
    GF_CHECK(tags->at(1) != nullptr);
    GF_CHECK(tags->at(1)->as_string() == "terminal");
    GF_CHECK(tags->at(2) == nullptr);
    GF_CHECK((*tags)[7].is_null());

    const Value* nested = root.find("nested");
    GF_CHECK(nested != nullptr);
    GF_CHECK(nested->is_object());
    GF_CHECK(nested->find("ok") != nullptr);
    GF_CHECK(nested->find("ok")->as_bool());
    GF_CHECK(nested->find("none") != nullptr);
    GF_CHECK(nested->find("none")->is_null());
    GF_CHECK(nested->find("missing") == nullptr);

    const Value* list = nested->find("list");
    GF_CHECK(list != nullptr);
    GF_CHECK_EQ(list->size(), 3u);
    GF_CHECK(list->at(2) != nullptr);
    GF_CHECK(list->at(2)->is_object());
    GF_CHECK(list->at(2)->find("deep") != nullptr);
    GF_CHECK(list->at(2)->find("deep")->as_string() == "yes");

    const Value* empty_array = root.find("empty_array");
    const Value* empty_object = root.find("empty_object");
    GF_CHECK(empty_array != nullptr);
    GF_CHECK(empty_object != nullptr);
    GF_CHECK_EQ(empty_array->size(), 0u);
    GF_CHECK_EQ(empty_object->size(), 0u);

    const Value array = parse_ok("[1, 2, 3]");
    GF_CHECK_EQ(array.size(), 3u);
    GF_CHECK_EQ(array[0].as_int(), 1);
    GF_CHECK_EQ(array[2].as_int(), 3);
    GF_CHECK_EQ(parse_ok("[[1], [2, [3]]]").size(), 2u);
    GF_CHECK_EQ(parse_ok("[[1], [2, [3]]]")[1][1][0].as_int(), 3);
}

GF_TEST(parse_numbers) {
    GF_CHECK_EQ(parse_ok("0").as_int(), 0);
    GF_CHECK_EQ(parse_ok("-17").as_int(), -17);
    GF_CHECK_EQ(parse_ok("9223372036854775807").as_int(),
                std::numeric_limits<std::int64_t>::max());
    GF_CHECK_EQ(parse_ok("-9223372036854775808").as_int(),
                std::numeric_limits<std::int64_t>::min());
    GF_CHECK_NEAR(parse_ok("1.5").as_number(), 1.5, 0.0);
    GF_CHECK_NEAR(parse_ok("-2.25").as_number(), -2.25, 0.0);
    GF_CHECK_NEAR(parse_ok("1e3").as_number(), 1000.0, 0.0);
    GF_CHECK_NEAR(parse_ok("1E-2").as_number(), 0.01, 0.0);
    GF_CHECK_NEAR(parse_ok("2.5e2").as_number(), 250.0, 0.0);
    GF_CHECK_NEAR(parse_ok("0.0").as_number(), 0.0, 0.0);
    GF_CHECK_NEAR(parse_ok("-0.5").as_number(), -0.5, 0.0);
    GF_CHECK_NEAR(parse_ok("0e0").as_number(), 0.0, 0.0);
    GF_CHECK(std::isfinite(parse_ok("1e308").as_number()));
    GF_CHECK(std::isfinite(
        parse_ok("123456789012345678901234567890").as_number()));
    GF_CHECK_EQ(parse_ok("1e3").as_int(), 1000);
    GF_CHECK_EQ(parse_ok("2.0").as_int(), 2);
    GF_CHECK_EQ(parse_ok("1.25").as_int(-1), -1);
    GF_CHECK_EQ(parse_ok("1.0").as_int(-1), 1);
    GF_CHECK_NEAR(parse_ok("1.7976931348623157e308").as_number(),
                  1.7976931348623157e308, 0.0);
}

GF_TEST(parse_number_precision) {
    // -0 keeps its sign but converts to integer zero.
    const Value negative_zero = parse_ok("-0");
    GF_CHECK(negative_zero.is_number());
    GF_CHECK(std::signbit(negative_zero.as_number()));
    GF_CHECK_EQ(negative_zero.as_int(), 0);
    GF_CHECK(gf::json::dump_compact(negative_zero) == "-0");

    // 2^63 does not fit in int64: it stays a double.
    const Value two_pow_63 = parse_ok("9223372036854775808");
    GF_CHECK(two_pow_63.is_number());
    GF_CHECK_EQ(two_pow_63.as_int(-5), -5);
    GF_CHECK_NEAR(two_pow_63.as_number(), 9223372036854775808.0, 0.0);

    // Huge integers degrade to doubles without error.
    const Value huge = parse_ok("100000000000000000000000000000000");
    GF_CHECK(std::isfinite(huge.as_number()));
    GF_CHECK_EQ(huge.as_int(-5), -5);

    // Overflowing exponents become infinities (which dump as null).
    const Value overflow = parse_ok("1e400");
    GF_CHECK(overflow.is_number());
    GF_CHECK(std::isinf(overflow.as_number()));
    GF_CHECK(overflow.as_number() > 0);
    const Value negative_overflow = parse_ok("-1e400");
    GF_CHECK(std::isinf(negative_overflow.as_number()));
    GF_CHECK(negative_overflow.as_number() < 0);
    GF_CHECK(gf::json::dump_compact(overflow) == "null");
    GF_CHECK(gf::json::dump_compact(negative_overflow) == "null");

    // An exactly represented large double keeps its value.
    const Value tenth = parse_ok("0.1");
    GF_CHECK_NEAR(tenth.as_number(), 0.1, 0.0);
    GF_CHECK(gf::json::dump_compact(tenth) == "0.1");

    // Integers beyond double precision are kept exactly as int64.
    const Value beyond_double = parse_ok("9007199254740993"); // 2^53 + 1
    GF_CHECK_EQ(beyond_double.as_int(), std::int64_t{9007199254740993});
    GF_CHECK_EQ(parse_ok("9007199254740993").as_int(),
                std::int64_t{9007199254740993});
    GF_CHECK_EQ(gf::json::dump_compact(beyond_double), "9007199254740993");
    GF_CHECK_EQ(parse_ok(gf::json::dump_compact(beyond_double)).as_int(),
                std::int64_t{9007199254740993});

    // Just below int64::min rounds to exactly -2^63 as a double, so as_int
    // reports that value (it is representable) rather than saturating.
    const Value below_min = parse_ok("-9223372036854775809");
    GF_CHECK(below_min.is_number());
    GF_CHECK_EQ(below_min.as_int(-1), std::numeric_limits<std::int64_t>::min());
    GF_CHECK(std::isfinite(below_min.as_number()));
    GF_CHECK(below_min.as_number() < 0);

    // 1e300 is a double and cannot be an int.
    GF_CHECK_EQ(parse_ok("1e300").as_int(-1), -1);
}

GF_TEST(parse_unicode_escapes) {
    expect_string(parse_ok("\"\\u0041\""), "A");
    expect_string(parse_ok("\"\\u00e9\""), "\xC3\xA9");
    expect_string(parse_ok("\"\\u00E9\""), "\xC3\xA9");
    expect_string(parse_ok("\"\\u20ac\""), "\xE2\x82\xAC");
    expect_string(parse_ok("\"\\ud83d\\ude00\""), "\xF0\x9F\x98\x80");
    expect_string(parse_ok("\"caf\\u00e9 \\ud83d\\ude00\""),
                  "caf\xC3\xA9 \xF0\x9F\x98\x80");
    // Smallest and largest non-surrogate code points.
    expect_string(parse_ok("\"\\u0001\""), "\x01");
    expect_string(parse_ok("\"\\uffff\""), "\xEF\xBF\xBF");
    // Minimum surrogate pair -> U+10000.
    expect_string(parse_ok("\"\\ud800\\udc00\""), "\xF0\x90\x80\x80");
    // Maximum code point U+10FFFF.
    expect_string(parse_ok("\"\\udbff\\udfff\""), "\xF4\x8F\xBF\xBF");

    const Value nul = parse_ok("\"a\\u0000b\"");
    GF_CHECK(nul.is_string());
    GF_CHECK_EQ(nul.as_string().size(), 3u);
    GF_CHECK_EQ(nul.as_string()[0], 'a');
    GF_CHECK_EQ(nul.as_string()[1], '\0');
    GF_CHECK_EQ(nul.as_string()[2], 'b');

    const Value escapes =
        parse_ok("\"\\\" \\\\ \\/ \\b \\f \\n \\r \\t\"");
    GF_CHECK(escapes.as_string() == std::string("\" \\ / \b \f \n \r \t"));
}

GF_TEST(parse_raw_utf8) {
    const std::string utf8_text = "\"h\xC3\xA9llo \xF0\x9F\x98\x80\"";
    const Value value = parse_ok(utf8_text);
    expect_string(value, "h\xC3\xA9llo \xF0\x9F\x98\x80");

    // Raw UTF-8 object keys are supported.
    const Value object = parse_ok("{\"caf\xC3\xA9\": 1}");
    GF_CHECK(object.is_object());
    GF_CHECK(object.find("caf\xC3\xA9") != nullptr);
    GF_CHECK_EQ(object.find("caf\xC3\xA9")->as_int(), 1);

    // 0x7F (DEL) is not a JSON control character and is allowed raw.
    const Value del = parse_ok("\"\x7F\"");
    GF_CHECK_EQ(del.as_string().size(), 1u);
    GF_CHECK_EQ(del.as_string()[0], '\x7F');
}

GF_TEST(parse_invalid_strings) {
    // Unescaped control characters.
    expect_error("\"a\nb\"", 1, 3);
    expect_error("\"a\tb\"", 1, 3);
    expect_error("\"a\x01"
                 "b\"",
                 1, 3);
    expect_error_contains("\"a\x01"
                          "b\"",
                          "control");

    // Unterminated string / escape.
    expect_error("\"abc", 1, 5);
    expect_error("\"abc\\", 1, 6);

    // Unknown escapes.
    expect_error("\"a\\q\"", 1, 4);
    expect_error_contains("\"a\\q\"", "escape");

    // Invalid UTF-8 raw sequences.
    expect_error("\"\xC3\x28\"", 1, 2);
    expect_error_contains("\"\xC3\x28\"", "UTF-8");
    expect_error("\"\xC0\x80\"", 1, 2);            // overlong
    expect_error("\"\xED\xA0\x80\"", 1, 2);        // encoded surrogate
    expect_error("\"\xF4\x90\x80\x80\"", 1, 2);    // above U+10FFFF
    expect_error("\"\xF5\x80\x80\x80\"", 1, 2);    // invalid lead byte
    expect_error("\"\xE2\x82\"", 1, 2);            // truncated sequence
    expect_error("\"\x80\"", 1, 2);                // bare continuation byte

    // Lone surrogates are rejected; the error points at the `u` of the escape.
    expect_error_contains("\"\\ud800\"", "surrogate");
    expect_error("\"\\ud800\"", 1, 3);
    expect_error("\"\\udc00\"", 1, 3);
    expect_error("\"\\ud800\\u0041\"", 1, 3);
    expect_error("\"\\ud800x\"", 1, 3);
    expect_error("\"\\udfff\"", 1, 3);

    // Malformed \u escapes.
    expect_error("\"\\u12g4\"", 1, 6);
    expect_error("\"\\u12\"", 1, 6);
    expect_error("\"\\u\"", 1, 4);
}

GF_TEST(parse_invalid_structure) {
    expect_error("", 1, 1);
    expect_error("   ", 1, 4);
    expect_error("[", 1, 2);
    expect_error("[1", 1, 3);
    expect_error("{", 1, 2);
    expect_error("{\"a\":1", 1, 7);

    // Trailing commas.
    expect_error("[1,2,]", 1, 6);
    expect_error("{\"a\":1,}", 1, 8);
    expect_error("[1,,2]", 1, 4);

    // Missing pieces.
    expect_error("{\"a\" 1}", 1, 6);
    expect_error("{\"a\":}", 1, 6);
    expect_error("{\"a\":1 \"b\":2}", 1, 8);
    expect_error("[1 2]", 1, 4);
    expect_error("{\"a\":1,,\"b\":2}", 1, 8);

    // Wrong token types.
    expect_error("{1: 2}", 1, 2);
    expect_error("{true: false}", 1, 2);
    expect_error("[]]", 1, 3);

    // Multiline position accounting (LF and CRLF).
    expect_error("{\n  \"a\" 1\n}", 2, 7);
    expect_error("{\r\n  \"a\" 1\r\n}", 2, 7);
    expect_error("[\n  1,\n  ]", 3, 3);
}

GF_TEST(parse_invalid_numbers) {
    expect_error("01", 1, 2);
    expect_error("-01", 1, 3);
    expect_error("1.", 1, 3);
    expect_error("1e", 1, 3);
    expect_error("1e+", 1, 4);
    expect_error("1e-", 1, 4);
    expect_error("-", 1, 2);
    expect_error("- 1", 1, 2);
    expect_error("1.2.3", 1, 4);
    expect_error(".5", 1, 1);
    expect_error("+1", 1, 1);
    expect_error("0x10", 1, 2);
    expect_error("1e1e1", 1, 4);
    expect_error("1_000", 1, 2);
    expect_error("Infinity", 1, 1);
    expect_error("NaN", 1, 1);
    expect_error("--1", 1, 2);
}

GF_TEST(parse_invalid_literals) {
    expect_error("tru", 1, 4);
    expect_error("trXe", 1, 3);
    expect_error("fals", 1, 5);
    expect_error("TRUE", 1, 1);
    expect_error("nulll", 1, 5);
    expect_error("truex", 1, 5);
}

GF_TEST(parse_comments_and_garbage) {
    expect_error("// c\n1", 1, 1);
    expect_error("/* x */1", 1, 1);
    expect_error("[1 /*c*/]", 1, 4);
    expect_error("[//x\n1]", 1, 2);
    expect_error("{\"a\": 1 // c\n}", 1, 9);
    expect_error("{} x", 1, 4);
    expect_error("{}extra", 1, 3);
    expect_error("1x", 1, 2);
    expect_error("null []", 1, 6);
    expect_error("[1] [2]", 1, 5);
}

GF_TEST(parse_duplicate_keys) {
    expect_error_contains("{\"a\":1,\"a\":2}", "duplicate");
    expect_error("{\"a\":1,\"a\":2}", 1, 8);
    expect_error("{\"x\":1,\"y\":2,\"x\":3}", 1, 14);

    const std::string multiline =
        "{\n"
        "  \"a\": 1,\n"
        "  \"b\": 2,\n"
        "  \"a\": 3\n"
        "}";
    expect_error(multiline, 4, 3);

    // The duplicate is detected after unescaping keys.
    expect_error("{\"a\":1,\"\\u0061\":2}", 1, 8);

    // Distinct keys are fine, including repeated values.
    const Value object = parse_ok("{\"a\":1,\"b\":1}");
    GF_CHECK_EQ(object.size(), 2u);
}

GF_TEST(parse_depth_limit) {
    const std::string max_depth_arrays =
        std::string(256, '[') + std::string(256, ']');
    const Value value = parse_ok(max_depth_arrays);
    GF_CHECK(value.is_array());
    GF_CHECK_EQ(value.size(), 1u); // every nesting level has one element

    const std::string too_deep_arrays = std::string(257, '[');
    const Error error = parse_error(too_deep_arrays);
    GF_CHECK_EQ(error.line, 1u);
    GF_CHECK_EQ(error.column, 257u);
    GF_CHECK(error.message.find("depth") != std::string::npos);
    expect_error_contains(too_deep_arrays, "nesting depth");
}

GF_TEST(parse_bom) {
    GF_CHECK_EQ(parse_ok("\xEF\xBB\xBF" "42").as_int(), 42);
    GF_CHECK(parse_ok("\xEF\xBB\xBF {\"a\": [1, 2]}").is_object());
    GF_CHECK_EQ(parse_ok("\xEF\xBB\xBF\n42").as_int(), 42);
    // A BOM alone is an empty document.
    expect_error("\xEF\xBB\xBF", 1, 1);
    // Errors after a BOM report positions relative to the JSON text.
    expect_error("\xEF\xBB\xBF]", 1, 1);
    expect_error("\xEF\xBB\xBFtruex", 1, 5);
    expect_error("\xEF\xBB\xBF{\"a\": }", 1, 7);
}

GF_TEST(parse_error_format) {
    const Error error{3, 12, "unexpected character"};
    GF_CHECK(error.format() == "line 3, column 12: unexpected character");
    const Error empty_error = parse_error("");
    GF_CHECK(empty_error.format().rfind("line 1, column 1: ", 0) == 0);
    const Error duplicate = parse_error("{\"a\":1,\"a\":2}");
    GF_CHECK(duplicate.format().find("line 1, column 8:") != std::string::npos);
    GF_CHECK(duplicate.format().find("duplicate") != std::string::npos);
}

GF_TEST(dump_compact_values) {
    const std::string source =
        "{\"name\":\"GlyphForge\",\"version\":1,\"tags\":[\"rpg\",\"terminal\"],"
        "\"nested\":{\"ok\":true,\"none\":null,\"list\":[1,2,3]},"
        "\"empty\":[],\"obj\":{}}";
    const Value value = parse_ok(source);
    GF_CHECK(gf::json::dump_compact(value) == source);

    GF_CHECK(gf::json::dump_compact(Value()) == "null");
    GF_CHECK(gf::json::dump_compact(Value::make_bool(true)) == "true");
    GF_CHECK(gf::json::dump_compact(Value::make_bool(false)) == "false");
    GF_CHECK(gf::json::dump_compact(Value::make_number(std::int64_t{7})) ==
             "7");
    GF_CHECK(gf::json::dump_compact(Value::make_number(1.25)) == "1.25");
    GF_CHECK(gf::json::dump_compact(Value::make_number(-0.0)) == "-0");
    GF_CHECK(gf::json::dump_compact(Value::make_number(2.0)) == "2");
    GF_CHECK(gf::json::dump_compact(Value::make_string("hi")) == "\"hi\"");
    GF_CHECK(gf::json::dump_compact(Value::make_array()) == "[]");
    GF_CHECK(gf::json::dump_compact(Value::make_object()) == "{}");
    GF_CHECK(gf::json::dump_compact(parse_ok("[\n1,\n2\n]")) == "[1,2]");
}

GF_TEST(dump_pretty_values) {
    const Value value = parse_ok("{\"a\":[1,2],\"b\":{},\"c\":[]}");
    const std::string expected =
        "{\n"
        "  \"a\": [\n"
        "    1,\n"
        "    2\n"
        "  ],\n"
        "  \"b\": {},\n"
        "  \"c\": []\n"
        "}";
    GF_CHECK(gf::json::dump(value) == expected);
    GF_CHECK(gf::json::dump(value, 2) == expected);

    const std::string expected_four =
        "{\n"
        "    \"a\": [\n"
        "        1,\n"
        "        2\n"
        "    ],\n"
        "    \"b\": {},\n"
        "    \"c\": []\n"
        "}";
    GF_CHECK(gf::json::dump(value, 4) == expected_four);

    GF_CHECK(gf::json::dump(parse_ok("[1,\"x\"]")) ==
             "[\n  1,\n  \"x\"\n]");
    GF_CHECK(gf::json::dump(parse_ok("[]")) == "[]");
    GF_CHECK(gf::json::dump(parse_ok("{}")) == "{}");
    GF_CHECK(gf::json::dump(parse_ok("{\"k\":\"v\"}")) ==
             "{\n  \"k\": \"v\"\n}");
}

GF_TEST(dump_escaping) {
    const std::string raw = "a\"b\\c\n\t\b\f\r\x01";
    const std::string expected =
        "\"a\\\"b\\\\c\\n\\t\\b\\f\\r"
        "\\u0001\"";
    GF_CHECK(gf::json::dump_compact(Value::make_string(raw)) == expected);
    GF_CHECK(gf::json::dump_compact(Value::make_string("/")) == "\"/\"");
    GF_CHECK(gf::json::dump_compact(Value::make_string("\x7F")) == "\"\x7F\"");
    GF_CHECK(gf::json::dump_compact(Value::make_string("\xF0\x9F\x98\x80")) ==
             "\"\xF0\x9F\x98\x80\"");

    Value object = Value::make_object();
    object.set("a\"b", Value::make_number(std::int64_t{1}));
    GF_CHECK(gf::json::dump_compact(object) == "{\"a\\\"b\":1}");
}

GF_TEST(dump_non_finite_and_integers) {
    const double infinity = std::numeric_limits<double>::infinity();
    GF_CHECK(gf::json::dump_compact(Value::make_number(infinity)) == "null");
    GF_CHECK(gf::json::dump_compact(Value::make_number(-infinity)) == "null");
    GF_CHECK(gf::json::dump_compact(
                 Value::make_number(std::numeric_limits<double>::quiet_NaN())) ==
             "null");
    GF_CHECK(gf::json::dump(Value::make_number(infinity)) == "null");
    GF_CHECK(gf::json::dump_compact(parse_ok("1e400")) == "null");

    const auto max_int = std::numeric_limits<std::int64_t>::max();
    const auto min_int = std::numeric_limits<std::int64_t>::min();
    GF_CHECK(gf::json::dump_compact(Value::make_number(max_int)) ==
             "9223372036854775807");
    GF_CHECK(gf::json::dump_compact(Value::make_number(min_int)) ==
             "-9223372036854775808");
    GF_CHECK(gf::json::dump_compact(Value::make_number(std::int64_t{0})) == "0");
}

GF_TEST(dump_roundtrip) {
    Value root = Value::make_object();
    root.set("format", Value::make_number(std::int64_t{1}));
    root.set("name", Value::make_string("Emberfall"));
    root.set("emoji", Value::make_string("\xF0\x9F\x98\x80"));
    root.set("text", Value::make_string("line1\nline2\ttab \"quote\""));
    root.set("empty", Value::make_string(""));
    root.set("big", Value::make_number(std::numeric_limits<std::int64_t>::min()));

    Value list = Value::make_array();
    list.push(Value::make_number(std::int64_t{7}));
    list.push(Value::make_number(2.5));
    list.push(Value::make_bool(true));
    list.push(Value());
    list.push(Value::make_string(""));
    list.push(Value::make_object());
    root.set("list", std::move(list));

    const std::string compact = gf::json::dump_compact(root);
    const Value reparsed = parse_ok(compact);
    GF_CHECK(gf::json::dump_compact(reparsed) == compact);
    GF_CHECK_EQ(reparsed.find("big")->as_int(),
                std::numeric_limits<std::int64_t>::min());
    GF_CHECK(reparsed.find("emoji")->as_string() == "\xF0\x9F\x98\x80");
    GF_CHECK(reparsed.find("text")->as_string() ==
             "line1\nline2\ttab \"quote\"");
    GF_CHECK(reparsed.find("list") != nullptr);
    GF_CHECK_EQ(reparsed.find("list")->size(), 6u);
    GF_CHECK(reparsed.find("list")->at(3) != nullptr);
    GF_CHECK(reparsed.find("list")->at(3)->is_null());
    GF_CHECK_NEAR(reparsed.find("list")->at(1)->as_number(), 2.5, 0.0);

    // Pretty output must parse back to the same compact form.
    const std::string pretty = gf::json::dump(root, 2);
    const Value reparsed_pretty = parse_ok(pretty);
    GF_CHECK(gf::json::dump_compact(reparsed_pretty) == compact);

    // -0 survives a dump/parse round trip.
    const std::string negative_zero = gf::json::dump_compact(parse_ok("-0"));
    GF_CHECK(negative_zero == "-0");
    GF_CHECK(std::signbit(parse_ok(negative_zero).as_number()));
}

GF_TEST(value_builder_api) {
    Value value;
    GF_CHECK(value.is_null());
    GF_CHECK_EQ(value.size(), 0u);
    GF_CHECK(value.as_bool(true));
    GF_CHECK_EQ(value.as_int(-3), -3);
    GF_CHECK(value.as_number(-1.5) == -1.5);
    GF_CHECK(value.as_string("fallback") == "fallback");
    GF_CHECK(value.find("x") == nullptr);
    GF_CHECK(value.at(0) == nullptr);
    GF_CHECK(value[0].is_null());

    Value array;
    array.push(Value::make_number(std::int64_t{1}));
    array.push(Value::make_string("two"));
    GF_CHECK(array.is_array());
    GF_CHECK_EQ(array.size(), 2u);
    GF_CHECK_EQ(array[0].as_int(), 1);
    GF_CHECK(array[5].is_null());
    GF_CHECK(array.at(1) != nullptr);
    GF_CHECK(array.at(1)->as_string() == "two");
    GF_CHECK(array.at(2) == nullptr);
    array.array_items().push_back(Value::make_bool(true));
    GF_CHECK_EQ(array.size(), 3u);

    Value object;
    object.set("a", Value::make_number(std::int64_t{1}));
    object.set("b", Value::make_number(std::int64_t{2}));
    object.set("a", Value::make_number(std::int64_t{3}));
    GF_CHECK(object.is_object());
    GF_CHECK_EQ(object.size(), 2u);
    GF_CHECK(object.find("a") != nullptr);
    GF_CHECK_EQ(object.find("a")->as_int(), 3);
    GF_CHECK(object.find("missing") == nullptr);
    object.object_items().emplace_back("c", Value::make_bool(false));
    GF_CHECK(object.find("c") != nullptr);
    GF_CHECK(!object.find("c")->as_bool(true));
    GF_CHECK(object.at(0) == nullptr);
    GF_CHECK(object[0].is_null());
    GF_CHECK_EQ(object.object_items().size(), 3u);

    // as_int accepts integral doubles but rejects fractions and non-numbers.
    GF_CHECK_EQ(Value::make_number(3.0).as_int(-1), 3);
    GF_CHECK_EQ(Value::make_number(3.5).as_int(-1), -1);
    GF_CHECK_EQ(Value::make_bool(true).as_int(-1), -1);
    GF_CHECK_EQ(Value::make_number(std::int64_t{9}).as_number(0.0), 9.0);
}

GF_TEST(parse_file_missing) {
    const auto missing =
        temp_file("glyphforge_json_definitely_missing_9f3a.json");
    std::filesystem::remove(missing);
    const auto result = gf::json::parse_file(missing);
    GF_CHECK(!result.has_value());
    const Error error = result.error();
    GF_CHECK_EQ(error.line, 1u);
    GF_CHECK_EQ(error.column, 1u);
    GF_CHECK(error.message.find("glyphforge_json_definitely_missing_9f3a.json") !=
             std::string::npos);
    GF_CHECK(error.format().find("line 1, column 1:") == 0);
}

GF_TEST(parse_file_valid) {
    const auto path = temp_file("glyphforge_json_test_valid_9f3a.json");
    const std::string contents =
        "\xEF\xBB\xBF{\n"
        "  \"id\": \"emberfall\",\n"
        "  \"format\": 1,\n"
        "  \"items\": [\"potion\", \"key\"],\n"
        "  \"unicode\": \"caf\xC3\xA9\"\n"
        "}\n";
    write_file(path, contents);
    const auto result = gf::json::parse_file(path);
    std::filesystem::remove(path);
    GF_CHECK(result.has_value());
    const Value root = *result;
    GF_CHECK(root.is_object());
    GF_CHECK(root.find("id") != nullptr);
    GF_CHECK(root.find("id")->as_string() == "emberfall");
    GF_CHECK_EQ(root.find("format")->as_int(), 1);
    GF_CHECK_EQ(root.find("items")->size(), 2u);
    GF_CHECK(root.find("items")->at(1)->as_string() == "key");
    GF_CHECK(root.find("unicode")->as_string() == "caf\xC3\xA9");
}

GF_TEST(parse_file_invalid) {
    const auto path = temp_file("glyphforge_json_test_invalid_9f3a.json");
    write_file(path, "{\n  \"a\": }\n");
    const auto result = gf::json::parse_file(path);
    std::filesystem::remove(path);
    GF_CHECK(!result.has_value());
    const Error error = result.error();
    GF_CHECK_EQ(error.line, 2u);
    GF_CHECK_EQ(error.column, 8u);
    GF_CHECK(error.message.find("glyphforge_json_test_invalid_9f3a.json") !=
             std::string::npos);
    GF_CHECK(error.format().find("line 2, column 8:") == 0);
    GF_CHECK(error.format().find("unexpected character") != std::string::npos);
}
