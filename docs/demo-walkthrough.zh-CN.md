# 示例流程：Emberfall 与 First Steps

GlyphForge 1.1 自带两个完整、可游玩的剧本，既有源目录也有已打包的 `.zip`：

| 包 | 源目录 | 主题 | 内容 |
| --- | --- | --- | --- |
| `games/emberfall.zip` | `games/emberfall/` | 深色 | 3 张地图、5 个 NPC、一条完整任务线、2 个职业、9 技能树、8 件物品（3 个装备槽）、4 节点成就树、1 名可招募队员、2 场战术遭遇（含一场 3 对 3 Boss 战）、`exec` 权限演示和 5 首音乐。 |
| `games/tutorial.zip` | `games/tutorial/` | 浅色 | 1 张地图、1 个 NPC、1 个职业、2 个技能、3 件物品、3 节点成就树、引导教学和一场 2 敌人的战术战斗。 |

两个包都是自包含的（`game.json`、`maps/*.json`、`scripts/*.gfs`、
`music/*.wav`）。你要编辑的是源目录；`.zip` 文件是构建产物。用引擎校验并重新
打包——不需要 Python：

```powershell
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip

# after editing the source trees:
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
```

Emberfall 的 `--check` 会报告 `DANGEROUS (exec or file access requested)`，
因为其中有 Oracle 演示；教程则是 `safe`。

运行示例：

```powershell
.\build\glyphforge.exe games\emberfall.zip     # the full game
.\build\glyphforge.exe games\tutorial.zip      # the guided lesson
```

不带参数的剧本选择器会从 `./games/` 列出两者。

下面的画面是从随附包中真实截取的 `--frames` 输出（100×30 画布，去掉行尾空格，
裁剪到有意义的行）。

---

# Emberfall —— “灰烬小传”

一段 10–20 分钟的 RPG 演示，包含开场、任务、两场战术战斗和结局。`theme` 为
`dark`，使用自定义灰烬调色板：棕灰色边框、金色标题、绿色 NPC、红色敌人、
蓝色 MP、单个地图边框和 5 行自定义 `title_art`。

## 职业

New Game 会打开职业选择界面（Emberfall 定义了两个职业）：

| 职业 | 字符 / 颜色 | 相对基础值的加成 | 每级成长 | 移动 / 射程 | 初始技能 |
| --- | --- | --- | --- | --- | --- |
| `warrior` | `W` `#e0a050` | HP +15、ATK +4、DEF +3、SPD +1 | HP +8、MP +2、ATK +2、DEF +2 | 4 / 1 | `slash` |
| `mage` | `M` `#80a0ff` | MP +15、ATK +1、SPD +2 | HP +4、MP +6、ATK +2、DEF +1、SPD +1 | 3 / 3 | `firebolt` |

