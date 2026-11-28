#include "game.hpp"

#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace gf {

Style Game::make_style(Color fg, Color bg) const {
    Style style;
    style.fg = fg;
    style.bg = bg;
    return style;
}

Style Game::panel_style() const {
    return make_style(data_->theme.text, data_->theme.panel);
}

void Game::draw_centered(Canvas& canvas, int y, std::string_view text,
                         const Style& style) const {
    const int width = display_width(text);
    int x = (canvas.width() - width) / 2;
    x = std::max(0, x);
    canvas.put_text(x, y, text, style);
}

std::string Game::progress_bar(int value, int maximum, int width) const {
    if (width <= 0) {
        return {};
    }
    if (maximum <= 0) {
        maximum = 1;
    }
    value = std::clamp(value, 0, maximum);
    const int filled = std::clamp(
        static_cast<int>((static_cast<long long>(value) * width + maximum / 2) /
                         maximum),
        0, width);
    std::string bar = "[";
    bar.append(static_cast<std::size_t>(filled), '#');
    bar.append(static_cast<std::size_t>(width - filled), '-');
    bar.push_back(']');
    return bar;
}

std::string Game::hp_bar(int value, int maximum) const {
    return progress_bar(value, maximum, 10);
}

void Game::draw_too_small(Canvas& canvas) const {
    const Style base = make_style(data_->theme.text, data_->theme.bg);
    canvas.clear(base);
    const std::vector<std::string> lines = {
        "终端尺寸过小",
        "至少需要 50 列 x 14 行",
        "当前 " + std::to_string(canvas.width()) + " x " +
            std::to_string(canvas.height()),
        "请调整窗口大小后继续。",
    };
    int y = std::max(1, (canvas.height() - static_cast<int>(lines.size())) / 2);
    for (const auto& line : lines) {
        Style style = base;
        if (line == lines.front()) {
            style.fg = data_->theme.accent;
            style.bold = true;
        }
        draw_centered(canvas, y++, line, style);
    }
}

