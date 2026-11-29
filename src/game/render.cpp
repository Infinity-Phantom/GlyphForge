#include "session.hpp"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/utf8.hpp"

namespace gf::game {
namespace {

std::string playtime_text(std::int64_t milliseconds) {
    const std::int64_t total_seconds = milliseconds / 1000;
    const std::int64_t hours = total_seconds / 3600;
    const std::int64_t minutes = (total_seconds % 3600) / 60;
    const std::int64_t seconds = total_seconds % 60;
    if (hours > 0) {
        return std::format("{}h {:02}m", hours, minutes);
    }
    return std::format("{}m {:02}s", minutes, seconds);
}

const Style kNormal{};
const Style kInverse{false, false, false};
const Style kBold{true, true, false};
const Style kInverseBold{false, true, false};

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

void put_right(Canvas& canvas, int row, int right_margin, std::string_view text,
               const Style& style) {
    if (row < 0 || row >= canvas.height()) {
        return;
    }
    const int width = std::min(text_width(text), canvas.width() - 1);
    const int x = canvas.width() - right_margin - width;
    canvas.text(std::max(0, x), row, truncate_to_width(text, width), style);
}

void fill_row(Canvas& canvas, int row, const Style& style) {
    if (row < 0 || row >= canvas.height()) {
        return;
    }
    canvas.fill(0, row, canvas.width(), 1, style);
}

std::string bar_text(int value, int maximum, int width) {
    maximum = std::max(1, maximum);
    value = std::clamp(value, 0, maximum);
    const int filled =
        std::clamp(static_cast<int>((static_cast<long long>(value) * width +
                                     maximum - 1) /
                                    maximum),
                   0, width);
    std::string result = "[";
    for (int index = 0; index < width; ++index) {
        result += index < filled ? "█" : "░";
    }
    result += "]";
    return result;
}

std::vector<std::string> split_wrapped(std::string_view text, int width) {
    if (width <= 0) {
        return {};
    }
    return wrap_text(text, width);
}

void draw_panel(Canvas& canvas, const Rect& rect, std::string_view title,
                const Style& style = kNormal) {
    if (rect.w < 4 || rect.h < 3) {
        return;
    }
    canvas.box(rect.x, rect.y, rect.w, rect.h, style, title, false);
}

bool too_small(const Canvas& canvas) {
    return canvas.width() < 64 || canvas.height() < 20;
}

std::string permission_summary(const Package& package) {
    const auto permissions = package.manifest().permissions.describe();
    if (permissions.empty()) {
        return "none (safe)";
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

} // namespace

// ---------------------------------------------------------------------------
// Main draw dispatch
// ---------------------------------------------------------------------------

void Session::draw(Canvas& canvas) const {
    canvas.clear(kNormal);
    if (too_small(canvas)) {
        canvas.text(1, 1, "GlyphForge needs a terminal of at least 64x20.",
                    kBold);
        canvas.text(1, 3,
                    truncate_to_width("Resize the window to continue.",
                                      canvas.width() - 2),
                    kNormal);
        return;
    }
    switch (state_) {
    case SessionState::Title:
        draw_title(canvas);
        break;
    case SessionState::Explore:
        draw_explore(canvas);
        break;
    case SessionState::Pause:
        draw_explore(canvas);
        draw_pause(canvas);
        break;
    case SessionState::Items:
        draw_explore(canvas);
        draw_items(canvas);
        break;
    case SessionState::Status:
        draw_explore(canvas);
        draw_status(canvas);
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

// ---------------------------------------------------------------------------
// Title
// ---------------------------------------------------------------------------

void Session::draw_menu(Canvas& canvas, int x, int y, int width,
                        const std::vector<std::string>& entries, int selected,
                        bool enabled_all) const {
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const int row = y + static_cast<int>(index);
        if (row < 0 || row >= canvas.height()) {
            continue;
        }
        const bool is_selected = static_cast<int>(index) == selected;
        const Style style = is_selected ? kInverse : kNormal;
        if (is_selected) {
            canvas.fill(x, row, width, 1, style);
        } else {
            canvas.fill(x, row, width, 1, kNormal);
        }
        const std::string prefix = is_selected ? "▸ " : "  ";
        std::string label = prefix + entries[index];
        if (!enabled_all && is_selected) {
            label += "  (unavailable)";
        }
        canvas.text(x + 1, row,
                    truncate_to_width(label, std::max(0, width - 2)), style);
    }
}

void Session::draw_title(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    const Rect panel =
        centered_rect(canvas, std::min(width - 4, 74), std::min(height - 2, 24));
    fill_row(canvas, 0, kInverse);
    canvas.text(2, 0, " GLYPHFORGE ", kInverseBold);
    put_right(canvas, 0, 2, "terminal RPG engine", kInverse);
    draw_panel(canvas, panel, "");

    const int left = panel.x + 4;
    const int right = panel.x + panel.w - 4;
    const int inner_width = std::max(10, right - left);
    int row = panel.y + 2;

    canvas.text(left, row, "G L Y P H F O R G E", kBold);
    ++row;
    canvas.text(left, row,
                truncate_to_width("a small terminal role-playing engine",
                                  inner_width),
                kNormal);
    row += 2;

    canvas.text(left, row,
                truncate_to_width(package_->manifest().title, inner_width),
                kBold);
    ++row;
    if (!package_->manifest().subtitle.empty()) {
        canvas.text(left, row,
                    truncate_to_width(package_->manifest().subtitle,
                                      inner_width),
                    kNormal);
    }
    row += 2;

    const auto entries = title_menu();
    std::vector<std::string> labels;
    labels.reserve(entries.size());
    for (const auto& entry : entries) {
        std::string label = entry.label;
        if (!entry.enabled) {
            label += "  (no saves)";
        }
        labels.push_back(std::move(label));
    }
    const int menu_height = static_cast<int>(labels.size());
    const int menu_y = std::min(panel.y + panel.h - 4 - menu_height, row + 1);
    draw_menu(canvas, left, menu_y, inner_width, labels, title_index_);

    const std::string footer =
        std::format("Up/Down select   Enter confirm   T theme   {}",
                    package_->source_name());
    canvas.text(panel.x + 2, panel.y + panel.h - 2,
                truncate_to_width(footer, panel.w - 4), kNormal);
    put_right(canvas, 0, 2,
              std::format("{}  |  {}",
                          theme_ == Theme::Dark ? "dark" : "light",
                          package_->source_name()),
              kInverse);
}

void Session::draw_toasts(Canvas& canvas) const {
    int row = 3;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it) {
        if (row >= canvas.height() - 3 || it->text.empty()) {
            break;
        }
        const int width = std::min(canvas.width() - 8, 60);
        std::string text = truncate_to_width(it->text, width);
        const int x = 2;
        canvas.fill(x, row, width + 2, 1, kInverse);
        canvas.text(x + 1, row, text, kInverse);
        ++row;
    }
}

// ---------------------------------------------------------------------------
// Exploration
// ---------------------------------------------------------------------------

void Session::draw_map_view(Canvas& canvas, int top, int height,
                            bool with_player) const {
    if (!map_ || height <= 0) {
        return;
    }
    const int width = canvas.width();
    const int map_width = map_->width;
    const int map_height = map_->height;
    const int origin_x =
        map_width <= width
            ? -((width - map_width) / 2)
            : std::clamp(px_ - width / 2, 0, map_width - width);
    const int origin_y =
        map_height <= height
            ? -((height - map_height) / 2)
            : std::clamp(py_ - height / 2, 0, map_height - height);

    for (int screen_y = 0; screen_y < height; ++screen_y) {
        const int map_y = screen_y + origin_y;
        for (int screen_x = 0; screen_x < width; ++screen_x) {
            const int map_x = screen_x + origin_x;
            if (!map_->in_bounds(map_x, map_y)) {
                continue;
            }
            const TileDef& tile = map_->tile(map_x, map_y);
            canvas.put(screen_x, top + screen_y, tile.glyph, kNormal);
        }
    }
    for (const auto& npc : map_->npcs) {
        const int screen_x = npc.x - origin_x;
        const int screen_y = npc.y - origin_y;
        if (screen_x >= 0 && screen_x < width && screen_y >= 0 &&
            screen_y < height) {
            canvas.put(screen_x, top + screen_y, npc.glyph, kNormal);
        }
    }
    if (with_player) {
        const int screen_x = px_ - origin_x;
        const int screen_y = py_ - origin_y;
        if (screen_x >= 0 && screen_x < width && screen_y >= 0 &&
            screen_y < height) {
            canvas.put(screen_x, top + screen_y, player_.glyph, kInverseBold);
        }
    }
}

void Session::draw_explore(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    fill_row(canvas, 0, kInverse);
    canvas.text(2, 0,
                truncate_to_width(
                    std::format(" {}  ·  {}", package_->manifest().title,
                                map_ ? map_->name : std::string()),
                    width - 30),
                kInverseBold);
    put_right(canvas, 0, 2,
              std::format("{}  Lv{}  HP {}/{}  MP {}/{}  {}G", player_.name,
                          player_.level, player_.hp, player_.max_hp, player_.mp,
                          player_.max_mp, player_.gold),
              kInverse);

    draw_map_view(canvas, 1, height - 3, true);

    fill_row(canvas, height - 2, kInverse);
    canvas.text(2, height - 2,
                truncate_to_width(
                    "WASD/Arrows move   Enter interact   Esc menu   T theme",
                    width - 4),
                kInverse);
    put_right(canvas, height - 2, 2, playtime_text(playtime_ms_), kInverse);

    const std::string facing = std::string(facing_name(facing_));
    canvas.text(2, height - 3,
                truncate_to_width(std::format("Facing {}  ·  ({}, {})", facing,
                                              px_, py_),
                                  width - 4),
                kNormal);
}

// ---------------------------------------------------------------------------
// Dialogue / choice
// ---------------------------------------------------------------------------

void Session::draw_dialogue(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    const int box_width = width - 2;
    const int box_height = 8;
    const Rect rect{1, height - box_height, box_width, box_height};
    draw_panel(canvas, rect, "");
    const int inner_width = box_width - 6;

    if (!dialogue_.speaker.empty()) {
        canvas.text(rect.x + 3, rect.y + 1,
                    truncate_to_width(dialogue_.speaker, inner_width),
                    kInverseBold);
    }
    const std::u32string characters = utf8_decode(dialogue_.rendered);
    const std::size_t visible = std::min<std::size_t>(
        characters.size(),
        static_cast<std::size_t>(std::max(0.0, dialogue_.visible)));
    const std::string shown =
        utf8_encode(std::u32string_view(characters).substr(0, visible));
    const auto lines = split_wrapped(shown, inner_width);
    int row = rect.y + (dialogue_.speaker.empty() ? 1 : 2);
    const int last_row = rect.y + box_height - 2;
    for (const auto& line : lines) {
        if (row > last_row) {
            break;
        }
        canvas.text(rect.x + 3, row, line, kNormal);
        ++row;
    }
    if (visible >= characters.size()) {
        canvas.text(rect.x + rect.w - 4, rect.y + rect.h - 2, "▼", kBold);
    }
}

void Session::draw_choice(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    const int box_width = width - 2;
    const int inner_width = box_width - 6;
    const auto prompt_lines = split_wrapped(choice_.prompt, inner_width);
    const int option_count = static_cast<int>(choice_.options.size());
    const int box_height = std::min(
        height - 2, static_cast<int>(prompt_lines.size()) + option_count + 4);
    const Rect rect{1, height - box_height, box_width, box_height};
    draw_panel(canvas, rect, "");
    int row = rect.y + 1;
    for (const auto& line : prompt_lines) {
        if (row >= rect.y + rect.h - 2 - option_count) {
            break;
        }
        canvas.text(rect.x + 3, row, line, kBold);
        ++row;
    }
    row = rect.y + rect.h - 2 - option_count;
    for (int index = 0; index < option_count; ++index) {
        const bool selected = index == choice_.selected;
        const Style style = selected ? kInverse : kNormal;
        if (selected) {
            canvas.fill(rect.x + 2, row, rect.w - 4, 1, style);
        }
        const std::string prefix = selected ? "▸ " : "  ";
        canvas.text(rect.x + 3, row,
                    truncate_to_width(
                        prefix +
                            choice_.options[static_cast<std::size_t>(index)]
                                .label,
                        inner_width),
                    style);
        ++row;
    }
}

// ---------------------------------------------------------------------------
// Pause / items / status / save / load
// ---------------------------------------------------------------------------

void Session::draw_pause(Canvas& canvas) const {
    const auto entries = pause_menu();
    std::vector<std::string> labels;
    labels.reserve(entries.size());
    for (const auto& entry : entries) {
        labels.push_back(entry.label);
    }
    const Rect rect =
        centered_rect(canvas, 34, static_cast<int>(labels.size()) + 5);
    draw_panel(canvas, rect, " PAUSED ");
    draw_menu(canvas, rect.x + 2, rect.y + 2, rect.w - 4, labels, pause_index_);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width("Enter select   Esc resume", rect.w - 4),
                kNormal);
}

void Session::draw_items(Canvas& canvas) const {
    const auto items = inventory_list();
    const Rect rect =
        centered_rect(canvas, std::min(canvas.width() - 4, 72), 16);
    draw_panel(canvas, rect, " ITEMS ");
    if (items.empty()) {
        canvas.text(rect.x + 3, rect.y + 2, "Your pack is empty.", kNormal);
    } else {
        const int visible = rect.h - 7;
        const int start = std::clamp(
            items_index_ - visible + 1, 0,
            std::max(0, static_cast<int>(items.size()) - visible));
        for (int offset = 0; offset < visible; ++offset) {
            const int index = start + offset;
            if (index >= static_cast<int>(items.size())) {
                break;
            }
            const bool selected = index == items_index_;
            const Style style = selected ? kInverse : kNormal;
            if (selected) {
                canvas.fill(rect.x + 2, rect.y + 2 + offset, rect.w - 4, 1,
                            style);
            }
            const auto& [item, count] = items[static_cast<std::size_t>(index)];
            canvas.text(rect.x + 3, rect.y + 2 + offset,
                        truncate_to_width(
                            std::format("{} {}   x{}", item->glyph, item->name,
                                        count),
                            rect.w - 6),
                        style);
        }
        const auto& [item, count] =
            items[static_cast<std::size_t>(
                std::clamp(items_index_, 0,
                           static_cast<int>(items.size()) - 1))];
        (void)count;
        const auto description =
            split_wrapped(item->description.empty() ? "No description."
                                                    : item->description,
                          rect.w - 6);
        int row = rect.y + rect.h - 5;
        for (const auto& line : description) {
            if (row >= rect.y + rect.h - 2) {
                break;
            }
            canvas.text(rect.x + 3, row, line, kNormal);
            ++row;
        }
    }
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width("Enter use   Esc back", rect.w - 4),
                kNormal);
}

void Session::draw_status(Canvas& canvas) const {
    const Rect rect =
        centered_rect(canvas, std::min(canvas.width() - 4, 62), 17);
    draw_panel(canvas, rect, " STATUS ");
    int row = rect.y + 2;
    auto put = [&](std::string_view text) {
        canvas.text(rect.x + 3, row,
                    truncate_to_width(text, rect.w - 6), kNormal);
        ++row;
    };
    canvas.text(rect.x + 3, row,
                truncate_to_width(player_.name, rect.w - 6), kBold);
    ++row;
    put(std::format("Level {}   XP {}", player_.level, player_.xp));
    put(std::format("HP {} / {}", player_.hp, player_.max_hp));
    put(std::format("MP {} / {}", player_.mp, player_.max_mp));
    put(std::format("ATK {}   DEF {}", player_.atk, player_.def));
    put(std::format("Gold {}   Playtime {}", player_.gold,
                    playtime_text(playtime_ms_)));
    row += 1;
    put("Inventory");
    const auto items = inventory_list();
    if (items.empty()) {
        put("  (empty)");
    } else {
        for (const auto& [item, count] : items) {
            if (row >= rect.y + rect.h - 2) {
                break;
            }
            put(std::format("  {:<16} x{}", item->name, count));
        }
    }
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width("Esc back", rect.w - 4), kNormal);
}

