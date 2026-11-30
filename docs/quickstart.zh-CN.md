# 快速上手：构建、运行并创作你的第一个 1.1 剧本

本页带你从空仓库出发，在约十五分钟内做出一个可玩的 1.1 剧本：一个职业、一个
技能、一把初始武器、一棵成就树、一套彩色 UI，以及一场带自定义 AI 的两个敌人
的战术遭遇。示例的完整源码见下文，已确认可以用 `glyphforge --pack` 打包、通过
`glyphforge --check`，并在 `--replay` 下玩到结局。

如果你从未玩过 GlyphForge，请先运行内置示例（第 2 步）；教程会在五分钟内教会
你界面操作。

## 0. 你需要什么

* 一个 C++23 编译器。**受支持的编译器是 g++**（在 Windows 上用 MinGW-w64 的
  g++ 16.2 构建并测试；Linux/macOS 上较新的 g++ 也可用）。MSVC 未测试。
* 一个真实的交互式终端（最小 64×20，建议 100×30）用于游玩。无界面命令
  `--check`、`--pack`、`--replay` 和 `--frames` 在任何 shell 或 CI 任务中都能
  工作。
* 在 Windows 上，若想要图标/版本资源和安装程序，还需 MinGW 的 `windres`。
  仅构建引擎本身只需要 g++。
* **无需 Python。** 1.1 的工作流用引擎打包和校验剧本。

## 1. 构建引擎

### Windows（PowerShell）

```powershell
cd GlyphForge
.\build.ps1                 # builds build\glyphforge.exe
.\build.ps1 -Tests          # builds and runs the unit tests
```

`build.bat` 是等效的批处理构建（`build.bat tests` 构建并运行测试）。两者都用
`windres` 编译图标/VERSIONINFO 资源，并调用
`g++ -std=c++23 -O2 -Wall -Wextra ... -Isrc ... -lwinmm`。

### POSIX

```sh
cd GlyphForge
./build.sh                  # builds build/glyphforge
./build.sh tests            # builds and runs the unit tests
```

`./build.sh` 不需要 `windres`（资源仅限 Windows）。

### CMake / Make（可移植的替代方案）

```sh
cmake -S . -B build-release && cmake --build build-release
ctest --test-dir build-release --output-on-failure

# or
make            # build/glyphforge
make tests      # build and run build/glyphforge_tests
```

完整的直接 `g++` 命令（包括 Windows 上的资源对象）见仓库根目录的
[`README.zh-CN.md`](../README.zh-CN.md)。

确认构建：

```powershell
.\build\glyphforge.exe --version
# GlyphForge 1.1.0 (C++23)
.\build\glyphforge.exe --help
```

## 2. 运行示例

仓库自带两个完整包。先校验它们——`--check` 不需要终端，成功时退出码为 `0`：

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
```

```text
GlyphForge 1.1.0 scenario check
  package  : games\emberfall.zip
  id       : emberfall
  title    : Emberfall
  version  : 1.1.0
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

```powershell
.\build\glyphforge.exe --check games\tutorial.zip
```

然后游玩其中一个：

```powershell
.\build\glyphforge.exe games\emberfall.zip
```

* **移动**：方向键或 `WASD`（也可用鼠标：悬停高亮，左键点击自动走过去）。
* **确认 / 交互**：`Enter` 或 `Space`。面向 NPC 按确认键即可交谈。
* **`E`** 打开背包/装备界面；**`K`** 打开技能树（花费技能点）；**`Y`** 打开
  成就树；**`T`** 切换黑白深色/浅色主题；**`Esc`** 打开暂停菜单（其中还有
  Inventory、Skills、Achievements、Statistics、Status、Save、Load、Theme、
  Language、Scenario Info 和 Quit to Title）。
* Emberfall 会请求允许运行 Oracle 的 shell 命令。选择 *Deny* 后剧本仍可游玩——
  Oracle 会走无害的兜底分支。使用 `--trust` 时该次运行允许 `exec`。

教程是更温和的入门：

```powershell
.\build\glyphforge.exe games\tutorial.zip
```

你也可以**不带参数**启动引擎，进入剧本选择器，它会扫描当前目录和 `./games/`
下的 `*.zip` 文件：

```powershell
.\build\glyphforge.exe
```

选择器按键：`Up`/`Down` 选择，`Enter` 加载，`L` 循环切换 UI 语言，`N` 打开
Studio，`R` 重新扫描，`Q`/`Esc` 退出。

