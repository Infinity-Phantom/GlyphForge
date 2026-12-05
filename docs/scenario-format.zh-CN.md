# 剧本包格式参考（GlyphForge 1.1）

本文是 GlyphForge 1.1 剧本包是什么、引擎接受什么以及每个字段含义的权威参考。它
依据实现（`src/game/content.cpp`、`src/game/script.cpp`、`src/core/zip.cpp`、
`src/game/save.cpp`、`src/game/profile.cpp`）以及用随附引擎验证过的包编写。

本页中的完整包示例均已用 GlyphForge 1.1.1 的 `--pack`/`--check` 打包并校验；
存档/档案/配置 JSON 示例与引擎自身写入器的输出一致。[快速入门](quickstart.zh-CN.md)
有一个十分钟的第一个剧本；[示例剧本导览](demo-walkthrough.zh-CN.md) 介绍随附的两个
游戏，它们是最好的大型示例；仓库中的 `games/emberfall/game.json` 是一个完整的 1.1
清单。

相关页面：[script-reference.zh-CN.md](script-reference.zh-CN.md) 介绍事件脚本，
[combat.zh-CN.md](combat.zh-CN.md) 介绍战术战斗，
[progression.zh-CN.md](progression.zh-CN.md) 介绍职业/技能/成就，
[inventory.zh-CN.md](inventory.zh-CN.md) 介绍装备，
[customization.zh-CN.md](customization.zh-CN.md) 介绍颜色与 UI，
[packaging.zh-CN.md](packaging.zh-CN.md) 介绍打包/安装流程，
[security.zh-CN.md](security.zh-CN.md) 介绍权限。

## 1. 什么是剧本包

一个剧本是单个 **`.zip` 归档**（不是目录，也没有旁挂文件），包含：

```text
game.json                 必填        清单
maps/<id>.json            必填        至少要有起始地图；每张地图一个文件
scripts/<name>.gfs        可选        事件脚本；全部都会被编译
music/<name>.wav          可选        清单引用的 PCM WAV 循环音乐
```

引擎只读取：

* 精确的 `game.json` 条目；
* `maps/` 下所有以 `.json` 结尾的条目；
* `scripts/` 下所有以 `.gfs` 结尾的条目；
* 清单 `music` 表中指名的音乐文件。

其他条目会被引擎忽略。内置打包器（`glyphforge --pack`，见
[packaging.zh-CN.md](packaging.zh-CN.md)）会复制源目录中的每个文件，跳过隐藏文件
和操作系统垃圾文件，因此请把无关文件留在源目录之外。

### 1.1 版本与兼容性

* `"format": 1` 是包格式，且**在 1.1 中仍为 1**。新字段（职业、技能、成就、角色、
  队伍、遭遇、`ui`、物品类型与颜色、`language`……）全部是可选的。
