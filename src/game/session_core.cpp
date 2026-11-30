// GlyphForge 1.1 - session core: world, scripts, save/load, menus, mouse.
#include "session.hpp"

#include "battle.hpp"
#include "content.hpp"
#include "profile.hpp"
#include "script.hpp"

#include "core/json.hpp"
#include "core/lang.hpp"
#include "core/utf8.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <queue>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game {
namespace {

int wrap_index(int value, int count) {
    if (count <= 0) {
        return 0;
    }
    int result = value % count;
    if (result < 0) {
        result += count;
    }
    return result;
}

script::Value json_to_value(const json::Value& value) {
    if (value.is_bool()) {
        return script::Value::bool_value(value.as_bool());
    }
    if (value.is_number()) {
        return script::Value::number_value(value.as_int(0));
    }
    if (value.is_string()) {
        return script::Value::string_value(std::string(value.as_string()));
    }
    return script::Value::number_value(0);
}

json::Value value_to_json(const script::Value& value) {
    switch (value.kind) {
    case script::Value::Kind::Number:
        return json::Value::make_number(value.number);
    case script::Value::Kind::Bool:
        return json::Value::make_bool(value.boolean);
    case script::Value::Kind::String:
        return json::Value::make_string(value.text);
    }
    return json::Value::make_number(0);
}

} // namespace

// ---------------------------------------------------------------------------
// Construction / lifecycle
// ---------------------------------------------------------------------------

Session::Session(SessionConfig config)
    : config_(std::move(config)),
      package_(config_.package),
      store_(config_.saves_root, config_.package ? config_.package->game_id()
                                                : std::string()),
      profile_store_(config_.saves_root,
                     config_.package ? config_.package->game_id()
                                     : std::string()),
      theme_(config_.theme),
      rng_(config_.seed != 0 ? config_.seed : std::random_device{}()) {
    if (config_.programs) {
        programs_ = *config_.programs;
    }
    profile_ = profile_store_.load();
    refresh_slots();
    title_index_ = 0;
    reset_world();
    state_ = SessionState::Title;
    if (package_->find_music("title") && package_->music_data("title")) {
        queue_music("title");
    }
}

Session::~Session() {
    try {
        save_profile();
    } catch (...) {
        // Destructors must not throw.
    }
}

void Session::reset_world() {
    const auto& definition = package_->manifest().player;
    player_ = PlayerState{};
    player_.name = definition.name;
    player_.glyph = definition.glyph;
    player_.level = definition.level;
    player_.max_hp = definition.hp;
    player_.hp = definition.hp;
    player_.max_mp = definition.mp;
    player_.mp = definition.mp;
    player_.atk = definition.atk;
    player_.def = definition.def;
    player_.speed = definition.speed;
    player_.gold = definition.gold;
    player_.xp = definition.xp;

    progression_ = ProgressionState{};
    party_actor_ids_.clear();
    for (const auto& actor : package_->manifest().party) {
        if (package_->find_actor(actor) &&
            std::find(party_actor_ids_.begin(), party_actor_ids_.end(),
                      actor) == party_actor_ids_.end()) {
            party_actor_ids_.push_back(actor);
        }
    }
    inventory_.clear();
    for (const auto& [item, count] : definition.items) {
        inventory_[item] = std::max(0, count);
    }
    for (const auto& [slot, item_id] : definition.starting_equipment) {
        if (inventory_[item_id] <= 0) {
            inventory_[item_id] = 1;
        }
    }
    flags_.clear();
    vars_.clear();
    fired_triggers_.clear();
    frames_.clear();
    script_active_ = false;
    dialogue_ = DialogueData{};
    choice_ = ChoiceData{};
    battle_.reset();
    output_ = OutputData{};
    ending_ = EndingData{};
    wait_remaining_ms_ = 0;
    last_battle_result_.clear();
    last_battle_rounds_ = 0;
    last_battle_damage_dealt_ = 0;
    last_battle_damage_taken_ = 0;
    exec_exit_ = -1;
    fs_ok_ = false;
    playtime_ms_ = 0;
    step_counter_ = 0;
    toasts_.clear();
    music_before_battle_.clear();
    current_music_.clear();
    pending_music_.reset();
    hover_tile_.reset();
    walk_path_.clear();
    walk_timer_ms_ = 0;
    mouse_active_ = false;
    inventory_index_ = 0;
    skills_index_ = 0;
    skills_scroll_ = 0;
    achievements_scroll_ = 0;
    detail_origin_ = MenuOrigin::Pause;
    map_ = &package_->start_map();
    px_ = package_->manifest().start_x;
    py_ = package_->manifest().start_y;
    facing_ = package_->manifest().start_facing;
    recalc_player_stats(true);
    state_ = SessionState::Title;
}

void Session::new_game() {
    const auto& classes = package_->manifest().classes;
    if (classes.size() > 1) {
        class_index_ = 0;
        state_ = SessionState::ClassSelect;
        return;
    }
    start_new_game_with_class(classes.empty() ? std::string_view{}
                                              : classes.front().id);
}

bool Session::continue_latest() {
    const int slot = store_.latest_slot();
    if (slot == 0) {
        push_toast(gf::tr("toast.no_saved_game"));
        return false;
    }
    return load_game(slot);
}

void Session::tick(int elapsed_ms) {
    if (elapsed_ms < 0) {
        elapsed_ms = 0;
    }
    if (state_ != SessionState::Title) {
        playtime_ms_ += elapsed_ms;
        profile_.total_playtime_ms += elapsed_ms;
    }
    for (auto& toast : toasts_) {
        toast.remaining_ms -= elapsed_ms;
    }
    std::erase_if(toasts_, [](const Toast& toast) {
        return toast.remaining_ms <= 0;
    });
    if (state_ == SessionState::Dialogue && !config_.instant_text &&
        dialogue_.visible < static_cast<double>(dialogue_.total_chars)) {
        dialogue_.visible += static_cast<double>(elapsed_ms) * 0.06;
        if (dialogue_.visible > static_cast<double>(dialogue_.total_chars)) {
            dialogue_.visible = static_cast<double>(dialogue_.total_chars);
        }
    }
    if (state_ == SessionState::Wait && !config_.instant_text) {
        wait_remaining_ms_ -= elapsed_ms;
        if (wait_remaining_ms_ <= 0) {
            wait_remaining_ms_ = 0;
            state_ = SessionState::Explore;
            run_script();
        }
    }
    tick_auto_walk(elapsed_ms);
    if (state_ == SessionState::Battle && battle_) {
        battle_->tick(elapsed_ms);
        if (battle_->finished()) {
            finish_battle();
        }
    }
}

bool Session::consume_theme_change() {
    const bool changed = theme_changed_;
    theme_changed_ = false;
    return changed;
}

std::optional<MusicCommand> Session::take_music_command() {
    auto command = std::move(pending_music_);
    pending_music_.reset();
    return command;
}

bool Session::has_saves() const {
    return store_.any_save();
}

void Session::refresh_slots() {
    slot_cache_ = store_.slots();
    save_index_ = wrap_index(save_index_, static_cast<int>(slot_cache_.size()));
    load_index_ = wrap_index(load_index_, static_cast<int>(slot_cache_.size()));
}

void Session::sync_profile() {
    save_profile();
}

void Session::save_profile() {
    (void)profile_store_.save(profile_);
}

void Session::add_step() {
    ++step_counter_;
    ++profile_.steps;
}

