// GlyphForge 1.1 - session: inventory, equipment, progression and battle glue.
#include "session.hpp"

#include "battle.hpp"
#include "content.hpp"
#include "profile.hpp"

#include "core/lang.hpp"

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game {
namespace {

const SkillDef* find_skill(const Manifest& manifest, std::string_view id) {
    for (const auto& skill : manifest.skills) {
        if (skill.id == id) {
            return &skill;
        }
    }
    return nullptr;
}

std::vector<const SkillDef*> active_skills(
    const std::vector<const SkillDef*>& skills) {
    std::vector<const SkillDef*> result;
    for (const SkillDef* skill : skills) {
        if (skill && skill->kind == SkillDef::Kind::Active) {
            result.push_back(skill);
        }
    }
    return result;
}

std::vector<const SkillDef*> actor_skills(const Manifest& manifest,
                                          const ActorDef& actor) {
    std::vector<const SkillDef*> result;
    std::set<std::string, std::less<>> seen;
    auto add = [&](std::string_view id) {
        if (const SkillDef* skill = find_skill(manifest, id)) {
            if (seen.insert(skill->id).second) {
                result.push_back(skill);
            }
        }
    };
    for (const auto& skill : actor.skills) {
        add(skill);
    }
    if (const ClassDef* cls = find_effective_class(manifest, actor.class_id)) {
        for (const auto& skill : cls->skills) {
            add(skill);
        }
    }
    return active_skills(result);
}

int player_move(const Manifest& manifest, const ProgressionState& progression) {
    if (const ClassDef* cls =
            find_effective_class(manifest, progression.class_id)) {
        return std::max(1, cls->move);
    }
    return 3;
}

int player_range(const Manifest& manifest,
                 const ProgressionState& progression) {
    if (const ClassDef* cls =
            find_effective_class(manifest, progression.class_id)) {
        return std::max(1, cls->range);
    }
    return 1;
}

std::string class_color(const Manifest& manifest,
                        const ProgressionState& progression) {
    if (const ClassDef* cls =
            find_effective_class(manifest, progression.class_id)) {
        return cls->color;
    }
    return {};
}

} // namespace

// ---------------------------------------------------------------------------
// Inventory / equipment
// ---------------------------------------------------------------------------

int Session::inventory_count(std::string_view item_id) const {
    const auto found = inventory_.find(item_id);
    return found == inventory_.end() ? 0 : found->second;
}

std::vector<std::pair<const ItemDef*, int>> Session::inventory_list() const {
    std::vector<std::pair<const ItemDef*, int>> result;
    for (const auto& item : package_->manifest().items) {
        const auto found = inventory_.find(item.id);
        if (found != inventory_.end() && found->second > 0) {
            result.emplace_back(&item, found->second);
        }
    }
    return result;
}

bool Session::use_consumable(const ItemDef& item) {
    if (!item.consumable()) {
        return false;
    }
    if (inventory_count(item.id) < 1) {
        return false;
    }
    if (item.kind == ItemKind::Heal) {
        player_.hp = std::clamp(player_.hp + item.amount, 0, player_.max_hp);
        remove_item(item.id, 1);
        ++profile_.items_used;
        push_toast(gf::trf("toast.used_heal", item.name, item.amount));
        return true;
    }
    player_.mp = std::clamp(player_.mp + item.amount, 0, player_.max_mp);
    remove_item(item.id, 1);
    ++profile_.items_used;
    push_toast(gf::trf("toast.used_mana", item.name, item.amount));
    return true;
}

bool Session::equip_item(std::string_view item_id, std::string* error) {
    const ItemDef* item = package_->find_item(item_id);
    if (!item) {
        if (error) {
            *error = gf::trf("error.unknown_item", item_id);
        }
        return false;
    }
    if (!item->is_equipment()) {
        if (error) {
            *error = gf::trf("error.not_equipment", item->name);
        }
        return false;
    }
    if (inventory_count(item->id) < 1) {
        if (error) {
            *error = gf::trf("error.item_not_owned", item->name);
        }
        return false;
    }
    const auto slot = item->slot();
    if (!slot) {
        return false;
    }
    progression_.equipment[std::string(equip_slot_name(*slot))] = item->id;
    recalc_player_stats(false);
    push_toast(gf::trf("toast.equipped", item->name));
    return true;
}

bool Session::unequip_slot(EquipSlot slot, std::string* error) {
    const std::string key(equip_slot_name(slot));
    const auto found = progression_.equipment.find(key);
    if (found == progression_.equipment.end()) {
        if (error) {
            *error = gf::trf("error.no_slot_equipped", key);
        }
        return false;
    }
    const std::string item_id = found->second;
    progression_.equipment.erase(found);
    recalc_player_stats(false);
    if (const ItemDef* item = package_->find_item(item_id)) {
        push_toast(gf::trf("toast.unequipped", item->name));
    }
    return true;
}

void Session::recalc_player_stats(bool heal_to_full) {
    const auto& manifest = package_->manifest();
    const DerivedStats stats =
        derive_player_stats(manifest, manifest.player, progression_,
                            player_.level);
    player_.max_hp = stats.max_hp;
    player_.max_mp = stats.max_mp;
    player_.atk = stats.atk;
    player_.def = stats.def;
    player_.speed = stats.speed;
    if (heal_to_full) {
        player_.hp = player_.max_hp;
        player_.mp = player_.max_mp;
    } else {
        player_.hp = std::clamp(player_.hp, 0, player_.max_hp);
        player_.mp = std::clamp(player_.mp, 0, player_.max_mp);
    }
}

void Session::gain_xp(int amount) {
    if (amount <= 0) {
        return;
    }
    player_.xp += amount;
    bool leveled = false;
    while (player_.xp >= player_.level * 20 && player_.level < 99) {
        player_.xp -= player_.level * 20;
        ++player_.level;
        ++progression_.skill_points;
        leveled = true;
    }
    if (leveled) {
        recalc_player_stats(true);
        push_toast(
            gf::trf("toast.level_up", player_.level));
    }
}

std::vector<const SkillDef*> Session::battle_skills() const {
    return active_skills(known_skills(package_->manifest(), progression_));
}

void Session::start_new_game_with_class(std::string_view class_id) {
    reset_world();
    progression_ = ProgressionState{};
    std::string chosen(class_id);
    if (!chosen.empty() && !package_->find_class(chosen)) {
        chosen.clear();
    }
    if (chosen.empty() && !package_->manifest().classes.empty()) {
        chosen = package_->manifest().classes.front().id;
    }
    progression_.class_id = chosen;
    progression_.skill_points = package_->manifest().player.skill_points;
    if (const ClassDef* cls = package_->find_class(chosen)) {
        for (const auto& skill : cls->skills) {
            progression_.learned_skills.insert(skill);
        }
    }
    for (const auto& skill : package_->manifest().player.skills) {
        progression_.learned_skills.insert(skill);
    }
    for (const auto& [slot, item_id] :
         package_->manifest().player.starting_equipment) {
        progression_.equipment[slot] = item_id;
        if (inventory_count(item_id) == 0) {
            add_item(item_id, 1);
        }
    }
    recalc_player_stats(true);
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    ++profile_.playthroughs;
    save_profile();
    fire_on_enter();
}

// ---------------------------------------------------------------------------
// Battle setup and completion
// ---------------------------------------------------------------------------

BattleSetup Session::build_battle_setup(
    std::string_view enemy_or_encounter, std::string* error) {
    BattleSetup setup;
    const auto& manifest = package_->manifest();
    setup.seed = config_.seed != 0 ? config_.seed
                                   : static_cast<std::uint32_t>(rng_());
    setup.can_flee = true;
    setup.escape_distance = 7;
    setup.width = 14;
    setup.height = 8;
    setup.title = std::string(enemy_or_encounter);

    BattleUnitSpec player_spec;
    player_spec.name = player_.name;
    player_spec.glyph = player_.glyph;
    player_spec.color = class_color(manifest, progression_);
    player_spec.party = true;
    player_spec.player_controlled = true;
    player_spec.level = player_.level;
    player_spec.max_hp = player_.max_hp;
    player_spec.max_mp = player_.max_mp;
    player_spec.atk = player_.atk;
    player_spec.def = player_.def;
    player_spec.speed = player_.speed;
    player_spec.move = player_move(manifest, progression_);
    player_spec.range = player_range(manifest, progression_);
    player_spec.skills = battle_skills();
    setup.units.push_back(std::move(player_spec));

    for (const auto& actor_id : party_actor_ids_) {
        const ActorDef* actor = package_->find_actor(actor_id);
        if (!actor) {
            continue;
        }
        const DerivedStats stats = derive_actor_stats(manifest, *actor,
                                                      actor->level);
        BattleUnitSpec spec;
        spec.name = actor->name;
        spec.glyph = actor->glyph;
        spec.color = actor->color;
        spec.party = true;
        spec.player_controlled = true;
        spec.level = actor->level;
        spec.max_hp = stats.max_hp;
        spec.max_mp = stats.max_mp;
        spec.atk = stats.atk;
        spec.def = stats.def;
        spec.speed = stats.speed;
        spec.move = stats.move;
        spec.range = stats.range;
        spec.skills = actor_skills(manifest, *actor);
        spec.actor = actor;
        setup.units.push_back(std::move(spec));
    }

    std::vector<std::string> enemy_ids;
    if (const EncounterDef* encounter =
            package_->find_encounter(enemy_or_encounter)) {
        enemy_ids = encounter->enemies;
        setup.can_flee = encounter->can_flee;
        setup.escape_distance = encounter->escape_distance;
        setup.title = encounter->name.empty() ? encounter->id
                                              : encounter->name;
        if (!encounter->terrain.empty()) {
            setup.terrain = encounter->terrain;
            setup.height = static_cast<int>(encounter->terrain.size());
            setup.width = static_cast<int>(encounter->terrain.front().size());
        }
        for (const auto& ally : encounter->allies) {
            const ActorDef* actor = package_->find_actor(ally);
            if (!actor) {
                continue;
            }
            const DerivedStats stats = derive_actor_stats(manifest, *actor,
                                                          actor->level);
            BattleUnitSpec spec;
            spec.name = actor->name;
            spec.glyph = actor->glyph;
            spec.color = actor->color;
            spec.party = true;
            spec.player_controlled = true;
            spec.level = actor->level;
            spec.max_hp = stats.max_hp;
            spec.max_mp = stats.max_mp;
            spec.atk = stats.atk;
            spec.def = stats.def;
            spec.speed = stats.speed;
            spec.move = stats.move;
            spec.range = stats.range;
            spec.skills = actor_skills(manifest, *actor);
            spec.actor = actor;
            setup.units.push_back(std::move(spec));
        }
    } else if (const EnemyDef* enemy =
                   package_->find_enemy(enemy_or_encounter)) {
        enemy_ids.push_back(enemy->id);
        setup.title = enemy->name;
    } else {
        if (error) {
            *error =
                gf::trf("error.unknown_enemy_encounter", enemy_or_encounter);
        }
        return setup;
    }

    for (const auto& enemy_id : enemy_ids) {
        const EnemyDef* enemy = package_->find_enemy(enemy_id);
        if (!enemy) {
            continue;
        }
        BattleUnitSpec spec;
        spec.name = enemy->name;
        spec.glyph = enemy->glyph;
        spec.color = enemy->color;
        spec.party = false;
        spec.player_controlled = false;
        spec.level = 1;
        spec.max_hp = enemy->hp;
        spec.max_mp = enemy->mp;
        spec.atk = enemy->atk;
        spec.def = enemy->def;
        spec.speed = enemy->speed;
        spec.move = enemy->move;
        spec.range = enemy->range;
        for (const auto& skill_id : enemy->skills) {
            if (const SkillDef* skill = package_->find_skill(skill_id)) {
                spec.skills.push_back(skill);
            }
        }
        spec.enemy = enemy;
        setup.units.push_back(std::move(spec));
    }

    setup.list_items = [this]() {
        std::vector<std::pair<const ItemDef*, int>> result;
        for (const auto& [item, count] : inventory_list()) {
            if (item->consumable()) {
                result.emplace_back(item, count);
            }
        }
        return result;
    };
    setup.use_item = [this](const ItemDef& item) {
        return use_consumable(item);
    };
    return setup;
}

void Session::start_battle(std::string_view enemy_or_encounter) {
    std::string error;
    BattleSetup setup = build_battle_setup(enemy_or_encounter, &error);
    if (!error.empty()) {
        runtime_error(error);
        return;
    }
    auto created = TacticalBattle::create(std::move(setup));
    if (!created) {
        runtime_error(created.error());
        return;
    }
    battle_ = std::make_unique<TacticalBattle>(std::move(*created));
    music_before_battle_ = current_music_;
    if (const EncounterDef* encounter =
            package_->find_encounter(enemy_or_encounter);
        encounter && !encounter->music.empty()) {
        queue_music(encounter->music);
    } else if (package_->find_music("battle") &&
               package_->music_data("battle")) {
        queue_music("battle");
    }
    state_ = SessionState::Battle;
    script_yielded_ = true;
}

void Session::battle_rewards() {
    if (!battle_) {
        return;
    }
    int xp = 0;
    int gold = 0;
    std::vector<const ItemDef*> drops;
    for (const EnemyDef* enemy : battle_->defeated_enemies()) {
        if (!enemy) {
            continue;
        }
        xp += enemy->xp;
        gold += enemy->gold;
        for (const auto& drop : enemy->drops) {
            std::uniform_real_distribution<double> chance(0.0, 1.0);
            if (chance(rng_) <= drop.chance) {
                const ItemDef* item = package_->find_item(drop.item);
                if (item) {
                    drops.push_back(item);
                }
            }
        }
    }
    if (xp > 0) {
        gain_xp(xp);
        push_toast(gf::trf("toast.gained_xp", xp));
    }
    if (gold > 0) {
        player_.gold += gold;
        push_toast(gf::trf("toast.found_gold", gold));
    }
    for (const ItemDef* item : drops) {
        add_item(item->id, 1);
        push_toast(gf::trf("toast.obtained_item", item->name));
    }
}

void Session::finish_battle() {
    if (!battle_) {
        state_ = SessionState::Explore;
        return;
    }
    const std::string result = battle_->result();
    last_battle_result_ = result;
    const BattleView view = battle_->view();
    if (!view.units.empty()) {
        const BattleUnitView& player_unit = view.units.front();
        player_.hp = std::clamp(player_unit.hp, 0, player_.max_hp);
        player_.mp = std::clamp(player_unit.mp, 0, player_.max_mp);
    }
    last_battle_rounds_ = battle_->rounds();
    last_battle_damage_dealt_ = battle_->damage_dealt();
    last_battle_damage_taken_ = battle_->damage_taken();
    if (result == "win") {
        battle_rewards();
        ++profile_.battles_won;
    } else if (result == "defeat") {
        ++profile_.battles_lost;
        ++profile_.deaths;
    } else {
        ++profile_.battles_fled;
    }
    battle_.reset();
    state_ = SessionState::Explore;
    if (!music_before_battle_.empty()) {
        queue_music(music_before_battle_);
    } else if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    music_before_battle_.clear();
    save_profile();
    if (script_active_) {
        run_script();
    }
}

void Session::action_battle(Action action) {
    if (!battle_) {
        state_ = SessionState::Explore;
        return;
    }
    battle_->handle(action);
    if (battle_->finished()) {
        finish_battle();
    }
}

// ---------------------------------------------------------------------------
// Inventory / skill / achievement / stats screens
// ---------------------------------------------------------------------------

void Session::action_inventory(Action action) {
    const auto items = inventory_list();
    const int count = static_cast<int>(items.size());
    inventory_index_ = std::clamp(inventory_index_, 0, std::max(count - 1, 0));
    switch (action) {
    case Action::Up:
        inventory_index_ =
            (inventory_index_ - 1 + std::max(count, 1)) % std::max(count, 1);
        break;
    case Action::Down:
        inventory_index_ =
            (inventory_index_ + 1) % std::max(count, 1);
        break;
    case Action::Confirm:
        if (count > 0) {
            const ItemDef& item =
                *items[static_cast<std::size_t>(inventory_index_)].first;
            if (item.consumable()) {
                use_consumable(item);
            } else if (item.is_equipment()) {
                std::string error;
                const auto slot = item.slot();
                const bool is_equipped =
                    slot && progression_.equipment.find(
                                std::string(equip_slot_name(*slot))) !=
                                progression_.equipment.end() &&
                    progression_.equipment.at(
                        std::string(equip_slot_name(*slot))) == item.id;
                if (is_equipped) {
                    unequip_slot(*slot, &error);
                } else {
                    equip_item(item.id, &error);
                }
                if (!error.empty()) {
                    push_toast(error);
                }
            } else {
                push_toast(gf::tr("toast.item_cannot_use"));
            }
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                     : SessionState::Explore;
        break;
    default:
        break;
    }
}

void Session::action_skills(Action action) {
    const auto& skills = package_->manifest().skills;
    const int count = static_cast<int>(skills.size());
    if (count == 0) {
        if (action == Action::Menu || action == Action::Cancel) {
            state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                         : SessionState::Explore;
        }
        return;
    }
    skills_index_ = std::clamp(skills_index_, 0, count - 1);
    switch (action) {
    case Action::Up:
        skills_index_ = (skills_index_ - 1 + count) % count;
        break;
    case Action::Down:
        skills_index_ = (skills_index_ + 1) % count;
        break;
    case Action::PageUp:
        skills_index_ = std::max(0, skills_index_ - 8);
        break;
    case Action::PageDown:
        skills_index_ = std::min(count - 1, skills_index_ + 8);
        break;
    case Action::Confirm: {
        const SkillDef& skill = skills[static_cast<std::size_t>(skills_index_)];
        std::string reason;
        if (can_learn_skill(package_->manifest(), progression_, skill.id,
                            player_.level, &reason)) {
            if (learn_skill(package_->manifest(), progression_, skill.id,
                            player_.level, &reason)) {
                recalc_player_stats(false);
                push_toast(gf::trf("toast.learned", skill.name));
            }
        }
        if (!reason.empty()) {
            push_toast(reason);
        }
        break;
    }
    case Action::Menu:
    case Action::Cancel:
        state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                     : SessionState::Explore;
        break;
    default:
        break;
    }
}

void Session::action_achievements(Action action) {
    switch (action) {
    case Action::Up:
        achievements_scroll_ = std::max(0, achievements_scroll_ - 1);
        break;
    case Action::Down:
        ++achievements_scroll_;
        break;
    case Action::PageUp:
        achievements_scroll_ = std::max(0, achievements_scroll_ - 8);
        break;
    case Action::PageDown:
        achievements_scroll_ += 8;
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                     : SessionState::Explore;
        break;
    default:
        break;
    }
}

void Session::action_stats(Action action) {
    if (action == Action::Menu || action == Action::Cancel) {
        state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                     : SessionState::Explore;
    }
}

void Session::action_status(Action action) {
    if (action == Action::Menu || action == Action::Cancel) {
        state_ = detail_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                     : SessionState::Explore;
    }
}

void Session::action_class_select(Action action) {
    const auto& classes = package_->manifest().classes;
    const int count = std::max(1, static_cast<int>(classes.size()));
    class_index_ = (class_index_ % count + count) % count;
    switch (action) {
    case Action::Up:
        class_index_ = (class_index_ - 1 + count) % count;
        break;
    case Action::Down:
        class_index_ = (class_index_ + 1) % count;
        break;
    case Action::Confirm: {
        std::string class_id;
        if (!classes.empty()) {
            class_id = classes[static_cast<std::size_t>(class_index_)].id;
        }
        start_new_game_with_class(class_id);
        break;
    }
    case Action::Menu:
    case Action::Cancel:
        state_ = SessionState::Title;
        break;
    default:
        break;
    }
}

} // namespace gf::game
