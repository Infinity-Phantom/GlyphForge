# GlyphForge 游戏包格式参考

版本：`format: 1`（当前引擎只接受 1）。

游戏包是一个目录：

```text
<game_dir>/
├── game.json
└── maps/
    ├── map_a.json
    └── map_b.json
```

`game.json` 是必需的清单文件；地图可以显式列在 `game.json.maps` 中，也可以省略该字段，
引擎会按文件名排序读取 `maps/` 下所有 `.json`。

JSON 支持 `//` 行注释和 `/* ... */` 块注释，但必须是 UTF-8。重复键、尾随逗号会报错。

---

## 1. game.json

```json
{
  "format": 1,
  "id": "my_game",
  "title": "游戏标题",
  "subtitle": "副标题",
  "author": "作者",
  "version": "1.0.0",
  "save_key": "my_game",
  "start_map": "village",
  "start_pos": { "x": 8, "y": 6 },
  "maps": ["village.json", "forest.json"],
  "theme": { "...": "..." },
  "tiles": { "...": "..." },
  "items": { "...": "..." },
  "enemies": { "...": "..." },
  "player": { "...": "..." }
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `format` | 否 | 若存在必须为 `1` |
| `id` | 是 | 游戏唯一 id；存档校验会用到 |
| `title` | 是 | 标题界面显示 |
| `subtitle` | 否 | 标题界面副标题 |
| `author` / `version` | 否 | 元信息 |
| `save_key` | 否 | 存档文件名（不含扩展名）；只允许字母、数字、`-`、`_`，默认用 `id` |
| `start_map` | 是 | 起始地图 id |
| `start_pos` | 是 | 起始坐标，`{x, y}` 或 `[x, y]`，必须位于可行走地块 |
| `maps` | 否 | 地图文件数组（相对于 `maps/`）；省略则读取全部 `.json` |
| `theme` | 否 | 界面配色 |
| `tiles` | 是 | 地形调色板 |
| `items` | 否 | 物品表 |
| `enemies` | 否 | 敌人表 |
| `player` | 否 | 玩家初始状态；省略时使用引擎默认值 |

### 1.1 theme

所有值都是颜色字符串。颜色支持：

- `#rrggbb` / `#rgb`
- 命名颜色：`black`、`dark_gray`、`gray`、`silver`、`white`、`red`、
  `bright_red`、`green`、`bright_green`、`lime`、`mint`、`forest`、`yellow`、
  `bright_yellow`、`gold`、`orange`、`brown`、`blue`、`bright_blue`、`navy`、
  `sky`、`cyan`、`teal`、`magenta`、`bright_magenta`、`purple`、`lavender`、
  `pink`、`crimson`、`ink`、`charcoal`、`snow` 等
- 不区分大小写

```json
"theme": {
  "bg": "#090c12",
  "panel": "#121823",
  "panel_alt": "#1c2534",
  "border": "#35435a",
  "text": "#d6dde8",
  "dim": "#77839a",
  "accent": "#e9c46a",
  "danger": "#e06c75",
  "success": "#7fd18f",
  "hp": "#7ecc92",
  "gold": "#e9c46a",
  "title": "#f3d488"
}
```

### 1.2 tiles

`tiles` 的键是地图行中使用的**单个字符**，每个值描述该字符的外观和碰撞：

