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

**Since 2026-12-22** most of these have a motion capture clip that goes first (`Work.Mocap` 1, `data/defs/Motions`,
[mocap-clips.md](mocap-clips.md) "In the game"): mining, felling, building high and low, taking down, roofs, digging
with a shovel, sweeping with a broom. The table is what plays without the clip. The broom (`motionTools` in
`WorkTools.json`) is held along both fists and tipped so its bristles meet the floor.

`workHigh` is a tall building (`fillPercent` 0.75 or more: walls, doors) at 50% or more of its work. The new clip blends
over the old one, so a builder stands up as the wall passes half. Pulling grass and bushes (Pull Plant), sowing and
picking stay with the everyday motions ([pawns.md](pawns.md) "Everyday motions"). All clips are already in the game
(the Mixamo packs and art step `mixamo-extra`); none were downloaded for this.

## The toolkit

sneed, 2026-12-06: "add a new item (you get one crashlanded) called toolkit. with it you get all the items you need -
hammer, saws, axes, blowtorch for metal work, etc. techwise you can make them industrial age. they speed up respective
jobs by 50% and get utilized when those jobs are done. (and a sowing bag, waterer etc ...)"

Item `Toolkit` (`workTool.kind` "Toolkit", Things/Tools.json): a steel cantilever toolbox, 9 kg, carried in the bag like a
Mineaxe, never a weapon. The Crash Landed starts hand one to the first stranger (`giveTo` "colonist") and the bolt-action
rifle to the player's own colonist (`giveTo` "protagonist"); a reroll on the character screen passes both on. More are
made at a machining table (`MakeToolkit`, Machining research, 80 steel, 15 wood, 2 components; ours).

With a toolkit in its bag a colonist does the matching job `WorkTools.toolkitFactor` (1.5) times as fast and the sim puts
the matching tool in its fist (`JobSystem::toolkitTool`, snapshot `toolkitTool`, a `ToolkitTool`):

| Job (`toolkitJobs`) or bench (`toolkitBenches`) | Tool |
| --- | --- |
| BuildFrame, WindowWork | hammer |
| Deconstruct | hacksaw |
| RepairBuilding | wrench |
| RemoveFloor | chisel |
| Earthworks | shovel |
| SowCrop | sowing bag, then the watering can from 60% of the work (`toolkitSowSecond`, `toolkitSowSecondFrom`) |
| HarvestPlant, CutPlant (not a tree) | sickle |
| Butcher, butcher table | cleaver |
| TendPatient, Operate | first-aid roll |
| crafting spot | handsaw |
| fueled and electric smithy | blowtorch |
| machining table, fabrication bench | wrench |
| tailoring benches | shears |
| stonecutter's table | chisel |
| fueled and electric stove | ladle |

Felling and mining go by the work tool as before; a toolkit with no Mineaxe adds `WorkToolKind::Toolkit`: its hatchet on a
tree and its hammer on rock, at a steel weapon's pace times `toolkitFactor` (it beats hands and a weapon of steel or less;
a Mineaxe always wins). The speed-up is in `constructionSpeed` (build, deconstruct, repair, windows, floors,
earthworks), `billWork`, the butcher, plant and sowing work, tending and operations; only while the job's working step has
a tool, so a bench nobody named (a drug lab, a research bench) goes at its usual pace.

Unreal (`UWorkToolSubsystem`): with `toolkitTool` set the tool is drawn in the right fist from
`WorkTools.toolkitTools.<Tool>.visual` (the Codex model `SM_Tool_<Tool>`, else box parts). On felling, mining,
building and digging it replaces the default hammer or bare hands under the usual clip; at a bench, a crop, a patient or
the butcher table (`EWork::HandTool`) the tool is in the fist with the everyday motion and the weapon holstered.

Models (Codex GPT 6.2 Sol, industrial age): `tools/codex_assets/Toolkit.md` (the box, lids open in `Open`),
`ToolkitTools_Build.md` (hammer, handsaw, hacksaw, hatchet, chisel, wrench, blowtorch, tape measure) and
`ToolkitTools_Field.md` (sowing bag, watering can, sickle, shovel, cleaver, ladle, shears, first-aid roll), one object
per tool, its origin at the grip.

Not yet: colonists don't fetch a loose toolkit by themselves (it is handed over, or taken with the inventory); tools don't
wear out.

## Welding, dust (sneed 2026-12-07 "base work 2")

The snapshot's `welding`: a frame of Metallic stuff past WorkTools `weldFrom` (0.5) of its work, repairing a metal
building, or the toolkit's blowtorch at a smithy. Cosmetic only, toolkit or not: Unreal draws the blowtorch in the fist
(kneeling for low work), a **welding mask** (Codex `WeldingMask`, placed by WorkTools `weldingMask` from the head bone)
with the worn headgear hidden until the welding stops (the apparel itself never changes), sparks (the Codex spark shower)
and a flickering blue-white light at the flame; USoundSubsystem loops `Work_Blowtorch` (freesound 79577/79576, CC-BY).
Building, digging and mining kick up a puff of dust (`AddSurfaceImpact`) at the work every 0.8 to 1.5 s.

## Not yet (Mineaxes)

- Proper building clips (hammering at a wall, kneeling to hammer): Mixamo's packs have none; the axe and hack blows stand
  in with a hammer in the hand.
- A tool wears out; a Mineaxe of other metals (silver, gold, uranium) has no recipe.
- The player's colonist picking a Mineaxe up by itself (take it with the inventory, I).
