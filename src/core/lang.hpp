// GlyphForge - runtime UI localization.
#pragma once

#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf {

struct LanguageInfo {
    std::string code;   // "en", "zh", "ja"
    std::string native; // display name in that language
    std::filesystem::path path;
};

// Loads lang/<code>.json files from the executable directory, its parent, or
// the current directory (first match wins). Falls back to English and then to
// the key itself when a key/file is missing.
class Lang {
public:
    static Lang& instance();

    // Scans candidate directories. Returns false and sets last_error() when no
    // language files are found at all (translation then falls back to keys).
    bool discover(const std::filesystem::path& executable_path);

    // Selects a language. Returns false when the code is unknown; the previous
    // language stays active.
    bool set_language(std::string_view code);

    std::string_view code() const;
    const std::vector<LanguageInfo>& languages() const;
    const std::string& last_error() const;

    // Translates `key`, returning the key itself when absent.
    std::string tr(std::string_view key) const;

    template <typename... Args>
    std::string trf(std::string_view key, Args&&... args) const {
        const std::string pattern = tr(key);
        try {
            return std::vformat(pattern, std::make_format_args(args...));
        } catch (...) {
            return pattern;
        }
    }

    // Test/editor helper: injects a map directly (used by unit tests).
    void set_strings(std::string_view code,
                     std::vector<std::pair<std::string, std::string>> strings);

private:
    Lang() = default;
    struct Impl;
    static Impl& impl();
};

inline std::string tr(std::string_view key) {
    return Lang::instance().tr(key);
}

template <typename... Args>
std::string trf(std::string_view key, Args&&... args) {
    return Lang::instance().trf(key, std::forward<Args>(args)...);
}

} // namespace gf
