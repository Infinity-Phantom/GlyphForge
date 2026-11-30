# 示例手册：已验证的剧本创作配方

面向剧本作者在 1.1 中实际会构建的内容，提供实用、可复制粘贴的配方：任务、门锁、
商店、带 AI 的战术战斗、职业与技能树、成就、装备、队伍、随机掷点、彩色 UI、
过场演出、危险操作和无界面测试。

下面每个**完整脚本**都是*示例手册验证包*（`game id: pattern`）的准确文本：3 张
地图、18 个脚本、2 个职业、5 个技能、6 件物品、3 个敌人、2 场遭遇、3 个成就、
1 个角色和一个 5 曲目音乐表。该包已用 `glyphforge --pack` 打包，并被
`glyphforge --check` 接受（`compiled : 18 programs`、`OK`）。JSON 片段是该包
实际使用的清单/地图片段。当片段只是片段时（例如一个 `ui` 块），会明确标注。

请把 id、坐标和路径调整为你自己的剧本。完整的字段格式见
[scenario-format.zh-CN.md](scenario-format.zh-CN.md)；语言参考见
[script-reference.zh-CN.md](script-reference.zh-CN.md)；战斗细节见
[combat.zh-CN.md](combat.zh-CN.md)。

## 验证包概览

把下面这些 id 当作配方的参考词汇：

| 类型 | Id |
| --- | --- |
| maps | `village`（20×10）、`forest`（20×10）、`ruins`（20×10） |
| items | `potion`（治疗 25）、`ether`（法力 10）、`herb`（关键物品）、`ember_shard`（关键物品）、`oak_sword`（武器，+2 atk）、`ash_armor`（护甲，+2 def） |
| skills | `slash`（主动，单体，近战）、`cleave`（主动，半径，前置 `slash`）、`firebolt`（主动，射程 3）、`mend`（主动，友方治疗，前置 `firebolt`）、`toughness`（被动，前置 `slash`） |
| classes | `warrior`（HP+15/ATK+4/DEF+3/SPD+1，移动 4，射程 1，技能 `slash`）、`mage`（MP+15/ATK+1/SPD+2，移动 3，射程 3，技能 `firebolt`） |
| enemies | `slime`、`boar`（Ashen Boar）、`warden`（The Warden，`firebolt`，带逃跑规则的 AI） |
| encounters | `boar_ambush`（boar + 地形）、`warden_fight`（warden + 2 个 slime + 地形） |
| achievements | `first_steps`（根节点）、`boar_slayer`（子节点）、`warden_felled`（子节点） |
| actors | `lyra`（mage，加入队伍） |
| music | `title`、`village`、`forest`、`ruins`、`battle` |
| player | 1 级，职业 `warrior`，已装备 `oak_sword`，2 瓶药水，60 金币 |

## 配方索引