```text
      ╔  CHOOSE YOUR CLASS  ═════════════════════════════════════════════════════════════════╗
      ║ W Warrior                      Warrior                                               ║
      ║ M Mage                         Level 1: HP 75  MP 20  ATK 12  DEF 7                  ║
      ║                                SPD 6   MOV 4   RNG 1                                 ║
      ║                                Bonuses: HP +15  MP +0  ATK +4  DEF +3  SPD +1        ║
      ║                                Per level: HP +8  MP +2  ATK +2  DEF +2  SPD +0       ║
      ║                                Starting skills: Slash                                ║
      ║                                Ash and iron. High health, heavy hits and a cleaving  ║
      ║                                strike that hits a whole cluster of foes.             ║
      ║ Up/Down select   Enter begin   Esc back                                              ║
      ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

职业选择预览显示基础属性加职业加成。开局后还会加上初始装备的剑（随后 Status
界面会为 Warrior 显示 ATK 14：基础 8 + 职业 4 + 剑 2）。

## 任务流程

1. **村庄（起点 12,9，面朝上）。** 选择职业后，地图的 `on_enter` 脚本
   （`scripts/village_enter.gfs`，由 `flag.intro_seen` 防重）播放四行开场、
   解锁根成就 *First Steps* 并讲解操作。裁剪后的探索画面：

   ```text
      Emberfall  ·  Ember Village  (12, 9)                  Wanderer Lv1 HP 75/75 MP 20/20 30G 0m 01s
   ┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
   │  Achievement unlocked: First Steps!                                                              │
   │                                    ████████████=████████████                                     │
   │                                    █···········=···········█                                     │
   │                                    █··▓·······G=········▓··█                                     │
   │                                    █····≈······=···········█                                     │
   │                                    █······=========········█                                     │
   │                                    █····=====E====M====····█                                     │
   │                                    █···········=···········█                                     │
   │                                    █···········=···········█                                     │
   │                                    █···===·O···=·····===···█                                     │
   │                                    █···········@·R·········█                                     │
   │                                    █··▓········=········▓··█                                     │
   │                                    █···········=···········█                                     │
   │                                    █████████████████████████                                     │
   └──────────────────────────────────────────────────────────────────────────────────────────────────┘
     Facing up  ·  (12, 9)  WASD/Arrows move   Enter interact   E inventory   K skills   Y achievements ...
   ```

2. **与 Elder Maeve（10,5）交谈。** 向上/左走到广场，面向她并按确认键。她说明
   Warden 偷走了 Ember Shard，并给出一个选项（*接受* / *拒绝*）。接受会设置
   `flag.quest_started`、`flag.gate_open`，给予一瓶药水、10 金币和 **1 个技能
   点**（按 `K` 花费），并在开场未解锁时解锁 *First Steps*。

   ```text
   ╔════════════════════════════════════════════════════════════════════════════════════════════════╗
   ║  Elder Maeve                                                                                   ║
   ║  Then take this potion, a little coin and a point of insight. The old pass gate is open now.   ║
   ╚════════════════════════════════════════════════════════════════════════════════════════════════╝
   ```

3. **可选的村庄支线。**
   | NPC | 位置 | 内容 |
   | --- | --- | --- |
   | 商人 Dell | (15,5) | 脚本编写的商店：Iron Sword 45g（自动装备）或 20g 的药水。 |
   | 守门人 | (11,2) | 讲解北面关隘的关闭/开启状态。 |
   | Oracle | (8,8) | 危险 `exec` 演示（见下文）。 |
   | 村民 Rowan | (14,9) | 任务前后会变化的氛围对话。 |

4. **北门（12,0）。** 触发器 `north_gate` 检查
   `flag.quest_started and flag.gate_open`；开启时会提示并传送到 Ashen Woods 的
   (8,12)。任务开始前，它只会提示 Elder Maeve 可以打开大门。

5. **Ashen Woods。** **(4,6)** 的隐藏宝箱是一次性拾取：一瓶 Greater Potion、
   `ash_cloak` 护甲（自动装备）和隐藏成就 *Ash Walker*。向北走踏上 **(8,9)**
   会启动一次性 `boar_ambush` 战术遭遇。战败会把玩家传送回家并治疗；这次一次性
   伏击不会重复，但任务仍可继续。逃跑则返回小径。

   ```text
    Battle: Ashen Ambush                                                                       Round 1
    ┌──────────────┐ ┌ Status ───────────────────────────────────────────────────────────────────────┐
    │              │ │Turn order: @ b                                                                │
    │              │ │───────────────────────────────────────────────────────────────────────────────│
    │    ##   ##   │ │@ Wanderer 80/80 HP 20/20 MP                                                   │
    │      @b      │ │b Ashen Boar 34/34 HP 0/0 MP                                                   │
    │              │ │                                                                               │
    │    ##   ##   │ │                                                                               │
    │              │ │                                                                               │
    │              │ │                                                                               │
    └──────────────┘ └───────────────────────────────────────────────────────────────────────────────┘
    ┌ Log ───────────────────────────────────────────────────────────────────────────────────────────┐
    │Ashen Ambush begins!                                                                            │
    │Wanderer's turn.                                                                                │
    │                                                                                                │
    └────────────────────────────────────────────────────────────────────────────────────────────────┘
    ┌ Action ────────────────────────────────────────────────────────────────────────────────────────┐
    │[ Attack ]  Skills   Items   Defend   Leave                                                     │
    │                                                                                                │
    │                                                                                                │
    │                                                                                                │
    └────────────────────────────────────────────────────────────────────────────────────────────────┘
    Up/Down: choose  Enter: confirm  Esc: back
   ```

6. **Sunken Ruins。** 森林北出口 (8,0) 通往遗迹入口 (10,13)。沿着仪式大道向上
   走到 **(10,4)** 的 Warden：Lyra 现身并通过 `join lyra` 加入队伍，随后
   `warden_fight` 开始一场 **3 对 3** 战斗（Warrior + Lyra 对战 Warden +
   两个 Cinder Wisp）。获胜可获得 `ember_shard` + `ember_amulet`（自动装备），
   设置 `flag.warden_defeated` / `flag.ember_shard_taken` 并解锁 *Warden
   Felled*。战败会传送回家并治疗；Boss 触发器会重复。

7. **回到 Elder Maeve 身边。** 她收下碎片，支付 50 金币和 2 瓶 Greater Potion，
   设置 `flag.quest_done`，切换到标题音乐并调用 `end_game`：

   ```text
                 ╔  THE END  ═══════════════════════════════════════════════════════╗
                 ║            The Ember Shard glows in Elder Maeve's hands.         ║
                 ║      For the first time in years the hearths of Emberfall burn   ║
                 ║                               bright.                            ║
                 ║                   Thank you for playing Emberfall.               ║
                 ╚══════════════════════════════════════════════════════════════════╝
                          Thanks for playing Emberfall.
   ```

## 地图坐标

| 地图 | 尺寸 | 实体 |
| --- | --- | --- |
| `village` | 25×13 | 起点 (12,9)；长者 (10,5)；商人 (15,5)；守卫 (11,2)；Oracle (8,8)；Rowan (14,9)；北门触发器 (12,0) → 森林 (8,12) |
| `forest` | 25×15 | 传送落点 (8,12)；野猪触发器 (8,9，`once`)；隐藏宝箱 (4,6，`once`)；出口 (8,14) → 村庄 (12,1)；出口 (8,0) → 遗迹 (10,13) |
| `ruins` | 21×15 | 传送落点 (10,13)；Warden 触发器 (10,4，可重复)；出口 (10,14) → 森林 (8,1) |

每个位置都可步行到达；除出口和北门地块外，地图边界都是实心的。

## 示例使用的技能、物品和成就

`K` 界面显示清单中的每个技能。`slash`、`cleave`、`toughness`、`firebolt`、
`mend`、`ember_lance` 和 `cinder_cross` 可以在职业技能之后学习；`spark` 和
`ash_nova` 是敌人技能。合起来，这棵树演示了所有目标类型（`enemy`、`ally`、
`self`、`tile`）和所有形状（`single`、`radius`、`line`、`cross`）。

```text
   SKILLS                                                                          Skill points: 1
    ╔  SKILL TREE  ══════════════════════════════════════════════════════════════════════════╗
    ║  [x] / Slash                      │ Slash                                              ║
    ║  [+] * Cleave                     │ Learned                                            ║
    ║  [+] # Toughness                  │ Active skill   Target: Enemy   Shape: Single       ║
    ║  [+] ~ Firebolt                   │ Cost: 1 SP   Required level 1   MP 0   Cooldown 0  ║
    ║  [ ] + Mend                       │ Range 1   Area 0   Power 4                         ║
    ║  [ ] | Ember Lance                │ A quick, reliable strike. Costs nothing and never  ║
    ║  [ ] + Cinder Cross               │ misses its turn.                                   ║
    ║  [+] * Spark                      │                                                    ║
    ║  [+] @ Ash Nova                   │                                                    ║
    ║ Enter learn   Up/Down select   PgUp/PgDn jump   Esc back                               ║
    ╚══════════════════════════════════════════════════════════════════════════════════════════╝
