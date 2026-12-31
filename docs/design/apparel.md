# Apparel: clothes and armor (C15)

Code: `ColonySim/Apparel.h`, `Private/Apparel.cpp` (items, outfits, wearing, wear and tear, taint,
thoughts), `Private/ApparelJobs.cpp` (the jobs), armor in `Private/Combat.cpp`. Tests:
`Tests/ApparelTests.cpp`. Data: `data/defs/Outfits/Outfits.json`, `Rules/Rules.json` (`ApparelRules`),
the clothes thoughts in `Thoughts/Thoughts2.json`.

## A piece of apparel

An apparel item is a Thing with `HitPoints` and, for a garment made of a stuff (cloth, leather,
devilstrand...), `MadeOf{stuff}` and `Quality{level}` (0 awful to 6 legendary; no `Quality` means
normal). A worn piece is off the map and listed in the wearer's `Gear::apparel`.

**Mitigation** (`ApparelStats::mitigation`, since 2026-11-15): sneed's clothing and armour layers, damage
classes and % numbers replace RimWorld's armor ratings; see [armour.md](armour.md). **Insulation**: every
regular garment gives +10 cold and +2 heat; armour keeps its def's (or stuff's) `insulationCold` and
`insulationHeat`; both times the quality's insulation factor. Hit points are the def's times the stuff's
factor. Without a stuff a `stuffRequired` garment is worth nothing.

**Combat** divides every hit by each counted piece's % ([armour.md](armour.md)); the pieces that took damage off
share 1 hit point's worth of **durability** per 4 damage of the hit (random rounding). Bullets and melee blows (F8) share `CombatSystem::hitPawn`, which lists the pieces that wore (`PawnHitResult::wear`); the caller applies it with `wearApparel`. Worn
pieces are not destroyed, except basic clothes past 0 durability: see [apparel-durability.md](apparel-durability.md).

## Wear and tear, tattered, dead men's clothes

**Changed 2026-10-27** (sneed): worn apparel wears its durability, not its hit points, and is tattered only at 0
durability (-1, -20% armor and insulation). The rules are in [apparel-durability.md](apparel-durability.md); in short:

- Each worn piece wears 0.4 hit points' worth of durability a day (checked hourly).
- At 0 durability it is tattered: thought -1 a piece, up to -3 (`TatteredApparel`), 67% of its mitigation and 80% of its insulation.
- When a human dies wearing something it loses 15 to 40% of its durability and is `Tainted` for good.
  Wearing tainted clothes gives "wearing a dead man's clothes": -5, -8, -11, -14 for 1, 2, 3, 4 or
  more tainted pieces, with no duration; Bloodlust pawns don't mind. Taking the clothes off ends it.
- Naked (RimWorld's "psychologically nude": a man with his legs uncovered, a woman with her legs or
  chest uncovered): -6. Nudists get +20 naked and -3 when
  clothed (`NudistNaked`, `NudistWearingClothes`).

The thoughts are Thoughts defs whose `situation.condition` (`noApparel`, `apparelOnNudist`,
`apparelTattered`, `apparelTainted`) the apparel system answers: `MoodSystem::addSituation` registers
a function that gives a stage number; `situation.trait` and `situation.notTrait` limit a thought to
pawns with or without a trait. 
## Outfits

An outfit policy (`Outfits.json`: Anything, Worker, Soldier, Nudist, Armour for fights, Nudist dressed for fights) lists the apparel defs it
disallows, a hit-point share range and a quality range. Ids are 1, 2, 3... in the order made. A pawn
follows its `PawnOutfit` (default: the first outfit, "Anything"). Commands: `SetOutfit{pawn,
outfit}`, `EditOutfit{...}`, `AddOutfit{name}`, `RemoveOutfit{outfit}` (pawns on it go back to the
default; the first can't go), `SetOutfitFightGear{outfit, armourInBag, clothesInBag}` (gear kept in the bag
and put on for fights, [armour.md](armour.md) "Fight gear in the bag"). `SetOutfitLook{outfit, female, look}` changes only how the
clothes of its women or men are drawn ([casual-clothes.md](casual-clothes.md) "Looks"). The snapshot lists the outfits and each
pawn's outfit.

## Changing clothes (think node)

`thinkApparel` sits after the schedule and before work. A pawn with a worn piece its outfit doesn't
allow takes it off first (job `WearApparel` with `count` 1; fight gear goes into the bag with `count` 2, and
lying fight gear is picked up into the bag with `count` 3); else it looks for the lying apparel
that gains most (`ApparelSystem::score`: armor by type, insulation, hit points, taint penalty) by at
least `minGain` within 50 m (ours) that it can reach and nobody else reserved, walks there and puts
it on (60 steps per piece; what it replaces drops where it stands). It keeps looking while it
finds things; once nothing is found it waits 1,200 steps (`nextCheck`). Scenario colonists start
dressed (`colonistApparel`), nudists not. Controlled colonists are left alone like every think node.

## Stripping

`StripCommand{thing, strip}` marks a downed or dead pawn. A colonist with Hauling work walks to it
and takes the apparel and weapon off, 60 steps a piece, leaving them on the ground (`StripGiver`,
job `StripPawn`; the work type's tasks are now Refuel, Strip, HaulToStockpile). The mark goes when
nothing is left, or the pawn gets up.

## For later tasks

- E2 (temperature): `ApparelSystem::insulation(pawn, cold, heat)` gives the degrees the comfortable
  range widens.
- C14 (crafting) makes apparel with `ApparelSystem::make(def, stuff, quality, cell)`.
- P4 (repair) mends hit points and durability; U16 draws `Snapshot::apparel` layers, torn by `hitPointShare`
  ([clothes-draw.md](clothes-draw.md)). Apparel defs may say `apparel.hidesHair: true` (tuque, simple helmet) so the
  hair is not drawn through them.

## Save and hash

Section `apparel` 2 (2 adds durability): per thing `SaveApparel` (stuff, quality, tainted, strip mark, outfit,
`nextCheck`), the outfits and the next outfit id. The five commands are saved by name. Worn items are
saved as before through `Gear`.
