# Studio：内置剧本编辑器（GlyphForge 1.1）

GlyphForge 1.1 包含 **Studio** —— 一个终端 UI，无需离开应用、也无需 Python，
即可创建和编辑剧本源目录。它编辑普通源目录（`game.json`、`maps/*.json`、
`scripts/*.gfs`，可选 `music/`），用真正的引擎加载器和脚本编译器校验，
用内置 C++ ZIP 写入器打包，并能启动试玩。

本页记录 `src/game/studio.hpp` / `src/game/studio.cpp` 中实现、由 `src/app.cpp`
托管的 Studio。相关页面：[scenario-format.zh-CN.md](scenario-format.zh-CN.md)
介绍所编辑的数据，[packaging.zh-CN.md](packaging.zh-CN.md) 介绍
`--pack`/安装器，[script-reference.zh-CN.md](script-reference.zh-CN.md) 介绍脚本语言。

## 1. 启动

* `glyphforge --studio` —— 直接进入 Studio。
* 在交互式剧本选择器中按 **N** —— 打开 Studio（未找到剧本时也会提供此选项）。
* Studio 退出后回到选择器；除非使用试玩，游戏本身不会启动。

Studio 是全屏 TUI。它至少需要 **80×24** 个终端单元格；小于该尺寸时会显示
「放大终端」的提示（F10、Q 或 Esc 仍可退出）。所有对话框和表单都支持键盘操作；
鼠标点击作为快捷方式受支持（§4）。

Studio 默认在**当前工作目录**下的 `games/` 工作（与选择器扫描的 `games/` 相同），
因此打包后的剧本会立即出现在选择器中。（引擎使用当前工作目录，而不是可执行文件
所在目录。）

## 2. 界面

```text
Project list
└─ Overview ── Manifest form
   ├─ Maps ───── Map list ── Map editor ── entity forms
   ├─ Scripts ── Script list ── Script editor
   ├─ Data editors ── Data list ── Entry list ── entry forms
   ├─ Validate / Pack / Playtest (modal result)
   ├─ Save all
   └─ Close project
```

页眉/页脚显示当前界面、项目 id、状态/提示行以及该界面的按键提示。模态框
（单行文本输入、选项列表、可滚动的错误/帮助）浮在最上层并捕获所有输入。

### 2.1 全局按键

这些按键在每个界面都有效（模态框内除外）：

| 按键 | 操作 |
| --- | --- |
| `F1` | 帮助（可滚动的按键参考） |
| `F2` | 保存**所有**已修改文件（清单、地图、脚本） |
| `F3` | 校验（在内存中打包、加载、编译 → 结果模态框） |
| `F4` | 先校验，再打包到 `<games>/<id>.zip` |
| `F5` | 先校验，再请求试玩一个临时包 |
| `F6` | 地图列表（在表单/地图/脚本编辑器中时被阻止） |
| `F7` | 脚本列表（同样限制） |
| `F8` | 数据编辑器列表（同样限制） |
| `F10` | 退出 Studio（项目有未保存更改时会询问是否保存） |

`Esc` 是通用的「返回/取消」；在项目列表上按 `Q`/`Esc` 退出 Studio。
列表界面支持上/下、PageUp/PageDown（5 行）、Home/End 和 Enter。

### 2.2 项目列表

Studio 扫描 `games/` 中**包含 `game.json` 的子目录**（跳过隐藏目录），并把它们
列为 `id — title`（`game.json` 无法解析时显示警告）。

| 按键 | 操作 |
| --- | --- |
| 上/下、PageUp/PageDown、Home/End | 选择 |
| Enter | 打开所选项目（概览） |
| `N` | 新建项目 |
| `R` | 重新扫描 games 目录 |
| `Q` / `Esc` | 退出 Studio |

**新建项目**会先要求项目 id（slug：`a-z`、`0-9`、`_`、`-`，1–64 个字符），
再要求标题，并拒绝复用已存在的目录。它创建并打开：

```text
games/<id>/game.json       深色主题，起点地图 start (2,2)，Wanderer
                            携带 potion ×2，权限关闭
games/<id>/maps/start.json  16×10 房间，含墙和一个 Guide NPC
games/<id>/scripts/intro.gfs  两行 `say` 和一个 `notify` 提示
```

模板可通过校验；按 `F3` 确认，然后开始编辑。

### 2.3 概览

项目主页是一个菜单：

1. 清单（表单编辑器）
2. 地图
3. 脚本
4. 数据编辑器（物品/敌人/职业/技能/成就/角色/遭遇）
5. 校验
6. 打包
7. 试玩
8. 保存全部
9. 关闭项目

