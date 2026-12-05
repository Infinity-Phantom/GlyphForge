# 操作、界面与终端要求

GlyphForge 以键盘为主，并支持鼠标感知。每个界面都是终端字符格组成的网格；剧本
可以用调色板为其上色，但引擎始终不离开终端。1.1 新增 `E`（背包）、`K`（技能）、
`Y`（成就）、鼠标探索、软件内 Studio 和运行时语言切换。

> 1.0 曾用 `K`/`J`/`H`/`L` 作为 vim 风格的移动别名。在 1.1 中 `K` 是技能树；
> 移动**只**使用方向键或 `WASD`。

## 终端要求

* 一个真实的**交互式终端**。交互游玩会调用平台控制台 API；如果 stdin/stdout
  被重定向，它会拒绝启动并打印：

  ```text
  error: GlyphForge needs an interactive terminal: stdin/stdout are not consoles
  GlyphForge needs an interactive terminal. Use --check, --replay or --pack for headless runs.
  ```

  无界面命令（`--check`、`--pack`、`--replay`、`--frames`）在重定向时正常工作。
* **尺寸**：游玩至少需要 **64×20** 个字符格；Studio 需要 **80×24**；布局按约
  **100×30** 设计，在该尺寸下效果最好。调整窗口大小的事件会被实时处理；低于
  设计尺寸时内容会被裁剪而不是崩溃。`--frames` 始终渲染固定的 100×30 画布。
* 在 Windows 上，需要支持 ANSI/VT 的控制台（Windows 10+、Windows Terminal、
  conhost）。引擎会切换到备用屏幕、隐藏光标、设置窗口图标/标题
  （`GlyphForge 1.1.1`），并在退出时恢复控制台。
* 在 POSIX 上，需要 UTF-8 终端。背景音乐需要在 `PATH` 中有 `ffplay`、`mpv`、
  `aplay` 或 `paplay`；没有时游戏静默运行（不算错误）。
* **颜色**：当剧本定义调色板时使用真彩色（24 位）。不支持真彩色的终端仍会
  渲染布局；没有调色板的剧本使用纯黑白的 `dark`/`light` 主题。

## 通用按键

| 动作 | 按键 |
| --- | --- |
| 移动 / 菜单光标向上 | `Up`、`W` |
| 移动 / 菜单光标向下 | `Down`、`S` |
| 移动 / 菜单光标向左 | `Left`、`A` |
| 移动 / 菜单光标向右 | `Right`、`D` |
| 确认 / 交互 / 推进 | `Enter`、`Space` |
| 菜单 / 暂停 / 返回 / 跳过 | `Esc` |
| 背包 | `E` |
| 技能树 | `K` |
| 成就树 | `Y` |
| 切换深色/浅色主题 | `T` |
| 向上 / 向下滚动 | `PageUp` / `PageDown` |

按键字母不区分大小写。其他可打印按键会被忽略。菜单按各界面所述进行滚动、翻页
和循环。

## 鼠标

* 在引擎交互式运行的任何地方都可用；无需额外设置。
* **探索**：悬停地图会高亮光标下的地块；**左键点击**会启动到该地块的 BFS 自动
  行走（玩家每计时器 tick 走一步）。点击墙壁/NPC/地图外区域会显示“No path”
  气泡提示。按任意键取消自动行走。
* **战斗**：网格在你方的移动阶段和目标选择阶段接受鼠标输入。移动鼠标会移动
  目标光标；**左键点击**把光标设到点击的格并立即确认（若该格可达则走过去，
  在目标选择阶段则结算目标）。
* **Studio**：除按键外，还可以点击页脚按键、列表行、地图格、调色板行和工具行。
* 菜单、对话和对话选项仍然只支持键盘。
* 鼠标输入无法用 `--replay` 回放（动作文件只包含键盘动作）。

## 剧本选择器

在**不带**包路径启动引擎时显示。扫描当前工作目录和 `./games/` 下的 `*.zip`
文件，并排序。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 移动选择（循环） |
| `Enter` / `Space` | 加载选中的包 |
| `L` | 循环切换 UI 语言（写入 `saves/config.json`） |
| `N` | 打开 Studio |
| `R` | 重新扫描目录 |
| `Q` / `Esc` | 退出引擎 |

