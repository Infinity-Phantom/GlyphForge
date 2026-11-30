// GlyphForge - persistent player profile, derived stats, skill tree,
// achievements and progression helpers.
//
// This module deliberately depends only on the content model (content.hpp) and
// the JSON library (core/json.hpp). It does not use content.cpp/Package, so it
// can be built and tested without a loaded scenario package.
#include "profile.hpp"

#include "core/lang.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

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

// ---------------------------------------------------------------------------
// Small lookup helpers over Manifest's plain vectors (Package::find_* needs a
// loaded package and lives in content.cpp, which this module does not link).
// ---------------------------------------------------------------------------

const ItemDef* find_item(const Manifest& manifest, std::string_view id) {
    for (const ItemDef& item : manifest.items) {
        if (std::string_view(item.id) == id) {
            return &item;
        }
    }
    return nullptr;
}

const SkillDef* find_skill(const Manifest& manifest, std::string_view id) {
    for (const SkillDef& skill : manifest.skills) {
        if (std::string_view(skill.id) == id) {
            return &skill;
        }
    }
    return nullptr;
}

const AchievementDef* find_achievement_def(const Manifest& manifest,
                                           std::string_view id) {
    for (const AchievementDef& achievement : manifest.achievements) {
        if (std::string_view(achievement.id) == id) {
            return &achievement;
        }
    }
    return nullptr;
}

bool is_equipment(const ItemDef& item) {
    switch (item.kind) {
    case ItemKind::Weapon:
    case ItemKind::Armor:
    case ItemKind::Accessory:
        return true;
    case ItemKind::Heal:
    case ItemKind::Mana:
    case ItemKind::Key:
        return false;
    }
    return false;
}

// Builtin "Wanderer" class used when no (valid) class is configured. Its stat
// defaults already match ClassDef's defaults.
const ClassDef& wanderer_class() {
    static const ClassDef builtin = [] {
        ClassDef value;
        value.id = "wanderer";
        value.name = "Wanderer";
        return value;
    }();
    return builtin;
}

int clamp_stat(long long value, int minimum) {
    const long long floor = std::max<long long>(minimum, 0);
    const long long ceiling = std::numeric_limits<int>::max();
    return static_cast<int>(std::clamp(value, floor, ceiling));
}

// ---------------------------------------------------------------------------
// ProfileStore JSON I/O
// ---------------------------------------------------------------------------

std::int64_t read_non_negative_int64(const json::Value& root,
                                     std::string_view key) {
    const json::Value* value = root.find(key);
    if (value == nullptr || !value->is_number()) {
        return 0;
    }
    const std::int64_t number = value->as_int(0);
    return number > 0 ? number : 0;
}

int read_non_negative_int(const json::Value& root, std::string_view key) {
    const std::int64_t number = read_non_negative_int64(root, key);
    if (number > std::numeric_limits<int>::max()) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(number);
}

// Write via a sibling temp file and replace the destination atomically, so a
// crash or full disk can never leave a half-written profile behind.
std::expected<void, std::string> write_profile_atomic(
    const std::filesystem::path& path, std::string_view content) {
    std::error_code error;
    const std::filesystem::path directory = path.parent_path();
    if (!directory.empty()) {
        std::filesystem::create_directories(directory, error);
        if (error) {
            return std::unexpected(std::format("cannot create directory {}: {}",
                                               directory.string(),
                                               error.message()));
        }
    }
    const std::filesystem::path temporary =
        std::filesystem::path(path.string() + ".tmp");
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
            error.clear();
            std::filesystem::remove(temporary, error);
            return std::unexpected(
                std::format("failed writing {}", temporary.string()));
        }
    }
    error.clear();
#ifdef _WIN32
    // Atomic replace, flushed through; never leaves the destination missing.
    const BOOL replaced = MoveFileExW(
        temporary.wstring().c_str(), path.wstring().c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!replaced) {
        const unsigned long code = GetLastError();
        error.clear();
        std::filesystem::remove(temporary, error);
        return std::unexpected(
            std::format("cannot replace {}: Windows error {}", path.string(),
                        code));
    }
#else
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return std::unexpected(std::format("cannot replace {}: {}",
                                           path.string(), error.message()));
    }
#endif
    return {};
}

} // namespace

// ---------------------------------------------------------------------------
// ProfileStore
// ---------------------------------------------------------------------------