void Game::draw(Canvas& canvas) const {
    if (canvas.width() < 50 || canvas.height() < 14) {
        draw_too_small(canvas);
        return;
    }
    if (mode_ == GameMode::Title) {
        draw_title(canvas);
        return;
    }
    if (mode_ == GameMode::Ending) {
        draw_ending_overlay(canvas);
        return;
    }

    draw_world(canvas);
    switch (mode_) {
    case GameMode::Dialogue:
        draw_dialogue_overlay(canvas);
        break;
    case GameMode::Choice:
        draw_choice_overlay(canvas);
        break;
    case GameMode::Battle:
        draw_battle_overlay(canvas);
        break;
    case GameMode::Inventory:
        draw_inventory_overlay(canvas);
        break;
    case GameMode::Pause:
        draw_pause_overlay(canvas);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Title
// ---------------------------------------------------------------------------

void Game::draw_title(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const Style base = make_style(theme.text, theme.bg);
    canvas.clear(base);

    int panel_width = std::clamp(canvas.width() - 10, 40, 72);
    panel_width = std::min(panel_width, canvas.width() - 2);
    int panel_height = std::min(canvas.height() - 2, 22);
    panel_height = std::max(panel_height, 10);
    const int x = (canvas.width() - panel_width) / 2;
    const int y = (canvas.height() - panel_height) / 2;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.border, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    Style accent_bold = accent;
    accent_bold.bold = true;
    const Style dim = make_style(theme.dim, theme.panel);
    const Style title = make_style(theme.title, theme.panel);

    canvas.box(x, y, panel_width, panel_height, panel, "", nullptr, &border);

    canvas.put_text(x + 2, y + 2, "GLYPHFORGE", accent_bold);
    canvas.put_text(std::max(x + 2, x + panel_width - 2 - 21), y + 2,
                    "C++23 TERMINAL ENGINE", dim);

    if (panel_height >= 16) {
        canvas.put_text(x + 2, y + 3, "纯字符 · 数据驱动 · 可加载冒险",
                        dim);
    }

    const std::string game_title =
        truncate_width(data_->title, panel_width - 4, true);
    const int title_y = panel_height >= 16 ? y + 5 : y + 4;
    draw_centered(canvas, title_y, game_title, title);

    if (!title_message_.empty()) {
        draw_centered(canvas, title_y + 1,
                      truncate_width(title_message_, panel_width - 6, true),
                      make_style(theme.danger, theme.panel));
    } else if (!data_->subtitle.empty()) {
        draw_centered(canvas, title_y + 1,
                      truncate_width(data_->subtitle, panel_width - 6, true),
                      dim);
    }

    const int menu_y = y + panel_height - 5;
    if (panel_height >= 16) {
        const int quote_y = menu_y - 3;
        canvas.hline(x + 12, quote_y, std::max(4, panel_width - 24),
                     canvas.ascii_borders() ? "-" : "\u2500", dim);
        draw_centered(canvas, quote_y + 1, "灯芯不灭，故事不止。", dim);
    }
    const std::array<std::string, 3> labels = {"新的旅程", "继续旅程", "离开"};
    for (int i = 0; i < 3; ++i) {
        const bool enabled = title_item_enabled(i);
        Style style = enabled ? make_style(theme.text, theme.panel)
                              : make_style(theme.dim, theme.panel);
        if (i == title_selection_ && enabled) {
            style = accent_bold;
            style.underline = true;
        }
        std::string line = (i == title_selection_ ? "> " : "  ") + labels[i];
        if (i == 1 && !has_save()) {
            line += "  (无存档)";
        }
        draw_centered(canvas, menu_y + i, line, style);
    }

    if (panel_height >= 12) {
        const std::string footer =
            "方向键选择 · Enter 确认 · N 新游戏 · Q 退出";
        draw_centered(canvas, y + panel_height - 2,
                      truncate_width(footer, panel_width - 4, false), dim);
    }
}

// ---------------------------------------------------------------------------
// World
// ---------------------------------------------------------------------------

void Game::draw_world(Canvas& canvas) const {
    const Style base = make_style(data_->theme.text, data_->theme.bg);
    canvas.clear(base);
    draw_status_bar(canvas);
    draw_map_panel(canvas);
    draw_message_and_hints(canvas);
}

void Game::draw_status_bar(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const Style bar = make_style(theme.dim, theme.panel);
    canvas.fill(0, 0, width, 1, bar);

    const Style brand = make_style(theme.accent, theme.panel);
    const Style text = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);
    const Style gold = make_style(theme.gold, theme.panel);

    const double ratio =
        player_.max_hp > 0
            ? static_cast<double>(player_.hp) / static_cast<double>(player_.max_hp)
            : 0.0;
    const Color hp_color = ratio <= 0.3
                               ? theme.danger
                               : (ratio <= 0.6 ? theme.gold : theme.hp);
    const Style hp_style = make_style(hp_color, theme.panel);

    std::string hp_text =
        "HP " + std::to_string(player_.hp) + "/" +
        std::to_string(player_.max_hp);
    std::string stats_tail = "  Lv." + std::to_string(player_.level) +
                             "  金币 " + std::to_string(player_.gold);
    int right_width = display_width(hp_text) + display_width(stats_tail);
    if (width < 64) {
        hp_text = "HP " + std::to_string(player_.hp) + "/" +
                  std::to_string(player_.max_hp);
        stats_tail = "  Lv." + std::to_string(player_.level) + "  G" +
                     std::to_string(player_.gold);
        right_width = display_width(hp_text) + display_width(stats_tail);
    }
    const int right_x = width - right_width - 1;

    int left_x = 1;
    if (right_x > 14) {
        canvas.put_text(left_x, 0, "GLYPHFORGE", brand);
        left_x += display_width("GLYPHFORGE");
        if (right_x - left_x > 10) {
            canvas.put_text(left_x, 0, "  /  ", dim);
            left_x += 5;
            const int available = right_x - left_x - 2;
            if (available > 4) {
                canvas.put_text(left_x, 0,
                                truncate_width(data_->title, available, true),
                                text);
            }
        }
    }

    int cx = std::max(0, right_x);
    canvas.put_text(cx, 0, hp_text, hp_style);
    cx += display_width(hp_text);

    // Split the tail so gold can be tinted.
    const std::string level_part =
        "  Lv." + std::to_string(player_.level) + (width < 64 ? "  " : "  ");
    canvas.put_text(cx, 0, level_part, text);
    cx += display_width(level_part);
    const std::string gold_label = width < 64 ? "G" : "金币 ";
    canvas.put_text(cx, 0, gold_label, dim);
    cx += display_width(gold_label);
    canvas.put_text(cx, 0, std::to_string(player_.gold), gold);
}

void Game::draw_map_panel(Canvas& canvas) const {
    if (!map_) {
        return;
    }
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    const Style base = make_style(theme.text, theme.bg);
    const Style border = make_style(theme.border, theme.bg);
    const Style title_style = make_style(theme.accent, theme.bg);

    const int panel_y = 1;
    const int panel_h = height - 4;
    canvas.box(0, panel_y, width, panel_h, base,
               truncate_width(map_->name, std::max(8, width - 12), true),
               &title_style, &border);

    const int view_x = 1;
    const int view_y = 2;
    const int view_w = width - 2;
    const int view_h = height - 6;
    if (view_w <= 0 || view_h <= 0) {
        return;
    }

    int camera_x = 0;
    int camera_y = 0;
    if (map_->width <= view_w) {
        camera_x = -(view_w - map_->width) / 2;
    } else {
        camera_x = std::clamp(player_.x - view_w / 2, 0,
                              map_->width - view_w);
    }
    if (map_->height <= view_h) {
        camera_y = -(view_h - map_->height) / 2;
    } else {
        camera_y = std::clamp(player_.y - view_h / 2, 0,
                              map_->height - view_h);
    }

    const int target_x = player_.x + player_.facing_x;
    const int target_y = player_.y + player_.facing_y;

    auto tile_bg = [&](int mx, int my, Color fallback) {
        const TileDef* tile = data_->tile_at(*map_, mx, my);
        if (tile && tile->style.bg.defined) {
            return tile->style.bg;
        }
        return fallback;
    };

    // Terrain.
    for (int sy = 0; sy < view_h; ++sy) {
        const int my = sy + camera_y;
        for (int sx = 0; sx < view_w; ++sx) {
            const int mx = sx + camera_x;
            const TileDef* tile = data_->tile_at(*map_, mx, my);
            if (!tile) {
                canvas.put(view_x + sx, view_y + sy, " ", base);
                continue;
            }
            Style style = tile->style;
            if (!style.fg.defined) {
                style.fg = theme.text;
            }
            if (!style.bg.defined) {
                style.bg = theme.bg;
            }
            canvas.put(view_x + sx, view_y + sy, tile->glyph, style);
        }
    }

    // Exit and trigger markers sit on top of the terrain.
    for (const auto& exit : map_->exits) {
        if (exit.glyph.empty()) {
            continue;
        }
        const int sx = exit.x - camera_x;
        const int sy = exit.y - camera_y;
        if (sx < 0 || sy < 0 || sx >= view_w || sy >= view_h) {
            continue;
        }
        Style style = exit.style;
        style.bg = tile_bg(exit.x, exit.y, theme.bg);
        if (!style.fg.defined) {
            style.fg = theme.dim;
        }
        canvas.put(view_x + sx, view_y + sy, exit.glyph, style);
    }
    for (const auto& trigger : map_->triggers) {
        if (trigger.glyph.empty()) {
            continue;
        }
        if (trigger.once &&
            trigger_key_fired(map_->id + "/" + trigger.id)) {
            continue;
        }
        const int sx = trigger.area.x - camera_x;
        const int sy = trigger.area.y - camera_y;
        if (sx < 0 || sy < 0 || sx >= view_w || sy >= view_h) {
            continue;
        }
        Style style = trigger.style;
        style.bg = tile_bg(trigger.area.x, trigger.area.y, theme.bg);
        if (!style.fg.defined) {
            style.fg = theme.accent;
        }
        canvas.put(view_x + sx, view_y + sy, trigger.glyph, style);
    }

    // Entities.
    for (const auto& entity : map_->entities) {
        if (!is_entity_visible(entity)) {
            continue;
        }
        const int sx = entity.x - camera_x;
        const int sy = entity.y - camera_y;
        if (sx < 0 || sy < 0 || sx >= view_w || sy >= view_h) {
            continue;
        }
        Style style = entity.style;
        if (!style.fg.defined) {
            style.fg = theme.text;
        }
        style.bg = style.bg.defined
                       ? style.bg
                       : tile_bg(entity.x, entity.y, theme.bg);
        if (entity.x == target_x && entity.y == target_y) {
            style.bold = true;
            style.underline = true;
        }
        canvas.put(view_x + sx, view_y + sy, entity.glyph, style);
    }

    // Player.
    {
        const int sx = player_.x - camera_x;
        const int sy = player_.y - camera_y;
        if (sx >= 0 && sy >= 0 && sx < view_w && sy < view_h) {
            Style style = player_.style;
            if (!style.fg.defined) {
                style.fg = theme.title;
            }
            style.bg = style.bg.defined
                           ? style.bg
                           : tile_bg(player_.x, player_.y, theme.bg);
            style.bold = true;
            canvas.put(view_x + sx, view_y + sy, player_.glyph, style);
        }
    }

    // Map coordinate badge on the top border, if there is room.
    const std::string coords = " (" + std::to_string(player_.x) + "," +
                               std::to_string(player_.y) + ") ";
    if (display_width(map_->name) + display_width(coords) + 8 < width) {
        canvas.put_text(width - 2 - display_width(coords), panel_y,
                        coords, make_style(theme.dim, theme.bg));
    }
}

void Game::draw_message_and_hints(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    const Style base = make_style(theme.text, theme.bg);
    const Style dim = make_style(theme.dim, theme.bg);
    const Style accent = make_style(theme.accent, theme.bg);

    const int message_y = height - 3;
    canvas.fill(0, message_y, width, 1, base);
    canvas.put_text(1, message_y, "» ", accent);
    std::string message =
        log_.empty() ? "探索四周，寻找线索。" : log_.back();
    canvas.put_text(3, message_y,
                    truncate_width(message, std::max(1, width - 4), true),
                    make_style(theme.text, theme.bg));

    const int hint_y = height - 2;
    canvas.fill(0, hint_y, width, 1, base);
    std::string hint;
    switch (mode_) {
    case GameMode::Explore:
        hint = "方向键/WASD 移动 · E/空格 互动 · I 行囊 · Esc 菜单";
        break;
    case GameMode::Dialogue:
        hint = "Enter/空格 继续";
        break;
    case GameMode::Choice:
        hint = "方向键 选择 · Enter 确认";
        break;
    case GameMode::Battle:
        hint = battle_.awaiting_finish ? "Enter 继续"
                                       : "左右 选择指令 · Enter 执行";
        break;
    case GameMode::Inventory:
        hint = "上下 选择 · Enter 使用 · Esc 关闭";
        break;
    case GameMode::Pause:
        hint = "上下 选择 · Enter 确认 · Esc 返回";
        break;
    default:
        hint = "";
        break;
    }
    canvas.put_text(1, hint_y, truncate_width(hint, width - 2, true), dim);

    const int footer_y = height - 1;
    canvas.fill(0, footer_y, width, 1, base);
    if (mode_ == GameMode::Explore || mode_ == GameMode::Pause) {
        canvas.put_text(1, footer_y, "F5 存档   F9 读档", dim);
    }
    const std::string mark = "GLYPHFORGE";
    canvas.put_text(std::max(1, width - 2 - display_width(mark)), footer_y,
                    mark, make_style(theme.border, theme.bg));
}

// ---------------------------------------------------------------------------
// Dialogue and choices
// ---------------------------------------------------------------------------

void Game::draw_dialogue_overlay(Canvas& canvas) const {
    if (dialogue_.pages.empty()) {
        return;
    }
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    int box_width = std::clamp(width - 8, 36, 66);
    box_width = std::min(box_width, width - 2);
    const int box_height = 7;
    const int x = (width - box_width) / 2;
    const int y = height - 3 - box_height;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.border, theme.panel);
    const Style speaker_style = make_style(theme.accent, theme.panel);
    const Style text_style = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);
    const std::string speaker =
        dialogue_.speaker.empty() ? "旁白" : dialogue_.speaker;
    canvas.box(x, y, box_width, box_height, panel,
               truncate_width(speaker, box_width - 6, true),
               &speaker_style, &border);

    std::vector<std::string> lines;
    std::string current;
    const std::string& page =
        dialogue_.pages[std::min(dialogue_.page, dialogue_.pages.size() - 1)];
    for (char c : page) {
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    lines.push_back(current);
    for (int row = 0; row < 3; ++row) {
        if (static_cast<std::size_t>(row) < lines.size()) {
            canvas.put_text(x + 2, y + 1 + row,
                            truncate_width(lines[static_cast<std::size_t>(row)],
                                           box_width - 4, false),
                            text_style);
        }
    }

    const bool last = dialogue_.page + 1 >= dialogue_.pages.size();
    const std::string hint = last ? "Enter 结束" : "Enter 继续";
    const std::string page_info =
        std::to_string(dialogue_.page + 1) + "/" +
        std::to_string(dialogue_.pages.size());
    canvas.put_text(x + 2, y + box_height - 2, page_info, dim);
    canvas.put_text(x + box_width - 2 - display_width(hint),
                    y + box_height - 2, hint, make_style(theme.accent,
                                                         theme.panel));
}