页脚显示
`Enter load   Up/Down select   L language   N studio   R rescan   Q quit`。
如果没有包，选择器会说明如何用 `--studio` 或 `glyphforge --pack` 创建。命令行
给出的包会跳过选择器；如果加载失败，错误界面会说明原因并返回选择器。

## 标题界面

加载包之后以及离开或完成游戏后显示。它显示引擎名称、剧本标题/副标题、
`title_art`（如果清单定义了它，否则用默认标志）以及以下菜单：

```text
▸ New Game
  Continue  (no saves)
  Load Game
  Scenario Info
  Change Scenario
  Quit
```

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 移动选择 |
| `Enter` / `Space` | 激活选中项 |
| `T` | 切换主题 |
| `Esc` | 离开游戏并返回剧本选择器 |

* **New Game** 开始剧本。如果清单定义了两个或更多职业，会先显示职业选择界面；
  零个或一个职业时游戏立即开始（没有职业时使用内置的“Wanderer”职业）。
* **Continue** 只在存在存档时可用；它加载最近的槽位（`meta.json` 记住它，
  找不到时回退到存在的最高槽位）。
* **Load Game**、**Scenario Info**、**Change Scenario** 和 **Quit** 按名称
  所述工作。标题音乐（`title` 曲目，若定义）在此播放。
* 页脚显示主题和 `language: <code>`。

## 职业选择

只在剧本定义了**两个或更多**职业时由 New Game 显示。零个或一个职业的剧本会
立即开始（有一个职业时使用该职业；没有时使用内置的“Wanderer”默认值）。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择职业 |
| `Enter` / `Space` | 以高亮职业开始游戏 |
| `Esc` | 返回标题界面 |

面板显示每个职业的 1 级派生属性、相对基础玩家的加成、每级成长、移动/射程和
初始技能。

## 确认界面（危险剧本）

只在包声明了危险权限、且既没有传 `--trust` 也没有传 `--deny-dangerous` 时显示。
它列出请求的权限和作者，警告该剧本可以以你的用户权限行动，并提供：

```text
 ▸ Allow dangerous actions for this session (unsafe)
   Deny dangerous actions and play sandboxed (recommended)
```

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 在 Allow 和 Deny 之间切换 |
| `Enter` / `Space` | 确认选中项 |
| `Esc` | 立即拒绝（沙箱化） |

**默认选中 Deny**。决定仅对本次运行有效。后果见
[security.zh-CN.md](security.zh-CN.md)。

## 探索

默认游戏界面：页眉栏（剧本 · 地图 · 位置，启用时还有 HUD）、地图视口，以及
显示朝向/位置和操作提示的页脚栏（两者可分别通过 `ui.show_hud` /
`ui.show_hints` 配置；`ui.show_playtime` 控制游玩时长段）。

| 按键 | 效果 |
| --- | --- |
| `Up`/`Down`/`Left`/`Right` 或 `WASD` | 转向并走一格；实心地块、实心 NPC 和地图边界会阻挡移动 |
| `Enter` / `Space` | 交互：与你面对（或站在上面）的 NPC 交谈，或触发你脚下的 `interact` 触发器 |
| `E` | 打开背包/装备界面（脚本活动期间忽略） |
| `K` | 打开技能树（脚本活动期间忽略） |
| `Y` | 打开成就界面（脚本活动期间忽略） |
| `Esc` | 打开暂停菜单（脚本活动期间忽略） |
| `T` | 切换主题 |
| 鼠标 | 悬停高亮地块；左键点击自动走过去 |

走到出口上会立即移动到目标地图。走到 `enter` 触发器上会立即运行其脚本。脚本
会暂停探索，直到结束或让出给对话、选项、等待、战斗或命令输出面板。气泡提示
会在左上角显示几秒。

## 对话

| 按键 | 效果 |
| --- | --- |
| `Enter` / `Space` | 第一次按下显示整行（跳过打字机效果），第二次按下推进 |

对话框打开时其他所有键都会被忽略。说话者以高亮显示；脚本文本中的 `\n` 开始
新的自动换行。对话框根据 `ui.dialogue_position` 位于底部或顶部。