void Session::draw_save_menu(Canvas& canvas) const {
    const Rect rect =
        centered_rect(canvas, std::min(canvas.width() - 4, 80), 10);
    draw_panel(canvas, rect, " SAVE GAME ");
    for (int slot = 0; slot < 3; ++slot) {
        const bool selected = slot == save_index_;
        const Style style = selected ? kInverse : kNormal;
        const int row = rect.y + 2 + slot;
        if (selected) {
            canvas.fill(rect.x + 2, row, rect.w - 4, 1, style);
        }
        const auto info = slot_cache_.empty()
                              ? SaveSlotInfo{slot + 1, false, {}, {}, 1, 0}
                              : slot_cache_[static_cast<std::size_t>(slot)];
        canvas.text(rect.x + 3, row,
                    truncate_to_width(slot_line(info), rect.w - 6), style);
    }
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width("Enter save   Esc back", rect.w - 4),
                kNormal);
}

void Session::draw_load_menu(Canvas& canvas) const {
    const Rect rect =
        centered_rect(canvas, std::min(canvas.width() - 4, 80), 10);
    draw_panel(canvas, rect, " LOAD GAME ");
    for (int slot = 0; slot < 3; ++slot) {
        const bool selected = slot == load_index_;
        const Style style = selected ? kInverse : kNormal;
        const int row = rect.y + 2 + slot;
        if (selected) {
            canvas.fill(rect.x + 2, row, rect.w - 4, 1, style);
        }
        const auto info = slot_cache_.empty()
                              ? SaveSlotInfo{slot + 1, false, {}, {}, 1, 0}
                              : slot_cache_[static_cast<std::size_t>(slot)];
        canvas.text(rect.x + 3, row,
                    truncate_to_width(slot_line(info), rect.w - 6), style);
    }
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width("Enter load   Esc back", rect.w - 4),
                kNormal);
}

