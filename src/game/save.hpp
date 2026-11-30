// GlyphForge - save slots and player configuration.
#pragma once

#include "core/json.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace gf::game {

struct SaveSlotInfo {
    int slot = 1;
    bool exists = false;
    std::string saved_at;
    std::string location;
    int level = 1;
    std::int64_t playtime_ms = 0;
};

struct AppConfig {
    std::string theme = "dark";
    std::string language = "en";
    // True when a stored player preference exists (saves/config.json with a
    // valid theme). A scenario's own default theme applies otherwise.
    bool has_theme = false;
    bool has_language = false;
};

// Manages saves/<game-id>/slot1..3.json plus meta.json (latest slot).
class SaveStore {
public:
    SaveStore(std::filesystem::path saves_root, std::string game_id);

    const std::filesystem::path& directory() const { return directory_; }

    std::vector<SaveSlotInfo> slots() const;
    int latest_slot() const;
    bool any_save() const;

    std::expected<void, std::string> save(int slot,
                                          const json::Value& payload);
    std::expected<json::Value, std::string> load(int slot) const;

private:
    std::filesystem::path directory_;
    std::string game_id_;
};

// saves/config.json - global player preferences.
AppConfig load_config(const std::filesystem::path& saves_root);
void save_config(const std::filesystem::path& saves_root, const AppConfig& config);

// "2026-11-29T12:34:56Z" (UTC).
std::string now_iso8601();

} // namespace gf::game