## 选项菜单

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 在 1–4 个选项间移动（循环） |
| `Enter` / `Space` | 选择高亮选项 |

选项期间 `Esc` 会被忽略——选项无法取消，因为剧本脚本期望一个决定。

## 暂停菜单

探索中（没有活动脚本时）按 `Esc`。菜单为：

```text
▸ Resume
  Inventory
  Skills
  Achievements
  Statistics
  Status
  Save
  Load
  Toggle Theme
  Language
  Scenario Info
  Quit to Title
```

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 移动选择 |
| `Enter` / `Space` | 激活 |
| `Esc` | 恢复探索 |
| `E` / `K` / `Y` | 直接跳到 Inventory / Skills / Achievements |

* **Statistics** 显示持久化档案：总游玩时长、周目数、步数、战斗胜/负/逃、
  物品使用、死亡、成就，以及本次会话的游玩时长和步数。
* **Language** 循环切换 `lang/` 中找到的语言（当前语言在游戏关闭时持久化到
  `saves/config.json`）。没有其他语言文件时显示
  "No other language files found in lang/."
* **Quit to Title** 保存档案（不是游戏）并返回标题界面。如果想保留进度，请先
  **Save**。

## 背包与装备（`E`）

在探索中或从暂停菜单按 `E` 显示。左列列出持有的物品及数量和类型（`Heal`、
`Mana`、`Key`、`Weapon`、`Armor`、`Accessory`）；装备槽会标记出来。右列显示
选中物品的描述、价格和装备摘要（武器/护甲/饰品）及派生属性。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择物品 |
| `Enter` / `Space` | 使用消耗品（`heal`/`mana`），或装备/卸下装备 |
| `Esc` | 返回 |

* 使用 `heal`/`mana` 物品会恢复其 `amount`，上限为最大值，并消耗一个；`key`
  物品无法使用（"That item cannot be used."）。
* 装备物品会把它放入对应槽位（替换原有物品）并重新计算派生属性；卸下则把它
  放回背包。
* 提供技能的装备会在技能树中显示 "Granted by equipment"。

## 状态（暂停菜单中的 `Status`）

显示名称、职业、等级与 XP、HP/MP 条、攻击、防御、速度/移动/射程、金币、游玩
时长、已会技能数、技能点、队伍成员和装备槽。`Esc` 返回。

## 统计（暂停菜单中的 `Statistics`）

显示按剧本的玩家档案（跨周目持久化）以及本次会话的游玩时长/步数。`Esc` 返回。

## 技能（`K`）

技能树列出剧本定义的每个技能及其已学/可学/锁定状态（`[x]` 已学、`[+]` 可学、
`[ ]` 锁定/由装备提供）、前置条件、等级和技能点花费，以及选中技能的详情。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择技能 |
| `Enter` / `Space` | 学习选中技能（花费技能点） |
| `PageUp` / `PageDown` | 跳五行 |
| `Esc` | 返回 |

如果技能已学会、父技能未学会、玩家等级过低或技能点不足，学习失败并显示气泡
提示。页眉显示剩余技能点；页脚显示
`Enter learn   Up/Down select   PgUp/PgDn jump   Esc back`。

## 成就（`Y`）

成就树列出每个非隐藏成就（隐藏成就在解锁后出现），显示父节点前置和解锁状态。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择成就 |
| `PageUp` / `PageDown` | 跳五行 |
| `Esc` | 返回 |

页眉显示 `unlocked / total`。成就由 `achievement <id>` 脚本命令解锁，并保存在
剧本档案中，因此能在 `New Game` 和存档/读档后保留。

## 存档菜单

从暂停菜单 → **Save** 进入。列出三个槽位，含位置、等级、游玩时长和时间戳；
空槽位标记为 `Slot N  -- empty --`。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择槽位 |
| `Enter` / `Space` | 保存到槽位（覆盖时不确认） |
| `Esc` | 返回 |

