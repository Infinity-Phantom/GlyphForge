// GlyphForge - minimal test registration framework.
#pragma once

#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace gftest {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

void register_test(std::string name, void (*fn)());
int run_all(int argc, char** argv);

[[noreturn]] void fail(const char* file, int line, const std::string& message);

template <typename T>
void stream_value(std::ostringstream& out, const T& value) {
    out << value;
}
inline void stream_value(std::ostringstream& out, bool value) {
    out << (value ? "true" : "false");
}
inline void stream_value(std::ostringstream& out, std::string_view value) {
    out << '"' << value << '"';
}

template <typename A, typename B>
void check_eq(const A& left, const B& right, const char* left_text,
              const char* right_text, const char* file, int line) {
    if (left == right) {
        return;
    }
    std::ostringstream out;
    out << "expected " << left_text << " == " << right_text << "\n    left:  ";
    stream_value(out, left);
    out << "\n    right: ";
    stream_value(out, right);
    fail(file, line, out.str());
}

inline void check_near(double left, double right, double epsilon,
                       const char* left_text, const char* right_text,
                       const char* file, int line) {
    if (std::fabs(left - right) <= epsilon) {
        return;
    }
    std::ostringstream out;
    out << "expected " << left_text << " ~= " << right_text << "\n    left:  "
        << left << "\n    right: " << right;
    fail(file, line, out.str());
}

} // namespace gftest

#define GF_TEST(name)                                                         \
    static void gf_test_##name();                                             \
    [[maybe_unused]] static const bool gf_test_registered_##name =            \
        (::gftest::register_test(#name, &gf_test_##name), true);              \
    static void gf_test_##name()

#define GF_CHECK(condition)                                                   \
    do {                                                                      \
        if (!(condition)) {                                                   \
            ::gftest::fail(__FILE__, __LINE__,                                \
                           "check failed: " #condition);                      \
        }                                                                     \
    } while (false)

#define GF_CHECK_EQ(left, right)                                              \
    ::gftest::check_eq((left), (right), #left, #right, __FILE__, __LINE__)

#define GF_CHECK_NEAR(left, right, epsilon)                                   \
    ::gftest::check_near((left), (right), (epsilon), #left, #right, __FILE__, \
                         __LINE__)

#define GF_CHECK_THROWS(expression)                                           \
    do {                                                                      \
        bool gf_threw = false;                                                \
        try {                                                                 \
            (void)(expression);                                               \
        } catch (...) {                                                       \
            gf_threw = true;                                                  \
        }                                                                     \
        if (!gf_threw) {                                                      \
            ::gftest::fail(__FILE__, __LINE__,                                \
                           "expected throw: " #expression);                   \
        }                                                                     \
    } while (false)
