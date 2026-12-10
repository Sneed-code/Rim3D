# Lugging a downed pawn (X)

sneed (2026-12-01): "add an animation where you haul a downed or captured pawn where they are back to back and one lugs
them. command for that is X for now. only works if they are downed. must be a smooth fluid animation. also set up ai
animations for taking them to a bed (prisoner or medical, the same thing)."

## The sim (`PawnCarrier`, `PawnCarry.h`)

- **X with nothing in hand** next to a downed person (`CarryPawnCommand{pawn, target, false}`; target `kNoEntity` = the
  nearest within `reachM`): only a downed, living person who is not in a bed, not held by anyone else (a job's carrier,
  a fighter's rescue, a kidnapper) and on the same level. Animals, machines and standing people can't be lifted.
- **Lift**: `liftSeconds` (1.4 real s) standing still, then **carry**: the body follows the carrier, who walks at
  `moveFactor` (0.6). With a body on the back the carrier can't shoot, swing, roll, jump, slide, climb or take cover.
- **X again** (`putDown`): **lay** for `laySeconds` (1.1 s). If a bed's slot is within `bedReachM` (2.6 m) it goes into
  it: a medical or free bed for its own people (`JobSystem::findPatientBed`), a prison bed for anyone else, who becomes
  a prisoner. Otherwise it lies on the ground where the carrier stands.
- It lets go at once if the carrier is downed or loses control, or the body gets up or is gone.
- The numbers are ours (RimWorld lifts a downed pawn instantly and carries it at full speed): `Rules/PawnCarryRules`.
- Saved in section `pawnCarry` (v1): `HandCarry` on the carrier, `HandCarried` on the body; in `Sim::stateHash`.

A **wreck** (a dead or broken-down machine, monsters.md "Wrecks") can be lifted the same way: its chassis rides on the
back and X always sets it down on the ground.

## The AI

Rescue and CapturePrisoner jobs take the same times: `LiftPawn` waits `liftSteps()` and `LayPawn` waits `laySteps()`
(`JobSystem::setLiftTimes`). Corpse hauling still lifts at once. `JobSystem::carryView` gives the same phase and share
as a hand carry, so every carry looks the same.

## Unreal

`ThingView` has `carryPhase`, `carryShare`, `carryToX/Y`, `carryToBed`, `carryPickable` and `carryBedNear`.
**Capture and rescue** (sneed 2026-12-03): standing right over a downed person (their middle within the 1.8 m reach,
in front of your view within about 55 degrees, or under 0.6 m away whichever way you face), the key and word float
over them: **Y Capture** for anyone not on your side, **U Rescue** for a friend. The key lifts them onto your back, the
same carry as X (`CarryPawnCommand`); X sets them down as before (a prison bed for a captive). Both keys are rebindable
(`ERim3DAction::Capture`, `Rescue`). `UHandsOnSubsystem::UpdateDowned` / `DrawDownedLabel`.

**Glued back to back (sneed 2026-12-10, replacing the fireman's carry of 2026-12-07):** "their back is glued to your
back (or jetpack), no gaps; their limbs don't clip anything and they never change their orientation facing; the arms,
legs and head can move a bit but not much under gravity." The lift and the lay stay the ragdoll's (a joint on the chest
carried along an arc), but on the back the body is no ragdoll at all: its physics is switched off and the mannequin body
is fastened to the carrier's `spine_05` (the shoulder blades) with `ASimPawnActor::GlueRagdoll`, drawn in a pose the
carry gives through the animation's recover pose. So it moves with that bone exactly, never a frame behind, and its
facing never changes. Its place: shoulders 27 cm above the carrier's, back to back, then **measured**: both pawns'
drawn backs (body, clothes, a worn pack's model) are read off their meshes in the bone's space, gridded up the spine
and across it (2 by 3 cm), and the carried body is moved (and tipped up to 10 degrees) so the nearest cell is 0.4 cm off
and the mean gap down the middle is as small as it gets. Measured once settled, again to make sure, then every 3 s
(it only moves again for a real overlap or a gap over 1.2 cm); a pack put on or off is measured again at once. The pose:
arms back over the carrier's shoulders, elbows on the shoulder tops, wrists at the carrier's chest in the carrier's
hands (both hands reach there); thighs out 50 degrees from the hips and apart, shins hanging behind with gravity
(knee 15 to 105 degrees), feet pointed, head a little back and to the side. Only legs and head sway: gravity as they
feel it is a spring after the real pull less the carrier's speeding up (at most 12 degrees off). Slung weapons on
either back are put out of sight while a body is carried. The carrier leans 20 degrees into the weight.
Smoke test `carry` checks it: chest drift on the bone under 0.5 cm and 0.5 degrees, backs overlapping under 1 cm with a
mean gap under 3 cm, no carried leg or head into the carrier's legs, arms or head; pictures from five sides.

`UBodyCarrySubsystem` draws it (see [weapon-hold.md](weapon-hold.md) "Carrying a body"); the carrier stands still over
a lift or lay (`AProtagonistPawn::Move`). `UHandsOnSubsystem` shows the prompt: "X: carry Name", "Lifting Name...",
"Carrying Name  X: put in the bed / set down".

## Not yet

No proper back-carry mocap clip; the bend, the hands' reach and the glued pose stand in. Long strand hair between the backs is not kept out. Carrying up stairs or ladders works as
walking does (the body follows); climbing is refused while carrying.