1. [用 flag 接受或拒绝任务](#1-用-flag-接受或拒绝任务)
2. [用 flag 控制的门](#2-用-flag-控制的门)
3. [脚本商店与装备](#3-脚本商店与装备)
4. [带战败和逃跑处理的战术遭遇](#4-带战败和逃跑处理的战术遭遇)
5. [用 flag 守护的可重复 Boss](#5-用-flag-守护的可重复-boss)
6. [队伍招募与多对多战斗](#6-队伍招募与多对多战斗)
7. [职业加成与技能树](#7-职业加成与技能树)
8. [成就树](#8-成就树)
9. [装备与初始装备](#9-装备与初始装备)
10. [彩色调色板与 UI 自定义](#10-彩色调色板与-ui-自定义)
11. [用 `random(min, max)` 掷随机数](#11-用-randommin-max-掷随机数)
12. [过场演出后传送](#12-过场演出后传送)
13. [物品奖励与任务交付](#13-物品奖励与任务交付)
14. [音乐切换](#14-音乐切换)
15. [一次性触发器](#15-一次性触发器)
16. [首次到访开场防重](#16-首次到访开场防重)
17. [NPC 分支对话](#17-npc-分支对话)
18. [用 `os` 编写可移植的 `exec`](#18-用-os-编写可移植的-exec)
19. [带兜底的文件读写](#19-带兜底的文件读写)
20. [多地图移动](#20-多地图移动)
21. [便于存档的设计](#21-便于存档的设计)
22. [无界面测试剧本](#22-无界面测试剧本)
23. [在 Studio 中校验打包和试玩](#23-在-studio-中校验打包和试玩)

---

## 1. 用 flag 接受或拒绝任务

**文件：** `scripts/elder.gfs`（`village` 中 `(3,3)` 的 NPC `elder`）。
**演示：** `if`/`return` 防重、`choice`、标签、flag、`give`、数值运算、
`gain_skill_points`、`achievement`、`notify`。

```gfs
# scripts/elder.gfs
# 配方 1：用 flag 接受/拒绝任务，含奖励和技能点。
if flag.quest_done
    say "Elder" "The hearths burn again because of you."
    return
end

if flag.quest_started
    say "Elder" "The Ember Shard waits in the ruins to the north."
    return
end

say "Elder" "The Warden stole our Ember Shard."
choice "Will you bring it back?"
    option "I will go." -> accept
    option "Not yet." -> decline
endchoice
jump decline

::accept
set flag.quest_started = true
set flag.gate_open = true
give potion 1
set gold = gold + 10
gain_skill_points 1
achievement first_steps
notify "Quest started."
say "Elder" "Take this potion. The gate is open now."
return

::decline
say "Elder" "Come back when you are ready."
return
```

从地图中引用：

```json
"npcs": [
  { "id": "elder", "name": "Elder", "glyph": "E", "color": "#ffd060",
    "x": 3, "y": 3, "facing": "down", "script": "scripts/elder.gfs" }
]
```

**为什么可行：** 开头的两个 `if ... return` 防重使 NPC 在任何任务状态下都能安全
交谈（接受前、进行中、完成后）。`choice` 总是跳到某个标签，所以
`endchoice` 之后的 `jump decline` 永远不会到达（它是文档化的兜底）。
`gain_skill_points 1` 让 `K` 在任务开始后立刻有用；
`achievement first_steps` 解锁配方 8 所用成就树的根节点。

---

## 2. 用 flag 控制的门

**文件：** `maps/village.json` 中的触发器 + `scripts/gate.gfs`。
**演示：** 把 flag 条件与 `warp` 结合，以及“上锁”分支。

```gfs
# scripts/gate.gfs
# 配方 2：用 flag 控制的门：只在任务开启时传送的触发器。
if flag.quest_started and flag.gate_open
    notify "The gate swings open."
    music forest
    warp forest 2 4 down
else
    say "The gate is barred with elder-iron."
    say "A word with the Elder might change that."
end
```

```json
"triggers": [
  { "id": "north_gate", "x": 10, "y": 1, "mode": "enter", "once": false,
    "script": "scripts/gate.gfs" }
]
```

**为什么用触发器而不是出口？** 出口会无条件传送。触发器可以测试 flag，并选择
`warp` 或显示提示。触发器是 `"once": false`，因此玩家在接受任务后可以重试；
门读取当前 flag，所以不需要 `once` 记录状态。

`warp` 会在编译期校验目标：目标地图必须存在、在边界内且可通行，朝向必须是
`up`/`down`/`left`/`right`。

---

## 3. 脚本商店与装备

**文件：** `scripts/shop.gfs`（`(6,3)` 的 NPC `merchant`）。
**演示：** 金币检查、`choice`、`set gold = gold - N`、`give`、`equip`、消息、
按价格分支。

```gfs
# scripts/shop.gfs
# 配方 3：脚本编写的商店；装备会立即穿上。
say "Merchant" "Draughts! Bitter, reliable draughts!"

if gold >= 45
    choice "What will it be?"
        option "Oak Sword (45 gold)" -> buy_sword
        option "Potion (20 gold)" -> buy_potion
        option "Maybe later." -> leave
    endchoice
    jump leave
elif gold >= 20
    choice "Buy a Potion for 20 gold?"
        option "Yes, please." -> buy_potion
        option "Maybe later." -> leave
    endchoice
    jump leave
else
    say "Merchant" "Come back with 20 gold."
end
return

::buy_sword
set gold = gold - 45
give oak_sword 1
equip oak_sword
notify "Bought and equipped: Oak Sword."
return

::buy_potion
set gold = gold - 20
give potion 1
notify "Bought: Potion x1"
return

::leave
say "Merchant" "The hearth keeps the cold out. Mostly."
return
```

**说明：**

* 物品的 `price` 字段只是信息；这里的价格是脚本常量。按约定保持两者一致。
* `gold` 会被钳制在 0，但 `if gold >= 20` 检查才是防止免费药水的关键。扣钱
  前一定要检查。
* `equip` 需要物品在背包中：先执行 `give oak_sword 1`。装备会替换当前武器并
  立即重新计算派生属性。
* GFS 没有数组或循环，所以多物品商店要显式写出来：每次购买一个 `choice` 和
  一个标签。

---

## 4. 带战败和逃跑处理的战术遭遇

**文件：** `scripts/encounter.gfs`（森林 `(10,5)` 的一次性触发器）、`game.json`
中的 `encounters` 和敌人 `ai` 块。
**演示：** `battle <encounter-id>`、`battle.result` 以及新的
`battle.rounds` / `battle.damage_dealt` / `battle.damage_taken` 变量、`warp`、
`heal`、`music`、`achievement`。

```gfs
# scripts/encounter.gfs
# 配方 4：战术遭遇（encounter id、地形和 AI 在 game.json 中），
# 含胜利/逃跑/战败处理和新的战斗结果变量。
music battle
say "A scarred Ashen Boar bursts out of the bracken!"
battle boar_ambush

if battle.result == "defeat"
    warp village 2 4 up
    heal 999
    music village
    notify "You wake in the village, healed."
elif battle.result == "flee"
    notify "You slip away through the ash."
    music forest
else
    set flag.boar_defeated = true
    achievement boar_slayer
    give potion 1
    notify "The trail north is clear."
    say "Boar fought in {battle.rounds} rounds: {battle.damage_dealt} dealt, {battle.damage_taken} taken."
    music forest
end
```

让这场战斗成为战术战斗的遭遇和敌人 AI：

```json
"enemies": [
  {
    "id": "boar", "name": "Ashen Boar", "glyph": "b", "color": "#c09060",
    "hp": 34, "atk": 6, "def": 3, "speed": 4, "move": 3, "range": 1,
    "xp": 8, "gold": 6,
    "ai": [
      { "when": "distance > 1", "action": "move", "target": "nearest" },
      { "action": "attack", "target": "nearest" }
    ],
    "drops": [{ "item": "potion", "chance": 0.3 }]
  }
],
"encounters": [
  {
    "id": "boar_ambush", "name": "Ashen Ambush", "music": "battle",
    "enemies": ["boar"], "allies": [],
    "can_flee": true, "escape_distance": 7,
    "terrain": [
      "..............",
      "..............",
      "....##...##...",
      "..............",
      "..............",
      "....##...##...",
      "..............",
      ".............."
    ]
  }
]
```

```json
"triggers": [
  { "id": "ambush", "x": 10, "y": 5, "mode": "enter", "once": true,
    "script": "scripts/encounter.gfs" }
]
```

**说明：**

* `battle` 接受**敌人 id**（单个敌人，无地形）或**遭遇 id**（敌群、地形、音乐、
  逃跑设置）。1.1 中优先使用遭遇。
* `battle.result` 为 `"win"`、`"flee"` 或 `"defeat"`；任何战斗前为 `""`。
  逃跑和自动脱战都会产生 `"flee"`。
* 战败从不是游戏结束：引擎把玩家留在 0 HP 并恢复脚本。始终处理它
  （`warp` + `heal 999` 是安全模式）。
* 引擎会自动播放遭遇的 `music`（或 `battle` 曲目），之后恢复之前的曲目，所以
  显式的 `music battle` 是可选的，但更清晰。
* `battle.rounds` 等是战斗后可用的只读变量；`battle_round`/`battle_damage_*`
  快照字段在战斗进行中显示实时值。
* AI 规则按顺序求值：不在近战范围时向最近的队员移动，否则攻击。空的 `when`
  总是匹配。

---

## 5. 用 flag 守护的可重复 Boss

**文件：** `scripts/boss.gfs`（遗迹 `(10,3)` 的可重复触发器）。
**演示：** 用 flag 防重代替 `"once": true`，让战败或逃跑的玩家可以再试，以及
一场队伍战斗。

```gfs
# scripts/boss.gfs
# 配方 4b：用 flag 守护的可重复 Boss 遭遇。
if flag.warden_defeated
    say "Only ash and a cold wind remain."
    return
end

music battle
say "Warden" "Turn back."
battle warden_fight

if battle.result == "defeat"
    warp village 2 4 up
    heal 999
    music village
    notify "You are knocked back to the village."
elif battle.result == "flee"
    music ruins
    say "You slip back into the corridor."
else
    give ember_shard 1
    set flag.warden_defeated = true
    achievement warden_felled
    notify "You claim the Ember Shard!"
    music ruins
end
```

```json
"triggers": [
  { "id": "warden_guard", "x": 10, "y": 3, "mode": "enter", "once": false,
    "script": "scripts/boss.gfs" }
]
```

守护 flag（`flag.warden_defeated`）在获胜后阻止再次开战，而 `"once": false`
让它在战败/逃跑后仍然可用。`boss` 战斗本身是清单中三个敌人（`warden`、
`slime`、`slime`）组成的敌群——如何把玩家自己的队伍放进战斗见配方 6。

---

## 6. 队伍招募与多对多战斗

**文件：** `scripts/party.gfs`（`(9,6)` 的 NPC `lyra_npc`）、`actors` 列表，
以及一个包含多个队伍单位的遭遇。
**演示：** `join`、`party_size`、多对多战斗、`leave`（这里的 NPC 未使用，下文
展示）。

```gfs
# scripts/party.gfs
# 配方：招募一个角色，然后带队伍作战（多对多）。
if not flag.lyra_joined
    set flag.lyra_joined = true
    join lyra
    say "Lyra" "My fire is yours."
    notify "Lyra joined the party. Party size: {party_size}."
else
    say "Lyra" "I will wait here."
end

say "Lyra" "Let us try a fight together."
battle slime
if battle.result == "win"
    say "Lyra" "Good. Party battles work."
end
```

```json
"actors": [
  { "id": "lyra", "name": "Lyra", "glyph": "L", "color": "#80c0ff",
    "class": "mage", "description": "A mage who joins the party.",
    "level": 1, "hp": 26, "mp": 20, "atk": 3, "def": 1, "speed": 8,
    "skills": ["firebolt", "mend"] }
],
"party": []
```

**说明：**

* `join lyra` 把角色加入队伍（存档中持久化）；`leave lyra` 移除它。重复加入是
  空操作。
* 战斗中，队伍角色是由战术战斗控制的单位，和玩家一样（各自有移动和动作阶段）；
  玩家单位始终包含在内。`party_size` 计入玩家，所以上面的提示会显示 2。
* 从清单 `party` 列表招募而不是用脚本，会让游戏开始时这些角色已在队伍中
  （适合续作/尾声）。
* 多对多遭遇把整个队伍放在左侧，`enemies` 放在右侧，填充最近的空格。地形仍然
  生效。

---

## 7. 职业加成与技能树

**文件：** `classes` + `skills` 块、`scripts/trainer.gfs`（NPC `trainer`）。
**演示：** 职业加成/成长、`gain_skill_points`、`learn_skill`、`class`、
`set_class` 和技能树前置。

```gfs
# scripts/trainer.gfs
# 配方：职业加成、技能点和技能树。
say "Trainer" "Every class can learn any skill; the tree gates what comes next."
gain_skill_points 2
if class == "warrior"
    learn_skill cleave
else
    learn_skill mend
end
set_class warrior
say "Trainer" "You are a warrior now; derived stats were recomputed."
notify "Skill points left: {skill_points}."
```

```json
"classes": [
  { "id": "warrior", "name": "Warrior", "glyph": "W", "color": "#e0a050",
    "description": "High health and heavy hits.", "bonus_hp": 15,
    "bonus_mp": 0, "bonus_atk": 4, "bonus_def": 3, "bonus_speed": 1,
    "growth_hp": 8, "growth_mp": 2, "growth_atk": 2, "growth_def": 2,
    "growth_speed": 0, "move": 4, "range": 1, "skills": ["slash"] },
  { "id": "mage", "name": "Mage", "glyph": "M", "color": "#80a0ff",
    "description": "Ranged fire and healing.", "bonus_hp": 0, "bonus_mp": 15,
    "bonus_atk": 1, "bonus_def": 0, "bonus_speed": 2, "growth_hp": 4,
    "growth_mp": 6, "growth_atk": 2, "growth_def": 1, "growth_speed": 1,
    "move": 3, "range": 3, "skills": ["firebolt"] }
],
"skills": [
  { "id": "cleave", "name": "Cleave", "glyph": "*", "color": "#ff8040",
    "description": "A radius strike.", "kind": "active", "target": "enemy",
    "shape": "radius", "range": 1, "area": 1, "power": 3, "mp": 4,
    "cooldown": 1, "level": 1, "cost": 1, "requires": ["slash"] },
  { "id": "mend", "name": "Mend", "glyph": "+", "color": "#60ff90",
    "description": "Heals an ally.", "kind": "active", "target": "ally",
    "shape": "single", "range": 3, "power": 12, "mp": 5, "cooldown": 1,
    "level": 1, "cost": 1, "requires": ["firebolt"] },
  { "id": "toughness", "name": "Toughness", "glyph": "#", "color": "#60c0c0",
    "description": "Passive: +10 max HP, +2 defense.", "kind": "passive",
    "target": "self", "shape": "single", "range": 1, "level": 1, "cost": 1,
    "requires": ["slash"], "bonus_hp": 10, "bonus_def": 2 }
]
```

**说明：**

* 派生属性 = 基础 `player` 属性 + 职业加成 + 每级成长（`level-1` 步）+ 已装备
  物品加成 + 已学被动技能加成。`Status` 和 `E` 显示派生值；清单中的 `atk` 只是
  基础值。
* 只有当清单定义了**两个或更多**职业时才有职业选择。单职业剧本直接用该职业
  开始；没有职业时使用内置 Wanderer 默认值。
* 清单中每个职业的初始技能都会作为已学会种下。技能树（`K`）列出剧本的所有
  技能；学习会校验：未学会、前置已学、玩家等级 >= 技能 `level`、且
  `skill_points` 足够 `cost`。
* `set_class` 切换职业并重新计算属性；它保留已学技能并加入新职业的初始技能。
  不会重置等级。
* 技能点来自升级和 `gain_skill_points <expr>`。

---

## 8. 成就树

**文件：** `achievements` 块 + `scripts/achievements.gfs`。
**演示：** 父/子前置、隐藏节点，以及成就如何解锁和持久化。

```gfs
# scripts/achievements.gfs
# 配方：成就树；子节点要求父节点先解锁。
achievement first_steps
achievement boar_slayer
notify "Achievement tree updated."
```

```json
"achievements": [
  { "id": "first_steps", "name": "First Steps", "glyph": "*",
    "color": "#ffd060", "description": "Begin the journey." },
  { "id": "boar_slayer", "name": "Boar Slayer", "glyph": "b",
    "color": "#c0ff80", "description": "Beat the boar.",
    "parent": "first_steps" },
  { "id": "warden_felled", "name": "Warden Felled", "glyph": "W",
    "color": "#ff8040", "description": "Beat the Warden.",
    "parent": "first_steps" }
]
```

**说明：**

* `parent` 必须指向另一个成就；子节点只能在父节点之后解锁。未知 id 或未解锁的
  父节点会被拒绝并显示气泡提示。
* `"hidden": true` 的成就在解锁前不会显示在 `Y` 树中（用于秘密）。Emberfall
  隐藏的 *Ash Walker* 是个好例子。
* 成就保存在档案（`saves/profiles/<game-id>.json`）中，因此能在 New Game 和
  存档/读档后保留，且按存档根目录隔离。
* 同一个成就解锁两次是幂等的（不重复、不提示）。

---

## 9. 装备与初始装备

**文件：** `items` 块、`player.equipment`、`scripts/equipment.gfs`。
**演示：** 武器/护甲槽位、属性加成、`equip`、`unequip`、初始装备。

```gfs
# scripts/equipment.gfs
# 配方：给予、装备和卸下装备。
give ash_armor 1
equip ash_armor
say "Quartermaster" "That ash armor is yours."
give oak_sword 1
equip oak_sword
unequip weapon
notify "Equipped the armor; weapon slot is empty again."
```

```json
"items": [
  { "id": "oak_sword", "name": "Oak Sword", "glyph": "/", "color": "#c0a080",
    "description": "+2 attack while equipped.", "price": 25, "kind": "weapon",
    "bonus_atk": 2 },
  { "id": "ash_armor", "name": "Ash Armor", "glyph": "[", "color": "#a08060",
    "description": "+2 defense while equipped.", "price": 40, "kind": "armor",
    "bonus_def": 2 }
],
"player": {
  "name": "Tester", "hp": 40, "mp": 10, "atk": 8, "def": 3, "gold": 60,
  "class": "warrior",
  "equipment": { "weapon": "oak_sword" },
  "items": { "potion": 2 }
}
```

**说明：**

* 槽位是 `weapon`、`armor`、`accessory`。物品的 `kind` 决定其槽位；初始装备
  必须匹配槽位（`"armor": "ash_armor"`），否则校验失败：
  `starting equipment "armor" must be a "armor" item`。
* 属性加成使用 `bonus_hp`、`bonus_mp`、`bonus_atk`、`bonus_def` 和
  `bonus_speed` 字段。物品上没有普通的 `atk`/`def`；治疗/法力物品改用
  `amount`。
* 在背包（`E`）中，Enter 装备背包中的物品或卸下已装备物品；脚本中的
  `equip`/`unequip` 做同样的事但不经过 UI。
* 装备可以通过其 `skills` 列表提供技能；它们在 `K` 中显示为 "Granted by
  equipment"，可在战斗中使用。只计算物品自身的属性加成（被提供技能的被动
  加成不会叠加）。
* 消耗品（`heal`/`mana`）和 `key` 物品不能装备。

---

## 10. 彩色调色板与 UI 自定义

**文件：** 清单 `ui` 块、按地块的 `fg`/`bg` + NPC `color`。
**演示：** 调色板角色、边框、地图边框、对话框位置、HUD 开关、光标字符和
`title_art`。

```json
"ui": {
  "borders": "single",
  "map_frame": "double",
  "dialogue_position": "bottom",
  "show_hud": true,
  "show_hints": true,
  "show_playtime": true,
  "cursor_glyph": "+",
  "title_art": [
    "  C O O K B O O K  ",
    " verified patterns "
  ],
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

按地块的颜色写在地图图例中；实体颜色写在实体上：

```json
"legend": {
  "#": { "glyph": "█", "solid": true, "name": "Wall", "fg": "#6a5a4a", "bg": "#181410" },
  ".": { "glyph": "·", "solid": false, "name": "Ground", "fg": "#6a6050", "bg": "#141210" }
},
"npcs": [
  { "id": "elder", "name": "Elder", "glyph": "E", "color": "#ffd060",
    "x": 3, "y": 3, "facing": "down", "script": "scripts/elder.gfs" }
]
```

**说明：**

* 23 个调色板角色是 `text`、`dim`、`border`、`panel`、`title`、`accent`、
  `player`、`npc`、`enemy`、`item`、`hp`、`mp`、`gold`、`damage`、`heal`、
  `dialogue`、`speaker`、`toast`、`cursor`、`map_bg`、`range`、`area`、`grid`。
  未知角色和非 `#rrggbb` 颜色会校验失败。
* 每个省略的角色都回退到黑白深色/浅色主题，因此可以逐步添加颜色。`T` 仍然
  切换基础主题。
* `borders`：`single`/`double`/`none`；`map_frame`：`none`/`single`/`double`；
  `dialogue_position`：`bottom`/`top`。
* `title_art` 替换默认标志（最多 12 行，每行 160 字节）；`cursor_glyph` 是
  探索光标（正好一个终端字符格宽）。
* `show_hud` 隐藏右上角玩家属性，`show_hints` 隐藏页脚操作提示，
  `show_playtime` 隐藏游玩时长段（截图时有用）。
* 战斗颜色来自同一个调色板（`grid`、`range`、`area`、`hp`、`mp`、`damage`、
  `heal`、`enemy`，以及作为队伍颜色的 `player`）。
* 完整参考：[customization.zh-CN.md](customization.zh-CN.md)。

---

## 11. 用 `random(min, max)` 掷随机数

**文件：** `scripts/random.gfs`（NPC `bard`）。
**演示：** 文本模板和条件中的 `random(min, max)`（含两端），以及把掷点存进
`var.*`。

```gfs
# scripts/random.gfs
# 配方：random(min, max)（含两端），使用会话 RNG（--seed 使其确定）。
# 掷点存入 var，这样每次使用都看到相同的值。
say "Bard" "The bones say: {random(1, 6)}."
set var.roll = random(1, 100)
if var.roll >= 50
    notify "Fortune smiles: {var.roll}."
else
    notify "Fortune frowns: {var.roll}."
end
```

**说明：**

* `random(min, max)` 从会话 RNG 返回 `[min, max]`（含两端）的整数；它可用于
  任何表达式，包括 `{...}` 插值。
* 每次使用都会重新掷，所以需要在两处使用同一个值时把它存进 `var.*`（如上）。
* `--seed N` 让一次运行可复现；没有它时种子随机。
* `var.*` 不会被保存。任何必须在存档后保留的内容请存进 `flag.*`（或使用基于
  档案的成就/统计）。

---

## 12. 过场演出后传送

**文件：** `scripts/cutscene.gfs`、村庄 `(16,8)` 的一次性触发器。
**演示：** 依次使用 `notify`、`say`、`wait`、`music` 和 `warp`。

```gfs
# scripts/cutscene.gfs
# 配方 5：过场演出、等待、音乐切换和传送。
notify "The ground shakes."
say "Narrator" "A hidden stair opens beneath your feet."
wait 600
music ruins
warp ruins 5 5 up
say "Narrator" "You land in the Sunken Ruins."
```

```json
"triggers": [
  { "id": "cutscene", "x": 16, "y": 8, "mode": "enter", "once": true,
    "script": "scripts/cutscene.gfs" }
]
```

**说明：**

* `wait 600` 暂停脚本 600 毫秒，同时引擎继续渲染。在 `--replay`/`--instant`
  中会被跳过。
* `warp` **不会**运行目标地图的 `on_enter` 或进入触发器。
* 目标地块必须可通行且在地图内，否则脚本编译失败。
* `warp` 之后，脚本其余部分在新地图中继续运行。

---

## 13. 物品奖励与任务交付

**文件：** `scripts/rewards.gfs`（NPC `quartermaster`）。
**演示：** `give`、`take`、`heal`、`restore`、`notify`。

```gfs
# scripts/rewards.gfs
# 配方 6：物品奖励、收取任务物品、治疗和恢复 MP。
give potion 2
give ether 1
take herb 1
heal 20
restore 5
notify "Rewards applied."
say "Quartermaster" "Take these. You have earned them."
```

完整的任务交付，如 Emberfall 的 Elder 所用：

```gfs
if flag.warden_defeated
    say "Elder Maeve" "You return! I can feel the Ember Shard's warmth from here."
    take ember_shard 1
    give greater_potion 2
    set gold = gold + 50
    set flag.quest_done = true
    notify "Reward: 50 gold and 2 Greater Potions."
    music title
    end_game "The Ember Shard glows in Elder Maeve's hands.\n\nFor the first time in years the hearths of Emberfall burn bright.\n\nThank you for playing Emberfall."
end
```

**说明：**

* `take` 会钳制到零：玩家没有该物品时调用不会下溢或报错。
* `give`/`take` 的数量是表达式：`give potion {1 + 1}` 和
  `give potion level` 都合法。
* 每个物品 id 都必须在 `game.json` 中存在；未知 id 是编译错误。
* `heal`/`restore` 会钳制到最大 HP/MP。

---

## 14. 音乐切换

**文件：** `scripts/music_switch.gfs`（村庄 `(14,8)` 的触发器）。
**演示：** `music <name>`、`music stop`。

```gfs
# scripts/music_switch.gfs
# 配方 7：切换音乐和停止音乐。
music forest
say "The woods hum with an old song."
music battle
say "Drums answer from the dark."
music stop
say "Silence."
```

**说明：**

* 每个名称都必须存在于 `game.json` 的 `music` 表中（`stop` 除外）。
* 音乐由 UI 循环在帧间应用，所以 `music` 命令在当前命令让出后立即生效。
* 重复播放当前正在播放的曲目会被跳过。
* 定义 `title` 和 `battle` 曲目即可免费获得标题界面和战斗音乐。地图也会选择
  音乐（`"music": "village"`），在到达时使用；脚本 `music` 会覆盖它。
* 音频是尽力而为的：没有后端就是静音，从不是错误。

---

## 15. 一次性触发器

**文件：** `scripts/one_time.gfs`、村庄 `(3,8)` 的触发器。
**演示：** `"once": true`，以及不带任何防重的脚本体。

```gfs
# scripts/one_time.gfs
# 配方 8：一次性触发器脚本体（地图触发器带 "once": true）。
say "You push aside the ash-caked roots and find a pouch."
give potion 1
notify "Found: Potion x1"
set flag.cache_found = true
```

```json
"triggers": [
  { "id": "cache", "x": 3, "y": 8, "mode": "enter", "once": true,
    "script": "scripts/one_time.gfs" }
]
```

**说明：**

* 引擎在运行脚本**之前**就把触发器标记为已触发并存入存档；对该存档它不会再
  触发，即使脚本失败。
* `"mode": "enter"` 在踏上地块时触发；`"mode": "interact"` 在站在上面按确认键
  时触发。
* 触发器地块必须可通行，且不能与出口、NPC 或其他触发器共用一格。
* 如果拾取应该可重复，去掉 `"once"` 并用 flag 防重（或者不用 flag，做无限
  来源）。
* 脚本仍然在这里设置 flag，因为后续对话可能需要它；`once` 才是强制一次性
  行为的机制。

---

## 16. 首次到访开场防重

**文件：** `scripts/intro.gfs` 以及地图的 `"on_enter"`。
**演示：** 用于一次性地图开场的 `flag.intro_seen` 模式。

```gfs
# scripts/intro.gfs
# 配方 9：首次到访开场防重，从地图的 "on_enter" 钩子运行。
if flag.intro_seen
    return
end

set flag.intro_seen = true
music village
say "Narrator" "Welcome to the recipe village."
say "Narrator" "Each script in this package is a cookbook recipe."
notify "Read docs/cookbook.md, then edit these files."
```

```json
"on_enter": "scripts/intro.gfs"
```

**说明：**

* `on_enter` 在地图通过正常移动变为活动时运行（新游戏在起始地图，或走过出口
  进入该地图）。它在脚本 `warp` 后**不会**运行，读档时也不会运行。
* 防重 flag 才是让它成为*首次到访*开场的关键，钩子本身不是。`flag.*` 在一个
  剧本中跨地图共享——请为每张地图使用不同的名字（如
  `flag.forest_intro_seen`）。
* 在 `say` 行之前设置 flag，这样脚本错误就不会在每次进入时重放开场。

---

## 17. NPC 分支对话

**文件：** `scripts/branch.gfs`（`(6,6)` 的 NPC `rowan`）。
**演示：** 以 flag 为条件的 `if` / `elif` / `else` / `end` 链。

```gfs
# scripts/branch.gfs
# 配方 10：用 if / elif / else 编写 NPC 分支对话。
if flag.quest_done
    say "Rowan" "The hearths are warm again!"
elif flag.warden_defeated
    say "Rowan" "You carry the shard! Show the Elder."
elif flag.quest_started
    say "Rowan" "The woods are dangerous. Take a potion."
else
    say "Rowan" "Ash falls like grey snow."
    say "Rowan" "Talk to the Elder in the plaza."
end
```

**说明：**

* 顺序很重要：先测试最靠后的状态（`quest_done` 先于 `warden_defeated`，再先于
  `quest_started`）。
* 未设置的 flag 为 `0`（假），所以 `else` 分支是“从未交谈”状态。
* 对话会自动换行，所以保持每行简短；`\n` 强制新的换行。
* 如果村民应该真的给一瓶药水，请在分支内添加 `give potion 1`；如果只能发生
  一次，请给它单独的一次性 flag。

---

## 18. 用 `os` 编写可移植的 `exec`

**文件：** `scripts/oracle.gfs`（NPC `oracle`），清单
`"permissions": { "exec": true }`。
**演示：** `os`、平台分支、`exec`、`exec.exit` 兜底。

```gfs
# scripts/oracle.gfs
# 配方 11：用 os 守护的可移植 exec，被拒绝时有兜底。
# game.json 必须声明："permissions": { "exec": true }
say "Oracle" "You walk the realm of {os}, little wanderer."

if os == "windows"
    exec "echo Hello from %COMPUTERNAME%!"
else
    exec "echo Hello from $(hostname)!"
end

if exec.exit == 0
    say "Oracle" "The machine answered."
else
    notify "The Oracle's machine stays silent."
end
```

验证包合并后的权限块是 `"permissions": { "exec": true, "files": "write" }`：
`exec` 启用本配方，`files: "write"` 供配方 19 使用。

**说明：**

* `os` 为 `"windows"`、`"linux"` 或 `"macos"`。
* `exec` 在 Windows 上通过 `cmd.exe /C` 运行，在 POSIX 上通过 `/bin/sh -c`。
  上面的命令各自是其平台原生的。
* 引擎在模态面板中显示命令输出，关闭后继续；`exec.exit` 是退出码（被阻止或
  超时时为 `-1`）。
* 如果玩家拒绝权限，`exec` 不会运行，面板显示被阻止，`exec.exit` 为 `-1`，
  兜底分支播放。**始终**提供该兜底。
* 绝不要把不受信任的文本插入命令。见 [security.zh-CN.md](security.zh-CN.md)。
* 一个到处都能用的可移植最小版本（Emberfall 使用）：

```gfs
exec "echo Hello from Emberfall!"
if exec.exit == 0
    say "Oracle" "The machine answered: Hello from Emberfall!"
else
    say "Oracle" "No matter. The words are not for everyone."
end
```

---

## 19. 带兜底的文件读写

**文件：** `scripts/file_io.gfs`（NPC `scribe`），清单
`"permissions": { "files": "write" }`（write 隐含 read）。
**演示：** `read_file`、`write_file`、`fs.ok`、`var.*`。

```gfs
# scripts/file_io.gfs
# 配方 12：带兜底的文件读写。
# game.json 必须声明："permissions": { "files": "write" }
read_file "cookbook_note.txt" -> var.note
if fs.ok
    say "Scribe" "The note says: {var.note}"
else
    say "Scribe" "There is no note yet. Writing one."
    write_file "cookbook_note.txt" "Written by a GlyphForge scenario.\n"
    if fs.ok
        notify "Note written."
    else
        notify "The ink is dry (permission denied or path unwritable)."
    end
end
```

**说明：**

* 路径相对于引擎的工作目录，按原样使用。没有沙箱根目录。
* `read_file` 最多读取 256 KiB；文件缺失/过大时得到 `""` 且 `fs.ok = false`。
  它的目标必须是 `var.<name>` 或 `flag.<name>`。
* `write_file` 不会创建父目录。写入当前目录中的文件名（如上），或文档化该
  目录。
* 权限被拒绝或操作失败时，`fs.ok` 为 false，剧本继续；请据此分支，让玩家永远
  不会卡住。
* 文件访问是危险的。仅在剧本确实需要时请求，并先阅读
  [security.zh-CN.md](security.zh-CN.md)。

---

## 20. 多地图移动

**文件：** `maps/village.json`、`maps/forest.json`、`maps/ruins.json` 的出口。
**演示：** 带 `to`/`tx`/`ty`/`facing` 的 `exits`。

`maps/village.json` —— `(18,4)` 处一个通往森林的出口地块：

```json
"exits": [
  { "x": 18, "y": 4, "to": "forest", "tx": 2, "ty": 4, "facing": "up" }
]
```

`maps/forest.json` —— 返回村庄并前往遗迹：

```json
"exits": [
  { "x": 10, "y": 8, "to": "village", "tx": 17, "ty": 4, "facing": "down" },
  { "x": 18, "y": 4, "to": "ruins", "tx": 10, "ty": 7, "facing": "up" }
]
```

`maps/ruins.json` —— 只有一条返回的路：

```json
"exits": [
  { "x": 10, "y": 8, "to": "forest", "tx": 17, "ty": 4, "facing": "down" }
]
```

检查清单：

* 出口地块和两个目标地块都必须**可通行**。
* `ty` 是行号；行从 0 开始，边界可能是实心的。
* 目标地图的 id 必须与其文件名一致。
* 到达时，目标地图的 `on_enter` 会运行，到达地块上的 `enter` 触发器会触发。
  把出口和到达触发器放在不同的地块上，避免意外的双重事件。
* 如果出口目标落在 NPC 占用的地块上，打包器会警告。
* 条件旅行（任务门）请用触发器 + `warp` 而不是出口（配方 2）。

---

## 21. 便于存档的设计

存档文件持久化 `flag.*`、属性、背包、成长信息（职业、已学技能、技能点、装备）、
队伍和已触发的一次性触发器。它们**不会**持久化 `var.*` 值、当前脚本帧、对话、
战斗状态或命令输出面板。请围绕这一点设计：

1. **把持久进度放进 `flag.*`**，而不是 `var.*`。把“阶段”存进 `var.stage` 的
   任务在读档后会丢失。
2. **每个事实用一个 flag。** `flag.quest_stage = 2` 也可以，但多个布尔 flag
   更容易分支，也更容易在 `--replay` 输出中检查。
3. **不要在事件中途存档。** 只能在探索中保存；脚本、对话、选项、等待、战斗或
   命令输出活动时，Save 会拒绝（`You cannot save right now.`）。玩家无法在你
   的过场演出中途存档，所以你不需要序列化过场中途状态。
4. **让脚本在读档后幂等。** 读档后会在存档地块的探索状态恢复；没有
   `on_enter`/触发器会重新触发。玩家再次交谈的脚本应先重新检查 flag（配方
   1、15、17）。
5. **一次性触发器单独存储** 在存档中（`fired_triggers`），所以
   `"once": true` 即使没有 flag 也能在读档后保留。如果事件必须改变后续对话，
   仍然要设置 flag。
6. **`take` 和数值运算会被钳制**，因此被编辑的存档不会让金币/HP 下溢。不要
   依赖这一点做逻辑；扣减前先检查。
7. **档案数据（游玩时长、战斗、成就）是分开的。** 它位于
   `saves/profiles/<game-id>.json`，能在 New Game 后保留；不要把它与存档槽
   混淆。
8. **测试存档/读档。** 玩到一个里程碑，保存，从标题的 Continue/Load 读取，并
   验证 flag/对话分支。`--saves DIR` 为你提供隔离的测试存档目录。

---

## 22. 无界面测试剧本

把动作放进文本文件，如 `tests/replay/my_scenario.txt`（或仓库外的临时文件）。

1. 校验包：

   ```powershell
   .\build\glyphforge.exe --pack mygame
   .\build\glyphforge.exe --check mygame.zip
   ```

2. 编写动作文件。每行一个动作；空行和 `#` 注释会被忽略。动作：`up`、
   `down`、`left`、`right`、`confirm`（别名 `enter`、`space`）、
   `cancel`/`esc`、`menu`/`pause`、`pageup`、`pagedown`、`theme`、
   `inventory`、`skills`、`achievements`。空格之后的内容会被忽略。

   ```text
   # my_scenario.replay
   confirm
   confirm
   up
   right
   confirm
   ```

3. 回放并阅读最终 JSON 快照：

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --seed 7 --saves scratch-saves
   ```

   快照包含 `state`、位置、`flags`、`inventory`、`progression`、`party`、
   `profile`、玩家属性、`last_battle_result` 和 `music`。仅在剧本需要危险权限
   时使用 `--trust`；否则它们会被拒绝。

4. 加上 `--frames` 在每个动作后打印渲染出的画面：

   ```powershell
   .\build\glyphforge.exe mygame.zip --replay my_scenario.replay --frames --seed 7
   ```

   这是不打开终端就能看到真实布局、对话文本和选项的最快方式（固定 100×30
   画布）。

**战术战斗每个玩家回合需要三次确认：** 确认跳过/移动，确认选择 Attack（或先
导航动作菜单），确认选择目标。敌方回合自动推进。可用的端到端回放文件见
[demo-walkthrough.zh-CN.md](demo-walkthrough.zh-CN.md)。

更多快照字段说明和 QA 循环见
[troubleshooting.zh-CN.md](troubleshooting.zh-CN.md#使用回放和帧调试)。

---

## 23. 在 Studio 中校验打包和试玩

软件内编辑器无需终端工作流即可完成同一条流水线：

1. `glyphforge --studio`（或在剧本选择器按 `N`）。Studio 编辑 `games/` 下包含
   `game.json` 的目录。
2. 编辑清单（`F1` 打开帮助）、地图（`F6`）、脚本（`F7`）和游戏数据（`F8`）。
   `F2` 保存全部。
3. `F3` **Validate** —— 在内存中打包、加载包并编译每个脚本；问题会列在可
   滚动的错误模态框中。
4. `F4` **Pack** —— 校验并写出 `games/<id>.zip`。
5. `F5` **Playtest** —— 校验、打包，然后宿主运行剧本并返回 Studio。

Studio 在校验期间从不运行剧本内容，也从不使用 Python。完整的按键映射见
[studio.zh-CN.md](studio.zh-CN.md) 和
[controls.zh-CN.md](controls.zh-CN.md#studio-软件内剧本编辑器)。

---

## 验证说明

上面的脚本是验证包的 18 个 `.gfs` 文件，以及匹配的清单/地图片段。该包的构建
方式为：

```powershell
.\build\glyphforge.exe --pack .coord\docs3\cookbook\pattern
# Packed pattern (27 files) -> .coord\docs3\cookbook\pattern.zip
.\build\glyphforge.exe --check .coord\docs3\cookbook\pattern.zip
# GlyphForge 1.1.0 scenario check ... maps: 3, scripts: 18, music: 5, items: 6,
# enemies: 3, skills: 5, classes: 2, actors: 1, achieves: 3, encounters: 2,
# perms: DANGEROUS (exec or file access requested), compiled: 18 programs
# OK
```

危险权限配方（18、19）就是该包报告 `DANGEROUS` 的原因；对它的 `--replay`
运行需要 `--trust` 才能进入那些分支。