* 只包含 1.0 字段的 1.0 包仍像以前一样加载和游玩；`--check` 会报告它有效。
* 未知字段仍然是错误（见 [§5](#5-校验流程)）。
* 1.1 存档带有新的 `progression`/`party` 数据；见
  [§9](#9-存档与配置)。

### 1.2 ZIP 约定与限制

ZIP 读取器有意保持小巧而严格：

| 属性 | 接受的值 |
| --- | --- |
| 归档形式 | 单卷 ZIP，经典格式（不支持 ZIP64） |
| 压缩方法 | 仅 STORE (0) 和 DEFLATE (8) |
| 加密 | 不支持；加密条目是错误 |
| 条目名 | UTF-8，`/` 分隔；`\` 规范化为 `/`；开头的 `./` 被去掉 |
| 路径安全 | 绝对名称、Windows 盘符和任何 `..` 段都被拒绝 |
| 重复名称 | 规范化后重复则拒绝 |
| CRC | 读取每个条目时校验；不匹配是错误 |
| 最大条目数 | 4096 |
| 单个条目上限 | 解压后 256 MiB |
| 解压总量上限 | 512 MiB |
| 包文件大小上限 | 512 MiB |
| 注释 | 允许最多 65 535 字节；EOCD 记录必须在文件末尾结束 |

此外引擎还强制：每个音乐文件 ≤ 16 MiB、`.gfs` 源码总量 ≤ 8 MiB、最多 256 个地图
文件，以及至少一个可用地图。

### 1.3 源目录与工具

源目录与归档一一对应：

```text
mygame/
  game.json
  maps/village.json
  scripts/elder.gfs
  music/village.wav
```

使用内置打包器（无需 Python，也无需外部 ZIP 工具）：

```sh
glyphforge --pack games/mygame                 # 写出 games/mygame.zip
glyphforge --pack games/mygame --out build/mygame.zip
glyphforge --check games/mygame.zip            # 校验
```

或者用 Studio UI 构建（`glyphforge --studio`，用 `F3` 校验，用 `F4` 打包）。
见 [packaging.zh-CN.md](packaging.zh-CN.md) 与
[studio.zh-CN.md](studio.zh-CN.md)。任何标准 ZIP 工具也可以，只要生成符合 §1.2
约定的归档，但那样就只有引擎的检查可用。

## 2. ID、slug 与数量

**ID/slug** 是：

* 至少 1 个、最多 64 个字符；
* 只允许 `a-z`、`0-9`、`_` 和 `-`；
* 用于：`game.json.id`、地图 id、物品 id、敌人 id、技能 id、职业 id、角色 id、
  遭遇 id、成就 id、音乐名、NPC id、触发器 id、flag 名（`flag.<slug>`）、变量名
  （`var.<slug>`）和脚本标签。

唯一性规则：

| 类型 | 在何处唯一 |
| --- | --- |
| 物品、敌人、技能、职业、角色、遭遇、成就 id | 整个清单内 |
| 音乐名 | 整个清单内 |
| 地图 id | 整个包内 |
| NPC id / 触发器 id | 单张地图内 |
| 标签名 | 单个脚本内 |
| 队伍 / 遭遇 `allies` 条目 | 实践中不能重复同一成员（见 [combat.zh-CN.md](combat.zh-CN.md)） |

玩家可见文本（标题、名称、对话）是任意 UTF-8，不受 slug 限制。

## 3. `game.json` 清单

严格 JSON 对象。未知字段是错误。`format` 可选，默认为 `1`；若存在则必须为 `1`。
根键恰好为：

`format, id, title, subtitle, author, version, description, language, theme,
start, player, items, enemies, skills, classes, achievements, actors, party,
encounters, music, ui, permissions, credits`。

除 `id`、`title`、`start` 和 `player` 外，所有根键都是可选的。

### 3.1 顶层字段

| 字段 | 类型 | 必需 | 默认值 | 约束 / 含义 |
| --- | --- | --- | --- | --- |
| `format` | 整数 | 否 | `1` | 若存在必须为 `1` |
| `id` | 字符串 | **是** | — | slug；存档/档案文件夹名（`saves/<id>/`） |
| `title` | 字符串 | **是** | — | 非空；标题界面和剧本信息 |
| `subtitle` | 字符串 | 否 | `""` | 标题界面副标题 |
| `author` | 字符串 | 否 | `""` | 同意界面和信息页 |
| `version` | 字符串 | 否 | `""` | 信息页；记入存档并在加载时检查 |
| `description` | 字符串 | 否 | `""` | 信息页文本（自动换行） |
| `language` | 字符串 | 否 | `""` | **内容**语言元数据（例如 `"en"`、`"zh"`、`"ja"`）；最多 16 字节；显示在 `--check` 和信息页。与引擎 UI 语言无关（[localization.zh-CN.md](localization.zh-CN.md)） |
| `theme` | 字符串 | 否 | `"dark"` | `"dark"` 或 `"light"`；剧本的默认主题 |
| `credits` | 字符串 | 否 | `""` | 信息页页脚 |
| `start` | 对象 | **是** | — | 起始位置，§3.2 |
| `player` | 对象 | **是** | — | 玩家定义，§3.3 |
| `items` | 数组 | 否 | 空 | §3.4 |
| `enemies` | 数组 | 否 | 空 | §3.5 |
| `skills` | 数组 | 否 | 空 | §3.6 |
| `classes` | 数组 | 否 | 空 | §3.7 |
| `achievements` | 数组 | 否 | 空 | §3.8 |
| `actors` | 数组 | 否 | 空 | §3.9 |
| `party` | 数组 | 否 | 空 | 开局队伍中的角色 id |
| `encounters` | 数组 | 否 | 空 | §3.10 |
| `music` | 对象 | 否 | 空 | §3.11 |
| `ui` | 对象 | 否 | 默认值 | §3.12 |
| `permissions` | 对象 | 否 | 无/拒绝 | §3.13 |

> **主题优先级。** 先是 `--theme` 命令行覆盖，然后是玩家保存的偏好
> （`saves/config.json`，玩家切换主题时写入），再是清单的 `theme`，最后是
> `dark`。清单中的值也会显示在剧本信息页。

### 3.2 `start`

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `map` | 字符串 | **是** | — | slug；必须是已定义地图 |
| `x` | 整数 | **是** | — | `0..255`；必须在范围内 |
| `y` | 整数 | **是** | — | `0..255`；必须在范围内 |
| `facing` | 字符串 | 否 | `"down"` | `up`、`down`、`left`、`right` |

起始格必须可行走，且不能包含 NPC。

```json
"start": { "map": "village", "x": 12, "y": 9, "facing": "up" }
```

### 3.3 `player`

`hp`/`mp` 是**基础**值。在 1.1 中，有效上限由基础 + 职业加成 + 每级成长 + 装备 +
已学被动技能推导（见 [progression.zh-CN.md](progression.zh-CN.md)）；当前 HP/MP
开局仍为满值。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `name` | 字符串 | **是** | — | 非空；`{player.name}` |
| `glyph` | 字符串 | 否 | `"@"` | 恰好一个终端单元格宽 |
| `level` | 整数 | 否 | `1` | `1..999`（会话会限制到 99） |
| `hp` | 整数 | **是** | — | `1..9999` 基础最大 HP |
| `mp` | 整数 | 否 | `20` | `0..9999` 基础最大 MP |
| `atk` | 整数 | **是** | — | `0..9999` 基础攻击 |
| `def` | 整数 | **是** | — | `0..9999` 基础防御 |
| `gold` | 整数 | 否 | `0` | `0..9999999` |
| `xp` | 整数 | 否 | `0` | `0..9999999` |
| `speed` | 整数 | 否 | `5` | `0..999`；战斗先攻和速度派生属性 |
| `class` | 字符串 | 否 | `""` | 职业 id；空/未知回退到内置 “Wanderer” |
| `skills` | 数组 | 否 | 空 | 初始**已学会**技能 id（必须存在） |
| `equipment` | 对象 | 否 | `{}` | 槽位 → 物品 id：`weapon`、`armor`、`accessory`；必须引用匹配类型的物品 |
| `skill_points` | 整数 | 否 | `0` | `0..9999`；初始未花费技能点 |
| `items` | 对象 | 否 | `{}` | 物品 id → 正整数数量；id 必须存在 |

```json
"player": {
  "name": "Wanderer", "glyph": "@", "level": 1,
  "hp": 60, "mp": 20, "atk": 8, "def": 4, "gold": 30, "xp": 0,
  "speed": 5, "class": "warrior", "skill_points": 1,
  "skills": [], "equipment": { "weapon": "rusty_sword" },
  "items": { "potion": 2 }
}
```

初始装备物品如果尚未由 `items` 给出，会自动加入背包（数量 1）。在职业选择界面选择
职业也会学会该职业的 `skills`。

### 3.4 物品

可选数组。物品 id 必须唯一。1.1 新增颜色和装备。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，唯一 |
| `name` | 字符串 | **是** | — | 非空 |
| `glyph` | 字符串 | 否 | `"!"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | `#rgb` 或 `#rrggbb` |
| `description` | 字符串 | 否 | `""` | 背包描述 |
| `price` | 整数 | 否 | `0` | `0..9999999`；仅作展示（商店由脚本实现） |
| `kind` | 字符串 | 否 | `"key"` | `heal`、`mana`、`key`、`weapon`、`armor`、`accessory` |
| `amount` | 整数 | 否 | `0` | `0..9999`；`heal`/`mana` 要求 `>= 1` |
| `bonus_hp` | 整数 | 否 | `0` | `-999..9999` 装备加成 |
| `bonus_mp` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_atk` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_def` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_speed` | 整数 | 否 | `0` | `-99..999` |
| `skills` | 数组 | 否 | 空 | **装备期间**赋予的技能；必须存在 |

各类型的行为：

* `heal` / `mana` —— 在场景和战斗中可用的消耗品；恢复 `amount` 点 HP/MP；消耗
  一个。见 [inventory.zh-CN.md](inventory.zh-CN.md)。
* `key` —— 会列在背包中但不能使用；任务物品。
* `weapon` / `armor` / `accessory` —— 对应槽位的装备。装备期间属性加成生效；
  `skills` 列表在战斗中赋予这些主动技能。装备物品不能有 `amount > 0`（校验错误
  `equipment item "x" cannot have an "amount"`）。

```json
"items": [
  { "id": "potion", "name": "Potion", "glyph": "!", "color": "#ff8080",
    "description": "A bitter herb draught. Restores 25 HP.",
    "price": 20, "kind": "heal", "amount": 25 },
  { "id": "iron_sword", "name": "Iron Sword", "glyph": "/", "color": "#c0c0ff",
    "description": "+4 attack while equipped.", "price": 45, "kind": "weapon",
    "bonus_atk": 4 },
  { "id": "ember_shard", "name": "Ember Shard", "glyph": "*",
    "description": "A shard of living ember.", "kind": "key" }
]
```

### 3.5 敌人

可选数组。敌人 id 必须唯一。1.1 新增颜色、MP、速度、移动/射程、技能和自定义 AI。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，唯一 |
| `name` | 字符串 | **是** | — | 非空；战斗日志和状态面板 |
| `glyph` | 字符串 | 否 | `"?"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | `#rgb` 或 `#rrggbb` |
| `hp` | 整数 | **是** | — | `1..999999` |
| `mp` | 整数 | 否 | `0` | `0..9999` |
| `atk` | 整数 | **是** | — | `0..99999` |
| `def` | 整数 | **是** | — | `0..99999` |
| `speed` | 整数 | 否 | `4` | `0..999`；先攻 |
| `move` | 整数 | 否 | `3` | `0..20`；战斗移动预算 |
| `range` | 整数 | 否 | `1` | `1..20`；普通攻击射程 |
| `xp` | 整数 | 否 | `0` | `0..9999999`；胜利时发放 |
| `gold` | 整数 | 否 | `0` | `0..9999999`；胜利时发放 |
| `skills` | 数组 | 否 | 空 | AI 可使用的主动技能（必须存在） |
| `ai` | 数组 | 否 | 空 | AI 规则，§3.5.1 |
| `drops` | 数组 | 否 | 空 | `{ "item": <已定义 id>, "chance": 0.0..1.0 }` |

#### 3.5.1 AI 规则

每条规则是一个对象：

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `when` | 字符串 | 否 | 总是 | 运行时求值的条件表达式（见 [combat.zh-CN.md](combat.zh-CN.md#8-ai-规则)）；**不由 `--check` 校验** |
| `action` | 字符串 | **是** | — | `attack`、`skill`、`move`、`flee`、`wait` |
| `target` | 字符串 | 否 | `"nearest"` | `nearest`、`weakest`、`random`、`self` |
| `skill` | 字符串 | 否 | `""` | 技能 id，`action` 为 `"skill"` 时必需 |
| `priority` | 整数 | 否 | `0` | 会解析并做范围校验，但目前被忽略：规则按列表顺序尝试 |

规则按顺序求值；使用第一条适用的规则。无效的 `target` 是校验错误。无效或未知的
`when` 表达式**不是**校验错误 —— 该规则在运行时被跳过，如果没有规则适用，AI 会
回退到「攻击最近的敌人」。所有条件变量和行动语义见
[combat.zh-CN.md](combat.zh-CN.md#8-ai-规则)。

```json
"enemies": [
  { "id": "wisp", "name": "Wisp", "glyph": "w", "color": "#80c0ff",
    "hp": 10, "mp": 5, "atk": 3, "def": 1, "speed": 6, "move": 3, "range": 2,
    "xp": 4, "gold": 2, "skills": ["spark"],
    "ai": [
      { "when": "self.hp_pct < 30", "action": "flee" },
      { "when": "distance > 2", "action": "move", "target": "nearest" },
      { "action": "skill", "skill": "spark", "target": "weakest" },
      { "action": "attack", "target": "nearest" }
    ],
    "drops": [ { "item": "mana_draught", "chance": 0.2 } ] }
]
```

### 3.6 技能

可选的技能树定义数组。技能 id 必须唯一。技能在数据模型中**不受职业限制**：职业
只列出初始技能；技能树界面可以学习任何满足等级/前置/技能点要求的技能。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，唯一 |
| `name` | 字符串 | **是** | — | 非空 |
| `glyph` | 字符串 | 否 | `"*"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | `#rgb` 或 `#rrggbb` |
| `description` | 字符串 | 否 | `""` | 技能树详情面板 |
| `kind` | 字符串 | 否 | `"active"` | `active` 或 `passive` |
| `target` | 字符串 | 否 | `"enemy"` | `enemy`、`ally`、`self`、`tile` |
| `shape` | 字符串 | 否 | `"single"` | `single`、`radius`、`line`、`cross` |
| `range` | 整数 | 否 | `1` | `1..20`（切比雪夫） |
| `area` | 整数 | 否 | `0` | `0..5`；radius/line/cross 大小 |
| `power` | 整数 | 否 | `0` | `-999..9999`；伤害加成或治疗量 |
| `mp` | 整数 | 否 | `0` | `0..9999` 战斗 MP 消耗 |
| `cooldown` | 整数 | 否 | `0` | `0..99` 两次使用之间施法者的回合数 |
| `level` | 整数 | 否 | `1` | `1..99` 学习所需玩家等级 |
| `cost` | 整数 | 否 | `1` | `1..99` 学习所需技能点 |
| `requires` | 数组 | 否 | 空 | 前置技能 id（必须全部先学会） |
| `bonus_hp` | 整数 | 否 | `0` | `-999..9999` 学会后的被动加成 |
| `bonus_mp` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_atk` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_def` | 整数 | 否 | `0` | `-999..9999` |
| `bonus_speed` | 整数 | 否 | `0` | `-99..999` |

JSON 键是 `requires`（对应的 C++ 字段叫 `prerequisites`）。列出的每个前置都必须是
已定义技能。被动加成只对玩家**已学会**的技能生效；装备赋予的被动技能仍会作为已
赋予显示在技能树中，但不提供其加成。

```json
"skills": [
  { "id": "slash", "name": "Slash", "glyph": "/", "color": "#ffd060",
    "kind": "active", "target": "enemy", "shape": "single",
    "range": 1, "power": 4, "mp": 0, "cooldown": 0, "level": 1, "cost": 1 },
  { "id": "cleave", "name": "Cleave", "glyph": "*", "color": "#ff8040",
    "description": "Sweeps every foe within one tile of the target.",
    "kind": "active", "target": "enemy", "shape": "radius",
    "range": 1, "area": 1, "power": 3, "mp": 4, "cooldown": 1,
    "level": 1, "cost": 1, "requires": ["slash"] },
  { "id": "toughness", "name": "Toughness", "glyph": "#",
    "kind": "passive", "target": "self", "shape": "single",
    "level": 1, "cost": 1, "requires": ["slash"],
    "bonus_hp": 10, "bonus_def": 2 }
]
```

### 3.7 职业

可选数组。职业 id 必须唯一。拥有**多于一个**职业的剧本在新游戏时会显示职业选择
界面；零个或一个职业时游戏直接开始（使用该职业；若没有职业则使用内置 Wanderer）。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id`、`name` | 字符串 | **是** | — | slug（唯一）/ 非空 |
| `glyph` | 字符串 | 否 | `"?"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | 十六进制颜色 |
| `description` | 字符串 | 否 | `""` | 职业选择界面 |
| `bonus_hp` … `bonus_def` | 整数 | 否 | `0` | `-999..9999`；加在玩家基础属性之上 |
| `bonus_speed` | 整数 | 否 | `0` | `-99..999` |
| `growth_hp` … `growth_def` | 整数 | 否 | `8,4,2,1` | `0..999` 每高于 1 级的成长 |
| `growth_speed` | 整数 | 否 | `0` | `0..99` |
| `move` | 整数 | 否 | `3` | `1..20` 战斗移动预算 |
| `range` | 整数 | 否 | `1` | `1..20` 普通攻击射程 |
| `skills` | 数组 | 否 | 空 | 初始技能（必须存在） |

```json
"classes": [
  { "id": "warrior", "name": "Warrior", "glyph": "W", "color": "#e0a050",
    "description": "Ash and iron.", "bonus_hp": 15, "bonus_atk": 4,
    "bonus_def": 3, "bonus_speed": 1, "growth_hp": 8, "growth_mp": 2,
    "growth_atk": 2, "growth_def": 2, "growth_speed": 0,
    "move": 4, "range": 1, "skills": ["slash"] }
]
```

### 3.8 成就

可选数组。成就 id 必须唯一。成就通过 `parent` 组成树；解锁子成就需要先解锁其父
成就。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id`、`name` | 字符串 | **是** | — | slug（唯一）/ 非空 |
| `glyph` | 字符串 | 否 | `"*"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | 十六进制颜色 |
| `description` | 字符串 | 否 | `""` | 详情面板 |
| `parent` | 字符串 | 否 | `""` | 父成就 id；根成就为空；必须存在 |
| `hidden` | 布尔 | 否 | `false` | 解锁前隐藏（此前不在树中列出） |

用脚本 `achievement <id>` 解锁；进度保存在按剧本区分的档案中，并显示在成就界面
（`Y`）。见 [progression.zh-CN.md](progression.zh-CN.md#6-成就)。

```json
"achievements": [
  { "id": "first_win", "name": "First Blood", "glyph": "*",
    "color": "#ffd060", "description": "Win your first battle." },
  { "id": "boar_slayer", "name": "Boar Slayer", "glyph": "b",
    "description": "Defeat the Ashen Boar.", "parent": "first_win" },
  { "id": "ash_walker", "name": "Ash Walker", "glyph": "?",
    "description": "Find the hidden cache.", "parent": "first_win",
    "hidden": true }
]
```

### 3.9 角色与队伍

`actors` 是可招募的队伍成员（与玩家并肩作战的 NPC）。
`party` 列出开局就在队伍中的角色 id。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id`、`name` | 字符串 | **是** | — | slug（唯一）/ 非空 |
| `glyph` | 字符串 | 否 | `"?"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | 十六进制颜色 |
| `class` | 字符串 | 否 | `""` | 职业 id；加成/成长应用于该角色 |
| `description` | 字符串 | 否 | `""` | |
| `level` | 整数 | 否 | `1` | `1..99` |
| `hp` | 整数 | 否 | `30` | `1..9999` 基础 |
| `mp` | 整数 | 否 | `0` | `0..9999` 基础 |
| `atk` | 整数 | 否 | `4` | `0..9999` 基础 |
| `def` | 整数 | 否 | `2` | `0..9999` 基础 |
| `speed` | 整数 | 否 | `5` | `0..999` 基础 |
| `skills` | 数组 | 否 | 空 | 战斗中使用的主动技能（必须存在） |

角色在战斗中始终由玩家控制（与玩家一样）；其属性推导方式与玩家完全相同
（基础 + 职业加成 + `level - 1` 的成长）。用 `join <actor-id>` 招募，用
`leave <actor-id>` 解散；队伍存储在存档中。`party_size` 统计玩家加队伍角色。
角色**不会**在地图上作为独立实体列出。

```json
"actors": [
  { "id": "lyra", "name": "Lyra", "glyph": "L", "color": "#80c0ff",
    "class": "mage", "description": "A wandering mage.", "level": 1,
    "hp": 26, "mp": 20, "atk": 3, "def": 1, "speed": 8,
    "skills": ["firebolt", "mend"] }
],
"party": []
```

### 3.10 遭遇

可选的预制战斗数组（带地形和设置的敌人组）。它们由
`battle <encounter-id>` 使用；`battle <enemy-id>` 也可用，会在默认网格上开始
单敌人战斗。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，唯一 |
| `name` | 字符串 | 否 | `""` | 战斗标题 |
| `music` | 字符串 | 否 | 无 | 音乐名；必须存在；否则战斗使用 `battle` 曲目 |
| `enemies` | 数组 | **是** | — | 至少一个已定义敌人 id；允许重复（同一敌人的两个副本） |
| `allies` | 数组 | 否 | 空 | 在现有队伍**之外**仅本场战斗加入的额外角色 id |
| `can_flee` | 布尔 | 否 | `true` | Leave 行动是否可以成功 |
| `escape_distance` | 整数 | 否 | `7` | `1..30`；逃跑/脱战距离（见 [combat.zh-CN.md](combat.zh-CN.md)） |
| `terrain` | 数组 | 否 | 空 | 战斗网格行；仅 `#`（实心）和 `.`（地板）；所有行等宽，1..30 列，1..14 行 |

若省略 `terrain`，战斗使用默认 **14×8** 网格。给出地形时，网格恰好为地形的宽 ×
高。`#` 地块阻挡移动并绘制为 `#`；其他所有地块都是地板。

```json
"encounters": [
  { "id": "boar_ambush", "name": "Ashen Ambush", "music": "battle",
    "enemies": ["boar"], "allies": [], "can_flee": true,
    "escape_distance": 7,
    "terrain": [
      "..............",
      "..............",
      "....##...##...",
      "..............",
      "..............",
      "....##...##...",
      "..............",
      ".............."
    ] }
]
```

### 3.11 音乐

可选对象，把**音乐名**（slug）映射到**归档内路径**（非空字符串）。文件必须存在于
包中且为合法 PCM WAV，每个最多 16 MiB。被地图、遭遇或脚本引用的名称必须在此
定义。

```json
"music": {
  "title": "music/title.wav",
  "village": "music/village.wav",
  "battle": "music/battle.wav"
}
```

两个名称有内置含义：

* `title` —— 在标题界面播放（首次加载和返回标题时）。
* `battle` —— 战斗开始时播放，除非遭遇设置了自己的 `music`；战斗结束时恢复之前
  的曲目。

地图可以选择曲目（地图上的 `"music": "village"`）；脚本用
`music <name>` / `music stop` 切换曲目。

### 3.12 剧本界面自定义

所有字段都是可选的；默认值重现 1.1 的单色外观。详细指导和完整调色板示例见
[customization.zh-CN.md](customization.zh-CN.md)。

| 字段 | 类型 | 默认值 | 取值 |
| --- | --- | --- | --- |
| `borders` | 字符串 | `"single"` | `single`、`double`、`none`（面板边框） |
| `map_frame` | 字符串 | `"none"` | `none`、`single`、`double`（地图视口外框） |
| `dialogue_position` | 字符串 | `"bottom"` | `bottom`、`top` |
| `show_hud` | 布尔 | `true` | 带名字/等级/HP/MP/金币的顶栏 |
| `show_hints` | 布尔 | `true` | 探索界面底部的提示栏 |
| `show_playtime` | 布尔 | `true` | HUD 中的游玩时长片段 |
| `cursor_glyph` | 字符串 | `"+"` | 一个终端单元格；地图上的鼠标悬停高亮 |
| `title_art` | 数组 | 空 | 最多 12 个字符串，每个 ≤160 字节；替代默认标题徽标 |
| `palette` | 对象 | 空 | 角色 → `#rgb`/`#rrggbb`；见下 |

允许的调色板角色（其他角色都是校验错误）：

`text`、`dim`、`border`、`panel`、`title`、`accent`、`player`、`npc`、`enemy`、
`item`、`hp`、`mp`、`gold`、`damage`、`heal`、`dialogue`、`speaker`、`toast`、
`cursor`、`map_bg`、`range`、`area`、`grid`。

缺失的角色回退到单色字色，因此调色板可以只写一部分。剧本信息界面会列出当前生效的
`ui` 设置。

```json
"ui": {
  "borders": "double",
  "map_frame": "single",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": false,
  "cursor_glyph": "*",
  "title_art": [ " D O C S   D E M O ", " a reference example " ],
  "palette": {
    "text": "#d8d8e0", "dim": "#707080", "border": "#8a7a68",
    "panel": "#101018", "title": "#ffc860", "accent": "#60c0ff",
    "player": "#ffffff", "npc": "#a0ffa0", "enemy": "#ff8080",
    "item": "#ffd060", "hp": "#60ff60", "mp": "#60a0ff",
    "gold": "#ffd060", "damage": "#ff6060", "heal": "#60ff60",
    "dialogue": "#ffffff", "speaker": "#ffd060", "toast": "#c0ffff",
    "cursor": "#ffd060", "map_bg": "#08080c", "range": "#4060a0",
    "area": "#a04040", "grid": "#303040"
  }
}
```

没有按地图覆盖 UI 的功能：`ui` 只存在于清单级别。

### 3.13 权限

可选对象。两个字段都是可选的。

| 字段 | 类型 | 默认值 | 取值 |
| --- | --- | --- | --- |
| `exec` | 布尔 | `false` | 允许 `exec` |
| `files` | 字符串 | `"none"` | `none`、`read`、`write` |

`files: "write"` 隐含读访问。若 `exec` 为 true 或 `files` 不是 `none`，该包就是
**危险的**。使用 `exec` 却没有 `permissions.exec`、使用 `read_file` 却没有文件
读权限、或使用 `write_file` 却没有 `write` 的脚本会编译失败。见
[security.zh-CN.md](security.zh-CN.md)。

```json
"permissions": { "exec": true, "files": "read" }
```

## 4. 地图文件

每张地图一个文件。`id` 必须等于不含 `.json` 的文件名。根键恰好为：
`format, id, name, music, legend, tiles, exits, npcs, triggers, on_enter`。

所有坐标都**从 0 开始**，`x` 是列，`y` 是行。`width` 和 `height` 由 `tiles`
推导。

### 4.1 地图顶层字段

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `format` | 整数 | 否 | `1` | 若存在必须为 `1` |
| `id` | 字符串 | **是** | — | slug；必须与文件名一致 |
| `name` | 字符串 | **是** | — | 非空；HUD 和存档 |
| `music` | 字符串 | 否 | 无 | 音乐名；必须已定义 |
| `legend` | 对象 | **是** | — | 非空；§4.2 |
| `tiles` | 数组 | **是** | — | 1..256 个行字符串，长度都相同且为 1..256 |
| `exits` | 数组 | 否 | 空 | §4.3 |
| `npcs` | 数组 | 否 | 空 | §4.4 |
| `triggers` | 数组 | 否 | 空 | §4.5 |
| `on_enter` | 字符串 | 否 | 无 | 脚本路径 `scripts/....gfs`；必须存在 |

地图 `id` 与文件名不匹配是典型错误：

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - maps/village.json: field "id" must match the file name (expected "village")
```

### 4.2 图例与地块

`legend` 是一个对象，其**键恰好是一个 Unicode 码位**，用于 `tiles` 字符串中。
每个条目是一个对象：

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `glyph` | 字符串 | 否 | 图例键 | 恰好一个终端单元格；实际绘制 |
| `solid` | 布尔 | 否 | `false` | true = 阻挡移动 |
| `name` | 字符串 | 否 | `""` | 仅作说明 |
| `fg` | 字符串 | 否 | 无 | `#rgb`/`#rrggbb` 前景色（1.1） |
| `bg` | 字符串 | 否 | 无 | `#rgb`/`#rrggbb` 背景色（1.1） |

`tiles` 规则：

* 1..256 行，每行 1..256 个码位；
* 所有行的**码位**数相同；
* 行中使用的每个字符都必须有图例条目；
* 绘制字符可以与图例键不同，但必须渲染为一个单元格宽。

```json
"legend": {
  "#": { "glyph": "#", "solid": true, "name": "Wall" },
  ".": { "glyph": ".", "solid": false, "name": "Floor", "fg": "#707080" },
  ",": { "glyph": "'", "solid": false, "name": "Grass", "fg": "#60c060" },
  "~": { "glyph": "~", "solid": true, "name": "Water", "fg": "#4080ff", "bg": "#001030" }
},
"tiles": [
  "######",
  "#....#",
  "#..,.#",
  "######"
]
```

### 4.3 出口

出口是一个可行走地块，玩家踩上去时被传送。

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `x`、`y` | 整数 | **是** | — | `0..255`，在范围内，可行走 |
| `to` | 字符串 | **是** | — | 目标地图 id（slug） |
| `tx`、`ty` | 整数 | **是** | — | 目标在范围内且可行走 |
| `facing` | 字符串 | 否 | `"down"` | 到达后的朝向 |

校验：两个出口/触发器不能共用同一格；目标地图必须存在；目标格必须在范围内且
可行走。

走到出口会运行目标地图的 `on_enter` 钩子，然后运行到达格上的任何
`"mode": "enter"` 触发器。脚本 `warp` **不会**运行 `on_enter`（见
[script-reference.zh-CN.md](script-reference.zh-CN.md#warp)）。

### 4.4 NPC

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，本图内唯一 |
| `name` | 字符串 | **是** | — | 非空 |
| `glyph` | 字符串 | 否 | `"?"` | 一个终端单元格 |
| `color` | 字符串 | 否 | 无 | `#rgb`/`#rrggbb`（1.1） |
| `x`、`y` | 整数 | **是** | — | `0..255`，在范围内，可行走地块 |
| `facing` | 字符串 | 否 | `"down"` | 仅视觉 |
| `solid` | 布尔 | 否 | `true` | 实心 NPC 阻挡移动 |
| `script` | 字符串 | 否 | — | `scripts/...gfs`；设置时必须存在 |

规则：NPC 地块必须可行走；两个 NPC 不能共用一格；NPC、出口和触发器不能共用格；
起始位置不能包含 NPC。面向相邻的实心 NPC（或站在非实心 NPC 上）时按确认会运行其
脚本；没有脚本的 NPC 会显示提示。

### 4.5 触发器

| 字段 | 类型 | 必需 | 默认值 | 约束 |
| --- | --- | --- | --- | --- |
| `id` | 字符串 | **是** | — | slug，本图内唯一 |
| `x`、`y` | 整数 | **是** | — | `0..255`，在范围内，可行走 |
| `mode` | 字符串 | 否 | `"enter"` | `enter` 或 `interact` |
| `once` | 布尔 | 否 | `false` | 每个存档最多触发一次 |
| `script` | 字符串 | **是** | — | `scripts/...gfs`；必须存在 |

`enter` 在玩家踩上该格时自动触发；`interact` 在站在该格按确认时触发（NPC 交互
优先）。`once: true` 时，引擎会在运行脚本**之前**把触发器记录为已触发并存入存档，
因此它不会再次触发。触发器不能与出口、其他触发器或 NPC 共用格。

### 4.6 on_enter

当地图通过正常移动变为活动时运行：新游戏在起始地图上时，或走到指向该地图的出口时。
它**不会**为脚本 `warp` 运行，也不会在读取存档时运行。一次性开场请使用 flag 守卫。

## 5. 校验流程

引擎在任何内容运行之前进行校验。分为两个阶段：

1. **包校验**（`Package::load`）：ZIP 结构、严格 JSON、未知字段、清单 schema、
   地图 schema、WAV 头、所有交叉引用（地图、脚本、物品、敌人、技能、职业、角色、
   队伍、遭遇、成就、音乐、初始装备、AI 技能 id）、起始位置。
2. **脚本编译**（`compile_all`）：包内每个 `.gfs` 都会被编译，无论是否被引用。
   这会检查语法、已知命令、块平衡、标签/choice 目标、表达式语法和已知变量名，
   以及权限声明。

`--check` 运行两个阶段并打印报告；退出码：`0` 通过，`1` 校验/加载失败，`2` 用法
错误。

```text
$ glyphforge --check games/emberfall.zip
GlyphForge 1.1.1 scenario check
  package  : games/emberfall.zip
  id       : emberfall
  title    : Emberfall
  version  : 1.1.1
  language : en
  maps     : 3
  scripts  : 10
  music    : 5
  items    : 8
  enemies  : 3
  skills   : 9
  classes  : 2
  actors   : 1
  achieves : 4
  encounters: 2
  perms    : DANGEROUS (exec or file access requested)
  compiled : 10 programs
OK
```

重要行为：

* 每一层的**未知字段都是错误**（清单、start、player、物品、敌人、AI 规则、掉落、
  技能、职业、成就、角色、遭遇、音乐、权限、`ui`、调色板角色、地图、图例条目、
  出口、NPC、触发器）。
* **严格 JSON**：没有注释、没有尾随逗号、没有重复键、没有 `NaN`/`Infinity`，最多
  256 层嵌套。允许 UTF-8 BOM。
* **所有脚本都会编译**，包括未使用的。
* 没有任何可用地图的包会失败。
* `--check` 报告以 `CHECK FAILED`（包阶段）或 `SCRIPT CHECK FAILED`（脚本阶段，
  在包摘要之后）开头。

常见校验消息：

| 消息 | 原因 |
| --- | --- |
| `field "id" must be a slug` | 大写或其他非 slug 字符 |
| `unknown field "x"` | 拼写错误或引擎不认识的字段 |
| `player references unknown class "rogue"` | `player.class` 未定义 |
| `skill "cleave" references unknown skill "missing"` | `requires` 有误 |
| `achievement "boar_slayer" has unknown parent "nope"` | `parent` 有误 |
| `encounter warden references unknown enemy "wisp"` | 遭遇列表有误 |
| `starting equipment weapon must be a weapon item` | 槽位/物品种类不匹配 |
| `equipment item "wand" cannot have an "amount"` | 装备带有 `amount > 0` |
| `enemies[0].ai[1]: field "target" must be nearest, weakest, random or self` | AI 目标有误 |
| `ui: unknown ui palette role "goldx"` | 角色不在允许列表中 |
| `ui: field "title_art" supports at most 12 lines` | 标题艺术字过多 |
| `field "language" is too long` | 超过 16 字节 |
| `terrain may only contain '#' and '.'` | 遭遇地形无效 |

## 6. 物品、背包与装备

引擎维护物品 id → 数量的背包（`0..9999`）；`give` 增加（上限 9999），`take` 移除
（以 0 截断，条目消失）。背包界面（`E`）按清单顺序列出持有物品。`heal`/`mana`
物品可在场景和战斗中使用；`key` 物品会连同描述列出，但不能使用。武器/护甲/饰品
物品是装备而不是消耗品；装备期间其属性加成和赋予技能生效。详情和确切的装备/卸下
规则见 [inventory.zh-CN.md](inventory.zh-CN.md)。

`game.json` 物品的 `price` 仅作展示；商店由脚本实现（见
[cookbook.zh-CN.md](cookbook.zh-CN.md)）。

## 7. 音乐与 WAV 要求

`music` 表引用的每个文件都必须是 **RIFF/WAVE PCM** 文件：

* `RIFF`/`WAVE` 头以及合法的 `RIFF` 大小；
* 至少 16 字节的 `fmt ` 块，音频格式为 `1`（PCM）；
* 1 或 2 声道；
* 采样率 > 0；
* 8 位或 16 位采样；
* 非空 `data` 块；
* 文件大小 ≤ 16 MiB。

接受任意采样率；示例使用 22050 Hz、16 位单声道。循环质量是作者的责任：引擎按原样
循环文件。播放时缺少音频设备/后端不会致命 —— 游戏会静音继续。Windows 使用
`winmm`；POSIX 依次尝试 `ffplay`、`mpv`，然后 `aplay`/`paplay`。

## 8. 格式中的危险权限

`permissions.exec` 和 `permissions.files` 是声明，编译器会与脚本交叉检查：

* 任何 `exec` 都需要 `permissions.exec: true`；
* 任何 `read_file` 都需要 `files` 为 `"read"` 或 `"write"`；
* 任何 `write_file` 都需要 `files: "write"`。

声明从不使用的权限是合法的。运行时信任决定与声明是分开的；见
[security.zh-CN.md](security.zh-CN.md)。

## 9. 存档与配置

本节介绍存档槽、玩家档案与全局配置。

### 9.1 文件布局

存档数据位于 `saves/`（相对于引擎工作目录）或 `--saves DIR` 下：

```text
saves/
  config.json                  全局偏好（主题、UI 语言）
  <game-id>/
    meta.json                  {"last_slot": N}
    slot1.json  slot2.json  slot3.json
  profiles/<game-id>.json      按剧本持久保存的档案
```

每个剧本 id 有 1–3 个存档槽；文件以原子方式写入（临时文件 + 替换）。只能在探索时
存档（暂停菜单 → 存档）；脚本/对话/选项/等待/战斗/命令输出处于活动状态时引擎拒绝
存档。`--saves DIR` 隔离所有内容，包括档案。

### 9.2 存档文件 schema（格式 1，1.1）

1.1 存档槽新增 `progression` 和 `party`；其余与 1.0 相同。示例（引擎写出 2 空格
缩进 JSON）：

```json
{
  "format": 1,
  "game_id": "docs_demo",
  "game_version": "1.1.1",
  "saved_at": "2026-11-30T12:34:56Z",
  "location": "Ashen Field",
  "level": 2,
  "playtime_ms": 21000,
  "map": "field",
  "x": 2,
  "y": 2,
  "facing": "up",
  "player": {
    "name": "Tester",
    "level": 2,
    "hp": 83,
    "max_hp": 83,
    "mp": 22,
    "max_mp": 22,
    "atk": 16,
    "def": 9,
    "speed": 7,
    "gold": 30,
    "xp": 0
  },
  "progression": {
    "class": "warrior",
    "skill_points": 1,
    "learned_skills": ["cleave", "slash"],
    "equipment": { "weapon": "rusty_sword" }
  },
  "party": [],
  "inventory": [ { "item": "potion", "count": 1 } ],
  "flags": [ { "key": "intro_seen", "value": true } ],
  "fired_triggers": [ "field/cache" ]
}
```

说明：

* `fired_triggers` 条目为 `<地图 id>/<触发器 id>`；`flags` 值可以是数字、布尔或
  字符串。
* `player.max_hp`/`max_mp`/`atk`/`def`/`speed` 只是信息快照：读档时引擎会从清单、
  职业、等级、装备和已学被动技能**重新推导**它们，然后恢复 `name`、`level`、
  `hp`、`mp`、`gold`、`xp` 并截断 HP/MP。手工修改最大属性没有效果。
* 读档会校验：`game_id` 必须匹配；当存档和当前清单都有非空版本时 `game_version`
  必须匹配；地图必须存在且位置可行走；职业、已学技能、装备槽和物品、队伍角色以及
  背包物品 id 都必须存在于当前包中。来自不同剧本/版本的存档会被拒绝并弹出提示。
* `var.*` 变量以及进行中的脚本/战斗状态**不会**保存。
* `battle.result`、`exec.exit`、`fs.ok` 是会话值，不保存。

### 9.3 档案文件

`saves/profiles/<game-id>.json` 在新游戏和删除存档后仍然存在。它会在新游戏、成就
解锁、战斗结束、存档和退出时创建/更新：

```json
{
  "playthroughs": 3,
  "total_playtime_ms": 184000,
  "steps": 412,
  "battles_won": 4,
  "battles_lost": 1,
  "battles_fled": 2,
  "items_used": 6,
  "deaths": 1,
  "achievements": [ "first_steps", "boar_slayer" ]
}
```

缺失/损坏的文件会加载为新档案；所有计数器都截断为非负。统计界面（暂停菜单 →
统计）显示这些数据以及当前会话的游玩时长/步数。见
[progression.zh-CN.md](progression.zh-CN.md)。

### 9.4 `saves/config.json`

```json
{ "theme": "dark", "language": "en" }
```

由所有剧本共享；在玩家切换主题、选择 UI 语言或退出会话时写入。`--theme` 会覆盖
该次运行的主题。

## 10. 一个完整的 1.1 最小包

以下三个文件已用 `glyphforge --pack` 打包并通过 1.1.1 的
`glyphforge --check`。它们使用了一个职业、一个技能、一个成就、一个 AI 敌人和一个
带地形的遭遇。

`game.json`：

```json
{
  "format": 1,
  "id": "mini_demo",
  "title": "Mini Demo",
  "language": "en",
  "theme": "dark",
  "start": { "map": "room", "x": 2, "y": 2, "facing": "down" },
  "player": {
    "name": "Hero",
    "hp": 40,
    "atk": 6,
    "def": 2,
    "gold": 5,
    "speed": 5,
    "class": "warrior",
    "skill_points": 1,
    "skills": [],
    "equipment": { "weapon": "rusty_sword" },
    "items": { "potion": 1 }
  },
  "items": [
    { "id": "potion", "name": "Potion", "glyph": "!", "kind": "heal", "amount": 20 },
    { "id": "rusty_sword", "name": "Rusty Sword", "glyph": "/", "kind": "weapon", "bonus_atk": 2 }
  ],
  "skills": [
    { "id": "slash", "name": "Slash", "kind": "active", "target": "enemy",
      "shape": "single", "range": 1, "power": 3, "cost": 1 }
  ],
  "classes": [
    { "id": "warrior", "name": "Warrior", "glyph": "W", "bonus_hp": 10,
      "bonus_atk": 2, "move": 3, "range": 1, "skills": ["slash"] }
  ],
  "achievements": [
    { "id": "first_win", "name": "First Win", "description": "Win a battle." }
  ],
  "enemies": [
    { "id": "slime", "name": "Slime", "glyph": "s", "hp": 10, "atk": 2,
      "def": 0, "speed": 3, "xp": 2, "gold": 1,
      "ai": [
        { "when": "distance > 1", "action": "move", "target": "nearest" },
        { "action": "attack", "target": "nearest" }
      ] }
  ],
  "encounters": [
    { "id": "slime_fight", "name": "Slime Fight", "enemies": ["slime"],
      "terrain": ["........", "..#.....", "........", "........"] }
  ],
  "ui": {
    "borders": "single",
    "map_frame": "single",
    "title_art": [" MINI DEMO "]
  },
  "permissions": { "exec": false, "files": "none" }
}
```

`maps/room.json`：

```json
{
  "format": 1,
  "id": "room",
  "name": "Small Room",
  "legend": {
    "#": { "glyph": "#", "solid": true, "name": "Wall" },
    ".": { "glyph": ".", "solid": false, "name": "Floor" }
  },
  "tiles": [
    "##########",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "##########"
  ],
  "npcs": [
    { "id": "guide", "name": "Guide", "glyph": "G", "x": 3, "y": 3,
      "script": "scripts/guide.gfs" }
  ]
}
```

`scripts/guide.gfs`：

```gfs
say "Guide" "Welcome to the mini demo."
battle slime_fight
if battle.result == "win"
    achievement first_win
    notify "You won in {battle.rounds} rounds."
end
say "Guide" "Goodbye."
```

下一步：[script-reference.zh-CN.md](script-reference.zh-CN.md) 介绍让这些地图活
起来的语言，[combat.zh-CN.md](combat.zh-CN.md) 介绍战术战斗系统。
