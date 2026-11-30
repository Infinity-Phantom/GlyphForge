// GlyphForge - game session: title, exploration, dialogue, battles, menus.
#pragma once

#include "action.hpp"
#include "battle.hpp"
#include "content.hpp"
#include "profile.hpp"
#include "save.hpp"
#include "script.hpp"
#include "ui/canvas.hpp"
#include "ui/terminal.hpp"

#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game {

enum class SessionState {
    Title,
    ClassSelect,
    Explore,
    Pause,
    Inventory,
    Status,
    Stats,
    Skills,
    Achievements,
    SaveMenu,
    LoadMenu,
    Info,
    Dialogue,
    Choice,
    Wait,
    Battle,
    CommandOutput,
    Ending,
};

struct MusicCommand {
    enum class Kind { Play, Stop };
    Kind kind = Kind::Stop;
    std::string name;
};

struct TrustPolicy {
    bool exec = false;
    bool files_read = false;
    bool files_write = false;
};

struct SessionConfig {
    const Package* package = nullptr;
    const std::map<std::string, script::ProgramPtr, std::less<>>* programs =
        nullptr;
    TrustPolicy trust;
    std::filesystem::path saves_root = "saves";
    Theme theme = Theme::Dark;
    bool instant_text = false;
    std::uint32_t seed = 0;
};

struct PlayerState {
    std::string name = "Wanderer";
    std::string glyph = "@";
    int level = 1;
    int hp = 60;
    int max_hp = 60;
    int mp = 20;
    int max_mp = 20;
    int atk = 8;
    int def = 4;
    int speed = 5;
    int gold = 0;
    int xp = 0;
};

class Session : public script::EvalContext {
public:
    explicit Session(SessionConfig config);
    ~Session() override;
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void new_game();
    bool continue_latest();
    void action(Action action);
    void tick(int elapsed_ms);
    void draw(Canvas& canvas) const;

    // Mouse input in terminal cell coordinates. Hover highlights the map tile
    // under the cursor; a left click starts BFS auto-walk.
    void mouse_move(int x, int y);
    void mouse_click(int x, int y);
    void mouse_leave();

    bool quit_requested() const { return quit_requested_; }
    bool scenario_menu_requested() const { return scenario_menu_requested_; }
    bool consume_theme_change();
    Theme theme() const { return theme_; }
    void set_theme(Theme theme) { theme_ = theme; }
    std::optional<MusicCommand> take_music_command();
    bool has_saves() const;

    const Package& package() const { return *package_; }
    SessionState state() const { return state_; }
    const PlayerState& player() const { return player_; }
    const MapDef& current_map() const { return *map_; }
    int player_x() const { return px_; }
    int player_y() const { return py_; }
    Facing facing() const { return facing_; }
    std::int64_t playtime_ms() const { return playtime_ms_; }
    bool script_active() const { return script_active_; }
    const std::map<std::string, script::Value, std::less<>>& flags() const {
        return flags_;
    }
    int inventory_count(std::string_view item_id) const;
    const std::string& last_battle_result() const {
        return last_battle_result_;
    }
    const ProgressionState& progression() const { return progression_; }
    const ProfileData& profile() const { return profile_; }
    const std::vector<std::string>& party() const { return party_actor_ids_; }
    bool battle_active() const { return battle_ != nullptr; }

    // Stable, machine-readable snapshot (used by --replay test harnesses).
    std::string debug_snapshot() const;

    // script::EvalContext
    script::Value get_variable(std::string_view path) const override;
    void set_variable(std::string_view path, const script::Value& value) override;
    std::int64_t random_int(std::int64_t minimum,
                            std::int64_t maximum) const override;

private:
    // --- menus ------------------------------------------------------------
    enum class MenuOrigin { Title, Pause, Explore };
    enum class TitleItem { NewGame, Continue, Load, Info, Change, Quit };

    struct TitleEntry {
        TitleItem item;
        std::string label;
        bool enabled;
    };
    std::vector<TitleEntry> title_menu() const;

    enum class PauseItem {
        Resume,
        Inventory,
        Skills,
        Achievements,
        Stats,
        Status,
        Save,
        Load,
        Theme,
        Language,
        Info,
        Title
    };
    struct PauseEntry {
        PauseItem item;
        std::string label;
        bool enabled;
    };
    std::vector<PauseEntry> pause_menu() const;