存档在暂停菜单中完成（Esc → Save → 槽位 1–3），写入工作目录下的
`saves/<game-id>/`（或 `--saves DIR` 指定的位置）。

## 3. 创建 1.1 剧本源目录

剧本源目录就是一个包含 `game.json`、`maps/`、`scripts/` 和（可选的）`music/`
的目录。本次流程请在仓库根目录创建一个名为 `emberwatch/` 的目录。

### `emberwatch/game.json`

这份清单定义了一个职业（因此 New Game 会跳过职业选择）、两个技能（其中一个
以前一个为前置）、一把初始武器、一棵成就树、带自定义标题艺术字的深色调色板，
以及一场带地形和每个敌人 AI 规则的两个敌人的遭遇。

```json
{
  "format": 1,
  "id": "emberwatch",
  "title": "Emberwatch",
  "subtitle": "A quickstart in one room",
  "author": "Your Name",
  "version": "1.1.0",
  "description": "A minimal 1.1 scenario: one class, a skill, a starting weapon, an achievement tree, a colored UI and a two-enemy tactical encounter with custom AI.",
  "language": "en",
  "theme": "dark",
  "start": { "map": "hall", "x": 2, "y": 4, "facing": "right" },
  "player": {
    "name": "Warden",
    "glyph": "@",
    "level": 1,
    "hp": 30,
    "mp": 6,
    "atk": 7,
    "def": 3,
    "gold": 10,
    "xp": 0,
    "speed": 5,
    "class": "knight",
    "skill_points": 0,
    "skills": [],
    "equipment": { "weapon": "oak_sword" },
    "items": { "potion": 1 }
  },
  "items": [
    {
      "id": "potion",
      "name": "Potion",
      "glyph": "!",
      "color": "#ff8080",
      "description": "A bitter draught. Restores 20 HP.",
      "price": 15,
      "kind": "heal",
      "amount": 20
    },
    {
      "id": "oak_sword",
      "name": "Oak Sword",
      "glyph": "/",
      "color": "#c0a080",
      "description": "A practice blade. +2 attack while equipped.",
      "kind": "weapon",
      "bonus_atk": 2
    }
  ],
  "skills": [
    {
      "id": "smite",
      "name": "Smite",
      "glyph": "*",
      "color": "#ffd060",
      "description": "A heavy blow: +4 damage.",
      "kind": "active",
      "target": "enemy",
      "shape": "single",
      "range": 1,
      "area": 0,
      "power": 4,
      "mp": 0,
      "cooldown": 0,
      "level": 1,
      "cost": 1
    },
    {
      "id": "sweep",
      "name": "Sweep",
      "glyph": "@",
      "color": "#ff8040",
      "description": "Hits every foe around the target for 2 extra damage.",
      "kind": "active",
      "target": "enemy",
      "shape": "radius",
      "range": 1,
      "area": 1,
      "power": 2,
      "mp": 3,
      "cooldown": 1,
      "level": 1,
      "cost": 1,
      "requires": ["smite"]
    }
  ],
  "classes": [
    {
      "id": "knight",
      "name": "Knight",
      "glyph": "K",
      "color": "#e0a050",
      "description": "A steady Emberwatch blade.",
      "bonus_hp": 5,
      "bonus_mp": 0,
      "bonus_atk": 1,
      "bonus_def": 1,
      "bonus_speed": 0,
      "growth_hp": 6,
      "growth_mp": 2,
      "growth_atk": 2,
      "growth_def": 1,
      "growth_speed": 0,
      "move": 4,
      "range": 1,
      "skills": ["smite"]
    }
  ],
  "achievements": [
    {
      "id": "first_blood",
      "name": "First Blood",
      "glyph": "*",
      "color": "#ffd060",
      "description": "Win your first battle."
    },
    {
      "id": "goblin_bane",
      "name": "Goblin Bane",
      "glyph": "g",
      "color": "#ff8040",
      "description": "Clear the cellar goblins.",
      "parent": "first_blood"
    }
  ],
  "enemies": [
    {
      "id": "goblin",
      "name": "Cellar Goblin",
      "glyph": "g",
      "color": "#80c060",
      "hp": 10,
      "mp": 0,
      "atk": 3,
      "def": 0,
      "speed": 4,
      "move": 3,
      "range": 1,
      "xp": 5,
      "gold": 3,
      "ai": [
        { "when": "distance > 1", "action": "move", "target": "nearest" },
        { "action": "attack", "target": "nearest" }
      ],
      "drops": [{ "item": "potion", "chance": 0.25 }]
    }
  ],
  "encounters": [
    {
      "id": "goblin_pair",
      "name": "Cellar Goblins",
      "enemies": ["goblin", "goblin"],
      "allies": [],
      "can_flee": true,
      "escape_distance": 7,
      "terrain": [
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        "..............",
        ".............."
      ]
    }
  ],
  "music": {},
  "ui": {
    "borders": "double",
    "map_frame": "single",
    "dialogue_position": "bottom",
    "show_hud": true,
    "show_hints": true,
    "show_playtime": true,
    "cursor_glyph": "+",
    "title_art": [
      "  E M B E R W A T C H  ",
      " a quickstart scenario "
    ],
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
      "toast": "#c0ffff"
    }
  },
  "credits": "Built from docs/quickstart.md."
}
```