void Game::draw_choice_overlay(Canvas& canvas) const {
    if (!choice_step_) {
        return;
    }
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    int box_width = std::clamp(width - 8, 36, 66);
    box_width = std::min(box_width, width - 2);
    const auto prompt_lines =
        wrap_text(choice_step_->text, std::max(10, box_width - 4));
    const int prompt_count = static_cast<int>(prompt_lines.size());
    const int option_count = static_cast<int>(choice_step_->options.size());
    int box_height = prompt_count + option_count + 5;
    box_height = std::min(box_height, height - 4);
    box_height = std::max(box_height, 7);
    const int x = (width - box_width) / 2;
    const int y = height - 3 - box_height;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.border, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    Style accent_bold = accent;
    accent_bold.bold = true;
    accent_bold.underline = true;
    const Style text = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);

    canvas.box(x, y, box_width, box_height, panel, "抉择", &accent, &border);
    int row = y + 1;
    for (int i = 0; i < prompt_count && row < y + box_height - 2; ++i) {
        canvas.put_text(x + 2, row++,
                        truncate_width(prompt_lines[static_cast<std::size_t>(i)],
                                       box_width - 4, false),
                        text);
    }
    ++row;
    for (int i = 0; i < option_count && row < y + box_height - 2; ++i) {
        const bool selected = i == choice_selection_;
        std::string line = (selected ? "> " : "  ") +
                           choice_step_->options[static_cast<std::size_t>(i)].label;
        canvas.put_text(x + 2, row++,
                        truncate_width(line, box_width - 4, true),
                        selected ? accent_bold : text);
    }
    const std::string hint = "Enter 确认";
    canvas.put_text(x + box_width - 2 - display_width(hint),
                    y + box_height - 2, hint, dim);
}

