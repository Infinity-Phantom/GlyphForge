# 成长参考：职业、等级、技能与成就（GlyphForge 1.1）

GlyphForge 1.1 在 1.0 的探索/RPG 基础上加入了角色成长：带属性加成和逐级成长的
职业、经验与升级（含技能点）、可学习的技能树、持久化成就，以及每个剧本一份
包含游玩时长和战斗统计的玩家档案。

本页依据 `src/game/profile.cpp`、会话成长相关代码
（`src/game/session_battle.cpp`、`src/game/session_core.cpp`）以及
`src/game/render.cpp` 中的界面编写。JSON 字段定义见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md#36-技能)；技能的战斗用法见
[combat.zh-CN.md](combat.zh-CN.md)；装备加成见 [inventory.zh-CN.md](inventory.zh-CN.md)。

## 1. 职业

一个剧本可以在 `game.json` 中定义零个、一个或多个 `classes`。

* **零个职业** —— 没有职业选择界面；玩家使用内置的「Wanderer」（无加成，
  成长 8/4/2/1，移动 3，射程 1）。
* **一个职业** —— 没有职业选择界面；新游戏直接以该职业开始（其初始技能已学会）。
* **两个或更多职业** —— 新游戏会先打开职业选择界面。上/下选择，Enter 确认。
  所选职业的 `skills` 加入已学技能集，其颜色用于玩家的战斗单位。

清单中的初始 `player.class` 只是默认值/预览；在职业选择界面选择的职业（或通过
`set_class` 设置的职业）优先，并以 `progression.class` 存入存档。

脚本中的 `set_class <class-id>` 可随时更改职业：新职业的技能加入已学技能集
（保留已有已学技能，不删除任何技能），重新计算派生属性，并**回满 HP/MP**。
这使剧本可以提供进阶职业或转职。

## 2. 等级与经验

| 规则 | 数值 |
| --- | --- |
| 起始等级 | `player.level`（清单，默认 1；会话会限制在 `1..99`） |
| 经验来源 | 战斗奖励：被击败敌人 `xp` 之和 |
| 升级所需经验 | `等级 * 20`（1→2 级需要 20，2→3 级需要 40，……） |
| 升级时 | 等级 +1，**+1 技能点**，重新计算所有派生属性，回满 HP/MP |
| 多级提升 | 经验在循环中消耗，因此一次大额奖励可以连升数级 |
| 上限 | 99 级 |

`gain_xp` 是内部函数；脚本不能直接增加经验（`set xp = ...` 只设置计数器，
**不会**让玩家升级）。`set level = ...` 会改变等级并重算派生属性，但不会发放
技能点，也不会触发升级回满循环。

等级显示在 HUD（`LvN`）、状态/统计界面和存档槽行中。

## 3. 派生属性

玩家的有效属性是**派生**的，而非直接存储；每次有变化都会重新计算：

```text
steps  = max(0, level - 1)

max_hp = player.hp  + class.bonus_hp  + steps * class.growth_hp
                    + equipment bonus_hp (each equipped item once)
                    + learned passive skill bonus_hp
max_mp = player.mp  + class.bonus_mp  + steps * class.growth_mp
                    + equipment bonus_mp + learned passive bonus_mp
atk    = player.atk + class.bonus_atk + steps * class.growth_atk
                    + equipment bonus_atk + learned passive bonus_atk
def    = player.def + class.bonus_def + steps * class.growth_def
                    + equipment bonus_def + learned passive bonus_def
speed  = player.speed + class.bonus_speed + steps * class.growth_speed
                    + equipment bonus_speed + learned passive bonus_speed

move   = class.move      (no class -> builtin Wanderer: 3)
range  = class.range     (no class -> builtin Wanderer: 1)
```

细节与限制：

* **职业查找**：`progression.class` 非空时用它，否则用 `player.class`；空或未知
  职业 id 回退到内置 Wanderer（无加成，成长 8/4/2/1/0，移动 3，射程 1）。
* **装备**：加成只来自已装备的武器/护甲/饰品
  （`progression.equipment`）。即使损坏的存档把同一物品放进多个槽位，每个物品 id
  也只计一次。装备赋予的技能可在战斗中使用，但装备赋予的**被动**技能**不会**提供
  属性加成——只有**已学会**的被动技能才提供（见 §5）。
* **限制**：`max_hp >= 1`，`max_mp/atk/def/speed/move >= 0`，`range >= 1`。
  所有数值都在普通 `int` 范围内。
* 因非升级原因重算属性时（装备、卸下、学习被动、读档），当前 HP/MP 会被限制到
  新的上限。新游戏、转职和升级会回满 HP/MP。