```

物品：`potion`（+25 HP）、`greater_potion`（+50 HP）、`mana_draught`
（+15 MP）、`ember_shard`（关键物品）、`rusty_sword`（+2 ATK，初始）、
`iron_sword`（+4 ATK，商店）、`ash_cloak`（+2 DEF，+5 HP，隐藏宝箱）、
`ember_amulet`（+5 MP，+1 SPD，Warden 奖励）。`E` 显示背包、槽位和派生属性：

```text
   INVENTORY                                                                                   30G
     ╔  PACK  ══════════════════════════════════════════════════════════════════════════╗
     ║      ! Potion  x2  (Heal)                    │ Potion                                ║
     ║  [E] / Rusty Sword  x1  (Weapon)             │ Heal   in pack   x2                   ║
     ║                                              │ Price: 20G                            ║
     ║                                              │ A bitter herb draught. Restores 25    ║
     ║                                              │ HP.                                   ║
     ║                                              │ Equipment                             ║
     ║                                              │ Weapon   : Rusty Sword                ║
     ║                                              │ Armor    : (empty)                    ║
     ║                                              │ Accessory: (empty)                    ║
     ║                                              │ HP 75  MP 20  ATK 14  DEF 7  SPD 6    ║
     ║ Enter use / equip / unequip   Esc back                                               ║
     ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

