# GlyphForge 文档

GlyphForge 是一个**纯终端、支持彩色、数据驱动的 2D RPG 引擎**。你不需要写 C++
就能做游戏：把 JSON 地图、GFS 事件脚本、一份小清单和可选的 WAV 音乐打包成
`.zip` 剧本包，引擎便会把它变成可游玩的探索型 RPG，包含对话、选项、商店、队伍
成员、多对多战术战斗、职业、装备、成就和结局。

本页是 1.1.0 文档的索引。每个页面都有 `.zh-CN.md` 后缀的中文译本，由独立的翻译
流程维护；1.1.0 以英文页面为准。

## 1.1 的新内容

* **自有软件标识** — 应用图标与 VERSIONINFO 资源、带快捷方式/卸载程序的
  按用户安装的 Windows 安装程序，以及多文件发行目录结构。
* **不再需要 Python** — `glyphforge --pack` 构建并校验剧本 `.zip` 文件；
  Studio 也能打包和试玩。
* **Studio** — 软件内剧本创作：项目、清单、地图绘制、NPC/触发器/出口摆放、
  脚本编辑器、数据编辑器、校验/打包/试玩。
* **三语言 UI** — `lang/en.json`、`lang/zh.json`、`lang/ja.json`；可用
  `--lang`、选择器 `L` 键或暂停菜单切换。文档同步提供中文版本。
* **彩色与自定义界面** — 真彩色单元格、按剧本的 `ui` 调色板、地块/NPC/物品/
  技能颜色、边框、地图边框、对话框位置、HUD 开关、标题艺术字、光标字符。
* **鼠标** — 悬停地图格即高亮，点击自动走过去；战斗中选择目标也接受点击。
* **战术战斗** — 带地形、先攻/回合、移动、射程、技能与 AoE 形状、物品、
  防御、逃跑/脱战和 JSON 敌人 AI 的网格战斗。
* **职业、技能树、成就** — 职业加成与成长、技能点与前置条件、按剧本的成就树、
  持久化玩家档案。
* **装备与背包** — 武器/护甲/饰品槽位、消耗品，`E` 打开背包。
* **队伍成员** — `join`/`leave`，多对多战斗。
* **`random(min, max)`**、游玩时长/档案统计与新的战斗结果变量。

## 一页看懂剧本概念

剧本包是一个 ZIP 归档，包含四类内容：

```text
game.json                 必需  清单：标题、起点、玩家、职业、
                                技能、物品、敌人、角色、遭遇、
                                成就、音乐、ui、权限
maps/<id>.json            必需  网格地图：图例、地块、出口、NPC、
                                触发器、on_enter 钩子
scripts/<name>.gfs        可选  用 GFS 编写的事件脚本
music/<name>.wav          可选  循环播放的 PCM WAV 背景曲目
```

玩家用方向键或 `WASD` 在地图上探索。走到*出口*上会切换到另一张地图；走到
`enter` 触发器上、站在 `interact` 触发器上按确认键，或面向 NPC 按确认键，都会
运行**脚本**。脚本是纯文本，每行一条命令：

```gfs
# scripts/elder.gfs - 片段
say "Elder Maeve" "The Warden stole the Ember Shard."
choice "Will you retrieve it?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
gain_skill_points 1
give potion 1
notify "Quest started."
return

::decline
say "Elder Maeve" "Come back when your heart is ready."
```

脚本语言涵盖对话、选项、跳转与调用、条件、flag 与数值运算、物品奖励、治疗、
地图传送、音乐、战斗、职业/技能/装备/队伍、成就、结局和气泡提示。Flag（`flag.*`）
会随存档持久化。只读值暴露玩家状态（`hp`、`gold`、`skill_points`、`class`……）、
世界状态（`map`、`x`、`y`、`os`）、上一场战斗（`battle.result`、`battle.rounds`、
`battle.damage_dealt`、`battle.damage_taken`）、危险操作结果（`exec.exit`、
`fs.ok`）、队伍人数和 `random(min, max)`。

剧本可以声明运行 shell 命令（`exec`）以及读写文件的权限。引擎在运行这类剧本前
会向玩家请求明确同意，也可以被告知拒绝（`--deny-dangerous`）或信任（`--trust`）。
使用或分发这类剧本前请阅读 [security.zh-CN.md](security.zh-CN.md)；风险确实存在，
那里有详细说明。