只能在探索中保存；如果脚本、对话、选项、等待、战斗或命令输出处于活动状态，
引擎会以 `You cannot save right now.` 拒绝。存档以原子方式写入
`saves/<game-id>/slotN.json`；`meta.json` 记录供 **Continue** 使用的最新槽位。
存档文件包含 flag、属性、背包、成长信息（职业/技能/技能点/装备）、队伍以及
已触发过的触发器和档案。见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)。

## 读档菜单

可从标题界面（**Load Game**）和暂停菜单（**Load**）进入。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择槽位 |
| `Enter` / `Space` | 加载槽位 |
| `Esc` | 返回来处 |

成功读档会回到存档时所在的地图和位置的探索状态。从暂停菜单读档不会返回标题。
无效/外来存档会被拒绝并显示气泡提示（`Load failed: ...`），游戏继续。

## 剧本信息

可从标题界面和暂停菜单进入。可滚动的页面显示剧本标题/副标题、id、版本、作者、
包名、剧本语言、引擎版本、主题（以及剧本默认值）、危险权限摘要、UI 自定义摘要
（边框、地图边框、对话框位置、HUD/提示/游玩时长、光标字符、标题艺术字行数、
调色板角色数量）、描述、操作提醒、安全警告和致谢。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 滚动一行 |
| `PageUp` / `PageDown` | 滚动八行 |
| `Esc` | 返回 |

## 战斗

战斗由 `battle` 脚本命令启动（`battle <enemy-or-encounter>`）。界面显示网格、
状态面板（带编号的行动顺序、当前单位用方括号标记、队伍和敌人的 HP/MP）、日志
面板以及阶段/动作面板。
每个玩家控制的单位都先有移动阶段再有动作阶段；敌方单位在短暂延迟后自动行动。

### 移动阶段

| 按键 | 效果 |
| --- | --- |
| 方向键 / `WASD` | 移动光标；可达格会高亮 |
| `Enter` / `Space` | 移动到光标格（若可达），然后打开动作菜单；在自己所在的格上则跳过移动并打开菜单 |
| `Esc` | 跳过移动并打开动作菜单 |
| 鼠标 | 点击格子把光标移到那里；再次点击确认 |

如果光标格不可达，会记录 "Cannot reach that cell." 并继续该阶段。面板中的
`battle.hint.move` 显示
`Arrows: move cursor  Enter: move here  Esc: skip`。

### 动作菜单

```text
[ Attack ]  Skills   Items   Defend   Leave
```

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择 Attack / Skills / Items / Defend / Leave（循环） |
| `Enter` / `Space` | 确认选中动作 |
| `Esc` | 返回移动阶段；若尚未执行动作，则撤销本次移动 |

* **Attack** 进入基础攻击的目标选择（射程来自单位的职业或敌人 `range`）。若射程
  内没有存活敌人，则留在动作菜单并记录 “No target in range.”，你可以改选其他
  动作，或按 Esc 撤销尚未执行的移动。
* **Skills** 列出该单位的主动技能及其 `MP` 消耗和剩余冷却。对自身目标的技能按
  Enter 立即结算；其他目标进入目标选择。MP/冷却不足的技能会记录一条消息并留在
  菜单中。被动技能不可选择。
* **Items** 列出队伍背包中可用的 `heal`/`mana` 消耗品；使用一个会消耗它并结束
  回合。关键物品不可使用。
* **Defend** 把该单位下次行动前受到的伤害减半，并结束回合。
* **Leave** 尝试逃跑：如果最近的存活敌人距离至少为 `escape_distance` 则自动
  成功，否则有 50% 概率。失败的尝试会结束回合。`can_flee: false` 的遭遇始终
  拒绝。

