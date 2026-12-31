# Lugging a downed pawn (X)

sneed (2026-12-01): "add an animation where you haul a downed or captured pawn where they are back to back and one lugs
them. command for that is X for now. only works if they are downed. must be a smooth fluid animation. also set up ai
animations for taking them to a bed (prisoner or medical, the same thing)."

## The sim (`PawnCarrier`, `PawnCarry.h`)

- **X with nothing in hand** next to a downed person (`CarryPawnCommand{pawn, target, false}`; target `kNoEntity` = the
  nearest within `reachM`): only a downed person who is not in a bed, not held by anyone else (a job's carrier,
  a fighter's rescue, a kidnapper) and on the same level. Animals, machines and standing people can't be lifted.
- **The dead** can be carried too, after anyone living: our own, and enemies the player gave an order for. Laid down beside
  an open grave or pyre they go into it, never into a bed (burials.md).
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
facing never changes. While it is there the carrier's back holds still as one piece (`BodyLifePose::braced`,
[body-life.md](body-life.md)): it had rounded, twisted and heaved under the other. Its place: shoulders 27 cm above the carrier's, back to back, then **measured**: both pawns'
drawn backs (body, clothes, a worn pack's model) are read off their meshes in the bone's space, gridded up the spine
and across it (2 by 3 cm), and the carried body is moved as one piece (tipped up to 20 degrees a fit, slid up to 4 cm
up the spine in all) so the backs press 1.6 cm into each other (1.1 cm onto a pack, which gives less) over all but the
deepest 5% of the grid (flesh gives that much; a shoulder blade's tip may press deeper, but no spot more than 3 cm, and on a pack just clear, whose hard edges go deeper with the stride; the depth a spot is judged by is the shortest way out) and the mean gap down the middle
is as small as it gets. With a pack the gap that counts is over the pack's face where it stands proud of the back (not
its straps). The two heads keep 3 cm between them (both as 9 cm thick lines from neck to head, as the smoke test
measures them): on a deep pack the flattest place tips the body far over the pack's top, its head onto the carrier's, so
the head room weighs more than any gap. Fits follow each other while it settles (0.3 s apart, 3 to 8 of them) until another would hardly
better it, then it **holds still**: later measures only measure (a refit
every few seconds had turned it 3 to 5 degrees each time); a pack put on or off settles it again. The pose: arms back
over the carrier's shoulders, elbows on the shoulder tops, then the forearms hang down the carrier's front by gravity
(sneed 2026-12-14: the carrier's arms bent up holding the wrists at the chest looked like chicken wings). **The carrier's
arms are not posed at all**: they swing and work normally, as when hauling anything on the back, except that an elbow
swinging into a hanging leg gives way: the whole arm turns at the shoulder, outward and a little ahead, by just enough
(at most 30 degrees; `FMakeHumanArmsAsideNode`, after the arm solver). `Pawns.CarryHoldWrists 1`
brings back the old wrists-in-hands hold. Legs hang **by gravity, not by the torso**: thighs 46 degrees off straight down, out behind
(level, away from the carrier and toward the feet, so it holds when a leaning carrier lays the body flat), shins
hanging, knee folding toward the body's back (15 to 105 degrees); knees and feet are kept 11 and 9 cm off two walls,
the carrier's back (a plane 13 cm behind its spine bone) and a level wall 16 cm behind its pelvis, so a forward lean
drapes the legs along the back instead of into it or round its sides, and out of 16 cm balls round its shins, feet and
forearms where they are drawn (a heel kicked up behind). Head a little forward and to the side (hair falls
behind, off the carrier's face). Only legs and head sway: gravity as they feel it is a spring after the real pull less
the carrier's speeding up (at most 12 degrees off). Slung weapons on either back are put out of sight while a body is
carried. The carrier leans 20 degrees into the weight.
**The rules are plain C++** (`ColonySim/CarryPose.h`: `fitBacks`, `armAside`; tests in `CarryPoseTests.cpp`), the same
for every size, build and race; Unreal only reads the drawn backs and legs and lays the answer on. The carried
back is not curled to the one under it: tried on 2026-12-26, it closed 0.2 cm more on average over 36 pairs of bodies, but
what was drawn after it differed from what was worked out by 1 to 3 cm, and the three fits allowed then froze some pairs
half way (4.5 to 6.4 cm apart while running). A body moved as one piece is drawn as worked out.
How deep the backs are in each other is compared at the same places, not cell against cell: where they are steep (over a
pack's edge) a cell alone spans 3 cm of depth.
In the log, "BodyCarry fit" is each measure ("moves", "lies well", "held"), and "BodyCarry backs" the two shapes in mm
(`backsText`), once when it lies still and at most twice more where it is drawn 2 cm worse than it could lie.
Smoke test `carry` checks it: glued every frame, chest drift on the bone under 0.5 cm and 0.5 degrees once settled,
backs pressed on average under 2 cm (4 cm at the deepest) with a mean gap under 4.5 cm averaged over the phase (2 to 4.5 cm
measured down the middle, spine groove and small of the back included, as the random bodies differ) (8 cm on a
jump pack: its round tanks leave hollows), no carried leg, arm or head into the carrier's legs, arms or head (the
touching pair and where they meet are named); left knee bend and thigh angle noted; pictures from five sides in a
cleared yard.

`UBodyCarrySubsystem` draws it (see [weapon-hold.md](weapon-hold.md) "Carrying a body"); the carrier stands still over
a lift or lay (`AProtagonistPawn::Move`). `UHandsOnSubsystem` shows the prompt: "X: carry Name", "Lifting Name...",
"Carrying Name  X: put in the bed / set down".

## In both arms

sneed 2026-12-25: "if a friendly pawn rescues someone not in combat they hold them on the front perhaps"; the player keeps carrying "on their back still
to keep arms free"; "others might do it too i will decide later". The hold itself is [flight.md](flight.md) "In its arms", one rule for all.

| Who | How | Switch in `Rules/PawnCarryRules` |
|---|---|---|
| winged people | always in both arms, no room on the back | none |
| a rescuer, not drafted, no enemy near | in both arms | `frontRescue` true |
| a rescuer in a fight (drafted or `RaidSystem::dangerNear`) | on the back | `frontInDanger` false |
| captures and arrests | on the back | `frontCapture` false |
| the player's colonist | on the back | `frontPlayer` false |

It is settled as the lift begins (`JobSystem::carriesInFront`, kept in the job's `count`) and doesn't change on the way. The rescuer walks up to 0.62 m,
looks at them and takes `frontLiftSeconds` (2.6) up and `frontLaySeconds` (1.6) down. `ThingView::carryFront` tells Unreal: the lift and the lay are the
kneeling pose of `FlightPoser` for anybody (`ASimPawnActor::UpdateFlight`), between them it walks as ever with its arms round them (`BodyCarryArms.cpp`). The smoke phase is `flight_front`.

## Not yet

No proper back-carry mocap clip; the bend, the hands' reach and the glued pose stand in. Long strand hair between the backs is not kept out. Carrying up stairs or ladders works as
walking does (the body follows); climbing is refused while carrying.

**How it is held (12-27).** One look can catch the carrier between two breaths, so the body is held only after it lay well three looks in a row (at most 12). Held, it gives way outward by 2 mm a look, 4 mm in all, if the back under it presses more than 4 mm too deep; it never comes back in or turns. Over a pack the whole tip (up to 54 degrees) is searched at once, two looks in a row are enough, and the deepest spot is laid 0.5 cm clear: running drives it 3 cm and more deeper, straight out.