    // --- script runtime ---------------------------------------------------
    struct ScriptFrame {
        script::ProgramPtr program;
        std::size_t pc = 0;
    };

    void start_script(const std::string& path);
    void end_script();
    void run_script();
    bool execute(const script::Instruction& instruction);
    bool runtime_error(std::string_view message);
    script::Value eval(const script::ExprPtr& expression) const;
    std::string render_text(const script::TextTemplate& text) const;

    // --- world ------------------------------------------------------------
    void reset_world();
    void start_new_game_with_class(std::string_view class_id);
    void enter_map(const std::string& map_id, int x, int y, Facing facing,
                   bool run_on_enter);
    void try_move(Facing direction);
    void after_move();
    void fire_enter_trigger();
    void fire_on_enter();
    void interact();
    bool trigger_fired(const std::string& map_id, const std::string& id) const;
    void mark_trigger_fired(const std::string& map_id, const std::string& id);

    // --- progression/player ----------------------------------------------
    void recalc_player_stats(bool heal_to_full);
    void clamp_player();
    int add_item(std::string_view item_id, int count);
    int remove_item(std::string_view item_id, int count);
    bool use_consumable(const ItemDef& item);
    bool equip_item(std::string_view item_id, std::string* error);
    bool unequip_slot(EquipSlot slot, std::string* error);
    std::vector<std::pair<const ItemDef*, int>> inventory_list() const;
    std::vector<const SkillDef*> battle_skills() const;
    void gain_xp(int amount);
    void sync_profile();
    void save_profile();
    void add_step();

    // --- dialogue/choice --------------------------------------------------
    void advance_dialogue();
    void choose_option(int index);
    void reveal_dialogue();

    // --- battle -----------------------------------------------------------
    BattleSetup build_battle_setup(std::string_view enemy_or_encounter,
                                   std::string* error);
    void start_battle(std::string_view enemy_or_encounter);
    void finish_battle();
    void battle_rewards();

    // --- dangerous actions ------------------------------------------------
    void perform_exec(const std::string& command);
    void perform_read_file(const std::string& path,
                           const std::string& target);
    void perform_write_file(const std::string& path,
                            const std::string& content);

    // --- save/load --------------------------------------------------------
    bool save_game(int slot);
    bool load_game(int slot);
    json::Value build_save_json() const;
    std::expected<void, std::string> apply_save_json(const json::Value& root);
    void refresh_slots();
    std::string slot_line(const SaveSlotInfo& info) const;

    // --- music/toasts -----------------------------------------------------
    void queue_music(std::string name);
    void queue_stop_music();
    void push_toast(std::string text);

    // --- screen handlers --------------------------------------------------
    void action_title(Action action);
    void action_class_select(Action action);
    void action_explore(Action action);
    void action_pause(Action action);
    void action_inventory(Action action);
    void action_skills(Action action);
    void action_achievements(Action action);
    void action_stats(Action action);
    void action_status(Action action);
    void action_save_menu(Action action);
    void action_load_menu(Action action);
    void action_info(Action action);
    void action_dialogue(Action action);
    void action_choice(Action action);
    void action_battle(Action action);
    void action_output(Action action);
    void action_ending(Action action);
    void toggle_theme();

    std::string state_name() const;
    void open_info(MenuOrigin origin);
    void open_save(MenuOrigin origin);
    void open_load(MenuOrigin origin);
    void close_submenu();

    // --- mouse/pathfinding -----------------------------------------------
    std::optional<std::pair<int, int>> tile_from_screen(int x, int y) const;
    std::vector<std::pair<int, int>> find_path(
        std::pair<int, int> start, std::pair<int, int> goal) const;
    void start_auto_walk(std::pair<int, int> goal);
    void tick_auto_walk(int elapsed_ms);

