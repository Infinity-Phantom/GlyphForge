#include "game.hpp"

#include "json.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <utility>

namespace gf {
namespace {

bool compare_ints(int left, const std::string& op, int right) {
    if (op == "==") {
        return left == right;
    }
    if (op == "!=") {
        return left != right;
    }
    if (op == ">") {
        return left > right;
    }
    if (op == ">=") {
        return left >= right;
    }
    if (op == "<") {
        return left < right;
    }
    if (op == "<=") {
        return left <= right;
    }
    return false;
}

std::string one_line(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r' || c == '\t') {
            c = ' ';
        }
    }
    return text;
}

bool is_up(const KeyEvent& key) {
    return key.key == Key::Up || key.is_char('w') || key.is_char('k');
}
bool is_down(const KeyEvent& key) {
    return key.key == Key::Down || key.is_char('s') || key.is_char('j');
}
bool is_left(const KeyEvent& key) {
    return key.key == Key::Left || key.is_char('a') || key.is_char('h');
}
bool is_right(const KeyEvent& key) {
    return key.key == Key::Right || key.is_char('d') || key.is_char('l');
}
bool is_confirm(const KeyEvent& key) {
    return key.key == Key::Enter || key.key == Key::Space;
}

std::string xp_reward_text(int xp) {
    return xp > 0 ? " +" + std::to_string(xp) + " 经验" : "";
}

} // namespace

Game::Game(std::shared_ptr<GameData> data, std::filesystem::path save_dir)
    : data_(std::move(data)), save_dir_(std::move(save_dir)) {
    std::random_device device;
    rng_.seed(device());
    player_.name = data_->player.name;
    player_.glyph = data_->player.glyph;
    player_.style = data_->player.style;
    player_.hp = data_->player.max_hp;
    player_.max_hp = data_->player.max_hp;
    player_.attack = data_->player.attack;
    player_.defense = data_->player.defense;
    player_.gold = data_->player.gold;
    mode_ = GameMode::Title;
    title_selection_ = 0;
}

void Game::set_viewport(int width, int height) {
    viewport_width_ = std::max(width, 20);
    viewport_height_ = std::max(height, 8);
}

void Game::set_random_seed(std::uint32_t seed) {
    rng_.seed(seed);
}

void Game::reset_runtime() {
    map_id_.clear();
    map_ = nullptr;
    inventory_.clear();
    flags_.clear();
    vars_.clear();
    fired_triggers_.clear();
    log_.clear();
    script_frames_.clear();
    pending_scripts_.clear();
    event_running_ = false;
    script_guard_ = 0;
    dialogue_ = DialogueState{};
    choice_step_ = nullptr;
    choice_selection_ = 0;
    battle_source_ = nullptr;
    battle_ = BattleState{};
    ending_title_.clear();
    ending_text_.clear();
    inventory_selection_ = 0;
    inventory_message_.clear();
    pause_selection_ = 0;
    pause_message_.clear();
    title_message_.clear();
    quit_requested_ = false;
    last_error_.clear();
}

void Game::start_new() {
    reset_runtime();
    player_ = PlayerState{};
    player_.name = data_->player.name;
    player_.glyph = data_->player.glyph;
    player_.style = data_->player.style;
    player_.hp = data_->player.max_hp;
    player_.max_hp = data_->player.max_hp;
    player_.attack = data_->player.attack;
    player_.defense = data_->player.defense;
    player_.level = 1;
    player_.xp = 0;
    player_.gold = data_->player.gold;
    player_.facing_x = 0;
    player_.facing_y = 1;
    inventory_ = data_->player.inventory;
    for (auto it = inventory_.begin(); it != inventory_.end();) {
        if (it->second <= 0) {
            it = inventory_.erase(it);
        } else {
            ++it;
        }
    }
    mode_ = GameMode::Explore;
    if (!enter_map(data_->start_map, data_->start_pos.x, data_->start_pos.y,
                   false)) {
        mode_ = GameMode::Title;
        title_message_ = last_error_;
        return;
    }
    publish_message("旅程开始。你来到了「" + map_->name + "」。");
}

bool Game::has_save() const {
    std::error_code error;
    return std::filesystem::exists(save_path(), error);
}

std::filesystem::path Game::save_path() const {
    const std::filesystem::path dir =
        save_dir_.empty() ? std::filesystem::path("saves") : save_dir_;
    return dir / (data_->save_key + ".json");
}

void Game::set_error(std::string message) {
    last_error_ = std::move(message);
}

std::uint32_t Game::rng_below(std::uint32_t upper) {
    if (upper == 0) {
        return 0;
    }
    std::uniform_int_distribution<std::uint32_t> distribution(0, upper - 1);
    return distribution(rng_);
}

// ---------------------------------------------------------------------------
// Conditions and world state
// ---------------------------------------------------------------------------

bool Game::flag_set(std::string_view flag) const {
    return flags_.count(std::string(flag)) > 0;
}

int Game::variable(std::string_view name) const {
    const auto it = vars_.find(std::string(name));
    return it == vars_.end() ? 0 : it->second;
}

int Game::item_count(std::string_view id) const {
    const auto it = inventory_.find(std::string(id));
    return it == inventory_.end() ? 0 : it->second;
}

