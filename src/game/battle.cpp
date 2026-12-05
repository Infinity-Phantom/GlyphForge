// GlyphForge - tactical grid battle: initiative, movement, skills, items,
// custom enemy AI, flee/disengage and the full-screen battle UI.
//
// The battle is self-contained: it never touches Package/content.cpp. Session
// resolves all content pointers into BattleSetup (BattleUnitSpec + EnemyDef
// AiRules + SkillDef) and supplies optional item list/consume hooks.
#include "battle.hpp"

#include "core/lang.hpp"
#include "core/utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <deque>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game {
namespace {

// --- Tunables --------------------------------------------------------------

constexpr int kAiDelayMs = 350;      // delay before an AI unit acts
constexpr int kMaxGridSide = 256;    // reject absurd grids
constexpr int kGridOriginX = 2;      // canvas column of grid cell (0,0)
constexpr int kGridOriginY = 2;      // canvas row of grid cell (0,0)
constexpr int kLogBoxHeight = 5;     // log panel height (3 text lines)
constexpr std::size_t kMaxLogEntries = 200;

constexpr int kBfsDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
constexpr int kBfsDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

// --- Small helpers ---------------------------------------------------------

int wrap_index(int value, int count) {
    if (count <= 0) {
        return 0;
    }
    value %= count;
    if (value < 0) {
        value += count;
    }
    return value;
}

int sign_of(int value) {
    return value > 0 ? 1 : (value < 0 ? -1 : 0);
}

int abs_int(int value) {
    return value < 0 ? -value : value;
}

int distance_between(int ax, int ay, int bx, int by) {
    return std::max(abs_int(ax - bx), abs_int(ay - by)); // Chebyshev
}

std::string lower_copy(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

bool is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_ident_char(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9') || c == '.';
}

std::string clip_text(std::string_view text, int width) {
    if (width <= 0) {
        return {};
    }
    return truncate_to_width(text, width);
}

Style ink_style(const std::optional<Rgb>& color, bool bold = false,
                bool underline = false) {
    Style style;
    style.bold = bold;
    style.underline = underline;
    if (color) {
        style.fg = *color;
    }
    return style;
}

// Localization with an English fallback so the battle screen is readable even
// before lang/*.json ships the battle.* keys.
std::string tr_or(std::string_view key, std::string_view fallback) {
    const std::string value = tr(key);
    return value == key ? std::string(fallback) : value;
}

template <typename... Args>
std::string trf_or(std::string_view key, std::string_view fallback,
                   Args&&... args) {
    std::string pattern = tr_or(key, fallback);
    try {
        return std::vformat(pattern, std::make_format_args(args...));
    } catch (...) {
        return pattern;
    }
}

std::string skill_display_name(const SkillDef& skill) {
    return skill.name.empty() ? skill.id : skill.name;
}

std::string item_display_name(const ItemDef& item) {
    return item.name.empty() ? item.id : item.name;
}

// --- Battle data -----------------------------------------------------------

enum class Phase { Move, Menu, Skills, Items, Target, EnemyWait, Finished };
enum class TargetMode { Attack, Skill };
enum class LogKind { Info, Turn, Damage, Heal, System };

struct LogEntry {
    std::string text;
    LogKind kind = LogKind::Info;
};

struct Unit {
    std::string name;
    std::string glyph;
    std::string color;
    bool party = false;
    bool player_controlled = false;
    int max_hp = 1;
    int hp = 1;
    int max_mp = 0;
    int mp = 0;
    int atk = 0;
    int def = 0;
    int speed = 5;
    int move = 3;
    int range = 1;
    std::vector<const SkillDef*> skills;
    std::vector<int> cooldowns; // parallel to `skills`
    const EnemyDef* enemy = nullptr;
    int x = 0;
    int y = 0;
    bool defending = false;

    bool alive() const { return hp > 0; }
};

struct AiDecision {
    enum class Kind { Attack, Skill, Move, Flee, Wait };

    Kind kind = Kind::Wait;
    int target = -1;
    const SkillDef* skill = nullptr;
};

long long hp_percent(const Unit& unit) {
    if (unit.max_hp <= 0) {
        return 0;
    }
    return static_cast<long long>(unit.hp) * 100 / unit.max_hp;
}

long long mp_percent(const Unit& unit) {
    if (unit.max_mp <= 0) {
        return 0;
    }
    return static_cast<long long>(unit.mp) * 100 / unit.max_mp;
}

// --- Self-contained AI condition parser ------------------------------------
//
// Grammar (integer only):
//   expr      := or
//   or        := and (('||' | 'or') and)*
//   and       := unary (('&&' | 'and') unary)*
//   unary     := ('!' | 'not' | '-') unary | comparison
//   comparison:= primary (('<'|'<='|'>'|'>='|'=='|'!='|'=') primary)?
//   primary   := number | variable | '(' expr ')'
//
// Variables: self.hp, self.hp_pct, self.mp, self.mp_pct, target.hp,
// target.hp_pct, target.mp, target.mp_pct, distance, round, allies_alive,
// enemies_alive, true, false. Anything unknown / malformed makes the parser
// fail (the AI rule is then skipped, per spec).
class ConditionParser {
public:
    ConditionParser(std::string_view expression, const std::vector<Unit>& units,
                    int self, int target, int round)
        : text_(expression),
          units_(units),
          self_(self),
          target_(target),
          round_(round) {}

    std::optional<long long> evaluate() {
        const long long value = parse_or();
        skip_space();
        if (!ok_ || pos_ != text_.size()) {
            return std::nullopt;
        }
        return value;
    }

private:
    void skip_space() {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t' ||
                                       text_[pos_] == '\n' ||
                                       text_[pos_] == '\r')) {
            ++pos_;
        }
    }

    bool try_keyword(std::string_view keyword) {
        skip_space();
        if (text_.size() - pos_ < keyword.size()) {
            return false;
        }
        for (std::size_t i = 0; i < keyword.size(); ++i) {
            char c = text_[pos_ + i];
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c - 'A' + 'a');
            }
            if (c != keyword[i]) {
                return false;
            }
        }
        const std::size_t after = pos_ + keyword.size();
        if (after < text_.size() && is_ident_char(text_[after])) {
            return false;
        }
        pos_ = after;
        return true;
    }

    bool try_op(std::string_view op) {
        skip_space();
        if (text_.compare(pos_, op.size(), op) != 0) {
            return false;
        }
        pos_ += op.size();
        return true;
    }

    long long parse_or() {
        long long value = parse_and();
        while (ok_) {
            const std::size_t save = pos_;
            if (!try_op("||") && !try_keyword("or")) {
                pos_ = save;
                break;
            }
            const long long right = parse_and();
            value = (value != 0 || right != 0) ? 1 : 0;
        }
        return value;
    }

    long long parse_and() {
        long long value = parse_unary();
        while (ok_) {
            const std::size_t save = pos_;
            if (!try_op("&&") && !try_keyword("and")) {
                pos_ = save;
                break;
            }
            const long long right = parse_unary();
            value = (value != 0 && right != 0) ? 1 : 0;
        }
        return value;
    }

    long long parse_unary() {
        skip_space();
        if (pos_ < text_.size() && text_[pos_] == '!') {
            ++pos_;
            const long long value = parse_unary();
            return value == 0 ? 1 : 0;
        }
        if (try_keyword("not")) {
            const long long value = parse_unary();
            return value == 0 ? 1 : 0;
        }
        if (pos_ < text_.size() && text_[pos_] == '-') {
            ++pos_;
            return -parse_unary();
        }
        return parse_comparison();
    }

    long long parse_comparison() {
        const long long left = parse_primary();
        if (!ok_) {
            return 0;
        }
        const std::size_t save = pos_;
        if (try_op("<=")) {
            const long long right = parse_primary();
            return left <= right ? 1 : 0;
        }
        if (try_op(">=")) {
            const long long right = parse_primary();
            return left >= right ? 1 : 0;
        }
        if (try_op("==")) {
            const long long right = parse_primary();
            return left == right ? 1 : 0;
        }
        if (try_op("!=")) {
            const long long right = parse_primary();
            return left != right ? 1 : 0;
        }
        if (try_op("<")) {
            const long long right = parse_primary();
            return left < right ? 1 : 0;
        }
        if (try_op(">")) {
            const long long right = parse_primary();
            return left > right ? 1 : 0;
        }
        if (try_op("=")) {
            const long long right = parse_primary();
            return left == right ? 1 : 0;
        }
        pos_ = save;
        return left;
    }

    long long parse_primary() {
        skip_space();
        if (pos_ >= text_.size()) {
            ok_ = false;
            return 0;
        }
        const char c = text_[pos_];
        if (c == '(') {
            ++pos_;
            const long long value = parse_or();
            skip_space();
            if (pos_ < text_.size() && text_[pos_] == ')') {
                ++pos_;
            } else {
                ok_ = false;
            }
            return value;
        }
        if (c >= '0' && c <= '9') {
            long long value = 0;
            while (pos_ < text_.size() && text_[pos_] >= '0' &&
                   text_[pos_] <= '9') {
                if (value > (std::numeric_limits<long long>::max() - 9) / 10) {
                    ok_ = false;
                    return 0;
                }
                value = value * 10 + (text_[pos_] - '0');
                ++pos_;
            }
            return value;
        }
        if (is_ident_start(c)) {
            const std::size_t start = pos_;
            while (pos_ < text_.size() && is_ident_char(text_[pos_])) {
                ++pos_;
            }
            const std::optional<long long> value =
                lookup(text_.substr(start, pos_ - start));
            if (!value) {
                ok_ = false;
                return 0;
            }
            return *value;
        }
        ok_ = false;
        return 0;
    }

    std::optional<long long> lookup(std::string_view name) const {
        const std::string key = lower_copy(name);
        const bool has_self =
            self_ >= 0 && self_ < static_cast<int>(units_.size());
        const bool has_target =
            target_ >= 0 && target_ < static_cast<int>(units_.size()) &&
            units_[static_cast<std::size_t>(target_)].alive();
        const Unit* self =
            has_self ? &units_[static_cast<std::size_t>(self_)] : nullptr;
        const Unit* target =
            has_target ? &units_[static_cast<std::size_t>(target_)] : nullptr;

        if (key == "true") {
            return 1;
        }
        if (key == "false") {
            return 0;
        }
        if (!self) {
            return std::nullopt;
        }
        if (key == "self.hp") {
            return self->hp;
        }
        if (key == "self.max_hp") {
            return self->max_hp;
        }
        if (key == "self.mp") {
            return self->mp;
        }
        if (key == "self.max_mp") {
            return self->max_mp;
        }
        if (key == "self.hp_pct") {
            return hp_percent(*self);
        }
        if (key == "self.mp_pct") {
            return mp_percent(*self);
        }
        if (key == "target.hp") {
            return target ? std::optional<long long>(target->hp) : std::nullopt;
        }
        if (key == "target.max_hp") {
            return target ? std::optional<long long>(target->max_hp)
                          : std::nullopt;
        }
        if (key == "target.mp") {
            return target ? std::optional<long long>(target->mp) : std::nullopt;
        }
        if (key == "target.mp_pct") {
            return target ? std::optional<long long>(mp_percent(*target)) : std::nullopt;
        }
        if (key == "target.hp_pct") {
            return target ? std::optional<long long>(hp_percent(*target)) : std::nullopt;
        }
        if (key == "distance") {
            if (!target) {
                return std::nullopt;
            }
            return distance_between(self->x, self->y, target->x, target->y);
        }
        if (key == "round") {
            return round_;
        }
        if (key == "allies_alive" || key == "enemies_alive") {
            const bool want_party = key == "allies_alive";
            long long count = 0;
            for (const Unit& unit : units_) {
                if (!unit.alive()) {
                    continue;
                }
                if ((unit.party == self->party) == want_party) {
                    ++count;
                }
            }
            return count;
        }
        return std::nullopt;
    }

    std::string_view text_;
    const std::vector<Unit>& units_;
    int self_ = -1;
    int target_ = -1;
    int round_ = 1;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace

// ===========================================================================
// TacticalBattle::Impl
// ===========================================================================

struct TacticalBattle::Impl {
    explicit Impl(BattleSetup setup) : setup_(std::move(setup)) {}

    // --- data --------------------------------------------------------------
    BattleSetup setup_;
    int width_ = 14;
    int height_ = 8;
    std::string title_;
    bool can_flee_ = true;
    int escape_distance_ = 7;
    std::vector<Unit> units_;
    std::vector<std::vector<bool>> solid_;
    mutable std::mt19937 rng_;

    Phase phase_ = Phase::Move;
    TargetMode target_mode_ = TargetMode::Attack;
    bool finished_ = false;
    std::string result_;
    int round_ = 1;
    int active_ = -1;
    std::vector<int> order_;
    int turn_pos_ = 0;
    int cursor_x_ = 0;
    int cursor_y_ = 0;
    bool moved_ = false;
    // Position at the start of the active unit's turn, so cancelling the
    // action menu can undo a move before any action has been committed.
    int turn_origin_x_ = 0;
    int turn_origin_y_ = 0;
    int menu_index_ = 0;
    int skill_index_ = 0;
    int item_index_ = 0;
    std::vector<const SkillDef*> skill_list_;
    std::vector<std::pair<const ItemDef*, int>> item_list_;
    const SkillDef* target_skill_ = nullptr;
    int target_range_ = 1;
    std::vector<std::pair<int, int>> move_cells_;
    std::vector<std::pair<int, int>> target_cells_;
    std::vector<std::pair<int, int>> area_cells_;
    std::vector<int> move_dist_;
    std::vector<int> move_prev_;
    std::deque<LogEntry> log_;
    int damage_dealt_ = 0;
    int damage_taken_ = 0;
    std::vector<const EnemyDef*> defeated_enemies_;
    int ai_wait_ms_ = 0;

    // --- construction ------------------------------------------------------

    bool initialize(std::string& error) {
        width_ = setup_.width;
        height_ = setup_.height;
        if (width_ <= 0 || height_ <= 0) {
            error = "battle grid size must be positive";
            return false;
        }
        if (width_ > kMaxGridSide || height_ > kMaxGridSide) {
            error = "battle grid is too large (max 256x256)";
            return false;
        }
        title_ = setup_.title;
        can_flee_ = setup_.can_flee;
        escape_distance_ = setup_.escape_distance;
        solid_.assign(static_cast<std::size_t>(height_),
                      std::vector<bool>(static_cast<std::size_t>(width_),
                                        false));
        if (!setup_.terrain.empty()) {
            if (static_cast<int>(setup_.terrain.size()) != height_) {
                error = "battle terrain must have exactly height rows";
                return false;
            }
            for (int y = 0; y < height_; ++y) {
                const std::u32string row = utf8_decode(
                    setup_.terrain[static_cast<std::size_t>(y)]);
                if (static_cast<int>(row.size()) != width_) {
                    error = "battle terrain rows must be exactly width cells wide";
                    return false;
                }
                for (int x = 0; x < width_; ++x) {
                    solid_[static_cast<std::size_t>(y)][static_cast<std::size_t>(
                        x)] = row[static_cast<std::size_t>(x)] == U'#';
                }
            }
        }
        if (setup_.units.empty()) {
            error = "battle setup has no units";
            return false;
        }
        rng_.seed(setup_.seed != 0 ? setup_.seed : std::random_device{}());
        prepare_units();
        if (!place_units(error)) {
            return false;
        }
        if (!title_.empty()) {
            add_log(LogKind::System,
                    trf_or("battle.log.begin_named", "{} begins!", title_));
        } else {
            add_log(LogKind::System,
                    tr_or("battle.log.begin", "The battle begins!"));
        }
        if (check_finish()) {
            return true;
        }
        build_order();
        round_ = 1;
        turn_pos_ = 0;
        active_ = -1;
        begin_active();
        return true;
    }

    void prepare_units() {
        units_.clear();
        units_.reserve(setup_.units.size());
        for (const BattleUnitSpec& spec : setup_.units) {
            Unit unit;
            unit.name = spec.name.empty() ? std::string("?") : spec.name;
            unit.glyph = spec.glyph.empty()
                             ? (spec.party ? std::string("@") : std::string("?"))
                             : spec.glyph;
            unit.color = spec.color;
            unit.party = spec.party;
            unit.player_controlled = spec.player_controlled;
            unit.max_hp = std::max(1, spec.max_hp);
            unit.hp = unit.max_hp;
            unit.max_mp = std::max(0, spec.max_mp);
            unit.mp = unit.max_mp;
            unit.atk = std::clamp(spec.atk, 0, 1'000'000);
            unit.def = std::clamp(spec.def, 0, 1'000'000);
            unit.speed = std::clamp(spec.speed, -1'000'000, 1'000'000);
            unit.move = std::clamp(spec.move, 0, kMaxGridSide);
            unit.range = std::clamp(spec.range, 0, kMaxGridSide);
            unit.enemy = spec.enemy;
            for (const SkillDef* skill : spec.skills) {
                if (skill) {
                    unit.skills.push_back(skill);
                }
            }
            unit.cooldowns.assign(unit.skills.size(), 0);
            units_.push_back(std::move(unit));
        }
    }