// ---------------------------------------------------------------------------
// Scenario info
// ---------------------------------------------------------------------------

void Session::draw_info(Canvas& canvas) const {
    const auto& manifest = package_->manifest();
    const int width = canvas.width();
    const int height = canvas.height();
    const Rect rect{1, 1, width - 2, height - 2};
    draw_panel(canvas, rect, " SCENARIO INFO ");

    std::vector<std::string> lines;
    std::string meta = manifest.title;
    if (!manifest.subtitle.empty()) {
        meta += "  —  " + manifest.subtitle;
    }
    lines.push_back(meta);
    lines.push_back(std::format(
        "id: {}   version: {}   author: {}", manifest.id,
        manifest.version.empty() ? "?" : manifest.version,
        manifest.author.empty() ? "?" : manifest.author));
    lines.push_back(std::format("package: {}", package_->source_name()));
    lines.push_back(std::format("default theme: {}", manifest.theme));
    lines.push_back(
        std::format("dangerous permissions: {}", permission_summary(*package_)));
    lines.push_back("");
    const std::string description =
        manifest.description.empty() ? "No description provided."
                                     : manifest.description;
    for (const auto& line : split_wrapped(description, rect.w - 6)) {
        lines.push_back(line);
    }
    lines.push_back("");
    lines.push_back("Controls");
    lines.push_back("  WASD / arrows    move and select");
    lines.push_back("  Enter / Space    confirm and interact");
    lines.push_back("  Escape           menu / back");
    lines.push_back("  T                toggle dark/light theme");
    lines.push_back("  PageUp/PageDown  scroll this page");
    lines.push_back("");
    lines.push_back(
        "Dangerous scenario actions run with your user privileges.");
    lines.push_back("Only load scenarios you trust.");
    if (!manifest.credits.empty()) {
        lines.push_back("");
        lines.push_back(manifest.credits);
    }

    const int visible = rect.h - 4;
    const int maximum_scroll =
        std::max(0, static_cast<int>(lines.size()) - visible);
    const int start = std::clamp(info_scroll_, 0, maximum_scroll);
    int row = rect.y + 2;
    for (int index = start;
         index < static_cast<int>(lines.size()) && row < rect.y + rect.h - 2;
         ++index) {
        canvas.text(rect.x + 3, row,
                    truncate_to_width(lines[static_cast<std::size_t>(index)],
                                      rect.w - 6),
                    index == 0 ? kBold : kNormal);
        ++row;
    }
    const std::string footer =
        std::format("Up/Down scroll   Esc back    [{}/{}]", start + 1,
                    maximum_scroll + 1);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(footer, rect.w - 4), kNormal);
}