ProfileStore::ProfileStore(std::filesystem::path saves_root,
                           std::string game_id) {
    // game_id is validated as a slug by the package loader; fall back to a
    // stable name so an empty id cannot produce a hidden ".json" file.
    std::string id =
        game_id.empty() ? std::string("unknown") : std::move(game_id);
    path_ = std::move(saves_root) / "profiles" / (id + ".json");
}

ProfileData ProfileStore::load() const {
    // Missing, unreadable or malformed files all yield a fresh profile.
    const std::expected<json::Value, json::Error> parsed =
        json::parse_file(path_);
    if (!parsed || !parsed->is_object()) {
        return ProfileData{};
    }
    const json::Value& root = *parsed;
    ProfileData data;
    data.playthroughs = read_non_negative_int(root, "playthroughs");
    data.total_playtime_ms = read_non_negative_int64(root, "total_playtime_ms");
    data.steps = read_non_negative_int(root, "steps");
    data.battles_won = read_non_negative_int(root, "battles_won");
    data.battles_lost = read_non_negative_int(root, "battles_lost");
    data.battles_fled = read_non_negative_int(root, "battles_fled");
    data.items_used = read_non_negative_int(root, "items_used");
    data.deaths = read_non_negative_int(root, "deaths");
    if (const json::Value* achievements = root.find("achievements");
        achievements != nullptr && achievements->is_array()) {
        for (const json::Value& entry : achievements->array_items()) {
            if (!entry.is_string()) {
                continue; // tolerate junk entries instead of losing the file
            }
            std::string id(entry.as_string());
            if (!id.empty()) {
                data.achievements.insert(std::move(id));
            }
        }
    }
    return data;
}

std::expected<void, std::string> ProfileStore::save(
    const ProfileData& data) const {
    json::Value root = json::Value::make_object();
    root.set("playthroughs", json::Value::make_number(data.playthroughs));
    root.set("total_playtime_ms",
             json::Value::make_number(data.total_playtime_ms));
    root.set("steps", json::Value::make_number(data.steps));
    root.set("battles_won", json::Value::make_number(data.battles_won));
    root.set("battles_lost", json::Value::make_number(data.battles_lost));
    root.set("battles_fled", json::Value::make_number(data.battles_fled));
    root.set("items_used", json::Value::make_number(data.items_used));
    root.set("deaths", json::Value::make_number(data.deaths));
    json::Value achievements = json::Value::make_array();
    for (const std::string& id : data.achievements) {
        achievements.push(json::Value::make_string(id));
    }
    root.set("achievements", std::move(achievements));
    return write_profile_atomic(path_, json::dump(root, 2));
}

// ---------------------------------------------------------------------------
// Derived stats
// ---------------------------------------------------------------------------

DerivedStats derive_player_stats(const Manifest& manifest,
                                 const PlayerDef& player,
                                 const ProgressionState& progression,
                                 int level) {
    const int effective_level = std::max(1, level);
    const long long growth_steps = effective_level - 1;

    // Live progression class wins over the manifest's starting class.
    const std::string_view class_id =
        !progression.class_id.empty() ? std::string_view(progression.class_id)
                                      : std::string_view(player.class_id);
    const ClassDef* found = find_effective_class(manifest, class_id);
    const ClassDef& cls = found != nullptr ? *found : wanderer_class();

    long long hp = static_cast<long long>(player.hp) + cls.bonus_hp +
                   growth_steps * cls.growth_hp;
    long long mp = static_cast<long long>(player.mp) + cls.bonus_mp +
                   growth_steps * cls.growth_mp;
    long long atk = static_cast<long long>(player.atk) + cls.bonus_atk +
                    growth_steps * cls.growth_atk;
    long long def = static_cast<long long>(player.def) + cls.bonus_def +
                    growth_steps * cls.growth_def;
    long long speed = static_cast<long long>(player.speed) + cls.bonus_speed +
                      growth_steps * cls.growth_speed;

    // Equipment stat bonuses (count each item once even if a corrupt save put
    // the same item id in several slots).
    std::set<std::string, std::less<>> counted_items;
    for (const auto& [slot, item_id] : progression.equipment) {
        (void)slot;
        const ItemDef* item = find_item(manifest, item_id);
        if (item == nullptr || !is_equipment(*item)) {
            continue;
        }
        if (!counted_items.insert(item->id).second) {
            continue;
        }
        hp += item->bonus_hp;
        mp += item->bonus_mp;
        atk += item->bonus_atk;
        def += item->bonus_def;
        speed += item->bonus_speed;
    }

    // Bonuses from learned passive skills.
    for (const std::string& skill_id : progression.learned_skills) {
        const SkillDef* skill = find_skill(manifest, skill_id);
        if (skill == nullptr || skill->kind != SkillDef::Kind::Passive) {
            continue;
        }
        hp += skill->bonus_hp;
        mp += skill->bonus_mp;
        atk += skill->bonus_atk;
        def += skill->bonus_def;
        speed += skill->bonus_speed;
    }

    DerivedStats stats;
    stats.max_hp = clamp_stat(hp, 1);
    stats.max_mp = clamp_stat(mp, 0);
    stats.atk = clamp_stat(atk, 0);
    stats.def = clamp_stat(def, 0);
    stats.speed = clamp_stat(speed, 0);
    stats.move = clamp_stat(cls.move, 0);
    stats.range = clamp_stat(cls.range, 1);
    return stats;
}

