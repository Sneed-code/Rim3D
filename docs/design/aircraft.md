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

## The Goliath (sneed 2026-12-13)

sneed's piloted walker, made with Codex Astra 6.3 (source `D:\AI2\Models\PilotMech\Warden_Sprint`, its README is the
model's spec): `data/defs/Things/Goliath.json`, a ground machine with `aircraft.walker`. The sim walks it like a tank on
legs (`AircraftSystem::walk`): it turns on the spot toward the way wanted at `turnRate` and strides only once it roughly
faces it (full stride facing, none 60 degrees or more off), never rolls over, steps up to `stepUp`; standing with the
right mouse held, the body follows the look past the guns' `turretYawMax`. Its `steer` is the turn rate and `wheel` the
stride, for the clips. The two miniguns are the rider's gun (`groundGun`).

Unreal (`assets/aircraft.json` `skeletal`, `clips`, `riderBones`, `wreck`): the skinned mech plays its clips by role
(`Mech_GoliathAnimalArmature_<role>`): IdleOff with nobody in it, Idle, Walk / WalkFire / Gallop (run) / Sprint at the
sim's speed over the clip's own, TurnL/R while turning on the spot, Fire standing, and Enter / Exit (Pilot_Enter,
Pilot_Exit: the hatch and seat) when a pilot gets in or out (cut short if it is driven off). The rider's anchors are the
PilotSeat, PilotFoot_L/R and PilotHand_L/R bones, so the body moves with the seat. Sounds are the def's `visual.sound`:
`step` / `sprint` on each footfall (half a stride clip), `servo` starting a turn, `hatch` at both ends of the hatch clip,
`hit` when its health drops, `shot` from the gun. Shot down (Wreck), it breaks into the eight `wreck` pieces
(SM_Mech_Goliath_Wreck_<piece>, charred maps), each in a box of its size under physics, thrown out and up.

Art: `goliath-copy` copies the source into `assets/raw/goliath`; `goliath-prep` (Blender, `tools/goliath_prep.py`) cuts
the 8K maps to 4K, strips the Root bone's travel and turn from every clip (the sim moves it), exports the GLB with all 44
clips, and the wreck pieces with their charred maps; `goliath-art` imports them (AnimalArt and GunArt with
`-List=assets/goliath_art.json`).

## The Vanguard warsuit (sneed 2026-12-15)

A 3.4 m, 2,400 kg pilot suit with an opening back, made by Codex Astra 6.3 medium in one run (`tools/astra_suit/BRIEF.md`,
outputs in `Rim3D_Codex\_suit\Vanguard`). Five defs, one per weapon (`data/defs/Things/Vanguard.json`: greatsword,
warhammer, war axe, battle rifle, plasma cannon), each a ground walker with an `aircraft.suit` block; the weapon adds its
mass and rides on the back (`Holster_Back`) until the pilot is in, then is drawn to `Grip_R`.

- **Sim** (`AircraftSystem::suitStep`, `Aircraft.h` `SuitSpec`/`SuitWeapon`): mounting starts `SuitBoard::Enter`
  (`enterSeconds` 7.5 = Hatch_Open 2.5 + Pilot_Enter 5.0; the suit stands still); dismounting starts `Exit` (7.0 s) and
  the pilot stands `entryBehind` m behind at the end. Melee: a press is one light blow (a three-blow string while presses
  come within `comboSeconds` of the last blow's end), holding LMB is a heavy blow (`PilotCommand.heavy`); impacts at the
  clip's contact frame strike enemy pawns in `reach`/`arc` (stagger; heavy knocks down, the hammer's in `heavyRadius`)
  and other factions' machines. Guns fire `weapon.gun` from `muzzle` every `fireEvery` steps; magazine and reload (R),
  the plasma charges `chargeSeconds` before each shot (let go and it is dropped). Below half health it smokes (`Gas`);
  wrecked it throws its pilot out of the back at `ejectSpeed` (`ejections()`), and the wreck smokes and burns 120 s.
  Saves: aircraft section v4, commands v15.
- **Unreal** (`UAircraftSubsystem::MakeSuit`/`PoseSuit`, `assets/aircraft.json` `suit`): boarding clips held at the
  sim's share (HatchOpen then Enter; Exit then HatchClose) and the pilot's own `Mixamo/Pilot/A_Pawn_Enter`/`Exit`
  played in the suit's frame (`APawnActor::PlaySuitClip`); weapon clips `<Weapon>_<Part>` held at the act's share;
  plates (`Plate_*` bones) hidden at 2/3 and 1/3 health with a break sound, sparks, then live fire on `Fx_Fire_Pack`;
  pilot breathing every 4 s; the wreck falls into Astra's ten burnt pieces (masses from its manifest) and the weapon
  drops as a physics body.
- **Art steps**: `vanguard-copy` (tools/vanguard_copy.py, no Blender: copies the GLB, weapon/wreck FBXs with maps renamed
  for `slotTextureDir`, and the pilot clips into `game/Saved/Mocap/Pilot` + mixamo.json), `vanguard-art` (AnimalArt +
  GunArt `-List=assets/vanguard_art.json`), `vanguard-pilot-clips` (MakeHumanArt -Clips -Only=Pawn_*). Sounds are
  committed in `game/Content/Rim3D/Sounds/cues/Vanguard_*`.
- **Test**: `tools/vanguard_test.ps1` (pcqueue; smoke `aircraft` phases `aircraft_vanguard`, `_fight`, `_eject`).
- Not yet: built at a bench (waits for the star port / vehicle bay "bill makes a vehicle" recipes), Pawn_Eject clip
  (the sim throws the pilot; the clip is imported but unused), torso aim clips (Aim_Up/Down/Left/Right).

## Not yet

- The Goliath: the pawn climbing the ladder by its Entry bone (it rides the seat in now), the torso turning to aim
  (AimOffset poses), its shoulder rockets, LOD1/LOD2, headlights and wetness.

Building or buying machines, AI pilots for raiders' drones, landing pads as buildings, damage to parts (a shot-off
ring), passengers in the gunship, the gunship's pilot seats drawn with pawns.
