# 故障排查与调试

GlyphForge 会彻底校验剧本，并以可读的消息失败。故障排查的第一条规则：
**运行 `--check`（或 Studio 的 F3）并阅读错误列表**。

```powershell
.\build\glyphforge.exe --check mygame.zip
```

有两个阶段和两种标题：

* `CHECK FAILED` —— 包本身无效：ZIP、JSON、模式、引用、地图、WAV、起点位置、
  UI 配置。
* `SCRIPT CHECK FAILED` —— 包已加载，但一个或多个 `.gfs` 文件编译失败。先打印
  包摘要，然后是类似
  `scripts/elder.gfs:12: unclosed block (missing end/endchoice)` 的行。

退出码：`0` 成功，`1` 校验/打包失败，`2` 用法错误（例如 `--check` 没给路径、
`--replay` 没给动作文件、回放文件中有未知动作）。

内置打包器使用相同的校验：`glyphforge --pack <source-dir>` 打印 `PACK FAILED`
以及同样的消息，因此你可以在打包前校验源目录。`--check` 校验成品归档，也能
发现过期/错误的 `.zip`。

---

## 1. 包与 JSON 错误

### 1.1 严格 JSON

解析器是 RFC 8259 严格模式。它会拒绝：

```text
CHECK FAILED
maps/room.json: line 6, column 27: expected ',' or '}' in object, found 's'
```

常见原因：尾随逗号、注释（`//` 或 `/* */`）、单引号、无引号的键、
`NaN`/`Infinity`、重复的对象键（`duplicate object key "x"`）、无效 UTF-8。
UTF-8 BOM 会被接受；缺少逗号会带行/列报告。修 JSON，而不是改引擎。

### 1.2 未知字段

```text
CHECK FAILED
scenario validation failed with 1 error(s):
  - game.json: player: unknown field "speed_bonus"
```

未知字段在每一层都是**错误**——清单、`start`、`player`、classes、skills、items、
enemies、AI 规则、drops、encounters、actors、achievements、music、`ui`、
`palette`、permissions、maps、legend 条目、exits、NPCs、triggers。删除该字段或
改用正确拼写。没有 `_comment` 之类的逃生口；把注释写进 `description`/`credits`
或 `.gfs` 注释里。

### 1.3 1.1 内容错误（真实消息）

```text
- game.json: player references unknown class "rouge"
- game.json: party references unknown actor "ghost"
- game.json: encounter "e" references unknown enemy "ghost"
- game.json: enemy "slime" AI references unknown skill "nope"
- game.json: starting equipment "armor" must be a "armor" item
- game.json: ui: unknown ui palette role "banana"
- game.json: ui: ui palette role "text" must be a #rrggbb colour
- maps/room.json: legend "#": field "fg" must be a #rrggbb colour
- maps/room.json: unknown music "nope"
- maps/room.json: tiles[1][3] uses undefined tile glyph "?"
```

修复方法：

* **Classes/skills/actors/enemies/encounters/achievements：** id 必须在对应的
  清单列表中存在，且拼写完全一致（id 是小写 slug：`[a-z0-9_-]+`）。
* **技能前置（`requires`）** 必须指向清单中存在的技能（树是在学习时强制执行的，
  而不是在定义时）。
* **AI 规则：** `action` 必须是 `attack`、`skill`、`move`、`flee` 或 `wait`；
  `target` 必须是 `nearest`、`weakest`、`random` 或 `self`；`skill` 动作需要
  一个存在的技能 id。`when` 是一个小表达式（数字、`self.hp_pct`、
  `self.mp_pct`、`target.hp_pct`、`distance`、`round`、`allies_alive`、
  `enemies_alive`、括号、`and`/`or`/`not`、比较）；空/true 规则总是匹配，
  无效规则在运行时会被跳过。
* **装备：** `weapon`/`armor`/`accessory` 物品放入匹配的 `player.equipment`
  槽位；消耗品/关键物品不能装备。
* **颜色：** 每个颜色都是 `#rrggbb`（6 位十六进制），包括 `ui.palette` 角色、
  `legend` 地块的 `fg`/`bg`，以及 NPC/物品/技能/敌人/职业/成就的 `color`。
  只接受文档中列出的 23 个调色板角色（见
  [customization.zh-CN.md](customization.zh-CN.md)）。
* **音乐：** `music` 中的每个名称以及每处地图/脚本引用都必须存在于清单
  `music` 表中，且 WAV 必须存在且有效。

### 1.4 缺失 / 类型错误 / 超出范围的字段

消息都很明确：

