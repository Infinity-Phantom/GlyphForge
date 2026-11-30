// GlyphForge - UI renderer for the 1.1 session state model.
//
// Every draw_* function is a Session member, so the renderer can read the
// session's private state directly. Scenario packages may customise the look
// through manifest.ui (palette, borders, map frame, dialogue position, HUD
// toggles, cursor glyph, title art). When a palette role is absent the drawing
// falls back to the monochrome 1.0 ink styles, so dark/light themes keep
// working exactly as before.
//
// UI text goes through gf::tr()/gf::trf(); the English strings live in
// lang/en.json so other languages can override them at runtime.

#include "session.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/lang.hpp"
#include "core/utf8.hpp"
#include "version.hpp"

namespace gf::game {
namespace {

// ---------------------------------------------------------------------------
// Monochrome base styles (1.0 look; used whenever a palette role is absent).
// ---------------------------------------------------------------------------

const Style kNormal{};
const Style kInverse{false, false, false, std::nullopt, std::nullopt};
const Style kBold{true, true, false, std::nullopt, std::nullopt};
const Style kInverseBold{false, true, false, std::nullopt, std::nullopt};

// ---------------------------------------------------------------------------
// Small geometry / text helpers
// ---------------------------------------------------------------------------

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

Rect centered_rect(const Canvas& canvas, int width, int height) {
    Rect rect;
    rect.w = std::min(width, canvas.width());
    rect.h = std::min(height, canvas.height());
    rect.x = (canvas.width() - rect.w) / 2;
    rect.y = (canvas.height() - rect.h) / 2;
    return rect;
}

bool rect_usable(const Rect& rect) { return rect.w >= 3 && rect.h >= 3; }

std::string playtime_text(std::int64_t milliseconds) {
    const std::int64_t total_seconds = std::max<std::int64_t>(0, milliseconds) / 1000;
    const std::int64_t hours = total_seconds / 3600;
    const std::int64_t minutes = (total_seconds % 3600) / 60;
    const std::int64_t seconds = total_seconds % 60;
    if (hours > 0) {
        return trf("hud.playtime_hm", hours, minutes);
    }
    return trf("hud.playtime_ms", minutes, seconds);
}

std::string bar_text(int value, int maximum, int width) {
    maximum = std::max(1, maximum);
    value = std::clamp(value, 0, maximum);
    width = std::max(1, width);
    const int filled = std::clamp(
        static_cast<int>((static_cast<long long>(value) * width + maximum - 1) /
                         maximum),
        0, width);
    std::string result = "[";
    for (int index = 0; index < width; ++index) {
        result += index < filled ? "\u2588" : "\u2591";
    }
    result += "]";
    return result;
}

void fill_row(Canvas& canvas, int row, const Style& style) {
    if (row < 0 || row >= canvas.height()) {
        return;
    }
    canvas.fill(0, row, canvas.width(), 1, style);
}

void draw_centered(Canvas& canvas, int row, int left, int width,
                   std::string_view text, const Style& style) {
    if (width <= 0) {
        return;
    }
    const std::string shown = truncate_to_width(text, width);
    const int x = left + std::max(0, (width - text_width(shown)) / 2);
    canvas.text(x, row, shown, style);
}

// Right-aligns text so that its last cell sits on `right_column`.
void put_right_at(Canvas& canvas, int row, int right_column,
                  std::string_view text, const Style& style) {
    if (row < 0 || row >= canvas.height() || right_column < 0) {
        return;
    }
    const std::string shown = truncate_to_width(text, right_column + 1);
    if (shown.empty()) {
        return;
    }
    const int x = std::max(0, right_column - text_width(shown) + 1);
    canvas.text(x, row, shown, style);
}

std::vector<std::string> wrap_lines(std::string_view text, int width) {
    if (width <= 0) {
        return {};
    }
    return wrap_text(text, width);
}

// ---------------------------------------------------------------------------
// Colours
// ---------------------------------------------------------------------------

Rgb contrast_color(Rgb color) {
    const int luminance = (299 * static_cast<int>(color.r) +
                           587 * static_cast<int>(color.g) +
                           114 * static_cast<int>(color.b)) /
                          1000;
    if (luminance >= 140) {
        return Rgb{0, 0, 0};
    }
    return Rgb{255, 255, 255};
}

// Places `style` on top of a filled bar: the bar background is preserved while
// the caller's foreground/emphasis is kept when it has one.
Style on_bar(Style style, const Style& bar) {
    style.ink = bar.ink;
    if (!style.bg.has_value() && bar.bg.has_value()) {
        style.bg = bar.bg;
    }
    if (!style.fg.has_value() && bar.fg.has_value()) {
        style.fg = bar.fg;
    }
    return style;
}

// Maps manifest.ui.palette role names to Styles. A missing role yields the
// supplied monochrome fallback. Inside a panel, plain foreground styles also
// take the panel background colour so text never leaves "holes" in the panel.
class Palette {
public:
    explicit Palette(const UiConfig& config) {
        for (const auto& [role, value] : config.palette) {
            if (const std::optional<Rgb> color = parse_rgb(value)) {
                colors_.emplace(role, *color);
            }
        }
    }

    std::optional<Rgb> color(std::string_view role) const {
        const auto found = colors_.find(role);
        if (found == colors_.end()) {
            return std::nullopt;
        }
        return found->second;
    }

    std::optional<Rgb> color_any(
        std::initializer_list<std::string_view> roles) const {
        for (const std::string_view role : roles) {
            if (const std::optional<Rgb> found = color(role)) {
                return found;
            }
        }
        return std::nullopt;
    }

    Style role(std::string_view name, const Style& fallback = Style{}) const {
        Style style = fallback;
        if (const std::optional<Rgb> found = color(name)) {
            style.fg = *found;
            style.ink = true;
        }
        return with_surface(style);
    }

    Style role_bold(std::string_view name, const Style& fallback = kBold) const {
        Style style = role(name, fallback);
        style.bold = true;
        return style;
    }

    Style text() const { return role("text", kNormal); }
    Style dim() const { return role("dim", kNormal); }
    Style title() const { return role_bold("title", kBold); }
    Style accent() const { return role("accent", kNormal); }
    Style accent_bold() const { return role_bold("accent", kBold); }
    Style gold() const { return role("gold", kNormal); }
    Style hp() const { return role("hp", kNormal); }
    Style mp() const { return role("mp", kNormal); }
    Style item() const { return role("item", kNormal); }
    Style npc() const { return role("npc", kNormal); }
    Style enemy() const { return role("enemy", kNormal); }
    Style dialogue() const { return role("dialogue", kNormal); }
    Style speaker() const { return role_bold("speaker", kInverseBold); }

    // Filled bands (top/bottom bars, toasts). Uses the panel colour when a
    // palette exists, otherwise the inverted monochrome theme.
    Style bar() const {
        if (const std::optional<Rgb> panel = color("panel")) {
            const Rgb foreground =
                color("text").value_or(contrast_color(*panel));
            return Style{false, false, false, foreground, *panel};
        }
        return kInverse;
    }

    Style selection() const {
        if (const std::optional<Rgb> cursor = color("cursor")) {
            return Style{false, false, false, contrast_color(*cursor), *cursor};
        }
        return kInverse;
    }

    Style selection_text(bool bold) const {
        if (const std::optional<Rgb> cursor = color("cursor")) {
            return Style{false, bold, false, contrast_color(*cursor), *cursor};
        }
        return bold ? kInverseBold : kInverse;
    }

    // RAII surface marker: while a panel is on screen its background colour is
    // applied to plain foreground styles.
    class SurfaceGuard {
    public:
        explicit SurfaceGuard(Palette& palette) : palette_(&palette) {
            ++palette_->surface_depth_;
        }
        ~SurfaceGuard() { --palette_->surface_depth_; }
        SurfaceGuard(const SurfaceGuard&) = delete;
        SurfaceGuard& operator=(const SurfaceGuard&) = delete;

    private:
        Palette* palette_;
    };

private:
    Style with_surface(Style style) const {
        if (surface_depth_ > 0 && style.ink && !style.bg.has_value()) {
            if (const std::optional<Rgb> panel = color("panel")) {
                style.bg = *panel;
            }
        }
        return style;
    }