只有 `format`（可选，默认为 1）、`id`、`title`、`start` 和 `player`
（含 `name`、`hp`、`atk`、`def`）是必填的。其他部分都是可选的，但每个**未知**
字段都是校验错误，所以注意拼写。

上面用到的 1.1 字段说明：

* `player.class` 选择初始职业；职业提供**基于基础属性的加成**和一个初始技能。
  这里 `atk 7 + 1 职业 + 2 武器 = 10`，`max_hp 30 + 5 = 35`。
* `skills[].requires` 是技能树前置条件；`sweep` 必须在 `smite` 之后才能学习。
  `cost` 是技能点价格。
* `achievements[].parent` 把列表变成一棵树：`goblin_bane` 只有在 `first_blood`
  解锁后才会解锁。
* `enemies[].ai` 是有序规则列表：每条规则有一个可选的 `when` 表达式
  （空 = 总是成立）、一个 `action`（`attack`、`skill`、`move`、`flee`、`wait`）
  和一个 `target`（`nearest`、`weakest`、`random`、`self`）。
* `encounters` 把敌人（以及可选的 `allies`）与地形组合在一起。`#` 格是实心
  障碍；`escape_distance` 控制逃跑/脱战。
* `ui.palette` 为整个 UI 上色。任何角色都可以省略（会回退到黑白主题）；完整
  角色列表见 [`customization.zh-CN.md`](customization.zh-CN.md)。

### `emberwatch/maps/hall.json`

地图是一个字符网格。`legend` 说明每个字符的含义（`solid` 地块会阻挡移动）
以及要绘制的字符，可选带 `fg` 和 `bg` 颜色。注意 NPC **不会**画进 `tiles`：
网格只保存地形，NPC 绘制在可通行地块之上。

```json
{
  "format": 1,
  "id": "hall",
  "name": "Emberwatch Hall",
  "legend": {
    "#": { "glyph": "█", "solid": true, "name": "Stone wall", "fg": "#6a5a4a", "bg": "#16110c" },
    ".": { "glyph": "·", "solid": false, "name": "Flagstones", "fg": "#8a8070", "bg": "#12100e" }
  },
  "tiles": [
    "############",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "#..........#",
    "############"
  ],
  "exits": [],
  "npcs": [
    { "id": "keeper", "name": "Keeper", "glyph": "K", "color": "#a0ffa0",
      "x": 3, "y": 4, "facing": "left", "script": "scripts/keeper.gfs" }
  ],
  "triggers": []
}
```

地图 `id` 必须与文件名完全一致（`hall.json` → `"hall"`）。玩家从 `(2,4)` 面朝
右开始，因此 `(3,4)` 的 Keeper 就在你正前方，按确认键会立刻开始对话。

### `emberwatch/scripts/keeper.gfs`

```gfs
# scripts/keeper.gfs
# The only NPC in the quickstart. Accepting the request starts the tactical
# battle; the branches handle win, flee and defeat.

say "Keeper" "Goblins have been digging under the cellar again."
choice "Will you clear them out?"
    option "I will do it." -> fight
    option "Not today." -> decline
endchoice
jump decline

::fight
battle goblin_pair

if battle.result == "win"
    achievement first_blood
    achievement goblin_bane
    give potion 1
    notify "The keeper hands you a potion."
    end_game "The cellar is quiet.\n\nNow pack a scenario of your own:\n  glyphforge --pack <source-dir>"
elif battle.result == "flee"
    notify "You retreat up the cellar stairs."
else
    heal 999
    notify "The keeper drags you upstairs and patches you up."
end

::decline
say "Keeper" "The cellar door stays barred, then."
return
```