// ---------------------------------------------------------------------------
// Battle
// ---------------------------------------------------------------------------

void Session::draw_battle(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    fill_row(canvas, 0, kInverse);
    canvas.text(2, 0, " BATTLE ", kInverseBold);
    if (battle_.enemy) {
        put_right(canvas, 0, 2, battle_.enemy->name, kInverse);
    }

    const Rect art = centered_rect(canvas, 23, 7);
    const Rect art_panel{art.x, 1, 23, 7};
    draw_panel(canvas, art_panel, "");
    if (battle_.enemy) {
        for (int row = 0; row < 3; ++row) {
            std::string line;
            for (int column = 0; column < 3; ++column) {
                line += battle_.enemy->glyph;
                if (column < 2) {
                    line += ' ';
                }
            }
            canvas.text(art_panel.x + (art_panel.w - 5) / 2,
                        art_panel.y + 2 + row, line, kBold);
        }
    }

    const int enemy_hp = battle_.enemy ? battle_.enemy_hp : 0;
    const int enemy_max = battle_.enemy ? battle_.enemy->hp : 1;
    const std::string enemy_bar =
        std::format("{} {}/{}", bar_text(enemy_hp, enemy_max, 20), enemy_hp,
                    enemy_max);
    canvas.text((width - text_width(enemy_bar)) / 2,
                art_panel.y + art_panel.h, enemy_bar, kNormal);

    const int stats_x = width - 30;
    canvas.text(stats_x, height - 6,
                truncate_to_width(
                    std::format("{}   Lv {}", player_.name, player_.level), 28),
                kBold);
    canvas.text(stats_x, height - 5,
                truncate_to_width(
                    std::format("HP {}", bar_text(player_.hp, player_.max_hp, 10)),
                    28),
                kNormal);
    canvas.text(stats_x, height - 4,
                truncate_to_width(
                    std::format("MP {}", bar_text(player_.mp, player_.max_mp, 10)),
                    28),
                kNormal);

    const Rect log_box{2, art_panel.y + art_panel.h + 2, width - 4,
                       std::max(3, height - (art_panel.y + art_panel.h + 2) -
                                        8)};
    draw_panel(canvas, log_box, " LOG ");
    const int log_rows = log_box.h - 2;
    const int start =
        std::max(0, static_cast<int>(battle_.log.size()) - log_rows);
    int row = log_box.y + 1;
    for (int index = start; index < static_cast<int>(battle_.log.size()) &&
                            row < log_box.y + log_box.h - 1;
         ++index) {
        canvas.text(log_box.x + 2, row,
                    truncate_to_width(
                        battle_.log[static_cast<std::size_t>(index)],
                        log_box.w - 4),
                    kNormal);
        ++row;
    }

    if (battle_.phase == BattleData::Phase::PlayerTurn) {
        if (battle_.item_menu) {
            const auto items = inventory_list();
            const Rect item_box = centered_rect(
                canvas, std::min(width - 8, 50),
                std::min(height - 4, static_cast<int>(items.size()) + 5));
            draw_panel(canvas, item_box, " USE ITEM ");
            int item_row = item_box.y + 2;
            if (items.empty()) {
                canvas.text(item_box.x + 3, item_row, "No usable items.",
                            kNormal);
            }
            for (int index = 0;
                 index < static_cast<int>(items.size()) &&
                 item_row < item_box.y + item_box.h - 2;
                 ++index) {
                const bool selected = index == battle_.item_index;
                const Style style = selected ? kInverse : kNormal;
                if (selected) {
                    canvas.fill(item_box.x + 2, item_row, item_box.w - 4, 1,
                                style);
                }
                const auto& [item, count] =
                    items[static_cast<std::size_t>(index)];
                canvas.text(item_box.x + 3, item_row,
                            truncate_to_width(
                                std::format("{} {}   x{}", item->glyph,
                                            item->name, count),
                                item_box.w - 6),
                            style);
                ++item_row;
            }
            return;
        }
        const std::vector<std::string> entries = {"Attack", "Defend", "Item",
                                                  "Flee"};
        draw_menu(canvas, 2, height - 6, 20, entries, battle_.menu_index);
    } else {
        std::string result;
        switch (battle_.phase) {
        case BattleData::Phase::Victory:
            result = "VICTORY";
            break;
        case BattleData::Phase::Defeat:
            result = "DEFEAT";
            break;
        case BattleData::Phase::Fled:
            result = "ESCAPED";
            break;
        default:
            break;
        }
        canvas.text((width - text_width(result)) / 2, height - 6, result,
                    kBold);
        const std::string prompt = "Press Enter to continue";
        canvas.text((width - text_width(prompt)) / 2, height - 5,
                    truncate_to_width(prompt, width - 4), kNormal);
    }
    fill_row(canvas, height - 2, kInverse);
    canvas.text(2, height - 2,
                truncate_to_width("Up/Down choose   Enter confirm   Esc back",
                                  width - 4),
                kInverse);
}