```text
- game.json: missing required field "id"
- game.json: field "title" must be a string
- game.json: field "theme" must be "dark" or "light"
- game.json: field "start" must be an object
- player: field "hp" must be between 1 and 9999
- enemies[0]: field "hp" must be between 1 and 999999
- items[0]: heal/mana items need a positive "amount"
- skills[0]: field "kind" must be active or passive
- skills[0]: field "shape" must be single, radius, line or cross
- encounters[0]: field "terrain" must be at most 30x14 cells
- permissions: field "files" must be "none", "read" or "write"
- ui: field "borders" must be single, double or none
- ui: field "map_frame" must be none, single or double
- ui: field "cursor_glyph" must be exactly one terminal cell wide
- ui: field "title_art" supports at most 12 lines
- maps/room.json: legend keys must be exactly one code point
- maps/room.json: field "glyph" must be exactly one terminal cell wide
```

修改值或字段类型。范围和默认值见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)。

### 1.5 地图形状错误

| 消息 | 修复 |
| --- | --- |
| `tiles[3] has 24 columns, expected 25` | 把该行补齐/缩短到相同的**码点**数（注意宽字符和尾随空格） |
| `tiles[5][5] uses undefined tile glyph "Z"` | 添加 `"Z"` 图例条目，或更换字符 |
| `field "id" must match the file name (expected "village")` | 重命名文件或修改 `id` |
| `tiles must have between 1 and 256 rows` / `tiles[N] must have between 1 and 256 columns` | 拆分地图或修正该行 |
| `field "legend" must define at least one tile` | 添加图例条目 |
| `unknown music "forest"` | 在 `game.json.music` 中定义它，或修改地图的 `music` |
| `on_enter script "scripts/x.gfs" does not exist` | 创建文件或修正路径（`scripts/…gfs`） |

### 1.6 摆放 / 引用错误

```text
- maps/village.json: npc tile must be walkable
- maps/village.json: exit tile must be walkable
- maps/village.json: trigger tile must be walkable
- maps/village.json: another exit/trigger already occupies this tile
- maps/village.json: another npc already occupies this tile
- maps/village.json: npc "elder" script references missing script "scripts/elder.gfs"
- maps/village.json: exit at (8, 0) targets unknown map "ruins"
- maps/village.json: exit at (8, 0) has destination (10, 13) outside map "ruins"
- maps/village.json: exit at (8, 0) lands on a solid tile
- game.json: start map "village" is not defined
- game.json: start position is outside the start map
- game.json: start position must be walkable
- game.json: start position is occupied by an npc
- game.json: player starting item "potion" is not defined
- game.json: enemy "boar" drops unknown item "potion"
```

常见原因：

* **把 NPC 字符画进了 `tiles`。** 地图网格只定义地形；NPC 绘制在其上。在 NPC
  位置留一个可通行的地板块，并在 NPC 对象中声明字符。
* **出口在边界墙上。** 可通行的出口必须位于非实心地块上。
* **重复使用同一地块** 放两个触发器、一个出口或一个 NPC。每格只允许一个占
  用者。
* **路径拼写错误。** 脚本路径是包内路径：`scripts/elder.gfs`，不是
  `elder.gfs`，不是 `scripts\elder.gfs`，也不能带尾随空格。
* **id 与文件名。** `maps/village.json` 必须包含 `"id": "village"`，且清单的
  `start.map` 必须与该 id 一致。

### 1.7 音乐 / WAV 错误

```text
- game.json: music "title": cannot read "music/title.wav": zip: entry not found: 'music/title.wav'
- game.json: music "title": "music/title.wav": not a RIFF WAVE file
- game.json: music "title": "music/title.wav": only PCM WAV files are supported
- game.json: music "title": "music/title.wav": WAV must be mono or stereo
- game.json: music "title": "music/title.wav": WAV must use 8-bit or 16-bit samples
- game.json: music "title": "music/title.wav": WAV has no data chunk
- game.json: music "title": file is larger than 16777216 bytes
```

修正路径，把文件重新编码为 PCM WAV（示例使用 16 位单声道 22050 Hz），或删除该
条目。1.1 没有音乐生成器——使用任何能写出 PCM WAV 的音频工具，并保持循环较短
（示例使用约 6 秒的循环，每个约 260 KiB）。见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)。

### 1.8 ZIP 错误

```text
CHECK FAILED
notzip.zip: cannot open ZIP archive: zip: archive is too small (11 bytes) to contain an end of central directory record
CHECK FAILED
package not found: some-directory
- zip: ZIP64 archives are not supported
- zip: unsupported compression method 12 (only STORE=0 and DEFLATE=8 are supported)
- zip: encrypted entries are not supported
- zip: path traversal in entry name '...'
- zip: duplicate entry name '...'
- zip: entry '...' exceeds the per-file size limit of 268435456 bytes
- zip: total uncompressed size exceeds the limit of 536870912 bytes
- zip: archive has too many entries (5000; limit is 4096)
- zip: CRC-32 mismatch for 'game.json'
- ZIP archive is missing game.json
- package contains no maps/ files
```