bool Game::check_condition(const Condition& condition) const {
    switch (condition.kind) {
    case ConditionKind::Always:
        return true;
    case ConditionKind::All:
        for (const auto& child : condition.children) {
            if (!check_condition(child)) {
                return false;
            }
        }
        return true;
    case ConditionKind::Any:
        for (const auto& child : condition.children) {
            if (check_condition(child)) {
                return true;
            }
        }
        return false;
    case ConditionKind::Not:
        return condition.children.empty() ||
               !check_condition(condition.children.front());
    case ConditionKind::Flag:
        return flag_set(condition.key);
    case ConditionKind::NotFlag:
        return !flag_set(condition.key);
    case ConditionKind::HasItem:
        return item_count(condition.key) >= condition.value;
    case ConditionKind::Var:
        return compare_ints(variable(condition.key), condition.compare,
                            condition.value);
    case ConditionKind::Gold:
        return compare_ints(player_.gold, condition.compare, condition.value);
    case ConditionKind::HpBelow:
        return player_.hp < condition.value;
    }
    return false;
}

bool Game::check_condition(const std::optional<Condition>& condition,
                           bool default_value) const {
    if (!condition) {
        return default_value;
    }
    return check_condition(*condition);
}

bool Game::is_entity_visible(const EntityDef& entity) const {
    if (entity.show_if && !check_condition(*entity.show_if)) {
        return false;
    }
    if (entity.hide_if && check_condition(*entity.hide_if)) {
        return false;
    }
    return true;
}

const EntityDef* Game::entity_at(int x, int y, bool visible_only) const {
    if (!map_) {
        return nullptr;
    }
    for (const auto& entity : map_->entities) {
        if (entity.x != x || entity.y != y) {
            continue;
        }
        if (visible_only && !is_entity_visible(entity)) {
            continue;
        }
        return &entity;
    }
    return nullptr;
}

bool Game::entity_blocks(int x, int y) const {
    const EntityDef* entity = entity_at(x, y, true);
    return entity != nullptr && entity->solid;
}

const ExitDef* Game::exit_at(int x, int y) const {
    if (!map_) {
        return nullptr;
    }
    for (const auto& exit : map_->exits) {
        if (exit.x == x && exit.y == y) {
            return &exit;
        }
    }
    return nullptr;
}

void Game::publish_message(std::string message) {
    message = one_line(std::move(message));
    if (message.empty()) {
        return;
    }
    log_.push_back(std::move(message));
    constexpr std::size_t kMaxLog = 24;
    if (log_.size() > kMaxLog) {
        log_.erase(log_.begin(), log_.end() - kMaxLog);
    }
}

bool Game::enter_map(const std::string& id, int x, int y, bool announce) {
    const MapData* target = data_->map(id);
    if (!target) {
        set_error("未知地图: " + id);
        publish_message(last_error_);
        return false;
    }
    if (x < 0 || y < 0 || x >= target->width || y >= target->height) {
        set_error("目标坐标超出地图范围: " + id + " (" + std::to_string(x) +
                  "," + std::to_string(y) + ")");
        publish_message(last_error_);
        return false;
    }
    map_id_ = id;
    map_ = target;
    player_.x = x;
    player_.y = y;
    player_.facing_x = 0;
    player_.facing_y = 1;
    if (announce) {
        publish_message("来到「" + target->name + "」。");
    }
    if (!target->on_enter.empty()) {
        queue_script(target->on_enter);
    }
    fire_triggers_at_player();
    return true;
}

bool Game::trigger_key_fired(const std::string& key) const {
    return fired_triggers_.count(key) > 0;
}

void Game::fire_triggers_at_player() {
    if (!map_) {
        return;
    }
    for (const auto& trigger : map_->triggers) {
        if (!trigger.area.contains(player_.x, player_.y)) {
            continue;
        }
        const std::string key = map_->id + "/" + trigger.id;
        if (trigger.once && trigger_key_fired(key)) {
            continue;
        }
        if (trigger.require && !check_condition(*trigger.require)) {
            continue;
        }
        if (trigger.once) {
            fired_triggers_.insert(key);
        }
        if (!trigger.script.empty()) {
            queue_script(trigger.script);
        }
    }
}

void Game::move_player(int dx, int dy) {
    if (!map_ || mode_ != GameMode::Explore || event_running_) {
        return;
    }
    player_.facing_x = dx;
    player_.facing_y = dy;
    const int nx = player_.x + dx;
    const int ny = player_.y + dy;

    if (nx < 0 || ny < 0 || nx >= map_->width || ny >= map_->height) {
        return;
    }
    if (entity_blocks(nx, ny)) {
        const EntityDef* entity = entity_at(nx, ny, true);
        publish_message("「" + entity->name + "」挡住了去路。");
        return;
    }
    const TileDef* tile = data_->tile_at(*map_, nx, ny);
    if (!tile || !tile->walkable) {
        if (tile && !tile->name.empty()) {
            publish_message("「" + tile->name + "」无法通行。");
        }
        return;
    }

    player_.x = nx;
    player_.y = ny;

    const ExitDef* exit = exit_at(nx, ny);
    if (exit) {
        if (exit->require && !check_condition(*exit->require)) {
            publish_message(exit->locked_message.empty()
                                ? std::string("这条路似乎还走不通。")
                                : exit->locked_message);
        } else {
            const std::string destination = exit->to_map;
            const int tx = exit->to_x;
            const int ty = exit->to_y;
            if (enter_map(destination, tx, ty, true)) {
                return;
            }
        }
    }
    fire_triggers_at_player();
}