// ---------------------------------------------------------------------------
// Command output
// ---------------------------------------------------------------------------

void Session::draw_output(Canvas& canvas) const {
    const int width = canvas.width();
    const int height = canvas.height();
    const Rect rect = centered_rect(canvas, std::min(width - 4, 100),
                                    std::min(height - 4, 24));
    draw_panel(canvas, rect, " COMMAND OUTPUT ");

    const std::string command =
        truncate_to_width(output_.command, rect.w - 6);
    canvas.text(rect.x + 3, rect.y + 1, "$ " + command, kBold);
    const std::string status =
        output_.blocked ? "blocked by scenario permissions"
                        : std::format("exit code {}", output_.exit_code);
    canvas.text(rect.x + 3, rect.y + 2, status, kNormal);

    const int text_width_ = rect.w - 6;
    const int visible = rect.h - 6;
    std::vector<std::string> lines =
        split_wrapped(output_.text, text_width_);
    if (lines.empty()) {
        lines.push_back("(no output)");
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
                                      text_width_),
                    kNormal);
    }
    const std::string footer =
        std::format("Up/Down scroll   Enter close   [{}/{}]", start + 1,
                    maximum_scroll + 1);
    canvas.text(rect.x + 2, rect.y + rect.h - 2,
                truncate_to_width(footer, rect.w - 4), kNormal);
}

