# Flying machines and the jump pack

sneed, 2026-12-03: "a jetpack (jump pack) with blue flames that is equipped on the back and allows short bursts of flight;
a gunship (twin fan rings, scaled to size), a ridable drone with a turret at the front; realistic take off, landing and
flight patterns."

RimWorld has the jump pack (Royalty) but no gunships or riding drones: those numbers are all ours (`"ours"` in the defs).
The gunship is an **original design**, not a copy of any game's vehicle or name.

## The jump pack

- Def `Apparel_PackJump` (`data/defs/Things/Batch16.json`), RimWorld's numbers: range 23.9 m, 100 chemfuel holds five
  jumps of 20, 0.5 s warmup, 100 hp, 3 kg, 645 silver; made from 30 plasteel, 3 components, 100 chemfuel. Block
  `jumpPack`: `range`, `fuel`, `fuelPerJump`, `warmupSeconds`, and ours: `speed` (14 m/s), `maxRise`, `minArc`,
  `clearance` (the arc's shape).
- `JetJumpCommand{pawn, x, y}` (the player only, as in RimWorld where NPCs never jump): the pawn must wear a pack with
  fuel and not be riding. `ParkourSystem::jetJump` starts a `TraverseKind::Jet` traverse: it crouches for the warmup,
  then flies a straight line with a raised arc (high enough to clear what is between, at least `minArc`), clamped to the
  range, and lands into a crouch. Unlike RimWorld it hops walls (the arc rises over them).
- The fuel lives on the pack (`JumpPackFuel`, saved in section `jumpPacks`); the snapshot shows the wearer's
  `jumpPackFuel` (the share of the tank, 0 to 1; -1: none worn) and `jumpPackJumps`. **Refuel:** every 30 steps a pack under its cap takes chemfuel
  from its wearer's bag, one unit a unit (`Sim::jumpPackStep`), while not mid-move.
- **Heroic leap (sneed 2026-12-07, replaces the 20 bursts of 2026-12-03):** "jump packs work like World of Warcraft's
  heroic leap - tap K and you see the small circle in the distance where you can jet to, left click and it does it; the
  range can be gigantic; 200 sec of fuel, air time = fuel use; you are a solid thing, you can't fly through cliffs or
  walls". The def now has `range` 2000, `fuel` 200, `fuelPerSecond` 1 (no `fuelPerJump`), `speed` 20, `maxRise` 40 and
  `arcPerMetre` 0.15 (a long leap arcs high). The sim charges the flight's seconds (`Traverse.steps - catchSteps`) and
  gives `jetJump` the fuel's seconds as `JetJumpSpec.maxSeconds`: a short tank lands short. The way is still checked
  against everything under it (it rises over a wall or cliff, never through one; past `maxRise` it lands short), at most
  ~80 landing spots tried.
- **Unreal:** **K** starts aiming (`AProtagonistPawn::TryJet`, `TickJetAim`): a blue ring is drawn where the crosshair
  meets the world, traced 1.5 km out (`JetAimPoint`, the sim's own trace); **left click** leaps there (Attack and
  Aim are held off meanwhile); K again, right click or Esc stops aiming. Nothing under the crosshair (the sky): no ring,
  no leap. T only jumps. The pawn plays the
  fall loop through the air. The pack is worn as a `visual.backProp` (a rigid model on `spine_03`, placed like a head
  prop); its flame meshes (`flames`) show only while a Jet traverse runs, stretched and flickering with a blue light, and
  cue `Jet_Burst` plays on ignition (`ASimPawnActor::MakeBackProp`, `UpdateJetFlames`).
- The gun range gives the player a pack and 300 chemfuel.

## Aircraft (sim)

`AircraftSystem` (`Aircraft.h`): machines that are not pawns, each with an id, def, faction, phase, position (z in
metres absolute), velocity (m per real second), yaw (radians, along +x is 0), pitch and roll (degrees), ring `tilt`
(0 hover, 1 cruise), `gear` (1 down), fan `spin`, turret yaw and gun pitch, hp, rider, order and pad.

- **Phases:** Parked, Spooling (fans spin up over `spoolSeconds`, no lift), Lifting (straight up `liftHeight`, gear up
  above `gearUpHeight`), Flying, Landing (over the pad, slowing to a hover, down at `landSpeed`, gear down), Settling
  (fans spool down), Crashing (falls, tumbling), Wreck (stays `wreckSeconds`).
- **Flight model:** two regimes. Fan-borne (rings level or nearly): moves any way at up to `hoverSpeed`, nose turned on
  its own at `turnRate`. Wing-borne (rings tilted past half and faster than hover): flies the way it points and turns by
  banking, no tighter than `maxBank` allows at its speed. A way wanted more than 70 degrees off the nose makes it slow
  into the turn (rings come up, it pivots) instead of flying a wide circle. Pitch follows acceleration (nose down to
  speed up), roll follows the turn or a sideways push. It never goes under `minClearance` over the ground or a roof.
- **Autopilot orders** (`AircraftCommand`: Spawn, Patrol, Return, Hold, Mount, Dismount, Remove): Patrol starts it if
  parked and orbits the spot at `orbitRadius` and `cruiseHeight`; an enemy within `sensorRange` gets gun runs (in at
  `attackHeight`, guns firing as the turret bears, a rocket salvo nose-on, past it break away and climb, round again).
  Return flies home fast, slowing to a hover over the pad, then lands. Hold lands where it is.
- **Weapons:** a gun (a Things weapon def: the kestrel has RimWorld's autocannon turret gun, the skyrider the
  mini-turret's) fired through `CombatSystem::fireFrom` from the muzzles in bursts; rockets (the triple rocket launcher).
- **Hits:** bullets meet its `hitSpheres` (`CombatSystem::setAirTargets`); `armor` stops a share. At 0 hp it crashes and
  bursts (`crashBlast`) where it hits the ground, throwing its rider off.
- **Riding** (`rideable`): Mount within `mountReach` while parked or hovering low; the rider is slaved to the seat
  (snapshot posture Sit, `riding` = the machine's id) and cannot shoot or swing. `PilotCommand` each step: way (world
  frame), up/down, boost, fire, and `steer` with `steerYaw`/`steerPitch`. Dismount sets it down first.
- **Rider flight (sneed 2026-12-03):** the nose keeps its heading while the rider moves (moving steers the drone, not
  the rider). With `steer` (right mouse held) the nose turns to `steerYaw` and the gun pitches to `steerPitch` (the
  view's), the body tipping a third of that; let go, it levels out like a quadcopter and keeps the new heading.
  `aimPitch` holds the gun's pitch.
- **Rider gun (the skyrider's minigun):** RimWorld's minigun def fired from the twin muzzles along the nose at
  `aimPitch` (`AircraftSystem::riderAim`, converging on that line `gunRange` out). Winds up for `spinUpSteps`, then one
  shot every `gunEvery` steps while held (15 a second, no bursts); each shot adds `heatPerShot`, it cools `coolPerStep`,
  and the spread runs from `gunSpread` cold to `gunSpreadMax` hot. Snapshot `aimPitch`, `spread`, `spinUp`.
- Saved in section `aircraft` (defs by name); hashed; `Snapshot::aircraft`.

## Defs

`data/defs/Things/Aircraft.json`: `Gunship_Kestrel` (13.5 m long, 11.5 m wide, 1800 hp, 45% armour, cruise 24 m/s,
patrol radius 50 m) and `Drone_Skyrider` (2.8 x 2.4 m, 350 hp, 14 m/s, boost 26, seat 0.95 m). Sounds `visual.sound.loop`
(`Aircraft_FanLoop`, `Drone_FanLoop`), pitched with the fans' spin (USoundSubsystem).

## Unreal

`UAircraftSubsystem` draws each machine from the snapshot, blended between steps: the body and each moving part
(`assets/aircraft.json`: role tilt, spin, gear, yaw, pitch, barrels; pivots from there or the prep's `_info.json`),
a dust downwash low over the ground, a gun glow while firing. Without the model, boxes. **F** near a skyrider gets on,
F or **E** gets off. Riding: W/S/A/D along the drone's nose, **Z up, X down**, sprint key boosts, the mouse looks round
freely, **hold right mouse** to steer and aim (the nose follows the view), left mouse fires the minigun
(`UProtagonistSubsystem::OnBeforeStep` sends PilotCommand in place of DirectMove). The hand weapon is holstered; the
rider plays no shooting clip.

### The seat (sneed 2026-12-03: "you'd straddle it so the feet are on the foot pads")

One system for anything a rider straddles. A machine's `rider` block in `assets/aircraft.json` gives, in metres
forward/left/up of its middle, `seatM` (the saddle's top), `footLM`/`footRM` (the pads) and `handLM`/`handRM` (the
grips): for the skyrider, the Codex model's SEAT, FOOT_ and HAND_ sockets. A machine without one gets a saddle at the
def's `seat` with pads and grips placed round it. `UAircraftSubsystem::GetRiderSeat` turns them into the world through
the machine's frame this frame (the same blend it is drawn with); `ASimPawnActor` puts the body there turned and tipped
with it, and `UMakeHumanAnimInstance::SetSeat` fits the body: `FMakeHumanSeatNode` brings the hips onto the saddle (the
hip joints `HipAboveCm` over it, 11% of that skeleton's leg) and solves each leg as two bones so the ankle (its own rest
height over the sole) lands on its pad with the knee forward and out; the arm solver then puts both hands on the grips,
bowing the torso forward to reach. Short and tall bodies both fit: a short leg reaches as far as it can, a long one bends
more. Only MakeHuman bodies (creator people) have the node.

### Crosshairs (sneed 2026-12-03)

Every ranged weapon draws a crosshair of its kind (`UProtagonistSubsystem::DrawCrosshair`): pistols a ring, rifles four
ticks, snipers fine open lines, shotguns a wide ring, spray weapons (minigun, LMG, heavy SMG, machine pistol, turrets)
brackets round a ring that opens while the trigger is held, launchers a chevron with drop marks, bows a post with drop
marks; fists and melee only the dot. Riding, the crosshair is the drone gun's own line (where it meets the ground or 50 m
out), its ring the sim's spread there, opening as the barrels heat, with an arc filling while it winds up.

**Gun range keys:** P a skyrider beside you; Shift+P or **Shift+K** our kestrel takes off 35 m behind you and patrols the
field; Ctrl+P a hostile kestrel comes from beyond the targets. (New targets moved from K to Home; the battle scene's new
battle moved from K to End.)

## Crew seats and the door gunner (sneed 2026-12-13: the Heron)

`Helicopter_Heron` (Aircraft.json, ours: RimWorld has no helicopters; Codex Astra 6.3 model, `tools/codex_assets/astra`):
a utility helicopter flown like the skyrider (fan-borne only, `tiltRate` 0, 35 m/s, boost 50) with **crew seats** past the
pilot's: `crewSeats` (triples, forward/left/up), `gunnerSeat` (index), the door gun (`doorGun` RimWorld's LMG and its burst
and cooldown, `doorMount`, `doorYaw` 90 = out of the left door, `doorArc` 75, pitch -60..15, `doorRange` 40, ours).

- **Boarding** (`AircraftSystem::board`, `AircraftAction::Board` with the seat in `tile`, -1 the gunner's if free, then
  any; Mount with the pilot's seat taken boards too; `BoardAll`: every free colonist within mountReach + 6 m gets in, nearest
  first). Only on the ground or hovering under 1.5 m slower than 3 m/s (a ground vehicle under 2.5 m/s), within reach.
- **Aboard** (component `Aboard`): no jobs, no fighting (JobSystem and Fighters skip them), their position follows the seat;
  the snapshot sits them there (`ridingSeat`), the gunner facing along his gun. Downed or killed aboard, they ride on until it
  is down, then are laid beside it.
- **Out**: Dismount by a crew member works only on the ground (the same rule); the pilot setting it down lets everyone out
  by the doors (the seat's side). A trip to another tile takes them along first (`releaseCrew`).
- **Door gun** (`doorGunStep`): a player in the gunner's seat aims it with PilotCommand (the view's line, 40 m out) and
  fires with the trigger; anyone else picks the nearest enemy inside the arc and range once a second, swings at 150°/s
  and fires bursts once on (4°). It never fires through the cabin (the arc).
- **Shot down**: the crew ride it down and are thrown clear when it hits (hurt by 0.6 of the impact speed); a ground
  vehicle wrecked or rolled throws its passenger like its driver.
- Saved in section `aircraft` version 4; hashed.
- **Unreal** (`assets/aircraft.json`): roles `slide` (doors, open on the ground or with crew in), `doorYaw`/`doorPitch`,
  `blur` (the rotor disc at speed), `break` (blades, tail boom, panels: knocked off and flung free when it goes down, then
  lie on the ground), and the wreck gets the char overlay. Crew are seated by `GetRiderSeat` (feet on the floor, hands on
  the knees or the gun's grips). **G** (BoardAll) while flying or driving; E gets a crew member out.

## Not yet

Building or buying machines, AI pilots for raiders' drones, landing pads as buildings, damage to parts (a shot-off
ring), passengers in the gunship, the gunship's pilot seats drawn with pawns.