DerivedStats derive_actor_stats(const Manifest& manifest,
                                const ActorDef& actor, int level) {
    const int effective_level = std::max(1, level);
    const long long growth_steps = effective_level - 1;
    const ClassDef* found =
        find_effective_class(manifest, actor.class_id);
    const ClassDef& cls = found != nullptr ? *found : wanderer_class();

    DerivedStats stats;
    stats.max_hp = clamp_stat(static_cast<long long>(actor.hp) + cls.bonus_hp +
                                  growth_steps * cls.growth_hp,
                              1);
    stats.max_mp = clamp_stat(static_cast<long long>(actor.mp) + cls.bonus_mp +
                                  growth_steps * cls.growth_mp,
                              0);
    stats.atk = clamp_stat(static_cast<long long>(actor.atk) + cls.bonus_atk +
                               growth_steps * cls.growth_atk,
                           0);
    stats.def = clamp_stat(static_cast<long long>(actor.def) + cls.bonus_def +
                               growth_steps * cls.growth_def,
                           0);
    stats.speed = clamp_stat(static_cast<long long>(actor.speed) +
                                 cls.bonus_speed +
                                 growth_steps * cls.growth_speed,
                             0);
    stats.move = clamp_stat(cls.move, 0);
    stats.range = clamp_stat(cls.range, 1);
    return stats;
}

// ---------------------------------------------------------------------------
// Classes
// ---------------------------------------------------------------------------

const ClassDef* find_effective_class(const Manifest& manifest,
                                     std::string_view class_id) {
    if (class_id.empty()) {
        return nullptr; // builtin wanderer defaults
    }
    for (const ClassDef& cls : manifest.classes) {
        if (std::string_view(cls.id) == class_id) {
            return &cls;
        }
    }
    return nullptr;
}

std::string class_display_name(const Manifest& manifest,
                               std::string_view class_id) {
    const ClassDef* cls = find_effective_class(manifest, class_id);
    if (cls != nullptr && !cls->name.empty()) {
        return cls->name;
    }
    return "Wanderer";
}

// ---------------------------------------------------------------------------
// Skill tree
// ---------------------------------------------------------------------------

bool can_learn_skill(const Manifest& manifest, const ProgressionState& state,
                     std::string_view skill_id, int player_level,
                     std::string* reason) {
    if (reason != nullptr) {
        reason->clear();
    }
    const auto explain = [reason](std::string message) {
        if (reason != nullptr) {
            *reason = std::move(message);
        }
        return false;
    };

    const SkillDef* skill = find_skill(manifest, skill_id);
    if (skill == nullptr) {
        return explain(
            std::format("unknown skill '{}'", skill_id));
    }
    if (state.learned_skills.contains(skill_id)) {
        return explain(gf::trf("profile.already_learned", skill_id));
    }
    for (const std::string& required : skill->prerequisites) {
        if (!state.learned_skills.contains(required)) {
            return explain(std::format(
                "skill '{}' requires '{}' to be learned first", skill_id,
                required));
        }
    }
    const int required_level = std::max(1, skill->level);
    if (player_level < required_level) {
        return explain(std::format(
            "skill '{}' requires level {} (player is level {})", skill_id,
            required_level, player_level));
    }
    const int cost = std::max(0, skill->cost);
    if (state.skill_points < cost) {
        return explain(std::format(
            "skill '{}' costs {} skill point(s) but only {} available",
            skill_id, cost, state.skill_points));
    }
    return true;
}