### 技能与目标选择

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` / `Left` / `Right` | 移动目标光标（受射程限制的格会高亮；显示 AoE 预览） |
| `Enter` / `Space` | 确认目标并结算动作 |
| `Esc` | 取消（返回技能列表，Attack 则返回动作菜单） |
| 鼠标 | 点击移动目标光标，再次点击确认 |

目标面板显示当前光标格、AoE 预览中的范围格数量，以及页脚
`Arrows: choose target  Enter: confirm  Esc: cancel`。

### 敌方回合与结算界面

敌方单位自动行动；它们做决定时面板显示 "<name> is acting..."。如果某个动作后
或回合结束时，每个存活队员与所有存活敌人的距离都大于 `escape_distance`，战斗
会以 `result = "flee"` 脱战。一方全灭后战斗结束，显示 `Victory!`、`Defeat...`
或 `Escaped!`，并附回合与伤害摘要
（`Rounds: N  Damage dealt: N  Damage taken: N`）；按 Enter 关闭并恢复脚本。

战斗机制（先攻、射程、AI 规则、伤害公式）记录在
[combat.zh-CN.md](combat.zh-CN.md)。

## 命令输出面板

由危险命令 `exec` 打开，无论它运行了还是被阻止。显示命令、其退出码（或
`blocked by scenario permissions`）以及捕获的输出。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 滚动一行 |
| `PageUp` / `PageDown` | 滚动八行 |
| `Enter` / `Esc` / `Space` | 关闭面板并恢复脚本 |

面板打开期间脚本暂停，因此关闭后可以检查 `exec.exit`。

## 结局界面

由 `end_game` 命令进入。显示结局消息和 `Thanks for playing <title>.`。

| 按键 | 效果 |
| --- | --- |
| `Enter` / `Space` | 返回标题界面 |
| `Esc` | 返回标题界面 |

返回标题后，标题音乐重新开始（若定义）。完成剧本不会自动存档；存档槽保持不变，
而档案（游玩时长、统计、成就）会更新。

## Studio 软件内剧本编辑器

用 `glyphforge --studio` 或在剧本选择器按 `N` 打开。Studio 是一个自包含的 TUI，
编辑当前工作目录下 `games/` 文件夹中的剧本源目录（目录包含 `game.json` 即为
项目）。它至少需要 80×24 个字符格；低于此尺寸会显示 "terminal too small" 提示
（只有 `F10`/`Q`/`Esc` 有效）。

### 全局按键（所有界面）

| 按键 | 效果 |
| --- | --- |
| `F1` | Studio 帮助浮层 |
| `F2` | 保存整个项目（清单、地图、脚本） |
| `F3` | 校验：在内存中打包、加载包、编译所有脚本 |
| `F4` | 校验并打包到 `games/<id>.zip` |
| `F5` | 校验并请求试玩（构建临时包，宿主运行它，然后返回 Studio） |
| `F6` | 地图列表（在编辑表单/地图/脚本时不可用） |
| `F7` | 脚本列表 |
| `F8` | 数据编辑器（物品、敌人、职业、技能、角色、成就、遭遇） |
| `F10` | 退出 Studio（有未保存改动时询问保存/放弃/取消） |
| `Esc` | 返回 / 关闭模态框 / 离开当前编辑器 |

### 项目列表

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down` | 选择项目 |
| `Enter` | 打开它 |
| `N` | 新建项目（先输入 slug id，再输入标题；创建 `game.json`、一张地图和一个开场脚本） |
| `R` | 重新扫描 `games/` |
| `Q` / `Esc` / `F10` | 退出 Studio |

### 项目概览

菜单：Edit manifest · Edit maps · Edit scripts · Edit data · Validate · Pack ·
Playtest · Save all · Close project。

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down`、`PageUp`/`PageDown`、`Home`/`End` | 选择动作 |
| `Enter` | 运行它 |
| `Esc` | 关闭项目（有未保存改动时询问保存） |

### 清单与数据表单

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down`、`PageUp`/`PageDown`、`Home`/`End` | 在字段间移动 |
| `Enter` / `Space` | 编辑选中字段 |
| `Esc` | 返回上一界面 |

文本字段使用单行 UTF-8 编辑器：直接输入，`Backspace`、`Delete`，
`Left`/`Right`/`Home`/`End` 移动光标，`Enter` 确认，`Esc` 取消。枚举字段打开
选项列表（`Up`/`Down` + `Enter`）；布尔字段直接切换。

