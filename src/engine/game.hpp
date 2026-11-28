#pragma once

#include "canvas.hpp"
#include "content.hpp"
#include "terminal.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace gf {

enum class GameMode {
    Title,
    Explore,
    Dialogue,
    Choice,
    Battle,
    Inventory,
    Pause,
    Ending,
};

enum class BattleResult { None, Win, Lose, Fled };

struct PlayerState {
    std::string name;
    std::string glyph = "@";
    Style style;
    int x = 0;
    int y = 0;
    int hp = 20;
    int max_hp = 20;
    int attack = 4;
    int defense = 1;
    int level = 1;
    int xp = 0;
    int gold = 0;
    int facing_x = 0;
    int facing_y = 1;
};

struct DialogueState {
    std::string speaker;
    std::vector<std::string> pages;
    std::size_t page = 0;
};

struct BattleState {
    bool active = false;
    std::string enemy_id;
    std::string enemy_name;
    std::string enemy_glyph;
    Style enemy_style;
    int enemy_hp = 0;
    int enemy_max_hp = 0;
    int enemy_atk = 0;
    int enemy_defense = 0;
    int selection = 0;
    bool guarding = false;
    bool awaiting_finish = false;
    BattleResult result = BattleResult::None;
    std::vector<std::string> log;
};

class Game {
public:
    explicit Game(std::shared_ptr<GameData> data,
                  std::filesystem::path save_dir = "saves");

    void set_viewport(int width, int height);
    int viewport_width() const { return viewport_width_; }
    int viewport_height() const { return viewport_height_; }
    void set_random_seed(std::uint32_t seed);

    void start_new();
    void handle_key(const KeyEvent& key);
    void draw(Canvas& canvas) const;

    bool quit_requested() const { return quit_requested_; }
    bool has_save() const;
    bool save_progress();
    bool load_progress();
    std::filesystem::path save_path() const;
    const std::string& last_error() const { return last_error_; }

    GameMode mode() const { return mode_; }
    const GameData& data() const { return *data_; }
    const PlayerState& player() const { return player_; }
    const MapData* map() const { return map_; }
    const std::string& map_id() const { return map_id_; }
    const std::vector<std::string>& messages() const { return log_; }
    const std::set<std::string>& fired_triggers() const { return fired_triggers_; }
    const DialogueState& dialogue() const { return dialogue_; }
    const BattleState& battle() const { return battle_; }
    int title_selection() const { return title_selection_; }
    int inventory_selection() const { return inventory_selection_; }
    bool event_running() const { return event_running_; }
    bool flag_set(std::string_view flag) const;
    int variable(std::string_view name) const;
    int item_count(std::string_view id) const;

private:
    struct ScriptFrame {
        const std::vector<Step>* steps = nullptr;
        std::size_t index = 0;
    };

    // ---- input ----
    void handle_title_key(const KeyEvent& key);
    void handle_explore_key(const KeyEvent& key);
    void handle_dialogue_key(const KeyEvent& key);
    void handle_choice_key(const KeyEvent& key);
    void handle_battle_key(const KeyEvent& key);
    void handle_inventory_key(const KeyEvent& key);
    void handle_pause_key(const KeyEvent& key);
    void handle_ending_key(const KeyEvent& key);

    void move_player(int dx, int dy);
    void interact();
    bool entity_blocks(int x, int y) const;
    const EntityDef* entity_at(int x, int y, bool visible_only) const;
    const MapData* current_map() const { return map_; }

    void publish_message(std::string message);
    void open_inventory();
    void use_inventory_item();

    // ---- maps ----
    bool enter_map(const std::string& id, int x, int y, bool announce);
    bool is_entity_visible(const EntityDef& entity) const;
    bool check_condition(const Condition& condition) const;
    bool check_condition(const std::optional<Condition>& condition,
                         bool default_value) const;
    const ExitDef* exit_at(int x, int y) const;
    void fire_triggers_at_player();
    bool trigger_key_fired(const std::string& key) const;

    // ---- scripts ----
    void start_script(const std::vector<Step>& steps);
    void queue_script(const std::vector<Step>& steps);
    void process_script();
    void complete_event();
    void execute_step(const Step& step);
    void open_dialogue(const Step& step);
    void close_dialogue();
    void choose_option(std::size_t index);
    void push_frame(const std::vector<Step>& steps);

    // ---- battle ----
    void start_battle(const Step& step);
    void battle_attack();
    void battle_guard();
    void battle_item();
    void battle_flee();
    void battle_enemy_turn();
    void battle_add_log(std::string message);
    void battle_win();
    void battle_lose();
    void finish_battle();
    void grant_rewards(const EnemyDef& enemy);
    void grant_xp(int amount);
    int xp_to_next_level() const;

    // ---- save/load ----
    void reset_runtime();
    void set_error(std::string message);

    // ---- drawing ----
    void draw_title(Canvas& canvas) const;
    void draw_world(Canvas& canvas) const;
    void draw_status_bar(Canvas& canvas) const;
    void draw_map_panel(Canvas& canvas) const;
    void draw_message_and_hints(Canvas& canvas) const;
    void draw_dialogue_overlay(Canvas& canvas) const;
    void draw_choice_overlay(Canvas& canvas) const;
    void draw_battle_overlay(Canvas& canvas) const;
    void draw_inventory_overlay(Canvas& canvas) const;
    void draw_pause_overlay(Canvas& canvas) const;
    void draw_ending_overlay(Canvas& canvas) const;
    void draw_too_small(Canvas& canvas) const;

    Style make_style(Color fg, Color bg) const;
    Style panel_style() const;
    void draw_centered(Canvas& canvas, int y, std::string_view text,
                       const Style& style) const;
    std::string progress_bar(int value, int maximum, int width) const;
    std::string hp_bar(int value, int maximum) const;

    // ---- helpers ----
    std::vector<std::pair<const ItemDef*, int>> inventory_entries() const;
    bool apply_item_heal(const ItemDef& item, std::string* message);
    void next_title_selection(int direction);
    int title_item_count() const;
    bool title_item_enabled(int index) const;
    std::string save_game_id() const;
    std::uint32_t rng_below(std::uint32_t upper);

    std::shared_ptr<GameData> data_;
    std::filesystem::path save_dir_;
    PlayerState player_;
    std::string map_id_;
    const MapData* map_ = nullptr;
    std::map<std::string, int> inventory_;
    std::set<std::string> flags_;
    std::map<std::string, int> vars_;
    std::set<std::string> fired_triggers_;
    std::vector<std::string> log_;
    std::string last_error_;

    GameMode mode_ = GameMode::Title;
    int title_selection_ = 0;
    std::string title_message_;
    int pause_selection_ = 0;
    std::string pause_message_;
    int inventory_selection_ = 0;
    std::string inventory_message_;

    DialogueState dialogue_;
    const Step* choice_step_ = nullptr;
    int choice_selection_ = 0;
    const Step* battle_source_ = nullptr;
    BattleState battle_;

    std::string ending_title_;
    std::string ending_text_;

    std::vector<ScriptFrame> script_frames_;
    std::vector<const std::vector<Step>*> pending_scripts_;
    bool event_running_ = false;
    int script_guard_ = 0;

    int viewport_width_ = 80;
    int viewport_height_ = 24;
    bool quit_requested_ = false;
    std::mt19937 rng_;
};

} // namespace gf