成就树（`Y`）：根节点 `first_steps`，子节点 `boar_slayer`、`warden_felled` 和
隐藏的 `ash_walker`。隐藏节点在解锁前不会列出；页眉显示 `unlocked / total`。

```text
   ACHIEVEMENTS                                                                              1 / 4
     ╔  ACHIEVEMENT TREE  ══════════════════════════════════════════════════════════════╗
     ║  [x] * First Steps                           │ First Steps                           ║
     ║    [ ] b Boar Slayer                         │ Unlocked                              ║
     ║    [ ] W Warden Felled                       │ Begin the tale of Emberfall.          ║
     ║ Up/Down select   PgUp/PgDn jump   Esc back                                           ║
     ╚══════════════════════════════════════════════════════════════════════════════════════╝
```

队伍角色：`lyra`（神秘法师，`L`，`#80c0ff`，职业 `mage`，HP 26 / MP 20，技能
`firebolt` + `mend`）。加上职业加成后她的派生速度为 10，因此会在 Warrior 和
wisp 之前行动。`ruins_boss.gfs` 调用 `join lyra`，所以战斗结束后她仍保留在
存档中，Boss 遭遇也是一场完整的多对多战斗。

遭遇：

| 遭遇 | 名称 | 敌人 | 地形 | 逃跑 / 脱战距离 |
| --- | --- | --- | --- | --- |
| `boar_ambush` | Ashen Ambush | `boar` | 14×8，四块柱状障碍 | 允许 / 7 |
| `warden_fight` | The Warden | `warden`、`wisp`、`wisp` | 14×8，四块柱状障碍 | 允许 / 8 |

敌人 AI：野猪在 `distance > 1` 时向最近的队员移动，否则攻击。Warden 行为相同，
并在 HP 低于 50% 时使用 `ash_nova`。wisp 在 HP 低于 30% 时逃跑、保持距离，并
对最弱的队员施放 `spark`。

## 战斗提示

* 在自己所在的格子上按 `Enter` 可跳过移动——野猪一开始离你只有一格，所以第一
  回合可以直接进入 Attack。
* 动作菜单默认选中 `Attack`；用 `Up`/`Down` 可到达 Skills、Items、Defend 和
  Leave。`Esc` 返回上一级。
* `Defend` 会把你下次行动前受到的伤害减半；当每个存活队员与所有存活敌人的距离
  都大于 `escape_distance` 时，`Leave` 自动成功，否则是 50% 的概率判定。
* 每回合按速度降序行动。被击败的单位会被跳过。
* Warrior 面对敌群时想用 `cleave`（半径 1）；Mage 想用远程 `firebolt`，并给
  受伤的队友 `mend`。技能点来自升级（战斗获得 XP）、Elder Maeve 的奖励和接受
  任务。
* 装备很重要：Ash Cloak 和 Ember Amulet 是免费的任务奖励；Iron Sword 是商店
  升级品。

## Oracle：带兜底的危险 `exec`

`game.json` 声明了 `"permissions": { "exec": true }`，因为 (8,8) 的 Oracle 会
运行 `exec "echo Hello from Emberfall!"`。正常启动时，引擎会在游戏开始前显示
确认界面（默认 **Deny**）。使用 `--trust` 时命令会运行；使用
`--deny-dangerous`（或在确认界面选择 Deny/Esc）时它会被阻止，`exec.exit` 为
`-1`。无论哪种情况，Oracle 的脚本都会走一个分支，让游戏继续。

```powershell
# allow it for this run
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --trust --seed 7

# deny it (no consent prompt in replay)
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\oracle_demo.txt --seed 7
```

两种最终快照都在村庄地图的 `explore` 状态结束；区别在 `exec_exit` 和气泡提示：