// ---------------------------------------------------------------------------
// Battle
// ---------------------------------------------------------------------------

void Game::draw_battle_overlay(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    int box_width = std::min(width - 4, 68);
    box_width = std::max(box_width, 42);
    int box_height = std::min(height - 4, 16);
    const int x = (width - box_width) / 2;
    const int y = (height - box_height) / 2;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.danger, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    Style accent_bold = accent;
    accent_bold.bold = true;
    accent_bold.underline = true;
    const Style text = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);
    const Style danger = make_style(theme.danger, theme.panel);
    const Style success = make_style(theme.success, theme.panel);

    canvas.box(x, y, box_width, box_height, panel, "战斗", &accent, &border);

    const Style enemy_style = make_style(
        battle_.enemy_style.fg.defined ? battle_.enemy_style.fg : theme.danger,
        theme.panel);
    const std::string enemy_line =
        battle_.enemy_glyph + "  " + battle_.enemy_name + "  " +
        battle_.enemy_glyph;
    draw_centered(canvas, y + 1, enemy_line, enemy_style);

    const std::string hp_text =
        "HP " + hp_bar(battle_.enemy_hp, battle_.enemy_max_hp) + " " +
        std::to_string(battle_.enemy_hp) + "/" +
        std::to_string(battle_.enemy_max_hp);
    draw_centered(canvas, y + 2, hp_text, danger);

    const int log_rows = std::max(1, box_height - 8);
    const int first_log = std::max(
        0, static_cast<int>(battle_.log.size()) - log_rows);
    for (int i = 0; i < log_rows; ++i) {
        const int index = first_log + i;
        if (index >= static_cast<int>(battle_.log.size())) {
            break;
        }
        Style style = text;
        if (index == static_cast<int>(battle_.log.size()) - 1) {
            style = success;
        }
        canvas.put_text(x + 2, y + 4 + i,
                        truncate_width(battle_.log[static_cast<std::size_t>(index)],
                                       box_width - 4, true),
                        style);
    }

    const int command_y = y + box_height - 3;
    const int hint_y = y + box_height - 2;
    if (battle_.awaiting_finish) {
        std::string result;
        if (battle_.result == BattleResult::Win) {
            result = "战斗胜利！";
        } else if (battle_.result == BattleResult::Fled) {
            result = "成功脱离战斗。";
        } else {
            result = "战斗失败……";
        }
        draw_centered(canvas, command_y, result,
                      battle_.result == BattleResult::Lose ? danger : success);
        const std::string hint = "Enter 继续";
        canvas.put_text(x + box_width - 2 - display_width(hint), hint_y, hint,
                        dim);
        return;
    }

    const std::array<std::string, 4> commands = {"攻击", "防御", "道具", "逃跑"};
    int total_width = 0;
    for (const auto& command : commands) {
        total_width += display_width(command) + 2;
    }
    total_width += 2 * 3;
    int cx = x + std::max(2, (box_width - total_width) / 2);
    for (int i = 0; i < 4; ++i) {
        const bool selected = i == battle_.selection;
        std::string label = " " + commands[static_cast<std::size_t>(i)] + " ";
        if (selected) {
            label = "[" + commands[static_cast<std::size_t>(i)] + "]";
        }
        canvas.put_text(cx, command_y, label,
                        selected ? accent_bold : dim);
        cx += display_width(label) + 2;
    }
    const std::string hint = "Enter 确认";
    canvas.put_text(x + box_width - 2 - display_width(hint), hint_y, hint, dim);
}