用引擎重新打包源目录（`glyphforge --pack <source-dir>`），它会生成兼容的
确定性归档。如果 ZIP 实际上是一个目录路径，会给出 `package not found`。

### 1.9 包大小限制

| 限制 | 值 | 消息 |
| --- | --- | --- |
| 包文件 | 512 MiB | `package is too large (... bytes, limit 536870912)` |
| 单个 ZIP 条目 | 256 MiB | `entry '...' exceeds the per-file size limit` |
| 总解压大小 | 512 MiB | `total uncompressed size exceeds the limit` |
| 音乐条目 | 16 MiB | `music "x": file is larger than 16777216 bytes` |
| 脚本文本总量 | 8 MiB | `package scripts exceed the 8 MiB limit` |
| 地图 | 256 | `package contains more than 256 maps` |
| 遭遇地形 | 30×14 | `field "terrain" must be at most 30x14 cells` |

---

## 2. 脚本（GFS）编译错误

脚本错误在 `SCRIPT CHECK FAILED` 下按每行一条打印为
`scripts/<name>.gfs:<line>: <message>`。包中的每个脚本都会被编译，所以即使没有
地图能到达某个损坏的文件，它也会让检查失败。

| 消息 | 含义 / 修复 |
| --- | --- |
| `unknown command "shout"` | 命令不属于 GFS；见 [script-reference.zh-CN.md](script-reference.zh-CN.md) |
| `unclosed block (missing end/endchoice)` | 为未闭合的 `if`/`choice` 添加 `end` 或 `endchoice` |
| `elif without if` / `else without if` / `end without matching if` | 块关键字位置错误 |
| `duplicate else` / `elif after else` | `if` 链中有两个 `else`，或 `else` 之后还有 `elif` |
| `option outside of a choice block` / `endchoice without choice` | 块嵌套错误 |
| `a choice needs at least one option` | 添加 `option` 行 |
| `a choice can have at most 4 options` | 选项支持 1–4 个选项 |
| `only option and endchoice lines are allowed inside a choice block` | 把 `say`/`if`/标签移出选项体 |
| `labels are not allowed inside a choice block` | 把标签移到顶层 |
| `jump target "x" does not exist` | 创建标签或修正拼写（向前跳转是允许的） |
| `choice target "x" does not exist` | 缺少 `option -> x` 的标签 |
| `invalid expression: ...` | 修正条件/参数语法 |
| `unknown variable "goldd"` | 变量拼写错误；只接受文档中的名称、`player.*`、`flag.<slug>`、`var.<slug>` |
| `expected an expression` | `if`、`heal`、`wait`、`set` 等缺少表达式 |
| `invalid set target "max_hp"` | 只允许可写目标；见 [script-reference.zh-CN.md](script-reference.zh-CN.md) |
| `invalid set target "battleresult"` | 拼写错误；只读值不能赋值 |
| `unknown item "potionn"` | 在 `game.json.items` 中定义该物品 |
| `unknown enemy or encounter "nope"` | `battle` 接受敌人 id **或**遭遇 id；修正拼写或定义它 |
| `unknown class "rouge"` | `set_class` 需要 `game.json.classes` 中定义的职业 |
| `unknown skill "nope"` | `learn_skill` 需要 `game.json.skills` 中定义的技能 |
| `unknown achievement "nope"` | `achievement` 需要 `game.json.achievements` 中定义的成就 |
| `unknown actor "ghost"` | `join`/`leave` 需要 `game.json.actors` 中定义的角色 |
| `item "potion" is not equipment` | `equip` 只接受 `weapon`/`armor`/`accessory` 物品 |
| `unequip slot must be weapon, armor or accessory` | 修正槽位名称 |
| `unknown music track "forrest"` | 在 `game.json.music` 中定义该曲目 |
| `warp: unknown map "ruinz"` | 地图 id 拼写错误 |
| `warp: (10, 99) is outside map "ruins"` | 坐标超出网格 |
| `warp: (10, 0) is a solid tile` | 目标必须可通行 |
| `script uses exec but game.json does not request permissions.exec` | 添加 `"permissions": { "exec": true }` |
| `script uses read_file but game.json does not request permissions.files` | 添加 `"files": "read"`（或 `"write"`） |
| `script uses write_file but game.json does not request permissions.files = "write"` | 设置 `"files": "write"` |
| `unknown escape \x` | 只有 `\" \\ \n \t`（以及引擎中的 `\r`）有效 |
| `unterminated string literal` / `expected a quoted string` | 缺少结尾的 `"` |
| `unexpected text after ...` | 多余参数；例如 `say` 最多接受两个字符串 |
| `script path must look like scripts/name.gfs` | `call`/`on_enter`/NPC/触发器路径必须以 `scripts/` 开头、以 `.gfs` 结尾 |
| `script "scripts/x.gfs" does not exist in the package` | 文件不在 ZIP/`scripts/` 中 |

