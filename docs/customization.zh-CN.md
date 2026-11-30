# 界面与颜色自定义参考（GlyphForge 1.1）

GlyphForge 1.0 有意采用单色：纯白字黑底（深色主题）或纯黑字白底（浅色主题）。
GlyphForge 1.1 仍把这些主题作为**默认**，但允许剧本通过清单中可选的 `ui` 对象
和各实体的颜色字段添加颜色、重塑界面，并在终端支持时使用真彩色输出。

这里的一切仍然是纯文本：没有图片、字体或图形文件。颜色作用于终端单元格
（前景/背景 RGB）。schema 表格见
[scenario-format.zh-CN.md §3.12](scenario-format.zh-CN.md#312-剧本界面自定义)，
战斗颜色见 [combat.zh-CN.md §11](combat.zh-CN.md#11-战斗界面与颜色)。

## 1. 主题与调色板

* **主题**（`dark`/`light`）是单色基底，决定默认字色：深色 = 黑底白字，
  浅色 = 白底黑字。主题优先级为 `--theme` → `saves/config.json` → 清单
  `theme` → `dark`；玩家可用 `T` 键或暂停菜单 → 切换主题（Toggle Theme）
  来切换。
* 剧本**调色板**（`ui.palette`）用显式颜色覆盖各个角色。调色板中未出现的角色
  回退到单色字色风格，因此部分调色板是合法的，颜色完全是可选项。
* 以显式 RGB 前景/背景绘制的单元格会输出为 **24 位真彩色**
  （`SGR 38;2;r;g;b` / `48;2;r;g;b`）。没有显式颜色的单元格使用主题，与 1.0
  完全一致。

这意味着未定义 `ui` 的剧本看起来与 1.0 完全相同（单色），而剧本可以只给自己
关心的部分上色。

### 1.1 终端要求

* UTF-8 终端，且字体包含你使用的字符。
* 调色板颜色需要真彩色支持：现代终端（Windows Terminal、启用 VT 的新版
  Windows 控制台、xterm-256color 衍生终端、iTerm2、kitty、alacritty、
  GNOME Terminal……）能渲染 24 位 SGR。不支持 24 位颜色的终端可能近似显示或
  忽略颜色；游戏会继续运行。
* 单色主题在任何支持 ANSI/VT 的终端上都能工作。终端过小时会显示
  「terminal too small」提示；尺寸建议见 [controls.zh-CN.md](controls.zh-CN.md)。

## 2. 颜色格式

每个颜色字段接受：

* `#rrggbb` —— 六位十六进制，例如 `#ff8040`；
* `#rgb` —— 三位十六进制，每位翻倍展开（`#f80` = `#ff8800`）。

十六进制数字不区分大小写。其他值都是校验错误
（`field "color" must be a #rrggbb colour`，或
`ui palette role "x" must be a #rrggbb colour`）。字段为空/缺失表示
「无显式颜色」（回退主题）。

## 3. 调色板角色

`ui.palette` 是一个把角色名映射到颜色的对象。允许的角色是固定的；未知角色是
校验错误（`unknown ui palette role "x"`）。

| 角色 | 用途 |
| --- | --- |
| `text` | 常规文本、单位名、HUD 文本、地块默认前景色 |
| `dim` | 次要文本、禁用条目、提示、空槽位 |
| `border` | 面板边框、分隔线、地图边框、竖向分隔 |
| `panel` | 面板内部与填充条（顶栏/底栏、弹出提示）：设置背景；面板内的普通文本继承该背景 |
| `title` | 界面标题、详情面板中的物品/技能/成就名称、标题艺术字 |
| `accent` | 高亮：选中的详情标题、回合/系统日志行、阶段标签、操作提示 |
| `player` | 玩家地图字符与战斗中的队伍单位（该角色设置后，战斗会通过 `party` 颜色别名回退到它） |
| `npc` | NPC 地图字符 |
| `enemy` | 战斗中的敌人字符和敌人单位行 |
| `item` | 列表中的物品字符、技能字符回退 |
| `hp` | HUD/状态/背包中的 HP 数值与条 |
| `mp` | MP 数值与条 |
| `gold` | 金币数量、价格、已解锁成就名称 |
| `damage` | 伤害日志行、战败文案 |
| `heal` | 治疗日志行、胜利文案、可学习标记 |
| `dialogue` | 对话正文 |
| `speaker` | 对话说话人名称 |
| `toast` | 弹出提示文本 |
| `cursor` | 选择背景（菜单/列表）、鼠标悬停高亮格（配对比色文字）、战斗光标 |
| `map_bg` | 地图视口背景（填满整个地图区域） |
| `range` | 战斗中移动范围与攻击范围预览格（`.`） |
| `area` | 战斗中范围效果预览格（`*`） |
| `grid` | 战斗中的实心地形 `#` |

值得了解的行为细节：

* **`panel`** 是唯一为整个面板和条设置背景的角色。设置 `panel` 后，绘制在面板
  内的普通前景角色会获得该面板背景，因此不会留下主题色的空洞。条使用面板背景，
  前景用 `text`（或自动对比色）。
* **`cursor`** 用作选中行的背景；其上的文字使用按亮度自动选择的黑/白对比色。
  鼠标悬停高亮使用同一方案和 `cursor` 背景。
* **`map_bg`** 填满地图视口，同时也作为没有显式背景的地图实体的背景，使
  NPC/物品/玩家字符融入地图，而不是留下主题色方块。
* 缺失的角色直接回退到单色字色，因此空调色板（或完全不写 `ui`）都是合法的。

一套完整的 23 角色深色调色板（已在文档示例中用 `--check` 验证）：

```json
"ui": {
  "borders": "double",
  "map_frame": "single",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": true,
  "cursor_glyph": "*",
  "title_art": [ " D O C S   D E M O ", " a reference example " ],
  "palette": {
    "text": "#d8d8e0",
    "dim": "#707080",
    "border": "#8a7a68",
    "panel": "#101018",
    "title": "#ffc860",
    "accent": "#60c0ff",
    "player": "#ffffff",
    "npc": "#a0ffa0",
    "enemy": "#ff8080",
    "item": "#ffd060",
    "hp": "#60ff60",
    "mp": "#60a0ff",
    "gold": "#ffd060",
    "damage": "#ff6060",
    "heal": "#60ff60",
    "dialogue": "#ffffff",
    "speaker": "#ffd060",
    "toast": "#c0ffff",
    "cursor": "#ffd060",
    "map_bg": "#08080c",
    "range": "#4060a0",
    "area": "#a04040",
    "grid": "#303040"
  }
}
```

一个浅色示例（来自教程剧本包）使用相同角色，但背景为浅色、字色为深色：

```json
"ui": {
  "borders": "single",
  "map_frame": "single",
  "cursor_glyph": "*",
  "palette": {
    "text": "#202020", "dim": "#606060", "border": "#405060",
    "panel": "#f0f0e8", "title": "#206030", "accent": "#2060a0",
    "player": "#202020", "npc": "#205020", "enemy": "#a02020",
    "item": "#806000", "hp": "#208020", "mp": "#2040a0",
    "gold": "#806000", "damage": "#c02020", "heal": "#208020",
    "dialogue": "#202020", "speaker": "#206030", "toast": "#a05000",
    "cursor": "#a03000", "map_bg": "#f8f8f0", "range": "#80a0d0",
    "area": "#d08080", "grid": "#909080"
  }
}
```

## 4. 实体级颜色

除全局调色板外，各数据条目还可以携带 `color`：

| 数据 | 字段 | 出现位置 |
| --- | --- | --- |
| 地图地块 | `legend[].fg`、`legend[].bg` | 地图视口中的地块字符；`fg` 覆盖 `text`，`bg` 覆盖 `map_bg` |
| NPC | `npcs[].color` | 地图上的 NPC 字符（优先于 `npc` 调色板角色） |
| 物品 | `items[].color` | 背包/物品列表中的物品字符 |
| 职业 | `classes[].color` | 职业颜色；当未设置 `player` 调色板角色时，玩家的战斗单位使用它 |
| 角色 | `actors[].color` | 队伍角色的战斗单位字符 |
| 敌人 | `enemies[].color` | 敌人战斗单位字符 |
| 技能 | `skills[].color` | 技能树中的技能字符与战斗技能列表中的技能名 |
| 成就 | `achievements[].color` | 成就树中的成就字符（解锁后） |

地图上的优先级：地块 `fg`/`bg` → NPC `color` → 调色板角色 → 主题字色。
玩家字符的优先级：调色板 `player` → 职业颜色 → 主题字色。
战斗中，单位自身的 `color`（职业/角色/敌人）优先于主题的队伍/敌人角色；
若未设置，则使用 `player`（队伍）或 `enemy` 调色板颜色。

## 5. 布局与 HUD 选项

| 字段 | 默认值 | 效果 |
| --- | --- | --- |
| `borders` | `"single"` | `single`/`double` 用对应线型绘制面板边框；`none` 移除面板边框（面板仍填充 `panel` 颜色并保留标题） |
| `map_frame` | `"none"` | `single`/`double` 在整个地图视口外画一圈边框；`none` 则贴边绘制 |
| `dialogue_position` | `"bottom"` | 对话框放在 `bottom`（底部）或 `top`（顶部） |
| `show_hud` | `true` | 顶栏显示玩家名、等级、HP/MP、金币与游玩时长 |
| `show_hints` | `true` | 探索界面底部的提示行 |
| `show_playtime` | `true` | HUD 中是否显示游玩时长片段（仅当 `show_hud` 开启时） |
| `cursor_glyph` | `"+"` | 在鼠标下的地图地块绘制的字符（一个终端单元格） |
| `title_art` | 空 | 最多 12 行（每行 ≤160 字节），在标题界面居中显示，**替代**默认徽标/标语；空间足够时，剧本标题/副标题仍显示在下方 |

当地图小于终端时视口居中，大于终端时围绕玩家滚动，与这些选项无关。剧本信息
界面（暂停菜单/标题 → 剧本信息）会打印当前生效的 `ui` 设置，便于调试。

## 6. 哪些内容*不可*自定义

* 没有按地图覆盖 UI 的功能 —— `ui` 只在清单级别设置。
* 剧本不能自定义字体、图片、动画、过场切换或终端控制序列。剧本可以设置单元格
  颜色和文本；每个单元格的布局由引擎负责（渲染器会丢弃控制字符）。
* UI 文案由引擎本地化，而非剧本撰写（见 [localization.zh-CN.md](localization.zh-CN.md)）。
* 战斗布局（网格/状态/日志/行动面板）是固定的；只有颜色可改。
* 状态/HUD 的字段集是固定的；没有自定义 HUD 布局。

## 7. 验证说明

上面两套设置分别是文档示例（深色）和教程剧本包（浅色）的调色板，两个包都通过
`--check`。对文档示例执行 `--replay --frames` 以纯文本验证了**布局**层面的效果：
地块使用各自字符（`#` 墙、`'` 草、`~` 水），`map_frame` 画出了单线边框，
`borders: "double"` 产生了双线面板，HUD 省略了游玩时长（`show_playtime: false`）。
`--frames` 输出是纯文本转储，因此实际颜色与鼠标悬停的 `cursor_glyph` 在其中
不可见；颜色映射（地块 `fg`/`bg`、实体颜色、调色板角色、真彩色 SGR 输出）和
悬停高亮按上文所述实现在 `battle.cpp`/`render.cpp`/`terminal.cpp` 中，可在
交互式真彩色终端中观察。

限制：特殊或低色终端可能无法显示真彩色；主题和调色板是在 `--frames` 所用的
标准 100×30 无头画布上测试的。