void Game::interact() {
    if (!map_ || mode_ != GameMode::Explore || event_running_) {
        return;
    }
    const int tx = player_.x + player_.facing_x;
    const int ty = player_.y + player_.facing_y;
    const EntityDef* entity = entity_at(tx, ty, true);
    if (entity) {
        if (entity->script.empty()) {
            publish_message("「" + entity->name + "」沉默不语。");
        } else {
            start_script(entity->script);
        }
        return;
    }
    const TileDef* tile = data_->tile_at(*map_, tx, ty);
    if (tile && !tile->name.empty()) {
        publish_message("你看了看「" + tile->name + "」。");
    } else {
        publish_message("那里什么也没有。");
    }
}

// ---------------------------------------------------------------------------
// Input routing
// ---------------------------------------------------------------------------

void Game::handle_key(const KeyEvent& key) {
    if (key.key == Key::Quit) {
        quit_requested_ = true;
        return;
    }
    switch (mode_) {
    case GameMode::Title:
        handle_title_key(key);
        break;
    case GameMode::Explore:
        handle_explore_key(key);
        break;
    case GameMode::Dialogue:
        handle_dialogue_key(key);
        break;
    case GameMode::Choice:
        handle_choice_key(key);
        break;
    case GameMode::Battle:
        handle_battle_key(key);
        break;
    case GameMode::Inventory:
        handle_inventory_key(key);
        break;
    case GameMode::Pause:
        handle_pause_key(key);
        break;
    case GameMode::Ending:
        handle_ending_key(key);
        break;
    }
}

int Game::title_item_count() const { return 3; }

bool Game::title_item_enabled(int index) const {
    if (index == 1) {
        return has_save();
    }
    return index >= 0 && index < title_item_count();
}

void Game::next_title_selection(int direction) {
    if (direction == 0) {
        return;
    }
    const int step = direction > 0 ? 1 : -1;
    for (int i = 0; i < title_item_count(); ++i) {
        title_selection_ = (title_selection_ + step + title_item_count()) %
                           title_item_count();
        if (title_item_enabled(title_selection_)) {
            return;
        }
    }
}

void Game::handle_title_key(const KeyEvent& key) {
    if (key.key == Key::Escape) {
        quit_requested_ = true;
        return;
    }
    if (is_up(key) || key.key == Key::Tab || key.key == Key::Left) {
        next_title_selection(-1);
        return;
    }
    if (is_down(key) || key.key == Key::Right) {
        next_title_selection(1);
        return;
    }
    if (key.is_char('n')) {
        start_new();
        return;
    }
    if (key.is_char('c')) {
        if (!load_progress()) {
            title_message_ = last_error_;
        }
        return;
    }
    if (key.is_char('q')) {
        quit_requested_ = true;
        return;
    }
    if (!is_confirm(key)) {
        return;
    }
    switch (title_selection_) {
    case 0:
        start_new();
        break;
    case 1:
        if (!title_item_enabled(1)) {
            title_message_ = "还没有可以继续的冒险。";
        } else if (!load_progress()) {
            title_message_ = last_error_;
        }
        break;
    case 2:
        quit_requested_ = true;
        break;
    default:
        break;
    }
}

void Game::handle_explore_key(const KeyEvent& key) {
    if (key.key == Key::Escape) {
        mode_ = GameMode::Pause;
        pause_selection_ = 0;
        pause_message_.clear();
        return;
    }
    if (key.key == Key::F5) {
        if (save_progress()) {
            publish_message("进度已保存。");
        } else {
            publish_message("保存失败：" + last_error_);
        }
        return;
    }
    if (key.key == Key::F9) {
        if (!load_progress()) {
            publish_message("读取失败：" + last_error_);
        }
        return;
    }
    if (is_up(key)) {
        move_player(0, -1);
        return;
    }
    if (is_down(key)) {
        move_player(0, 1);
        return;
    }
    if (is_left(key)) {
        move_player(-1, 0);
        return;
    }
    if (is_right(key)) {
        move_player(1, 0);
        return;
    }
    if (key.is_char('i') || key.key == Key::Tab) {
        open_inventory();
        return;
    }
    if (key.key == Key::Enter || key.key == Key::Space || key.is_char('e')) {
        interact();
    }
}

void Game::handle_dialogue_key(const KeyEvent& key) {
    if (!is_confirm(key)) {
        return;
    }
    if (dialogue_.page + 1 < dialogue_.pages.size()) {
        ++dialogue_.page;
    } else {
        close_dialogue();
    }
}

void Game::handle_choice_key(const KeyEvent& key) {
    if (!choice_step_) {
        mode_ = GameMode::Explore;
        return;
    }
    const int count = static_cast<int>(choice_step_->options.size());
    if (count <= 0) {
        mode_ = GameMode::Explore;
        return;
    }
    if (is_up(key) || is_left(key)) {
        choice_selection_ = (choice_selection_ + count - 1) % count;
        return;
    }
    if (is_down(key) || is_right(key)) {
        choice_selection_ = (choice_selection_ + 1) % count;
        return;
    }
    if (is_confirm(key)) {
        choose_option(static_cast<std::size_t>(choice_selection_));
    }
}