真实示例：

```text
scripts/bad.gfs:1: unknown command "shout"
scripts/bad.gfs:1: unknown variable "notsp"
scripts/bad.gfs:1: unknown class "rouge"
scripts/bad.gfs:1: unknown achievement "nope"
scripts/bad.gfs:1: unknown actor "ghost"
scripts/bad.gfs:1: unknown skill "nope"
scripts/bad.gfs:1: item "potion" is not equipment
scripts/bad.gfs:1: script uses exec but game.json does not request permissions.exec
scripts/bad.gfs:1: unknown enemy or encounter "nope"
```

### 2.1 运行时（"Script error: ..."）气泡提示

能编译的脚本在运行时仍可能失败，如果世界状态不一致（有效的内文本不应该发生），
或者某个脚本化动作在运行时被拒绝。引擎会中止脚本并显示气泡提示，例如：

* `Script error: missing label "x"` —— 运行时标签查找失败；
* `Script error: script "scripts/x.gfs" is not compiled` —— 运行期间包发生变化
  （正常游玩中不应发生）；
* `Script error: script executed too many instructions` —— 一个永不主动让出的
  跳转循环（GFS 没有 `while`；在循环中加入 `say`/`wait`/`choice` 让游玩得以
  推进）；
* `Script error: unknown map "x"` / `unknown enemy "x"` —— 运行时状态丢失。

被拒绝但非致命的运行时动作会以气泡提示显示，脚本继续执行：

* `learn_skill` 失败（气泡文本来自 `profile.cpp`）：`skill 'x' is already
  learned`、`skill 'x' requires 'y' to be learned first`、`skill 'x' requires
  level N (player is level M)`、
  `skill 'x' costs N skill point(s) but only M available`；
* `equip`/`unequip` 失败：物品不在背包中、槽位错误、槽位为空；
* `achievement` 失败：未知 id，或父节点尚未解锁；
* `join`/`leave`：未知角色；重复加入是空操作。

如果看到脚本错误，用 `--replay` 复现并检查最后几步。状态会回到探索，游戏继续。

---

## 3. 运行问题

### 3.1 “GlyphForge needs an interactive terminal”

你在 stdin/stdout 被重定向的情况下运行了引擎（管道、CI 任务、不提供控制台的
包装器）。交互游玩需要真实控制台。用 `--check` 校验，用
`--replay`/`--frames` 进行脚本化运行，并在真实终端窗口中游玩。在 Windows 上，
Windows 10+ 控制台支持所需的 ANSI/VT 输出；Windows Terminal、`conhost` 和普通
窗口中的 PowerShell 都可以。

### 3.2 终端太小、被裁剪或乱码

至少以 64×20 游玩（建议 100×30）；Studio 需要 80×24。低于 64×20 时引擎会显示
"terminal too small" 提示。如果字符乱码，请使用支持 UTF-8 且包含画线和方块
字符的终端字体（示例用到 `█`、`·`、`≈`、箭头和制表符）。通常放大窗口就够。
`--frames` 始终渲染固定的 100×30 画布。

### 3.3 没有声音 / 音乐缺失

音频是尽力而为的，从不致命：

* Windows 使用 `winmm`（`PlaySoundW`）。如果没有音频设备，音乐静音；游戏继续。
* POSIX 需要 `PATH` 中有 `ffplay`、`mpv`、`aplay` 或 `paplay`。没有时引擎不
  播放音乐并继续。
* 检查包是否定义了曲目，以及地图/脚本是否请求它。`--replay` 快照包含当前
  `music` 名称；Scenario Info 会列出包信息。
* 校验会在游玩前发现坏的 WAV 头；引擎内没有音量控制。

### 3.4 `exec` 被阻止或输出为空

* 剧本声明了 `exec`，而你（或引擎）拒绝了它。命令输出面板显示
  `blocked by scenario permissions`；`exec.exit` 为 `-1`。重新启动并允许该
  权限，或用 `--trust` 运行。