    bool place_units(std::string& error) {
        std::vector<bool> used(static_cast<std::size_t>(width_) *
                                   static_cast<std::size_t>(height_),
                               false);
        const auto side_cells = [this](bool party) {
            std::vector<std::pair<int, int>> cells;
            const int anchor = party ? (width_ - 1) / 2 : width_ / 2;
            const int direction = party ? -1 : 1;
            const int y_center = (height_ - 1) / 2;
            std::vector<int> y_order;
            y_order.push_back(y_center);
            for (int step = 1; step < height_; ++step) {
                if (y_center - step >= 0) {
                    y_order.push_back(y_center - step);
                }
                if (y_center + step < height_) {
                    y_order.push_back(y_center + step);
                }
            }
            for (int x = anchor; x >= 0 && x < width_; x += direction) {
                for (int y : y_order) {
                    cells.emplace_back(x, y);
                }
            }
            return cells;
        };
        const auto take_free = [&](bool party) -> std::optional<std::pair<int, int>> {
            for (const auto& [x, y] : side_cells(party)) {
                if (is_solid(x, y)) {
                    continue;
                }
                if (used[static_cast<std::size_t>(y) *
                             static_cast<std::size_t>(width_) +
                         static_cast<std::size_t>(x)]) {
                    continue;
                }
                return std::make_pair(x, y);
            }
            for (int y = 0; y < height_; ++y) {
                for (int x = 0; x < width_; ++x) {
                    if (!is_solid(x, y) &&
                        !used[static_cast<std::size_t>(y) *
                                  static_cast<std::size_t>(width_) +
                              static_cast<std::size_t>(x)]) {
                        return std::make_pair(x, y);
                    }
                }
            }
            return std::nullopt;
        };

        std::vector<int> party_indices;
        std::vector<int> enemy_indices;
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            if (units_[static_cast<std::size_t>(i)].party) {
                party_indices.push_back(i);
            } else {
                enemy_indices.push_back(i);
            }
        }
        const auto assign = [&](const std::vector<int>& indices,
                                bool party) -> bool {
            for (int index : indices) {
                const auto cell = take_free(party);
                if (!cell) {
                    error = "not enough free cells to place battle units";
                    return false;
                }
                Unit& unit = units_[static_cast<std::size_t>(index)];
                unit.x = cell->first;
                unit.y = cell->second;
                used[static_cast<std::size_t>(unit.y) *
                         static_cast<std::size_t>(width_) +
                     static_cast<std::size_t>(unit.x)] = true;
            }
            return true;
        };
        if (!assign(party_indices, true) || !assign(enemy_indices, false)) {
            return false;
        }
        return true;
    }

    void build_order() {
        order_.clear();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            if (units_[static_cast<std::size_t>(i)].alive()) {
                order_.push_back(i);
            }
        }
        std::stable_sort(order_.begin(), order_.end(), [this](int left, int right) {
            return units_[static_cast<std::size_t>(left)].speed >
                   units_[static_cast<std::size_t>(right)].speed;
        });
    }

    // --- grid queries ------------------------------------------------------

    bool in_bounds(int x, int y) const {
        return x >= 0 && y >= 0 && x < width_ && y < height_;
    }

    bool is_solid(int x, int y) const {
        if (!in_bounds(x, y)) {
            return true;
        }
        return solid_[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
    }

    int unit_at(int x, int y) const {
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& unit = units_[static_cast<std::size_t>(i)];
            if (unit.alive() && unit.x == x && unit.y == y) {
                return i;
            }
        }
        return -1;
    }

    bool cell_blocked(int x, int y, int except) const {
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            if (i == except) {
                continue;
            }
            const Unit& unit = units_[static_cast<std::size_t>(i)];
            if (unit.alive() && unit.x == x && unit.y == y) {
                return true;
            }
        }
        return false;
    }

    int living_count(bool party) const {
        int count = 0;
        for (const Unit& unit : units_) {
            if (unit.alive() && unit.party == party) {
                ++count;
            }
        }
        return count;
    }

    int nearest_hostile(const Unit& self) const {
        int best = -1;
        int best_distance = std::numeric_limits<int>::max();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& other = units_[static_cast<std::size_t>(i)];
            if (!other.alive() || other.party == self.party) {
                continue;
            }
            const int distance =
                distance_between(self.x, self.y, other.x, other.y);
            if (distance < best_distance) {
                best_distance = distance;
                best = i;
            }
        }
        return best;
    }

    int nearest_enemy_distance(const Unit& self) const {
        int best = std::numeric_limits<int>::max();
        for (const Unit& other : units_) {
            if (!other.alive() || other.party == self.party) {
                continue;
            }
            best = std::min(best,
                            distance_between(self.x, self.y, other.x, other.y));
        }
        return best;
    }

    int nearest_hostile_in_range(const Unit& self, int range) const {
        int best = -1;
        int best_distance = std::numeric_limits<int>::max();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& other = units_[static_cast<std::size_t>(i)];
            if (!other.alive() || other.party == self.party) {
                continue;
            }
            const int distance =
                distance_between(self.x, self.y, other.x, other.y);
            if (distance <= range && distance < best_distance) {
                best_distance = distance;
                best = i;
            }
        }
        return best;
    }

    int most_injured_ally(const Unit& self) const {
        int best = -1;
        long long best_percent = std::numeric_limits<long long>::max();
        int best_hp = std::numeric_limits<int>::max();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& other = units_[static_cast<std::size_t>(i)];
            if (!other.alive() || other.party != self.party) {
                continue;
            }
            const long long percent = hp_percent(other);
            if (percent < best_percent ||
                (percent == best_percent && other.hp < best_hp)) {
                best_percent = percent;
                best_hp = other.hp;
                best = i;
            }
        }
        return best;
    }

    int most_injured_ally_in_range(const Unit& self, int range) const {
        int best = -1;
        long long best_percent = std::numeric_limits<long long>::max();
        int best_hp = std::numeric_limits<int>::max();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& other = units_[static_cast<std::size_t>(i)];
            if (!other.alive() || other.party != self.party) {
                continue;
            }
            if (distance_between(self.x, self.y, other.x, other.y) > range) {
                continue;
            }
            const long long percent = hp_percent(other);
            if (percent < best_percent ||
                (percent == best_percent && other.hp < best_hp)) {
                best_percent = percent;
                best_hp = other.hp;
                best = i;
            }
        }
        return best;
    }

    // --- randomness --------------------------------------------------------

    int rng_range(int low, int high) const {
        if (low > high) {
            std::swap(low, high);
        }
        std::uniform_int_distribution<int> distribution(low, high);
        return distribution(rng_);
    }

    // --- log ---------------------------------------------------------------

    void add_log(LogKind kind, std::string text) {
        if (text.empty()) {
            return;
        }
        log_.push_back(LogEntry{std::move(text), kind});
        while (log_.size() > kMaxLogEntries) {
            log_.pop_front();
        }
    }

    void log_key(LogKind kind, std::string_view key,
                 std::string_view fallback) {
        add_log(kind, tr_or(key, fallback));
    }

    template <typename... Args>
    void logf(LogKind kind, std::string_view key, std::string_view fallback,
              Args&&... args) {
        add_log(kind, trf_or(key, fallback, std::forward<Args>(args)...));
    }

    // --- movement / BFS ----------------------------------------------------

    void compute_bfs(int start_x, int start_y, int max_cost, int mover,
                     std::vector<int>& dist, std::vector<int>& prev) const {
        const int cells = width_ * height_;
        dist.assign(static_cast<std::size_t>(cells), -1);
        prev.assign(static_cast<std::size_t>(cells), -1);
        if (!in_bounds(start_x, start_y)) {
            return;
        }
        std::deque<int> queue;
        const int start = start_y * width_ + start_x;
        dist[static_cast<std::size_t>(start)] = 0;
        queue.push_back(start);
        while (!queue.empty()) {
            const int current = queue.front();
            queue.pop_front();
            const int current_x = current % width_;
            const int current_y = current / width_;
            if (dist[static_cast<std::size_t>(current)] >= max_cost) {
                continue;
            }
            for (int direction = 0; direction < 8; ++direction) {
                const int next_x = current_x + kBfsDx[direction];
                const int next_y = current_y + kBfsDy[direction];
                if (!in_bounds(next_x, next_y) || is_solid(next_x, next_y)) {
                    continue;
                }
                const int next = next_y * width_ + next_x;
                if (dist[static_cast<std::size_t>(next)] != -1) {
                    continue;
                }
                if (cell_blocked(next_x, next_y, mover)) {
                    continue;
                }
                dist[static_cast<std::size_t>(next)] =
                    dist[static_cast<std::size_t>(current)] + 1;
                prev[static_cast<std::size_t>(next)] = current;
                queue.push_back(next);
            }
        }
    }

    void refresh_move_cells() {
        move_cells_.clear();
        move_dist_.clear();
        move_prev_.clear();
        if (active_ < 0) {
            return;
        }
        const Unit& unit = units_[static_cast<std::size_t>(active_)];
        compute_bfs(unit.x, unit.y, std::max(0, unit.move), active_, move_dist_,
                    move_prev_);
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const int cost =
                    move_dist_[static_cast<std::size_t>(y * width_ + x)];
                if (cost > 0 && cost <= unit.move) {
                    move_cells_.emplace_back(x, y);
                }
            }
        }
    }

    bool reachable_cell(int x, int y) const {
        if (!in_bounds(x, y) || active_ < 0) {
            return false;
        }
        const std::size_t index = static_cast<std::size_t>(y * width_ + x);
        if (index >= move_dist_.size()) {
            return false;
        }
        const int cost = move_dist_[index];
        return cost > 0 &&
               cost <= units_[static_cast<std::size_t>(active_)].move;
    }

    void clear_previews() {
        move_cells_.clear();
        target_cells_.clear();
        area_cells_.clear();
    }

    // --- turn management ---------------------------------------------------

    void build_round_order() {
        order_.clear();
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            if (units_[static_cast<std::size_t>(i)].alive()) {
                order_.push_back(i);
            }
        }
        std::stable_sort(order_.begin(), order_.end(), [this](int left, int right) {
            return units_[static_cast<std::size_t>(left)].speed >
                   units_[static_cast<std::size_t>(right)].speed;
        });
    }

    bool check_finish() {
        if (finished_) {
            return true;
        }
        if (living_count(false) == 0) {
            finish("win");
            return true;
        }
        if (living_count(true) == 0) {
            finish("defeat");
            return true;
        }
        return false;
    }

    bool check_disengage() {
        if (finished_) {
            return false;
        }
        bool any_party = false;
        for (const Unit& party_unit : units_) {
            if (!party_unit.party || !party_unit.alive()) {
                continue;
            }
            any_party = true;
            for (const Unit& enemy : units_) {
                if (enemy.party || !enemy.alive()) {
                    continue;
                }
                if (distance_between(party_unit.x, party_unit.y, enemy.x,
                                     enemy.y) <= escape_distance_) {
                    return false;
                }
            }
        }
        if (!any_party) {
            return false;
        }
        log_key(LogKind::System, "battle.log.disengage",
                "The party disengages from the battle.");
        finish("flee");
        return true;
    }

    bool finish(const std::string& result) {
        if (finished_) {
            return false;
        }
        finished_ = true;
        result_ = result;
        phase_ = Phase::Finished;
        active_ = -1;
        clear_previews();
        skill_list_.clear();
        item_list_.clear();
        target_skill_ = nullptr;
        if (result_ == "win") {
            log_key(LogKind::System, "battle.log.victory",
                    "All enemies are defeated. Victory!");
        } else if (result_ == "defeat") {
            log_key(LogKind::System, "battle.log.defeat",
                    "The party has fallen...");
        }
        // Flee results log their own message (manual flee / auto disengage).
        return true;
    }

    void begin_active() {
        if (finished_) {
            return;
        }
        while (turn_pos_ < static_cast<int>(order_.size()) &&
               !units_[static_cast<std::size_t>(
                          order_[static_cast<std::size_t>(turn_pos_)])]
                    .alive()) {
            ++turn_pos_;
        }
        if (turn_pos_ >= static_cast<int>(order_.size())) {
            finish("defeat");
            return;
        }
        active_ = order_[static_cast<std::size_t>(turn_pos_)];
        Unit& unit = units_[static_cast<std::size_t>(active_)];
        unit.defending = false;
        for (int& cooldown : unit.cooldowns) {
            if (cooldown > 0) {
                --cooldown;
            }
        }
        logf(LogKind::Turn, "battle.log.turn", "{}'s turn.", unit.name);
        if (unit.player_controlled) {
            phase_ = Phase::Move;
            cursor_x_ = unit.x;
            cursor_y_ = unit.y;
            turn_origin_x_ = unit.x;
            turn_origin_y_ = unit.y;
            moved_ = false;
            menu_index_ = 0;
            skill_index_ = 0;
            item_index_ = 0;
            skill_list_.clear();
            item_list_.clear();
            target_skill_ = nullptr;
            target_cells_.clear();
            area_cells_.clear();
            refresh_move_cells();
        } else {
            phase_ = Phase::EnemyWait;
            ai_wait_ms_ = kAiDelayMs;
            clear_previews();
            move_dist_.clear();
            move_prev_.clear();
        }
    }

    void end_unit_turn() {
        if (finished_) {
            return;
        }
        clear_previews();
        if (check_finish()) {
            return;
        }
        if (check_disengage()) {
            return;
        }
        ++turn_pos_;
        while (true) {
            while (turn_pos_ < static_cast<int>(order_.size()) &&
                   !units_[static_cast<std::size_t>(
                              order_[static_cast<std::size_t>(turn_pos_)])]
                        .alive()) {
                ++turn_pos_;
            }
            if (turn_pos_ < static_cast<int>(order_.size())) {
                break;
            }
            ++round_;
            build_round_order();
            turn_pos_ = 0;
            if (order_.empty()) {
                check_finish();
                return;
            }
            if (check_disengage()) {
                return;
            }
        }
        begin_active();
    }

    // --- damage / healing --------------------------------------------------

    int cooldown_for(const Unit& unit, const SkillDef* skill) const {
        if (!skill) {
            return 0;
        }
        for (int i = 0; i < static_cast<int>(unit.skills.size()); ++i) {
            if (unit.skills[static_cast<std::size_t>(i)] == skill) {
                return i < static_cast<int>(unit.cooldowns.size())
                           ? unit.cooldowns[static_cast<std::size_t>(i)]
                           : 0;
            }
        }
        return 0;
    }

    void set_cooldown(Unit& unit, const SkillDef* skill) {
        if (!skill) {
            return;
        }
        // A cooldown of N means "N rounds between uses": the skill stays
        // unavailable for the next N of the caster's turns. The extra +1 is
        // consumed by the current turn's own decrement (which runs at the
        // start of each of the caster's turns).
        const int cooldown = std::max(0, skill->cooldown);
        const int value = cooldown == 0 ? 0 : cooldown + 1;
        for (int i = 0; i < static_cast<int>(unit.skills.size()); ++i) {
            if (unit.skills[static_cast<std::size_t>(i)] == skill &&
                i < static_cast<int>(unit.cooldowns.size())) {
                unit.cooldowns[static_cast<std::size_t>(i)] = value;
                return;
            }
        }
    }

    void apply_damage(Unit& attacker, Unit& target, int power) {
        if (!target.alive()) {
            return;
        }
        const long long base = static_cast<long long>(attacker.atk) * 2 +
                               static_cast<long long>(power) - target.def;
        long long rolled = std::max(1LL, base + rng_range(-1, 1));
        if (target.defending) {
            rolled = std::max(1LL, (rolled + 1) / 2);
        }
        rolled = std::min(rolled,
                          static_cast<long long>(std::numeric_limits<int>::max()));
        const int damage = static_cast<int>(rolled);
        const int applied = std::min(damage, target.hp);
        target.hp -= applied;
        if (attacker.party && !target.party) {
            damage_dealt_ += applied;
        }
        if (!attacker.party && target.party) {
            damage_taken_ += applied;
        }
        logf(LogKind::Damage, "battle.log.damage",
             "{} hits {} for {} damage.", attacker.name, target.name, applied);
        if (target.hp <= 0) {
            target.hp = 0;
            logf(LogKind::Damage, "battle.log.unit_down", "{} is defeated!",
                 target.name);
            if (!target.party && target.enemy) {
                defeated_enemies_.push_back(target.enemy);
            }
        }
    }

    int heal_unit(Unit& target, int amount) {
        if (!target.alive() || amount <= 0) {
            return 0;
        }
        const int before = target.hp;
        const long long healed = std::min<long long>(
            target.max_hp,
            static_cast<long long>(target.hp) + static_cast<long long>(amount));
        target.hp = static_cast<int>(healed);
        const int applied = target.hp - before;
        if (applied > 0) {
            logf(LogKind::Heal, "battle.log.heal", "{} recovers {} HP.",
                 target.name, applied);
        }
        return applied;
    }

    int restore_mp(Unit& target, int amount) {
        if (!target.alive() || amount <= 0 || target.max_mp <= 0) {
            return 0;
        }
        const int before = target.mp;
        const long long restored = std::min<long long>(
            target.max_mp,
            static_cast<long long>(target.mp) + static_cast<long long>(amount));
        target.mp = static_cast<int>(restored);
        const int applied = target.mp - before;
        if (applied > 0) {
            logf(LogKind::Heal, "battle.log.mana", "{} recovers {} MP.",
                 target.name, applied);
        }
        return applied;
    }

    // --- area of effect ----------------------------------------------------

    std::vector<std::pair<int, int>> compute_area_cells(const SkillDef& skill,
                                                        int center_x,
                                                        int center_y) const {
        std::vector<std::pair<int, int>> cells;
        const auto push = [&](int x, int y) {
            if (in_bounds(x, y)) {
                cells.emplace_back(x, y);
            }
        };
        switch (skill.shape) {
        case SkillDef::Shape::Single:
            push(center_x, center_y);
            break;
        case SkillDef::Shape::Radius: {
            const int radius = std::max(0, skill.area);
            for (int y = center_y - radius; y <= center_y + radius; ++y) {
                for (int x = center_x - radius; x <= center_x + radius; ++x) {
                    if (distance_between(center_x, center_y, x, y) <= radius) {
                        push(x, y);
                    }
                }
            }
            break;
        }
        case SkillDef::Shape::Line: {
            if (active_ < 0) {
                push(center_x, center_y);
                break;
            }
            const Unit& caster = units_[static_cast<std::size_t>(active_)];
            const int dx = center_x - caster.x;
            const int dy = center_y - caster.y;
            if (dx == 0 && dy == 0) {
                push(center_x, center_y);
                break;
            }
            int step_x = sign_of(dx);
            int step_y = sign_of(dy);
            if (step_x != 0 && step_y != 0 && abs_int(dx) != abs_int(dy)) {
                // Not a straight diagonal: snap to the dominant axis so the
                // beam stays straight (documented simplification).
                if (abs_int(dx) >= abs_int(dy)) {
                    step_y = 0;
                } else {
                    step_x = 0;
                }
            }
            const int length =
                std::max(abs_int(dx), abs_int(dy)) + std::max(0, skill.area);
            for (int step = 1; step <= length; ++step) {
                push(caster.x + step_x * step, caster.y + step_y * step);
            }
            break;
        }
        case SkillDef::Shape::Cross: {
            const int radius = std::max(0, skill.area);
            push(center_x, center_y);
            for (int step = 1; step <= radius; ++step) {
                push(center_x + step, center_y);
                push(center_x - step, center_y);
                push(center_x, center_y + step);
                push(center_x, center_y - step);
            }
            break;
        }
        }
        return cells;
    }

    static bool contains_cell(const std::vector<std::pair<int, int>>& cells,
                              int x, int y) {
        for (const auto& cell : cells) {
            if (cell.first == x && cell.second == y) {
                return true;
            }
        }
        return false;
    }

    // --- skill use ---------------------------------------------------------

    bool cast_skill(const SkillDef& skill, int center_x, int center_y) {
        if (active_ < 0) {
            return false;
        }
        Unit& caster = units_[static_cast<std::size_t>(active_)];
        if (caster.mp < std::max(0, skill.mp)) {
            log_key(LogKind::Info, "battle.log.no_mp", "Not enough MP.");
            return false;
        }
        if (cooldown_for(caster, &skill) > 0) {
            logf(LogKind::Info, "battle.log.cooldown",
                 "{} is not ready yet.", skill_display_name(skill));
            return false;
        }
        caster.mp -= std::max(0, skill.mp);
        set_cooldown(caster, &skill);
        logf(LogKind::System, "battle.log.skill", "{} uses {}.", caster.name,
             skill_display_name(skill));
        const std::vector<std::pair<int, int>> cells =
            compute_area_cells(skill, center_x, center_y);
        switch (skill.target) {
        case SkillDef::Target::Self:
            heal_unit(caster, skill.power);
            break;
        case SkillDef::Target::Ally: {
            std::vector<int> targets;
            for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
                const Unit& other = units_[static_cast<std::size_t>(i)];
                if (other.alive() && other.party == caster.party &&
                    contains_cell(cells, other.x, other.y)) {
                    targets.push_back(i);
                }
            }
            for (int index : targets) {
                heal_unit(units_[static_cast<std::size_t>(index)], skill.power);
            }
            break;
        }
        case SkillDef::Target::Enemy:
        case SkillDef::Target::Tile: {
            std::vector<int> targets;
            for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
                const Unit& other = units_[static_cast<std::size_t>(i)];
                if (other.alive() && other.party != caster.party &&
                    contains_cell(cells, other.x, other.y)) {
                    targets.push_back(i);
                }
            }
            for (int index : targets) {
                apply_damage(caster, units_[static_cast<std::size_t>(index)],
                             skill.power);
            }
            break;
        }
        }
        return true;
    }

    void basic_attack(int attacker_index, int target_index) {
        if (attacker_index < 0 || target_index < 0) {
            return;
        }
        apply_damage(units_[static_cast<std::size_t>(attacker_index)],
                     units_[static_cast<std::size_t>(target_index)], 0);
    }

    // --- player phases -----------------------------------------------------

    void handle(Action action) {
        if (finished_ || active_ < 0) {
            return;
        }
        if (phase_ == Phase::EnemyWait || phase_ == Phase::Finished) {
            return;
        }
        if (!units_[static_cast<std::size_t>(active_)].player_controlled) {
            return;
        }
        switch (phase_) {
        case Phase::Move:
            handle_move(action);
            break;
        case Phase::Menu:
            handle_menu(action);
            break;
        case Phase::Skills:
            handle_skills(action);
            break;
        case Phase::Items:
            handle_items(action);
            break;
        case Phase::Target:
            handle_target(action);
            break;
        default:
            break;
        }
    }

    void move_cursor(int dx, int dy) {
        cursor_x_ = std::clamp(cursor_x_ + dx, 0, width_ - 1);
        cursor_y_ = std::clamp(cursor_y_ + dy, 0, height_ - 1);
    }

    void handle_move(Action action) {
        switch (action) {
        case Action::Up:
            move_cursor(0, -1);
            break;
        case Action::Down:
            move_cursor(0, 1);
            break;
        case Action::Left:
            move_cursor(-1, 0);
            break;
        case Action::Right:
            move_cursor(1, 0);
            break;
        case Action::Confirm: {
            Unit& unit = units_[static_cast<std::size_t>(active_)];
            if (cursor_x_ == unit.x && cursor_y_ == unit.y) {
                enter_menu();
                return;
            }
            if (reachable_cell(cursor_x_, cursor_y_)) {
                unit.x = cursor_x_;
                unit.y = cursor_y_;
                moved_ = true;
                logf(LogKind::Info, "battle.log.moved", "{} moves.", unit.name);
                enter_menu();
            } else {
                log_key(LogKind::Info, "battle.log.cannot_reach",
                        "Cannot reach that cell.");
            }
            break;
        }
        case Action::Cancel:
            enter_menu();
            break;
        default:
            break;
        }
    }

    void enter_menu() {
        phase_ = Phase::Menu;
        menu_index_ = 0;
        clear_previews();
        move_dist_.clear();
        move_prev_.clear();
        skill_list_.clear();
        item_list_.clear();
        target_skill_ = nullptr;
    }

    void handle_menu(Action action) {
        switch (action) {
        case Action::Up:
            menu_index_ = wrap_index(menu_index_ - 1, 5);
            break;
        case Action::Down:
            menu_index_ = wrap_index(menu_index_ + 1, 5);
            break;
        case Action::Confirm:
            switch (menu_index_) {
            case 0:
                begin_target_attack();
                break;
            case 1:
                enter_skills();
                break;
            case 2:
                enter_items();
                break;
            case 3:
                defend();
                break;
            case 4:
                try_flee();
                break;
            default:
                break;
            }
            break;
        case Action::Cancel:
            if (!moved_) {
                phase_ = Phase::Move;
                const Unit& unit = units_[static_cast<std::size_t>(active_)];
                cursor_x_ = unit.x;
                cursor_y_ = unit.y;
                clear_previews();
                refresh_move_cells();
            } else {
                // No action has been committed yet: undo the move and let the
                // player pick a different position or another action.
                Unit& unit = units_[static_cast<std::size_t>(active_)];
                unit.x = turn_origin_x_;
                unit.y = turn_origin_y_;
                moved_ = false;
                phase_ = Phase::Move;
                cursor_x_ = unit.x;
                cursor_y_ = unit.y;
                clear_previews();
                refresh_move_cells();
            }
            break;
        default:
            break;
        }
    }

    void defend() {
        Unit& unit = units_[static_cast<std::size_t>(active_)];
        unit.defending = true;
        logf(LogKind::Info, "battle.log.defend", "{} raises their guard.",
             unit.name);
        end_unit_turn();
    }

    void try_flee() {
        Unit& unit = units_[static_cast<std::size_t>(active_)];
        if (!can_flee_) {
            log_key(LogKind::Info, "battle.log.cannot_flee",
                    "There is no escape from this battle.");
            return;
        }
        const int nearest = nearest_enemy_distance(unit);
        const bool automatic =
            nearest != std::numeric_limits<int>::max() &&
            nearest >= escape_distance_;
        const bool success = automatic || rng_range(1, 100) <= 50;
        if (success) {
            logf(LogKind::System, "battle.log.flee_success",
                 "{} escapes from the battle!", unit.name);
            finish("flee");
        } else {
            logf(LogKind::Info, "battle.log.flee_fail", "{} failed to flee!",
                 unit.name);
            end_unit_turn();
        }
    }

    // --- skills menu -------------------------------------------------------

    void enter_skills() {
        skill_list_.clear();
        const Unit& unit = units_[static_cast<std::size_t>(active_)];
        for (const SkillDef* skill : unit.skills) {
            if (skill && skill->kind == SkillDef::Kind::Active) {
                skill_list_.push_back(skill);
            }
        }
        if (skill_list_.empty()) {
            log_key(LogKind::Info, "battle.log.no_skills", "No active skills.");
            return;
        }
        phase_ = Phase::Skills;
        skill_index_ = 0;
        clear_previews();
    }

    void handle_skills(Action action) {
        if (skill_list_.empty()) {
            phase_ = Phase::Menu;
            return;
        }
        const int count = static_cast<int>(skill_list_.size());
        switch (action) {
        case Action::Up:
            skill_index_ = wrap_index(skill_index_ - 1, count);
            break;
        case Action::Down:
            skill_index_ = wrap_index(skill_index_ + 1, count);
            break;
        case Action::Confirm: {
            const SkillDef& skill =
                *skill_list_[static_cast<std::size_t>(skill_index_)];
            const Unit& unit = units_[static_cast<std::size_t>(active_)];
            if (unit.mp < std::max(0, skill.mp)) {
                log_key(LogKind::Info, "battle.log.no_mp", "Not enough MP.");
                return;
            }
            if (cooldown_for(unit, &skill) > 0) {
                logf(LogKind::Info, "battle.log.cooldown",
                     "{} is not ready yet.", skill_display_name(skill));
                return;
            }
            if (skill.target == SkillDef::Target::Self) {
                if (cast_skill(skill, unit.x, unit.y)) {
                    end_unit_turn();
                }
                return;
            }
            begin_target_skill(skill);
            break;
        }
        case Action::Cancel:
            phase_ = Phase::Menu;
            menu_index_ = 1;
            clear_previews();
            target_skill_ = nullptr;
            break;
        default:
            break;
        }
    }

    void begin_target_skill(const SkillDef& skill) {
        if (active_ < 0) {
            return;
        }
        Unit& caster = units_[static_cast<std::size_t>(active_)];
        target_mode_ = TargetMode::Skill;
        target_skill_ = &skill;
        target_range_ = std::max(0, skill.range);
        target_cells_.clear();
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                if (distance_between(caster.x, caster.y, x, y) <=
                    target_range_) {
                    target_cells_.emplace_back(x, y);
                }
            }
        }
        int focus = -1;
        switch (skill.target) {
        case SkillDef::Target::Enemy:
            focus = nearest_hostile_in_range(caster, target_range_);
            break;
        case SkillDef::Target::Ally:
            focus = most_injured_ally_in_range(caster, target_range_);
            break;
        case SkillDef::Target::Tile:
            focus = nearest_hostile_in_range(caster, target_range_);
            break;
        case SkillDef::Target::Self:
            focus = active_;
            break;
        }
        if ((skill.target == SkillDef::Target::Enemy ||
             skill.target == SkillDef::Target::Tile) &&
            focus < 0) {
            log_key(LogKind::Info, "battle.log.no_target",
                    "No target in range.");
            phase_ = Phase::Skills;
            target_skill_ = nullptr;
            target_cells_.clear();
            area_cells_.clear();
            return;
        }
        phase_ = Phase::Target;
        if (focus >= 0) {
            cursor_x_ = units_[static_cast<std::size_t>(focus)].x;
            cursor_y_ = units_[static_cast<std::size_t>(focus)].y;
        } else {
            cursor_x_ = caster.x;
            cursor_y_ = caster.y;
        }
        update_area_preview();
    }

    void handle_target(Action action) {
        switch (action) {
        case Action::Up:
            move_cursor(0, -1);
            update_area_preview();
            break;
        case Action::Down:
            move_cursor(0, 1);
            update_area_preview();
            break;
        case Action::Left:
            move_cursor(-1, 0);
            update_area_preview();
            break;
        case Action::Right:
            move_cursor(1, 0);
            update_area_preview();
            break;
        case Action::Confirm:
            resolve_target_confirm();
            break;
        case Action::Cancel:
            clear_previews();
            if (target_mode_ == TargetMode::Attack) {
                phase_ = Phase::Menu;
                menu_index_ = 0;
            } else {
                phase_ = Phase::Skills;
                target_skill_ = nullptr;
            }
            break;
        default:
            break;
        }
    }

    void update_area_preview() {
        area_cells_.clear();
        if (active_ < 0 || phase_ != Phase::Target) {
            return;
        }
        const Unit& caster = units_[static_cast<std::size_t>(active_)];
        if (distance_between(caster.x, caster.y, cursor_x_, cursor_y_) >
            target_range_) {
            return;
        }
        if (target_mode_ == TargetMode::Attack) {
            area_cells_.emplace_back(cursor_x_, cursor_y_);
            return;
        }
        if (target_skill_) {
            area_cells_ = compute_area_cells(*target_skill_, cursor_x_,
                                             cursor_y_);
        }
    }

    void begin_target_attack() {
        if (active_ < 0) {
            return;
        }
        const Unit& caster = units_[static_cast<std::size_t>(active_)];
        target_mode_ = TargetMode::Attack;
        target_skill_ = nullptr;
        target_range_ = std::max(0, caster.range);
        const int focus = nearest_hostile_in_range(caster, target_range_);
        if (focus < 0) {
            // Do not enter an empty target-selection phase: stay in the action
            // menu so the player can pick a skill/item/defend or cancel back
            // to movement and reposition.
            clear_previews();
            target_cells_.clear();
            area_cells_.clear();
            phase_ = Phase::Menu;
            menu_index_ = 0;
            log_key(LogKind::Info, "battle.log.no_target",
                    "No target in range.");
            return;
        }
        target_cells_.clear();
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                if (distance_between(caster.x, caster.y, x, y) <=
                    target_range_) {
                    target_cells_.emplace_back(x, y);
                }
            }
        }
        phase_ = Phase::Target;
        cursor_x_ = units_[static_cast<std::size_t>(focus)].x;
        cursor_y_ = units_[static_cast<std::size_t>(focus)].y;
        update_area_preview();
    }

    void resolve_target_confirm() {
        if (active_ < 0) {
            return;
        }
        Unit& caster = units_[static_cast<std::size_t>(active_)];
        if (target_mode_ == TargetMode::Attack) {
            const int target = unit_at(cursor_x_, cursor_y_);
            if (target >= 0 && units_[static_cast<std::size_t>(target)].alive() &&
                units_[static_cast<std::size_t>(target)].party != caster.party &&
                distance_between(caster.x, caster.y,
                                 units_[static_cast<std::size_t>(target)].x,
                                 units_[static_cast<std::size_t>(target)].y) <=
                    std::max(0, caster.range)) {
                basic_attack(active_, target);
                end_unit_turn();
            } else {
                log_key(LogKind::Info, "battle.log.no_target",
                        "No target in range.");
            }
            return;
        }
        if (!target_skill_) {
            return;
        }
        const SkillDef& skill = *target_skill_;
        if (distance_between(caster.x, caster.y, cursor_x_, cursor_y_) >
            target_range_) {
            log_key(LogKind::Info, "battle.log.no_target",
                    "No target in range.");
            return;
        }
        const std::vector<std::pair<int, int>> cells =
            compute_area_cells(skill, cursor_x_, cursor_y_);
        bool any_valid = false;
        for (const Unit& other : units_) {
            if (!other.alive() || !contains_cell(cells, other.x, other.y)) {
                continue;
            }
            if (skill.target == SkillDef::Target::Ally) {
                if (other.party == caster.party) {
                    any_valid = true;
                }
            } else if (skill.target == SkillDef::Target::Enemy ||
                       skill.target == SkillDef::Target::Tile) {
                if (other.party != caster.party) {
                    any_valid = true;
                }
            } else {
                any_valid = true;
            }
        }
        if (!any_valid) {
            log_key(LogKind::Info, "battle.log.no_target", "No target in range.");
            return;
        }
        if (cast_skill(skill, cursor_x_, cursor_y_)) {
            end_unit_turn();
        }
    }

    // --- items menu --------------------------------------------------------

    void enter_items() {
        item_list_.clear();
        if (!setup_.list_items) {
            log_key(LogKind::Info, "battle.log.no_items", "No usable items.");
            return;
        }
        for (auto& entry : setup_.list_items()) {
            if (!entry.first || entry.second <= 0) {
                continue;
            }
            const ItemDef& item = *entry.first;
            if (item.kind != ItemKind::Heal &&
                item.kind != ItemKind::Mana) {
                continue;
            }
            item_list_.push_back(entry);
        }
        if (item_list_.empty()) {
            log_key(LogKind::Info, "battle.log.no_items", "No usable items.");
            return;
        }
        phase_ = Phase::Items;
        item_index_ = 0;
        clear_previews();
    }

    void handle_items(Action action) {
        if (item_list_.empty()) {
            phase_ = Phase::Menu;
            return;
        }
        const int count = static_cast<int>(item_list_.size());
        switch (action) {
        case Action::Up:
            item_index_ = wrap_index(item_index_ - 1, count);
            break;
        case Action::Down:
            item_index_ = wrap_index(item_index_ + 1, count);
            break;
        case Action::Confirm: {
            const auto& entry =
                item_list_[static_cast<std::size_t>(item_index_)];
            const ItemDef& item = *entry.first;
            if (item.kind != ItemKind::Heal &&
                item.kind != ItemKind::Mana) {
                log_key(LogKind::Info, "battle.log.item_cannot",
                        "That item cannot be used.");
                return;
            }
            if (!setup_.use_item || !setup_.use_item(item)) {
                log_key(LogKind::Info, "battle.log.item_cannot",
                        "That item cannot be used.");
                return;
            }
            Unit& unit = units_[static_cast<std::size_t>(active_)];
            logf(LogKind::Info, "battle.log.item", "{} uses {}.", unit.name,
                 item_display_name(item));
            if (item.kind == ItemKind::Heal) {
                heal_unit(unit, item.amount);
            } else {
                restore_mp(unit, item.amount);
            }
            end_unit_turn();
            break;
        }
        case Action::Cancel:
            phase_ = Phase::Menu;
            menu_index_ = 2;
            break;
        default:
            break;
        }
    }

    // --- AI ----------------------------------------------------------------

    void tick(int elapsed_ms) {
        if (finished_ || phase_ != Phase::EnemyWait || active_ < 0) {
            return;
        }
        const int step = std::max(0, elapsed_ms);
        if (step <= ai_wait_ms_) {
            ai_wait_ms_ -= step;
            return;
        }
        ai_wait_ms_ = 0;
        perform_ai_turn();
    }

    void perform_ai_turn() {
        if (finished_ || active_ < 0) {
            return;
        }
        const Unit& self = units_[static_cast<std::size_t>(active_)];
        const AiDecision decision = choose_ai_decision(self);
        switch (decision.kind) {
        case AiDecision::Kind::Attack:
            execute_ai_attack(decision.target);
            break;
        case AiDecision::Kind::Skill:
            if (decision.skill) {
                execute_ai_skill(*decision.skill, decision.target);
            }
            break;
        case AiDecision::Kind::Move:
            execute_ai_move(decision.target);
            break;
        case AiDecision::Kind::Flee:
            execute_ai_flee();
            break;
        case AiDecision::Kind::Wait:
        default:
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
            break;
        }
        if (!finished_) {
            end_unit_turn();
        }
    }

    // Returns -1 when there is no valid target, -2 for an invalid selector.
    int resolve_selector(const Unit& self, std::string_view selector) const {
        const std::string key = lower_copy(selector);
        if (key.empty() || key == "nearest") {
            return nearest_hostile(self);
        }
        if (key == "weakest") {
            int best = -1;
            int best_hp = std::numeric_limits<int>::max();
            for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
                const Unit& other = units_[static_cast<std::size_t>(i)];
                if (!other.alive() || other.party == self.party) {
                    continue;
                }
                if (other.hp < best_hp) {
                    best_hp = other.hp;
                    best = i;
                }
            }
            return best;
        }
        if (key == "random") {
            std::vector<int> hostiles;
            for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
                const Unit& other = units_[static_cast<std::size_t>(i)];
                if (other.alive() && other.party != self.party) {
                    hostiles.push_back(i);
                }
            }
            if (hostiles.empty()) {
                return -1;
            }
            return hostiles[static_cast<std::size_t>(
                rng_range(0, static_cast<int>(hostiles.size()) - 1))];
        }
        if (key == "self") {
            for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
                if (&units_[static_cast<std::size_t>(i)] == &self) {
                    return i;
                }
            }
            return -1;
        }
        return -2;
    }

    std::optional<long long> eval_condition(std::string_view expression,
                                            int target) const {
        if (active_ < 0) {
            return std::nullopt;
        }
        ConditionParser parser(expression, units_, active_, target, round_);
        return parser.evaluate();
    }

    const SkillDef* find_active_skill(const Unit& self,
                                      std::string_view skill_id) const {
        if (skill_id.empty()) {
            return nullptr;
        }
        for (const SkillDef* skill : self.skills) {
            if (skill && skill->kind == SkillDef::Kind::Active &&
                skill->id == skill_id) {
                return skill;
            }
        }
        return nullptr;
    }

    AiDecision choose_ai_decision(const Unit& self) const {
        if (self.enemy) {
            for (const AiRule& rule : self.enemy->ai) {
                const int target = resolve_selector(self, rule.target);
                if (target == -2) {
                    continue; // invalid target selector: skip rule
                }
                if (!rule.when.empty()) {
                    const std::optional<long long> condition =
                        eval_condition(rule.when, target);
                    if (!condition || *condition == 0) {
                        continue;
                    }
                }
                const std::string action = lower_copy(rule.action);
                if (action == "attack") {
                    if (target < 0 ||
                        !units_[static_cast<std::size_t>(target)].alive() ||
                        units_[static_cast<std::size_t>(target)].party ==
                            self.party) {
                        continue;
                    }
                    AiDecision decision;
                    decision.kind = AiDecision::Kind::Attack;
                    decision.target = target;
                    return decision;
                }
                if (action == "skill") {
                    const SkillDef* skill = find_active_skill(self, rule.skill);
                    if (!skill) {
                        continue;
                    }
                    if (self.mp < std::max(0, skill->mp) ||
                        cooldown_for(self, skill) > 0) {
                        continue;
                    }
                    AiDecision decision;
                    decision.kind = AiDecision::Kind::Skill;
                    decision.target = target;
                    decision.skill = skill;
                    return decision;
                }
                if (action == "move") {
                    if (target < 0) {
                        continue;
                    }
                    AiDecision decision;
                    decision.kind = AiDecision::Kind::Move;
                    decision.target = target;
                    return decision;
                }
                if (action == "flee") {
                    AiDecision decision;
                    decision.kind = AiDecision::Kind::Flee;
                    return decision;
                }
                if (action == "wait") {
                    AiDecision decision;
                    decision.kind = AiDecision::Kind::Wait;
                    return decision;
                }
                // Unknown action: skip the rule.
            }
        }
        const int nearest = nearest_hostile(self);
        AiDecision decision;
        if (nearest >= 0) {
            decision.kind = AiDecision::Kind::Attack;
            decision.target = nearest;
        } else {
            decision.kind = AiDecision::Kind::Wait;
        }
        return decision;
    }

    // Moves `mover` up to `mover.move` cells toward (tx,ty), stopping when the
    // remaining distance is at most `stop_distance`. Returns true when it moved.
    bool approach(Unit& mover, int tx, int ty, int stop_distance) {
        const int current_distance = distance_between(mover.x, mover.y, tx, ty);
        if (current_distance <= stop_distance) {
            return false;
        }
        std::vector<int> dist;
        std::vector<int> prev;
        compute_bfs(mover.x, mover.y, std::max(0, mover.move), active_, dist,
                    prev);
        int best_cell = -1;
        int best_distance = current_distance;
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const int cost = dist[static_cast<std::size_t>(y * width_ + x)];
                if (cost <= 0) {
                    continue;
                }
                const int remaining = distance_between(x, y, tx, ty);
                if (remaining < best_distance) {
                    best_distance = remaining;
                    best_cell = y * width_ + x;
                }
            }
        }
        if (best_cell < 0) {
            return false;
        }
        mover.x = best_cell % width_;
        mover.y = best_cell / width_;
        logf(LogKind::Info, "battle.log.moved", "{} moves.", mover.name);
        return true;
    }

    void execute_ai_attack(int target) {
        Unit& self = units_[static_cast<std::size_t>(active_)];
        if (target < 0 || target >= static_cast<int>(units_.size()) ||
            !units_[static_cast<std::size_t>(target)].alive() ||
            units_[static_cast<std::size_t>(target)].party == self.party) {
            target = nearest_hostile(self);
        }
        if (target < 0) {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
            return;
        }
        Unit& enemy = units_[static_cast<std::size_t>(target)];
        const int range = std::max(0, self.range);
        if (distance_between(self.x, self.y, enemy.x, enemy.y) > range) {
            approach(self, enemy.x, enemy.y, range);
        }
        if (enemy.alive() &&
            distance_between(self.x, self.y, enemy.x, enemy.y) <= range) {
            basic_attack(active_, target);
        } else {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
        }
    }

    void execute_ai_skill(const SkillDef& skill, int rule_target) {
        Unit& self = units_[static_cast<std::size_t>(active_)];
        if (skill.target == SkillDef::Target::Self) {
            cast_skill(skill, self.x, self.y);
            return;
        }
        int focus = -1;
        if (skill.target == SkillDef::Target::Ally) {
            if (rule_target >= 0 &&
                rule_target < static_cast<int>(units_.size()) &&
                units_[static_cast<std::size_t>(rule_target)].alive() &&
                units_[static_cast<std::size_t>(rule_target)].party ==
                    self.party) {
                focus = rule_target;
            } else {
                focus = most_injured_ally(self);
            }
        } else {
            if (rule_target >= 0 &&
                rule_target < static_cast<int>(units_.size()) &&
                units_[static_cast<std::size_t>(rule_target)].alive() &&
                units_[static_cast<std::size_t>(rule_target)].party !=
                    self.party) {
                focus = rule_target;
            } else {
                focus = nearest_hostile(self);
            }
        }
        if (focus < 0) {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
            return;
        }
        const int range = std::max(0, skill.range);
        Unit& focus_unit = units_[static_cast<std::size_t>(focus)];
        if (distance_between(self.x, self.y, focus_unit.x, focus_unit.y) >
            range) {
            approach(self, focus_unit.x, focus_unit.y, range);
        }
        if (focus_unit.alive() &&
            distance_between(self.x, self.y, focus_unit.x, focus_unit.y) <=
                range) {
            cast_skill(skill, focus_unit.x, focus_unit.y);
        } else {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
        }
    }

    void execute_ai_move(int target) {
        Unit& self = units_[static_cast<std::size_t>(active_)];
        if (target < 0 || target >= static_cast<int>(units_.size()) ||
            !units_[static_cast<std::size_t>(target)].alive()) {
            target = nearest_hostile(self);
        }
        if (target < 0) {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
            return;
        }
        const Unit& focus = units_[static_cast<std::size_t>(target)];
        if (!approach(self, focus.x, focus.y, 0)) {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
        }
    }

    void execute_ai_flee() {
        Unit& self = units_[static_cast<std::size_t>(active_)];
        const auto threat_score = [&](int x, int y) {
            int best = std::numeric_limits<int>::max();
            for (const Unit& other : units_) {
                if (!other.alive() || other.party == self.party) {
                    continue;
                }
                best = std::min(best, distance_between(x, y, other.x, other.y));
            }
            return best;
        };
        const int start_cell = self.y * width_ + self.x;
        int best_cell = start_cell;
        int best_score = threat_score(self.x, self.y);
        std::vector<int> dist;
        std::vector<int> prev;
        compute_bfs(self.x, self.y, std::max(0, self.move), active_, dist, prev);
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const int cost = dist[static_cast<std::size_t>(y * width_ + x)];
                if (cost <= 0) {
                    continue;
                }
                const int score = threat_score(x, y);
                if (score > best_score) {
                    best_score = score;
                    best_cell = y * width_ + x;
                }
            }
        }
        if (best_cell == start_cell) {
            logf(LogKind::Info, "battle.log.wait", "{} waits.", self.name);
            return;
        }
        self.x = best_cell % width_;
        self.y = best_cell / width_;
        logf(LogKind::Info, "battle.log.ai_flee", "{} retreats.", self.name);
    }

    // --- mouse -------------------------------------------------------------

    void handle_mouse(int x, int y, bool click) {
        if (finished_ || active_ < 0) {
            return;
        }
        if (phase_ != Phase::Move && phase_ != Phase::Target) {
            return;
        }
        const int grid_x = x - kGridOriginX;
        const int grid_y = y - kGridOriginY;
        if (!in_bounds(grid_x, grid_y)) {
            return;
        }
        cursor_x_ = grid_x;
        cursor_y_ = grid_y;
        if (phase_ == Phase::Target) {
            update_area_preview();
        }
        if (click) {
            handle(Action::Confirm);
        }
    }

    // --- view --------------------------------------------------------------

    std::string phase_label() const {
        switch (phase_) {
        case Phase::Move:
            return tr_or("battle.phase.move", "Movement");
        case Phase::Menu:
            return tr_or("battle.phase.action", "Action");
        case Phase::Skills:
            return tr_or("battle.phase.skills", "Skills");
        case Phase::Items:
            return tr_or("battle.phase.items", "Items");
        case Phase::Target:
            return tr_or("battle.phase.target", "Target");
        case Phase::EnemyWait:
            return tr_or("battle.phase.enemy_turn", "Enemy turn");
        case Phase::Finished:
            if (result_ == "win") {
                return tr_or("battle.phase.victory", "Victory");
            }
            if (result_ == "defeat") {
                return tr_or("battle.phase.defeat", "Defeat");
            }
            return tr_or("battle.phase.flee", "Escaped");
        }
        return {};
    }

    BattleView build_view() const {
        BattleView view;
        view.width = width_;
        view.height = height_;
        view.round = round_;
        view.cursor_x = cursor_x_;
        view.cursor_y = cursor_y_;
        view.active_unit = active_;
        view.awaiting_player =
            !finished_ && active_ >= 0 && phase_ != Phase::EnemyWait &&
            phase_ != Phase::Finished &&
            units_[static_cast<std::size_t>(active_)].player_controlled;
        view.units.reserve(units_.size());
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& unit = units_[static_cast<std::size_t>(i)];
            BattleUnitView entry;
            entry.name = unit.name;
            entry.glyph = unit.glyph;
            entry.color = unit.color;
            entry.party = unit.party;
            entry.alive = unit.alive();
            entry.hp = unit.hp;
            entry.max_hp = unit.max_hp;
            entry.mp = unit.mp;
            entry.max_mp = unit.max_mp;
            entry.x = unit.x;
            entry.y = unit.y;
            entry.active = i == active_;
            entry.defending = unit.defending;
            view.units.push_back(std::move(entry));
        }
        if (phase_ == Phase::Move) {
            view.move_cells = move_cells_;
        }
        if (phase_ == Phase::Target) {
            view.target_cells = target_cells_;
            view.area_cells = area_cells_;
        }
        view.log.reserve(log_.size());
        for (const LogEntry& entry : log_) {
            view.log.push_back(entry.text);
        }
        view.phase_label = phase_label();
        return view;
    }

    // --- drawing -----------------------------------------------------------

    void draw(Canvas& canvas, const BattleTheme& theme) const {
        canvas.clear();
        const int width = canvas.width();
        const int height = canvas.height();
        if (width <= 0 || height <= 0) {
            return;
        }

        const Style text_style = ink_style(theme.text);
        const Style border_style = ink_style(theme.border);
        const Style accent_style = ink_style(theme.accent, true);
        const Style grid_style = ink_style(theme.grid);
        const Style party_style = ink_style(theme.party, true);
        const Style enemy_style = ink_style(theme.enemy, true);
        const Style hp_style = ink_style(theme.hp);
        const Style mp_style = ink_style(theme.mp);
        const Style cursor_style = ink_style(theme.cursor, true, true);
        const Style range_style = ink_style(theme.range);
        const Style area_style = ink_style(theme.area, true);
        const Style damage_style = ink_style(theme.damage);
        const Style heal_style = ink_style(theme.heal);

        const int grid_width = width_;
        const int grid_height = height_;
        const int grid_box_width = grid_width + 2;
        const int grid_box_height = grid_height + 2;

        // Header line: title on the left, round counter on the right.
        std::string header =
            title_.empty()
                ? tr_or("battle.title", "Battle")
                : trf_or("battle.title_named", "Battle: {}", title_);
        header = clip_text(header, std::max(1, width - 24));
        canvas.text(1, 0, header, accent_style);
        const std::string round_text =
            trf_or("battle.round", "Round {}", round_);
        const int round_x = std::max(
            1, width - 1 - text_width(round_text));
        if (round_x > 1 + text_width(header)) {
            canvas.text(round_x, 0, round_text, text_style);
        }

        // Grid frame.
        canvas.box(1, 1, grid_box_width, grid_box_height, border_style);

        // Terrain.
        for (int y = 0; y < grid_height; ++y) {
            for (int x = 0; x < grid_width; ++x) {
                const int canvas_x = kGridOriginX + x;
                const int canvas_y = kGridOriginY + y;
                if (is_solid(x, y)) {
                    canvas.put(canvas_x, canvas_y, "#", grid_style);
                } else {
                    canvas.put(canvas_x, canvas_y, " ", Style{});
                }
            }
        }
        // Movement range / target range / area-of-effect previews.
        for (const auto& cell : move_cells_) {
            canvas.put(kGridOriginX + cell.first, kGridOriginY + cell.second,
                       ".", range_style);
        }
        for (const auto& cell : target_cells_) {
            canvas.put(kGridOriginX + cell.first, kGridOriginY + cell.second,
                       ".", range_style);
        }
        for (const auto& cell : area_cells_) {
            canvas.put(kGridOriginX + cell.first, kGridOriginY + cell.second,
                       "*", area_style);
        }
        // Units.
        for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
            const Unit& unit = units_[static_cast<std::size_t>(i)];
            if (!unit.alive()) {
                continue;
            }
            const std::optional<Rgb> color = parse_rgb(unit.color);
            Style unit_style = color ? ink_style(color, true)
                                     : (unit.party ? party_style : enemy_style);
            if (i == active_) {
                unit_style.bold = true;
            }
            if (unit.defending) {
                unit_style.underline = true;
            }
            if ((phase_ == Phase::Move || phase_ == Phase::Target) &&
                unit.x == cursor_x_ && unit.y == cursor_y_) {
                unit_style.underline = true;
                if (theme.cursor) {
                    unit_style.fg = theme.cursor;
                }
            }
            std::string glyph = unit.glyph.empty()
                                    ? (unit.party ? std::string("@")
                                                  : std::string("?"))
                                    : sanitize_text(unit.glyph);
            canvas.put(kGridOriginX + unit.x, kGridOriginY + unit.y, glyph,
                       unit_style);
        }
        if ((phase_ == Phase::Move || phase_ == Phase::Target) &&
            unit_at(cursor_x_, cursor_y_) < 0) {
            canvas.put(kGridOriginX + cursor_x_, kGridOriginY + cursor_y_, "+",
                       cursor_style);
        }

        draw_status_panel(canvas, theme, text_style, border_style, accent_style,
                          party_style, enemy_style, hp_style, mp_style);

        // Log panel.
        int log_y = 1 + grid_box_height;
        int log_height = kLogBoxHeight;
        if (log_y + log_height > height - 1) {
            log_height = height - 1 - log_y;
        }
        if (log_height >= 3) {
            canvas.box(1, log_y, width - 2, log_height, border_style,
                       tr_or("battle.log_title", "Log"));
            const int lines = log_height - 2;
            const int start =
                std::max(0, static_cast<int>(log_.size()) - lines);
            for (int i = 0; i < lines; ++i) {
                const int index = start + i;
                if (index >= static_cast<int>(log_.size())) {
                    break;
                }
                const LogEntry& entry = log_[static_cast<std::size_t>(index)];
                Style line_style = text_style;
                switch (entry.kind) {
                case LogKind::Damage:
                    line_style = damage_style;
                    break;
                case LogKind::Heal:
                    line_style = heal_style;
                    break;
                case LogKind::Turn:
                case LogKind::System:
                    line_style = accent_style;
                    break;
                case LogKind::Info:
                default:
                    break;
                }
                canvas.text(2, log_y + 1 + i,
                            clip_text(entry.text, std::max(0, width - 4)),
                            line_style);
            }
        }

        // Action / phase panel.
        const int action_y = log_y + log_height;
        const int help_y = height - 1;
        const int action_height = help_y - action_y;
        if (action_height >= 3 && width >= 20) {
            canvas.box(1, action_y, width - 2, action_height, border_style,
                       phase_label());
            draw_action_panel(canvas, text_style, accent_style, mp_style,
                              damage_style, heal_style, action_y,
                              action_height, width);
        }

        // Bottom help hint.
        std::string hint;
        switch (phase_) {
        case Phase::Move:
            hint = tr_or("battle.hint.move",
                         "Arrows: move cursor  Enter: move here  Esc: skip");
            break;
        case Phase::Menu:
        case Phase::Skills:
        case Phase::Items:
            hint = tr_or("battle.hint.menu",
                         "Up/Down: choose  Enter: confirm  Esc: back");
            break;
        case Phase::Target:
            hint = tr_or("battle.hint.target",
                         "Arrows: choose target  Enter: confirm  Esc: cancel");
            break;
        case Phase::EnemyWait:
            hint = tr_or("battle.hint.enemy", "The enemy is thinking...");
            break;
        case Phase::Finished:
            hint = tr_or("battle.hint.continue", "Press Enter to continue");
            break;
        }
        canvas.text(1, help_y, clip_text(hint, std::max(0, width - 2)),
                    text_style);
    }

    void draw_status_panel(Canvas& canvas, const BattleTheme& theme,
                           const Style& text_style, const Style& border_style,
                           const Style& accent_style, const Style& party_style,
                           const Style& enemy_style, const Style& hp_style,
                           const Style& mp_style) const {
        (void)theme;
        const int grid_width = width_;
        const int grid_height = height_;
        const int grid_box_height = grid_height + 2;
        const int panel_x = 1 + grid_width + 2 + 1;
        const int panel_width = canvas.width() - panel_x - 1;
        if (panel_width < 20) {
            return;
        }
        const int grid_box_width = grid_width + 2;
        (void)grid_box_width;
        canvas.box(panel_x, 1, panel_width, grid_box_height, border_style,
                   tr_or("battle.status_title", "Status"));
        const int inner_x = panel_x + 1;
        const int inner_width = panel_width - 2;
        int row = 2; // interior starts one row below the border
        // Explicit turn order for the current round: ordered names with
        // positions, the active unit highlighted in brackets. Only units that
        // have not acted yet are listed (the current unit first).
        std::string queue;
        int position = 0;
        for (int i = 0; i < static_cast<int>(order_.size()); ++i) {
            const Unit& unit =
                units_[static_cast<std::size_t>(order_[static_cast<std::size_t>(i)])];
            if (!unit.alive()) {
                continue;
            }
            ++position;
            if (i < turn_pos_) {
                continue;
            }
            std::string token =
                std::to_string(position) + " " +
                (unit.name.empty() ? std::string("?") : unit.name);
            if (i == turn_pos_) {
                token = "[" + token + "]";
            }
            if (!queue.empty()) {
                queue += " > ";
            }
            queue += token;
        }
        canvas.text(inner_x, row,
                    clip_text(trf_or("battle.queue_line", "Turn order: {}",
                                     queue),
                              inner_width),
                    accent_style);
        ++row;
        if (row < 1 + grid_box_height - 1) {
            canvas.hline(inner_x, row, inner_width, "\u2500", border_style);
            ++row;
        }
        const auto draw_unit_line = [&](int line_row, std::size_t index) {
            const Unit& unit = units_[index];
            const std::optional<Rgb> color = parse_rgb(unit.color);
            Style glyph_style =
                color ? ink_style(color, true)
                      : (unit.party ? party_style : enemy_style);
            if (static_cast<int>(index) == active_) {
                glyph_style.underline = true;
            }
            const std::string glyph =
                unit.glyph.empty() ? (unit.party ? "@" : "?")
                                   : sanitize_text(unit.glyph);
            canvas.put(inner_x, line_row, glyph, glyph_style);
            const std::string name = unit.name;
            const std::string hp_text = trf_or("battle.status_hp", "{0}/{1} HP",
                                               unit.hp, unit.max_hp);
            const std::string mp_text = trf_or("battle.status_mp", "{0}/{1} MP",
                                               unit.mp, unit.max_mp);
            const int name_room = std::max(
                0, inner_width - 2 - text_width(hp_text) - text_width(mp_text) -
                       2);
            const std::string shown_name = clip_text(name, name_room);
            int column = inner_x + 2;
            if (column < inner_x + inner_width) {
                canvas.text(column, line_row, shown_name,
                            static_cast<int>(index) == active_ ? accent_style
                                                               : text_style);
                column += text_width(shown_name) + 1;
            }
            if (column < inner_x + inner_width) {
                canvas.text(column, line_row,
                            clip_text(hp_text, inner_x + inner_width - column),
                            hp_style);
                column += text_width(hp_text) + 1;
            }
            if (column < inner_x + inner_width) {
                canvas.text(column, line_row,
                            clip_text(mp_text, inner_x + inner_width - column),
                            mp_style);
            }
        };
        std::vector<std::size_t> entries;
        for (std::size_t i = 0; i < units_.size(); ++i) {
            if (units_[i].alive() && units_[i].party) {
                entries.push_back(i);
            }
        }
        for (std::size_t i = 0; i < units_.size(); ++i) {
            if (units_[i].alive() && !units_[i].party) {
                entries.push_back(i);
            }
        }
        const int available = grid_box_height - row;
        int remaining = available;
        for (std::size_t i = 0; i < entries.size() && remaining > 0; ++i) {
            if (remaining == 1 && i + 1 < entries.size()) {
                canvas.text(inner_x, row,
                            clip_text(
                                trf_or("battle.status_more", "+{0} more",
                                       static_cast<int>(entries.size() - i)),
                                inner_width),
                            text_style);
                --remaining;
                ++row;
                break;
            }
            draw_unit_line(row, entries[i]);
            ++row;
            --remaining;
        }
    }

    void draw_action_panel(Canvas& canvas, const Style& text_style,
                           const Style& accent_style, const Style& mp_style,
                           const Style& damage_style, const Style& heal_style,
                           int action_y, int action_height, int width) const {
        const int inner_rows = action_height - 2;
        if (inner_rows <= 0) {
            return;
        }
        const int first_row = action_y + 1;
        const int inner_width = width - 4;
        switch (phase_) {
        case Phase::Move: {
            canvas.text(2, first_row,
                        clip_text(tr_or("battle.hint.move",
                                        "Arrows: move cursor  Enter: move "
                                        "here  Esc: skip"),
                                  inner_width),
                        text_style);
            if (inner_rows >= 2) {
                canvas.text(2, first_row + 1,
                            clip_text(
                                trf_or("battle.cursor_at", "Cursor: {0},{1}",
                                       cursor_x_, cursor_y_),
                                inner_width),
                            accent_style);
            }
            break;
        }
        case Phase::Menu: {
            const char* keys[5] = {"battle.menu.attack", "battle.menu.skills",
                                   "battle.menu.items", "battle.menu.defend",
                                   "battle.menu.leave"};
            const char* defaults[5] = {"Attack", "Skills", "Items", "Defend",
                                       "Leave"};
            int row = first_row;
            int column = 2;
            for (int i = 0; i < 5; ++i) {
                const std::string label = tr_or(keys[i], defaults[i]);
                const bool selected = i == menu_index_;
                const std::string item =
                    selected ? ("[ " + label + " ]") : (" " + label + " ");
                const int item_width = text_width(item);
                if (column + item_width > width - 2 && column > 2) {
                    ++row;
                    column = 2;
                    if (row > action_y + inner_rows) {
                        break;
                    }
                }
                canvas.text(column, row, item,
                            selected ? accent_style : text_style);
                column += item_width + 1;
            }
            break;
        }
        case Phase::Skills: {
            if (skill_list_.empty()) {
                break;
            }
            const int count = static_cast<int>(skill_list_.size());
            const int first = count > inner_rows
                                  ? std::clamp(skill_index_ - inner_rows / 2, 0,
                                               count - inner_rows)
                                  : 0;
            for (int i = 0; i < inner_rows && first + i < count; ++i) {
                const SkillDef& skill =
                    *skill_list_[static_cast<std::size_t>(first + i)];
                const bool selected = first + i == skill_index_;
                const Unit& active_unit =
                    units_[static_cast<std::size_t>(active_)];
                const bool ready =
                    active_unit.mp >= std::max(0, skill.mp) &&
                    cooldown_for(active_unit, &skill) <= 0;
                const int row = first_row + i;
                canvas.text(2, row, selected ? "> " : "  ",
                            selected ? accent_style : text_style);
                const std::optional<Rgb> color = parse_rgb(skill.color);
                Style name_style = color ? ink_style(color, selected)
                                         : (selected ? accent_style : text_style);
                const std::string name = skill_display_name(skill);
                canvas.text(4, row, clip_text(name, std::max(0, inner_width - 20)),
                            name_style);
                const std::string info = trf_or(
                    "battle.skill_info", "MP {0}  CD {1}", skill.mp,
                    cooldown_for(active_unit, &skill));
                const int info_x =
                    4 + std::max(0, text_width(name)) + 2;
                if (info_x < width - 2) {
                    canvas.text(info_x, row,
                                clip_text(info, width - 2 - info_x),
                                ready ? mp_style : damage_style);
                }
            }
            break;
        }
        case Phase::Items: {
            if (item_list_.empty()) {
                break;
            }
            const int count = static_cast<int>(item_list_.size());
            const int first = count > inner_rows
                                  ? std::clamp(item_index_ - inner_rows / 2, 0,
                                               count - inner_rows)
                                  : 0;
            for (int i = 0; i < inner_rows && first + i < count; ++i) {
                const auto& entry =
                    item_list_[static_cast<std::size_t>(first + i)];
                const bool selected = first + i == item_index_;
                const int row = first_row + i;
                canvas.text(2, row, selected ? "> " : "  ",
                            selected ? accent_style : text_style);
                canvas.text(4, row,
                            clip_text(item_display_name(*entry.first),
                                      std::max(0, inner_width - 10)),
                            selected ? accent_style : text_style);
                const std::string info =
                    trf_or("battle.item_info", "x{0}", entry.second);
                if (inner_width > 12) {
                    canvas.text(width - 4 - text_width(info), row, info,
                                mp_style);
                }
            }
            break;
        }
        case Phase::Target: {
            const std::string label =
                target_mode_ == TargetMode::Attack
                    ? tr_or("battle.menu.attack", "Attack")
                    : (target_skill_ ? skill_display_name(*target_skill_)
                                     : std::string());
            canvas.text(2, first_row,
                        clip_text(
                            trf_or("battle.target_title",
                                   "Choose target: {}", label),
                            inner_width),
                        accent_style);
            if (inner_rows >= 2) {
                canvas.text(2, first_row + 1,
                            clip_text(
                                trf_or("battle.cursor_at", "Cursor: {0},{1}",
                                       cursor_x_, cursor_y_),
                                inner_width),
                            text_style);
            }
            if (inner_rows >= 3) {
                canvas.text(2, first_row + 2,
                            clip_text(
                                trf_or("battle.target_area", "Area cells: {0}",
                                       static_cast<int>(area_cells_.size())),
                                inner_width),
                            text_style);
            }
            break;
        }
        case Phase::EnemyWait: {
            const std::string name =
                active_ >= 0
                    ? units_[static_cast<std::size_t>(active_)].name
                    : std::string();
            canvas.text(2, first_row,
                        clip_text(
                            trf_or("battle.enemy_turn", "{} is acting...", name),
                            inner_width),
                        accent_style);
            break;
        }
        case Phase::Finished: {
            const std::string title =
                result_ == "win"   ? tr_or("battle.victory", "Victory!")
                : result_ == "defeat" ? tr_or("battle.defeat", "Defeat...")
                                      : tr_or("battle.fled", "Escaped!");
            Style title_style = accent_style;
            if (result_ == "win") {
                title_style = heal_style;
            } else if (result_ == "defeat") {
                title_style = damage_style;
            }
            canvas.text(2, first_row, clip_text(title, inner_width),
                        title_style);
            if (inner_rows >= 2) {
                canvas.text(2, first_row + 1,
                            clip_text(
                                trf_or("battle.result_stats",
                                       "Rounds: {0}  Damage dealt: {1}  "
                                       "Damage taken: {2}",
                                       round_, damage_dealt_, damage_taken_),
                                inner_width),
                            text_style);
            }
            if (inner_rows >= 3) {
                canvas.text(2, first_row + 2,
                            clip_text(
                                tr_or("battle.hint.continue",
                                      "Press Enter to continue"),
                                inner_width),
                            text_style);
            }
            break;
        }
        }
    }
};

