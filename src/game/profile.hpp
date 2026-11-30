// GlyphForge - persistent player profile, stats, achievements and progression.
#pragma once

#include "content.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gf::game {

// Persistent per-scenario profile (lives outside saves, survives New Game).
struct ProfileData {
    int playthroughs = 0;
    std::int64_t total_playtime_ms = 0;
    int steps = 0;
    int battles_won = 0;
    int battles_lost = 0;
    int battles_fled = 0;
    int items_used = 0;
    int deaths = 0;
    std::set<std::string, std::less<>> achievements;
};

class ProfileStore {
public:
    ProfileStore(std::filesystem::path saves_root, std::string game_id);

    const std::filesystem::path& path() const { return path_; }
    ProfileData load() const;
    std::expected<void, std::string> save(const ProfileData& data) const;

private:
    std::filesystem::path path_;
};

// Persistent progression state (part of a save file).
struct ProgressionState {
    std::string class_id;
    int skill_points = 0;
    std::set<std::string, std::less<>> learned_skills;
    std::map<std::string, std::string, std::less<>> equipment; // slot -> item id
};

struct DerivedStats {
    int max_hp = 1;
    int max_mp = 0;
    int atk = 0;
    int def = 0;
    int speed = 5;
    int move = 3;
    int range = 1;
};

// Base player stats + class bonuses + per-level growth (level-1 steps) +
// equipment stat bonuses (ProgressionState::equipment) + bonuses from learned
// passive skills. The effective class id is ProgressionState::class_id when
// non-empty, else PlayerDef::class_id; an empty/unknown class falls back to the
// builtin "Wanderer" defaults (no bonuses, growth 8/4/2/1, move 3, range 1).
// Only ItemDef stat bonuses apply from equipment (skills granted by equipment
// are listed by equipment_skills but their passive bonuses do not stack).
// Clamps: max_hp >= 1, max_mp/atk/def/speed/move >= 0, range >= 1.
DerivedStats derive_player_stats(const Manifest& manifest,
                                 const PlayerDef& player,
                                 const ProgressionState& progression,
                                 int level);
// Actor base stats + class bonuses/growth; same fallbacks and clamps as above.
DerivedStats derive_actor_stats(const Manifest& manifest,
                                const ActorDef& actor, int level);

// Look up a class definition by id. Returns nullptr for an empty id (builtin
// wanderer) or an unknown id.
const ClassDef* find_effective_class(const Manifest& manifest,
                                     std::string_view class_id);
// Human-readable class name, falling back to "Wanderer".
std::string class_display_name(const Manifest& manifest, std::string_view class_id);

// Skill-tree helpers. `player_level` is the current player level, checked
// against SkillDef::level (values below 1 are treated as level 1). Skills have
// no class restriction in the data model (classes only contribute starting
// skills through ClassDef::skills); the session seeds those into
// ProgressionState::learned_skills when a class is chosen. `reason`/`error`
// receive a human-readable message on failure and are cleared on success; they
// may be null.
bool can_learn_skill(const Manifest& manifest, const ProgressionState& state,
                     std::string_view skill_id, int player_level,
                     std::string* reason = nullptr);
bool learn_skill(const Manifest& manifest, ProgressionState& state,
                 std::string_view skill_id, int player_level,
                 std::string* error = nullptr);
// Skills known to the player: learned skills (ProgressionState::learned_skills
// order) followed by skills granted by equipped items (slot-key then item-skill
// order), de-duplicated; ids missing from the manifest are skipped.
std::vector<const SkillDef*> known_skills(const Manifest& manifest,
                                          const ProgressionState& state);
// Only the skills granted by equipped weapon/armor/accessory items, in stable
// slot-key/item-skill order, de-duplicated.
std::vector<const SkillDef*> equipment_skills(const Manifest& manifest,
                                              const ProgressionState& state);

// Achievement tree helpers. `unlock_achievement` is idempotent (an already
// unlocked achievement succeeds), but still validates that the achievement
// exists. A non-empty parent must exist and already be unlocked. `error`
// receives a message on failure and is cleared on success; it may be null.
bool unlock_achievement(const Manifest& manifest, ProfileData& profile,
                        std::string_view achievement_id,
                        std::string* error = nullptr);
// Achievements without a parent, in manifest order.
std::vector<const AchievementDef*> achievement_roots(const Manifest& manifest);
// Direct children of `parent` in manifest order; an empty `parent` yields the
// roots (consistent with treating "" as the tree's pseudo-root).
std::vector<const AchievementDef*> achievement_children(const Manifest& manifest,
                                                        std::string_view parent);
bool achievement_unlocked(const ProfileData& profile, std::string_view id);

} // namespace gf::game