| 运行 | `exec_exit` | 气泡提示 |
| --- | --- | --- |
| `--trust` | `0` | （成功分支，没有兜底提示） |
| 不带 trust | `-1` | `The Oracle's machine stays silent.` |

## 音乐

| 名称 | 文件 | 氛围 |
| --- | --- | --- |
| `title` | `music/title.wav` | 阴郁的 D 自然小调 |
| `village` | `music/village.wav` | 温暖的 C 大调圆舞曲 |
| `forest` | `music/forest.wav` | 神秘的 A 多利亚调式 |
| `ruins` | `music/ruins.wav` | 不祥的 D 和声小调 |
| `battle` | `music/battle.wav` | 激昂的 E 小调 |

到达地图时会播放地图音乐，战斗中播放 `battle`/遭遇音乐（之后恢复之前的曲目），
标题界面播放 `title` 曲目。

## 无界面验证

已提交的端到端回放会选择 Warrior、接受任务、找到隐藏宝箱、赢得两场战术遭遇并
归还碎片：

```powershell
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\emberfall_full.txt --trust --seed 7 --saves scratch-saves
```

最后一行是快照。1.1 的重要字段：

```json
{"state":"title",
 "last_battle_rounds":4,
 "last_battle_result":"win",
 "flags":{"boar_defeated":true,"ember_shard_taken":true,
          "forest_cache_found":true,"gate_open":true,"intro_seen":true,
          "lyra_joined":true,"quest_done":true,"quest_started":true,
          "warden_defeated":true},
 "progression":{"class":"warrior","skill_points":3,
                "learned_skills":["slash"],
                "equipment":{"accessory":"ember_amulet","armor":"ash_cloak",
                             "weapon":"rusty_sword"}},
 "party":["lyra"],
 "profile":{"playthroughs":1,"battles_won":2,"battles_lost":0,
            "achievements":["ash_walker","boar_slayer","first_steps","warden_felled"]}}
```

还有一个更短的 UI 巡览回放，演示职业选择、背包/装备（`E`）、技能树（`K`）和
成就（`Y`）：

```powershell
.\build\glyphforge.exe games\emberfall.zip --replay tests\replay\ui_tour_emberfall.txt --seed 7
```

给其中任何命令加上 `--frames`，就会在每个动作后打印渲染出的画面；本页的每段
界面引用都是这样截取的。

---

# First Steps —— 教程

`theme` 为 `light`，使用明亮的花园调色板（奶油色面板上的深色墨迹、绿色草坪、
暖色石径）。这张唯一的地图逐一教学每个核心创作功能，其脚本也是带注释的示例。

## 内容

| 类型 | Id |
| --- | --- |
| 地图 | `garden`（15×9） |
| 职业 | `gardener`（HP +5、MP +10、ATK +1、DEF +2、SPD +1；移动 3，射程 2；初始技能 `thorn`） |
| 技能 | `thorn`（主动，敌方单体，射程 2，威力 3，1 MP）、`heal_leaf`（主动，自身治疗 10，4 MP，冷却 1，前置 `thorn`） |
| 物品 | `potion`（+25 HP）、`wooden_trowel`（武器 +1 ATK，初始并已装备）、`sun_hat`（护甲 +1 DEF） |
| 成就 | `first_steps`（根节点）、`flower_picker`、`slime_whisperer`（子节点） |
| 敌人 | `slime` —— HP 12 / ATK 3 / DEF 1 / SPD 3 / 移动 3 / 射程 1；AI 在 `distance > 1` 时向最近的队员移动，否则攻击 |
| 遭遇 | `slime_pair` —— 14×8 开阔花园网格上的两个 slime，允许逃跑，脱战距离 7 |
| 音乐 | `garden` |

由于剧本只定义了一个职业，New Game 直接进入花园——没有职业选择界面。

## 教学流程

1. **花园（起点 4,6）。** `garden_enter.gfs` 由地图的 `on_enter` 钩子运行
   （由 `flag.intro_seen` 防重）：五行旁白教学移动、鼠标点击移动、`E`/`K`/`Y`，
   并解锁 *First Steps*。
2. **Guide 在 (6,4)。** 与她交谈：她讲解课程，并问一个有两个答案的问题
   （"I will fight the slimes" / "How does this work?"）；两个分支都通向相同的
   下一步。