    // --- rendering (render.cpp) -------------------------------------------
    void draw_title(Canvas& canvas) const;
    void draw_class_select(Canvas& canvas) const;
    void draw_explore(Canvas& canvas) const;
    void draw_map_view(Canvas& canvas, int top, int height,
                       bool with_player) const;
    void draw_dialogue(Canvas& canvas) const;
    void draw_choice(Canvas& canvas) const;
    void draw_pause(Canvas& canvas) const;
    void draw_inventory(Canvas& canvas) const;
    void draw_status(Canvas& canvas) const;
    void draw_stats(Canvas& canvas) const;
    void draw_skills(Canvas& canvas) const;
    void draw_achievements(Canvas& canvas) const;
    void draw_save_menu(Canvas& canvas) const;
    void draw_load_menu(Canvas& canvas) const;
    void draw_info(Canvas& canvas) const;
    void draw_battle(Canvas& canvas) const;
    void draw_output(Canvas& canvas) const;
    void draw_ending(Canvas& canvas) const;
    void draw_toasts(Canvas& canvas) const;
    void draw_menu(Canvas& canvas, int x, int y, int width,
                   const std::vector<std::string>& entries, int selected,
                   bool enabled_all = true) const;

    // --- data -------------------------------------------------------------
    struct DialogueData {
        std::string speaker;
        std::string text;
        std::string rendered;
        double visible = 0.0;
        std::size_t total_chars = 0;
    };

    struct ChoiceData {
        std::string prompt;
        std::vector<script::ChoiceOption> options;
        int selected = 0;
    };

    struct OutputData {
        std::string command;
        std::string text;
        int exit_code = 0;
        int scroll = 0;
        bool blocked = false;
    };

    struct EndingData {
        std::string message;
    };

    struct Toast {
        std::string text;
        int remaining_ms = 0;
    };

    SessionConfig config_;
    const Package* package_ = nullptr;
    std::map<std::string, script::ProgramPtr, std::less<>> programs_;
    SaveStore store_;
    ProfileStore profile_store_;
    ProfileData profile_;
    Theme theme_ = Theme::Dark;
    std::mt19937 rng_;

    SessionState state_ = SessionState::Title;
    PlayerState player_;
    ProgressionState progression_;
    std::vector<std::string> party_actor_ids_;
    const MapDef* map_ = nullptr;
    int px_ = 0;
    int py_ = 0;
    Facing facing_ = Facing::Down;
    std::int64_t playtime_ms_ = 0;
    std::uint64_t step_counter_ = 0;

    std::map<std::string, script::Value, std::less<>> flags_;
    std::map<std::string, script::Value, std::less<>> vars_;
    std::map<std::string, int, std::less<>> inventory_;
    std::set<std::string, std::less<>> fired_triggers_;

    bool script_active_ = false;
    std::vector<ScriptFrame> frames_;
    bool script_yielded_ = false;
    std::string script_start_path_;

    DialogueData dialogue_;
    ChoiceData choice_;
    std::unique_ptr<TacticalBattle> battle_;
    OutputData output_;
    EndingData ending_;
    int wait_remaining_ms_ = 0;

    std::string last_battle_result_;
    int last_battle_rounds_ = 0;
    int last_battle_damage_dealt_ = 0;
    int last_battle_damage_taken_ = 0;
    int exec_exit_ = -1;
    bool fs_ok_ = false;

    std::string current_music_;
    std::optional<MusicCommand> pending_music_;
    std::string music_before_battle_;

    std::vector<Toast> toasts_;
    std::vector<SaveSlotInfo> slot_cache_;
    int title_index_ = 0;
    int class_index_ = 0;
    int pause_index_ = 0;
    int inventory_index_ = 0;
    int skills_index_ = 0;
    int skills_scroll_ = 0;
    int achievements_scroll_ = 0;
    int save_index_ = 0;
    int load_index_ = 0;
    int info_scroll_ = 0;
    MenuOrigin detail_origin_ = MenuOrigin::Pause;
    MenuOrigin save_origin_ = MenuOrigin::Pause;
    MenuOrigin load_origin_ = MenuOrigin::Pause;
    MenuOrigin info_origin_ = MenuOrigin::Title;
    bool quit_requested_ = false;
    bool scenario_menu_requested_ = false;
    bool theme_changed_ = false;

    // Mouse/auto-walk. The viewport cache is written by draw_map_view().
    std::optional<std::pair<int, int>> hover_tile_;
    std::deque<std::pair<int, int>> walk_path_;
    int walk_timer_ms_ = 0;
    bool mouse_active_ = false;
    mutable int view_top_ = 1;
    mutable int view_left_ = 0;
    mutable int view_width_ = 0;
    mutable int view_height_ = 0;
    mutable int view_origin_x_ = 0;
    mutable int view_origin_y_ = 0;
};

} // namespace gf::game
