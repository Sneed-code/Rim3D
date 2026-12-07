# Artificial limbs

sneed, 2026-12-04. Arms and legs come in five tiers. Each is a whole limb from the shoulder or the hip down, fitted by
surgery (`surgery.md` "Artificial parts in the body"). Material costs come later (sneed: "we'll look at material costs
etc later").

| Tier | Def (arm / leg) | Works at | Damage taken | Stamina use | Looks |
|---|---|---|---|---|---|
| Wooden | WoodenArm / PegLeg | 50% | 100% | 125% | carved wood, iron hinge, leather cuff |
| Prosthetic | ProstheticArm / ProstheticLeg | 90% | 100% | 110% | a mannequin's limb in polymer |
| Mechanical | MechanicalArm / MechanicalLeg | 100% | 80% | 80% | an open robot limb, pistons and plates |
| Bionic | BionicArm / BionicLeg | 120% | 80% | 80% | the old limb with notches, seams and plates |
| Archotech | ArchotechArm / ArchotechLeg | 150% | 80% | 80% | the old limb with a few fine glowing wires |

Efficiency, damage and the free wooden limbs are sneed's numbers. The stamina factor is ours: it is his "energy
penalty", and wooden and prosthetic limbs cost more stamina while metal ones cost less (`Hediffs.json` addedPart
`staminaFactor`, `damageFactor`, `limbTier`, `wholeLimb`, `freeFit`). Archotech limbs come from quests and are rare;
there is no research for them.

## Free wooden limbs

A doctor who is treating a colonist plans a peg leg or wooden arm for every missing limb (`SurgerySystem::planFreeLimbs`,
checked every 60 s). It costs nothing, never fails and is quick (180 s). Better limbs are fitted by the player's own bill
and use the item.

## Breaking instead of being lost

An artificial limb has no blood and no pain, and it doesn't heal on its own. A blow that would cut off a natural limb only
breaks an artificial one at its top (the injury is `ArtificialDamage`, to 0 hp). It stays on the body:

- a broken arm hangs limp from the shoulder on a swinging spring (`FMakeHumanLimpArmNode`), and a broken leg drags like a
  badly hurt leg;
- it counts as 0% until it is mended. Anyone who can craft mends it where the owner stands: no bed, doctor or surgery
  (`JobType::RepairLimb`, 240 s for a whole limb, `MedicineRules artificialLimbs.repairSeconds`);
- it is only lost when the pawn dies (it drops with the body, or comes off when the body is stripped or torn apart) or when
  surgery takes it off to fit it on someone else.

Hits on an artificial limb make no blood or wounds. Metal ones (mechanical and up) throw sparks like a machine's plates
(`BloodSubsystem::DrawHit`, `UFightSubsystem::SpawnMachineHit`).

## How it is drawn

Each limb is a Codex model (`<Rim3D_Codex>/Limb_<Def>/Limb_<Def>_Worn.glb`), made on the reference body in
`limb_reference.glb` beside it (`tools/makehuman/limb_reference.json`). Each has one object per bone (upperarm, lowerarm,
hand and finger bones, or thigh, calf, foot, ball), a `cuff` that hugs the stump, or one `overlay` for bionic and archotech.

`tools/makehuman/mh_limbs.py` fits every limb to each creator body and each build variant, both sides, in the garments-fit
art step:

- rigid parts follow their bone, scaled to the bone's length and the limb's girth;
- the cuff and the overlay are moved to the target's skin at the same offset they had on the reference;
- rigid parts are weighted 1 to their bone, and the cuff and overlay copy the skin's weights;
- the body's build morphs come with them, so a limb fits any body size snugly.

The makehuman-garments step imports each limb as garment `SK_MHG_<Base>_Limb_<Def>_<L|R>`, with its own metal and glow
material (`M_MH_Limb`). In the game, `ASimPawnActor::ApplyLimbs` (PawnLimbs.cpp) reads `ThingView::limbTiers` and
`limbsBroken` and draws each limb on the body's pose like a garment. Wooden, prosthetic and mechanical limbs hide the natural
limb's skin under them (body cover bits 27 to 30: arm_l, arm_r, leg_l, leg_r). Bionic and archotech limbs lie over the skin,
which stays. When a limb is fitted where one was lost, the folded-away limb unfolds again and its stump caps go
(`RestoreSevered`), so there is no gore under it.

## On the ground

Each limb is also an item with its own Codex ground model (`Limb_<Def>.glb`, `assets/codex_art.json`), imported by
the codex art steps.

## Not here yet

- Material costs and crafting recipes for prosthetic, mechanical and bionic limbs (sneed: later).
- Raiders wearing limbs by their tech level.