// ---------------------------------------------------------------------------
// Inventory
// ---------------------------------------------------------------------------

void Game::draw_inventory_overlay(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    int box_width = std::min(width - 4, 66);
    box_width = std::max(box_width, 40);
    int box_height = std::min(height - 4, 18);
    box_height = std::max(box_height, 10);
    const int x = (width - box_width) / 2;
    const int y = (height - box_height) / 2;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.border, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    Style accent_bold = accent;
    accent_bold.bold = true;
    const Style text = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);
    const Style highlight = make_style(theme.text, theme.panel_alt);

    canvas.box(x, y, box_width, box_height, panel, "行囊", &accent, &border);

    const std::string stats =
        "HP " + std::to_string(player_.hp) + "/" +
        std::to_string(player_.max_hp) + "  攻击 " +
        std::to_string(player_.attack) + "  防御 " +
        std::to_string(player_.defense) + "  金币 " +
        std::to_string(player_.gold);
    canvas.put_text(x + 2, y + 1,
                    truncate_width(stats, box_width - 4, true), text);

    const int list_top = y + 3;
    const int list_rows = box_height - 5;
    const auto entries = inventory_entries();
    if (entries.empty()) {
        canvas.put_text(x + 2, list_top, "行囊空空如也。", dim);
    } else {
        int offset = 0;
        if (static_cast<int>(entries.size()) > list_rows) {
            offset = std::clamp(inventory_selection_ - list_rows / 2, 0,
                                static_cast<int>(entries.size()) - list_rows);
        }
        for (int row = 0; row < list_rows; ++row) {
            const int index = offset + row;
            if (index >= static_cast<int>(entries.size())) {
                break;
            }
            const bool selected = index == inventory_selection_;
            if (selected) {
                canvas.fill(x + 1, list_top + row, box_width - 2, 1,
                            highlight);
            }
            const ItemDef* item = entries[static_cast<std::size_t>(index)].first;
            const int count = entries[static_cast<std::size_t>(index)].second;
            const Style item_style =
                selected ? highlight
                         : make_style(item->style.fg.defined ? item->style.fg
                                                             : theme.text,
                                      theme.panel);
            int cx = x + 2;
            canvas.put_text(cx, list_top + row, selected ? "> " : "  ",
                            selected ? accent_bold : dim);
            cx += 2;
            canvas.put_text(cx, list_top + row, item->glyph, item_style);
            cx += 2;
            canvas.put_text(cx, list_top + row, item->name,
                            selected ? highlight : text);
            const std::string count_text = " x" + std::to_string(count);
            canvas.put_text(x + box_width - 2 - display_width(count_text),
                            list_top + row, count_text, dim);
        }
    }

    std::string bottom = inventory_message_;
    if (bottom.empty() && !entries.empty()) {
        const int index = std::clamp(
            inventory_selection_, 0, static_cast<int>(entries.size()) - 1);
        const ItemDef* item = entries[static_cast<std::size_t>(index)].first;
        bottom = item->description.empty() ? "Enter 使用，Esc 关闭。"
                                           : item->description;
    }
    if (bottom.empty()) {
        bottom = "Esc 关闭。";
    }
    canvas.put_text(x + 2, y + box_height - 2,
                    truncate_width(bottom, box_width - 4, true), dim);
}