上/下/PageUp/PageDown/Home/End 选择，Enter 激活，`Esc` 关闭项目
（会提示未保存的更改）。

### 2.4 清单表单

清单编辑器是一个表单，字段如下（按标题分组）：

| 分组 | 字段 |
| --- | --- |
| 元数据 | `title`、`subtitle`、`author`、`version`、`description`、`credits`、内容 `language`、`theme`（枚举） |
| 起始位置 | `start.map`、`start.x`、`start.y`、`start.facing`（枚举） |
| 玩家 | `player.name`、`player.glyph`、`player.level`、`player.hp`、`player.mp`、`player.atk`、`player.def`、`player.gold`、`player.xp`、`player.speed`、`player.class`、`player.skill_points`、`player.skills`（逗号列表） |
| 权限 | `permissions.exec`（布尔）、`permissions.files`（枚举 none/read/write） |

表单按键：上/下在字段间移动（跳过标题），PageUp/PageDown ±8，Home/End 跳到
首/尾；Enter 或 Space 编辑选中字段；Esc 返回概览。

编辑行为：

* **文本字段**打开单行编辑器：输入，Backspace/Delete，左/右/Home/End 移动光标，
  Enter 确认，Esc 取消（最多 320 个码点；首尾空白会被去除）。
* **整数字段**接受带符号整数；值会被限制到该字段的合法范围（与校验器相同的
  范围）。非整数会被拒绝并弹出提示。
* **布尔字段**按 Enter 切换。
* **枚举字段**打开选项列表（上/下/Home/End，Enter 确认，Esc 取消）。
* **逗号列表**（玩家技能、物品技能、职业技能、前置条件、遭遇中的敌人/盟友/
  地形）以逗号分隔输入；条目两侧空白会被去除，空条目被丢弃。

### 2.5 数据编辑器

共七个类别：**物品、敌人、职业、技能、成就、角色、遭遇**。选择一个类别会列出其
条目（id 与名称）；`Enter` 打开条目表单，`A` 添加一个合法的默认条目
（`new_item_1`、`new_enemy_1`……），`D` 在确认后删除选中条目，`Esc` 返回。

各类别的条目表单字段：

| 类别 | 字段 |
| --- | --- |
| 物品 | id、name、glyph、color、description、kind（heal/mana/key/weapon/armor/accessory）、amount、price、加成 HP/MP/ATK/DEF/SPD、赋予技能（逗号列表） |
| 敌人 | id、name、glyph、color、hp、mp、atk、def、speed、move、range、xp、gold、skills（逗号列表） |
| 职业 | id、name、glyph、color、description、加成 HP/MP/ATK/DEF/SPD、成长 HP/MP/ATK/DEF/SPD、move、range、初始技能（逗号列表） |
| 技能 | id、name、glyph、color、description、kind、target、shape、range、area、power、MP、cooldown、需要等级、技能点消耗、前置条件（逗号列表）、加成 HP/MP/ATK/DEF/SPD |
| 成就 | id、name、glyph、color、description、父成就 id（空 = 根）、hidden |
| 角色 | id、name、glyph、color、职业 id、description、level、hp、mp、atk、def、speed、skills（逗号列表） |
| 遭遇 | id、name、音乐轨、敌人（逗号分隔的 id）、额外盟友（逗号分隔的角色 id）、可逃跑、脱战距离、地形行（逗号分隔的 `#`/`.` 字符串列表） |

默认值是内部一致的骨架，但交叉引用（技能 id、职业 id、物品 id、音乐名）只会由
`F3` 检查——打包前请运行校验。

### 2.6 地图与地图编辑器

**地图列表**（`F6`）显示 `maps/*.json`。`Enter` 打开地图编辑器，`A` 新建地图
（提示输入 slug id，创建带默认图例和地块的模板 JSON 并打开），`D` 删除地图文件
（需确认），`Esc` 返回概览。

**地图编辑器**是覆盖地图地块的绘制工具，侧边面板包含图例调色板和工具：

| 按键 | 操作 |
| --- | --- |
| 方向键 | 移动地图光标 |
| Home/End | 首/末列 |
| PageUp/PageDown | 首/末行 |
| `1`–`5` | 选择工具：1 绘制、2 起点、3 NPC、4 触发器、5 出口 |
| `Tab` | 下一个工具 |
| Space / Enter | 在光标处应用当前工具 |
| `P` | 从地图图例中选择绘制地块（调色板对话框） |
| `]` / `[` | 向前/向后循环绘制地块 |
| Delete / Backspace | 删除光标下的 NPC/触发器/出口（工具 3–5） |
| `S` | 保存地图文件 |
| `Esc` | 返回地图列表（会提示未保存的更改） |