    std::map<std::string, Rgb, std::less<>> colors_;
    int surface_depth_ = 0;
};

// ---------------------------------------------------------------------------
// Panels and menus
// ---------------------------------------------------------------------------

void draw_panel(Canvas& canvas, const Rect& rect, std::string_view title,
                const Palette& palette, const UiConfig& ui) {
    if (rect.w < 2 || rect.h < 2) {
        return;
    }
    const std::optional<Rgb> panel = palette.color("panel");
    Style border = palette.role("border", kNormal);
    if (panel.has_value()) {
        border.bg = *panel;
    }
    Style title_style = palette.title();
    if (panel.has_value()) {
        title_style.bg = *panel;
    }
    if (ui.borders == "none") {
        if (panel.has_value()) {
            canvas.fill(rect.x, rect.y, rect.w, rect.h,
                        Style{true, false, false, std::nullopt, *panel});
        }
        if (!title.empty()) {
            canvas.text(rect.x + 2, rect.y,
                        truncate_to_width(title, std::max(0, rect.w - 4)),
                        title_style);
        }
        return;
    }
    canvas.box(rect.x, rect.y, rect.w, rect.h, border, title,
               ui.borders == "double", &title_style);
}

void draw_menu_rows(Canvas& canvas, const Palette& palette, int x, int y,
                    int width, const std::vector<std::string>& entries,
                    const std::vector<bool>& enabled, int selected) {
    if (width <= 0 || entries.empty()) {
        return;
    }
    const std::size_t count = entries.size();
    const std::size_t use_enabled = enabled.size() == count ? count : 0;
    for (std::size_t index = 0; index < count; ++index) {
        const int row = y + static_cast<int>(index);
        if (row < 0 || row >= canvas.height()) {
            continue;
        }
        const bool is_selected = static_cast<int>(index) == selected;
        const bool is_enabled = use_enabled == 0 || enabled[index];
        if (is_selected) {
            canvas.fill(x, row, width, 1, palette.selection());
        }
        Style style = is_selected ? palette.selection_text(false)
                                  : (is_enabled ? palette.text()
                                                : palette.dim());
        const std::string label =
            (is_selected ? "\u25B8 " : "  ") + entries[index];
        canvas.text(x + 1, row,
                    truncate_to_width(label, std::max(0, width - 2)), style);
    }
}

void draw_slot_box(Canvas& canvas, Palette& palette, const UiConfig& ui,
                   const std::vector<std::string>& lines, int selected,
                   std::string_view title, std::string_view hints) {
    const int width = canvas.width();
    const int height = canvas.height();
    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 86), std::min(height - 2, 12));
    if (rect.w < 24 || rect.h < 6) {
        return;
    }
    draw_panel(canvas, rect, title, palette, ui);
    const Palette::SurfaceGuard surface(palette);
    const int visible = std::max(1, rect.h - 5);
    const int count = static_cast<int>(lines.size());
    const int clamped_selected = count == 0 ? 0 : std::clamp(selected, 0, count - 1);
    int start = 0;
    if (count > visible) {
        start = std::clamp(clamped_selected - visible + 1, 0, count - visible);
    }
    for (int offset = 0; offset < visible; ++offset) {
        const int index = start + offset;
        if (index >= count) {
            break;
        }
        const int row = rect.y + 2 + offset;
        const bool is_selected = index == clamped_selected;
        if (is_selected) {
            canvas.fill(rect.x + 1, row, rect.w - 2, 1, palette.selection());
        }
        const Style style = is_selected ? palette.selection_text(false)
                                        : palette.text();
        canvas.text(rect.x + 3, row,
                    truncate_to_width(lines[static_cast<std::size_t>(index)],
                                      std::max(0, rect.w - 6)),
                    style);
    }
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(hints, std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Scenario data helpers (all defensive: missing ids are skipped)
// ---------------------------------------------------------------------------

std::string permission_summary(const Package& package) {
    const std::vector<std::string> permissions =
        package.manifest().permissions.describe();
    if (permissions.empty()) {
        return tr("info.permissions_none");
    }
    std::string result;
    for (std::size_t index = 0; index < permissions.size(); ++index) {
        if (index > 0) {
            result += ", ";
        }
        result += permissions[index];
    }
    return result;
}

std::string equip_slot_label(EquipSlot slot) {
    switch (slot) {
    case EquipSlot::Weapon:
        return tr("inventory.slot.weapon");
    case EquipSlot::Armor:
        return tr("inventory.slot.armor");
    case EquipSlot::Accessory:
        return tr("inventory.slot.accessory");
    }
    return tr("inventory.slot.other");
}

std::string item_kind_label(ItemKind kind) {    switch (kind) {
    case ItemKind::Heal:
        return tr("inventory.kind.heal");
    case ItemKind::Mana:
        return tr("inventory.kind.mana");
    case ItemKind::Key:
        return tr("inventory.kind.key");
    case ItemKind::Weapon:
        return tr("inventory.kind.weapon");
    case ItemKind::Armor:
        return tr("inventory.kind.armor");
    case ItemKind::Accessory:
        return tr("inventory.kind.accessory");
    }
    return tr("inventory.kind.item");
}

std::string skill_kind_label(SkillDef::Kind kind) {
    return kind == SkillDef::Kind::Passive ? tr("skills.kind.passive")
                                            : tr("skills.kind.active");
}

std::string skill_target_label(SkillDef::Target target) {
    switch (target) {
    case SkillDef::Target::Enemy:
        return tr("skills.target.enemy");
    case SkillDef::Target::Ally:
        return tr("skills.target.ally");
    case SkillDef::Target::Self:
        return tr("skills.target.self");
    case SkillDef::Target::Tile:
        return tr("skills.target.tile");
    }
    return tr("skills.target.enemy");
}

std::string skill_shape_label(SkillDef::Shape shape) {
    switch (shape) {
    case SkillDef::Shape::Single:
        return tr("skills.shape.single");
    case SkillDef::Shape::Radius:
        return tr("skills.shape.radius");
    case SkillDef::Shape::Line:
        return tr("skills.shape.line");
    case SkillDef::Shape::Cross:
        return tr("skills.shape.cross");
    }
    return tr("skills.shape.single");
}

bool is_item_equipped(const ProgressionState& progression,
                      std::string_view item_id) {
    for (const auto& [slot, equipped] : progression.equipment) {
        (void)slot;
        if (equipped == item_id) {
            return true;
        }
    }
    return false;
}

const ItemDef* equipped_item_at(const Package& package,
                                const ProgressionState& progression,
                                EquipSlot slot) {
    const std::string key(equip_slot_name(slot));
    const auto found = progression.equipment.find(key);
    if (found == progression.equipment.end() || found->second.empty()) {
        return nullptr;
    }
    return package.find_item(found->second);
}

std::string item_bonus_summary(const ItemDef& item) {
    std::string result;
    const auto add = [&result](std::string_view label, int value) {
        if (value == 0) {
            return;
        }
        if (!result.empty()) {
            result += "  ";
        }
        result += std::format("{}{}", value > 0 ? "+" : "", value);
        result += label;
    };
    add(tr("inventory.bonus_hp"), item.bonus_hp);
    add(tr("inventory.bonus_mp"), item.bonus_mp);
    add(tr("inventory.bonus_atk"), item.bonus_atk);
    add(tr("inventory.bonus_def"), item.bonus_def);
    add(tr("inventory.bonus_speed"), item.bonus_speed);
    return result;
}

std::string class_skill_names(const Package& package, const ClassDef& cls) {
    std::string result;
    for (const std::string& skill_id : cls.skills) {
        const SkillDef* skill = package.find_skill(skill_id);
        if (skill == nullptr) {
            continue;
        }
        if (!result.empty()) {
            result += ", ";
        }
        result += skill->name;
    }
    return result;
}

std::vector<std::pair<int, int>> path_hint_cells(
    const std::deque<std::pair<int, int>>& path) {
    std::vector<std::pair<int, int>> cells;
    cells.reserve(path.size());
    for (const auto& step : path) {
        cells.push_back(step);
    }
    return cells;
}

struct AchievementRow {
    const AchievementDef* definition = nullptr;
    int depth = 0;
    bool unlocked = false;
};

std::vector<AchievementRow> achievement_rows(const Manifest& manifest,
                                             const ProfileData& profile) {
    std::vector<AchievementRow> rows;
    std::set<std::string, std::less<>> visited;
    std::function<void(std::string_view, int)> walk =
        [&](std::string_view parent, int depth) {
            if (depth > 16) {
                return;
            }
            for (const AchievementDef* child :
                 achievement_children(manifest, parent)) {
                if (child == nullptr) {
                    continue;
                }
                if (!visited.insert(child->id).second) {
                    continue;
                }
                const bool unlocked = achievement_unlocked(profile, child->id);
                if (!child->hidden || unlocked) {
                    rows.push_back(AchievementRow{child, depth, unlocked});
                }
                walk(child->id, depth + 1);
            }
        };
    walk("", 0);
    return rows;
}

bool too_small(const Canvas& canvas) {
    return canvas.width() < 64 || canvas.height() < 20;
}

// ---------------------------------------------------------------------------
// Misc styles shared by several screens
// ---------------------------------------------------------------------------

Style player_style(const Manifest& manifest, const ProgressionState& progression,
                   const Palette& palette) {
    if (const std::optional<Rgb> color = palette.color("player")) {
        return Style{true, true, false, *color, std::nullopt};
    }
    const std::string_view class_id =
        progression.class_id.empty() ? std::string_view(manifest.player.class_id)
                                     : std::string_view(progression.class_id);
    if (const ClassDef* cls = find_effective_class(manifest, class_id)) {
        if (const std::optional<Rgb> color = parse_rgb(cls->color)) {
            return Style{true, true, false, *color, std::nullopt};
        }
    }
    return kInverseBold;
}

Style tile_style(const TileDef& tile, const Palette& palette) {
    Style style = palette.text();
    if (const std::optional<Rgb> fg = parse_rgb(tile.fg)) {
        style.fg = *fg;
        style.ink = true;
    }
    if (const std::optional<Rgb> bg = parse_rgb(tile.bg)) {
        style.bg = *bg;
    } else if (const std::optional<Rgb> map_bg = palette.color("map_bg")) {
        style.bg = *map_bg;
    }
    return style;
}

// Keeps map entities over the configured map background instead of leaving
// theme-coloured "holes" around their glyphs.
Style on_map(Style style, const Palette& palette) {
    if (style.ink && !style.bg.has_value()) {
        if (const std::optional<Rgb> background = palette.color("map_bg")) {
            style.bg = *background;
        }
    }
    return style;
}

Style npc_style(const NpcDef& npc, const Palette& palette) {
    if (const std::optional<Rgb> color = parse_rgb(npc.color)) {
        return Style{true, true, false, *color, std::nullopt};
    }
    if (const std::optional<Rgb> color = palette.color("npc")) {
        return Style{true, true, false, *color, std::nullopt};
    }
    return kNormal;
}

Style hover_style(const Palette& palette) {
    if (const std::optional<Rgb> cursor = palette.color("cursor")) {
        return Style{false, false, false, contrast_color(*cursor), *cursor};
    }
    return kInverse;
}

std::string theme_name(Theme theme) {
    return tr(theme == Theme::Dark ? "app.theme.dark" : "app.theme.light");
}

void draw_too_small(Canvas& canvas) {
    canvas.text(1, 1, tr("ui.too_small_1"), kBold);
    canvas.text(1, 3, tr("ui.too_small_2"), kNormal);
}

void draw_no_scenario(Canvas& canvas) {
    canvas.text(1, 1, tr("ui.no_scenario"), kBold);
}

} // namespace

// ---------------------------------------------------------------------------
// Main draw dispatch
// ---------------------------------------------------------------------------

void Session::draw(Canvas& canvas) const {
    canvas.clear(kNormal);
    if (too_small(canvas)) {
        draw_too_small(canvas);
        return;
    }
    if (package_ == nullptr) {
        draw_no_scenario(canvas);
        return;
    }
    switch (state_) {
    case SessionState::Title:
        draw_title(canvas);
        break;
    case SessionState::ClassSelect:
        draw_class_select(canvas);
        break;
    case SessionState::Explore:
        draw_explore(canvas);
        break;
    case SessionState::Pause:
        draw_explore(canvas);
        draw_pause(canvas);
        break;
    case SessionState::Inventory:
        draw_explore(canvas);
        draw_inventory(canvas);
        break;
    case SessionState::Status:
        draw_explore(canvas);
        draw_status(canvas);
        break;
    case SessionState::Stats:
        draw_explore(canvas);
        draw_stats(canvas);
        break;
    case SessionState::Skills:
        draw_explore(canvas);
        draw_skills(canvas);
        break;
    case SessionState::Achievements:
        draw_explore(canvas);
        draw_achievements(canvas);
        break;
    case SessionState::SaveMenu:
        draw_explore(canvas);
        draw_save_menu(canvas);
        break;
    case SessionState::LoadMenu:
        draw_explore(canvas);
        draw_load_menu(canvas);
        break;
    case SessionState::Info:
        draw_info(canvas);
        break;
    case SessionState::Dialogue:
        draw_explore(canvas);
        draw_dialogue(canvas);
        break;
    case SessionState::Choice:
        draw_explore(canvas);
        draw_choice(canvas);
        break;
    case SessionState::Wait:
        draw_explore(canvas);
        break;
    case SessionState::Battle:
        draw_battle(canvas);
        break;
    case SessionState::CommandOutput:
        draw_explore(canvas);
        draw_output(canvas);
        break;
    case SessionState::Ending:
        draw_ending(canvas);
        break;
    }
    if (state_ != SessionState::Ending && state_ != SessionState::Battle) {
        draw_toasts(canvas);
    }
}

void Session::draw_menu(Canvas& canvas, int x, int y, int width,
                        const std::vector<std::string>& entries, int selected,
                        bool enabled_all) const {
    UiConfig empty_ui;
    Palette palette(package_ != nullptr ? package_->manifest().ui : empty_ui);
    std::vector<std::string> labels = entries;
    if (!enabled_all && selected >= 0 &&
        selected < static_cast<int>(labels.size())) {
        labels[static_cast<std::size_t>(selected)] += tr("ui.unavailable");
    }
    const std::vector<bool> enabled(labels.size(), true);
    draw_menu_rows(canvas, palette, x, y, width, labels, enabled, selected);
}

void Session::draw_toasts(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    Palette palette(package_->manifest().ui);
    const Style bar = palette.bar();
    int row = 3;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it) {
        if (row >= canvas.height() - 3 || it->text.empty()) {
            break;
        }
        const std::string shown =
            truncate_to_width(it->text, std::max(0, canvas.width() - 8));
        if (shown.empty()) {
            continue;
        }
        const int width = text_width(shown);
        canvas.fill(2, row, width + 2, 1, bar);
        canvas.text(3, row, shown,
                    on_bar(palette.role_bold("toast", kBold), bar));
        ++row;
    }
}