```json
"tiles": {
  ".": {
    "glyph": ".",
    "color": "#617081",
    "bg": "#0d1117",
    "walkable": true,
    "name": "石板"
  },
  "#": {
    "glyph": "#",
    "color": "#59616c",
    "bg": "#171d26",
    "walkable": false,
    "name": "石墙"
  }
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `glyph` | 否 | 实际显示字符，默认等于键；必须是显示宽度 1 的可打印字符 |
| `color` / `fg` | 否 | 前景色，默认 `theme.text` |
| `bg` | 否 | 背景色，默认 `theme.bg` |
| `walkable` | 否 | 是否可通行，**默认 false** |
| `name` | 否 | 玩家看向该地块时显示的名字，也会出现在无法通行的提示中 |
| `bold` / `dim` / `underline` | 否 | 文本样式开关 |

### 1.3 items

```json
"items": {
  "herb": {
    "name": "苦叶草",
    "glyph": "*",
    "color": "#7fd18f",
    "description": "恢复 8 点生命。",
    "heal": 8,
    "key_item": false
  }
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `name` | 是 | 物品名 |
| `glyph` | 是 | 显示宽度 1 的单字符 |
| `color` / `bg` 等 | 否 | 显示样式 |
| `description` | 否 | 背包中显示的说明 |
| `heal` | 否 | 回复量；大于 0 时可在背包或战斗中使用 |
| `key_item` | 否 | 标记为关键物品（仅语义/展示，不影响丢弃规则） |

### 1.4 enemies

```json
"enemies": {
  "slime": {
    "name": "苔藓团子",
    "glyph": "m",
    "color": "#7fd18f",
    "hp": 12,
    "atk": 4,
    "def": 0,
    "xp": 8,
    "gold": 4,
    "intro": "一团湿漉漉的苔藓弹了出来。",
    "defeat_text": "苔藓散开，露出几枚旧铜币。",
    "drop": { "item": "herb", "count": 1, "chance": 70 }
  }
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `name` / `glyph` | 是 | 名称与显示字符 |
| `hp` | 是 | 最大生命，至少 1 |
| `atk` / `def` | 否 | 攻防，默认 3 / 0 |
| `xp` / `gold` | 否 | 击败奖励 |
| `intro` | 否 | 战斗开始日志 |
| `defeat_text` | 否 | 击败时追加的日志 |
| `drop` | 否 | `{item, count, chance}`，`chance` 为 0–100 的整数 |

战斗胜利时，引擎会加金币、经验、掉落，并自动设置 flag `defeated:<enemy_id>`。

### 1.5 player

```json
"player": {
  "name": "旅人",
  "glyph": "@",
  "color": "#f2cf6e",
  "max_hp": 28,
  "atk": 6,
  "def": 2,
  "gold": 3,
  "inventory": [
    { "item": "herb", "count": 2 }
  ]
}
```

`inventory` 中的每一项可以是物品 id 字符串（数量 1），也可以是 `{item, count}`。
未知物品会在加载时报错。

---

## 2. 地图文件

```json
{
  "id": "village",
  "name": "灰烬村",
  "width": 24,
  "height": 12,
  "tiles": [
    "########################",
    "#......#........#......#",
    "########################"
  ],
  "entities": [...],
  "triggers": [...],
  "exits": [...],
  "on_enter": [...]
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `id` | 否 | 地图唯一 id；默认用文件名（不含扩展名） |
| `name` | 否 | 地图显示名；默认等于 id |
| `width` / `height` | 否 | 若提供，必须与 `tiles` 实际行列数一致 |
| `tiles` | 是 | 非空字符串数组，每行包含地图单元格 |
| `entities` | 否 | NPC / 可互动物体 |
| `triggers` | 否 | 踩入区域时执行的脚本 |
| `exits` | 否 | 踩到出口时切换地图 |
| `on_enter` | 否 | 每次进入地图时执行一次的脚本（不是一次性） |

地图行中的每个字符必须是地形调色板里存在的单列宽字符。所有行必须等宽。
示例里 `@`、`E` 等角色符号不要直接写进地形行——它们由 `entities` 定义，
地块仍使用 `.` 之类的可行走符号。

### 2.1 entities

```json
{
  "id": "elder",
  "name": "守灯人",
  "glyph": "E",
  "color": "#f3d488",
  "x": 11,
  "y": 4,
  "solid": true,
  "show_if": { "flag": "met_elder" },
  "hide_if": { "flag": "elder_gone" },
  "script": [ ... ]
}
```

- 玩家面向相邻格子按 `E`/`空格`/`Enter` 触发 `script`。
- `solid` 默认 `true`，会阻挡移动。
- `show_if` 不满足或 `hide_if` 满足时实体不绘制、不阻挡、不可互动。
- 无 `script` 时显示一句通用的沉默提示。
- `style` 相关字段可写 `color`、`bg`、`bold`、`dim`、`underline`。

### 2.2 triggers

```json
{
  "id": "old_well",
  "x": 4,
  "y": 9,
  "w": 1,
  "h": 1,
  "once": true,
  "require": { "flag": "quest_started" },
  "glyph": "?",
  "color": "#7ec8e3",
  "script": [
    { "op": "log", "text": "井水映出一片没有星星的夜空。" }
  ]
}
```

- 玩家进入矩形区域时触发，`w`/`h` 默认 1。
- `once` 默认 `true`。一次性触发器用存档中的 `地图id/触发器id` 去重。
- `require` 不满足时**不会触发，也不会被标记为已触发**。
- `glyph` 可选，仅作为地图上的视觉标记；`once` 触发过的标记会消失。
- 初始进入地图时也会检查角色所站位置的触发器。

### 2.3 exits

```json
{
  "x": 23,
  "y": 6,
  "to": "forest",
  "at": [2, 9],
  "require": { "flag": "quest_started" },
  "locked_message": "守灯人还没有告诉你出村的理由。"
}
```

- 玩家移动到出口坐标时尝试切换地图；目标坐标必须存在且可行走。
- `at` 也接受 `{ "x": 2, "y": 9 }`。
- 条件不满足时显示 `locked_message`，停留在地图内。
- 同地图内两个出口不能占用同一格。
- 可选的 `glyph`/颜色字段会在地图上覆盖显示一个出口标记。

---

## 3. 脚本步骤

脚本是由步骤对象组成的数组。所有步骤可以出现在 NPC、触发器、地图 `on_enter`、
选择分支、战斗结果分支中。

### 3.1 对白与流程

```json
{ "op": "say", "speaker": "弥拉", "text": "你终于来了。" }
```

- `text` 必有；`speaker` 可省略（显示为“旁白”）。
- 文本框自动换行并分页，`Enter`/`空格` 继续。

```json
{ "op": "log", "text": "风吹过树梢。" }
```

只写入底部消息，不阻塞。

```json
{
  "op": "choice",
  "prompt": "要接受委托吗？",
  "options": [
    { "label": "接受", "steps": [ ... ] },
    { "label": "拒绝", "steps": [ ... ] }
  ]
}
```

- `options` 至少一项，`label` 必填，`steps` 可省略。
- 上下/左右选择，`Enter` 确认。

```json
{
  "op": "if",
  "condition": { "flag": "quest_started" },
  "then": [ ... ],
  "else": [ ... ]
}
```

`then`/`else` 可省略，条件不满足且无 `else` 时直接继续。

### 3.2 状态操作

```json
{ "op": "set", "flag": "quest_started" }
{ "op": "set", "flag": "door_open", "value": false }
{ "op": "set_var", "var": "quest_stage", "value": 2 }
{ "op": "add_var", "var": "lore", "amount": 1 }
```

- `set` 的 `value` 默认 `true`；设为 `false` 等价于移除 flag。
- 变量是整数，初始值为 0。

### 3.3 物品与数值

```json
{ "op": "give", "item": "herb", "count": 2 }
{ "op": "take", "item": "herb", "count": 1 }
{ "op": "heal", "amount": 8 }
{ "op": "damage", "amount": 3 }
{ "op": "gold", "amount": 10 }
```

- `give`/`take` 的 `count` 默认 1；`take` 会尽量扣除，到 0 时移除物品。
- `damage` 在剧情脚本中最低保留 1 点生命；致命伤害只发生在战斗中。
- `gold` 直接增加金币。

### 3.4 地图与结局

```json
{ "op": "teleport", "map": "ruins", "x": 10, "y": 11 }
{ "op": "ending", "title": "灯归灰烬村", "text": "冬天不会把村子吹灭了。" }
```

- `teleport` 会执行目标地图的 `on_enter` 和落点触发器（排队执行）。
- `ending` 结束当前事件并进入结局画面，按 `Enter` 回到标题。
- `ending.title` 可选，默认“旅程结束”；`text` 必填。

### 3.5 战斗

```json
{
  "op": "battle",
  "enemy": "mossling",
  "on_win": [ { "op": "log", "text": "林间安静了下来。" } ],
  "on_lose": [
    { "op": "teleport", "map": "village", "x": 12, "y": 7 },
    { "op": "heal", "amount": 12 }
  ],
  "on_flee": [ { "op": "log", "text": "你退回了小径。" } ]
}
```

- 三个结果分支都可省略。
- 主动战斗选项：攻击 / 防御 / 道具 / 逃跑；逃跑成功率 60%。
- 胜利奖励自动结算：金币、经验、掉落、`defeated:<enemy_id>` flag，然后执行 `on_win`。
- 若玩家战败且存在 `on_lose`：生命恢复到 1 后执行分支。
- 若玩家战败且没有 `on_lose`：自动回到起始地图起始点，生命回满，损失 25% 金币。

---

## 4. 条件

条件对象必须包含恰好一个主键：

| 主键 | 示例 | 含义 |
| --- | --- | --- |
| `always` | `{ "always": true }` | 恒真 |
| `flag` | `{ "flag": "quest_started" }` | flag 已设置 |
| `not_flag` | `{ "not_flag": "door_open" }` | flag 未设置 |
| `has_item` | `{ "has_item": "herb", "count": 2 }` | 物品数量 ≥ count（默认 1） |
| `var` | `{ "var": "quest_stage", "op": ">=", "value": 2 }` | 整数变量比较 |
| `gold` | `{ "gold": 10, "op": ">=" }` | 金币比较 |
| `hp_below` | `{ "hp_below": 10 }` | 当前生命 < N |
| `all` | `{ "all": [cond, cond] }` | 全部满足 |
| `any` | `{ "any": [cond, cond] }` | 任一满足 |
| `not` | `{ "not": cond }` | 取反 |

比较运算符：`==`、`!=`、`>`、`>=`、`<`、`<=`。`var` 必须提供 `value`；
`gold` 直接使用 `gold` 数值作为比较值，不使用 `value` 字段。

组合示例：

```json
{
  "all": [
    { "flag": "quest_started" },
    { "not": { "flag": "shade_defeated" } },
    { "has_item": "charm", "count": 1 }
  ]
}
```

---

## 5. 存档

路径：`<save-dir>/<save_key>.json`，默认 `saves/<save_key>.json`。

存档内容包括：

```json
{
  "format": 1,
  "game_id": "emberfall",
  "engine": "GlyphForge",
  "map": "emberwood",
  "x": 2,
  "y": 9,
  "player": {
    "name": "旅人",
    "hp": 28,
    "max_hp": 28,
    "atk": 6,
    "def": 2,
    "level": 1,
    "xp": 8,
    "gold": 7
  },
  "inventory": { "herb": 5, "charm": 1 },
  "flags": ["quest_started", "forest_seen"],
  "vars": { "quest_stage": 1, "child_talks": 1 },
  "triggers": ["village/old_well", "emberwood/mossling_ambush"]
}
```

- 读取时会校验 `game_id`、地图、坐标和可行走性；未知物品会被忽略。
- 存档写入使用临时文件替换，避免中途失败留下半个文件。
- 战斗中、对白中和事件脚本执行中不能存档；暂停菜单与探索时可按 F5。

---

## 6. 加载校验

`--validate` 会检查并在失败时返回非 0：

- JSON 语法、重复键、字段类型、必填字段
- 颜色、glyph 单列宽
- 地图行等宽、所有地形符号存在
- 地图 id / 实体 id / 触发器 id 重复
- 坐标边界、触发区域边界、出口目标地图与落点
- 起始地图与起始点、传送落点的可行走性
- 脚本引用的物品、敌人、地图
- 条件引用的物品
- 敌人掉落的物品

错误显示为 `文件: 路径: 原因`，一次最多报告约 80 条。警告（例如实体被放在不可通行地块上）
不会阻止运行。

---

## 7. 最小游戏包示例

`game.json`：

```json
{
  "format": 1,
  "id": "minimal",
  "title": "最小冒险",
  "start_map": "start",
  "start_pos": [2, 2],
  "tiles": {
    ".": { "glyph": ".", "color": "gray", "bg": "#0d1117", "walkable": true },
    "#": { "glyph": "#", "color": "dark_gray", "bg": "#171d26", "walkable": false }
  },
  "player": { "name": "旅人", "glyph": "@", "max_hp": 10, "atk": 2, "def": 1 }
}
```

`maps/start.json`：

```json
{
  "id": "start",
  "name": "起点",
  "tiles": [
    "#####",
    "#...#",
    "#...#",
    "#...#",
    "#####"
  ],
  "entities": [
    {
      "id": "sign",
      "name": "木牌",
      "glyph": "!",
      "color": "gold",
      "x": 2,
      "y": 1,
      "solid": false,
      "script": [
        { "op": "say", "speaker": "木牌", "text": "欢迎来到 GlyphForge。按 Esc 可以打开菜单。" }
      ]
    }
  ]
}
```

构建并校验：

```bat
build\glyphforge.exe --validate --game path\to\minimal
build\glyphforge.exe --game path\to\minimal
```