3. **(4,2) 的高草触发器。** 踩上去（可重复，不是 `once`）会启动**两个 slime
   的战术战斗**。玩家开局会 `thorn`（射程 2），`heal_leaf` 可学习，并装备着
   小铲。
4. **胜利、逃跑或失败。** 获胜给予一瓶药水、设置 `flag.slime_beaten` 并解锁
   *Slime Whisperer*；失败会治疗并允许重试；逃跑则走出草地。
5. **(10,5) 的花坛拾取，`once`。** 找到并装备 `sun_hat` 护甲，解锁
   *Flower Picker*。
6. **回到 Guide 身边。** 在 `flag.slime_beaten` 为真时，她用结局界面结束课程，
   消息为：

   ```text
   Tutorial complete!

   You talked, chose, fought and found.

   Open Emberfall for a longer story.
   ```

## 无界面验证

```powershell
.\build\glyphforge.exe games\tutorial.zip --replay tests\replay\tutorial_full.txt --seed 3 --saves scratch-saves
```

预期的最终快照（重要字段）：

```json
{"state":"title",
 "last_battle_rounds":2,
 "last_battle_result":"win",
 "flags":{"intro_seen":true,"slime_beaten":true},
 "inventory":{"potion":3,"wooden_trowel":1},
 "progression":{"class":"gardener","skill_points":1,
                "learned_skills":["thorn"],
                "equipment":{"weapon":"wooden_trowel"}},
 "profile":{"playthroughs":1,"battles_won":1,
            "achievements":["first_steps","slime_whisperer"]}}
```

教程回放是回放格式最短的完整示例：New Game、开场确认、走到 Guide、对话/选项、
走到高草、战斗回合（每个玩家回合三次确认）、战斗后台词、走回、结局。

---

# 示例演示了什么

| 1.1 功能 | 到哪里看 |
| --- | --- |
| 颜色与调色板 | 两个剧本的 `ui.palette`、按地块的 `fg`/`bg`、NPC 颜色；Emberfall 是深色灰烬，教程是浅色花园 |
| 自定义边框/标题艺术字 | Emberfall 的 `borders: double`、`map_frame: single`、5 行 ASCII 标题；教程的 `borders: single` 和 2 行标题 |
| 职业 + 技能树 | Emberfall 的职业选择和 9 技能树；教程的单一 gardener 职业和 2 个技能 |
| 技能形状/目标 | `cleave` 半径、`ember_lance` 直线、`cinder_cross` 十字/地块、`mend` 友方、`toughness` 被动 |
| 装备 | 初始剑/小铲、商店剑、隐藏斗篷、Warden 护符、遮阳帽 |
| 成就 | Emberfall 带隐藏节点的 4 节点树；教程的 3 节点树 |
| 队伍 / 多对多 | Lyra 在 `warden_fight` 前加入（3 对 3） |
| 战术 AI | Emberfall 的野猪/warden/wisp 规则；教程的 slime 规则 |
| 逃跑/战败处理 | 两个战斗脚本都根据 `battle.result` 分支 |
| 彩色战斗界面 | 两场 Boss 战都使用 `grid`/`range`/`area` 调色板角色 |
| 鼠标 | 在任意地图探索：悬停 + 点击自动走过去 |
| `random()` / 统计 | 示例未使用；见 [cookbook.zh-CN.md](cookbook.zh-CN.md) 和 [progression.zh-CN.md](progression.zh-CN.md) |
| 危险权限 | Emberfall 的 Oracle `exec` 演示 |
| 回放/帧 | `tests/replay/*.txt` |

# 重新打包与大小

编辑源目录后，用引擎重新打包：

```powershell
.\build\glyphforge.exe --pack games\emberfall
.\build\glyphforge.exe --pack games\tutorial
.\build\glyphforge.exe --check games\emberfall.zip
.\build\glyphforge.exe --check games\tutorial.zip
```

`--pack` 会校验源目录（严格 JSON、地图矩形与图例、实体位置/引用、脚本编译、
WAV 头、权限声明），在源目录旁写出确定性的 ZIP 并打印文件数。`--check` 按与
引擎运行时相同的方式校验已打包归档。提交的归档约为 1.3 MiB
（`emberfall.zip`）和 270 KiB（`tutorial.zip`）；其中 WAV 音乐占了大头。