bool learn_skill(const Manifest& manifest, ProgressionState& state,
                 std::string_view skill_id, int player_level,
                 std::string* error) {
    if (!can_learn_skill(manifest, state, skill_id, player_level, error)) {
        return false;
    }
    const SkillDef* skill = find_skill(manifest, skill_id);
    // can_learn_skill() guarantees this, but stay defensive.
    if (skill == nullptr) {
        if (error != nullptr) {
            *error = gf::trf("profile.unknown_skill", skill_id);
        }
        return false;
    }
    state.skill_points -= std::max(0, skill->cost);
    state.learned_skills.insert(std::string(skill_id));
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

std::vector<const SkillDef*> equipment_skills(const Manifest& manifest,
                                              const ProgressionState& state) {
    std::vector<const SkillDef*> result;
    std::set<std::string_view, std::less<>> seen_skills;
    std::set<std::string, std::less<>> counted_items;
    // ProgressionState::equipment is a std::map, so iteration (and therefore
    // the resulting order) is stable by slot key.
    for (const auto& [slot, item_id] : state.equipment) {
        (void)slot;
        const ItemDef* item = find_item(manifest, item_id);
        if (item == nullptr || !is_equipment(*item)) {
            continue;
        }
        if (!counted_items.insert(item->id).second) {
            continue;
        }
        for (const std::string& skill_id : item->skills) {
            const SkillDef* skill = find_skill(manifest, skill_id);
            if (skill == nullptr) {
                continue; // stale/unknown ids are ignored rather than fatal
            }
            if (!seen_skills.insert(std::string_view(skill->id)).second) {
                continue;
            }
            result.push_back(skill);
        }
    }
    return result;
}

std::vector<const SkillDef*> known_skills(const Manifest& manifest,
                                          const ProgressionState& state) {
    std::vector<const SkillDef*> result;
    std::set<std::string_view, std::less<>> seen_skills;
    const auto add = [&result, &seen_skills](const SkillDef* skill) {
        if (skill == nullptr) {
            return;
        }
        if (!seen_skills.insert(std::string_view(skill->id)).second) {
            return;
        }
        result.push_back(skill);
    };
    // Learned skills first (std::set => lexicographic, stable), then the
    // equipment-granted extras that are not already known.
    for (const std::string& skill_id : state.learned_skills) {
        add(find_skill(manifest, skill_id));
    }
    for (const SkillDef* skill : equipment_skills(manifest, state)) {
        add(skill);
    }
    return result;
}

// ---------------------------------------------------------------------------
// Achievements
// ---------------------------------------------------------------------------

bool unlock_achievement(const Manifest& manifest, ProfileData& profile,
                        std::string_view achievement_id, std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    const auto fail_with = [error](std::string message) {
        if (error != nullptr) {
            *error = std::move(message);
        }
        return false;
    };

    if (achievement_id.empty()) {
        return fail_with("achievement id is empty");
    }
    const AchievementDef* achievement =
        find_achievement_def(manifest, achievement_id);
    if (achievement == nullptr) {
        return fail_with(
            std::format("unknown achievement '{}'", achievement_id));
    }
    if (profile.achievements.contains(achievement_id)) {
        return true; // idempotent: scripts may fire the same unlock twice
    }
    if (!achievement->parent.empty()) {
        const AchievementDef* parent =
            find_achievement_def(manifest, achievement->parent);
        if (parent == nullptr) {
            return fail_with(gf::trf("profile.achievement_unknown_parent",
                                     achievement_id,
                                     achievement->parent));
        }
        if (!profile.achievements.contains(parent->id)) {
            return fail_with(gf::trf("profile.achievement_parent_locked",
                                     achievement_id, parent->id));
        }
    }
    profile.achievements.insert(std::string(achievement_id));
    return true;
}

std::vector<const AchievementDef*> achievement_roots(
    const Manifest& manifest) {
    std::vector<const AchievementDef*> result;
    for (const AchievementDef& achievement : manifest.achievements) {
        if (achievement.parent.empty()) {
            result.push_back(&achievement);
        }
    }
    return result;
}

std::vector<const AchievementDef*> achievement_children(
    const Manifest& manifest, std::string_view parent) {
    std::vector<const AchievementDef*> result;
    for (const AchievementDef& achievement : manifest.achievements) {
        if (std::string_view(achievement.parent) == parent) {
            result.push_back(&achievement);
        }
    }
    return result;
}

bool achievement_unlocked(const ProfileData& profile, std::string_view id) {
    return profile.achievements.contains(id);
}

} // namespace gf::game