std::string Session::state_name() const {
    switch (state_) {
    case SessionState::Title:
        return "title";
    case SessionState::ClassSelect:
        return "class_select";
    case SessionState::Explore:
        return "explore";
    case SessionState::Pause:
        return "pause";
    case SessionState::Inventory:
        return "inventory";
    case SessionState::Status:
        return "status";
    case SessionState::Stats:
        return "stats";
    case SessionState::Skills:
        return "skills";
    case SessionState::Achievements:
        return "achievements";
    case SessionState::SaveMenu:
        return "save_menu";
    case SessionState::LoadMenu:
        return "load_menu";
    case SessionState::Info:
        return "info";
    case SessionState::Dialogue:
        return "dialogue";
    case SessionState::Choice:
        return "choice";
    case SessionState::Wait:
        return "wait";
    case SessionState::Battle:
        return "battle";
    case SessionState::CommandOutput:
        return "command_output";
    case SessionState::Ending:
        return "ending";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

void Session::action(Action action) {
    if (action == Action::ToggleTheme) {
        toggle_theme();
        return;
    }
    switch (state_) {
    case SessionState::Title:
        action_title(action);
        break;
    case SessionState::ClassSelect:
        action_class_select(action);
        break;
    case SessionState::Explore:
        action_explore(action);
        break;
    case SessionState::Pause:
        action_pause(action);
        break;
    case SessionState::Inventory:
        action_inventory(action);
        break;
    case SessionState::Status:
        action_status(action);
        break;
    case SessionState::Stats:
        action_stats(action);
        break;
    case SessionState::Skills:
        action_skills(action);
        break;
    case SessionState::Achievements:
        action_achievements(action);
        break;
    case SessionState::SaveMenu:
        action_save_menu(action);
        break;
    case SessionState::LoadMenu:
        action_load_menu(action);
        break;
    case SessionState::Info:
        action_info(action);
        break;
    case SessionState::Dialogue:
        action_dialogue(action);
        break;
    case SessionState::Choice:
        action_choice(action);
        break;
    case SessionState::Wait:
        break;
    case SessionState::Battle:
        action_battle(action);
        break;
    case SessionState::CommandOutput:
        action_output(action);
        break;
    case SessionState::Ending:
        action_ending(action);
        break;
    }
}

void Session::toggle_theme() {
    theme_ = theme_ == Theme::Dark ? Theme::Light : Theme::Dark;
    theme_changed_ = true;
}

std::vector<Session::TitleEntry> Session::title_menu() const {
    std::vector<TitleEntry> entries;
    entries.push_back({TitleItem::NewGame, gf::tr("title.menu.new_game"), true});
    entries.push_back(
        {TitleItem::Continue, gf::tr("title.menu.continue"), has_saves()});
    entries.push_back({TitleItem::Load, gf::tr("title.menu.load"), true});
    entries.push_back({TitleItem::Info, gf::tr("title.menu.info"), true});
    entries.push_back({TitleItem::Change, gf::tr("title.menu.change"), true});
    entries.push_back({TitleItem::Quit, gf::tr("title.menu.quit"), true});
    return entries;
}

void Session::action_title(Action action) {
    const auto entries = title_menu();
    const int count = static_cast<int>(entries.size());
    title_index_ = wrap_index(title_index_, count);
    switch (action) {
    case Action::Up:
        title_index_ = wrap_index(title_index_ - 1, count);
        break;
    case Action::Down:
        title_index_ = wrap_index(title_index_ + 1, count);
        break;
    case Action::Confirm: {
        const auto& entry = entries[static_cast<std::size_t>(title_index_)];
        if (!entry.enabled) {
            push_toast(gf::tr("toast.no_saved_game_yet"));
            break;
        }
        switch (entry.item) {
        case TitleItem::NewGame:
            new_game();
            break;
        case TitleItem::Continue:
            continue_latest();
            break;
        case TitleItem::Load:
            open_load(MenuOrigin::Title);
            break;
        case TitleItem::Info:
            open_info(MenuOrigin::Title);
            break;
        case TitleItem::Change:
            scenario_menu_requested_ = true;
            break;
        case TitleItem::Quit:
            quit_requested_ = true;
            break;
        }
        break;
    }
    default:
        break;
    }
}

void Session::action_explore(Action action) {
    switch (action) {
    case Action::Up:
        walk_path_.clear();
        try_move(Facing::Up);
        break;
    case Action::Down:
        walk_path_.clear();
        try_move(Facing::Down);
        break;
    case Action::Left:
        walk_path_.clear();
        try_move(Facing::Left);
        break;
    case Action::Right:
        walk_path_.clear();
        try_move(Facing::Right);
        break;
    case Action::Confirm:
        walk_path_.clear();
        interact();
        break;
    case Action::Menu:
    case Action::Cancel:
        if (!script_active_) {
            state_ = SessionState::Pause;
            pause_index_ = 0;
        }
        break;
    case Action::Inventory:
        if (!script_active_) {
            detail_origin_ = MenuOrigin::Explore;
            state_ = SessionState::Inventory;
            inventory_index_ = 0;
        }
        break;
    case Action::Skills:
        if (!script_active_) {
            detail_origin_ = MenuOrigin::Explore;
            state_ = SessionState::Skills;
            skills_index_ = 0;
        }
        break;
    case Action::Achievements:
        if (!script_active_) {
            detail_origin_ = MenuOrigin::Explore;
            state_ = SessionState::Achievements;
            achievements_scroll_ = 0;
        }
        break;
    default:
        break;
    }
}

std::vector<Session::PauseEntry> Session::pause_menu() const {
    std::vector<PauseEntry> entries;
    entries.push_back({PauseItem::Resume, gf::tr("pause.menu.resume"), true});
    entries.push_back(
        {PauseItem::Inventory, gf::tr("pause.menu.inventory"), true});
    entries.push_back({PauseItem::Skills, gf::tr("pause.menu.skills"), true});
    entries.push_back(
        {PauseItem::Achievements, gf::tr("pause.menu.achievements"), true});
    entries.push_back({PauseItem::Stats, gf::tr("pause.menu.stats"), true});
    entries.push_back({PauseItem::Status, gf::tr("pause.menu.status"), true});
    entries.push_back({PauseItem::Save, gf::tr("pause.menu.save"), true});
    entries.push_back({PauseItem::Load, gf::tr("pause.menu.load"), true});
    entries.push_back({PauseItem::Theme, gf::tr("pause.menu.theme"), true});
    entries.push_back(
        {PauseItem::Language, gf::tr("pause.menu.language"), true});
    entries.push_back({PauseItem::Info, gf::tr("pause.menu.info"), true});
    entries.push_back({PauseItem::Title, gf::tr("pause.menu.title"), true});
    return entries;
}

void Session::action_pause(Action action) {
    const auto entries = pause_menu();
    const int count = static_cast<int>(entries.size());
    pause_index_ = wrap_index(pause_index_, count);
    switch (action) {
    case Action::Up:
        pause_index_ = wrap_index(pause_index_ - 1, count);
        break;
    case Action::Down:
        pause_index_ = wrap_index(pause_index_ + 1, count);
        break;
    case Action::Inventory:
        detail_origin_ = MenuOrigin::Pause;
        state_ = SessionState::Inventory;
        inventory_index_ = 0;
        break;
    case Action::Skills:
        detail_origin_ = MenuOrigin::Pause;
        state_ = SessionState::Skills;
        skills_index_ = 0;
        break;
    case Action::Achievements:
        detail_origin_ = MenuOrigin::Pause;
        state_ = SessionState::Achievements;
        achievements_scroll_ = 0;
        break;
    case Action::Confirm:
        switch (entries[static_cast<std::size_t>(pause_index_)].item) {
        case PauseItem::Resume:
            state_ = SessionState::Explore;
            break;
        case PauseItem::Inventory:
            detail_origin_ = MenuOrigin::Pause;
            state_ = SessionState::Inventory;
            inventory_index_ = 0;
            break;
        case PauseItem::Skills:
            detail_origin_ = MenuOrigin::Pause;
            state_ = SessionState::Skills;
            skills_index_ = 0;
            break;
        case PauseItem::Achievements:
            detail_origin_ = MenuOrigin::Pause;
            state_ = SessionState::Achievements;
            achievements_scroll_ = 0;
            break;
        case PauseItem::Stats:
            detail_origin_ = MenuOrigin::Pause;
            state_ = SessionState::Stats;
            break;
        case PauseItem::Status:
            detail_origin_ = MenuOrigin::Pause;
            state_ = SessionState::Status;
            break;
        case PauseItem::Save:
            open_save(MenuOrigin::Pause);
            break;
        case PauseItem::Load:
            open_load(MenuOrigin::Pause);
            break;
        case PauseItem::Theme:
            toggle_theme();
            break;
        case PauseItem::Language: {
            const auto& languages = gf::Lang::instance().languages();
            if (languages.size() > 1) {
                std::string current(gf::Lang::instance().code());
                std::size_t index = 0;
                for (std::size_t i = 0; i < languages.size(); ++i) {
                    if (languages[i].code == current) {
                        index = i;
                        break;
                    }
                }
                index = (index + 1) % languages.size();
                gf::Lang::instance().set_language(languages[index].code);
                push_toast(gf::trf("toast.language_set",
                                   languages[index].native));
            } else {
                push_toast(gf::tr("toast.no_languages"));
            }
            break;
        }
        case PauseItem::Info:
            open_info(MenuOrigin::Pause);
            break;
        case PauseItem::Title:
            save_profile();
            state_ = SessionState::Title;
            title_index_ = 0;
            if (package_->find_music("title") &&
                package_->music_data("title")) {
                queue_music("title");
            } else {
                queue_stop_music();
            }
            break;
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = SessionState::Explore;
        break;
    default:
        break;
    }
}

void Session::action_save_menu(Action action) {
    refresh_slots();
    const int count = static_cast<int>(slot_cache_.size());
    save_index_ = wrap_index(save_index_, count);
    switch (action) {
    case Action::Up:
        save_index_ = wrap_index(save_index_ - 1, count);
        break;
    case Action::Down:
        save_index_ = wrap_index(save_index_ + 1, count);
        break;
    case Action::Confirm:
        if (!script_active_ && save_game(save_index_ + 1)) {
            refresh_slots();
            close_submenu();
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        close_submenu();
        break;
    default:
        break;
    }
}

void Session::action_load_menu(Action action) {
    refresh_slots();
    const int count = static_cast<int>(slot_cache_.size());
    load_index_ = wrap_index(load_index_, count);
    switch (action) {
    case Action::Up:
        load_index_ = wrap_index(load_index_ - 1, count);
        break;
    case Action::Down:
        load_index_ = wrap_index(load_index_ + 1, count);
        break;
    case Action::Confirm:
        if (load_game(load_index_ + 1)) {
            refresh_slots();
        }
        break;
    case Action::Menu:
    case Action::Cancel:
        close_submenu();
        break;
    default:
        break;
    }
}

void Session::action_info(Action action) {
    switch (action) {
    case Action::Up:
        info_scroll_ = std::max(0, info_scroll_ - 1);
        break;
    case Action::Down:
        ++info_scroll_;
        break;
    case Action::PageUp:
        info_scroll_ = std::max(0, info_scroll_ - 8);
        break;
    case Action::PageDown:
        info_scroll_ += 8;
        break;
    case Action::Menu:
    case Action::Cancel:
        state_ = info_origin_ == MenuOrigin::Pause ? SessionState::Pause
                                                   : SessionState::Title;
        break;
    default:
        break;
    }
}

void Session::open_info(MenuOrigin origin) {
    info_origin_ = origin;
    info_scroll_ = 0;
    state_ = SessionState::Info;
}

void Session::open_save(MenuOrigin origin) {
    save_origin_ = origin;
    save_index_ = 0;
    refresh_slots();
    state_ = SessionState::SaveMenu;
}

void Session::open_load(MenuOrigin origin) {
    load_origin_ = origin;
    load_index_ = 0;
    refresh_slots();
    state_ = SessionState::LoadMenu;
}

void Session::close_submenu() {
    MenuOrigin origin = MenuOrigin::Title;
    if (state_ == SessionState::SaveMenu) {
        origin = save_origin_;
    } else if (state_ == SessionState::LoadMenu) {
        origin = load_origin_;
    }
    state_ = origin == MenuOrigin::Pause ? SessionState::Pause
                                         : SessionState::Title;
}

// ---------------------------------------------------------------------------
// Exploration
// ---------------------------------------------------------------------------

void Session::enter_map(const std::string& map_id, int x, int y, Facing facing,
                        bool run_on_enter) {
    const MapDef* target = package_->find_map(map_id);
    if (!target) {
        runtime_error(gf::trf("error.unknown_map", map_id));
        return;
    }
    if (!target->in_bounds(x, y)) {
        runtime_error(gf::trf("error.position_outside_map", x, y, map_id));
        return;
    }
    map_ = target;
    px_ = x;
    py_ = y;
    facing_ = facing;
    hover_tile_.reset();
    walk_path_.clear();
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    }
    if (run_on_enter) {
        fire_on_enter();
        if (state_ == SessionState::Explore) {
            fire_enter_trigger();
        }
    }
}

void Session::try_move(Facing direction) {
    facing_ = direction;
    add_step();
    const int target_x = px_ + facing_dx(direction);
    const int target_y = py_ + facing_dy(direction);
    if (!map_->in_bounds(target_x, target_y)) {
        return;
    }
    if (!map_->walkable(target_x, target_y)) {
        return;
    }
    if (const NpcDef* npc = map_->npc_at(target_x, target_y);
        npc && npc->solid) {
        return;
    }
    px_ = target_x;
    py_ = target_y;
    after_move();
}

void Session::after_move() {
    if (const ExitDef* exit = map_->exit_at(px_, py_)) {
        enter_map(exit->to, exit->tx, exit->ty, exit->facing, true);
        return;
    }
    fire_enter_trigger();
}

bool Session::trigger_fired(const std::string& map_id,
                            const std::string& id) const {
    return fired_triggers_.contains(map_id + "/" + id);
}

void Session::mark_trigger_fired(const std::string& map_id,
                                 const std::string& id) {
    fired_triggers_.insert(map_id + "/" + id);
}

void Session::fire_enter_trigger() {
    if (!map_ || script_active_) {
        return;
    }
    const TriggerDef* trigger = map_->trigger_at(px_, py_);
    if (!trigger || trigger->mode != TriggerDef::Mode::Enter ||
        trigger->script.empty()) {
        return;
    }
    if (trigger->once && trigger_fired(map_->id, trigger->id)) {
        return;
    }
    if (trigger->once) {
        mark_trigger_fired(map_->id, trigger->id);
    }
    start_script(trigger->script);
}

void Session::fire_on_enter() {
    if (!map_ || map_->on_enter.empty() || script_active_) {
        return;
    }
    start_script(map_->on_enter);
}

void Session::interact() {
    if (!map_ || script_active_) {
        return;
    }
    const NpcDef* npc = nullptr;
    const int fx = px_ + facing_dx(facing_);
    const int fy = py_ + facing_dy(facing_);
    if (map_->in_bounds(fx, fy)) {
        npc = map_->npc_at(fx, fy);
    }
    if (!npc) {
        npc = map_->npc_at(px_, py_);
    }
    if (npc) {
        if (!npc->script.empty()) {
            start_script(npc->script);
        } else {
            push_toast(gf::trf("toast.npc_nothing", npc->name));
        }
        return;
    }
    const TriggerDef* trigger = map_->trigger_at(px_, py_);
    if (trigger && trigger->mode == TriggerDef::Mode::Interact &&
        !trigger->script.empty()) {
        if (trigger->once && trigger_fired(map_->id, trigger->id)) {
            return;
        }
        if (trigger->once) {
            mark_trigger_fired(map_->id, trigger->id);
        }
        start_script(trigger->script);
    }
}

// ---------------------------------------------------------------------------
// Mouse / auto-walk
// ---------------------------------------------------------------------------

std::optional<std::pair<int, int>> Session::tile_from_screen(int x,
                                                             int y) const {
    if (!map_ || state_ != SessionState::Explore || script_active_ ||
        view_width_ <= 0 || view_height_ <= 0) {
        return std::nullopt;
    }
    if (x < view_left_ || x >= view_left_ + view_width_ || y < view_top_ ||
        y >= view_top_ + view_height_) {
        return std::nullopt;
    }
    const int map_x = x - view_left_ + view_origin_x_;
    const int map_y = y - view_top_ + view_origin_y_;
    if (!map_->in_bounds(map_x, map_y)) {
        return std::nullopt;
    }
    return std::make_pair(map_x, map_y);
}

std::vector<std::pair<int, int>> Session::find_path(
    std::pair<int, int> start, std::pair<int, int> goal) const {
    std::vector<std::pair<int, int>> path;
    if (!map_ || !map_->in_bounds(start.first, start.second) ||
        !map_->in_bounds(goal.first, goal.second)) {
        return path;
    }
    if (start == goal) {
        return path;
    }
    const int width = map_->width;
    const int height = map_->height;
    const int total = width * height;
    std::vector<int> previous(static_cast<std::size_t>(total), -2);
    auto index = [width](int x, int y) { return y * width + x; };
    std::queue<std::pair<int, int>> queue;
    queue.push(start);
    previous[static_cast<std::size_t>(index(start.first, start.second))] = -1;
    const int dx[4] = {0, 0, -1, 1};
    const int dy[4] = {-1, 1, 0, 0};
    while (!queue.empty()) {
        const auto current = queue.front();
        queue.pop();
        if (current == goal) {
            break;
        }
        for (int direction = 0; direction < 4; ++direction) {
            const int nx = current.first + dx[direction];
            const int ny = current.second + dy[direction];
            if (!map_->in_bounds(nx, ny) || !map_->walkable(nx, ny)) {
                continue;
            }
            if (const NpcDef* npc = map_->npc_at(nx, ny); npc && npc->solid) {
                continue;
            }
            const int position = index(nx, ny);
            if (previous[static_cast<std::size_t>(position)] != -2) {
                continue;
            }
            previous[static_cast<std::size_t>(position)] =
                index(current.first, current.second);
            queue.push({nx, ny});
        }
    }
    const int goal_index = index(goal.first, goal.second);
    if (previous[static_cast<std::size_t>(goal_index)] == -2) {
        return path;
    }
    int cursor = goal_index;
    while (cursor >= 0) {
        path.push_back({cursor % width, cursor / width});
        cursor = previous[static_cast<std::size_t>(cursor)];
    }
    std::reverse(path.begin(), path.end());
    if (!path.empty()) {
        path.erase(path.begin());
    }
    return path;
}

void Session::start_auto_walk(std::pair<int, int> goal) {
    if (!map_) {
        return;
    }
    if (const NpcDef* npc = map_->npc_at(goal.first, goal.second);
        npc && npc->solid) {
        // Walk next to a blocking NPC instead of onto it.
        std::pair<int, int> best = goal;
        int best_distance = 9999;
        for (int direction = 0; direction < 4; ++direction) {
            const int dx[4] = {0, 0, -1, 1};
            const int dy[4] = {-1, 1, 0, 0};
            const int nx = goal.first + dx[direction];
            const int ny = goal.second + dy[direction];
            if (!map_->in_bounds(nx, ny) || !map_->walkable(nx, ny)) {
                continue;
            }
            if (map_->npc_at(nx, ny)) {
                continue;
            }
            const int distance = std::abs(nx - px_) + std::abs(ny - py_);
            if (distance < best_distance) {
                best_distance = distance;
                best = {nx, ny};
            }
        }
        goal = best;
    }
    if (!map_->walkable(goal.first, goal.second)) {
        return;
    }
    walk_path_.clear();
    for (const auto& step : find_path({px_, py_}, goal)) {
        walk_path_.push_back(step);
    }
    walk_timer_ms_ = 0;
    if (walk_path_.empty() && goal != std::make_pair(px_, py_)) {
        push_toast(gf::tr("toast.no_path"));
    }
}

void Session::tick_auto_walk(int elapsed_ms) {
    if (walk_path_.empty()) {
        return;
    }
    if (state_ != SessionState::Explore || script_active_ || !map_) {
        walk_path_.clear();
        return;
    }
    walk_timer_ms_ -= elapsed_ms;
    if (walk_timer_ms_ > 0) {
        return;
    }
    walk_timer_ms_ = 110;
    const auto next = walk_path_.front();
    const int dx = next.first - px_;
    const int dy = next.second - py_;
    Facing direction = facing_;
    if (dx == 1 && dy == 0) {
        direction = Facing::Right;
    } else if (dx == -1 && dy == 0) {
        direction = Facing::Left;
    } else if (dx == 0 && dy == 1) {
        direction = Facing::Down;
    } else if (dx == 0 && dy == -1) {
        direction = Facing::Up;
    } else {
        walk_path_.clear();
        return;
    }
    walk_path_.pop_front();
    hover_tile_ = next;
    try_move(direction);
    if (state_ != SessionState::Explore || script_active_ ||
        px_ != next.first || py_ != next.second) {
        walk_path_.clear();
    }
}

void Session::mouse_move(int x, int y) {
    mouse_active_ = true;
    if (state_ == SessionState::Battle && battle_) {
        battle_->handle_mouse(x, y, false);
        return;
    }
    hover_tile_ = tile_from_screen(x, y);
}

void Session::mouse_click(int x, int y) {
    mouse_active_ = true;
    if (state_ == SessionState::Battle && battle_) {
        battle_->handle_mouse(x, y, true);
        return;
    }
    if (const auto tile = tile_from_screen(x, y)) {
        start_auto_walk(*tile);
    }
}

void Session::mouse_leave() {
    mouse_active_ = false;
    hover_tile_.reset();
}

// ---------------------------------------------------------------------------
// Script runtime
// ---------------------------------------------------------------------------

void Session::start_script(const std::string& path) {
    const auto found = programs_.find(path);
    if (found == programs_.end()) {
        runtime_error(
            gf::trf("error.script_not_compiled", path));
        return;
    }
    frames_.clear();
    frames_.push_back(ScriptFrame{found->second, 0});
    script_active_ = true;
    script_start_path_ = path;
    state_ = SessionState::Explore;
    run_script();
}

void Session::end_script() {
    frames_.clear();
    script_active_ = false;
    if (state_ == SessionState::Dialogue || state_ == SessionState::Choice ||
        state_ == SessionState::Wait || state_ == SessionState::Battle ||
        state_ == SessionState::CommandOutput) {
        state_ = SessionState::Explore;
    }
}

bool Session::runtime_error(std::string_view message) {
    push_toast(gf::trf("toast.script_error", message));
    frames_.clear();
    script_active_ = false;
    if (state_ == SessionState::Wait) {
        state_ = SessionState::Explore;
    }
    return false;
}

script::Value Session::eval(const script::ExprPtr& expression) const {
    if (!expression) {
        return script::Value::number_value(0);
    }
    return script::evaluate(*expression, *this);
}

std::string Session::render_text(const script::TextTemplate& text) const {
    return text.render(*this);
}

void Session::run_script() {
    script_yielded_ = false;
    int guard = 0;
    while (script_active_ && !script_yielded_) {
        if (frames_.empty()) {
            end_script();
            break;
        }
        const script::ProgramPtr program = frames_.back().program;
        const std::size_t pc = frames_.back().pc;
        if (pc >= program->code.size()) {
            frames_.pop_back();
            if (frames_.empty()) {
                end_script();
            }
            continue;
        }
        const script::Instruction& instruction = program->code[pc];
        frames_.back().pc = pc + 1;
        if (!execute(instruction)) {
            break;
        }
        if (++guard > 200000) {
            runtime_error(gf::tr("error.too_many_instructions"));
            break;
        }
    }
}

bool Session::execute(const script::Instruction& instruction) {
    switch (instruction.op) {
    case script::Op::Say: {
        dialogue_.speaker = instruction.speaker;
        dialogue_.rendered = render_text(instruction.text);
        dialogue_.total_chars = utf8_decode(dialogue_.rendered).size();
        dialogue_.visible =
            config_.instant_text ? static_cast<double>(dialogue_.total_chars)
                                 : 0.0;
        state_ = SessionState::Dialogue;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Choice: {
        choice_.prompt = render_text(instruction.prompt);
        choice_.options = instruction.options;
        choice_.selected = 0;
        state_ = SessionState::Choice;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Jump: {
        const auto label =
            frames_.back().program->labels.find(instruction.target);
        if (label == frames_.back().program->labels.end()) {
            return runtime_error(
                gf::trf("error.missing_label", instruction.target));
        }
        frames_.back().pc = static_cast<std::size_t>(label->second);
        return true;
    }
    case script::Op::Call: {
        const auto found = programs_.find(instruction.target);
        if (found == programs_.end()) {
            return runtime_error(
                gf::trf("error.script_not_compiled", instruction.target));
        }
        frames_.push_back(ScriptFrame{found->second, 0});
        return true;
    }
    case script::Op::Return:
        frames_.pop_back();
        if (frames_.empty()) {
            end_script();
        }
        return true;
    case script::Op::Set:
        set_variable(instruction.target, eval(instruction.expression));
        return true;
    case script::Op::Give: {
        int count = 1;
        if (instruction.expression) {
            count = static_cast<int>(eval(instruction.expression).as_number());
        }
        add_item(instruction.target, std::max(0, count));
        return true;
    }
    case script::Op::Take: {
        int count = 1;
        if (instruction.expression) {
            count = static_cast<int>(eval(instruction.expression).as_number());
        }
        remove_item(instruction.target, std::max(0, count));
        return true;
    }
    case script::Op::Heal: {
        const int amount =
            static_cast<int>(eval(instruction.expression).as_number());
        player_.hp = std::clamp(player_.hp + amount, 0, player_.max_hp);
        return true;
    }
    case script::Op::Restore: {
        const int amount =
            static_cast<int>(eval(instruction.expression).as_number());
        player_.mp = std::clamp(player_.mp + amount, 0, player_.max_mp);
        return true;
    }
    case script::Op::Wait: {
        if (config_.instant_text) {
            return true;
        }
        const int wait =
            static_cast<int>(eval(instruction.expression).as_number());
        if (wait <= 0) {
            return true;
        }
        wait_remaining_ms_ = wait;
        state_ = SessionState::Wait;
        script_yielded_ = true;
        return true;
    }
    case script::Op::Warp:
        enter_map(instruction.target, instruction.number, instruction.number2,
                  instruction.facing, false);
        return true;
    case script::Op::Music:
        if (instruction.target == "stop") {
            queue_stop_music();
        } else {
            queue_music(instruction.target);
        }
        return true;
    case script::Op::Battle:
        start_battle(instruction.target);
        if (state_ == SessionState::Battle) {
            script_yielded_ = true;
        }
        return true;
    case script::Op::EndGame: {
        ending_.message = instruction.text.segments.empty()
                              ? gf::tr("ending.default")
                              : render_text(instruction.text);
        frames_.clear();
        script_active_ = false;
        state_ = SessionState::Ending;
        script_yielded_ = true;
        save_profile();
        return true;
    }
    case script::Op::Notify:
        push_toast(render_text(instruction.text));
        return true;
    case script::Op::Exec:
        perform_exec(render_text(instruction.command));
        return true;
    case script::Op::ReadFile:
        perform_read_file(render_text(instruction.path),
                          instruction.read_target);
        return true;
    case script::Op::WriteFile:
        perform_write_file(render_text(instruction.path),
                           render_text(instruction.content));
        return true;
    case script::Op::Achievement: {
        std::string error;
        const bool was_unlocked = achievement_unlocked(profile_,
                                                       instruction.target);
        if (unlock_achievement(package_->manifest(), profile_,
                               instruction.target, &error)) {
            save_profile();
            if (!was_unlocked) {
                if (const AchievementDef* achievement =
                        package_->find_achievement(instruction.target)) {
                    push_toast(gf::trf("toast.achievement_unlocked",
                                       achievement->name));
                }
            }
        } else if (!error.empty()) {
            push_toast(error);
        }
        return true;
    }
    case script::Op::SetClass: {
        if (!package_->find_class(instruction.target)) {
            return runtime_error(
                gf::trf("error.unknown_class", instruction.target));
        }
        progression_.class_id = instruction.target;
        if (const ClassDef* cls = package_->find_class(instruction.target)) {
            for (const auto& skill : cls->skills) {
                progression_.learned_skills.insert(skill);
            }
        }
        recalc_player_stats(true);
        push_toast(gf::trf(
            "toast.class_changed",
            class_display_name(package_->manifest(), instruction.target)));
        return true;
    }
    case script::Op::LearnSkill: {
        std::string error;
        if (learn_skill(package_->manifest(), progression_,
                        instruction.target, player_.level, &error)) {
            recalc_player_stats(false);
            if (const SkillDef* skill =
                    package_->find_skill(instruction.target)) {
                push_toast(gf::trf("toast.learned", skill->name));
            }
        } else if (!error.empty()) {
            push_toast(error);
        }
        return true;
    }
    case script::Op::GainSkillPoints: {
        const int amount =
            static_cast<int>(eval(instruction.expression).as_number());
        if (amount > 0) {
            progression_.skill_points += amount;
            push_toast(gf::trf("toast.skill_points_gained", amount));
        }
        return true;
    }
    case script::Op::Equip: {
        std::string error;
        if (!equip_item(instruction.target, &error) && !error.empty()) {
            push_toast(error);
        }
        return true;
    }
    case script::Op::Unequip: {
        const auto slot = parse_equip_slot(instruction.target);
        std::string error;
        if (slot) {
            if (!unequip_slot(*slot, &error) && !error.empty()) {
                push_toast(error);
            }
        }
        return true;
    }
    case script::Op::Join: {
        if (std::find(party_actor_ids_.begin(), party_actor_ids_.end(),
                      instruction.target) == party_actor_ids_.end()) {
            party_actor_ids_.push_back(instruction.target);
            if (const ActorDef* actor =
                    package_->find_actor(instruction.target)) {
                push_toast(gf::trf("toast.joined_party", actor->name));
            }
        }
        return true;
    }
    case script::Op::Leave: {
        std::erase(party_actor_ids_, instruction.target);
        if (const ActorDef* actor = package_->find_actor(instruction.target)) {
            push_toast(gf::trf("toast.left_party", actor->name));
        }
        return true;
    }
    case script::Op::IfFalse:
        if (!script::truthy(eval(instruction.expression))) {
            frames_.back().pc =
                static_cast<std::size_t>(instruction.jump_target);
        }
        return true;
    case script::Op::Goto:
        frames_.back().pc = static_cast<std::size_t>(instruction.jump_target);
        return true;
    }
    return true;
}

void Session::advance_dialogue() {
    if (!script_active_) {
        state_ = SessionState::Explore;
        return;
    }
    state_ = SessionState::Explore;
    run_script();
}

void Session::reveal_dialogue() {
    dialogue_.visible = static_cast<double>(dialogue_.total_chars);
}

void Session::action_dialogue(Action action) {
    if (action != Action::Confirm) {
        return;
    }
    if (dialogue_.visible < static_cast<double>(dialogue_.total_chars)) {
        reveal_dialogue();
        return;
    }
    advance_dialogue();
}

void Session::choose_option(int index) {
    if (choice_.options.empty()) {
        state_ = SessionState::Explore;
        run_script();
        return;
    }
    index = wrap_index(index, static_cast<int>(choice_.options.size()));
    const std::string target =
        choice_.options[static_cast<std::size_t>(index)].target;
    if (frames_.empty()) {
        end_script();
        return;
    }
    const auto label = frames_.back().program->labels.find(target);
    if (label == frames_.back().program->labels.end()) {
        runtime_error(
            gf::trf("error.choice_target_missing", target));
        return;
    }
    frames_.back().pc = static_cast<std::size_t>(label->second);
    state_ = SessionState::Explore;
    run_script();
}

void Session::action_choice(Action action) {
    const int count = static_cast<int>(choice_.options.size());
    switch (action) {
    case Action::Up:
        choice_.selected = wrap_index(choice_.selected - 1, std::max(count, 1));
        break;
    case Action::Down:
        choice_.selected = wrap_index(choice_.selected + 1, std::max(count, 1));
        break;
    case Action::Confirm:
        choose_option(choice_.selected);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Variables
// ---------------------------------------------------------------------------

script::Value Session::get_variable(std::string_view path) const {
    auto stat = [&](std::string_view name) -> std::optional<script::Value> {
        if (name == "hp") {
            return script::Value::number_value(player_.hp);
        }
        if (name == "max_hp") {
            return script::Value::number_value(player_.max_hp);
        }
        if (name == "mp") {
            return script::Value::number_value(player_.mp);
        }
        if (name == "max_mp") {
            return script::Value::number_value(player_.max_mp);
        }
        if (name == "atk") {
            return script::Value::number_value(player_.atk);
        }
        if (name == "def") {
            return script::Value::number_value(player_.def);
        }
        if (name == "speed") {
            return script::Value::number_value(player_.speed);
        }
        if (name == "gold") {
            return script::Value::number_value(player_.gold);
        }
        if (name == "level") {
            return script::Value::number_value(player_.level);
        }
        if (name == "xp") {
            return script::Value::number_value(player_.xp);
        }
        if (name == "name") {
            return script::Value::string_value(player_.name);
        }
        return std::nullopt;
    };
    if (path == "map") {
        return script::Value::string_value(map_ ? map_->id : std::string());
    }
    if (path == "x") {
        return script::Value::number_value(px_);
    }
    if (path == "y") {
        return script::Value::number_value(py_);
    }
    if (path == "os") {
        return script::Value::string_value(
#ifdef _WIN32
            "windows"
#elif defined(__APPLE__)
            "macos"
#else
            "linux"
#endif
        );
    }
    if (path == "battle.result") {
        return script::Value::string_value(last_battle_result_);
    }
    if (path == "battle.rounds") {
        return script::Value::number_value(
            battle_ ? battle_->rounds() : last_battle_rounds_);
    }
    if (path == "battle.damage_dealt") {
        return script::Value::number_value(
            battle_ ? battle_->damage_dealt() : last_battle_damage_dealt_);
    }
    if (path == "battle.damage_taken") {
        return script::Value::number_value(
            battle_ ? battle_->damage_taken() : last_battle_damage_taken_);
    }
    if (path == "exec.exit") {
        return script::Value::number_value(exec_exit_);
    }
    if (path == "fs.ok") {
        return script::Value::bool_value(fs_ok_);
    }
    if (path == "skill_points") {
        return script::Value::number_value(progression_.skill_points);
    }
    if (path == "class") {
        return script::Value::string_value(progression_.class_id);
    }
    if (path == "party_size") {
        return script::Value::number_value(
            static_cast<std::int64_t>(party_actor_ids_.size()) + 1);
    }
    if (const auto value = stat(path)) {
        return *value;
    }
    if (path.starts_with("player.")) {
        if (const auto value = stat(path.substr(7))) {
            return *value;
        }
    }
    if (path.starts_with("flag.")) {
        const auto found = flags_.find(path.substr(5));
        return found == flags_.end() ? script::Value::number_value(0)
                                     : found->second;
    }
    if (path.starts_with("var.")) {
        const auto found = vars_.find(path.substr(4));
        return found == vars_.end() ? script::Value::number_value(0)
                                    : found->second;
    }
    return script::Value::number_value(0);
}

void Session::set_variable(std::string_view path,
                           const script::Value& value) {
    auto set_stat = [&](std::string_view name) -> bool {
        const std::int64_t number = value.as_number();
        if (name == "hp") {
            player_.hp =
                std::clamp(static_cast<int>(number), 0, player_.max_hp);
            return true;
        }
        if (name == "mp") {
            player_.mp =
                std::clamp(static_cast<int>(number), 0, player_.max_mp);
            return true;
        }
        if (name == "gold") {
            player_.gold = std::clamp(static_cast<int>(number), 0, 9999999);
            return true;
        }
        if (name == "atk") {
            player_.atk = std::clamp(static_cast<int>(number), 0, 9999);
            return true;
        }
        if (name == "def") {
            player_.def = std::clamp(static_cast<int>(number), 0, 9999);
            return true;
        }
        if (name == "level") {
            player_.level = std::clamp(static_cast<int>(number), 1, 99);
            recalc_player_stats(false);
            return true;
        }
        if (name == "xp") {
            player_.xp = std::clamp(static_cast<int>(number), 0, 9999999);
            return true;
        }
        if (name == "name") {
            player_.name = value.to_text();
            return true;
        }
        return false;
    };
    if (path.starts_with("player.")) {
        if (set_stat(path.substr(7))) {
            return;
        }
    }
    if (set_stat(path)) {
        return;
    }
    if (path.starts_with("flag.")) {
        flags_[std::string(path.substr(5))] = value;
        return;
    }
    if (path.starts_with("var.")) {
        vars_[std::string(path.substr(4))] = value;
    }
}

std::int64_t Session::random_int(std::int64_t minimum,
                                 std::int64_t maximum) const {
    if (minimum > maximum) {
        std::swap(minimum, maximum);
    }
    std::uniform_int_distribution<std::int64_t> distribution(minimum, maximum);
    return distribution(const_cast<std::mt19937&>(rng_));
}

void Session::clamp_player() {
    player_.max_hp = std::max(1, player_.max_hp);
    player_.max_mp = std::max(0, player_.max_mp);
    player_.hp = std::clamp(player_.hp, 0, player_.max_hp);
    player_.mp = std::clamp(player_.mp, 0, player_.max_mp);
    player_.level = std::clamp(player_.level, 1, 99);
    player_.gold = std::max(0, player_.gold);
    player_.xp = std::max(0, player_.xp);
}

// ---------------------------------------------------------------------------
// Inventory primitives
// ---------------------------------------------------------------------------

int Session::add_item(std::string_view item_id, int count) {
    if (count <= 0) {
        return 0;
    }
    int& held = inventory_[std::string(item_id)];
    const int added = std::min(count, 9999 - held);
    held += added;
    return added;
}

int Session::remove_item(std::string_view item_id, int count) {
    const auto found = inventory_.find(item_id);
    if (found == inventory_.end() || count <= 0) {
        return 0;
    }
    const int removed = std::min(found->second, count);
    found->second -= removed;
    if (found->second <= 0) {
        inventory_.erase(found);
    }
    return removed;
}

// ---------------------------------------------------------------------------
// Save / load
// ---------------------------------------------------------------------------

bool Session::save_game(int slot) {
    if (script_active_) {
        push_toast(gf::tr("toast.cannot_save_now"));
        return false;
    }
    const auto written = store_.save(slot, build_save_json());
    if (!written) {
        push_toast(gf::trf("toast.save_failed", written.error()));
        return false;
    }
    save_profile();
    refresh_slots();
    push_toast(gf::trf("toast.saved_slot", slot));
    return true;
}

json::Value Session::build_save_json() const {
    json::Value root = json::Value::make_object();
    root.set("format", json::Value::make_number(1));
    root.set("game_id", json::Value::make_string(package_->game_id()));
    root.set("game_version",
             json::Value::make_string(package_->manifest().version));
    root.set("saved_at", json::Value::make_string(now_iso8601()));
    root.set("location",
             json::Value::make_string(map_ ? map_->name : std::string()));
    root.set("level", json::Value::make_number(player_.level));
    root.set("playtime_ms", json::Value::make_number(playtime_ms_));
    root.set("map", json::Value::make_string(map_ ? map_->id : std::string()));
    root.set("x", json::Value::make_number(px_));
    root.set("y", json::Value::make_number(py_));
    root.set("facing",
             json::Value::make_string(std::string(facing_name(facing_))));

    json::Value player = json::Value::make_object();
    player.set("name", json::Value::make_string(player_.name));
    player.set("level", json::Value::make_number(player_.level));
    player.set("hp", json::Value::make_number(player_.hp));
    player.set("max_hp", json::Value::make_number(player_.max_hp));
    player.set("mp", json::Value::make_number(player_.mp));
    player.set("max_mp", json::Value::make_number(player_.max_mp));
    player.set("atk", json::Value::make_number(player_.atk));
    player.set("def", json::Value::make_number(player_.def));
    player.set("speed", json::Value::make_number(player_.speed));
    player.set("gold", json::Value::make_number(player_.gold));
    player.set("xp", json::Value::make_number(player_.xp));
    root.set("player", std::move(player));

    json::Value progression = json::Value::make_object();
    progression.set("class",
                    json::Value::make_string(progression_.class_id));
    progression.set("skill_points",
                    json::Value::make_number(progression_.skill_points));
    json::Value learned = json::Value::make_array();
    for (const auto& skill : progression_.learned_skills) {
        learned.push(json::Value::make_string(skill));
    }
    progression.set("learned_skills", std::move(learned));
    json::Value equipment = json::Value::make_object();
    for (const auto& [slot, item_id] : progression_.equipment) {
        equipment.set(slot, json::Value::make_string(item_id));
    }
    progression.set("equipment", std::move(equipment));
    root.set("progression", std::move(progression));

    json::Value party = json::Value::make_array();
    for (const auto& actor : party_actor_ids_) {
        party.push(json::Value::make_string(actor));
    }
    root.set("party", std::move(party));

    json::Value inventory = json::Value::make_array();
    for (const auto& [item_id, count] : inventory_) {
        if (count <= 0) {
            continue;
        }
        json::Value entry = json::Value::make_object();
        entry.set("item", json::Value::make_string(item_id));
        entry.set("count", json::Value::make_number(count));
        inventory.push(std::move(entry));
    }
    root.set("inventory", std::move(inventory));

    json::Value flags = json::Value::make_array();
    for (const auto& [key, value] : flags_) {
        json::Value entry = json::Value::make_object();
        entry.set("key", json::Value::make_string(key));
        entry.set("value", value_to_json(value));
        flags.push(std::move(entry));
    }
    root.set("flags", std::move(flags));

    json::Value triggers = json::Value::make_array();
    for (const auto& trigger : fired_triggers_) {
        triggers.push(json::Value::make_string(trigger));
    }
    root.set("fired_triggers", std::move(triggers));
    return root;
}

std::expected<void, std::string> Session::apply_save_json(
    const json::Value& root) {
    if (!root.is_object()) {
        return std::unexpected(gf::tr("error.save.not_object"));
    }
    const json::Value* format = root.find("format");
    if (!format || !format->is_number() || format->as_int(0) != 1) {
        return std::unexpected(gf::tr("error.save.unsupported_format"));
    }
    const json::Value* game_id = root.find("game_id");
    if (!game_id || !game_id->is_string() ||
        game_id->as_string() != package_->game_id()) {
        return std::unexpected(gf::tr("error.save.other_scenario"));
    }
    const json::Value* version = root.find("game_version");
    if (version && version->is_string() &&
        !package_->manifest().version.empty() &&
        version->as_string() != package_->manifest().version) {
        return std::unexpected(gf::tr("error.save.other_version"));
    }
    const json::Value* map_id = root.find("map");
    if (!map_id || !map_id->is_string()) {
        return std::unexpected(gf::tr("error.save.missing_map"));
    }
    const MapDef* map = package_->find_map(map_id->as_string());
    if (!map) {
        return std::unexpected(gf::tr("error.save.unknown_map"));
    }
    const json::Value* x_value = root.find("x");
    const json::Value* y_value = root.find("y");
    if (!x_value || !y_value || !x_value->is_number() ||
        !y_value->is_number()) {
        return std::unexpected(gf::tr("error.save.missing_position"));
    }
    const int x = static_cast<int>(x_value->as_int(0));
    const int y = static_cast<int>(y_value->as_int(0));
    if (!map->in_bounds(x, y) || !map->walkable(x, y)) {
        return std::unexpected(gf::tr("error.save.not_walkable"));
    }
    Facing facing = Facing::Down;
    if (const json::Value* facing_value = root.find("facing");
        facing_value && facing_value->is_string()) {
        if (const auto parsed = parse_facing(facing_value->as_string())) {
            facing = *parsed;
        }
    }
    const json::Value* player_value = root.find("player");
    if (!player_value || !player_value->is_object()) {
        return std::unexpected(gf::tr("error.save.missing_player"));
    }
    const json::Value* playtime = root.find("playtime_ms");
    const std::int64_t saved_playtime =
        playtime && playtime->is_number() ? playtime->as_int(0) : 0;

    PlayerState player;
    player.glyph = package_->manifest().player.glyph;
    auto read_int = [&](std::string_view key, int& target, int minimum,
                        int maximum) -> bool {
        const json::Value* value = player_value->find(key);
        if (!value || !value->is_number()) {
            return false;
        }
        target = std::clamp(static_cast<int>(value->as_int(target)), minimum,
                            maximum);
        return true;
    };
    const json::Value* name_value = player_value->find("name");
    if (name_value && name_value->is_string()) {
        player.name = std::string(name_value->as_string());
    }
    read_int("level", player.level, 1, 99);
    read_int("hp", player.hp, 0, 9999);
    read_int("mp", player.mp, 0, 9999);
    read_int("gold", player.gold, 0, 9999999);
    read_int("xp", player.xp, 0, 9999999);

    ProgressionState progression;
    if (const json::Value* progression_value = root.find("progression");
        progression_value && progression_value->is_object()) {
        if (const json::Value* cls = progression_value->find("class");
            cls && cls->is_string()) {
            progression.class_id = std::string(cls->as_string());
            if (!progression.class_id.empty() &&
                !package_->find_class(progression.class_id)) {
                return std::unexpected(gf::tr("error.save.unknown_class"));
            }
        }
        if (const json::Value* points =
                progression_value->find("skill_points");
            points && points->is_number()) {
            progression.skill_points =
                std::clamp(static_cast<int>(points->as_int(0)), 0, 9999);
        }
        if (const json::Value* learned =
                progression_value->find("learned_skills");
            learned && learned->is_array()) {
            for (std::size_t index = 0; index < learned->size(); ++index) {
                const json::Value& entry = (*learned)[index];
                if (!entry.is_string() ||
                    !package_->find_skill(entry.as_string())) {
                    return std::unexpected(
                        gf::tr("error.save.unknown_skill"));
                }
                progression.learned_skills.emplace(entry.as_string());
            }
        }
        if (const json::Value* equipment =
                progression_value->find("equipment");
            equipment && equipment->is_object()) {
            for (const auto& [slot, item] : equipment->object_items()) {
                const auto parsed_slot = parse_equip_slot(slot);
                if (!parsed_slot || !item.is_string()) {
                    return std::unexpected(
                        gf::tr("error.save.invalid_equipment"));
                }
                const ItemDef* definition =
                    package_->find_item(item.as_string());
                if (!definition || !definition->slot() ||
                    definition->slot() != parsed_slot) {
                    return std::unexpected(
                        gf::tr("error.save.invalid_equipment_item"));
                }
                progression.equipment[slot] = std::string(item.as_string());
            }
        }
    }

    std::vector<std::string> party;
    if (const json::Value* party_value = root.find("party");
        party_value && party_value->is_array()) {
        for (std::size_t index = 0; index < party_value->size(); ++index) {
            const json::Value& entry = (*party_value)[index];
            if (!entry.is_string()) {
                return std::unexpected(gf::tr("error.save.invalid_party"));
            }
            if (!package_->find_actor(entry.as_string())) {
                return std::unexpected(gf::tr("error.save.unknown_actor"));
            }
            party.emplace_back(entry.as_string());
        }
    }

    std::map<std::string, int, std::less<>> inventory;
    if (const json::Value* inventory_value = root.find("inventory");
        inventory_value && inventory_value->is_array()) {
        for (std::size_t index = 0; index < inventory_value->size(); ++index) {
            const json::Value& entry = (*inventory_value)[index];
            const json::Value* item_id = entry.find("item");
            const json::Value* count = entry.find("count");
            if (!item_id || !item_id->is_string() || !count ||
                !count->is_number()) {
                return std::unexpected(gf::tr("error.save.invalid_inventory"));
            }
            if (!package_->find_item(item_id->as_string())) {
                return std::unexpected(gf::tr("error.save.unknown_item"));
            }
            const int amount =
                std::clamp(static_cast<int>(count->as_int(0)), 0, 9999);
            if (amount > 0) {
                inventory[std::string(item_id->as_string())] = amount;
            }
        }
    }

    std::map<std::string, script::Value, std::less<>> flags;
    if (const json::Value* flags_value = root.find("flags");
        flags_value && flags_value->is_array()) {
        for (std::size_t index = 0; index < flags_value->size(); ++index) {
            const json::Value& entry = (*flags_value)[index];
            const json::Value* key = entry.find("key");
            const json::Value* value = entry.find("value");
            if (!key || !key->is_string() || !value) {
                return std::unexpected(gf::tr("error.save.invalid_flag"));
            }
            flags[std::string(key->as_string())] = json_to_value(*value);
        }
    }

    std::set<std::string, std::less<>> fired;
    if (const json::Value* triggers_value = root.find("fired_triggers");
        triggers_value && triggers_value->is_array()) {
        for (std::size_t index = 0; index < triggers_value->size(); ++index) {
            const json::Value& entry = (*triggers_value)[index];
            if (entry.is_string()) {
                fired.emplace(entry.as_string());
            }
        }
    }

    player_ = player;
    progression_ = std::move(progression);
    party_actor_ids_ = std::move(party);
    inventory_ = std::move(inventory);
    flags_ = std::move(flags);
    vars_.clear();
    fired_triggers_ = std::move(fired);
    map_ = map;
    px_ = x;
    py_ = y;
    facing_ = facing;
    playtime_ms_ = saved_playtime;
    frames_.clear();
    script_active_ = false;
    dialogue_ = DialogueData{};
    choice_ = ChoiceData{};
    battle_.reset();
    wait_remaining_ms_ = 0;
    recalc_player_stats(false);
    player_.hp = std::clamp(player_.hp, 0, player_.max_hp);
    player_.mp = std::clamp(player_.mp, 0, player_.max_mp);
    hover_tile_.reset();
    walk_path_.clear();
    state_ = SessionState::Explore;
    if (!map_->music.empty()) {
        queue_music(map_->music);
    } else {
        queue_stop_music();
    }
    return {};
}

bool Session::load_game(int slot) {
    const auto loaded = store_.load(slot);
    if (!loaded) {
        push_toast(gf::trf("toast.load_failed", loaded.error()));
        return false;
    }
    const auto applied = apply_save_json(*loaded);
    if (!applied) {
        push_toast(gf::trf("toast.load_failed", applied.error()));
        return false;
    }
    refresh_slots();
    push_toast(gf::trf("toast.loaded_slot", slot));
    return true;
}

std::string Session::slot_line(const SaveSlotInfo& info) const {
    if (!info.exists) {
        return gf::trf("save.slot_empty", info.slot);
    }
    const std::string location =
        info.location.empty() ? gf::tr("save.unknown_location") : info.location;
    const std::int64_t total_seconds = info.playtime_ms / 1000;
    const std::int64_t minutes = total_seconds / 60;
    const std::int64_t seconds = total_seconds % 60;
    return gf::trf("save.slot_line", info.slot, location, info.level, minutes,
                   seconds, info.saved_at);
}

// ---------------------------------------------------------------------------
// Music / toasts
// ---------------------------------------------------------------------------

void Session::queue_music(std::string name) {
    current_music_ = name;
    pending_music_ = MusicCommand{MusicCommand::Kind::Play, std::move(name)};
}

void Session::queue_stop_music() {
    current_music_.clear();
    pending_music_ = MusicCommand{MusicCommand::Kind::Stop, {}};
}

void Session::push_toast(std::string text) {
    if (text.empty()) {
        return;
    }
    toasts_.push_back(Toast{std::move(text), 3200});
    if (toasts_.size() > 4) {
        toasts_.erase(toasts_.begin());
    }
}

// ---------------------------------------------------------------------------
// Command output / ending
// ---------------------------------------------------------------------------

void Session::action_output(Action action) {
    switch (action) {
    case Action::Up:
        output_.scroll = std::max(0, output_.scroll - 1);
        break;
    case Action::Down:
        ++output_.scroll;
        break;
    case Action::PageUp:
        output_.scroll = std::max(0, output_.scroll - 8);
        break;
    case Action::PageDown:
        output_.scroll += 8;
        break;
    case Action::Confirm:
    case Action::Cancel:
    case Action::Menu:
        output_ = OutputData{};
        state_ = SessionState::Explore;
        if (script_active_) {
            run_script();
        }
        break;
    default:
        break;
    }
}

void Session::action_ending(Action action) {
    if (action == Action::Confirm || action == Action::Cancel) {
        state_ = SessionState::Title;
        title_index_ = 0;
        save_profile();
        refresh_slots();
        if (package_->find_music("title") && package_->music_data("title")) {
            queue_music("title");
        } else {
            queue_stop_music();
        }
    }
}

// ---------------------------------------------------------------------------
// Debug snapshot
// ---------------------------------------------------------------------------

std::string Session::debug_snapshot() const {
    json::Value root = json::Value::make_object();
    root.set("state", json::Value::make_string(state_name()));
    root.set("map", json::Value::make_string(map_ ? map_->id : std::string()));
    root.set("x", json::Value::make_number(px_));
    root.set("y", json::Value::make_number(py_));
    root.set("facing",
             json::Value::make_string(std::string(facing_name(facing_))));
    root.set("playtime_ms", json::Value::make_number(playtime_ms_));
    root.set("script_active", json::Value::make_bool(script_active_));
    root.set("exec_exit", json::Value::make_number(exec_exit_));
    root.set("fs_ok", json::Value::make_bool(fs_ok_));
    root.set("battle_active", json::Value::make_bool(battle_ != nullptr));
    root.set("last_battle_rounds",
             json::Value::make_number(last_battle_rounds_));
    if (state_ == SessionState::Dialogue) {
        root.set("dialogue", json::Value::make_string(dialogue_.rendered));
        root.set("dialogue_speaker",
                 json::Value::make_string(dialogue_.speaker));
    }
    root.set("last_battle_result",
             json::Value::make_string(last_battle_result_));
    if (state_ == SessionState::Choice && !choice_.options.empty()) {
        json::Value options = json::Value::make_array();
        for (const auto& option : choice_.options) {
            options.push(json::Value::make_string(option.label));
        }
        root.set("choice_options", std::move(options));
        root.set("choice_selected", json::Value::make_number(choice_.selected));
    }
    if (state_ == SessionState::CommandOutput) {
        root.set("command", json::Value::make_string(output_.command));
        root.set("command_output", json::Value::make_string(output_.text));
        root.set("command_exit", json::Value::make_number(output_.exit_code));
        root.set("command_blocked", json::Value::make_bool(output_.blocked));
    }
    if (battle_) {
        root.set("battle_round", json::Value::make_number(battle_->rounds()));
        root.set("battle_damage_dealt",
                 json::Value::make_number(battle_->damage_dealt()));
        root.set("battle_damage_taken",
                 json::Value::make_number(battle_->damage_taken()));
    }
    if (state_ == SessionState::Ending) {
        root.set("ending", json::Value::make_string(ending_.message));
    }

    json::Value player = json::Value::make_object();
    player.set("name", json::Value::make_string(player_.name));
    player.set("level", json::Value::make_number(player_.level));
    player.set("hp", json::Value::make_number(player_.hp));
    player.set("max_hp", json::Value::make_number(player_.max_hp));
    player.set("mp", json::Value::make_number(player_.mp));
    player.set("max_mp", json::Value::make_number(player_.max_mp));
    player.set("atk", json::Value::make_number(player_.atk));
    player.set("def", json::Value::make_number(player_.def));
    player.set("speed", json::Value::make_number(player_.speed));
    player.set("gold", json::Value::make_number(player_.gold));
    player.set("xp", json::Value::make_number(player_.xp));
    root.set("player", std::move(player));

    json::Value inventory = json::Value::make_object();
    for (const auto& [item_id, count] : inventory_) {
        inventory.set(item_id, json::Value::make_number(count));
    }
    root.set("inventory", std::move(inventory));

    json::Value flags = json::Value::make_object();
    for (const auto& [key, value] : flags_) {
        flags.set(key, value_to_json(value));
    }
    root.set("flags", std::move(flags));

    json::Value progression = json::Value::make_object();
    progression.set("class",
                    json::Value::make_string(progression_.class_id));
    progression.set("skill_points",
                    json::Value::make_number(progression_.skill_points));
    json::Value learned = json::Value::make_array();
    for (const auto& skill : progression_.learned_skills) {
        learned.push(json::Value::make_string(skill));
    }
    progression.set("learned_skills", std::move(learned));
    json::Value equipment = json::Value::make_object();
    for (const auto& [slot, item_id] : progression_.equipment) {
        equipment.set(slot, json::Value::make_string(item_id));
    }
    progression.set("equipment", std::move(equipment));
    root.set("progression", std::move(progression));

    json::Value party = json::Value::make_array();
    for (const auto& actor : party_actor_ids_) {
        party.push(json::Value::make_string(actor));
    }
    root.set("party", std::move(party));

    json::Value profile = json::Value::make_object();
    profile.set("playthroughs", json::Value::make_number(profile_.playthroughs));
    profile.set("total_playtime_ms",
                json::Value::make_number(profile_.total_playtime_ms));
    profile.set("steps", json::Value::make_number(profile_.steps));
    profile.set("battles_won", json::Value::make_number(profile_.battles_won));
    profile.set("battles_lost",
                json::Value::make_number(profile_.battles_lost));
    profile.set("battles_fled",
                json::Value::make_number(profile_.battles_fled));
    profile.set("items_used", json::Value::make_number(profile_.items_used));
    profile.set("deaths", json::Value::make_number(profile_.deaths));
    json::Value achievements = json::Value::make_array();
    for (const auto& achievement : profile_.achievements) {
        achievements.push(json::Value::make_string(achievement));
    }
    profile.set("achievements", std::move(achievements));
    root.set("profile", std::move(profile));

    json::Value toasts = json::Value::make_array();
    for (const auto& toast : toasts_) {
        toasts.push(json::Value::make_string(toast.text));
    }
    root.set("toasts", std::move(toasts));
    root.set("music", json::Value::make_string(current_music_));
    return json::dump_compact(root);
}

} // namespace gf::game