### 数据列表与条目列表

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down`、`PageUp`/`PageDown`、`Home`/`End` | 选择 |
| `Enter` | 打开分类 / 编辑条目 |
| `A` | 添加条目 |
| `D` | 删除选中条目（请求确认） |
| `Esc` | 返回 |

### 地图列表与地图编辑器

地图列表：`Up`/`Down` 选择，`Enter` 打开，`A` 添加地图（输入 slug），`D`
删除地图，`Esc` 返回。

地图编辑器：

| 按键 | 效果 |
| --- | --- |
| 方向键 | 移动光标 |
| `1`–`5` | 选择工具：1 绘制地块，2 设置起点位置，3 NPC，4 触发器，5 出口 |
| `Tab` | 循环工具 |
| `P` | 选择图例调色板地块 |
| `]` / `[` | 循环调色板地块（绘制工具） |
| `Space` / `Enter` | 在光标处使用当前工具 |
| `Delete` | 删除光标下的 NPC/触发器/出口 |
| `S` | 保存地图 |
| `Esc` | 返回地图列表 |

放置 NPC/触发器/出口会打开一个小表单，用于填写其 id、脚本和坐标；新实体会在你
校验/打包（F3/F4）时校验。

### 脚本列表与脚本编辑器

脚本列表：`Up`/`Down` 选择，`Enter` 打开，`A` 新建脚本（输入 slug），`D`
删除脚本，`Esc` 返回。

脚本编辑器：

| 按键 | 效果 |
| --- | --- |
| `Up` / `Down`、`PageUp`/`PageDown`、`Home`/`End` | 移动行光标 |
| `Enter` | 编辑当前行（单行编辑器） |
| `I` | 在光标后插入一行 |
| `D` | 删除当前行（请求确认） |
| `S` | 保存脚本文件 |
| `Esc` | 返回脚本列表 |

### Studio 中的鼠标

左键点击可激活页脚按键、列表行、地图格、调色板行和工具行。键盘仍然完全够用。

## 主题与语言

### 主题

* `T` 在每个游戏内界面切换 **dark**（黑底白字）和 **light**（白底黑字）：
  探索、菜单、标题、背包、技能、战斗和结局。（剧本选择器使用已存储的主题；
  在游戏中修改，或用 `--theme`。）
* 选择会写入 `saves/config.json`，并在下次启动时全局恢复（它不是按剧本的）。
* `--theme dark|light` 强制本次运行使用某主题。
* 优先级：`--theme` → 已存储的偏好（`saves/config.json`）→ 剧本
  `game.json` 的 `theme` → `dark`。
* 当剧本定义 `ui.palette` 时，彩色格会覆盖黑白主题对应角色的前景/背景色；
  调色板未覆盖的部分仍由主题提供。

### 语言

* 引擎 UI 语言来自 `lang/en.json`、`lang/zh.json`、`lang/ja.json`（扁平的
  键→字符串映射）。英语是回退；缺失的键先回退到英语，再回退到键本身。
* 用 `--lang en|zh|ja`、选择器的 `L` 键或暂停菜单的 **Language** 项切换。
  更改立即在 UI 中生效，并在引擎退出时存入 `saves/config.json`；`--lang` 会
  覆盖本次运行已存储的选择。
* 剧本内容**不会**被翻译：它以单一语言编写，清单可选的 `language` 字段会显示
  在标题/信息界面和 `--check` 输出中。

## 持久化摘要

| 内容 | 位置 | 时机 |
| --- | --- | --- |
| 存档槽 | `saves/<game-id>/slot1..3.json` | 暂停菜单 → Save |
| 最新槽位 | `saves/<game-id>/meta.json` | 每次保存（供 Continue 使用） |
| 档案（游玩时长、统计、成就） | `saves/profiles/<game-id>.json` | 游玩中持续写入 / 退出时 |
| 主题 + 语言 + 剧本历史 | `saves/config.json` | 主题/语言更改或引擎退出时 |
| 回放隔离 | `--saves DIR` 替换整个存档根目录 | 带该标志的每次运行 |

存档根目录相对于引擎的工作目录，而不是剧本 ZIP。文件模式见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)。

## 音频

游戏内没有音量、静音或曲目选择控件。音乐由剧本的清单/地图/脚本请求，由平台
后端播放（Windows 上为 `winmm`；POSIX 上为外部 `ffplay`/`mpv`/`aplay`/`paplay`
进程）。音量请使用操作系统混音器。缺少后端或音频设备从不致命——游戏会静默
继续。
