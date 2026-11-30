# Inventory and equipment reference (GlyphForge 1.1)

GlyphForge 1.1 keeps the 1.0 item system and adds **equipment**: weapon, armour
and accessory slots with stat bonuses, and item-granted battle skills. Items
are defined in `game.json` ([scenario-format.md §3.4](scenario-format.md#34-items))
and manipulated by scripts ([script-reference.md](script-reference.md)) or the
inventory screen.

Related pages: [progression.md](progression.md) for how equipment feeds derived
stats, [combat.md](combat.md) for item use in battle,
[customization.md](customization.md) for item colours.

## 1. The inventory screen (`E`)

Open it with `E` during exploration, or with pause menu → Inventory. It is also
reachable from the pause menu like every detail screen. Esc (or the menu key)
closes it and returns to the previous screen.

The screen is split in two:

* **Left list** — every held item (count > 0) in **manifest order**. Each row
  shows an equipped marker (`[E]`), the item glyph, and
  `name ×count (kind)`; the selected row is highlighted and the item glyph uses
  the item's `color` when defined.
* **Right pane** — details of the selected item (name, kind and equipped/in-pack
  state, stat bonuses, `price` if above zero, wrapped description), then the
  three **equipment slots** (weapon, armour, accessory) with the equipped item
  name or `— empty —`, and finally the derived stat line
  `HP x  MP x  ATK x  DEF x  SPD x`.

Controls: Up/Down moves (the list scrolls), Enter acts on the selected item,
Esc/back returns. A toast confirms each action.

## 2. Item kinds

| `kind` | Field defaults | Behaviour |
| --- | --- | --- |
| `heal` | `amount` required ≥ 1 | consumable: restores `amount` HP (clamped to max); consumes one |
| `mana` | `amount` required ≥ 1 | consumable: restores `amount` MP; consumes one |
| `key` | — | quest item: listed in the inventory, **cannot be used**; `take` it in a script at the right moment |
| `weapon` | equipment slot `weapon` | equippable; stat bonuses and `skills` apply while equipped |
| `armor` | equipment slot `armor` | equippable |
| `accessory` | equipment slot `accessory` | equippable |

Other item fields (see the format page): `id`, `name`, `glyph`, `color`,
`description`, `price` (informational; shops are scripted), and the equipment
bonuses `bonus_hp`, `bonus_mp`, `bonus_atk`, `bonus_def`, `bonus_speed`, plus
`skills` (active skills granted while equipped). Equipment items cannot have a
positive `amount` (validation error).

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

## 3. Using consumables

Pressing Enter on a `heal` or `mana` item in the inventory screen uses one:

* HP/MP are raised by the item's `amount` and clamped to the derived maximum;
* one unit is removed from the inventory (the entry disappears at zero);
* the profile's `items_used` counter increments;
* a toast reports `Used <name> (+<amount> HP/MP).`

Using a potion at full HP is allowed: it is still consumed; the toast reports
the item amount while the actual healing is clamped to zero. `key` items and
equipment show `That item cannot be used.` when Enter is pressed (equipment
instead toggles equip/unequip, see §4).

In battle, the **Items** action lists only `heal`/`mana` consumables from the
same inventory and applies them to the **active unit** (see
[combat.md §7.1](combat.md#71-items)). Field and battle use share the count.

## 4. Equipment

### 4.1 Slots and bonuses

There are exactly three equipment slots, keyed by the item kind:

| Slot | Item kind |
| --- | --- |
| `weapon` | `weapon` |
| `armor` | `armor` |
| `accessory` | `accessory` |

Each slot holds at most one item id. While equipped, the item's
`bonus_hp/mp/atk/def/speed` are added to the player's derived stats (see
[progression.md §3](progression.md#3-derived-stats)) and its `skills` are
available as active battle skills. Passive bonuses of equipment-granted
**passive** skills do not apply; only learned passives add stats.

### 4.2 Equipping in the inventory screen

* Enter on an equipment item **equips it** into its slot (replacing whatever was
  there) and recalculates stats.
* Enter on an item that is already equipped **unequips** it, recalculating stats.
* Equipping does **not** consume the item: it stays in the inventory list with
  the `[E]` marker and can be unequipped later.
* A toast confirms `Equipped <name>.` / `Unequipped <name>.`

### 4.3 Equipping from scripts

```gfs
equip iron_sword          # requires the item in the inventory
unequip weapon            # slot: weapon | armor | accessory
```

`equip` requires the item id to exist and be equipment at compile time
(`item "x" is not equipment` otherwise); at runtime the player must hold at
least one (otherwise the toast `you do not have "<name>"`). It replaces the
slot and recalculates stats; the item is not removed from the inventory.
`unequip` clears a slot (compile-time validated slot name) and recalcs; if the
slot is empty it just shows a toast. Equipment state is part of the save
(`progression.equipment`), so it survives save/load.

### 4.4 Starting equipment

`player.equipment` defines equipment the player starts with:

```json
"equipment": { "weapon": "rusty_sword", "accessory": "ember_amulet" }
```

Rules:

* each value must be a defined item whose kind matches its slot
  (`starting equipment weapon must be a weapon item`);
* items are added to the inventory with count 1 if not already given by
  `player.items`;
* they start equipped (`progression.equipment`).

## 5. Item skills

An equipment item can grant active skills:

```json
{ "id": "spark_wand", "name": "Spark Wand", "glyph": "/", "kind": "weapon",
  "bonus_atk": 1, "skills": ["spark"] }
```

While that item is equipped, `spark` is usable in battle even if the player never
learned it. The skill list is learned skills **plus** equipment-granted skills
(de-duplicated). The skills screen shows such skills with the `[E]` marker and
`Granted by equipment`; they are not "learned" (removing the item removes the
skill from battle again). Equipment skills still consume MP/cooldown normally.
Every id in `skills` must be a defined skill (validation error otherwise).

## 6. Inventory limits and scripted items

* Each item id has a held count in `0..9999`; `give` caps at 9999 and `take`
  clamps at 0 (removing the entry). Starting `player.items` counts must be
  positive integers.
* The inventory lists only counts above zero, in manifest order.
* `price` is informational. Shops are ordinary scripts
  (`set gold = gold - 20` / `give potion 1`); see [cookbook.md](cookbook.md).
* Key items are moved with `give`/`take` and never used directly. A common
  pattern is a one-time trigger that `give`s a key item and a gate script that
  checks `inventory` indirectly through a flag (GFS cannot query item counts
  directly; track it in a flag or use `take` and branch on the returned state
  through a flag set by your script).

## 7. Persistence

* **Inventory**: saved as `"inventory": [ { "item": "<id>", "count": N } ]`.
* **Equipment**: saved inside `"progression": { "equipment": { "weapon": "<id>", ... } }`.
* On load every item id and equipment slot/item is validated against the
  current package; a save with an unknown item or a slot/kind mismatch is
  rejected (`save references an unknown item`, `save has invalid equipment
  item`). Starting inventory/equipment from the manifest are re-applied only for
  New Game, not on load.
* The status screen (pause menu → Status) repeats the equipped slots and
  derived stats.

## 8. Verified example

The verified 1.1 docs example starts with `potion ×2` and `rusty_sword`
equipped as the weapon. A `--replay --frames` run confirmed:

* the inventory screen lists `potion ×2 (heal)` and `rusty_sword ×1 (weapon)`
  with `[E]` on the sword, plus the equipment and derived-stat panes;
* Enter on the potion consumed one (`items_used` 0→1, count 2→1, HP clamped);
* the sword's `+2 atk` appeared in the derived stats (`atk 16` for a level-2
  Warrior with `8 + 4 class + 2 growth + 2 sword`);
* after save + load the inventory count and equipment were restored.

The docs example also shows `equip`/`unequip` in its Elder script:

```gfs
gain_skill_points 1
learn_skill cleave
give ash_cloak 1
equip ash_cloak
unequip armor
join lyra
notify "Class {class}, party {party_size}, {skill_points} skill points left."
```

## 9. Limitations and notes

* There is no drag-and-drop, sorting, filtering or item categories in the
  screen: it is a flat manifest-ordered list.
* No item stacking/splitting beyond the single count per id (max 9999).
* No consumable use outside the inventory screen and battle (no quick-use key).
* Equipment stat bonuses are only from equipped items; duplicate copies of the
  same item id do not stack (one slot).
* `key` items cannot be used; they exist for scripted `take`/flag logic.
* Selling/buying is not built in; write shops as scripts.
