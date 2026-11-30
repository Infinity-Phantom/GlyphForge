# 背包与装备参考（GlyphForge 1.1）

GlyphForge 1.1 保留 1.0 的物品系统，并新增**装备**：武器、护甲与饰品槽位，
提供属性加成，以及物品赋予的战斗技能。物品在 `game.json` 中定义
（[scenario-format.zh-CN.md §3.4](scenario-format.zh-CN.md#34-物品)），
由脚本（[script-reference.zh-CN.md](script-reference.zh-CN.md)）或背包界面操作。

相关页面：[progression.zh-CN.md](progression.zh-CN.md) 说明装备如何参与派生属性计算，
[combat.zh-CN.md](combat.zh-CN.md) 说明战斗中使用物品，
[customization.zh-CN.md](customization.zh-CN.md) 说明物品颜色。

## 1. 背包界面

探索时按 `E` 打开，或从暂停菜单选择「背包」（Inventory）。和其他详情界面一样，
它也可以从暂停菜单进入。按 Esc（或菜单键）关闭并返回上一界面。

界面分为两部分：

* **左侧列表** —— 所有持有数量大于 0 的物品，按**清单顺序**排列。每行显示
  装备标记（`[E]`）、物品字符和 `名称 ×数量（类型）`；选中行高亮，
  物品字符使用物品的 `color`（若定义）。
* **右侧面板** —— 选中物品的详情（名称、类型与已装备/在背包状态、属性加成、
  大于 0 时显示的 `price`、自动换行的描述），随后是三个**装备槽位**
  （武器、护甲、饰品），显示已装备物品名或 `— empty —`，最后是派生属性行
  `HP x  MP x  ATK x  DEF x  SPD x`。

操作：上/下移动（列表滚动），Enter 对选中物品执行操作，Esc/返回关闭。
每个操作都会弹出提示确认。

## 2. 物品类型

| `kind` | 字段默认值 | 行为 |
| --- | --- | --- |
| `heal` | 必须提供 `amount` 且 ≥ 1 | 消耗品：恢复 `amount` 点 HP（不超过上限）；消耗一个 |
| `mana` | 必须提供 `amount` 且 ≥ 1 | 消耗品：恢复 `amount` 点 MP；消耗一个 |
| `key` | — | 任务物品：会列在背包中，**不能使用**；在合适的时机由脚本 `take` |
| `weapon` | 装备槽 `weapon` | 可装备；装备期间属性加成与 `skills` 生效 |
| `armor` | 装备槽 `armor` | 可装备 |
| `accessory` | 装备槽 `accessory` | 可装备 |

其他物品字段（见格式页）：`id`、`name`、`glyph`、`color`、`description`、
`price`（仅作展示；商店由脚本实现），以及装备加成 `bonus_hp`、`bonus_mp`、
`bonus_atk`、`bonus_def`、`bonus_speed`，外加 `skills`（装备期间生效的主动技能）。
装备类物品的 `amount` 不能为正数（校验错误）。

```json
"items": [
  { "id": "potion", "name": "Potion", "glyph": "!", "color": "#ff8080",
    "description": "Restores 25 HP.", "price": 20, "kind": "heal", "amount": 25 },
  { "id": "iron_sword", "name": "Iron Sword", "glyph": "/", "color": "#c0c0ff",
    "description": "+4 attack while equipped.", "price": 45, "kind": "weapon",
    "bonus_atk": 4 },
  { "id": "ember_amulet", "name": "Ember Amulet", "glyph": "o",
    "description": "+5 max MP and +1 speed.", "price": 60, "kind": "accessory",
    "bonus_mp": 5, "bonus_speed": 1 },
  { "id": "ember_shard", "name": "Ember Shard", "glyph": "*",
    "description": "A quest key item.", "kind": "key" }
]
```

## 3. 使用消耗品

在背包界面中对 `heal` 或 `mana` 物品按 Enter 即使用一个：

* HP/MP 按物品的 `amount` 提高，并限制在派生上限内；
* 背包中移除一个（数量归零后条目消失）；
* 档案的 `items_used` 计数器加一；
* 弹出提示 `Used <name> (+<amount> HP/MP).`

满 HP 时使用药水是允许的：药水仍会消耗；提示显示物品的恢复量，而实际治疗量被
限制为 0。对 `key` 物品和装备按 Enter 会显示 `That item cannot be used.`
（装备则会切换装备/卸下，见 §4）。

战斗中，**物品**行动只列出同一份背包中的 `heal`/`mana` 消耗品，并作用于
**当前行动单位**（见 [combat.zh-CN.md §7.1](combat.zh-CN.md#71-物品)）。
场景探索与战斗共用同一份数量。

## 4. 装备

### 4.1 槽位与加成

装备槽恰好有三个，按物品类型对应：

| 槽位 | 物品类型 |
| --- | --- |
| `weapon` | `weapon` |
| `armor` | `armor` |
| `accessory` | `accessory` |

每个槽位最多存放一个物品 id。装备期间，物品的
`bonus_hp/mp/atk/def/speed` 会加入玩家的派生属性（见
[progression.zh-CN.md §3](progression.zh-CN.md#3-派生属性)），其 `skills` 作为
主动战斗技能可用。装备赋予的**被动**技能其被动加成不生效；只有已学会的被动
技能才提供属性。

### 4.2 在背包界面装备

* 对装备物品按 Enter 会把它**装备**到对应槽位（替换原有物品），并重新计算属性。
* 对已装备的物品按 Enter 会**卸下**，并重新计算属性。
* 装备**不会**消耗物品：它仍留在背包列表中并带 `[E]` 标记，之后可以卸下。
* 弹出提示确认 `Equipped <name>.` / `Unequipped <name>.`

### 4.3 通过脚本装备

```gfs
equip iron_sword          # 需要背包中有该物品
unequip weapon            # 槽位：weapon | armor | accessory
```

`equip` 在编译期要求物品 id 存在且为装备物品（否则报
`item "x" is not equipment`）；运行时玩家必须至少持有一个（否则提示
`you do not have "<name>"`）。它会替换槽位并重新计算属性；物品不会从背包中
移除。`unequip` 清空槽位（槽位名在编译期校验）并重算；若槽位本来就空，只弹出
提示。装备状态属于存档的一部分（`progression.equipment`），因此可随存档/读档
保留。

### 4.4 初始装备

`player.equipment` 定义玩家开局时的装备：

```json
"equipment": { "weapon": "rusty_sword", "accessory": "ember_amulet" }
```

规则：

* 每个值必须是已定义的物品，且其类型与槽位匹配
  （`starting equipment weapon must be a weapon item`）；
* 若 `player.items` 未提供该物品，则以数量 1 加入背包；
* 它们开局即为已装备状态（`progression.equipment`）。

## 5. 物品技能

装备类物品可以赋予主动技能：

```json
{ "id": "spark_wand", "name": "Spark Wand", "glyph": "/", "kind": "weapon",
  "bonus_atk": 1, "skills": ["spark"] }
```

装备该物品期间，即使玩家从未学会 `spark`，也能在战斗中使用它。技能列表是
已学会技能**加上**装备赋予技能（去重）。技能界面会用 `[E]` 标记和
`Granted by equipment` 显示这类技能；它们不算「已学会」（移除此物品后，该技能
会再次从战斗中消失）。装备技能仍正常消耗 MP/冷却。`skills` 中的每个 id 都必须是
已定义技能（否则校验错误）。

## 6. 背包上限与脚本物品

* 每个物品 id 的持有数量在 `0..9999`；`give` 以 9999 封顶，`take` 以 0 截断
  （移除条目）。初始 `player.items` 的数量必须为正整数。
* 背包只列出数量大于 0 的物品，顺序为清单顺序。
* `price` 仅作展示。商店就是普通脚本
  （`set gold = gold - 20` / `give potion 1`）；见 [cookbook.zh-CN.md](cookbook.zh-CN.md)。
* 关键物品通过 `give`/`take` 移动，从不直接使用。常见做法是：一次性触发器
  `give` 关键物品，而入口脚本通过 flag 间接检查（GFS 无法直接查询物品数量；
  用 flag 记录，或使用 `take` 并根据脚本设置的 flag 分支）。

## 7. 持久化

* **背包**：保存为 `"inventory": [ { "item": "<id>", "count": N } ]`。
* **装备**：保存在 `"progression": { "equipment": { "weapon": "<id>", ... } }` 内。
* 读档时，每个物品 id 以及装备槽/物品都会针对当前剧本包校验；包含未知物品或
  槽位/类型不匹配的存档会被拒绝（`save references an unknown item`、
  `save has invalid equipment item`）。清单中的初始背包/初始装备只在「新游戏」
  时应用，读档时不重新应用。
* 状态界面（暂停菜单 → 状态）会重复显示已装备槽位与派生属性。

## 8. 已验证示例

文档中的已验证 1.1 示例开局拥有 `potion ×2`，并装备 `rusty_sword` 作为武器。
一次 `--replay --frames` 运行确认：

* 背包界面列出 `potion ×2 (heal)` 与 `rusty_sword ×1 (weapon)`，剑旁带 `[E]`，
  并显示装备与派生属性面板；
* 对药水按 Enter 消耗一个（`items_used` 0→1，数量 2→1，HP 被截断）；
* 剑的 `+2 atk` 出现在派生属性中（2 级 Warrior 的 `atk 16` =
  `8 + 4 职业 + 2 成长 + 2 剑`）；
* 存档 + 读档后，背包数量与装备均被恢复。

文档示例的 Elder 脚本也展示了 `equip`/`unequip`：

```gfs
gain_skill_points 1
learn_skill cleave
give ash_cloak 1
equip ash_cloak
unequip armor
join lyra
notify "Class {class}, party {party_size}, {skill_points} skill points left."
```

## 9. 限制与说明

* 界面没有拖拽、排序、过滤或物品分类：它就是一个按清单顺序排列的平铺列表。
* 除每个 id 单一数量外没有堆叠/拆分（上限 9999）。
* 除背包界面和战斗外，没有其他地方可以使用消耗品（没有快捷使用键）。
* 装备属性加成只来自已装备物品；同一物品 id 的多个副本不会叠加（只有一个槽位）。
* `key` 物品不能使用；它们只为脚本 `take`/flag 逻辑而存在。
* 买卖不是内置功能；请用脚本实现商店。