// ---------------------------------------------------------------------------
// Pause
// ---------------------------------------------------------------------------

void Game::draw_pause_overlay(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const int width = canvas.width();
    const int height = canvas.height();
    const int box_width = std::min(40, width - 4);
    constexpr int kBoxHeight = 10;
    const int box_height = std::min(kBoxHeight, height - 4);
    const int x = (width - box_width) / 2;
    const int y = (height - box_height) / 2;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.border, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    Style accent_bold = accent;
    accent_bold.bold = true;
    accent_bold.underline = true;
    const Style text = make_style(theme.text, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);

    canvas.box(x, y, box_width, box_height, panel, "暂停", &accent, &border);
    const std::array<std::string, 5> items = {
        "继续冒险", "保存进度", "读取进度", "返回标题", "退出游戏"};
    const int menu_y = y + 1;
    for (int i = 0; i < 5; ++i) {
        const bool selected = i == pause_selection_;
        const std::string line = (selected ? "> " : "  ") +
                                 items[static_cast<std::size_t>(i)];
        canvas.put_text(x + 3, menu_y + i, line,
                        selected ? accent_bold : text);
    }
    const std::string bottom =
        pause_message_.empty() ? "Esc 返回冒险" : pause_message_;
    canvas.put_text(x + 2, y + box_height - 2,
                    truncate_width(bottom, box_width - 4, true),
                    pause_message_.empty()
                        ? dim
                        : make_style(theme.danger, theme.panel));
}