void Game::handle_ending_key(const KeyEvent& key) {
    if (is_confirm(key) || key.key == Key::Escape || key.key == Key::Enter) {
        script_frames_.clear();
        pending_scripts_.clear();
        event_running_ = false;
        mode_ = GameMode::Title;
        title_selection_ = 0;
        title_message_.clear();
    }
}

// ---------------------------------------------------------------------------
// Inventory
// ---------------------------------------------------------------------------

std::vector<std::pair<const ItemDef*, int>> Game::inventory_entries() const {
    std::vector<std::pair<const ItemDef*, int>> entries;
    for (const auto& [id, count] : inventory_) {
        if (count <= 0) {
            continue;
        }
        const ItemDef* item = data_->item(id);
        if (item) {
            entries.emplace_back(item, count);
        }
    }
    return entries;
}

void Game::open_inventory() {
    mode_ = GameMode::Inventory;
    inventory_selection_ = 0;
    inventory_message_.clear();
}

bool Game::apply_item_heal(const ItemDef& item, std::string* message) {
    if (item.heal <= 0) {
        if (message) {
            *message = "「" + item.name + "」不能在这里使用。";
        }
        return false;
    }
    if (player_.hp >= player_.max_hp) {
        if (message) {
            *message = "你的生命值已经满了。";
        }
        return false;
    }
    const int before = player_.hp;
    player_.hp = std::min(player_.max_hp, player_.hp + item.heal);
    if (message) {
        *message = "使用「" + item.name + "」，恢复了 " +
                   std::to_string(player_.hp - before) + " 点生命。";
    }
    return true;
}

void Game::use_inventory_item() {
    const auto entries = inventory_entries();
    if (entries.empty()) {
        inventory_message_ = "行囊空空如也。";
        return;
    }
    inventory_selection_ =
        std::clamp(inventory_selection_, 0,
                   static_cast<int>(entries.size()) - 1);
    const ItemDef* item = entries[static_cast<std::size_t>(inventory_selection_)].first;
    std::string message;
    if (apply_item_heal(*item, &message)) {
        auto it = inventory_.find(item->id);
        if (it != inventory_.end()) {
            --it->second;
            if (it->second <= 0) {
                inventory_.erase(it);
            }
        }
    }
    inventory_message_ = message;
    const auto remaining = inventory_entries();
    if (!remaining.empty()) {
        inventory_selection_ = std::clamp(
            inventory_selection_, 0, static_cast<int>(remaining.size()) - 1);
    } else {
        inventory_selection_ = 0;
    }
    publish_message(message);
}

void Game::handle_inventory_key(const KeyEvent& key) {
    if (key.key == Key::Escape || key.is_char('i') || key.key == Key::Tab) {
        mode_ = GameMode::Explore;
        return;
    }
    const auto entries = inventory_entries();
    if (is_up(key)) {
        if (!entries.empty()) {
            inventory_selection_ =
                (inventory_selection_ - 1 +
                 static_cast<int>(entries.size())) %
                static_cast<int>(entries.size());
        }
        return;
    }
    if (is_down(key)) {
        if (!entries.empty()) {
            inventory_selection_ =
                (inventory_selection_ + 1) %
                static_cast<int>(entries.size());
        }
        return;
    }
    if (is_confirm(key) || is_right(key)) {
        use_inventory_item();
    }
}

// ---------------------------------------------------------------------------
// Pause and save/load
// ---------------------------------------------------------------------------

void Game::handle_pause_key(const KeyEvent& key) {
    constexpr int kPauseItems = 5;
    if (key.key == Key::Escape) {
        mode_ = GameMode::Explore;
        pause_message_.clear();
        return;
    }
    if (is_up(key)) {
        pause_selection_ = (pause_selection_ + kPauseItems - 1) % kPauseItems;
        return;
    }
    if (is_down(key)) {
        pause_selection_ = (pause_selection_ + 1) % kPauseItems;
        return;
    }
    if (!is_confirm(key)) {
        return;
    }
    switch (pause_selection_) {
    case 0:
        mode_ = GameMode::Explore;
        pause_message_.clear();
        break;
    case 1:
        if (save_progress()) {
            mode_ = GameMode::Explore;
            pause_message_.clear();
            publish_message("进度已保存。");
        } else {
            pause_message_ = "保存失败：" + last_error_;
        }
        break;
    case 2:
        if (!has_save()) {
            pause_message_ = "还没有存档。";
        } else if (load_progress()) {
            pause_message_.clear();
        } else {
            pause_message_ = "读取失败：" + last_error_;
        }
        break;
    case 3:
        mode_ = GameMode::Title;
        title_selection_ = 0;
        title_message_.clear();
        break;
    case 4:
        quit_requested_ = true;
        break;
    default:
        break;
    }
}