### 3.1 队伍角色

角色（Actors）的推导方式相同但更简单：

```text
max_hp = actor.hp + class.bonus_hp + (actor.level - 1) * class.growth_hp
... and the same for mp/atk/def/speed ...
move   = class.move, range = class.range
```

角色使用清单中**自己的固定 `level`**（他们不会获得经验），加上其 `class` 的加成
（或 Wanderer 回退）。他们没有自己的装备或技能树；其 `skills` 列表就是他们带入
战斗的技能。

### 3.2 数值的来源

| 界面 | 显示内容 |
| --- | --- |
| HUD（顶栏） | 名字、等级、HP/MP、金币、游玩时长 |
| 状态（暂停菜单 → 状态） | 派生属性、职业、装备与已掌握技能 |
| 统计（暂停菜单 → 统计） | 档案统计与当前会话指标 |
| 技能（`K`） | 技能点、技能树、学习条件、被动加成 |

## 4. 技能点

技能点用于学习技能。来源包括：

* 新游戏开始时的 `player.skill_points`；
* **每次升级 +1**；
* 脚本命令 `gain_skill_points <表达式>`（只接受正数）。

它们保存在存档中（`progression.skill_points`），显示在技能界面右上角。

## 5. 技能树

### 5.1 技能树内容

技能界面（探索中按 `K`，或暂停菜单 → 技能）按清单顺序列出清单 `skills` 数组中
定义的**每一个**技能。技能**不受职业限制**：职业只提供初始技能，因此任何职业
只要满足条件就能学习任何技能。这让剧本保持简单，也允许法师在剧本允许时购买
战士的被动技能。

列表中的标记：

| 标记 | 含义 |
| --- | --- |
| `[x]` | 已学会（在 `progression.learned_skills` 中） |
| `[E]` | 由已装备物品赋予（战斗中可用，但不算「已学会」） |
| `[+]` | 当前可学习（满足全部条件且技能点足够） |
| `[ ]` | 未解锁（缺少前置、等级或技能点） |

详情面板显示类型、目标、形状、消耗、需要等级、MP 消耗、冷却、射程/范围/威力、
前置条件、被动加成与描述。上/下移动光标，PageUp/PageDown 跳八行，Enter 尝试
学习高亮技能，Esc 返回。

### 5.2 学习条件

当以下条件**全部**满足时才能学习技能：

1. 技能存在且尚未学会；
2. `requires` 中的**每个** id 都已学会；
3. 玩家等级至少达到技能的 `level`（小于 1 的值按 1 处理）；
4. 玩家至少拥有技能 `cost` 要求的技能点。

学习会扣除 `cost` 点技能点、把技能加入已学集，并重算派生属性（因此被动加成立即
生效）。失败会以提示显示原因，且不改变任何状态。学习结果随存档保存。

### 5.3 主动与被动技能

* `kind: "active"` —— 出现在战斗的技能菜单中，消耗 MP/冷却。
* `kind: "passive"` —— 从不出现在战斗中；学会后会把其
  `bonus_hp/mp/atk/def/speed` 计入派生属性。（装备赋予的被动技能不会生效也没有
  加成，只作为 `[E]` 信息列出。）

同一技能可以既由装备赋予（主动使用）又被学会；`[x]` 标记优先，加成只计入一次。

### 5.4 通过脚本学习

```gfs
gain_skill_points 2
learn_skill cleave
notify "Skill points left: {skill_points}"
```

`learn_skill` 应用与 UI 完全相同的校验，并把失败原因显示为提示；失败时绝不扣点。
`set_class` 还会免费赋予该职业的初始技能（它们是示例/模板，不属于技能点经济）。

## 6. 成就

成就是剧本定义的里程碑。它们通过 `parent` 组成树，可以是 `hidden`，并持久化在
按剧本区分的**玩家档案**中（不在存档内），因此新游戏、删除存档或重新开始都不会
丢失。

### 6.1 解锁

由脚本解锁：

```gfs
achievement first_steps
achievement boar_slayer
```

* id 必须存在（编译器会检查）。
* 解锁是**幂等**的：解锁已解锁的成就是空操作（不弹提示、不报错）。
* 若成就的 `parent` 非空，则父成就必须已解锁；否则解锁失败，并弹出说明该要求的
  提示，状态不变。（加载器只检查父成就是否存在，不检查循环。）
* 新解锁会显示 `Achievement unlocked: <name>!` 并立即写入档案。
* `hidden: true` 会在成就界面隐藏该成就（及其子树行），直到它被解锁；其子成就
  在未解锁期间也会隐藏。

### 6.2 成就界面

探索中按 `Y`，或暂停菜单 → 成就打开。