* `--replay` 运行**从不**询问同意：如果剧本需要危险动作，请传 `--trust`，
  否则它们会被拒绝。
* `exec` 捕获 stdout+stderr；什么都不写的命令会显示 `(no output)`。
* 超过 30 秒的命令会被杀死；`exec.exit` 为 `-1`。
* 超过 64 KiB 的输出会被丢弃。
* shell 语法因平台而异（`cmd.exe /C` 与 `/bin/sh -c`）；请根据 `os` 分支。
  引号插值是文本替换——绝不要把不受信任的文本插入命令（见
  [security.zh-CN.md](security.zh-CN.md)）。

### 3.5 颜色不显示 / 看起来不对

* **没有 `ui.palette`** 的剧本会有意渲染黑白深色/浅色主题；这不是 bug。添加
  调色板角色来上色。
* 存在调色板时，你未定义的角色仍会回退到黑白主题，所以部分着色是正常的。
* 真彩色需要支持 24 位 SGR（`38;2;r;g;b`）的终端。大多数现代终端支持；一些
  极简控制台/CI 日志不支持。
* `T` 切换黑白基础主题，它影响调色板未覆盖的角色（以及没有调色板的剧本）。
* 颜色按 `#rrggbb` 校验；拼写错误会让 `--check` 失败，而不是静默回退。

### 3.6 鼠标不能用

* 鼠标事件需要交互式输入。在重定向/管道会话中完全没有鼠标事件；请用键盘或
  `--replay`。
* 菜单、对话和选项按设计只支持键盘；鼠标在地图、战斗网格和 Studio 中可用。
* 在 Windows 控制台中，**快速编辑/选择模式**可能吞掉点击（点击会开始选择文本
  而不是到达游戏）。点击一次离开选择模式，或在控制台属性中禁用快速编辑。
  Windows Terminal 没有这个问题。
* 有些终端默认只转发键盘输入；如果点击没有反应，请在终端配置中启用鼠标上报。
* 点击不可通行的地块会记录 "No path to that place."——悬停必须位于可通行、
  可达的地块上才能自动行走。

### 3.7 存档、读档、档案与成就

* 存档位于启动引擎所在目录下的 `saves/<game-id>/slotN.json`（或 `--saves DIR`）。
  如果存档“消失”了，检查工作目录和 `--saves`。
* 档案统计和成就位于 `saves/profiles/<game-id>.json`；它们能在 New Game 和
  存档/读档后保留，但按存档根目录隔离。清除存档也会清除成就。
* `Load failed: save belongs to a different scenario` —— 存档的 `game_id` 与包
  id 不匹配。
* `Load failed: save was created for a different scenario version` —— 包的
  `version` 变了。保持版本稳定，或开始新游戏。
* `Load failed: save references an unknown map` / `unknown item` / `unknown
  class` / `unknown skill` / `unknown actor` —— 包发生了不兼容的变化；存档
  存储的是 id。
* `Load failed: save position is not walkable` —— 存档下的地图变了。
* `Load failed: save has invalid equipment item` —— 某个装备槽中的物品对它无效
  （被编辑过的存档/包）。
* `You cannot save right now.` —— 只能在探索中保存；不能从对话/战斗/命令输出
  中保存。
* Flag/变量：只有 `flag.*` 会被保存。如果读档后进度消失，说明你把状态存进了
  `var.*`。见 [cookbook.zh-CN.md](cookbook.zh-CN.md)。

### 3.8 触发器或 NPC 没反应

* **NPC：** 站到相邻位置并面向它，然后按 Enter。实心 NPC 会阻挡移动（所以
  走向它们只会让你转向它）；非实心 NPC 可以在其所在地块上交谈。
* **交互触发器：** 你必须*站在*触发器地块上按 Enter。如果 NPC 相邻/在该地块
  上，NPC 交互优先。
* **进入触发器：** 只在你踏上该地块时触发。`"once": true` 且已触发过的触发器
  存在存档中；New Game 会重置它们。
* **`on_enter`：** 在脚本 `warp` 或读档后不会运行；只在新游戏和步行穿过出口
  时运行。如果你的开场在 warp 后没出现，这是设计如此。
* **出口：** 只在踏上时触发；被墙包围的出口地块无效。
* 仍在运行的脚本会阻止探索——完成对话/选项、关闭命令输出或解决战斗。

### 3.9 战斗后玩家卡在 0 HP

这是战败行为，不是崩溃。剧本脚本必须处理 `battle.result == "defeat"`
（通常是 `warp` + `heal 999`）。如果你是作者，添加该分支；见
[cookbook.zh-CN.md](cookbook.zh-CN.md)。逃跑和脱战也会以 `result = "flee"`
结束战斗，所以也要处理。