### 剧本能表达什么

| 功能 | 实现方式 |
| --- | --- |
| 多地图世界 | `maps/*.json` 加 `exits` 和脚本 `warp` |
| NPC 与对话 | 地图中的 `npcs`，脚本中的 `say` / `choice` |
| 任务状态 | `flag.*` 变量，随游戏保存和读取 |
| 门与锁 | 在 `warp` 前测试 flag 的条件触发器 |
| 商店 | 检查 `gold`、扣钱并 `give` 物品的脚本 |
| 战术战斗 | 清单中的 `encounters`、`battle <encounter>`、`battle.result` |
| 队伍战斗 | `actors` + `join`/`leave`，多对多遭遇 |
| 职业与技能 | 清单中的 `classes` / `skills`，职业选择，`K` 技能树 |
| 成就 | `achievements` 树、脚本中的 `achievement <id>`、`Y` 界面 |
| 装备 | 带属性加成的武器/护甲/饰品物品，`E` 界面，`equip` |
| 随机性 | 任意表达式中的 `random(min, max)`，配合 `--seed` 可复现 |
| 奖励与拾取 | `give`、`take`、一次性触发器（`"once": true`） |
| 过场演出 | `say`、`wait`、`music`、`warp` |
| 结局 | `end_game "message"` |
| 音乐 | 具名 WAV 曲目，`music <name>` / `music stop` |
| 彩色 / 自定义界面 | 清单 `ui` 调色板、按地块的 `fg`/`bg`、NPC/物品颜色 |
| 鼠标探索 | 悬停高亮，点击通过 BFS 寻路自动走过去 |
| 安全试验 | `--check`、`--replay`、`--frames` 无界面工具 |

## 接下来读什么

按你想做的事挑选。每个页面都有 `.zh-CN.md` 中文镜像。

| 页面 | 英文 | 中文 | 内容 |
| --- | --- | --- | --- |
| 快速上手 | [quickstart.md](quickstart.md) | [quickstart.zh-CN.md](quickstart.zh-CN.md) | 构建引擎、运行示例，并在约 15 分钟内做出可玩的 1.1 剧本。 |
| 包格式 | [scenario-format.md](scenario-format.md) | [scenario-format.zh-CN.md](scenario-format.zh-CN.md) | 权威的 `.zip` 结构，每一项清单/地图字段、默认值、限制、WAV 规则、存档。 |
| 脚本参考 | [script-reference.md](script-reference.md) | [script-reference.zh-CN.md](script-reference.zh-CN.md) | 完整的 GFS 语言参考：命令、表达式、变量、块、插值、错误。 |
| 战斗 | [combat.md](combat.md) | [combat.zh-CN.md](combat.zh-CN.md) | 战术网格战斗：先攻、移动、射程、AoE、技能、物品、逃跑、AI 规则、操作。 |
| 成长 | [progression.md](progression.md) | [progression.zh-CN.md](progression.zh-CN.md) | 职业、派生属性、等级成长、技能点/技能树、成就树、档案统计、`random()`。 |
| 背包 | [inventory.md](inventory.md) | [inventory.zh-CN.md](inventory.zh-CN.md) | 物品类型、装备槽与加成、使用/装备、初始装备、`equip`/`unequip`。 |
| 自定义 | [customization.md](customization.md) | [customization.zh-CN.md](customization.zh-CN.md) | 调色板角色、按地块/NPC/物品的颜色、边框、地图边框、对话框位置、HUD 开关、标题艺术字、光标。 |
| 本地化 | [localization.md](localization.md) | [localization.zh-CN.md](localization.zh-CN.md) | `lang/*.json`、`--lang`、运行时切换、持久化、剧本语言元数据、新增语言。 |
| 打包 | [packaging.md](packaging.md) | [packaging.zh-CN.md](packaging.zh-CN.md) | `--pack`、Studio 打包/试玩、安装程序（`--build-installer`、`build.ps1 -Package`）、图标/资源、分发。 |
| Studio | [studio.md](studio.md) | [studio.zh-CN.md](studio.zh-CN.md) | 软件内剧本编辑器：项目、清单/数据/地图/脚本编辑、校验/打包/试玩、按键映射与限制。 |
| 示例手册 | [cookbook.md](cookbook.md) | [cookbook.zh-CN.md](cookbook.zh-CN.md) | 已验证的复制即用配方：任务、门锁、商店、战术战斗 + AI、职业/技能、成就、装备、队伍、随机、UI、Studio。 |
| 操作 | [controls.md](controls.md) | [controls.zh-CN.md](controls.zh-CN.md) | 每个界面上的每个按键、战斗操作、鼠标、Studio、语言/主题持久化、终端要求。 |
| 故障排查 | [troubleshooting.md](troubleshooting.md) | [troubleshooting.zh-CN.md](troubleshooting.zh-CN.md) | 真实的 1.1 校验错误与修复、战斗/鼠标/颜色/音频问题、Studio、打包器/安装程序、存档、回放调试。 |
| 示例流程 | [demo-walkthrough.md](demo-walkthrough.md) | [demo-walkthrough.zh-CN.md](demo-walkthrough.zh-CN.md) | 《Emberfall》与《First Steps》的完整流程、回放命令与最终快照、音乐列表、截取的画面。 |
| 安全 | [security.md](security.md) | [security.zh-CN.md](security.zh-CN.md) | 危险权限、确认界面、`exec`/文件语义、威胁模型、给作者/玩家的建议。 |