// ---------------------------------------------------------------------------
// Ending
// ---------------------------------------------------------------------------

void Game::draw_ending_overlay(Canvas& canvas) const {
    const Theme& theme = data_->theme;
    const Style base = make_style(theme.text, theme.bg);
    canvas.clear(base);
    const int width = canvas.width();
    const int height = canvas.height();
    int box_width = std::min(width - 4, 70);
    box_width = std::max(box_width, 40);
    const auto lines = wrap_text(ending_text_, std::max(10, box_width - 6));
    int box_height = static_cast<int>(lines.size()) + 8;
    box_height = std::clamp(box_height, 10, 18);
    box_height = std::min(box_height, height - 4);
    const int x = (width - box_width) / 2;
    const int y = (height - box_height) / 2;

    const Style panel = make_style(theme.text, theme.panel);
    const Style border = make_style(theme.accent, theme.panel);
    const Style accent = make_style(theme.accent, theme.panel);
    const Style dim = make_style(theme.dim, theme.panel);

    const std::string title =
        truncate_width(ending_title_, box_width - 8, true);
    canvas.box(x, y, box_width, box_height, panel, title, &accent, &border);
    draw_centered(canvas, y + 1, "—— 旅程结束 ——", dim);

    int row = y + 3;
    const int last_row = y + box_height - 3;
    const int max_lines = std::max(0, last_row - row + 1);
    for (std::size_t i = 0;
         i < lines.size() && row <= last_row; ++i, ++row) {
        draw_centered(canvas, row,
                      truncate_width(lines[i], box_width - 6, false), panel);
    }
    if (static_cast<int>(lines.size()) > max_lines && last_row >= y + 3) {
        draw_centered(canvas, last_row, "……", dim);
    }
    draw_centered(canvas, y + box_height - 2, "Enter 返回标题画面",
                  make_style(theme.accent, theme.panel));
}

} // namespace gf