### 3.10 战斗问题

* **玩家单位无法到达某格：** 移动使用受单位 `move` 预算限制的 8 方向 BFS；
  实心地形（`#`）和已占用格会阻挡路径。"Cannot reach that cell." 就是这个
  意思。
* **技能变灰 / 不可用：** MP 不足（"Not enough MP."）、冷却中
  （"<skill> is not ready yet."），或被动（不会列在动作菜单中）。
* **射程内没有目标：** "No target in range."——先移动，或使用射程更长的技能。
* **逃跑总是失败：** 遭遇可能设置了 `"can_flee": false`；否则 50% 的判定可能
  连续失败。脱战（让整个队伍移动到 `escape_distance` 之外）是自动的。
* **战斗永不结束：** 检查 AI 规则。只有 `"action": "wait"` 且没有兜底的规则
  可能让敌人永远闲置；在末尾添加一条攻击规则。无效的 `when` 表达式会让该规则
  被跳过。
* **敌人从不使用它的技能：** `skills` 必须列出技能 id，且 AI 规则要有
  `"action": "skill"` 和相同的 `skill` id；MP/冷却仍然生效。
* **队伍成员不见了：** 在脚本中 `join <actor>`（以及清单中的 `party`/`actors`）；
  队伍成员会出现在多对多战斗和 Status 中。

### 3.11 音乐不切换

* 曲目名称必须存在于 `game.json.music`；未知名称会校验失败。
* 重复播放当前曲目有意设计为空操作。
* 地图音乐在到达时播放；脚本 `music` 会覆盖它。
* `battle` 曲目/遭遇音乐在战斗中播放，之后恢复之前的曲目。
* 没有后端 → 静音，但不报错。

### 3.12 主题或语言被重置

* 主题优先级为 `--theme` → 已存储的偏好（`saves/config.json`）→ 剧本
  `theme` → `dark`。在游戏中切换会立即写入偏好；之后存储的偏好对所有剧本生
  效。删除 `saves/config.json`（或使用另一个 `--saves`）可再次看到剧本默认值。
* 语言：引擎会在可执行文件旁、其父目录和工作目录中查找 `lang/*.json`。如果
  找不到文件，UI 使用英语（开发构建中可能显示原始键）。用未知代码运行
  `--lang xx` 会回退到英语。在选择器按 `L` 或在暂停菜单选 Language 可循环。
* 语言更改在引擎退出时存储；如果强制杀死它，最后的选择可能不会持久化。

### 3.13 职业、技能与装备问题

* **没有职业选择界面：** 它只在有两个或更多职业时出现。有一个职业时使用该
  职业；没有时使用内置 Wanderer 默认值。
* **“学习技能”失败：** 技能树会拒绝已学会的技能、缺少前置、玩家等级不足和
  技能点不足。气泡提示会说明原因；在树中悬停技能可查看其要求。
* **派生属性看起来比清单高：** 职业加成、每级成长、装备和已学的被动技能会加
  在基础 `player` 属性之上。Status/背包显示派生值。
* **装备了的物品没有显示在槽位中：** 装备会替换槽位；之前的物品回到背包。
  脚本中的 `equip` 要求物品在背包中（先 give 它）。
* **装备提供的技能：** 它在技能树中显示为 "Granted by equipment"，可在战斗中
  使用，但其被动加成不会叠加（只计算物品自身的属性加成）。

### 3.14 打包器问题（`--pack`）

* `PACK FAILED / not a directory: X` —— 路径必须是目录，而不是 `.zip`。
* 源目录根目录必须有 `game.json`；把它嵌套在子目录里会在尝试打包后产生
  `ZIP archive is missing game.json`。
* 校验等同于 `--check`，包括编译每个脚本；任何错误时不会写出归档。
* 输出默认为 `<父目录>/<目录名>.zip`；`--out FILE` 可覆盖它，文件存在时会
  替换。
* `--pack` 从不运行剧本内容，也从不访问网络。
* 编辑源目录后 `.zip` 不会自动更新——编辑后要再次打包。

### 3.15 安装程序 / 安装问题

* `build.ps1 -Package` 需要 MinGW `windres`（失败时提示 "packaging requires
  windres (MinGW binutils)"）。如果只需要可执行文件，不用 `-Package` 构建
  引擎即可。