工具行为：

* **绘制**把当前选中的图例字符写入地块网格（状态行显示调色板地块）；绘制相同
  地块是空操作。
* **起点**把清单起点设为本地图上的光标格（`start.map/x/y`）；记得保存清单。
* **NPC / 触发器 / 出口** —— 若光标格已存在该类实体，则打开它的表单；否则在
  该处新增实体并打开其表单。新 NPC 获得唯一的 `npc_N` id 和空脚本；新触发器
  获得 `trigger_N` id 和第一个已存在的脚本路径（如果有）；新出口预填一个目标
  地图（若有多张地图）及其第一个可行走格。

实体表单（也可从地图编辑器进入）编辑常见的地图 JSON 字段：

| 类型 | 字段 |
| --- | --- |
| NPC | id、name、glyph、color、x、y、facing、solid、脚本路径 |
| 触发器 | id、x、y、mode（enter/interact）、once、脚本路径 |
| 出口 | x、y、目标地图、目标 x/y、facing |

用 `S`（地图）和 `F2`（全部）保存。离开编辑器时，未保存的地图更改会提示
保存/放弃/取消。

### 2.7 脚本与脚本编辑器

**脚本列表**（`F7`）按文件名列出 `scripts/*.gfs`。`Enter` 打开脚本，`A` 新建
脚本（提示输入 slug；写入两行模板：一行注释头和一行 `say`），`D` 确认后删除
文件，`Esc` 返回。

**脚本编辑器**显示文件各行，带行光标和滚动：

| 按键 | 操作 |
| --- | --- |
| 上/下 | 移动行光标 |
| PageUp/PageDown | 移动 10 行 |
| Home/End | 首/末行 |
| Enter | 编辑当前行（单行编辑器） |
| `I` | 在光标后插入新行 |
| `D` | 删除当前行（需确认） |
| `S` | 保存脚本文件 |
| `Esc` | 返回脚本列表（会提示未保存的更改） |

编辑或插入一行都会打开单行编辑器（输入、Backspace、左/右/Home/End、Enter
确认、Esc 取消）。Studio 编辑时不会解析脚本：缩进、注释和 GFS 结构在这里只是
文本；请用 `F3` 编译。

### 2.8 校验、打包与试玩

| 操作 | 按键 | 发生什么 |
| --- | --- | --- |
| 校验 | `F3` | Studio 把内存中的清单/地图/脚本写入内存 ZIP，用引擎 `Package::load_bytes` 加载，编译每个脚本，并显示可滚动结果（`Validation OK: N map(s), M script(s), ...` 或引擎的完整错误报告）。不向磁盘写入任何内容。 |
| 打包 | `F4` | 先校验；成功后用确定性 C++ ZIP 写入器写出 `<games 目录>/<清单 id>.zip`，并显示路径和字节大小。 |
| 试玩 | `F5` | 先校验；成功后写出临时包（`<temp>/glyphforge-studio/<id>.zip`），然后请求宿主在正常游戏会话中运行它。Studio 保留其状态，试玩结束后返回。 |

由于校验/打包/试玩都包含**内存中的修改**，你无需按 `F2` 也能测试；但在离开或
手工编辑文件之前请保存（`F2`/`S`）。

### 2.9 未保存的更改

Studio 跟踪清单、任何地图或任何脚本是否有未保存的编辑：

* 退出 Studio（`F10`、`Q`、项目列表上的 `Esc`）会询问
  **保存并退出 / 放弃并退出 / 取消**；
* 关闭项目（概览上的 Esc）会询问
  **保存并关闭 / 放弃并关闭 / 取消**；
* 带着该文件的未保存更改离开地图编辑器或脚本编辑器时，会询问
  **保存 / 放弃 / 取消**。

选择取消会回到编辑器；保存错误会显示在模态框中，而不是丢失数据。

## 3. Studio 写入的内容

Studio **只编辑源目录** —— 与你可以手工编辑的文件相同：

```text
games/<project>/
  game.json
  maps/<id>.json
  scripts/<name>.gfs
  music/<name>.wav       （Studio 从不修改音乐文件）
```