bool Game::save_progress() {
    last_error_.clear();
    if (!map_) {
        set_error("还没有进入任何地图。");
        return false;
    }
    if (event_running_ || (mode_ != GameMode::Explore &&
                           mode_ != GameMode::Pause)) {
        set_error("当前无法保存进度。");
        return false;
    }

    json::Value root = json::Value::object();
    root.set("format", json::Value(1));
    root.set("game_id", json::Value(data_->id));
    root.set("engine", json::Value("GlyphForge"));
    root.set("map", json::Value(map_id_));
    root.set("x", json::Value(player_.x));
    root.set("y", json::Value(player_.y));

    json::Value player = json::Value::object();
    player.set("name", json::Value(player_.name));
    player.set("hp", json::Value(player_.hp));
    player.set("max_hp", json::Value(player_.max_hp));
    player.set("atk", json::Value(player_.attack));
    player.set("def", json::Value(player_.defense));
    player.set("level", json::Value(player_.level));
    player.set("xp", json::Value(player_.xp));
    player.set("gold", json::Value(player_.gold));
    root.set("player", std::move(player));

    json::Value inventory = json::Value::object();
    for (const auto& [id, count] : inventory_) {
        if (count > 0) {
            inventory.set(id, json::Value(count));
        }
    }
    root.set("inventory", std::move(inventory));

    json::Value flags = json::Value::array();
    for (const auto& flag : flags_) {
        flags.push(json::Value(flag));
    }
    root.set("flags", std::move(flags));

    json::Value variables = json::Value::object();
    for (const auto& [name, value] : vars_) {
        variables.set(name, json::Value(value));
    }
    root.set("vars", std::move(variables));

    json::Value triggers = json::Value::array();
    for (const auto& trigger : fired_triggers_) {
        triggers.push(json::Value(trigger));
    }
    root.set("triggers", std::move(triggers));

    std::error_code error;
    const auto parent = save_path().parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, error);
    }
    if (error) {
        set_error("无法创建存档目录: " + error.message());
        return false;
    }
    const std::filesystem::path temporary =
        save_path().string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            set_error("无法写入存档文件。");
            return false;
        }
        const std::string text = json::dump(root, 2);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) {
            out.close();
            std::filesystem::remove(temporary, error);
            set_error("写入存档文件失败。");
            return false;
        }
    }
    std::filesystem::remove(save_path(), error);
    error.clear();
    std::filesystem::rename(temporary, save_path(), error);
    if (error) {
        std::filesystem::remove(temporary, error);
        set_error("无法完成存档写入: " + error.message());
        return false;
    }
    return true;
}

bool Game::load_progress() {
    last_error_.clear();
    std::error_code error;
    if (!std::filesystem::exists(save_path(), error)) {
        set_error("还没有存档。");
        return false;
    }
    std::string parse_error;
    auto root = json::parse_file(save_path(), &parse_error);
    if (!root) {
        set_error("存档格式错误：" + parse_error);
        return false;
    }
    if (!root->is_object()) {
        set_error("存档格式错误：顶层必须是对象。");
        return false;
    }
    const auto* game_id = root->find("game_id");
    if (!game_id || !game_id->is_string() ||
        game_id->as_string() != data_->id) {
        set_error("这个存档属于其他游戏。");
        return false;
    }
    const auto* map_value = root->find("map");
    if (!map_value || !map_value->is_string()) {
        set_error("存档缺少有效的地图信息。");
        return false;
    }
    const MapData* target = data_->map(map_value->as_string());
    if (!target) {
        set_error("存档引用了不存在的地图。");
        return false;
    }

    auto read_int = [&](const json::Value& object, const char* key, int& out) {
        const json::Value* value = object.find(key);
        if (!value || !value->is_number()) {
            return false;
        }
        const double number = value->as_double();
        if (!std::isfinite(number) || number != std::floor(number)) {
            return false;
        }
        out = value->as_int();
        return true;
    };

    int x = 0;
    int y = 0;
    if (!read_int(*root, "x", x) || !read_int(*root, "y", y) || x < 0 ||
        y < 0 || x >= target->width || y >= target->height) {
        set_error("存档中的位置无效。");
        return false;
    }
    const TileDef* tile = data_->tile_at(*target, x, y);
    if (!tile || !tile->walkable) {
        set_error("存档位置已经无法站立。");
        return false;
    }

    PlayerState loaded = PlayerState{};
    loaded.name = data_->player.name;
    loaded.glyph = data_->player.glyph;
    loaded.style = data_->player.style;
    loaded.level = 1;
    loaded.max_hp = data_->player.max_hp;
    loaded.hp = loaded.max_hp;
    loaded.attack = data_->player.attack;
    loaded.defense = data_->player.defense;
    loaded.gold = data_->player.gold;
    const json::Value* player_value = root->find("player");
    if (!player_value || !player_value->is_object()) {
        set_error("存档缺少玩家数据。");
        return false;
    }
    read_int(*player_value, "hp", loaded.hp);
    read_int(*player_value, "max_hp", loaded.max_hp);
    read_int(*player_value, "atk", loaded.attack);
    read_int(*player_value, "def", loaded.defense);
    read_int(*player_value, "level", loaded.level);
    read_int(*player_value, "xp", loaded.xp);
    read_int(*player_value, "gold", loaded.gold);
    if (loaded.max_hp < 1 || loaded.level < 1) {
        set_error("存档中的玩家数值无效。");
        return false;
    }
    loaded.hp = std::clamp(loaded.hp, 1, loaded.max_hp);
    loaded.attack = std::max(0, loaded.attack);
    loaded.defense = std::max(0, loaded.defense);
    loaded.xp = std::max(0, loaded.xp);
    loaded.gold = std::max(0, loaded.gold);
    loaded.x = x;
    loaded.y = y;

    std::map<std::string, int> loaded_inventory;
    if (const json::Value* inventory = root->find("inventory")) {
        if (!inventory->is_object()) {
            set_error("存档中的物品数据无效。");
            return false;
        }
        for (const auto& [id, count] : inventory->object_items()) {
            if (!count.is_number()) {
                set_error("存档中的物品数量无效。");
                return false;
            }
            const int amount = count.as_int();
            if (amount > 0 && data_->item(id)) {
                loaded_inventory[id] = amount;
            }
        }
    }

    std::set<std::string> loaded_flags;
    if (const json::Value* flags = root->find("flags")) {
        if (!flags->is_array()) {
            set_error("存档中的标记数据无效。");
            return false;
        }
        for (std::size_t i = 0; i < flags->size(); ++i) {
            if (!(*flags)[i].is_string()) {
                set_error("存档中的标记数据无效。");
                return false;
            }
            loaded_flags.insert((*flags)[i].as_string());
        }
    }
    std::map<std::string, int> loaded_vars;
    if (const json::Value* variables = root->find("vars")) {
        if (variables->is_object()) {
            for (const auto& [name, value] : variables->object_items()) {
                if (value.is_number()) {
                    loaded_vars[name] = value.as_int();
                }
            }
        }
    }
    std::set<std::string> loaded_triggers;
    if (const json::Value* triggers = root->find("triggers")) {
        if (triggers->is_array()) {
            for (std::size_t i = 0; i < triggers->size(); ++i) {
                if ((*triggers)[i].is_string()) {
                    loaded_triggers.insert((*triggers)[i].as_string());
                }
            }
        }
    }

    reset_runtime();
    player_ = std::move(loaded);
    map_id_ = target->id;
    map_ = target;
    inventory_ = std::move(loaded_inventory);
    flags_ = std::move(loaded_flags);
    vars_ = std::move(loaded_vars);
    fired_triggers_ = std::move(loaded_triggers);
    mode_ = GameMode::Explore;
    publish_message("已读取存档，继续冒险。");
    return true;
}