* 生成的安装程序是 `build\GlyphForge-1.1.0-Setup.exe`；发行目录是
  `build\dist\`。
* 安装程序**按用户**安装到 `%LOCALAPPDATA%\Programs\GlyphForge`，不需要管理员
  权限。
* `This executable is not a valid GlyphForge installer.` —— 文件没有追加载荷/
  页脚（例如复制了安装器 stub 而不是构建好的安装程序，或文件被截断）。
* `The installer payload is corrupt.` —— 追加的 ZIP 无法打开；重新构建安装
  程序。
* 安装摘要可能警告快捷方式或卸载注册表项失败（"some finishing steps
  failed"）：安装目录仍会填充；检查权限并重试，或直接启动
  `%LOCALAPPDATA%\Programs\GlyphForge\glyphforge.exe`。
* Windows SmartScreen/杀毒软件可能会对未签名的自解压可执行文件发出警告；这对
  本地构建的软件是正常的。
* 从 **Windows 设置 → 应用 → GlyphForge** 卸载（卸载程序会删除快捷方式、注册表
  项和安装目录），或运行安装目录中的 `GlyphForgeUninstall.exe`。

### 3.16 Studio 问题

* **项目没有被列出：** Studio 扫描 `<工作目录>/games/` 下包含 `game.json` 的
  子目录。把项目移动/创建到那里，或从包含 `games/` 的目录启动 Studio。按 `R`
  重新扫描。
* **"Cannot open <dir>: game.json: ..."** —— 清单不是有效 JSON。在文本编辑器中
  修正它（Studio 会显示 JSON 错误）后重新打开；Studio 拒绝编辑无法读取的
  项目。
* **"terminal too small"：** Studio 至少需要 80×24；放大终端。在该状态下只有
  F10/Q/Esc 有效。
* **F3 校验错误：** Studio 显示可滚动的问题列表。修正它指出的字段/文件；F3
  通过在内存中打包、加载包并编译每个脚本来校验，因此与 `--check` 相同。
* **F4 打包失败：** 项目必须先通过校验；输出为 `games/<id>.zip`，覆盖已有
  归档。
* **F5 试玩：** Studio 校验、写出试玩包，宿主运行它（危险权限可能显示确认
  界面），然后返回 Studio，未保存状态完好。
* **未保存改动：** 页眉显示 `*`，状态行显示 `[unsaved]`。关闭项目或退出时会
  询问 Save/Discard/Cancel。F2 保存全部。没有撤销/重做，所以要经常保存。
* Studio 编辑的是**源目录**，不是 `.zip`：打包后的包在编辑后必须重新打包
  （F4）。
* Studio 需要交互式输入；通过管道无法运行。请改用 `--pack` / `--check`。

### 3.17 版本兼容性

* 1.0 剧本包（`"format": 1` 且没有新的可选字段）仍可加载和游玩；1.1 的包可能
  无法在 1.0 引擎上加载。
* 存档记录剧本 `version`；更改版本会让该剧本的旧存档失效。要在内容更新间保留
  存档，请保持版本稳定，直到你确实想断开存档。
* `--version` 和 `--check` 打印 `1.1.0`；如果你看到 1.0.0，说明运行的是旧
  可执行文件——重新构建。

---

## 使用回放和帧调试

`--replay FILE` 以无界面方式运行真实会话，每行一个动作，并在最后打印 JSON
快照。它需要一个包和一个动作文件。注释（`#`）和空行会被忽略。

```text
# actions: one per line; text after a space is ignored
confirm
up
up
right
confirm
```

```powershell
.\build\glyphforge.exe mygame.zip --replay actions.txt --seed 7
```

有效的动作名：

| 动作 | 别名 |
| --- | --- |
| `up` | |
| `down` | |
| `left` | |
| `right` | |
| `confirm` | `enter`、`space` |
| `cancel` | `esc` |
| `menu` | `pause` |
| `pageup` | |
| `pagedown` | |
| `theme` | |
| `inventory` | |
| `skills` | |
| `achievements` | |

未知动作会以退出码 2 中止：

```text
error: unknown action "jump" (line 5)
```

（这个数字是到目前为止执行的动作数，不是物理文件行号：注释和空行不计数。）

回放的退出码：`0` 成功，`1` 包/脚本加载失败，`2` 用法错误（缺少包/动作文件、
无法打开动作文件、未知动作）。

### 快照告诉你什么

最后一行是紧凑 JSON。部分字段依赖上下文（例如 `dialogue` 只在 `dialogue`
状态出现）：

