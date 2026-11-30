# GFS 脚本语言参考（GlyphForge 1.1）

GFS（“GlyphForge Script”）是剧本的事件语言。包中的每个 `scripts/*.gfs` 文件都会
在剧本加载或校验时编译；脚本由地图（`npcs[].script`、`triggers[].script`、
`on_enter`）和 `call` 引用。

本参考记录 `src/game/script.cpp` 以及会话运行时
（`src/game/session_core.cpp`、`src/game/session_battle.cpp`、
`src/game/session_shell.cpp`）中实现的语言。相关页面：包/地图上下文见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)；战术战斗见
[combat.zh-CN.md](combat.zh-CN.md)；职业/技能/成就见
[progression.zh-CN.md](progression.zh-CN.md)；装备见
[inventory.zh-CN.md](inventory.zh-CN.md)；危险命令见
[security.zh-CN.md](security.zh-CN.md)。

## 1. 文件结构

* UTF-8 文本；LF 或 CRLF 行尾。接受开头的 UTF-8 BOM。
* 一行一条命令。**缩进会被忽略** —— 它只用于可读性。
* `#` 在**字符串字面量之外**开始注释；该行其余部分被忽略。没有块注释语法。
* 空行和只有注释的行被忽略。
* 命令是裸词（`say`、`jump`、`battle`）；id 是裸词；玩家可见文本用双引号。
* 标签是以 `::` 开头后跟 slug 名称的行。
* 包内脚本路径必须形如 `scripts/name.gfs` 且存在于包中。

脚本在执行越过最后一行、从顶层帧 `return` 或遇到 `end_game` 时结束。每个脚本都会
被完整编译，即使不可达；任何位置的语法错误都会导致加载/`--check` 失败。

### 1.1 字符串与转义

| 转义 | 结果 |
| --- | --- |
| `\"` | `"` |
| `\\` | `\` |
| `\n` | 换行 |
| `\t` | 制表符 |
| `\r` | 回车 |

其他转义都无效（`\x`、`\u`、`\'` 和结尾反斜杠都是编译错误）。字符串可以包含
UTF-8 和 `{}` 插值。

### 1.2 文本插值

玩家看到的每个文本都是**模板**：行执行时，`{expression}` 会被替换为表达式的值。

```gfs
say "Merchant" "You have {gold} gold, {player.name}."
notify "Quest started: {flag.quest_started}"
```

模板用于 `say` 文本、`choice` 提示、`notify`、`end_game`、`exec` 命令、
`read_file`/`write_file` 路径和 `write_file` 内容。它们**不**适用于命令 id、
`say` 的说话人或选项标签。

* `{{` 产生字面量 `{`，`}}` 产生字面量 `}`。
* 未闭合的 `{` 或 `{}` 内的错误表达式是编译错误。
* `{}` 内的表达式必须保持在一行内。
* 数字渲染为十进制整数，布尔为 `true`/`false`，字符串按原样。

## 2. 程序流程

### 2.1 标签与 `jump`

```
::label_name
```

标签是同一文件内的锚点；名称是 slug，且在脚本内必须唯一。`jump label` 在当前
脚本内移动执行位置。目标缺失是编译错误。标签允许在顶层和 `if` 块内，但**不**
允许在 `choice` 块内。跳入或跳出 `if` 块不受引擎作用域限制，因此除非你有意设计
控制流，否则请把标签放在顶层。

### 2.2 `call` 与 `return`

```gfs
call "scripts/common.gfs"
```

压入新的脚本帧；它返回后，执行从 `call` 之后继续。调用可以嵌套。被调用路径必须
存在。没有调用时执行 `return` 会结束当前脚本。

### 2.3 `if` / `elif` / `else` / `end`

```gfs
if flag.quest_started and not flag.quest_done
    say "Elder" "The ruins lie north."
elif gold >= 100
    say "Elder" "You are rich, but the ruins remain."
else
    say "Elder" "We have little to offer."
end
```