// ---------------------------------------------------------------------------
// Scripts
// ---------------------------------------------------------------------------

void Game::push_frame(const std::vector<Step>& steps) {
    if (!steps.empty()) {
        script_frames_.push_back(ScriptFrame{&steps, 0});
    }
}

void Game::start_script(const std::vector<Step>& steps) {
    if (steps.empty()) {
        return;
    }
    if (event_running_) {
        pending_scripts_.push_back(&steps);
        return;
    }
    script_frames_.clear();
    script_frames_.push_back(ScriptFrame{&steps, 0});
    event_running_ = true;
    script_guard_ = 0;
    process_script();
}

void Game::queue_script(const std::vector<Step>& steps) {
    if (steps.empty()) {
        return;
    }
    if (event_running_) {
        pending_scripts_.push_back(&steps);
    } else {
        start_script(steps);
    }
}

void Game::process_script() {
    if (!event_running_) {
        return;
    }
    while (event_running_) {
        if (++script_guard_ > 20000) {
            publish_message("脚本执行步数过多，已中止当前事件。");
            script_frames_.clear();
            pending_scripts_.clear();
            event_running_ = false;
            mode_ = GameMode::Explore;
            return;
        }
        if (script_frames_.empty()) {
            complete_event();
            return;
        }
        ScriptFrame& frame = script_frames_.back();
        if (frame.index >= frame.steps->size()) {
            script_frames_.pop_back();
            continue;
        }
        const Step& step = (*frame.steps)[frame.index++];
        execute_step(step);
        if (mode_ == GameMode::Dialogue || mode_ == GameMode::Choice ||
            mode_ == GameMode::Battle || mode_ == GameMode::Ending) {
            return;
        }
    }
}

void Game::execute_step(const Step& step) {
    switch (step.op) {
    case StepOp::Say:
        open_dialogue(step);
        break;
    case StepOp::Log:
        publish_message(step.text);
        break;
    case StepOp::Choice: {
        choice_step_ = &step;
        choice_selection_ = 0;
        mode_ = GameMode::Choice;
        break;
    }
    case StepOp::If:
        if (check_condition(step.condition)) {
            push_frame(step.then_steps);
        } else {
            push_frame(step.else_steps);
        }
        break;
    case StepOp::Set:
        if (step.boolean) {
            flags_.insert(step.key);
        } else {
            flags_.erase(step.key);
        }
        break;
    case StepOp::SetVar:
        vars_[step.key] = step.amount;
        break;
    case StepOp::AddVar:
        vars_[step.key] += step.amount;
        break;
    case StepOp::Give:
        inventory_[step.item] += step.count;
        if (const ItemDef* item = data_->item(step.item)) {
            publish_message("获得「" + item->name + "」x" +
                            std::to_string(step.count) + "。");
        }
        break;
    case StepOp::Take: {
        auto it = inventory_.find(step.item);
        if (it != inventory_.end()) {
            it->second -= step.count;
            if (const ItemDef* item = data_->item(step.item)) {
                publish_message("失去「" + item->name + "」x" +
                                std::to_string(step.count) + "。");
            }
            if (it->second <= 0) {
                inventory_.erase(it);
            }
        }
        break;
    }
    case StepOp::Heal: {
        const int before = player_.hp;
        player_.hp = std::min(player_.max_hp, player_.hp + step.amount);
        publish_message("恢复了 " + std::to_string(player_.hp - before) +
                        " 点生命。");
        break;
    }
    case StepOp::Damage: {
        player_.hp = std::max(1, player_.hp - step.amount);
        publish_message("受到了 " + std::to_string(step.amount) + " 点伤害。");
        break;
    }
    case StepOp::Gold:
        player_.gold += step.amount;
        publish_message("获得了 " + std::to_string(step.amount) + " 枚金币。");
        break;
    case StepOp::Teleport:
        enter_map(step.map, step.x, step.y, true);
        break;
    case StepOp::Battle:
        start_battle(step);
        break;
    case StepOp::Ending:
        ending_title_ = step.title;
        ending_text_ = step.text;
        script_frames_.clear();
        pending_scripts_.clear();
        event_running_ = false;
        mode_ = GameMode::Ending;
        break;
    }
}