| 字段 | 含义 |
| --- | --- |
| `state` | `title`、`class_select`、`explore`、`dialogue`、`choice`、`battle`、`command_output`、`inventory`、`skills`、`achievements`、`stats`、`status`、`save_menu`、`load_menu`、`info`、`ending`…… |
| `map`、`x`、`y`、`facing` | 位置 |
| `playtime_ms` | 累计游玩时长 |
| `script_active` | 脚本是否仍在运行 |
| `exec_exit` | 上一次 `exec` 退出码（`-1` = 被阻止/从未运行） |
| `fs_ok` | 上次文件读/写是否成功 |
| `battle_active` | 战斗是否进行中 |
| `last_battle_rounds`、`last_battle_result` | 上一场战斗摘要（`win`/`flee`/`defeat`） |
| `battle_round`、`battle_damage_dealt`、`battle_damage_taken` | `battle_active` 时的实时战斗计数 |
| `dialogue`、`dialogue_speaker` | 当前对话（仅 dialogue 状态） |
| `choice_options`、`choice_selected` | 当前选项（仅 choice 状态） |
| `command`、`command_output`、`command_exit`、`command_blocked` | 命令面板内容（仅 command-output 状态） |
| `ending` | 结局消息（仅 ending 状态） |
| `player` | 名称、等级、hp/max_hp、mp/max_mp、atk、def、speed、gold、xp |
| `inventory`、`flags`、`toasts` | 游戏状态 |
| `progression` | `class`、`skill_points`、`learned_skills`、`equipment` |
| `party` | 队伍中的角色 id |
| `profile` | 周目数、总游玩时长、步数、战斗胜/负/逃、物品使用、死亡、成就 |
| `music` | 当前音乐名称 |

这是断言任务流程设置了正确 flag、战斗以 `win` 结束，或被拒绝的 `exec` 产生
`exec_exit: -1` 和 `command_blocked: true` 的最快方式。

### 帧

加上 `--frames` 可在初始状态之后以及每个动作之后打印完整的 100×30 文本画面：

```text
--- initial ---
...
--- step 1 confirm ---
...
--- step 2 up ---
...
```

帧的渲染与交互式画布完全一致（纯文本，每行去掉尾随空格）。引擎还会在回放中
强制即时文本，所以打字机效果和 `wait` 不会拖慢运行。可为文档截取真实画面或
比较布局。

### 可复现性

* `--seed N` 让战斗随机性、掉落、AI 随机目标和 `random()` 确定（`N=0` 表示
  随机种子）。
* 同样的包 + 回放 + 种子运行两次会产生相同的最终 JSON。
* `--frames` 不改变游戏逻辑。
* 危险权限除非传 `--trust`，否则会被拒绝。
* `--saves DIR` 隔离存档和档案；不带它时，回放会更新真实档案（游玩时长/
  成就）。测试请使用临时目录。

### 剧本的 QA 循环

```powershell
# 1. structure, references and script compilation
.\build\glyphforge.exe --pack mygame
.\build\glyphforge.exe --check mygame.zip

# 2. script execution and final state
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7

# 3. same, with visual frames
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_full.txt --trust --seed 7 --frames

# 4. denied-dangerous variant, to prove the fallbacks work
.\build\glyphforge.exe mygame.zip --replay tests\replay\mygame_oracle.txt --seed 7
```

如果回放停在错误状态，检查最后一帧：状态名会告诉你是否卡在 `dialogue`、
`choice`、`battle` 或 `command_output`，而快照的 `choice_options`、战斗计数和
`script_active` 通常能解释原因。补上缺失的 `confirm` 动作；记住选项要按确认键
才会推进，每个战术战斗回合需要 `confirm`（跳过/移动）+ `confirm`（动作）+
`confirm`（目标）。

### 手工检查包

`--check` 打印解析后的摘要（地图、脚本、物品、敌人、技能、职业、角色、成就、
遭遇），通常足以发现过期的打包。Windows PowerShell 中列出文件：

```powershell
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead((Resolve-Path mygame.zip))
$zip.Entries | ForEach-Object { "$($_.FullName)  $($_.Length)" }
$zip.Dispose()
```

当你怀疑 ZIP 布局、缺少 `scripts/` 条目或打包过期时很有用（ZIP 不会从源目录
自动重建——重新运行 `glyphforge --pack`）。

---

## 4. 诊断清单

出问题时，请收集：

1. `glyphforge --version`
2. 你运行的确切命令（包括 `--check`/`--replay`/`--pack`/`--trust`/`--saves`）
3. 完整的 `--check`（或 `PACK FAILED`）输出
4. 出错的那一帧（`--frames`）或问题前的一帧
5. 最终的 replay JSON 快照
6. 包清单（`--check` 摘要和/或上面的 ZIP 列表）
7. 对于危险功能：`game.json` 中的权限块，以及你是否使用了 `--trust`、
   `--deny-dangerous`，或在确认界面作了何回答

有了这些信息，几乎每个失败要么是明确指出文件和行号的校验消息，要么是帧中可见
的状态转换。