* 树从根节点开始按深度优先布局，按深度缩进；每行显示 `[x]`/`[ ]`、成就字符和
  名称。
* 右上角计数器显示 `已解锁 / 总数`。
* 详情面板显示名称、锁定/解锁状态、描述和父成就。
* 上/下选择（列表很长时滚动），PageUp/PageDown 跳转，Esc 返回。（选择只为阅读；
  解锁只能通过脚本进行。）

### 6.3 持久化

成就位于 `saves/profiles/<剧本 id>.json` 的 `"achievements": [ "id", ... ]` 中；
见 [scenario-format.zh-CN.md §9.3](scenario-format.zh-CN.md#93-档案文件)。档案在
剧本会话开始时加载，并在解锁、新游戏、战斗结束、手动存档和离开会话时保存。
由于它按剧本 id 存储，成就在该剧本的所有存档之间共享。

## 7. 档案统计与游玩时长

每个剧本维护一份 **ProfileData** 记录：

| 字段 | 何时增加 |
| --- | --- |
| `playthroughs` | 玩家开始新游戏时（职业选择之后） |
| `total_playtime_ms` | 会话不处于标题界面时的每个 tick |
| `steps` | 探索中的每次移动输入（包括撞墙尝试——它统计输入次数，而非成功步数） |
| `battles_won` / `battles_lost` / `battles_fled` | 战斗结束时按 `battle.result` 累加 |
| `items_used` | 每次在场景或战斗中使用消耗品 |
| `deaths` | 每次战斗失败 |
| `achievements` | 每次新解锁 |

**统计**界面（暂停菜单 → 统计）显示这些累计值，以及当前会话的游玩时长、步数和
成就数量。当 `ui.show_playtime` 开启时，HUD 可以显示当前会话游玩时长。

游玩时长按会话 tick（毫秒）累加，并同时保存在存档槽（`playtime_ms`）和档案
（`total_playtime_ms`）中。标题界面不计入游玩时长。

## 8. random(min, max)

表达式函数 `random(min, max)` 返回带种子的随机整数，范围包含两端 `[min, max]`
（参数是表达式；`min > max` 会自动交换）。它使用会话的随机数生成器，因此
`--seed N` 可让游玩过程完全确定——对测试和回放很有用。

```gfs
set var.gold_gift = random(5, 15)
set gold = gold + var.gold_gift
notify "You find {var.gold_gift} gold."
if random(1, 100) <= 10
    notify "A rare find!"
end
```

战斗伤害掷骰、掉落概率、AI 的 `random` 目标选择和逃跑掷骰使用同一个随机数
生成器，因此固定的 `--seed` 完全决定一次回放。

## 9. 示例成长流程（已验证）

已验证的 1.1 文档示例有两个职业、两点技能点和一棵技能树。对该剧本包执行
`--replay --frames` 回放（职业选择 → 使用药水 → 学习技能 → 打开成就界面 →
存档 + 读档）产生了：

* 选择 Warrior 并推导属性后：`max_hp 83`、`max_mp 22`、`atk 16`、`def 9`、
  `speed 7`（基础 60/20/8/4/6 + Warrior 15/0/4/3/1 + 2 级成长 8/2/2/2/0 +
  Rusty Sword 的 `+2 atk`），与上面的公式完全一致；
* 从技能界面学习 `cleave`（技能点 2 → 1，技能树标记 `[x]`，`learned_skills`
  包含 `cleave` 与 `slash`）；
* 使用一瓶 Potion（`items_used 1`，背包数量减少）；
* 地图的 `on_enter` 脚本解锁 `first_steps`，成就界面显示 `1 / 3`；
* 存档/读档往返恢复了职业、技能点、已学技能、装备、背包、flag 与成就（读档提示
  已确认）。

使用这些命令的更完整脚本见
[script-reference.zh-CN.md §9](script-reference.zh-CN.md#9-完整已验证脚本)。

## 10. 限制与说明

* 经验和升级只来自战斗胜利；没有任务经验奖励（可改用 `set level`、
  `gain_skill_points` 或脚本触发的战斗）。
* 角色永不升级；他们由清单中的 `level` 固定。
* 学习技能没有职业限制，也没有洗点/退还：已花费的技能点对该存档不可恢复。
  `set_class` 会保留所有已学技能。
* 装备赋予的被动技能的被动加成不会叠加（只有已学会的被动技能加属性）。
* 成就按剧本 id 区分，由该剧本的所有存档和周目共享；删除
  `saves/profiles/<id>.json` 会重置它们。
* 档案**不是**存档：它只保存累计数据和成就 id。
* `set level` 是脚本的应急手段；正常成长请优先使用战斗经验。
