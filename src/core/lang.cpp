#include "lang.hpp"

#include "json.hpp"

#include <algorithm>
#include <fstream>
#include <map>
#include <system_error>
#include <utility>

namespace gf {

struct Lang::Impl {
    std::vector<LanguageInfo> languages;
    std::map<std::string, std::map<std::string, std::string, std::less<>>,
             std::less<>>
        tables;
    std::string code = "en";
    std::string last_error;
};

Lang& Lang::instance() {
    static Lang lang;
    return lang;
}

Lang::Impl& Lang::impl() {
    static Impl data;
    return data;
}

namespace {

std::expected<json::Value, std::string> read_json_file(
    const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::unexpected("cannot open " + path.string());
    }
    std::string content((std::istreambuf_iterator<char>(input)),
                        std::istreambuf_iterator<char>());
    auto parsed = json::parse(content);
    if (!parsed) {
        return std::unexpected(path.string() + ": " + parsed.error().format());
    }
    return std::move(*parsed);
}

std::string native_name(const std::string& code) {
    if (code == "en") {
        return "English";
    }
    if (code == "zh") {
        return "中文（简体）";
    }
    if (code == "ja") {
        return "日本語";
    }
    return code;
}

} // namespace

bool Lang::discover(const std::filesystem::path& executable_path) {
    Impl& data = impl();
    data.languages.clear();
    data.tables.clear();
    data.last_error.clear();

    std::vector<std::filesystem::path> candidates;
    std::error_code error;
    const auto executable_dir =
        std::filesystem::absolute(executable_path, error).parent_path();
    if (!error) {
        candidates.push_back(executable_dir / "lang");
        candidates.push_back(executable_dir.parent_path() / "lang");
    }
    candidates.push_back(std::filesystem::current_path(error) / "lang");
    candidates.push_back(std::filesystem::current_path(error) /
                         "resources" / "lang");

    for (const auto& directory : candidates) {
        if (!std::filesystem::is_directory(directory, error)) {
            continue;
        }
        for (std::filesystem::directory_iterator iterator(directory, error),
             end;
             iterator != end && !error; iterator.increment(error)) {
            const auto& entry = *iterator;
            if (!entry.is_regular_file(error) ||
                entry.path().extension() != ".json") {
                continue;
            }
            const std::string code = entry.path().stem().string();
            if (data.tables.contains(code)) {
                continue;
            }
            const auto parsed = read_json_file(entry.path());
            if (!parsed) {
                data.last_error = parsed.error();
                continue;
            }
            if (!parsed->is_object()) {
                data.last_error =
                    entry.path().string() + ": language file is not an object";
                continue;
            }
            std::map<std::string, std::string, std::less<>> table;
            for (const auto& [key, value] : parsed->object_items()) {
                if (value.is_string()) {
                    table.emplace(key, std::string(value.as_string()));
                }
            }
            data.tables.emplace(code, std::move(table));
            LanguageInfo info;
            info.code = code;
            info.native = native_name(code);
            const auto native = data.tables[code].find("_native");
            if (native != data.tables[code].end()) {
                info.native = native->second;
            }
            info.path = entry.path();
            data.languages.push_back(std::move(info));
        }
        if (!data.languages.empty()) {
            break;
        }
    }

    std::sort(data.languages.begin(), data.languages.end(),
              [](const LanguageInfo& left, const LanguageInfo& right) {
                  if (left.code == "en") {
                      return true;
                  }
                  if (right.code == "en") {
                      return false;
                  }
                  return left.code < right.code;
              });

    if (data.languages.empty()) {
        data.last_error = "no language files found (expected lang/en.json)";
        data.code = "en";
        return false;
    }
    for (const auto& language : data.languages) {
        if (language.code == data.code) {
            return true;
        }
    }
    if (data.tables.contains("en")) {
        data.code = "en";
    } else {
        data.code = data.languages.front().code;
    }
    return true;
}

bool Lang::set_language(std::string_view code) {
    Impl& data = impl();
    const std::string requested(code);
    if (!data.tables.contains(requested)) {
        return false;
    }
    data.code = requested;
    return true;
}

std::string_view Lang::code() const {
    return impl().code;
}

const std::vector<LanguageInfo>& Lang::languages() const {
    return impl().languages;
}

const std::string& Lang::last_error() const {
    return impl().last_error;
}

std::string Lang::tr(std::string_view key) const {
    const Impl& data = impl();
    const auto current = data.tables.find(data.code);
    if (current != data.tables.end()) {
        const auto found = current->second.find(key);
        if (found != current->second.end()) {
            return found->second;
        }
    }
    const auto fallback = data.tables.find("en");
    if (fallback != data.tables.end() && fallback->first != data.code) {
        const auto found = fallback->second.find(key);
        if (found != fallback->second.end()) {
            return found->second;
        }
    }
    return std::string(key);
}

void Lang::set_strings(
    std::string_view code,
    std::vector<std::pair<std::string, std::string>> strings) {
    Impl& data = impl();
    std::map<std::string, std::string, std::less<>> table;
    for (auto& [key, value] : strings) {
        table.emplace(std::move(key), std::move(value));
    }
    data.tables[std::string(code)] = std::move(table);
    data.code = std::string(code);
    LanguageInfo info;
    info.code = data.code;
    info.native = native_name(data.code);
    data.languages = {info};
}

} // namespace gf