void Game::complete_event() {
    event_running_ = false;
    script_frames_.clear();
    if (!pending_scripts_.empty()) {
        const std::vector<Step>* next = pending_scripts_.front();
        pending_scripts_.erase(pending_scripts_.begin());
        start_script(*next);
        return;
    }
    if (mode_ == GameMode::Title || mode_ == GameMode::Ending) {
        return;
    }
    mode_ = GameMode::Explore;
}

void Game::open_dialogue(const Step& step) {
    dialogue_ = DialogueState{};
    dialogue_.speaker = step.speaker;
    const int box_width =
        std::clamp(viewport_width_ - 8, 36, 66);
    const int text_width = std::max(10, box_width - 4);
    const auto lines = wrap_text(step.text, text_width);
    constexpr int kRowsPerPage = 3;
    std::string page;
    int row = 0;
    for (const auto& line : lines) {
        if (row == kRowsPerPage) {
            dialogue_.pages.push_back(page);
            page.clear();
            row = 0;
        }
        if (!page.empty()) {
            page.push_back('\n');
        }
        page += line;
        ++row;
    }
    if (!page.empty() || dialogue_.pages.empty()) {
        dialogue_.pages.push_back(page);
    }
    dialogue_.page = 0;
    mode_ = GameMode::Dialogue;
}

void Game::close_dialogue() {
    dialogue_ = DialogueState{};
    if (!event_running_) {
        mode_ = GameMode::Explore;
        return;
    }
    mode_ = GameMode::Explore;
    process_script();
}

void Game::choose_option(std::size_t index) {
    const Step* step = choice_step_;
    choice_step_ = nullptr;
    mode_ = GameMode::Explore;
    if (!step || index >= step->options.size()) {
        process_script();
        return;
    }
    push_frame(step->options[index].steps);
    process_script();
}

// ---------------------------------------------------------------------------
// Battle
// ---------------------------------------------------------------------------

void Game::battle_add_log(std::string message) {
    battle_.log.push_back(one_line(std::move(message)));
    constexpr std::size_t kMaxBattleLog = 5;
    if (battle_.log.size() > kMaxBattleLog) {
        battle_.log.erase(battle_.log.begin(),
                          battle_.log.end() - kMaxBattleLog);
    }
}

int Game::xp_to_next_level() const {
    return 10 + (std::max(1, player_.level) - 1) * 10;
}

void Game::grant_xp(int amount) {
    if (amount <= 0) {
        return;
    }
    player_.xp += amount;
    int levels = 0;
    while (player_.xp >= xp_to_next_level() && levels < 50) {
        player_.xp -= xp_to_next_level();
        ++player_.level;
        player_.max_hp += 4;
        player_.hp += 4;
        ++player_.attack;
        ++player_.defense;
        ++levels;
        battle_add_log("等级提升！现在是 Lv." +
                       std::to_string(player_.level) + "。");
    }
}

void Game::grant_rewards(const EnemyDef& enemy) {
    player_.gold += enemy.gold;
    battle_add_log("获得 " + std::to_string(enemy.gold) + " 枚金币" +
                   xp_reward_text(enemy.xp) + "。");
    grant_xp(enemy.xp);
    if (!enemy.drop_item.empty() && data_->item(enemy.drop_item)) {
        if (static_cast<int>(rng_below(100)) < enemy.drop_chance) {
            inventory_[enemy.drop_item] += enemy.drop_count;
            battle_add_log("拾获「" + data_->item(enemy.drop_item)->name +
                           "」x" + std::to_string(enemy.drop_count) + "。");
        }
    }
    flags_.insert("defeated:" + enemy.id);
}

void Game::start_battle(const Step& step) {
    const EnemyDef* enemy = data_->enemy(step.enemy);
    if (!enemy) {
        publish_message("未知的敌人：" + step.enemy);
        return;
    }
    battle_ = BattleState{};
    battle_.active = true;
    battle_.enemy_id = enemy->id;
    battle_.enemy_name = enemy->name;
    battle_.enemy_glyph = enemy->glyph;
    battle_.enemy_style = enemy->style;
    battle_.enemy_hp = enemy->hp;
    battle_.enemy_max_hp = enemy->hp;
    battle_.enemy_atk = enemy->atk;
    battle_.enemy_defense = enemy->defense;
    battle_.selection = 0;
    battle_source_ = &step;
    mode_ = GameMode::Battle;
    battle_add_log(enemy->intro.empty()
                       ? "「" + enemy->name + "」挡住了去路！"
                       : enemy->intro);
}

