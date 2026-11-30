# GlyphForge 示例剧本

本目录包含两套完整、可游玩的 1.1 剧本源文件和引擎加载的已打包 `.zip`：

| 包 | 源目录 | 主题 | 内容 |
| --- | --- | --- | --- |
| `emberfall.zip` | `emberfall/` | 深色 | 3 张地图、5 个 NPC、一条完整任务线、2 个职业、9 技能树、8 件物品（3 个装备槽）、4 节点成就树、1 名可招募角色、2 场战术遭遇、`exec` 演示、5 首音乐 |
| `tutorial.zip` | `tutorial/` | 浅色 | 1 张地图、1 个 NPC、1 个职业、2 个技能、3 件物品、3 节点成就树、1 场 2 敌人的战术遭遇、引导教学与结局 |

两个包都是自包含的：`game.json`、`maps/*.json`、`scripts/*.gfs` 和
`music/*.wav`。你要编辑的是剧本源目录；zip 是为方便而提交的构建产物。请用引擎
重新打包（见[重新打包](#重新打包)）；Python 已不再是工作流的一部分。

## 示例在 1.1 中展示了什么

* **颜色** — 每张地图都为图例地块定义 `fg`/`bg`，NPC/物品/敌人都有颜色，两份
  清单都定义了完整的 `ui.palette`（包括战斗界面使用的 range/area/grid 角色）。
  Emberfall 是深色灰烬调色板，双线边框、地图边框和自定义 `title_art`；教程则
  是明亮的花园调色板，单线边框。
* **职业 + 技能树** — Emberfall 有两个职业可选（`warrior`、`mage`）；教程有
  一个初始职业。技能带有 `kind`、`target`、`shape`
  （single/radius/line/cross）、range/area/power/mp/cooldown/level/cost 以及
  技能树前置条件。
* **装备** — `weapon` / `armor` / `accessory` 物品带属性加成；玩家开局即装备
  一把武器，脚本会再给予/装备更多装备，商店也使用相同的 `equip` 命令。
* **成就** — 带根节点、子节点和隐藏节点的成就树，由脚本中的
  `achievement <id>` 解锁，并显示在 `Y` 界面。
* **队伍** — Emberfall 的法师 `lyra` 在 Boss 战前通过 `join lyra` 加入队伍，
  使那场战斗变成 3 对 3 的战术战斗。
* **战术战斗** — 脚本 `battle <encounter-id>` 启动多对多网格战斗，带地形、
  先攻、移动、射程、技能、物品、防御/逃跑，以及每个敌人各自的 JSON AI。
* **自定义界面** — `borders`、`map_frame`、`dialogue_position`、HUD/提示/
  游玩时长开关、`cursor_glyph`、`title_art` 和调色板都来自清单，另外探索模式
  还支持鼠标悬停/点击移动。

## 操作

| 按键 | 操作 |
| --- | --- |
| 方向键 / `WASD` | 移动；在菜单和战斗中移动光标 |
| `Enter` / `Space` | 确认、交谈、推进对话、确认战斗动作 |
| `Esc` | 暂停菜单 / 取消 / 跳过战斗移动阶段 |
| `E` | 背包与装备（确认键使用药水或装备/卸下） |
| `K` | 技能树（确认键花费技能点学习可学技能） |
| `Y` | 成就树 |
| `T` | 切换深色/浅色主题 |
| `PageUp` / `PageDown` | 滚动长列表 |
| 鼠标 | 悬停地图格即高亮，点击则通过 BFS 自动走过去 |

战斗操作：你的单位从移动阶段开始——方向键移动光标，`Enter` 走到光标处；若
光标在你自己的单位上，则跳过移动。随后打开动作菜单（默认选中 Attack；用上下键
选择 Skills、Items、Defend 或 Leave），`Enter` 确认目标，`Esc` 返回上一级。
敌方单位会在短暂延迟后自动行动。

## Emberfall —— “灰烬小传”

一段 10–20 分钟的短篇 RPG 演示，有开场、任务、Boss 和结局。`theme` 为
`dark`；调色板绘制出灰褐色的边框、金色的标题、绿色的 NPC、红色的敌人和蓝色的
MP。`language` 为 `en`。

### 职业与初始技能

选择 **New Game** 后，职业选择界面会提供两个职业（Warrior 是第一项）：

| 职业 | 字符 / 颜色 | 相对基础值的加成 | 每级成长 | 移动 / 射程 | 初始技能 |
| --- | --- | --- | --- | --- | --- |
| `warrior` | `W` `#e0a050` | HP +15、ATK +4、DEF +3、SPD +1 | HP +8、MP +2、ATK +2、DEF +2 | 4 / 1 | `slash` |
| `mage` | `M` `#80a0ff` | MP +15、ATK +1、SPD +2 | HP +4、MP +6、ATK +2、DEF +1、SPD +1 | 3 / 3 | `firebolt` |

玩家初始为 1 级，基础 HP 60、MP 20、ATK 8、DEF 4、SPD 5，30 金币、2 瓶药水、
**1 个技能点**，并装备着 `rusty_sword`。接受任务时，Elder Maeve 会再给 1 个
技能点。

### 技能树（`game.json` 中全部技能 id）

| 技能 | 类型 / 目标 / 形状 | 花费 | 等级 | 前置 | 效果 |
| --- | --- | --- | --- | --- | --- |
| `slash` | 主动 / 敌方 / 单体 | 1 | 1 | — | 威力 4，射程 1，无 MP 消耗 |
| `cleave` | 主动 / 敌方 / 半径 1 | 1 | 1 | `slash` | 威力 3，射程 1，4 MP，冷却 1 —— 命中一簇敌人 |
| `toughness` | 被动 / 自身 | 1 | 1 | `slash` | +10 最大 HP，+2 DEF |
| `firebolt` | 主动 / 敌方 / 单体 | 1 | 1 | — | 威力 6，射程 3，3 MP |
| `mend` | 主动 / 友方 / 单体 | 1 | 1 | `firebolt` | 治疗 12，射程 3，5 MP，冷却 1 |
| `ember_lance` | 主动 / 敌方 / 直线 | 2 | 2 | `firebolt` | 威力 5，射程 3，范围 1，6 MP，冷却 2 |
| `cinder_cross` | 主动 / 地块 / 十字 | 1 | 2 | `firebolt` | 威力 3，射程 3，十字半径 1，6 MP，冷却 2 |
| `spark` | 主动 / 敌方 / 单体 | — | 1 | — | Cinder Wisp 的攻击，威力 3，射程 2，1 MP |
| `ash_nova` | 主动 / 敌方 / 半径 1 | — | 1 | — | Warden 的攻击，威力 3，射程 1，3 MP |

`spark` 和 `ash_nova` 是敌人技能；其余七个会作为可学习/锁定的节点出现在 `K`
界面（职业技能自动学会）。两者合起来，这棵树覆盖了所有目标类型（`enemy`、
`ally`、`self`、`tile`）和所有形状（`single`、`radius`、`line`、`cross`）。

### 物品与装备

| 物品 id | 类型 | 效果 / 加成 | 价格 |
| --- | --- | --- | --- |
| `potion` | 治疗 | +25 HP | 20 |
| `greater_potion` | 治疗 | +50 HP | 45 |
| `mana_draught` | 法力 | +15 MP | 25 |
| `ember_shard` | 关键物品 | 任务物品 | — |
| `rusty_sword` | 武器 | +2 ATK（初始武器，已装备） | 25 |
| `iron_sword` | 武器 | +4 ATK（Dell 出售） | 45 |
| `ash_cloak` | 护甲 | +2 DEF，+5 最大 HP（隐藏的森林宝箱） | 40 |
| `ember_amulet` | 饰品 | +5 最大 MP，+1 SPD（Warden 的遗物） | 60 |

脚本用 `equip <id>` 装备物品（也有 `unequip <slot>`）。在 `E` 界面中，确认键
会装备/卸下选中的装备，或使用消耗品。

### 成就树

| Id | 父节点 | 隐藏 | 解锁方式 |
| --- | --- | --- | --- |
| `first_steps` “First Steps” | —（根节点） | 否 | 首次抵达时由 `scripts/village_enter.gfs` 解锁 |
| `boar_slayer` “Boar Slayer” | `first_steps` | 否 | 在 `scripts/forest_battle.gfs` 中赢得 `boar_ambush` |
| `warden_felled` “Warden Felled” | `first_steps` | 否 | 在 `scripts/ruins_boss.gfs` 中赢得 `warden_fight` |
| `ash_walker` “Ash Walker” | `first_steps` | 是 | 隐藏宝箱触发器 `scripts/forest_cache.gfs` |

### 队伍角色

`lyra` —— **Lyra**，字符 `L`，颜色 `#80c0ff`，职业 `mage`，1 级，
HP 26 / MP 20 / ATK 3 / DEF 1 / SPD 8，技能 `firebolt` + `mend`，
描述为 "A young Emberfall mage who followed the ash trail north."
`ruins_boss.gfs` 脚本会调用 `join lyra`，因此她会参加 Warden 战（之后也会保留
在存档中）。

### 战术遭遇

| 遭遇 id | 名称 | 敌人 | 地形 | 逃跑 / 脱战距离 |
| --- | --- | --- | --- | --- |
| `boar_ambush` | Ashen Ambush | `boar` | 14×8，四块柱状障碍 | 允许 / 7 |
| `warden_fight` | The Warden | `warden`、`wisp`、`wisp` | 14×8，四块柱状障碍 | 允许 / 8 |

敌人属性与自定义 AI 规则（`when` 表达式使用 `self.hp_pct`、`distance` 等）：

| 敌人 id | HP / MP / ATK / DEF / SPD / MOVE / RANGE | 技能 | AI 规则 |
| --- | --- | --- | --- |
| `boar` | 34 / 0 / 6 / 3 / 4 / 3 / 1 | — | `distance > 1` → 向最近目标移动；攻击最近目标 |
| `warden` | 40 / 9 / 9 / 3 / 4 / 3 / 1 | `ash_nova` | `distance > 1` → 向最近目标移动；`self.hp_pct < 50` → 对最近目标使用 `ash_nova`；攻击最近目标 |
| `wisp` | 10 / 5 / 3 / 1 / 6 / 3 / 2 | `spark` | `self.hp_pct < 30` → 逃跑；`distance > 2` → 向最近目标移动；对最弱目标使用 `spark`；攻击最近目标 |

脚本用 `battle boar_ambush` / `battle warden_fight` 启动它们。战斗结果保存在
`battle.result`（`win` / `defeat` / `flee`）；战败会把队伍传送回家并治疗，逃跑
则返回地图——任务仍可继续完成。

### 任务流程

1. **村庄（起点 12,9，面朝上）。** `New Game` 打开职业选择界面；选择 Warrior
   或 Mage。`scripts/village_enter.gfs`（地图 `on_enter`，由 `flag.intro_seen`
   防重）讲述故事、解锁 `first_steps` 并讲解操作。
2. **与 Elder Maeve（10,5）交谈。** 她说明 Warden 偷走了 Ember Shard。一个选项
   提供*接受* / *拒绝*；接受会设置 `flag.quest_started`，打开关隘大门
   （`flag.gate_open`），给予一瓶药水、10 金币和一个技能点。
3. **可选的村庄支线。** 商人 Dell（15,5）是脚本编写的商店（`if gold >= 45`：
   Iron Sword 45g，或 20g 的药水；买下剑会自动装备）。村民 Rowan（14,9）对灰烬
   发表评论。守门人（11,2）讲解大门。Oracle（8,8）演示危险但沙箱化的 `exec`
   权限。
4. **北门（12,0）。** 触发器检查 `flag.quest_started and flag.gate_open`，然后
   传送到 Ashen Woods 的 (8,12)；任务开始前，它只会提示 Elder Maeve 可以打开
   大门。
5. **Ashen Woods。** (4,6) 的隐藏宝箱是一次性拾取：一瓶 Greater Potion、
   `ash_cloak`（自动装备）以及隐藏成就 `ash_walker`。向北走会触发 (8,9) 的
   一次性 `boar_ambush` 触发器。战败会把玩家传送回村庄并治疗；这次一次性伏击
   不会重复，但任务仍可继续。
6. **Sunken Ruins。** 森林北出口 (8,0) 通往遗迹入口 (10,13)。沿着仪式大道向上
   走到 (10,4) 的 Warden：Lyra 通过 `join lyra` 加入队伍，随后
   `warden_fight` 开始 3 对 3 战斗。获胜可获得 `ember_shard` +
   `ember_amulet`（自动装备），设置 `flag.warden_defeated` /
   `flag.ember_shard_taken` 并解锁 `warden_felled`。战败会传送回家并治疗；
   Boss 触发器会重复。
7. **回到 Elder Maeve 身边。** 她收下碎片，支付 50 金币和 2 瓶 Greater Potion，
   设置 `flag.quest_done`，切换到标题音乐，并用一段收尾文字调用 `end_game`。

坐标（全程步行）：

| 地图 | 尺寸 | 说明 |
| --- | --- | --- |
| `village` | 25×13 | 起点 (12,9)；长者 (10,5)；商人 (15,5)；守卫 (11,2)；Oracle (8,8)；Rowan (14,9)；大门触发器 (12,0) → 森林 (8,12) |
| `forest` | 25×15 | 传送落点 (8,12)；野猪触发器 (8,9) 一次性；隐藏宝箱触发器 (4,6) 一次性；出口 (8,14) → 村庄 (12,1)；出口 (8,0) → 遗迹 (10,13) |
| `ruins` | 21×15 | 传送落点 (10,13)；Warden 触发器 (10,4)；出口 (10,14) → 森林 (8,1) |

### 战斗提示

* 当目标已经在射程内时，在自己所在的格子上按 `Enter` 可跳过移动——第一场战斗
  的第一回合，野猪离你只有一格。
* 动作菜单默认记住 `Attack`；按 `Down` 可到达 Skills、Items、Defend 和 Leave。
* `Defend` 会把你下次行动前受到的伤害减半；当每个存活队员与所有存活敌人的距离
  都大于 `escape_distance` 时，`Leave` 自动成功，否则是 50% 的概率判定。
* 多对多：敌人和队伍的回合按速度降序结算；Lyra（SPD 10）在 Warrior 和 wisp
  之前行动。
* 战士在敌人聚集时想用 `cleave`（半径 1）；法师想用远程 `firebolt`，并给受伤
  的队友 `mend`。技能点来自升级、Elder Maeve 的奖励和脚本里程碑。
* 装备很重要：Ash Cloak（+2 DEF，+5 HP）和 Ember Amulet（+5 MP，+1 SPD）是
  免费的任务奖励；Iron Sword 是商店升级品。

### 危险权限

`game.json` 声明了 `"permissions": { "exec": true }`，因为 Oracle 会运行
`exec "echo Hello from Emberfall!"`（可移植：`echo` 在 `cmd.exe` 和 `/bin/sh`
中都存在）。引擎在加载时请求同意。如果玩家拒绝，`exec.exit` 会变成 `-1`，
Oracle 的脚本走无害的兜底分支——剧本中没有任何其他部分依赖 shell。

### 音乐

| 名称 | 文件 | 氛围 |
| --- | --- | --- |
| `title` | `music/title.wav` | 阴郁的 D 自然小调 |
| `village` | `music/village.wav` | 温暖的 C 大调圆舞曲 |
| `forest` | `music/forest.wav` | 神秘的 A 多利亚调式 |
| `ruins` | `music/ruins.wav` | 不祥的 D 和声小调 |
| `battle` | `music/battle.wav` | 激昂的 E 小调 |

## 教程 —— “First Steps”（第一步）

`theme` 为 `light`（明亮的花园调色板：奶油色面板上的深色墨迹、绿色草坪、温暖的
小路）。这张唯一的草原地图逐一教学每个核心创作功能，脚本也写成带注释的示例：

* `scripts/garden_enter.gfs` —— 由 `flag.intro_seen` 防重的 `on_enter` 开场；
  教学方向键、鼠标点击移动、`E`/`K`/`Y`，并解锁 `first_steps`；
* `scripts/guide.gfs` —— 一个 NPC、一个对话选项、战斗提示，以及打败史莱姆后
  的 `end_game`；
* `scripts/grass_battle.gfs` —— 可重复的 `slime_pair` 战术遭遇（两个带 AI 的
  敌人）及 `battle.result` 处理；获胜解锁 `slime_whisperer` 并给予一瓶药水；
* `scripts/flowerbed.gfs` —— 一次性拾取：`sun_hat` 护甲（用 `equip sun_hat`
  装备）和 `flower_picker` 成就。

教程内容 id：

| 类型 | Id |
| --- | --- |
| 职业 | `gardener`（字符 `G`，`#207020`；HP +5、MP +10、ATK +1、DEF +2、SPD +1；移动 3，射程 2；初始技能 `thorn`） |
| 技能 | `thorn`（主动 敌方 单体，射程 2，威力 3，1 MP）、`heal_leaf`（主动 自身治疗 10，4 MP，冷却 1，前置 `thorn`） |
| 物品 | `potion`（+25 HP）、`wooden_trowel`（武器 +1 ATK，初始并已装备）、`sun_hat`（护甲 +1 DEF） |
| 成就 | `first_steps`（根节点）、`flower_picker`、`slime_whisperer`（均为子节点） |
| 敌人 | `slime`：HP 12 / ATK 3 / DEF 1 / SPD 3 / 移动 3 / 射程 1，AI 为 `distance > 1` → 向最近目标移动，否则攻击最近目标 |
| 遭遇 | `slime_pair` —— 两个 `slime`，14×8 开阔花园网格，允许逃跑，脱战距离 7 |

起点 (4,6)；Guide 站在 (6,4)，高草战斗触发器在 (4,2)，一次性花坛拾取在 (10,5)。
教学流程为：开场 → Guide → 选项 → 高草 → `slime_pair` 战斗 → 回到 Guide →
`end_game`。

## 回放（无界面验证）

引擎可以回放脚本化输入并打印机器可读的最终快照。已提交的回放位于
`tests/replay/`：

```sh
# Emberfall: full quest -> title screen, flags.quest_done=true
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --seed 7 --trust

# Tutorial: full lesson -> title screen, flags.slime_beaten=true
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3

# Oracle exec demo: with --trust exec.exit is 0; without it exec.exit is -1 and
# the script takes its fallback branch (both end in the explore state)
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7 --trust
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7

# Optional UI tour: class select, inventory/equipment, skill tree, achievements
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\ui_tour_emberfall.txt --seed 7
```

回放文件每行一个动作（`up`、`down`、`left`、`right`、`confirm`、`cancel`、
`menu`、`pageup`、`pagedown`、`theme`、`inventory`、`skills`、`achievements`）；
以 `#` 开头的行是注释。调试时加上 `--frames` 可在每一步之后打印纯文本帧（上面的
检查不需要它）。

## 重新打包

在仓库根目录下，只用引擎（无需 Python）：

```sh
# Linux/macOS
./build/glyphforge --pack games/emberfall
./build/glyphforge --pack games/tutorial
./build/glyphforge --check games/emberfall.zip
./build/glyphforge --check games/tutorial.zip
```

```bat
REM Windows
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
```

`--pack <source-dir>` 会校验源目录（严格 JSON、地图矩形与图例、实体位置/引用、
脚本编译、WAV 头、危险权限声明），在源目录旁构建确定性的 ZIP
（`games/emberfall.zip`、`games/tutorial.zip`）并打印文件数。用
`--out <file.zip>` 可写到别处。`--check` 对已打包的 `.zip` 执行与引擎运行时
相同的校验。

1.1.0 提交的 `.zip` 大小约为 1.29 MiB（`emberfall.zip`）和 270 KiB
（`tutorial.zip`）；其中 WAV 音乐占了大头。
