#include "save.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <format>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace gf::game {
namespace {

std::expected<std::string, std::string> read_file(
    const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return std::unexpected(
            std::format("cannot open {}", path.string()));
    }
    std::string content((std::istreambuf_iterator<char>(input)),
                        std::istreambuf_iterator<char>());
    if (!input && !input.eof()) {
        return std::unexpected(
            std::format("cannot read {}", path.string()));
    }
    return content;
}

std::expected<void, std::string> write_file_atomic(
    const std::filesystem::path& path, std::string_view content) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return std::unexpected(
            std::format("cannot create directory {}: {}",
                        path.parent_path().string(), error.message()));
    }
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return std::unexpected(
                std::format("cannot write {}", temporary.string()));
        }
        output.write(content.data(),
                     static_cast<std::streamsize>(content.size()));
        output.flush();
        if (!output) {
            return std::unexpected(
                std::format("failed writing {}", temporary.string()));
        }
    }
    error.clear();
#ifdef _WIN32
    // Replace atomically (no window where the destination is missing) and
    // flush the rename to disk.
    const BOOL replaced =
        MoveFileExW(temporary.wstring().c_str(), path.wstring().c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!replaced) {
        const unsigned long code = GetLastError();
        std::filesystem::remove(temporary, error);
        return std::unexpected(
            std::format("cannot replace {}: Windows error {}", path.string(),
                        code));
    }
#else
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary);
        return std::unexpected(std::format("cannot replace {}: {}",
                                           path.string(), error.message()));
    }
#endif
    return {};
}

} // namespace

SaveStore::SaveStore(std::filesystem::path saves_root, std::string game_id)
    : directory_(std::move(saves_root) / game_id), game_id_(std::move(game_id)) {}

std::vector<SaveSlotInfo> SaveStore::slots() const {
    std::vector<SaveSlotInfo> result;
    for (int slot = 1; slot <= 3; ++slot) {
        SaveSlotInfo info;
        info.slot = slot;
        const auto path =
            directory_ / std::format("slot{}.json", slot);
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) {
            result.push_back(std::move(info));
            continue;
        }
        info.exists = true;
        const auto text = read_file(path);
        if (!text) {
            result.push_back(std::move(info));
            continue;
        }
        const auto parsed = json::parse(*text);
        if (!parsed || !parsed->is_object()) {
            result.push_back(std::move(info));
            continue;
        }
        if (const json::Value* saved_at = parsed->find("saved_at");
            saved_at && saved_at->is_string()) {
            info.saved_at = std::string(saved_at->as_string());
        }
        if (const json::Value* location = parsed->find("location");
            location && location->is_string()) {
            info.location = std::string(location->as_string());
        }
        if (const json::Value* level = parsed->find("level");
            level && level->is_number()) {
            info.level = static_cast<int>(level->as_int(1));
        }
        if (const json::Value* playtime = parsed->find("playtime_ms");
            playtime && playtime->is_number()) {
            info.playtime_ms = playtime->as_int(0);
        }
        result.push_back(std::move(info));
    }
    return result;
}

int SaveStore::latest_slot() const {
    std::error_code error;
    const auto meta_path = directory_ / "meta.json";
    if (std::filesystem::is_regular_file(meta_path, error)) {
        const auto text = read_file(meta_path);
        if (text) {
            const auto parsed = json::parse(*text);
            if (parsed && parsed->is_object()) {
                if (const json::Value* last = parsed->find("last_slot");
                    last && last->is_number()) {
                    const int slot = static_cast<int>(last->as_int(0));
                    if (slot >= 1 && slot <= 3 &&
                        std::filesystem::is_regular_file(
                            directory_ / std::format("slot{}.json", slot),
                            error)) {
                        return slot;
                    }
                }
            }
        }
    }
    for (int slot = 3; slot >= 1; --slot) {
        if (std::filesystem::is_regular_file(
                directory_ / std::format("slot{}.json", slot), error)) {
            return slot;
        }
    }
    return 0;
}

bool SaveStore::any_save() const {
    return latest_slot() != 0;
}

std::expected<void, std::string> SaveStore::save(int slot,
                                                 const json::Value& payload) {
    if (slot < 1 || slot > 3) {
        return std::unexpected("save slot must be between 1 and 3");
    }
    const auto path = directory_ / std::format("slot{}.json", slot);
    const auto written = write_file_atomic(path, json::dump(payload, 2));
    if (!written) {
        return written;
    }
    json::Value meta = json::Value::make_object();
    meta.set("last_slot", json::Value::make_number(slot));
    return write_file_atomic(directory_ / "meta.json", json::dump(meta, 2));
}

std::expected<json::Value, std::string> SaveStore::load(int slot) const {
    if (slot < 1 || slot > 3) {
        return std::unexpected("save slot must be between 1 and 3");
    }
    const auto path = directory_ / std::format("slot{}.json", slot);
    const auto text = read_file(path);
    if (!text) {
        return std::unexpected(std::format("slot {} is empty", slot));
    }
    auto parsed = json::parse(*text);
    if (!parsed) {
        return std::unexpected(
            std::format("slot {} is corrupted: {}", slot,
                        parsed.error().format()));
    }
    if (!parsed->is_object()) {
        return std::unexpected(
            std::format("slot {} is corrupted: not an object", slot));
    }
    const json::Value* game = parsed->find("game_id");
    if (!game || !game->is_string() || game->as_string() != game_id_) {
        return std::unexpected(
            std::format("slot {} belongs to a different scenario", slot));
    }
    return std::move(*parsed);
}

AppConfig load_config(const std::filesystem::path& saves_root) {
    AppConfig config;
    const auto text = read_file(saves_root / "config.json");
    if (!text) {
        return config;
    }
    const auto parsed = json::parse(*text);
    if (!parsed || !parsed->is_object()) {
        return config;
    }
    if (const json::Value* theme = parsed->find("theme");
        theme && theme->is_string()) {
        const std::string value(theme->as_string());
        if (value == "dark" || value == "light") {
            config.theme = value;
            config.has_theme = true;
        }
    }
    if (const json::Value* language = parsed->find("language");
        language && language->is_string()) {
        config.language = std::string(language->as_string());
        config.has_language = !config.language.empty();
    }
    return config;
}

void save_config(const std::filesystem::path& saves_root,
                 const AppConfig& config) {
    json::Value root = json::Value::make_object();
    root.set("theme", json::Value::make_string(config.theme));
    root.set("language", json::Value::make_string(config.language));
    (void)write_file_atomic(saves_root / "config.json",
                            json::dump(root, 2));
}

std::string now_iso8601() {
    const std::time_t now = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
    return buffer;
}

} // namespace gf::game
