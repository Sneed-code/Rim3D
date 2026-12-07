# Item tooltips

sneed, 2026-12-04: "better tooltips for items, like World of Warcraft". Hovering a weapon, a piece of gear, any item, or
a building with a quality shows a tooltip laid out like an MMO item tooltip, in the game's own Canopy box.

## What it shows

- **Name** (larger), stuff then label ("Steel longsword"), in its **quality's colour**: awful grey, poor and normal
  white, good green, excellent blue, masterwork purple (epic), legendary orange. Things without a quality: white.
- The quality word in the same colour, then white facts:
  - **Weapons**: One-hand / Two-hand, and the slot at the right (Primary, Sidearm, Melee).
    Melee: the blows' damage range and "Speed" (seconds between blows, as fighters swing it), damage per second, armour
    penetration. Guns: damage per shot and shots per burst (CombatRules cooldownBursts), range, damage per second over
    warm-up plus cooldown, armour penetration, accuracy at touch / short / medium / long. Quality and stuff factors are
    the same ones combat uses (`CombatSystem::meleeDamageFactor`, `rangedDamageFactor`, `rangedAccuracyFactor`).
  - **Apparel**: its slot and Armour / Clothing / Gear, each mitigation % (`ApparelStats::mitigation`, with quality,
    stuff and wear), shield block and catch, cold and heat insulation.
  - **Buildings** (furniture, art): build category and "Art", beauty (`RoomStats::buildingBeauty`), comfort.
  - Durability (apparel's wear %, otherwise hit points), weight.
- **Green**: equip effects (`equippedStatOffsets`), use effects (nutrition, drugs), fitted gun parts.
- Red: tattered, tainted, a negative armour %. Yellow in quotes: the def's description, when it has one.
- **Value** in silver with silver's picture: the def's market value (or its materials and work, as RoomStats works it
  out), plus its stuff, times the quality's `marketValueFactor`. Not a trader's price. Stacks show each and total.
- The clicks the box takes, in faint text at the bottom.

The sim writes every line (`colony::describeItem`, `ItemInfo.h`); Unreal only colours and draws (`ItemTooltip.cpp`).

## Where

- Inventory window (I): worn pieces, carried weapons, the bag, things within reach. Boxes of good quality or better (and
  awful) get a border in the quality's colour.
- The selected thing's panel: its name in the quality's colour, the tooltip on hovering the name.

Item pictures are the item's own model photographed (`ItemIconTile`), so they match the thing exactly.
