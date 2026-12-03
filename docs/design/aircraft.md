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
- **Unreal:** T jumps; **T again in the air** bursts to the crosshair (`AProtagonistPawn::TryJet`). The pawn plays the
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
  frame), up/down, boost, the aim point (the nose and turret follow it) and fire. Dismount sets it down first.
- Saved in section `aircraft` (defs by name); hashed; `Snapshot::aircraft`.

## Defs

`data/defs/Things/Aircraft.json`: `Gunship_Kestrel` (13.5 m long, 11.5 m wide, 1800 hp, 45% armour, cruise 24 m/s,
patrol radius 50 m) and `Drone_Skyrider` (2.8 x 2.4 m, 350 hp, 14 m/s, boost 26, seat 0.95 m). Sounds `visual.sound.loop`
(`Aircraft_FanLoop`, `Drone_FanLoop`), pitched with the fans' spin (USoundSubsystem).

## Unreal

`UAircraftSubsystem` draws each machine from the snapshot, blended between steps: the body and each moving part
(`assets/aircraft.json`: role tilt, spin, gear, yaw, pitch, barrels; pivots from there or the prep's `_info.json`),
a dust downwash low over the ground, a gun glow while firing. Without the model, boxes. **F** near a skyrider gets on,
F again gets off. Riding: W/S/A/D along the view, Space up, C or Left Ctrl down, sprint key boosts, left mouse fires at
the crosshair (`UProtagonistSubsystem::OnBeforeStep` sends PilotCommand in place of DirectMove).

**Gun range keys:** P a skyrider beside you; Shift+P our kestrel takes off 35 m behind you and patrols the field; Ctrl+P
a hostile kestrel comes from beyond the targets.

## Not yet

Building or buying machines, AI pilots for raiders' drones, landing pads as buildings, damage to parts (a shot-off
ring), passengers in the gunship, the gunship's pilot seats drawn with pawns.