推荐的首次阅读路线：

* **玩家**：[quickstart.zh-CN.md](quickstart.zh-CN.md) →
  [controls.zh-CN.md](controls.zh-CN.md) →
  [demo-walkthrough.zh-CN.md](demo-walkthrough.zh-CN.md)。
* **剧本作者**：[quickstart.zh-CN.md](quickstart.zh-CN.md) →
  [scenario-format.zh-CN.md](scenario-format.zh-CN.md) →
  [script-reference.zh-CN.md](script-reference.zh-CN.md) →
  [cookbook.zh-CN.md](cookbook.zh-CN.md) →
  [combat.zh-CN.md](combat.zh-CN.md) / [progression.zh-CN.md](progression.zh-CN.md) /
  [inventory.zh-CN.md](inventory.zh-CN.md) / [customization.zh-CN.md](customization.zh-CN.md)。
* **打包/分发**：[packaging.zh-CN.md](packaging.zh-CN.md) 与
  [security.zh-CN.md](security.zh-CN.md)。
* 如果你的剧本用到 `exec`、`read_file` 或 `write_file`，请常备
  [security.zh-CN.md](security.zh-CN.md)。

## `docs/` 之外的项目文档

* [`games/README.md`](../games/README.md) — 两个示例包、任务以及如何重新打包
  （[中文](../games/README.zh-CN.md)）。
* [`README.md`](../README.md) — 仓库概览、要求、构建命令与项目结构
  （[中文](../README.zh-CN.md)）。
* [`CHANGELOG.md`](../CHANGELOG.md) — 发行说明
  （[中文](../CHANGELOG.zh-CN.md)）。

## 一屏完成构建与运行

```powershell
# Windows (PowerShell), with g++ 16.2+ and windres on PATH
.\build.ps1
.\build\glyphforge.exe --version
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe games\emberfall.zip
.\build\glyphforge.exe --studio

# POSIX
./build.sh
./build/glyphforge --version
./build/glyphforge --check games/emberfall.zip
./build/glyphforge games/emberfall.zip
```

`--check`、`--replay`、`--frames` 和 `--pack` 都是无界面模式，不需要终端。不带
包参数时，交互式剧本选择器会扫描当前目录和 `./games/` 下的 `*.zip` 剧本包。

## 这些文档使用的约定

* 除非另有说明，路径均相对于仓库根目录。
* `./build/glyphforge.exe` 是 Windows 可执行文件；`./build/glyphforge` 是
  POSIX 可执行文件。命令按当前平台展示。
* `<尖括号>` 是占位符，不是字面文本。
* JSON 示例是严格 JSON：没有注释，没有尾随逗号。未知字段是校验错误。`.gfs`
  示例中 `#` 之后的文本是真正的 GFS 注释。
* 这些文档中的 1.1 示例都对照引擎验证过：完整包用 `glyphforge --pack` 打包，
  由 `glyphforge --check` 接受，并且教程/快速上手/示例手册流程用 `--replay`
  实际跑通（见相关页面末尾的验证说明）。