// ---------------------------------------------------------------------------
// Ending
// ---------------------------------------------------------------------------

void Session::draw_ending(Canvas& canvas) const {
    const int width = canvas.width();
    fill_row(canvas, 0, kInverse);
    canvas.text(2, 0, " GLYPHFORGE ", kInverseBold);
    put_right(canvas, 0, 2, package_->manifest().title, kInverse);

    const Rect rect = centered_rect(canvas, std::min(width - 6, 70), 14);
    draw_panel(canvas, rect, " THE END ");
    const auto lines =
        split_wrapped(ending_.message.empty() ? "The End." : ending_.message,
                      rect.w - 8);
    int row = rect.y + 2;
    for (const auto& line : lines) {
        if (row >= rect.y + rect.h - 4) {
            break;
        }
        canvas.text(rect.x + (rect.w - text_width(line)) / 2, row, line, kBold);
        ++row;
    }
    canvas.text(
        rect.x + 3, rect.y + rect.h - 3,
        truncate_to_width(
            std::format("Thanks for playing {}.", package_->manifest().title),
            rect.w - 6),
        kNormal);
    const std::string prompt = "Press Enter to return to the title";
    canvas.text((width - text_width(prompt)) / 2, rect.y + rect.h - 1,
                truncate_to_width(prompt, width - 4), kNormal);
}

} // namespace gf::game