`{player.name}`、`{gold}` 以及任意表达式都可以嵌入 `"..."` 文本中；`{{` 和
`}}` 产生字面花括号。`battle.result` 在第一场战斗前为 `""`，之后为 `"win"`、
`"flee"` 或 `"defeat"`。成就会按顺序解锁，因为 `goblin_bane` 要求其父节点
`first_blood` 先解锁。

现在你的目录结构如下：

```text
emberwatch/
  game.json
  maps/hall.json
  scripts/keeper.gfs
```

## 4. 用引擎打包并校验

`glyphforge --pack <source-dir>` 会校验源目录（包括编译每个脚本）、构建 `.zip`，
并在任何错误时拒绝写出：

```powershell
.\build\glyphforge.exe --pack emberwatch
```

```text
Packed emberwatch (3 files) -> emberwatch.zip
```

除非指定 `--out`，归档会写在目录旁（`emberwatch.zip`）。全程不涉及 Python。现在
让引擎校验成品归档：

```powershell
.\build\glyphforge.exe --check emberwatch.zip
```

```text
GlyphForge 1.1.0 scenario check
  package  : emberwatch.zip
  id       : emberwatch
  title    : Emberwatch
  version  : 1.1.0
  language : en
  maps     : 1
  scripts  : 1
  music    : 0
  items    : 2
  enemies  : 1
  skills   : 2
  classes  : 1
  actors   : 0
  achieves : 2
  encounters: 1
  perms    : safe
  compiled : 1 programs
OK
```

`skills : 2`、`achieves : 2`、`encounters : 1` 这几行确认 1.1 数据已被解析并
交叉引用。如果有问题，输出会以 `CHECK FAILED` 或 `SCRIPT CHECK FAILED` 开头
并列出文件/行号错误——见
[`troubleshooting.zh-CN.md`](troubleshooting.zh-CN.md)。

## 5. 游玩

```powershell
.\build\glyphforge.exe emberwatch.zip
```

引擎打开标题界面（你的 `title_art` 会替换默认标志）。选择 **New Game**。由于
剧本只定义了一个职业，职业选择会被跳过，游戏直接在大厅中开始：

```text
   Emberwatch  ·  Emberwatch Hall  (2, 4)                    Warden Lv1 HP 35/35 MP 6/6 10G 0m 01s
┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
│                                                                                                  │
│                                           ████████████                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           █·@K·······█                                           │
│                                           █··········█                                           │
│                                           █··········█                                           │
│                                           ████████████                                           │
│                                                                                                  │
└──────────────────────────────────────────────────────────────────────────────────────────────────┘
```

按 **Enter** 与 Keeper 交谈，然后按 **Enter** 过完对话，选择 *"I will do it."*。
战术战斗开始：

```text
 Battle: Cellar Goblins                                                                     Round 1
 ┌──────────────┐ ┌ Status ───────────────────────────────────────────────────────────────────────┐
 │              │ │Turn order: @ g g                                                              │
 │              │ │───────────────────────────────────────────────────────────────────────────────│
 │       g      │ │@ Warden 35/35 HP 6/6 MP                                                       │
 │      @g      │ │g Cellar Goblin 10/10 HP 0/0 MP                                                │
 │              │ │g Cellar Goblin 10/10 HP 0/0 MP                                                │
 │              │ │                                                                               │
 └──────────────┘ └───────────────────────────────────────────────────────────────────────────────┘
 ┌ Log ───────────────────────────────────────────────────────────────────────────────────────────┐
 │Cellar Goblins begins!                                                                          │
 │Warden's turn.                                                                                  │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 ┌ Action ────────────────────────────────────────────────────────────────────────────────────────┐
 │[ Attack ]  Skills   Items   Defend   Leave                                                     │
 └────────────────────────────────────────────────────────────────────────────────────────────────┘
 Up/Down: choose  Enter: confirm  Esc: back
```

你每个单位的战斗流程：

1. **移动阶段** —— 方向键移动光标；在自己单位上按 `Enter`（或按 `Esc`）跳过
   移动，在已高亮的格上按 `Enter` 则先走过去。
2. **动作菜单** —— `[ Attack ]`、Skills、Items、Defend、Leave。上下键选择，
   Enter 确认。攻击和击杀敌人的一击会结束你的回合。