* 保存使用 2 空格缩进 JSON（`game.json` 和地图），脚本使用纯 UTF-8 文本。
* 打包（`F4`）把 ZIP 写到其他游戏旁边，而不是写进项目内。
* 试玩在系统临时目录下写一份一次性副本。
* 没有数据库，也没有隐藏的项目文件：删除目录即可把项目从 Studio 列表中移除。

## 4. 鼠标支持

鼠标是可选的；键盘可以完成所有操作。当终端发送鼠标事件时，Studio 接受
（从 0 开始的终端坐标）：

* **页脚按键提示** —— 点击触发对应的 F 键/字母操作；
* **列表行** —— 点击选中；点击已选中的行则激活它（打开）；
* **地图格** —— 点击选中该格；点击已选中的格则应用当前工具（绘制/起点/新增或
  编辑实体）；
* **调色板与工具行** —— 点击选择绘制地块或地图工具；
* **表单行** —— 点击选中字段；点击已选中的行则编辑它；
* **脚本行** —— 点击选中一行；
* **模态选项行** —— 点击选中；点击已选中的选项则确认。

鼠标滚轮等同于上/下。仅悬停不做任何事；没有拖放。文本输入模态框仅支持键盘。

## 5. 验证项目

推荐工作流：

1. `F3` —— 修复所有校验错误（错误会指出文件和字段）。
2. `F2` —— 保存全部。
3. `F5` —— 在游戏会话中试玩实际包；检查对话、战斗、菜单、操作。
4. `F4` —— 打包；`.zip` 会出现在 `games/` 和剧本选择器中。
5. 可选：在终端中运行 `glyphforge --check games/<id>.zip`，在 Studio 之外做
   同样的校验。

## 6. 已验证行为

一个无头宿主测试程序完全按真实应用的方式驱动 Studio API
（`src/game/studio.hpp` 中的 `Studio`）并确认：

* 项目列表可绘制（60×20 时显示「终端过小」提示）；
* 创建 `games/probe_studio` 写出了 `game.json`、`maps/start.json`、
  `scripts/intro.gfs` 并打开概览；
* 通过表单编辑清单标题并按 `F2` 后，`game.json` 发生变化；
* 用 `]`（调色板循环）+ Space 绘制地图地块并保存后，`maps/start.json` 发生变化；
* 编辑脚本行并保存后，`scripts/intro.gfs` 发生变化；
* 通过数据编辑器添加物品并保存后，条目被加入 `game.json`；
* `F3` 报告 `Validation OK: 1 map(s), 1 script(s), ...`；
* `F4` 写出 `games/probe_studio.zip` 并报告其大小；
* `F5` 在临时目录下生成试玩包并请求 `PlayPackage` 结果；
* 带着未保存的地图退出时显示未保存更改提示，选择放弃后退出 Studio。

Studio UI 本身（绘制、鼠标命中测试）只在交互式终端中运行；它完全由键盘驱动，
并通过相同的公共 API 得到了验证。

## 7. 与手工编辑 JSON 相比的限制

Studio 覆盖了常见的创作循环，但它不是原始 JSON 编辑器。以下内容仍需要文本
编辑器（否则 `F3` 会直接指出问题）：

* **没有表单的清单字段**：`player.items`（初始背包）、`player.equipment`
  （初始装备）、`party`（初始队伍角色）、`music`（音乐名 → WAV 路径表），以及
  整个 `ui` 块（调色板、边框、地图边框、对话框位置、HUD 开关、光标字符、
  标题艺术字），另外还有不重命名目录而修改清单 `id`。
* **没有表单的敌人字段**：`ai`（AI 规则）与 `drops`（掉落表）。
* **没有表单的地图字段**：地图 `name`、`music`、`on_enter`、图例本身（字符、
  名称、`solid`、`fg`/`bg` 颜色）以及地图尺寸 —— Studio 可以用已有图例地块
  绘制，但不能增删/改色图例条目，也不能调整地图大小（新地图使用固定模板尺寸）。
* **输入时没有原始 JSON / 脚本语法检查**；`F3` 只校验整个包。
* **没有撤销/重做**，条目或地图之间不能复制/粘贴，没有多文件搜索，没有素材/
  音乐导入，不能重命名项目，也没有类级别的引用视图。
* **没有本地化创作**：引擎 UI 字符串来自 `lang/` 文件
  （[localization.zh-CN.md](localization.zh-CN.md)）；剧本内容按原样撰写。
* **试玩是委托的**：Studio 自身从不执行剧本脚本；由宿主游戏会话执行（并应用
  通常的权限/同意规则）。
* 1.1 的 UI 标签是英语（它们正被逐步接入运行时翻译系统）；上述按键/操作是
  稳定的。