条件是完整表达式（[§4](#4-表达式)）；任何真值都通过。块可以嵌套；`elif`/`else`
不能跟在 `else` 之后；未闭合的块是编译错误。

### 2.4 `choice` / `option` / `endchoice`

```gfs
choice "Will you retrieve the Ember Shard?"
    option "I will find it." -> accept
    option "Not yet." -> decline
endchoice
```

* 每个 choice 支持 1 到 **4** 个选项。
* 标签是字面文本（无插值）；目标必须是同一脚本中的标签。
* 块内只允许出现 `option` 和 `endchoice` 行。
* 选择某个选项会**跳转到其目标标签**；执行绝不会越过 `endchoice` 继续。除非某个
  分支跳到那里，`endchoice` 之后的行是不可达的。

## 3. 命令

支持的命令集是固定的；其他命令都是编译错误（`unknown command "x"`）。凡有说明，
id 引用都会在编译期校验。

### `say`

```
say "text"
say "Speaker" "text"
```

显示对话框；两个字符串表示说话人 + 文本（都遵循相同的模板规则；说话人是字面量）。
文本会在框中换行；`--instant`/`--replay` 会跳过打字机效果。空文本会变成一个
空格。

### `choice` / `option` / `endchoice`

见 [§2.4](#24-choice--option--endchoice)。

### `jump`、`call`、`return`、`if` / `elif` / `else` / `end`

见 [§2](#2-程序流程)。

### `set`

```
set <target> = <expression>
```

给可写变量赋值（[§5.3](#53-set-目标与截断)）。

```gfs
set flag.quest_started = true
set gold = gold + 50
set var.damage = atk * 2 - 4
set player.name = "Ash Walker"
```

`=` 是赋值，`==` 是比较。存储的值保留其类型（数字/布尔/字符串）。

### `give`

```
give <item_id>
give <item_id> <count_expression>
```

增加数量为 `count`（默认 1）的物品，持有上限 9999。物品 id 必须已定义。数量是
运行时表达式。

```gfs
give potion 1
give potion {2 + 1}
give ether level - 1
```

### `take`

```
take <item_id>
take <item_id> <count_expression>
```

最多移除 `count`（默认 1）个；下限为 0（背包条目消失）。用于任务交付。

### `heal` / `restore` / `wait`

```
heal <expression>
restore <expression>
wait <milliseconds>
```

`heal` 增加当前 HP 并限制在 `0..max_hp`（负值会造成伤害直到 0）。`restore` 是
对应的 MP 操作。`wait` 暂停脚本执行 N 毫秒（在 `--instant`/`--replay` 中跳过）；
小于等于 0 的数量不做任何事。三者都要求表达式。

### `warp`

```
warp <map_id> <x> <y>
warp <map_id> <x> <y> <facing>
```

传送玩家。坐标是整数字面量，不是表达式；facing 为 `up`、`down`、`left`、`right`
（默认 `down`）。地图和目标地块在编译期校验（必须存在、在范围内、可行走）。

* `warp` **不会**运行目标地图的 `on_enter` 钩子，也不会在目标地块触发 `enter`
  触发器。
* 目标地图的音乐开始播放；状态变为探索；脚本其余部分继续执行。

### `music`

```
music <music_name>
music stop
```

排队一次背景音乐切换。名称必须存在于清单的 `music` 表中；`stop` 停止播放。
战斗会自动使用遭遇的 `music`（或 `battle` 曲目），并在结束后恢复之前的曲目。

### `battle`

```
battle <enemy_id>
battle <encounter_id>
```

开始**战术网格战斗**（[combat.zh-CN.md](combat.zh-CN.md)）。参数可以是单个敌人
id 或遭遇 id；编译器接受任一形式（否则报
`unknown enemy or encounter "x"`）。战斗结束后，执行在下一行继续，
`battle.result` 已设置。

```gfs
battle boar_ambush
if battle.result == "win"
    achievement boar_slayer
    notify "Won in {battle.rounds} rounds."
elif battle.result == "flee"
    notify "You escaped after {battle.rounds} rounds."
else
    warp field 2 2 down
    heal 999
end
```

### `end_game`

```
end_game
end_game "message"
```

显示结局界面（message 是可选的模板；默认 “The End.”），停止脚本，保存档案，并在
玩家确认后返回标题。在引擎中 `end_game` 前缀可以不带消息；但建议提供一条。

### `notify`

```
notify "text"
```

在屏幕顶部显示约 3.2 秒的非阻塞提示（最多叠 4 条）。文本是模板；脚本继续运行。

### `exec` —— 危险

```
exec "command"
```

运行 shell 命令，并在可滚动的**命令输出**面板中显示合并的 stdout/stderr。需要
`permissions.exec`，否则编译失败。面板打开期间脚本暂停；Enter/Esc 关闭后脚本
继续。`exec.exit` 接收退出码，被阻止或超时时为 `-1`。命令是模板（绝不要插入
不可信数据）。确切的进程语义、30 秒超时和 64 KiB 输出上限见
[security.zh-CN.md](security.zh-CN.md#3-exec-详解)。

### `read_file` —— 危险

```
read_file "<path>" -> var.<name>
read_file "<path>" -> flag.<name>
```

把普通文本文件（≤ 256 KiB）读入变量。需要 `permissions.files` 为 `"read"` 或
`"write"`。成功时目标变为字符串且 `fs.ok` 为 `true`；失败或被拒绝时目标变为
`""`，`fs.ok` 为 `false`，并弹出提示。路径是模板，按原样使用（除非绝对路径，
否则相对于引擎的工作目录）。

### `write_file` —— 危险

```
write_file "<path>" "<content>"
```

用模板内容创建/截断文件。需要 `permissions.files: "write"`。父目录必须已存在。
成功设置 `fs.ok = true`；失败/被拒绝设为 `false` 并显示提示。

**这些命令没有沙箱。** 拒绝权限会阻止它们；授予权限会让剧本获得玩家的文件/shell
访问权。使用前请阅读 [security.zh-CN.md](security.zh-CN.md)。

### `achievement`（1.1）

```
achievement <achievement_id>
```

在档案中解锁持久成就。id 必须存在。解锁是幂等的；新解锁会显示提示并保存档案。
若成就有 `parent`，则父成就必须已解锁，否则会弹出说明失败的提示且状态不变。见
[progression.zh-CN.md](progression.zh-CN.md#6-成就)。

### `set_class`（1.1）

```
set_class <class_id>
```

更改玩家职业。职业必须存在。该职业的 `skills` 加入已学技能集（与已有技能取并集），
重新计算派生属性并回满 HP/MP，同时弹出确认提示。由于 `progression.class` 存入
存档，更改会持久保留。

### `learn_skill`（1.1）

```
learn_skill <skill_id>
```

从技能树学习技能，消耗其 `cost` 点技能点。技能必须存在；运行时引擎会检查是否已
学会、前置条件（`requires`）、所需玩家等级和可用技能点。失败会以提示显示原因，
且不扣任何点数。成功会重算派生属性（被动加成）并显示提示。

### `gain_skill_points`（1.1）

```
gain_skill_points <expression>
```

增加技能点（只接受正数；≤ 0 被忽略）。增加时会显示提示。

### `equip`（1.1）

```
equip <item_id>
```

装备武器/护甲/饰品。编译期检查：物品必须存在且是装备物品
（否则报 `item "x" is not equipment`）。运行时物品必须在背包中；装备不会消耗它。
属性会重算并弹出提示。装备会替换该槽位中原有物品。

### `unequip`（1.1）

```
unequip <slot>
```

`slot` 为 `weapon`、`armor` 或 `accessory`（编译期校验）。清空槽位、重算属性并
弹出提示；若未装备任何物品，只弹出提示，不做其他事。

### `join` / `leave`（1.1）

```
join <actor_id>
leave <actor_id>
```

把可招募角色加入/移出队伍。角色 id 必须存在。队伍会被保存并用于战斗；加入已在
队伍中的角色会被忽略。`party_size` 把玩家计算在内，因此只有一名角色加入的队伍
报告为 2。

## 4. 表达式

表达式出现在 `if`/`elif` 条件、`set` 值、`give`/`take` 数量、
`heal`/`restore`/`wait` 数量、`random(...)` 参数、文本插值和危险命令模板中。

### 4.1 字面量与值

| 字面量 | 示例 | 说明 |
| --- | --- | --- |
| 整数 | `42`、`0` | 仅十进制；没有浮点数 |
| 字符串 | `"text"` | 与命令字符串相同的转义 |
| 布尔 | `true`、`false` | |
| 变量 | `gold`、`flag.quest_started`、`os` | 允许带点路径 |

运行时值是 `int64` 数字、布尔或字符串。缺失的 `flag.*`/`var.*` 变量按数字 `0`
读取。未知变量**名**在编译期被拒绝（`unknown variable "goldd"`），但拼错的合法
flag 名只是一个新的、未设置的 flag。

### 4.2 运算符与优先级

从低到高：

| 优先级 | 运算符 | 说明 |
| --- | --- | --- |
| 1 | `or` | 短路 |
| 2 | `and` | 短路 |
| 3 | `not` | 一元，右结合 |
| 4 | `==` `!=` `<` `<=` `>` `>=` | 链式解析自左向右 |
| 5 | `+` `-` | 任一侧为字符串时 `+` 做拼接 |
| 6 | `*` `/` `%` | 整数；除法向零截断 |
| 7 | 一元 `-` | |
| 8 | `( )` | 分组 |

没有一元 `+`，没有 `!` 运算符（用 `not`），没有三元运算符，表达式内不能赋值。
（敌人规则使用的独立 AI 条件迷你语言确实接受 `!`、`&&`、`||` 和 `=` —— 见
[combat.zh-CN.md](combat.zh-CN.md#8-ai-规则)。）

```gfs
if flag.quest_started and not flag.quest_done
if gold >= 20 and gold < 100
if os == "windows" or os == "linux"
set var.total = (atk + def) * 2
```

### 4.3 `random(min, max)`（1.1）

```
random(min, max)
```

返回**包含两端**范围内的均匀随机整数；两个参数都是表达式。若 `min > max`，引擎
会交换它们。生成器是会话 RNG，因此 `--seed N` 使运行确定。`random` 必须恰好有
两个参数（`random(min, max) takes exactly two arguments`）；其他函数名是编译错误
（`unknown function "time"`）。

```gfs
set var.roll = random(1, 6)
if random(1, 2) == 1
    notify "Heads."
else
    notify "Tails."
end
```

### 4.4 类型转换

* **真值**：数字 ≠ 0；布尔；非空字符串。
* **相等**：任一侧为字符串时双方按文本比较；两个布尔按布尔比较；否则按数字。
* **排序**：任一侧为字符串时按文本，否则按数字。
* **算术**使用数字：字符串为 `0`，布尔为 `1`/`0`。
* 除以/模以零得到 `0`。整数溢出按 `int64` 处理。

## 5. 变量

### 5.1 可读变量

| 名称 | 类型 | 含义 |
| --- | --- | --- |
| `hp` / `player.hp` | 数字 | 当前 HP |
| `max_hp` / `player.max_hp` | 数字 | 派生最大 HP |
| `mp` / `player.mp` | 数字 | 当前 MP |
| `max_mp` / `player.max_mp` | 数字 | 派生最大 MP |
| `atk` / `player.atk` | 数字 | 派生攻击 |
| `def` / `player.def` | 数字 | 派生防御 |
| `speed` / `player.speed` | 数字 | 派生速度（1.1，只读） |
| `gold` / `player.gold` | 数字 | 金币 |
| `level` / `player.level` | 数字 | 等级（会话内为 1..99） |
| `xp` / `player.xp` | 数字 | 经验值 |
| `name` / `player.name` | 字符串 | 玩家名 |
| `map` | 字符串 | 当前地图 id |
| `x`、`y` | 数字 | 玩家位置 |
| `os` | 字符串 | `"windows"`、`"linux"` 或 `"macos"` |
| `skill_points` | 数字 | 未花费的技能点（1.1） |
| `class` | 字符串 | 当前职业 id（可能为空）（1.1） |
| `party_size` | 数字 | 玩家 + 队伍角色（1.1） |
| `flag.<slug>` | 任意 | 持久 flag；未设置时为 `0` |
| `var.<slug>` | 任意 | 会话变量；未设置时为 `0` |
| `battle.result` | 字符串 | `"win"`、`"flee"`、`"defeat"`；首场已结束战斗之前为 `""` |
| `battle.rounds` | 数字 | 当前/上一场战斗的回合数（1.1） |
| `battle.damage_dealt` | 数字 | 当前/上一场战斗中队伍造成的伤害（1.1） |
| `battle.damage_taken` | 数字 | 当前/上一场战斗中队伍承受的伤害（1.1） |
| `exec.exit` | 数字 | 上次 `exec` 的退出码；执行前/被阻止/超时时为 `-1` |
| `fs.ok` | 布尔 | 上次 `read_file`/`write_file` 是否成功 |

说明：

* 战斗变量在战斗进行时读取实时值，结束后读取最终值。它们**不会**被保存。
* 玩家速度（`speed` / `player.speed`）在 1.1 中**可读**（派生速度），但它不是
  `set` 目标，因此不能直接修改。速度在内部影响先攻和派生属性。
* 只读名称不能赋值：`max_hp`、`max_mp`、`map`、`x`、`y`、`os`、`battle.*`、
  `exec.exit`、`fs.ok`、`skill_points`、`class`、`party_size`。
* `flag.<name>`/`var.<name>` 任何时候都合法；未设置的读为 `0`。

### 5.2 生命周期

* `flag.*` —— 持久，会保存，新游戏时清空。用于任务状态。
* `var.*` —— 会话临时；新游戏和每次读档时清空；不保存。
* 玩家属性、背包、成长信息（职业、技能点、已学技能、装备）以及队伍都属于存档。
* `exec.exit`、`fs.ok`、`battle.*` 仅限会话，新游戏时重置。

### 5.3 set 目标与截断

`set` 只接受以下目标（以及带 `player.` 前缀的形式）：

| 目标 | 截断到 | 说明 |
| --- | --- | --- |
| `hp` | `0 .. max_hp` | |
| `mp` | `0 .. max_mp` | |
| `gold` | `0 .. 9999999` | |
| `atk` | `0 .. 9999` | 直接覆盖；之后任何属性重算都会替换它 |
| `def` | `0 .. 9999` | |
| `level` | `1 .. 99` | **会重算派生属性**（不触发升级循环） |
| `xp` | `0 .. 9999999` | 本身不会触发升级 |
| `name` | 任意字符串 | 值的文本形式 |
| `flag.<slug>` | 任意值 | 数字/布尔/字符串 |
| `var.<slug>` | 任意值 | 数字/布尔/字符串 |

`max_hp`、`max_mp`、`map`、`x`、`y`、`os`、`battle.*`、`exec.exit`、`fs.ok`、
`skill_points`、`class`、`party_size` 都是只读的。把字符串赋给数字属性会赋入该
字符串的数字转换结果（`0`）。

```gfs
set hp = hp + 25
set gold = gold - 20
set flag.quest_done = true
set var.times_helped = var.times_helped + 1
set name = "Ash Walker"
```

## 6. 战斗结果与集成

`battle.result` 是战斗结束时设置的字符串，并保持到下一场战斗结束（不保存）：

| 值 | 含义 |
| --- | --- |
| `"win"` | 所有敌人被击败；已发放奖励 |
| `"flee"` | 队伍逃跑（Leave 行动或自动脱战） |
| `"defeat"` | 所有队伍单位倒下；HP 为 0，但没有游戏结束 |

战败**不会**结束游戏：脚本在 `battle.result == "defeat"` 时继续，因此务必处理
（通常是 `warp` 到安全处并 `heal 999`）。战斗后脚本在下一行继续；奖励已经发放并
弹出提示。`battle.rounds`、`battle.damage_dealt` 和 `battle.damage_taken` 描述
那场战斗。

```gfs
battle boar
if battle.result == "defeat"
    warp village 12 9 up
    heal 999
elif battle.result == "flee"
    notify "You slip away after {battle.rounds} rounds."
else
    set flag.boar_defeated = true
    notify "Damage dealt: {battle.damage_dealt}; taken: {battle.damage_taken}."
end
```

遭遇也可以禁止逃跑（`can_flee: false`）；此时 Leave 行动总是失败。见
[combat.zh-CN.md](combat.zh-CN.md)。

## 7. AI 条件

敌人 AI 规则使用自己的小型条件语言（实现在 `battle.cpp` 中），而不是 GFS 表达式
解析器。它支持数字、括号、比较、`and`/`or`/`not`（也支持 `&&`/`||`/`!`）以及
以下变量：`self.hp`、`self.max_hp`、`self.mp`、`self.max_mp`、`self.hp_pct`、
`self.mp_pct`、`target.hp`、`target.max_hp`、`target.mp`、`target.max_mp`、
`target.hp_pct`、`target.mp_pct`、`distance`、`round`、`allies_alive`、
`enemies_alive`、`true`、`false`。AI `when` 表达式**不**由 `--check` 校验：如果
运行时解析失败，该规则会被跳过。完整的语法、百分比取整和行动语义见
[combat.zh-CN.md](combat.zh-CN.md#8-ai-规则)。

## 8. 错误与限制

### 8.1 编译期错误

编译会为每个失败文件报告 `scripts/name.gfs:line: message`。示例（已针对引擎
验证）：

```text
scripts/elder.gfs:1: unclosed block (missing end/endchoice)
scripts/elder.gfs:7: unknown command "shout"
scripts/elder.gfs:12: invalid set target "max_hp"
scripts/elder.gfs:3: jump target "nowhere" does not exist
scripts/elder.gfs:4: choice target "missing" does not exist
scripts/extra.gfs:1: unknown variable "spd"
scripts/extra.gfs:1: say text: unknown variable "goldd"
scripts/extra.gfs:1: script uses exec but game.json does not request permissions.exec
scripts/extra.gfs:1: script uses write_file but game.json does not request permissions.files = "write"
```

`--check` 会在 `SCRIPT CHECK FAILED` 下打印这些错误并以 1 退出；交互式加载会显示
`SCRIPT ERROR` 界面。

### 8.2 运行时错误

如果世界状态不一致（未知地图/label、缺少已编译脚本等），已编译脚本在运行时仍可能
失败。引擎会中止脚本，显示提示 `Script error: <message>`，清空脚本栈并返回探索。
运行时错误不会使引擎崩溃。

每次脚本运行有 **200 000 条已执行指令**的保护上限。GFS 没有 `while`；循环通过向
后 `jump` 编写，并且必须在某处让出（`say`、`choice`、`wait`、`battle`、`exec`……）
以避免触发上限。

### 8.3 限制

* 包内 `.gfs` 源文件总量 ≤ 8 MiB。
* 脚本数量除 ZIP 限制外没有单独上限。
* `end_game` 立即停止脚本；不要依赖其后的命令。
* 长对话会在框中换行；段落请使用 `\n`。

## 9. 完整已验证脚本

以下脚本属于用 GlyphForge 1.1 打包并校验过的文档示例包（`--pack` +
`--check`）。地图上下文：一个双地图剧本，`field` 上有 Elder NPC，并有两个职业。

`scripts/intro.gfs`（地图 `on_enter` 钩子）：

```gfs
# scripts/intro.gfs - 起始地图首次进入时运行。
if flag.intro_seen
    return
end
set flag.intro_seen = true
achievement first_steps
say "Narrator" "Welcome, {player.name}. You carry {gold} gold and {skill_points} skill points."
notify "Tip: E opens the inventory, K the skill tree, Y the achievements."
```

`scripts/elder.gfs`（选项、战术战斗、1.1 命令、战斗变量）：

```gfs
# scripts/elder.gfs - 文档示例中的任务发布者。
if flag.boar_done
    say "Elder" "The trail is quiet now. The boar will trouble us no more."
    return
end

say "Elder" "A huge boar blocks the forest trail. Will you deal with it?"
choice "What will you do?"
    option "Fight the boar." -> fight
    option "Ask about skills." -> skills
    option "Leave." -> leave
endchoice
jump leave

::fight
battle boar_ambush
if battle.result == "defeat"
    warp field 2 2 down
    heal 999
    say "Elder" "We carried you back. Rest, then try again."
elif battle.result == "flee"
    notify "You fled the ambush after {battle.rounds} round(s)."
else
    set flag.boar_done = true
    achievement boar_slayer
    give potion 1
    notify "Won in {battle.rounds} rounds. Dealt {battle.damage_dealt}, took {battle.damage_taken}."
end
return

::skills
gain_skill_points 1
learn_skill cleave
give ash_cloak 1
equip ash_cloak
unequip armor
join lyra
notify "Class {class}, party {party_size}, {skill_points} skill points left."
return

::leave
say "Elder" "Steel and nerve, friend. Come back with both."
return
```

一个命令覆盖脚本，使用了除危险的 `exec`/`read_file`/`write_file` 之外的每个 1.1
命令（它从不被调用，但所有脚本都会被编译，因此它已由 `--check` 验证）：

```gfs
# scripts/kitchen_sink.gfs - 仅用于编译覆盖 1.1 命令集。
# 它从不被调用；包内每个脚本都会由 --check 编译。

::start
say "Narrator" "A template with {{literal braces}} and {player.name}."
say "Line two"
notify "notify {gold}"
wait 10
heal 5
restore 5
give potion 1
take potion 1
set flag.touch = true
set var.count = 1
set name = "Renamed"
if var.count >= 1 and not flag.touch == false
    call "scripts/helper.gfs"
elif random(1, 6) == 6
    notify "Lucky."
else
    notify "Ordinary."
end
choice "Pick one."
    option "One" -> one
    option "Two" -> two
endchoice
jump one

::one
music theme
battle boar
battle boar_ambush
achievement first_steps
set_class mage
learn_skill firebolt
gain_skill_points 2
equip spark_wand
unequip weapon
join lyra
leave lyra
warp camp 2 3 up
end_game "Done: {battle.result} after {battle.rounds} rounds."

::two
say "Narrator" "Two."
return
```

更多模式 —— 商店、门禁、过场、一次性触发器、可移植 `exec` 和文件 I/O —— 见
[cookbook.zh-CN.md](cookbook.zh-CN.md)。从地图引用脚本的包级规则见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md#4-地图文件)。