void Game::battle_enemy_turn() {
    if (battle_.awaiting_finish || battle_.enemy_hp <= 0) {
        return;
    }
    int damage = std::max(1, battle_.enemy_atk - player_.defense +
                                 static_cast<int>(rng_below(3)) - 1);
    if (battle_.guarding) {
        damage = std::max(1, (damage + 1) / 2);
    }
    player_.hp -= damage;
    battle_add_log("「" + battle_.enemy_name + "」攻击，你受到 " +
                   std::to_string(damage) + " 点伤害。");
    if (player_.hp <= 0) {
        player_.hp = 0;
        battle_lose();
    }
}

void Game::battle_attack() {
    if (!battle_.active || battle_.awaiting_finish) {
        return;
    }
    const int damage =
        std::max(1, player_.attack - battle_.enemy_defense +
                        static_cast<int>(rng_below(3)) - 1);
    battle_.enemy_hp = std::max(0, battle_.enemy_hp - damage);
    battle_add_log("你发动攻击，造成 " + std::to_string(damage) + " 点伤害。");
    if (battle_.enemy_hp <= 0) {
        battle_win();
    } else {
        battle_enemy_turn();
    }
}

void Game::battle_guard() {
    if (!battle_.active || battle_.awaiting_finish) {
        return;
    }
    battle_.guarding = true;
    battle_add_log("你稳住重心，准备防御。");
    battle_enemy_turn();
    battle_.guarding = false;
}

void Game::battle_item() {
    if (!battle_.active || battle_.awaiting_finish) {
        return;
    }
    const ItemDef* chosen = nullptr;
    for (const auto& [id, count] : inventory_) {
        (void)id;
        if (count <= 0) {
            continue;
        }
        const ItemDef* item = data_->item(id);
        if (item && item->heal > 0) {
            chosen = item;
            break;
        }
    }
    if (!chosen) {
        battle_add_log("你没有可用的回复道具。");
        return;
    }
    std::string message;
    if (!apply_item_heal(*chosen, &message)) {
        battle_add_log(message);
        return;
    }
    auto it = inventory_.find(chosen->id);
    if (it != inventory_.end()) {
        --it->second;
        if (it->second <= 0) {
            inventory_.erase(it);
        }
    }
    battle_add_log(message);
    battle_enemy_turn();
}

void Game::battle_flee() {
    if (!battle_.active || battle_.awaiting_finish) {
        return;
    }
    if (rng_below(100) < 60) {
        battle_.result = BattleResult::Fled;
        battle_.awaiting_finish = true;
        battle_add_log("你找准空隙，成功逃离了战斗。");
    } else {
        battle_add_log("逃跑失败！");
        battle_enemy_turn();
    }
}

void Game::battle_win() {
    battle_.result = BattleResult::Win;
    battle_.awaiting_finish = true;
    battle_add_log("「" + battle_.enemy_name + "」被击败了！");
    if (const EnemyDef* enemy = data_->enemy(battle_.enemy_id)) {
        if (!enemy->defeat_text.empty()) {
            battle_add_log(enemy->defeat_text);
        }
        grant_rewards(*enemy);
    }
}

void Game::battle_lose() {
    battle_.result = BattleResult::Lose;
    battle_.awaiting_finish = true;
    battle_add_log("你倒下了……");
}

void Game::finish_battle() {
    const BattleResult result = battle_.result;
    const Step* source = battle_source_;
    battle_ = BattleState{};
    battle_source_ = nullptr;
    mode_ = GameMode::Explore;

    const std::vector<Step>* outcome = nullptr;
    if (result == BattleResult::Win && source) {
        outcome = &source->on_win;
    } else if (result == BattleResult::Lose) {
        if (source && !source->on_lose.empty()) {
            player_.hp = std::max(1, player_.hp);
            outcome = &source->on_lose;
        } else {
            const int lost_gold = player_.gold / 4;
            player_.gold -= lost_gold;
            player_.hp = player_.max_hp;
            script_frames_.clear();
            pending_scripts_.clear();
            event_running_ = false;
            enter_map(data_->start_map, data_->start_pos.x,
                      data_->start_pos.y, true);
            publish_message("你在旅店中醒来，失去了 " +
                            std::to_string(lost_gold) + " 枚金币。");
            return;
        }
    } else if (result == BattleResult::Fled && source) {
        outcome = &source->on_flee;
    }

    if (outcome && !outcome->empty()) {
        if (event_running_) {
            push_frame(*outcome);
        } else {
            script_frames_.clear();
            script_frames_.push_back(ScriptFrame{outcome, 0});
            event_running_ = true;
            script_guard_ = 0;
        }
    }
    if (event_running_) {
        process_script();
    }
}

void Game::handle_battle_key(const KeyEvent& key) {
    if (!battle_.active) {
        mode_ = GameMode::Explore;
        return;
    }
    if (battle_.awaiting_finish) {
        if (is_confirm(key) || key.key == Key::Escape) {
            finish_battle();
        }
        return;
    }
    if (key.key == Key::Up || key.key == Key::Left) {
        battle_.selection = (battle_.selection + 3) % 4;
        return;
    }
    if (key.key == Key::Down || key.key == Key::Right) {
        battle_.selection = (battle_.selection + 1) % 4;
        return;
    }
    if (!is_confirm(key)) {
        return;
    }
    switch (battle_.selection) {
    case 0:
        battle_attack();
        break;
    case 1:
        battle_guard();
        break;
    case 2:
        battle_item();
        break;
    case 3:
        battle_flee();
        break;
    default:
        break;
    }
}

} // namespace gf