// ---------------------------------------------------------------------------
// Title screen
// ---------------------------------------------------------------------------

void Session::draw_title(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("title.header"),
                on_bar(palette.role_bold("title", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 trf("title.status", theme_name(theme_), package_->source_name(),
                     gf::kVersion),
                 on_bar(palette.text(), bar));

    const Rect panel =
        centered_rect(canvas, std::min(width - 4, 78), std::min(height - 2, 26));
    if (!rect_usable(panel)) {
        return;
    }
    draw_panel(canvas, panel, "", palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const auto entries = title_menu();
    const int menu_height = static_cast<int>(entries.size());
    const int footer_row = panel.y + panel.h - 2;
    const int menu_y = footer_row - 1 - menu_height;
    const int content_left = panel.x + 4;
    const int content_width = std::max(8, panel.w - 8);

    int row = panel.y + 2;
    if (!ui.title_art.empty()) {
        for (const std::string& line : ui.title_art) {
            if (row >= menu_y - 1) {
                break;
            }
            draw_centered(canvas, row, content_left, content_width, line,
                          palette.title());
            ++row;
        }
    } else {
        draw_centered(canvas, row, content_left, content_width,
                      tr("title.logo"), palette.title());
        ++row;
        if (row < menu_y - 1) {
            draw_centered(canvas, row, content_left, content_width,
                          tr("title.tagline"), palette.dim());
            ++row;
        }
    }

    if (row < menu_y - 2) {
        row += 1;
        draw_centered(canvas, row, content_left, content_width, manifest.title,
                      palette.role_bold("text", kBold));
        ++row;
        if (!manifest.subtitle.empty() && row < menu_y - 1) {
            draw_centered(canvas, row, content_left, content_width,
                          manifest.subtitle, palette.dim());
        }
    }

    std::vector<std::string> labels;
    labels.reserve(entries.size());
    for (const TitleEntry& entry : entries) {
        std::string label = entry.label;
        if (!entry.enabled) {
            label += tr("title.no_saves");
        }
        labels.push_back(std::move(label));
    }
    const std::vector<bool> enabled(labels.size(), true);
    const int clamped_title =
        labels.empty() ? 0 : std::clamp(title_index_, 0,
                                        static_cast<int>(labels.size()) - 1);
    draw_menu_rows(canvas, palette, content_left, menu_y, content_width, labels,
                   enabled, clamped_title);

    std::string footer = tr("title.footer");
    if (!manifest.language.empty()) {
        footer += trf("title.footer_language", manifest.language);
    }
    canvas.text(panel.x + 2, footer_row,
                truncate_to_width(footer, std::max(0, panel.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Class selection
// ---------------------------------------------------------------------------

void Session::draw_class_select(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("title.class_header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 truncate_to_width(manifest.title, std::max(0, width / 2)),
                 on_bar(palette.dim(), bar));

    const Rect panel =
        centered_rect(canvas, std::min(width - 4, 88), std::min(height - 2, 24));
    if (!rect_usable(panel)) {
        return;
    }
    draw_panel(canvas, panel, tr("title.class_title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const std::vector<ClassDef>& classes = manifest.classes;
    const int footer_row = panel.y + panel.h - 2;
    if (classes.empty()) {
        canvas.text(panel.x + 3, panel.y + 2, tr("title.class_none"),
                    palette.text());
        canvas.text(panel.x + 3, panel.y + 4, tr("title.class_none_hint"),
                    palette.dim());
        canvas.text(panel.x + 2, footer_row,
                    truncate_to_width(tr("title.class_footer_empty"),
                                      std::max(0, panel.w - 4)),
                    palette.dim());
        return;
    }

    const int rows_visible = std::max(1, footer_row - (panel.y + 2) - 2);
    const int list_width = std::clamp(panel.w / 3, 18, std::max(18, panel.w - 26));
    const int count = static_cast<int>(classes.size());
    const int selected = std::clamp(class_index_, 0, count - 1);
    int start = 0;
    if (count > rows_visible) {
        start = std::clamp(selected - rows_visible + 1, 0, count - rows_visible);
    }
    for (int offset = 0; offset < rows_visible; ++offset) {
        const int index = start + offset;
        if (index >= count) {
            break;
        }
        const int row = panel.y + 2 + offset;
        const bool is_selected = index == selected;
        if (is_selected) {
            canvas.fill(panel.x + 1, row, list_width, 1, palette.selection());
        }
        const ClassDef& cls = classes[static_cast<std::size_t>(index)];
        Style marker_style = is_selected ? palette.selection_text(false)
                                         : palette.role("accent", kNormal);
        if (const std::optional<Rgb> color = parse_rgb(cls.color)) {
            marker_style = Style{true, true, false, *color, std::nullopt};
        }
        const Style name_style =
            is_selected ? palette.selection_text(true) : palette.text();
        canvas.text(panel.x + 2, row,
                    truncate_to_width(cls.glyph, 2), marker_style);
        canvas.text(panel.x + 4, row,
                    truncate_to_width(cls.name, std::max(0, list_width - 4)),
                    name_style);
    }

    // Details of the highlighted class.
    const ClassDef& cls = classes[static_cast<std::size_t>(selected)];
    const int detail_x = panel.x + 2 + list_width + 2;
    const int detail_width = std::max(8, panel.x + panel.w - 2 - detail_x);
    int row = panel.y + 2;
    const auto line = [&](std::string_view text, const Style& style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(detail_x, row,
                    truncate_to_width(text, detail_width), style);
        ++row;
    };

    ProgressionState preview;
    preview.class_id = cls.id;
    const DerivedStats stats =
        derive_player_stats(manifest, manifest.player, preview, 1);
    line(cls.name, palette.title());
    line(trf("title.class_stats", stats.max_hp, stats.max_mp, stats.atk,
             stats.def),
         palette.accent());
    line(trf("title.class_speed", stats.speed, stats.move, stats.range),
         palette.accent());
    line(trf("title.class_bonuses", cls.bonus_hp, cls.bonus_mp, cls.bonus_atk,
             cls.bonus_def, cls.bonus_speed),
         palette.dim());
    line(trf("title.class_growth", cls.growth_hp, cls.growth_mp,
             cls.growth_atk, cls.growth_def, cls.growth_speed),
         palette.dim());
    const std::string skills = class_skill_names(*package_, cls);
    line(skills.empty() ? tr("title.class_skills_none")
                        : trf("title.class_skills", skills),
         palette.dim());
    ++row;
    const std::string description =
        cls.description.empty() ? tr("ui.no_description") : cls.description;
    for (const std::string& wrapped :
         wrap_lines(description, detail_width)) {
        line(wrapped, palette.text());
    }

    canvas.text(panel.x + 2, footer_row,
                truncate_to_width(tr("title.class_footer"),
                                  std::max(0, panel.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Exploration
// ---------------------------------------------------------------------------

void Session::draw_map_view(Canvas& canvas, int top, int height,
                            bool with_player) const {
    // Reset the mouse-mapping cache first: every early return must leave it in
    // a valid "no viewport" state.
    view_top_ = top;
    view_left_ = 0;
    view_width_ = 0;
    view_height_ = 0;
    view_origin_x_ = 0;
    view_origin_y_ = 0;

    if (package_ == nullptr || map_ == nullptr || height <= 0 ||
        canvas.width() <= 0) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int canvas_width = canvas.width();
    const int canvas_height = canvas.height();

    int left = 0;
    int width = canvas_width;
    int top_row = top;
    int rows = std::min(height, canvas_height - top);
    if (rows <= 0) {
        return;
    }
    if (ui.map_frame == "single" || ui.map_frame == "double") {
        if (width < 3 || rows < 3) {
            return;
        }
        const Style border = palette.role("border", kNormal);
        canvas.box(left, top_row, width, rows, border, std::string_view{},
                   ui.map_frame == "double");
        ++left;
        ++top_row;
        width -= 2;
        rows -= 2;
    }
    view_left_ = left;
    view_top_ = top_row;
    view_width_ = width;
    view_height_ = rows;
    if (width <= 0 || rows <= 0) {
        return;
    }

    const int map_width = std::max(1, map_->width);
    const int map_height = std::max(1, map_->height);
    const int origin_x =
        map_width <= width
            ? -((width - map_width) / 2)
            : std::clamp(px_ - width / 2, 0, map_width - width);
    const int origin_y =
        map_height <= rows
            ? -((rows - map_height) / 2)
            : std::clamp(py_ - rows / 2, 0, map_height - rows);
    view_origin_x_ = origin_x;
    view_origin_y_ = origin_y;

    if (const std::optional<Rgb> background = palette.color("map_bg")) {
        canvas.fill(left, top_row, width, rows,
                    Style{true, false, false, std::nullopt, *background});
    }

    // Terrain. Per-tile fg/bg colours override the palette text/map colours.
    const int bottom = top_row + rows - 1;
    for (int screen_y = top_row; screen_y <= bottom; ++screen_y) {
        const int map_y = screen_y - top_row + origin_y;
        if (!map_->in_bounds(0, map_y)) {
            continue;
        }
        for (int screen_x = left; screen_x < left + width; ++screen_x) {
            const int map_x = screen_x - left + origin_x;
            if (!map_->in_bounds(map_x, map_y)) {
                continue;
            }
            const TileDef& tile = map_->tile(map_x, map_y);
            canvas.put(screen_x, screen_y, tile.glyph,
                       tile_style(tile, palette));
        }
    }

    // Remaining BFS path hint.
    const std::vector<std::pair<int, int>> path = path_hint_cells(walk_path_);
    if (!path.empty()) {
        const Style path_style =
            on_map(palette.role("accent", palette.dim()), palette);
        for (const auto& step : path) {
            const int screen_x = step.first - origin_x + left;
            const int screen_y = step.second - origin_y + top_row;
            if (screen_x < left || screen_x >= left + width ||
                screen_y < top_row || screen_y > bottom) {
                continue;
            }
            canvas.put(screen_x, screen_y, "\u00B7", path_style);
        }
    }

    // Hover highlight sits under entities so NPCs and the player stay visible.
    if (hover_tile_.has_value() && map_->in_bounds(hover_tile_->first,
                                                   hover_tile_->second)) {
        const int screen_x = hover_tile_->first - origin_x + left;
        const int screen_y = hover_tile_->second - origin_y + top_row;
        if (screen_x >= left && screen_x < left + width &&
            screen_y >= top_row && screen_y <= bottom) {
            const std::string glyph =
                ui.cursor_glyph.empty() ? std::string("+") : ui.cursor_glyph;
            canvas.put(screen_x, screen_y, glyph, hover_style(palette));
        }
    }

    for (const NpcDef& npc : map_->npcs) {
        const int screen_x = npc.x - origin_x + left;
        const int screen_y = npc.y - origin_y + top_row;
        if (screen_x < left || screen_x >= left + width ||
            screen_y < top_row || screen_y > bottom) {
            continue;
        }
        canvas.put(screen_x, screen_y, npc.glyph,
                   on_map(npc_style(npc, palette), palette));
    }

    if (with_player) {
        const int screen_x = px_ - origin_x + left;
        const int screen_y = py_ - origin_y + top_row;
        if (screen_x >= left && screen_x < left + width &&
            screen_y >= top_row && screen_y <= bottom) {
            canvas.put(screen_x, screen_y, player_.glyph,
                       on_map(player_style(manifest, progression_, palette),
                              palette));
        }
    }
}

void Session::draw_explore(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    // Top bar: title, map name, location and the HUD.
    fill_row(canvas, 0, bar);
    std::string heading = trf("hud.heading_title", manifest.title);
    if (map_ != nullptr) {
        heading = trf("hud.heading", manifest.title, map_->name, px_, py_);
    }
    canvas.text(2, 0,
                truncate_to_width(heading, std::max(0, width / 2)),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    if (ui.show_hud) {
        int right = width - 3;
        const auto segment = [&](std::string_view text, const Style& style) {
            if (text.empty() || right <= 2) {
                return;
            }
            const std::string shown = truncate_to_width(text, right - 1);
            if (shown.empty()) {
                return;
            }
            const int segment_width = text_width(shown);
            const int x = right - segment_width + 1;
            if (x >= 2) {
                canvas.text(x, 0, shown, on_bar(style, bar));
            }
            right = x - 2;
        };
        if (ui.show_playtime) {
            segment(playtime_text(playtime_ms_), palette.text());
        }
        segment(trf("hud.gold", player_.gold), palette.gold());
        segment(trf("hud.mp", player_.mp, player_.max_mp), palette.mp());
        segment(trf("hud.hp", player_.hp, player_.max_hp), palette.hp());
        segment(trf("hud.level", player_.level), palette.text());
        segment(player_.name, palette.role_bold("player", kBold));
    }

    // Map area: rows 1 .. height-2, hint bar on the last row.
    draw_map_view(canvas, 1, height - 2, true);
    if (map_ == nullptr) {
        draw_centered(canvas, 2, 0, width, tr("hud.no_map"), palette.dim());
    }

    fill_row(canvas, height - 1, bar);
    const std::string location =
        trf("hud.facing", facing_name(facing_), px_, py_);
    canvas.text(2, height - 1,
                truncate_to_width(location, std::max(0, width / 2)),
                on_bar(palette.text(), bar));
    if (ui.show_hints) {
        const std::string hints =
            trf("app.controls.hints", tr("app.controls.move"),
                tr("app.controls.interact"), tr("app.controls.inventory"),
                tr("app.controls.skills"), tr("app.controls.achievements"),
                tr("app.controls.menu"), tr("app.controls.theme"));
        const int available =
            width - 6 - text_width(location);
        if (available > 12) {
            put_right_at(canvas, height - 1, width - 3,
                         truncate_to_width(hints, available),
                         on_bar(palette.dim(), bar));
        }
    }
}

// ---------------------------------------------------------------------------
// Dialogue and choices
// ---------------------------------------------------------------------------

void Session::draw_dialogue(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const bool at_top = ui.dialogue_position == "top";
    const int box_height = std::min(8, height - 2);
    if (box_height < 4) {
        return;
    }
    const Rect rect{1, at_top ? 1 : height - box_height, width - 2, box_height};
    draw_panel(canvas, rect, "", palette, ui);
    const Palette::SurfaceGuard surface(palette);
    const int inner_width = std::max(4, rect.w - 6);

    if (!dialogue_.speaker.empty()) {
        canvas.text(rect.x + 3, rect.y + 1,
                    truncate_to_width(dialogue_.speaker, inner_width),
                    palette.speaker());
    }
    const std::u32string characters = utf8_decode(dialogue_.rendered);
    std::size_t visible = characters.size();
    if (dialogue_.visible < static_cast<double>(characters.size())) {
        visible = static_cast<std::size_t>(
            std::max(0.0, dialogue_.visible));
        visible = std::min(visible, characters.size());
    }
    const std::string shown = utf8_encode(
        std::u32string_view(characters).substr(0, visible));
    const std::vector<std::string> lines = wrap_lines(shown, inner_width);
    int row = rect.y + (dialogue_.speaker.empty() ? 1 : 2);
    const int last_row = rect.y + rect.h - 2;
    for (const std::string& line : lines) {
        if (row > last_row) {
            break;
        }
        canvas.text(rect.x + 3, row, line, palette.dialogue());
        ++row;
    }
    if (visible >= characters.size()) {
        canvas.text(rect.x + rect.w - 4, rect.y + rect.h - 2, "\u25BC",
                    palette.accent());
    }
}

void Session::draw_choice(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const bool at_top = ui.dialogue_position == "top";
    if (width < 8 || height < 8) {
        return;
    }
    const int inner_width = std::max(4, width - 8);
    const std::vector<std::string> prompt_lines =
        wrap_lines(choice_.prompt, inner_width);
    const int option_count = static_cast<int>(choice_.options.size());
    const int wanted = static_cast<int>(prompt_lines.size()) + option_count + 4;
    const int box_height = std::min(height - 2, std::max(7, wanted));
    const Rect rect{1, at_top ? 1 : height - box_height, width - 2, box_height};
    draw_panel(canvas, rect, "", palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const int inner_right = rect.x + rect.w - 3;
    const int text_width_limit = std::max(4, inner_right - (rect.x + 3) + 1);
    int option_rows = option_count;
    const int max_option_rows = std::max(1, box_height - 4);
    if (option_rows > max_option_rows) {
        option_rows = max_option_rows;
    }
    int start = 0;
    if (option_count > option_rows) {
        const int selected = std::clamp(choice_.selected, 0, option_count - 1);
        start = std::clamp(selected - option_rows + 1, 0, option_count - option_rows);
    }
    const int options_top = rect.y + rect.h - 2 - option_rows;

    int row = rect.y + 1;
    for (const std::string& line : prompt_lines) {
        if (row >= options_top - 1) {
            break;
        }
        canvas.text(rect.x + 3, row,
                    truncate_to_width(line, text_width_limit),
                    palette.role_bold("text", kBold));
        ++row;
    }
    for (int offset = 0; offset < option_rows; ++offset) {
        const int index = start + offset;
        if (index >= option_count) {
            break;
        }
        const int option_row = options_top + offset;
        const bool is_selected = index == choice_.selected;
        if (is_selected) {
            canvas.fill(rect.x + 2, option_row, rect.w - 4, 1,
                        palette.selection());
        }
        const Style style = is_selected ? palette.selection_text(false)
                                        : palette.text();
        const std::string label =
            (is_selected ? "\u25B8 " : "  ") +
            choice_.options[static_cast<std::size_t>(index)].label;
        canvas.text(rect.x + 3, option_row,
                    truncate_to_width(label, text_width_limit), style);
    }
}

// ---------------------------------------------------------------------------
// Pause menu
// ---------------------------------------------------------------------------

void Session::draw_pause(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const UiConfig& ui = package_->manifest().ui;
    Palette palette(ui);
    const auto entries = pause_menu();
    const int count = static_cast<int>(entries.size());
    const Rect rect =
        centered_rect(canvas, 38, std::max(6, count + 5));
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("pause.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    std::vector<std::string> labels;
    std::vector<bool> enabled;
    labels.reserve(entries.size());
    enabled.reserve(entries.size());
    for (const PauseEntry& entry : entries) {
        labels.push_back(entry.label);
        enabled.push_back(entry.enabled);
    }
    const int selected =
        labels.empty() ? 0 : std::clamp(pause_index_, 0,
                                        static_cast<int>(labels.size()) - 1);
    draw_menu_rows(canvas, palette, rect.x + 2, rect.y + 2, rect.w - 4, labels,
                   enabled, selected);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(tr("pause.footer"),
                                  std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Inventory
// ---------------------------------------------------------------------------

void Session::draw_inventory(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("inventory.header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3, trf("hud.gold", player_.gold),
                 on_bar(palette.gold(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 88), std::min(height - 2, 22));
    if (rect.w < 30 || rect.h < 10) {
        return;
    }
    draw_panel(canvas, rect, tr("inventory.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const auto items = inventory_list();
    const int count = static_cast<int>(items.size());
    const int inner_left = rect.x + 2;
    const int inner_right = rect.x + rect.w - 3;
    const int footer_row = rect.y + rect.h - 2;
    const int split = inner_left + std::max(20, (inner_right - inner_left) * 11 / 20);
    const int list_rows = std::max(1, footer_row - (rect.y + 2) - 1);
    const int selected = count == 0 ? 0 : std::clamp(inventory_index_, 0, count - 1);
    int start = 0;
    if (count > list_rows) {
        start = std::clamp(selected - list_rows + 1, 0, count - list_rows);
    }

    for (int row = rect.y + 1; row < footer_row; ++row) {
        canvas.put(split, row, "\u2502", palette.role("border", palette.dim()));
    }

    for (int offset = 0; offset < list_rows; ++offset) {
        const int index = start + offset;
        if (index >= count) {
            break;
        }
        const int row = rect.y + 2 + offset;
        const bool is_selected = index == selected;
        if (is_selected) {
            canvas.fill(inner_left, row, split - inner_left - 1, 1,
                        palette.selection());
        }
        const Style line_style =
            is_selected ? palette.selection_text(false) : palette.text();
        const auto& [item, item_count] = items[static_cast<std::size_t>(index)];
        const std::string marker =
            is_item_equipped(progression_, item->id) ? "[E]" : "   ";
        Style glyph_style = is_selected ? line_style : palette.item();
        if (const std::optional<Rgb> color = parse_rgb(item->color)) {
            glyph_style = Style{true, true, false, *color, std::nullopt};
        }
        canvas.text(inner_left + 1, row, marker, line_style);
        canvas.text(inner_left + 5, row, truncate_to_width(item->glyph, 2),
                    glyph_style);
        canvas.text(inner_left + 7, row,
                    truncate_to_width(
                        trf("inventory.item_line", item->name, item_count,
                            item_kind_label(item->kind)),
                        std::max(0, split - inner_left - 8)),
                    line_style);
    }
    if (count == 0) {
        canvas.text(inner_left + 1, rect.y + 2, tr("inventory.empty"),
                    palette.dim());
    }

    // Right pane: selected item details followed by equipment and stats.
    const int detail_x = split + 2;
    const int detail_width = std::max(4, inner_right - detail_x + 1);
    int row = rect.y + 2;
    const auto line = [&](std::string_view text, const Style& style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(detail_x, row,
                    truncate_to_width(text, detail_width), style);
        ++row;
    };

    int equipment_top = footer_row - 5;
    if (count > 0) {
        const ItemDef& item = *items[static_cast<std::size_t>(selected)].first;
        line(item.name, palette.title());
        const bool equipped = is_item_equipped(progression_, item.id);
        line(trf("inventory.detail_line", item_kind_label(item.kind),
                 equipped ? tr("inventory.kind.equipped")
                          : tr("inventory.kind.in_pack"),
                 items[static_cast<std::size_t>(selected)].second),
             palette.dim());
        const std::string bonuses = item_bonus_summary(item);
        if (!bonuses.empty()) {
            line(bonuses, palette.accent());
        }
        if (item.price > 0) {
            line(trf("inventory.price", item.price), palette.gold());
        }
        const std::string description =
            item.description.empty() ? tr("ui.no_description") : item.description;
        for (const std::string& wrapped :
             wrap_lines(description, detail_width)) {
            if (row >= equipment_top - 1) {
                break;
            }
            line(wrapped, palette.text());
        }
    } else {
        line(tr("inventory.empty_hint"), palette.dim());
    }

    const DerivedStats stats =
        derive_player_stats(manifest, manifest.player, progression_, player_.level);
    const std::array<EquipSlot, 3> slots{EquipSlot::Weapon, EquipSlot::Armor,
                                        EquipSlot::Accessory};
    int equipment_row = equipment_top;
    if (equipment_row > row) {
        canvas.text(detail_x, equipment_row, tr("ui.equipment"),
                    palette.role("accent", kBold));
        ++equipment_row;
        for (const EquipSlot slot : slots) {
            if (equipment_row > footer_row - 2) {
                break;
            }
            const ItemDef* equipped = equipped_item_at(*package_, progression_, slot);
            const std::string label =
                trf("inventory.slot_line", equip_slot_label(slot),
                    equipped != nullptr ? equipped->name
                                        : tr("inventory.empty_slot"));
            canvas.text(detail_x, equipment_row,
                        truncate_to_width(label, detail_width),
                        equipped != nullptr ? palette.text() : palette.dim());
            ++equipment_row;
        }
    }
    if (footer_row - 1 > row) {
        canvas.text(detail_x, footer_row - 1,
                    truncate_to_width(
                        trf("inventory.stats_line", 
                                    stats.max_hp, stats.max_mp, stats.atk,
                                    stats.def, stats.speed),
                        detail_width),
                    palette.dim());
    }

    canvas.text(rect.x + 2, footer_row,
                truncate_to_width(
                    count == 0 ? tr("inventory.footer_empty")
                               : tr("inventory.footer"),
                    std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

void Session::draw_status(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("status.header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 truncate_to_width(manifest.player.name, std::max(0, width / 2)),
                 on_bar(palette.dim(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 68), std::min(height - 2, 20));
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("status.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const DerivedStats stats =
        derive_player_stats(manifest, manifest.player, progression_, player_.level);
    const std::string_view class_id =
        progression_.class_id.empty() ? std::string_view(manifest.player.class_id)
                                      : std::string_view(progression_.class_id);
    const std::string class_name = class_display_name(manifest, class_id);
    const int footer_row = rect.y + rect.h - 2;
    const int label_x = rect.x + 3;
    const int value_x = rect.x + 3 + 22;
    const int value_width = std::max(4, rect.x + rect.w - 3 - value_x + 1);
    int row = rect.y + 2;
    const auto line = [&](std::string_view label, std::string_view value,
                          const Style& label_style, const Style& value_style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(label_x, row,
                    truncate_to_width(label, value_x - label_x - 1),
                    label_style);
        canvas.text(value_x, row, truncate_to_width(value, value_width),
                    value_style);
        ++row;
    };

    line(tr("status.name"), player_.name, palette.dim(),
         palette.role_bold("player", kBold));
    line(tr("status.class"), class_name, palette.dim(), palette.text());
    line(tr("status.level"),
         trf("status.level_line", player_.level, player_.xp,
             std::max(1, player_.level * 20)),
         palette.dim(), palette.text());
    line(tr("status.hp"),
         std::format("{} / {}  {}", player_.hp, player_.max_hp,
                     bar_text(player_.hp, player_.max_hp, 12)),
         palette.dim(), palette.hp());
    line(tr("status.mp"),
         std::format("{} / {}  {}", player_.mp, player_.max_mp,
                     bar_text(player_.mp, player_.max_mp, 12)),
         palette.dim(), palette.mp());
    line(tr("status.attack"), std::format("{}", stats.atk), palette.dim(),
         palette.text());
    line(tr("status.defense"), std::format("{}", stats.def), palette.dim(),
         palette.text());
    line(tr("status.speed_move_range"),
         std::format("{} / {} / {}", stats.speed, stats.move, stats.range),
         palette.dim(), palette.text());
    line(tr("status.gold"), trf("hud.gold", player_.gold), palette.dim(),
         palette.gold());
    line(tr("status.playtime"), playtime_text(playtime_ms_), palette.dim(),
         palette.text());
    line(tr("status.known_skills"),
         trf("status.known_skills_value", progression_.learned_skills.size(),
             progression_.skill_points),
         palette.dim(), palette.text());

    if (!party_actor_ids_.empty()) {
        std::string party = manifest.player.name;
        for (const std::string& actor_id : party_actor_ids_) {
            if (const ActorDef* actor = package_->find_actor(actor_id)) {
                party += ", " + actor->name;
            }
        }
        line(tr("status.party"), party, palette.dim(), palette.text());
    }

    if (row <= footer_row - 2) {
        canvas.text(label_x, row, tr("ui.equipment"),
                    palette.role("accent", kBold));
        ++row;
        const std::array<EquipSlot, 3> slots{EquipSlot::Weapon, EquipSlot::Armor,
                                            EquipSlot::Accessory};
        for (const EquipSlot slot : slots) {
            if (row > footer_row - 1) {
                break;
            }
            const ItemDef* equipped = equipped_item_at(*package_, progression_, slot);
            canvas.text(label_x, row,
                        truncate_to_width(
                            trf("inventory.slot_line", equip_slot_label(slot),
                                equipped != nullptr
                                    ? equipped->name
                                    : tr("inventory.empty_slot")),
                            std::max(0, rect.w - 6)),
                        equipped != nullptr ? palette.text() : palette.dim());
            ++row;
        }
    }

    canvas.text(rect.x + 2, footer_row,
                truncate_to_width(tr("status.footer"),
                                  std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Persistent statistics
// ---------------------------------------------------------------------------

void Session::draw_stats(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("stats.header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 truncate_to_width(manifest.title, std::max(0, width / 2)),
                 on_bar(palette.dim(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 70), std::min(height - 2, 20));
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("stats.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const int footer_row = rect.y + rect.h - 2;
    const int label_x = rect.x + 3;
    const int value_x = rect.x + 3 + 26;
    const int value_width = std::max(4, rect.x + rect.w - 3 - value_x + 1);
    int row = rect.y + 2;
    const auto line = [&](std::string_view label, std::string_view value,
                          const Style& value_style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(label_x, row,
                    truncate_to_width(label, value_x - label_x - 1),
                    palette.dim());
        canvas.text(value_x, row, truncate_to_width(value, value_width),
                    value_style);
        ++row;
    };

    line(tr("stats.total_playtime"),
         playtime_text(profile_.total_playtime_ms), palette.text());
    line(tr("stats.playthroughs"), std::format("{}", profile_.playthroughs),
         palette.text());
    line(tr("stats.steps"), std::format("{}", profile_.steps),
         palette.text());
    line(tr("stats.battles_won"), std::format("{}", profile_.battles_won),
         palette.role("heal", palette.text()));
    line(tr("stats.battles_lost"), std::format("{}", profile_.battles_lost),
         palette.role("damage", palette.text()));
    line(tr("stats.battles_fled"), std::format("{}", profile_.battles_fled),
         palette.text());
    line(tr("stats.items_used"), std::format("{}", profile_.items_used),
         palette.text());
    line(tr("stats.deaths"), std::format("{}", profile_.deaths),
         palette.text());
    line(tr("stats.achievements"),
         trf("stats.achievements_value", profile_.achievements.size(),
             manifest.achievements.size()),
         palette.gold());
    row += 1;
    if (row <= footer_row - 1) {
        canvas.text(label_x, row, tr("stats.this_session"),
                    palette.role("accent", kBold));
        ++row;
    }
    line(tr("stats.session_playtime"), playtime_text(playtime_ms_),
         palette.text());
    line(tr("stats.session_steps"), std::format("{}", step_counter_),
         palette.text());

    canvas.text(rect.x + 2, footer_row,
                truncate_to_width(tr("stats.footer"),
                                  std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Skill tree
// ---------------------------------------------------------------------------

void Session::draw_skills(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("skills.header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 trf("skills.skill_points", progression_.skill_points),
                 on_bar(palette.gold(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 90), std::min(height - 2, 22));
    if (rect.w < 30 || rect.h < 10) {
        return;
    }
    draw_panel(canvas, rect, tr("skills.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const std::vector<SkillDef>& skills = manifest.skills;
    const int count = static_cast<int>(skills.size());
    const int footer_row = rect.y + rect.h - 2;
    const int inner_left = rect.x + 2;
    const int inner_right = rect.x + rect.w - 3;
    const int split = inner_left + std::max(24, (inner_right - inner_left) * 2 / 5);
    const int list_rows = std::max(1, footer_row - (rect.y + 2) - 1);

    if (count == 0) {
        canvas.text(inner_left + 1, rect.y + 2, tr("skills.none"),
                    palette.dim());
        canvas.text(rect.x + 2, footer_row,
                    truncate_to_width(tr("ui.back"),
                                      std::max(0, rect.w - 4)),
                    palette.dim());
        return;
    }

    std::set<std::string, std::less<>> equipment_granted;
    for (const SkillDef* skill : equipment_skills(manifest, progression_)) {
        equipment_granted.insert(skill->id);
    }

    const int selected = std::clamp(skills_index_, 0, count - 1);
    int visible_rows = list_rows;
    int start = 0;
    if (count > visible_rows) {
        start = std::clamp(skills_scroll_, 0, count - visible_rows);
        if (selected < start) {
            start = selected;
        } else if (selected >= start + visible_rows) {
            start = selected - visible_rows + 1;
        }
    }

    for (int row = rect.y + 1; row < footer_row; ++row) {
        canvas.put(split, row, "\u2502", palette.role("border", palette.dim()));
    }

    for (int offset = 0; offset < visible_rows; ++offset) {
        const int index = start + offset;
        if (index >= count) {
            break;
        }
        const SkillDef& skill = skills[static_cast<std::size_t>(index)];
        const int row = rect.y + 2 + offset;
        const bool is_selected = index == selected;
        if (is_selected) {
            canvas.fill(inner_left, row, split - inner_left - 1, 1,
                        palette.selection());
        }
        const Style base =
            is_selected ? palette.selection_text(false) : palette.text();
        Style marker_style = base;
        std::string marker;
        if (progression_.learned_skills.contains(skill.id)) {
            marker = "[x]";
            marker_style = is_selected ? palette.selection_text(false)
                                       : palette.role("accent", kBold);
        } else if (equipment_granted.contains(skill.id)) {
            marker = "[E]";
            marker_style = is_selected ? palette.selection_text(false)
                                       : palette.role("item", kNormal);
        } else if (can_learn_skill(manifest, progression_, skill.id,
                                   player_.level)) {
            marker = "[+]";
            marker_style = is_selected ? palette.selection_text(false)
                                       : palette.role("heal", kNormal);
        } else {
            marker = "[ ]";
            marker_style = is_selected ? palette.selection_text(false)
                                       : palette.dim();
        }
        Style glyph_style = is_selected ? base : palette.role("item", kNormal);
        if (const std::optional<Rgb> color = parse_rgb(skill.color)) {
            glyph_style = Style{true, true, false, *color, std::nullopt};
        }
        canvas.text(inner_left + 1, row, marker, marker_style);
        canvas.text(inner_left + 5, row, truncate_to_width(skill.glyph, 2),
                    glyph_style);
        canvas.text(inner_left + 7, row,
                    truncate_to_width(skill.name,
                                      std::max(0, split - inner_left - 8)),
                    base);
    }

    // Detail pane for the highlighted skill.
    const SkillDef& skill = skills[static_cast<std::size_t>(selected)];
    const int detail_x = split + 2;
    const int detail_width = std::max(4, inner_right - detail_x + 1);
    int row = rect.y + 2;
    const auto line = [&](std::string_view text, const Style& style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(detail_x, row,
                    truncate_to_width(text, detail_width), style);
        ++row;
    };

    std::string status = tr("skills.status.locked");
    Style status_style = palette.dim();
    std::string reason;
    if (progression_.learned_skills.contains(skill.id)) {
        status = tr("skills.status.learned");
        status_style = palette.role("accent", kBold);
    } else if (equipment_granted.contains(skill.id)) {
        status = tr("skills.status.granted");
        status_style = palette.role("item", kNormal);
    } else if (can_learn_skill(manifest, progression_, skill.id, player_.level,
                               &reason)) {
        status = tr("skills.status.available");
        status_style = palette.role("heal", kBold);
    } else if (!reason.empty()) {
        status = trf("skills.status.locked_reason", reason);
    }

    line(skill.name, palette.title());
    line(status, status_style);
    line(trf("skills.info", 
                     skill_kind_label(skill.kind), skill_target_label(skill.target),
                     skill_shape_label(skill.shape)),
         palette.dim());
    line(trf("skills.cost", std::max(0, skill.cost),
             std::max(1, skill.level), skill.mp, skill.cooldown),
         palette.dim());
    line(trf("skills.range", skill.range, skill.area, skill.power),
         palette.dim());
    if (!skill.prerequisites.empty()) {
        std::string required_names;
        for (const std::string& required_id : skill.prerequisites) {
            const SkillDef* required = package_->find_skill(required_id);
            if (!required_names.empty()) {
                required_names += ", ";
            }
            required_names +=
                required != nullptr ? required->name : required_id;
        }
        line(trf("skills.requires", required_names), palette.dim());
    }
    std::string passive;
    const auto add_bonus = [&passive](std::string_view label, int value) {
        if (value == 0) {
            return;
        }
        if (!passive.empty()) {
            passive += "  ";
        }
        passive += std::format("{}{}", value > 0 ? "+" : "", value);
        passive += label;
    };
    add_bonus(tr("inventory.bonus_hp"), skill.bonus_hp);
    add_bonus(tr("inventory.bonus_mp"), skill.bonus_mp);
    add_bonus(tr("inventory.bonus_atk"), skill.bonus_atk);
    add_bonus(tr("inventory.bonus_def"), skill.bonus_def);
    add_bonus(tr("inventory.bonus_speed"), skill.bonus_speed);
    if (!passive.empty()) {
        line(trf("skills.passive_bonus", passive), palette.accent());
    }
    if (!skill.description.empty()) {
        for (const std::string& wrapped :
             wrap_lines(skill.description, detail_width)) {
            line(wrapped, palette.text());
        }
    }

    canvas.text(rect.x + 2, footer_row,
                truncate_to_width(tr("skills.footer"),
                                  std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Achievements tree
// ---------------------------------------------------------------------------

void Session::draw_achievements(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Style bar = palette.bar();

    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("achievements.header"),
                on_bar(palette.role_bold("text", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 trf("stats.achievements_value",
                     profile_.achievements.size(),
                     manifest.achievements.size()),
                 on_bar(palette.gold(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 4, 88), std::min(height - 2, 22));
    if (rect.w < 30 || rect.h < 10) {
        return;
    }
    draw_panel(canvas, rect, tr("achievements.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const std::vector<AchievementRow> rows =
        achievement_rows(manifest, profile_);
    const int count = static_cast<int>(rows.size());
    const int footer_row = rect.y + rect.h - 2;
    const int inner_left = rect.x + 2;
    const int inner_right = rect.x + rect.w - 3;
    const int split = inner_left + std::max(24, (inner_right - inner_left) * 11 / 20);
    const int list_rows = std::max(1, footer_row - (rect.y + 2) - 1);

    if (count == 0) {
        canvas.text(inner_left + 1, rect.y + 2, tr("achievements.none"),
                    palette.dim());
        canvas.text(rect.x + 2, footer_row,
                    truncate_to_width(tr("ui.back"),
                                      std::max(0, rect.w - 4)),
                    palette.dim());
        return;
    }

    const int selected = std::clamp(achievements_scroll_, 0, count - 1);
    int start = 0;
    if (count > list_rows) {
        start = std::clamp(selected - list_rows + 1, 0, count - list_rows);
    }

    for (int row = rect.y + 1; row < footer_row; ++row) {
        canvas.put(split, row, "\u2502", palette.role("border", palette.dim()));
    }

    for (int offset = 0; offset < list_rows; ++offset) {
        const int index = start + offset;
        if (index >= count) {
            break;
        }
        const AchievementRow& entry = rows[static_cast<std::size_t>(index)];
        const int row = rect.y + 2 + offset;
        const bool is_selected = index == selected;
        if (is_selected) {
            canvas.fill(inner_left, row, split - inner_left - 1, 1,
                        palette.selection());
        }
        const Style base =
            is_selected ? palette.selection_text(false)
                        : (entry.unlocked ? palette.text() : palette.dim());
        const std::string indent(static_cast<std::size_t>(
                                     std::min(12, entry.depth * 2)),
                                 ' ');
        const std::string marker = entry.unlocked ? "[x]" : "[ ]";
        Style marker_style = is_selected ? palette.selection_text(false)
                                         : (entry.unlocked
                                                ? palette.role("gold", kBold)
                                                : palette.dim());
        Style glyph_style = base;
        if (entry.definition != nullptr && entry.unlocked) {
            if (const std::optional<Rgb> color =
                    parse_rgb(entry.definition->color)) {
                glyph_style = Style{true, true, false, *color, std::nullopt};
            }
        }
        int x = inner_left + 1;
        const auto segment = [&](std::string_view text, const Style& style) {
            if (x >= split - 1) {
                return;
            }
            const std::string shown =
                truncate_to_width(text, split - 1 - x);
            canvas.text(x, row, shown, style);
            x += text_width(shown);
        };
        segment(indent + marker + " ", marker_style);
        if (entry.definition != nullptr) {
            segment(entry.definition->glyph + " ", glyph_style);
            segment(entry.definition->name, base);
        }
    }

    const AchievementRow& selected_row = rows[static_cast<std::size_t>(selected)];
    const int detail_x = split + 2;
    const int detail_width = std::max(4, inner_right - detail_x + 1);
    int row = rect.y + 2;
    const auto line = [&](std::string_view text, const Style& style) {
        if (row > footer_row - 1) {
            return;
        }
        canvas.text(detail_x, row,
                    truncate_to_width(text, detail_width), style);
        ++row;
    };
    if (selected_row.definition != nullptr) {
        line(selected_row.definition->name, palette.title());
        line(selected_row.unlocked ? tr("achievements.unlocked")
                                   : tr("achievements.locked"),
             selected_row.unlocked ? palette.role("gold", kBold) : palette.dim());
        const std::string description =
            selected_row.definition->description.empty()
                ? tr("ui.no_description")
                : selected_row.definition->description;
        for (const std::string& wrapped :
             wrap_lines(description, detail_width)) {
            line(wrapped, palette.text());
        }
        if (!selected_row.definition->parent.empty()) {
            if (const AchievementDef* parent =
                    package_->find_achievement(selected_row.definition->parent)) {
                line(trf("achievements.parent", parent->name),
                     palette.dim());
            }
        }
        if (!selected_row.definition->hidden) {
            line("", palette.dim());
        }
    }

    canvas.text(rect.x + 2, footer_row,
                truncate_to_width(tr("achievements.footer"),
                                  std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Save / load
// ---------------------------------------------------------------------------

void Session::draw_save_menu(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const UiConfig& ui = package_->manifest().ui;
    Palette palette(ui);
    std::vector<std::string> lines;
    if (slot_cache_.empty()) {
        lines = {trf("save.slot_empty", 1), trf("save.slot_empty", 2),
                 trf("save.slot_empty", 3)};
    } else {
        lines.reserve(slot_cache_.size());
        for (const SaveSlotInfo& info : slot_cache_) {
            lines.push_back(slot_line(info));
        }
    }
    draw_slot_box(canvas, palette, ui, lines, save_index_,
                  tr("save.title"), tr("save.hint"));
}

void Session::draw_load_menu(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const UiConfig& ui = package_->manifest().ui;
    Palette palette(ui);
    std::vector<std::string> lines;
    if (slot_cache_.empty()) {
        lines = {trf("save.slot_empty", 1), trf("save.slot_empty", 2),
                 trf("save.slot_empty", 3)};
    } else {
        lines.reserve(slot_cache_.size());
        for (const SaveSlotInfo& info : slot_cache_) {
            lines.push_back(slot_line(info));
        }
    }
    draw_slot_box(canvas, palette, ui, lines, load_index_,
                  tr("load.title"), tr("load.hint"));
}

// ---------------------------------------------------------------------------
// Scenario info
// ---------------------------------------------------------------------------

void Session::draw_info(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();

    const Rect rect{1, 1, width - 2, height - 2};
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("info.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    std::vector<std::string> lines;
    std::string meta = manifest.title;
    if (!manifest.subtitle.empty()) {
        meta = trf("info.meta", manifest.title, manifest.subtitle);
    }
    lines.push_back(meta);
    lines.push_back(trf(
        "info.id_line", manifest.id,
        manifest.version.empty() ? "?" : manifest.version,
        manifest.author.empty() ? "?" : manifest.author));
    lines.push_back(trf("info.package", package_->source_name()));
    lines.push_back(trf("info.language",
                        manifest.language.empty() ? tr("info.not_specified")
                                                  : manifest.language));
    lines.push_back(trf("info.engine", gf::kVersion));
    lines.push_back(trf("info.theme", theme_name(theme_),
                        manifest.theme.empty() ? tr("app.theme.dark")
                                               : manifest.theme));
    lines.push_back(trf("info.permissions", permission_summary(*package_)));
    lines.push_back(trf("info.ui_borders", ui.borders, ui.map_frame,
                        ui.dialogue_position));
    lines.push_back(trf(
        "info.ui_flags", ui.show_hud ? tr("info.on") : tr("info.off"),
        ui.show_hints ? tr("info.on") : tr("info.off"),
        ui.show_playtime ? tr("info.on") : tr("info.off"),
        ui.cursor_glyph.empty() ? "+" : ui.cursor_glyph,
        ui.title_art.size()));
    if (!ui.palette.empty()) {
        lines.push_back(trf("info.palette", ui.palette.size()));
    }
    lines.push_back("");
    const std::string description =
        manifest.description.empty() ? tr("info.no_description")
                                     : manifest.description;
    for (const std::string& wrapped : wrap_lines(description, rect.w - 6)) {
        lines.push_back(wrapped);
    }
    lines.push_back("");
    lines.push_back(tr("info.controls"));
    lines.push_back(tr("info.controls_move"));
    lines.push_back(tr("info.controls_confirm"));
    lines.push_back(tr("info.controls_menu"));
    lines.push_back(tr("info.controls_inventory"));
    lines.push_back(tr("info.controls_skills"));
    lines.push_back(tr("info.controls_achievements"));
    lines.push_back(tr("info.controls_theme"));
    lines.push_back(tr("info.controls_mouse"));
    lines.push_back(tr("info.controls_scroll"));
    lines.push_back("");
    lines.push_back(tr("info.warning_1"));
    lines.push_back(tr("info.warning_2"));
    if (!manifest.credits.empty()) {
        lines.push_back("");
        for (const std::string& wrapped :
             wrap_lines(manifest.credits, rect.w - 6)) {
            lines.push_back(wrapped);
        }
    }

    const int visible = std::max(1, rect.h - 4);
    const int maximum_scroll =
        std::max(0, static_cast<int>(lines.size()) - visible);
    const int start = std::clamp(info_scroll_, 0, maximum_scroll);
    int row = rect.y + 2;
    for (int index = start;
         index < static_cast<int>(lines.size()) && row < rect.y + rect.h - 2;
         ++index) {
        const bool heading = index == 0;
        canvas.text(rect.x + 3, row,
                    truncate_to_width(lines[static_cast<std::size_t>(index)],
                                      std::max(0, rect.w - 6)),
                    heading ? palette.title() : palette.text());
        ++row;
    }
    const std::string footer =
        trf("info.footer", start + 1, maximum_scroll + 1);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(footer, std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Battle (delegated to the tactical battle module)
// ---------------------------------------------------------------------------

void Session::draw_battle(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    if (!battle_) {
        Palette palette(manifest.ui);
        const Rect rect =
            centered_rect(canvas, std::min(canvas.width() - 4, 60),
                          std::min(canvas.height() - 2, 10));
        if (!rect_usable(rect)) {
            return;
        }
        draw_panel(canvas, rect, tr("battle.panel"), palette, manifest.ui);
        const Palette::SurfaceGuard surface(palette);
        draw_centered(canvas, rect.y + 3, rect.x, rect.w,
                      tr("battle.no_active"), palette.text());
        draw_centered(canvas, rect.y + 5, rect.x, rect.w,
                      tr("battle.press_continue"), palette.dim());
        return;
    }

    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    BattleTheme theme;
    theme.text = palette.color("text");
    theme.panel = palette.color("panel");
    theme.border = palette.color("border");
    theme.grid = palette.color("grid");
    theme.cursor = palette.color("cursor");
    theme.range = palette.color("range");
    theme.area = palette.color("area");
    theme.party = palette.color_any({"player", "party"});
    theme.enemy = palette.color("enemy");
    theme.hp = palette.color("hp");
    theme.mp = palette.color("mp");
    theme.damage = palette.color("damage");
    theme.heal = palette.color("heal");
    theme.accent = palette.color("accent");
    battle_->draw(canvas, theme);
}

// ---------------------------------------------------------------------------
// Command output
// ---------------------------------------------------------------------------

void Session::draw_output(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const UiConfig& ui = package_->manifest().ui;
    Palette palette(ui);
    const int width = canvas.width();
    const int height = canvas.height();
    const Rect rect = centered_rect(canvas, std::min(width - 4, 100),
                                    std::min(height - 4, 24));
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("output.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const std::string command =
        truncate_to_width("$ " + output_.command, std::max(0, rect.w - 6));
    canvas.text(rect.x + 3, rect.y + 1, command, palette.role_bold("text", kBold));
    const std::string status =
        output_.blocked ? tr("output.blocked")
                        : trf("output.exit_code", output_.exit_code);
    canvas.text(rect.x + 3, rect.y + 2,
                truncate_to_width(status, std::max(0, rect.w - 6)),
                palette.dim());

    const int text_width_limit = std::max(4, rect.w - 6);
    const int visible = std::max(1, rect.h - 6);
    std::vector<std::string> lines =
        wrap_lines(output_.text, text_width_limit);
    if (lines.empty()) {
        lines.push_back(tr("output.no_output"));
    }
    const int maximum_scroll =
        std::max(0, static_cast<int>(lines.size()) - visible);
    const int start = std::clamp(output_.scroll, 0, maximum_scroll);
    for (int offset = 0; offset < visible; ++offset) {
        const int index = start + offset;
        if (index >= static_cast<int>(lines.size())) {
            break;
        }
        canvas.text(rect.x + 3, rect.y + 4 + offset,
                    truncate_to_width(lines[static_cast<std::size_t>(index)],
                                      text_width_limit),
                    palette.text());
    }
    const std::string footer =
        trf("output.footer", start + 1, maximum_scroll + 1);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(footer, std::max(0, rect.w - 4)),
                palette.dim());
}

// ---------------------------------------------------------------------------
// Ending
// ---------------------------------------------------------------------------

void Session::draw_ending(Canvas& canvas) const {
    if (package_ == nullptr) {
        return;
    }
    const Manifest& manifest = package_->manifest();
    const UiConfig& ui = manifest.ui;
    Palette palette(ui);
    const int width = canvas.width();
    const Style bar = palette.bar();
    fill_row(canvas, 0, bar);
    canvas.text(2, 0, tr("title.header"),
                on_bar(palette.role_bold("title", kInverseBold), bar));
    put_right_at(canvas, 0, width - 3,
                 truncate_to_width(manifest.title, std::max(0, width / 2)),
                 on_bar(palette.dim(), bar));

    const Rect rect =
        centered_rect(canvas, std::min(width - 6, 72), std::min(canvas.height() - 2, 15));
    if (!rect_usable(rect)) {
        return;
    }
    draw_panel(canvas, rect, tr("ending.title"), palette, ui);
    const Palette::SurfaceGuard surface(palette);

    const std::string message =
        ending_.message.empty() ? tr("ending.default") : ending_.message;
    int row = rect.y + 2;
    for (const std::string& wrapped : wrap_lines(message, rect.w - 8)) {
        if (row >= rect.y + rect.h - 4) {
            break;
        }
        draw_centered(canvas, row, rect.x + 4, rect.w - 8, wrapped,
                      palette.role_bold("title", kBold));
        ++row;
    }
    draw_centered(canvas, rect.y + rect.h - 3, rect.x + 3, rect.w - 6,
                  trf("ending.thanks", manifest.title), palette.dim());
    draw_centered(canvas, rect.y + rect.h - 1, rect.x, rect.w,
                  tr("ending.continue"), palette.text());
}

} // namespace gf::game