3. **选择目标** —— 方向键选择目标格，Enter 确认，Esc 返回。射程和 AoE 预览格
   会被高亮。
4. 敌方单位会在短暂停顿后自动行动。

两个攻击回合就能清掉两个哥布林，随后脚本执行胜利分支：两个成就都解锁，获得
一瓶药水，`end_game` 显示结局界面。按 Enter 返回标题界面。

游玩时不妨试试 1.1 的各个界面：**E**（背包——Oak Sword 已装备，在派生属性中
显示其 +2 攻击）、**K**（技能树——`Smite` 由职业自动学会；`Sweep` 显示为
`[ ]`，因为它需要 `Smite` 前置*且*需要一点技能点，而这个剧本目前还没有）、
**Y**（成就树——`Goblin Bane` 是 `First Blood` 的子节点）以及 **T**（主题）。
把鼠标悬停在地图上并点击地板格，观看 BFS 自动寻路。

### 无界面验证整个流程

把每个动作写一行放进文本文件（`#` 注释和空行会被忽略）。下面的序列正是上面
交互式会话所做的事：

```text
# emberwatch.replay - New Game, talk, accept, win the goblin fight, ending.
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
confirm
```

```powershell
.\build\glyphforge.exe emberwatch.zip --replay emberwatch.replay --seed 5 --frames
```

最后一行是 JSON 快照。重要字段如下：

```json
{"state":"ending", ...,
 "last_battle_rounds":2,
 "last_battle_result":"win",
 "ending":"The cellar is quiet.\n\nNow pack a scenario of your own:\n  glyphforge --pack <source-dir>",
 "inventory":{"oak_sword":1,"potion":3},
 "progression":{"class":"knight","skill_points":0,"learned_skills":["smite"],
                "equipment":{"weapon":"oak_sword"}},
 "profile":{"battles_won":1,"achievements":["first_blood","goblin_bane"], ...}}
```

`--frames` 会在每个动作前后打印渲染出的 100×30 画面，这是不打开终端就能看到
真实布局、对话文本和战斗日志的最快方式。如果不想让回放碰你的真实存档/档案，
请使用临时的 `--saves DIR`。快照字段列表见
[`troubleshooting.zh-CN.md`](troubleshooting.zh-CN.md#使用回放和帧调试)。

## 6. 接下来做什么

你现在已经掌握了完整闭环：**编辑源目录 → `--pack` → `--check` → 游玩 →
`--replay`**。自然的下一个步骤：

1. [scenario-format.zh-CN.md](scenario-format.zh-CN.md) —— 每个清单和地图字段、
   ZIP 约定、职业/技能/物品/敌人/遭遇/UI、权限、存档。
2. [script-reference.zh-CN.md](script-reference.zh-CN.md) —— 每条 GFS 命令、
   表达式、变量和错误。
3. [combat.zh-CN.md](combat.zh-CN.md) —— 战术战斗模型、AI 规则和操作。
4. [progression.zh-CN.md](progression.zh-CN.md) —— 职业、属性推导、技能树、成就
   和档案统计。
5. [inventory.zh-CN.md](inventory.zh-CN.md) —— 装备槽和物品使用。
6. [customization.zh-CN.md](customization.zh-CN.md) —— 调色板角色和 UI 选项。
7. [cookbook.zh-CN.md](cookbook.zh-CN.md) —— 从示例中整理出的更大、可用的配方。
8. [security.zh-CN.md](security.zh-CN.md) —— 在给剧本添加 `exec`、`read_file`
   或 `write_file` 之前，以及在游玩别人的剧本之前阅读。
9. [studio.zh-CN.md](studio.zh-CN.md) —— 用软件内编辑器而不是文本编辑器来创作
   同样的剧本。

两个有用的习惯：

* 每次编辑后都运行 `--check`（或 Studio 的 F3）；它会编译包中**每一个**脚本，
  而不只是可达的脚本。
* 把示例源目录（`games/emberfall/`、`games/tutorial/`）打开作为参考——它们
  很小、有注释且符合惯用写法。

## 验证说明

本页完整的 `emberwatch` 包已用 `glyphforge --pack` 打包、被 `glyphforge --check`
以上面的摘要接受，并用 10 个动作的回放文件跑到所示的 `ending` 状态
（`battle.result` 为 `win`，2 个回合，两个成就均解锁）。上面的画面是真实的
`--replay --frames` 输出，不是模拟图。
