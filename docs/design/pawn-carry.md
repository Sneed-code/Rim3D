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

**Over the shoulder (sneed 2026-12-07):** the carried body rides a fireman's carry: its pelvis on the carrier's right
shoulder, its chest hanging behind the carrier's back, head down, its back to the camera; the carrier's right arm wraps
its knees (soft joints at both calves and the pelvis), the left hand is free. The chest joint allows only 3 to 4 degrees,
so the back stays put; arms, head and lower legs swing as a ragdoll with heavy damping (linear 0.8, angular 5) so they
move like a real weight, not a rag. A worn back pack (any `visual.backProp`, the jump pack) pushes the body out onto the
pack's outer side. A downed pawn that was crawling goes limp the moment it is carried (it used to stay in the crawl clip
glued to the carrier). Rescue (U), capture (Y) and X all use it.

`UBodyCarrySubsystem` draws it (see [weapon-hold.md](weapon-hold.md) "Carrying a body"); the carrier stands still over
a lift or lay (`AProtagonistPawn::Move`). `UHandsOnSubsystem` shows the prompt: "X: carry Name", "Lifting Name...",
"Carrying Name  X: put in the bed / set down".

## Not yet

No proper back-carry mocap clip; the bend, the arm reach and the joints stand in. Carrying up stairs or ladders works as
walking does (the body follows); climbing is refused while carrying.