// ===========================================================================
// TacticalBattle public wrapper
// ===========================================================================

std::expected<TacticalBattle, std::string> TacticalBattle::create(
    BattleSetup setup) {
    auto impl = std::make_unique<Impl>(std::move(setup));
    std::string error;
    if (!impl->initialize(error)) {
        if (error.empty()) {
            error = "invalid battle setup";
        }
        return std::unexpected(std::move(error));
    }
    return TacticalBattle(std::move(impl));
}

TacticalBattle::TacticalBattle(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

TacticalBattle::~TacticalBattle() = default;
TacticalBattle::TacticalBattle(TacticalBattle&&) noexcept = default;
TacticalBattle& TacticalBattle::operator=(TacticalBattle&&) noexcept = default;

void TacticalBattle::handle(Action action) {
    if (impl_) {
        impl_->handle(action);
    }
}

void TacticalBattle::handle_mouse(int x, int y, bool click) {
    if (impl_) {
        impl_->handle_mouse(x, y, click);
    }
}

void TacticalBattle::tick(int elapsed_ms) {
    if (impl_) {
        impl_->tick(elapsed_ms);
    }
}

bool TacticalBattle::finished() const {
    return impl_ && impl_->finished_;
}

std::string TacticalBattle::result() const {
    return impl_ ? impl_->result_ : std::string();
}

int TacticalBattle::rounds() const {
    return impl_ ? impl_->round_ : 0;
}

int TacticalBattle::damage_dealt() const {
    return impl_ ? impl_->damage_dealt_ : 0;
}

int TacticalBattle::damage_taken() const {
    return impl_ ? impl_->damage_taken_ : 0;
}

std::vector<const EnemyDef*> TacticalBattle::defeated_enemies() const {
    return impl_ ? impl_->defeated_enemies_
                 : std::vector<const EnemyDef*>{};
}

BattleView TacticalBattle::view() const {
    return impl_ ? impl_->build_view() : BattleView{};
}

void TacticalBattle::draw(Canvas& canvas, const BattleTheme& theme) const {
    if (impl_) {
        impl_->draw(canvas, theme);
    }
}

} // namespace gf::game
