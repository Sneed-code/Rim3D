# Work tools and work animations

sneed, 2026-11-30: "if a player is unarmed they punch trees to mine them, animation to pull grass etc. ... mining the
same people use hands (make a stone appear in their hand to mine rock and then club it) unless they have a melee weapon.
a melee weapon gets used to chop / mine stones trees, but specialized Mineaxes (an axe with a pick head) get used. on
trees the axe side is used, on stone the pick axe. these are made from wood steel etc ... they are never used in combat.
they always cut trees / rocks faster and it's buildable early game at crafting spot ... these do the job 400% faster than
a mid level melee weapon of equiv material. they are light." Also building animations: earthworks, building (crouched
for low things and for a wall's first half, standing once it is past half), mining.

Code: `ColonySim/WorkTools.h` (`WorkToolRules`, `chooseWorkTool`, `isMineaxe`), `JobSystem::workTool`, `atWork`,
`findLooseTool` (ApparelJobs.cpp), `mineRock` and `plantWork` (GatherJobs.cpp); the snapshot's `atWork`, `workTool`,
`workToolDef`, `workHigh`. Unreal: `UWorkToolSubsystem`, `UWeaponDrawSubsystem` (holsters the weapon in a work loop).
Defs: Rules `WorkTools` (numbers, materials, the hammer, stone and old axe parts), `Things/Tools.json` (the Mineaxes),
recipes `MakeMineaxeStone`, `MakeMineaxeSteel`, `MakeMineaxePlasteel`. Tests: `Tests/WorkToolsTests.cpp`.

## Speeds

RimWorld has no tools: its felling and mining speeds (with our tuning's speed-ups, `work.treeFellingSpeed` and
`work.miningSpeed`) stand for a colonist with **a melee weapon of steel**: factor 1. Every number below is ours, in
`WorkTools`:

| Tool | Factor | On a tree | On rock |
| --- | --- | --- | --- |
| Bare hands | `handsFactor` 0.5 | punches | a stone picked up, used as a club |
| A melee weapon (in the hands or on the belt) | `meleeFactor` 1 x material | the weapon | the weapon |
| A Mineaxe in the bag | `mineaxeFactor` 5 x material | the axe side | the pick side |

The material factor (`materials`, by Things defName): knapped stone 0.7, wood 0.6, steel 1, plasteel 1.3, uranium 1.2,
silver 0.8, gold 0.7, jade 0.9; anything else (and a weapon made of nothing) `defaultMaterial` 1. A Mineaxe is 5 times a
melee weapon of the same material: sneed's "400% faster". With several Mineaxes the fastest is used. Only felling a tree
and breaking rock go at the tool's pace: cutting grass and bushes, harvesting and deep drills don't.

## The Mineaxe

Items `Mineaxe_Stone`, `Mineaxe_Steel`, `Mineaxe_Plasteel` (`workTool.kind` "Mineaxe", `workTool.material`). They are
light (1.2, 1.6 and 1.0 kg), stack 1, and have no `equipmentType`, so combat never takes one up: it is never a weapon.

- **Stone**: at the crafting spot (or a smithy) from 25 wood alone (the head is a knapped stone), 864 work like a club.
- **Steel**: at the crafting spot or a smithy, 40 steel and 10 wood, 1440 work. Early: the crash leaves steel.
- **Plasteel**: at a smithy, 35 plasteel, 2880 work, Crafting 5, research Smithing.

A colonist with no Mineaxe in its bag fetches the best free one on the map (the fastest, then the nearest; within its
carry weight; not one marked for a bench) into its bag (an `EquipWeapon` job with `count` 4: into the bag, not the
hands). It keeps it there; dropped gear drops it like the rest of the bag. The models are Codex (GPT 6.2 Sol) in
`tools/codex_assets/Mineaxe_*.md`, hand-weapon frame: the axe bit along -z, the pick along +z.

## Work animations (Unreal)

`atWork` is true on the working step of Mine, CutPlant, HarvestPlant, SowCrop, BuildFrame, Deconstruct, RemoveFloor,
WindowWork and Earthworks (not while walking there). `UWorkToolSubsystem` plays a clip on a loop in the action slot and
puts a tool in the right fist; the pawn's weapon goes to its holster and the hand pinning lets go meanwhile.

| Work | Clip (Work.*Rate) | In the fist |
| --- | --- | --- |
| Felling, with a Mineaxe or weapon | the mocap chop `A_ChopAxe` (Work.ChopClip 1: Mixamo's horizontal axe swing) | Mineaxe (axe side) or a copy of the weapon |
| Felling, bare hands | Mixamo Lead Jab or Cross Punch (by pawn) | nothing |
| Mining | Mixamo melee axe downward blow | Mineaxe turned over (pick side), the weapon, or a stone |
| Building high (a wall or door past half, deconstructing, a window) | the same downward blow | a hammer |
| Building low (a floor, furniture, a wall's first half, taking up a floor) | Mixamo One Hand Hack Low (Work.BuildLowClip 1: kneeling, hands at work) | a hammer |
| Earthworks | Mixamo Plant Tree (digging) | nothing |

`workHigh` is a tall building (`fillPercent` 0.75 or more: walls, doors) at 50% or more of its work. The new clip blends
over the old one, so a builder stands up as the wall passes half. Pulling grass and bushes (Pull Plant), sowing and
picking stay with the everyday motions ([pawns.md](pawns.md) "Everyday motions"). All clips are already in the game
(the Mixamo packs and art step `mixamo-extra`); none were downloaded for this.

## Not yet

- Proper building clips (hammering at a wall, kneeling to hammer): Mixamo's packs have none; the axe and hack blows stand
  in with a hammer in the hand.
- A tool wears out; a Mineaxe of other metals (silver, gold, uranium) has no recipe.
- The player's colonist picking a Mineaxe up by itself (take it with the inventory, I).
