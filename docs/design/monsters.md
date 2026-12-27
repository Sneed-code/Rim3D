# Mechanoids and chitinid hives

Code: `ColonySim/Monsters.h`, `Private/Monsters.cpp` (`MonsterSystem`); small changes in `Combat.cpp`
(natural armor), `Health.cpp` (`race.mechanical`) and `Melee.cpp`. Tests: `Tests/MonsterTests.cpp`.
Data: `Things/Mechanoids.json`, `MechanoidWeapons.json`, `Chitinids.json`, `Hives.json`,
`Projectiles/MechBullets.json`. Names are in [naming.md](naming.md): mechanoids are the Remnant, insects
are chitinids, a hive is a brood mound (`Hive`), insect jelly is brood jelly (`InsectJelly`).

## What there is

| Def | RimWorld name | Health scale | Size | Speed (cells/s) | Armor sharp / blunt / heat | Power | Weapon |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `Mech_Scyther` | scyther | 1.32 | 1 | 4.7 | 40% / 20% / 200% | 150 | two blades (20 cut and stab, 30% AP) |
| `Mech_Lancer` | lancer | 0.72 | 1 | 4.7 | 40% / 20% / 200% | 190 | charge lance (30 damage, 45% AP, 32.9 m) |
| `Mech_Pikeman` | pikeman (our remnant dragoon) | 0.85 | 1 | 2.5 | 40% / 20% / 200% | 110 | needle gun (15, 35% AP, 44.9 m) |
| `Mech_Centipede` | centipede (blaster) | 4.32 | 3 | 1.9 | 72% / 22% / 200% | 400 | heavy charge blaster (24 shots of 15, 27 m) |
| `Megascarab` | megascarab | 0.4 | 0.2 | 3.75 | 72% / 18% | 40 | mandibles 5, head 4 |
| `Spelopede` | spelopede | 1.7 | 0.8 | 3.65 | 18% / 18% | 75 | claw 7, head 6 |
| `Megaspider` | megaspider | 2.5 | 1.2 | 3.6 | 27% / 18% | 150 | claw 12, head 7 |

All from the RimWorld wiki (pages of each, 2026-10-26). Ours: `race.combatPower` and `race.weapon` on the
mechs (the wiki's combat power, a def field for what they carry), the mech and bug body shapes (the
human body for scyther and lancer, a four-legged one for the rest), the missing needle gun and blaster
shot spacing (4 steps), and the insects' single life stage and no hunger.

## What changed in the sim

- **Natural armor** (`race.armor.sharp|blunt|heat`): the innermost layer of the armor roll (below any
  apparel), same rule as apparel: armor less penetration is the share of hits it changes, half of those
  bounce, the rest do half damage and a sharp hit turns blunt. Nothing wears out.
- **`race.mechanical`**: no pain and no bleeding. (Bleeding and pain are cut in `HealthSystem::derive`;
  a mech still goes down from lost legs and dies from lost vital parts. It has the flesh body's part
  names; a machine body with its own parts is for art/health later.)
- Pawns with `race.intelligence: "Mechanoid"` use the animal reach rule in melee (reach by body size).

## Pounce (sneed 2026-12-01: "a fast deadly predator robot")

The remnant reaper (`Mech_Scyther`) carries `pounce` (ours): `minRange` 2.5 m, `maxRange` 7 m, `speed` 12 m/s,
`cooldown` 6 s. In `FighterSystem::meleeAct`, before the running lunge: with its swing ready, its target out of reach but
2.5 to 7 m away on its own level, the straight line clear of walls and trunks (`BodyMotionSystem::fits` every 25 cm) and
the last pounce 6 s ago, it springs. `Pounce` (saved in section "fighters" 7, hashed) holds the line, the speed and the
steps left; while it is in the air the fighter loop skips it and `FighterSystem::pounceStep` (run right after movement)
sweeps it along the line, stopping as soon as the target is in reach, or when it runs into something. The next step its
ordinary swing strikes. The snapshot's `pouncing` lets Unreal play the reaper's `Charge` clip; its strikes cycle through
`Attack`, `AttackL` and `AttackStab` (cosmetic). Its RimWorld numbers (speed 4.7, blades 20, cooldown) are unchanged.
Machines built for hand to hand (`race.mechanical`, natural `tools`, no `race.weapon`) now count as chargers
(`MeleeSystem::charges`): before this the reaper planned a spot where it stood and waited there.
Test: `Tests/ModelBatch15Tests.cpp`.

## Remnant scorcher (sneed 2026-12-01: "another mechanoid that's fully rigged, do a scorcher")

`Mech_Scorcher` (label "remnant scorcher"), Biotech's scorcher with the wiki's numbers: 4.5 c/s, 70% health, body size 1,
60 kg, combat power 75, armour sharp 40 / blunt 20, two front legs (12 blunt, 18% AP) and a head butt. Four legs, so it
has the four-legged body (`QuadrupedAnimal`, `MediumQuadrupedHitboxes`). Its `Gun_MiniFlameblaster` (wiki: range 4.9,
cooldown 240 ticks, 10 shots 4 ticks apart, accuracy 40/48/35/26%) fires `Bullet_MiniFlameblaster`: the wiki gives no
damage for the flame, so each shot is ours, a slow arcing flame burst that lands as a small Burn splash (10, radius 1 m),
which lights grass and sets pawns alight (`Fire`'s blast rule). `keepBurst`, so every attack is the full spray. The
spray sound has a cue `cooldown` (one play covers a burst); the ignite click rides the gun's `pump` slot. Model: Neon
high, `tools/neon_assets/Mech_Scorcher.md`, rigged and animated, turret `TurretYaw`/`Flamer`/`Muzzle` for `MachineRig`,
`TankL`/`TankR` shed when it is badly hurt.

## Hunter-killer drone (sneed 2026-12-01: "a hunter killer drone that flies and suicides with an IED")

`Mech_HunterDrone`, ours (RimWorld has no such drone). A weaponless machine with a weak head tool, so it charges like the
reaper. `flight.height` 1.8 m: its hitboxes (`DroneHitboxes`, the four "legs" are its rotor arms) sit up there, so shots
and blasts meet it in the air, and Unreal draws it there (`ASimAnimalActor` `HoverCm`, dropping to the ground over half
a second when it dies, dipping to 55% while armed). It still walks the ground paths (walls stop it; it does not fly over
them yet). `suicide`: within `range` 2 m of its fight target (`FighterSystem::startSuicide`, before the pounce) it arms:
a `Suicide` component (saved in section "fighters" 8, hashed) with `fuseAt` 0.5 s ahead; the snapshot's `suicideArmed`
lets Unreal beep (`visual.sound.armed`) and dip it. `FighterSystem::suicideStep` (run late in the step, before loot)
sets off every armed drone whose fuse ran out, and every drone with `suicide.onDeath` that died this step (shot down, or
caught in another drone's blast, so a swarm goes up together; the events are read by index as they grow). `detonate`:
its `explosion` block, the IED trap's numbers (bomb 45, 10% AP, radius 3.9), at half its flying height (on the ground
when it is a wreck), then it is killed outright. The blast is an ordinary `CombatSystem::explode`, so it draws with the
realistic explosion look. Its rotors hum (`visual.sound.loop`, kept by `USoundSubsystem` for living pawns). Model: Neon
high, `tools/neon_assets/Mech_HunterDrone.md`. Test: `Tests/Batch16Tests.cpp`.

## Remnant borer (sneed 2026-12-02: "two more mechanoids we're missing, rigged and working")

`Mech_Termite` (label "remnant borer"), Biotech's termite with the wiki's numbers: 2.1 c/s, 216% health, body size 1.6,
96 kg, combat power 110, armour sharp 56 / blunt 22, a head ram (17 blunt, 25% AP, 2.6 s). Four legs, the large
four-legged body set (`LargeQuadrupedHitboxes`). Its `Gun_ThumpCannon` (wiki: range 24.9, warm-up 1 s, cooldown 4 s, one
shot, accuracy 80/87/77/64%) fires `Bullet_Thump`, a concussion shell (50 m/s) that bursts where it stops: 9 `Thump`,
13% AP, radius 1.1. The new damage type `Thump` carries RimWorld's building factors in its `explosion` block: 7.5x to
any building, 2x more to impassable ones (15x) and 2x more again to walls that hold a roof (30x), so a few shells open a
wall; against people it is weak. The wiki's forced miss radius (1.9) is not simulated: the shell scatters by accuracy
like every shot. Model: Neon high, `tools/neon_assets/Mech_Termite.md`, rigged and animated; `MachineRig` turns
`TurretYaw` and pitches `Cannon`, the shell leaves from `Muzzle`; the ammo `Drum` and the side `PlateL`/`PlateR` come off
as it is hurt, legs and the ram-head when the sim severs them.

## Remnant breacher

`Mech_Tunneler` (label "remnant breacher"), Biotech's tunneler: 1.9 c/s, 150% health, body size 3.5, 210 kg, combat
power 250, armour sharp 80 / blunt 40 (the 1.4.3531 numbers), two power claws (22 scratch, 33% AP, 2.9 s), no gun. A
weaponless machine with natural tools, so it charges like the reaper (`MeleeSystem::charges`). The human body and
hitboxes (its model is 2.5 m tall; the hitboxes are a person's). RimWorld's innate shield (a 250 hp shield belt) and its
smokepop are not simulated, as the shield belt isn't (BACKLOG). Model: Neon high, `tools/neon_assets/Mech_Tunneler.md`;
strikes cycle `Attack` (right claw smash), `AttackL` (left rake) and `AttackStab` (two-claw drill thrust); the claws,
forearms, legs and head come off as the sim severs them, the back `ShieldUnit` below half health.

Both join remnant clusters by themselves (any `Mechanoid` def with a combat power is bought with the points) and stand in
the gun range's M group: the borer far back, the breacher on the right. Tests: `Tests/Batch17Tests.cpp`.

## Fighting machines (sneed 2026-12-03: "improve mech combat ... they should get damaged, lose plate parts etc ... then break down; sparks, clunks matching what hits them; work on their movements")

All Unreal and sound, the sim's machines are unchanged:
- **Movement** (ASimAnimalActor): a rigged machine's clips cross-fade over 0.3 s (its posed bones blended from the last
  pose) so a walk never snaps to a stand or a strike; standing to fight it turns its whole body to face its target at
  110 degrees a second, stepping round with its walk clip when it turns more than 6 degrees; under 30% health its stride
  catches and lurches (a stutter in the walk's pace).
- **Hits**: no blood on a mechanoid. A bullet throws a tight bright cone of sparks and paint flecks, a blade a long fan of
  sparks along the cut, a club or hammer a heavy burst with grit and dust (UFightSubsystem::SpawnMachineHit), with an
  orange flash; the body rocks away from the hit and springs back (Jolt). Sounds: a bullet on a machine is
  `Impact_Steel` with a ricochet now and then, a blade `Hit_Sharp_Steel`, a club `Hit_Blunt_Steel`, both with a
  `Melee_Clang` under it (sound.cpp `soundMachineStruck`).
- **Plates**: each `shed` stage throws two dark armour plates that tumble and lie where they land (physics slabs, up to 60
  about, gone after 45 s) with a clang; more stages for the trooper (hydraulic cylinders, its gun drum, claw fingers), the
  reaper, the breacher, the scorcher and the borer (assets/animal_art.json).
- **Breaking down**: under 45% health it spits sparks and smoke from its body, more often and with arcs the worse it is;
  when it dies it breaks down in a shower of sparks, arcs, smoke and a ring of plates (UFightSubsystem::SpawnMachineBreakdown),
  with its death sound and a big zap.

## Wrecks (sneed 2026-12-03: "when i kill a robot it should fall to the ground, not float ... not solid ... should have a corpse like a pawn ... blown to bits ... the core / chest chassis is an actual resource you can haul (on your back!)")

**Sim.** A dead (or broken-down) machine is a **wreck**: solid like a standing body (Combat's `setSolid`), so the player and
everyone else stop against it, and it doesn't give when walked into (`BodyMotionSystem::sweep`: an incapacitated body takes
no shove). How wide a machine is comes from its def's `race.bodyRadiusM` (ours, the width its model fills: trooper 0.35 m,
reaper 0.4, striker 0.38, dragoon 0.45, scorcher 0.55, borer 0.7, breacher 0.8, centroid 0.9), alive or dead; before, a
breacher was as wide as its 3.5 body size said (0.47 m) and the player walked into its 1.7 m model. The player lifts a wreck
with X like a downed person (`PawnCarrier`, pawn-carry.md) and carries it on the back; it is always laid on the ground (no
bed). It stays the same dead entity, so a later job can shred it at a machining bench or rebuild it (BACKLOG).

**Cores, not hauling (sneed 2026-12-10: "we no longer haul mechanoids for now, instead you access their core looting it (the
corpse remains the same) the core can be shredded. its heavy - 5-20kg").** Wrecks are no longer carried (`canCarry` refuses
them, `pickable` skips them; the Unreal carry art above is dormant). Each mechanical race names a `race.core` item
(`Things/MechCores.json`: drone and light 5 kg, medium 10, heavy and breacher 15, superheavy 20; ours). The player's
interact key (F) near a wreck (reach + `wreckRadiusM`) sends `CarryPawnCommand` at it, which the sim reads as
`Sim::lootCore`: the core is made and put in the bag (left on the ground if it doesn't fit) and the wreck gets `CoreTaken`
(saved, section `cores`), so it gives one core only. `ShredMechCore*` at the machining table (300 ticks) and
`SmashMechCore*` at a crafting spot (900 ticks) give RimWorld's mech-corpse shred yields (drone 15 steel ... superheavy
50 steel + 20 plasteel).

**Unreal** (`MachineWreck.*`, `ASimAnimalActor::UpdateWreck`). The mesh is read once (LOD0) and cut into limbs by its
skeleton: a limb is the highest bone holding 2% to 35% of the vertices (an arm, a leg, the head, a turret, the gun, a
centroid's tail end) with everything on it; the rest is the chassis. Seen dying, a machine **blows apart**: about half its
limbs (at least one) are thrown off as real pieces of the machine, as posed (their own triangles and materials), each with
sparks, arcs, smoke and a small burst of flame (`UBlastFxSubsystem::SpawnSmallBurst`), flying and bouncing on the sim's
ground (`AGoreGibActor`'s sums: the drawn ground has no physics shape). The pose freezes and the wreck **topples** (a tall
machine right over, 70 to 88 degrees, a low one slumps 8 to 22) and drops until what is left touches the ground (the lowest of
about 2,500 of its vertices), never hanging over it or sinking in. Lifted, the last limbs fall off and the chassis rides on
the carrier's back, tipped back along the spine, its front face 20 cm behind the carrier's middle (sneed 2026-12-04: "the
thing is inside my chest"; measured from what is carried, as it is turned); set down, it falls from there. A machine's rig
can name the hauled part (`core` in `assets/animal_art.json`: everything under its `keep` bones minus everything under
its `drop` bones). sneed 2026-12-04: a hauled centroid "looks silly ... its core should be the top head piece", so its core
is `TurretYaw` (the turret head on top: the dome and its minigun). The first try, `Seg01` (the whole front shell
with the dome), was 1.6 m long and dragged on the ground behind the carrier in the PC smoke. Lifted, everything else (the
bones above the core too, with the core's bones put back after) comes off as one piece and stays where it lay, and only
the turret head goes on the back. Its dome is never thrown off as it dies. A wreck seen first on a load just lies
toppled. While it still fights, the parts it loses (`shed`, and limbs the sim says were shot off) fly off as real pieces too,
with a small burst; the loose armour plates thrown by hits and the breakdown are now flown the same way (they were physics
cubes that fell through the ground unseen). A heavy hit sometimes cooks off a small burst of flame and smoke. Muzzles: every
war machine's shot has a big flash (a tongue of flame along the shot, a third of the machine's length, 35 to 90 cm); the
scorcher's mini-flameblaster (`visual.flameStream`) throws a **stream of burning gel**: seven blobs of flame per shot laid
over its 1/15 s, so the ten-shot burst reads as one sustained jet arcing at about 14 m/s to the target, widening as it goes,
splashing into burning pools where it lands, with a flame licking from the nozzle (`SpawnFlameStream`; no bullet tracer).

## Remnant seraph (sneed 2026-12-04: "a floating sphere mechanoid, white ... a central scope that rotates 360 and fires pulse lasers, and spawns a magnetic field")

`Mech_Seraph` (label "remnant seraph"), ours. A white floating sphere at `flight.height` 1.6 m (`SeraphHitboxes`), armed
with `Gun_PulseLaser` (three-shot bursts of `Bullet_PulseLaser`: 11 damage, 35% AP, the charge bolt's model, set near
the charge rifle). Model: Codex high, `tools/codex_assets/Mech_Seraph.md`. Its scope (`ScopeYaw`, pivot at the sphere's
centre) turns all the way round to aim; fins `FinN/E/S/W` open with the field.

**Magnetic field** (def block `magField`): up for `onSeconds` 8, down for `offSeconds` 12. `Sim::magFieldUp` works it
out from the step and the entity, with no state, so nothing is saved. While it is up, a shot from outside `radius` 2 m
is turned aside with chance `deflect` 0.6 (`CombatSystem` `fieldDeflect_`, a seeded roll). That gives a hit event of kind
`Field` with no damage. The snapshot's `magField` lets Unreal draw the bubble (the Codex `FX_MagneticField`, in
`UBlastFxSubsystem::AddFieldBubble`) and a ripple with blue arcs where a bullet was turned (`AddFieldRipple`). Melee and
point-blank shots get through.

## Hive insects (sneed 2026-12-04: "a flying insect ... stinger acid attack ... swipes with its talons ... loses limbs wings on death ... yellow blood ... and a ground version")

`Chitinid_Razorwing` (flying, `flight.height` 1.5 m, `FlyingInsectHitboxes`; talons Slash 10 and an acid sting 14) and
`Chitinid_Ravager` (ground, scythe claws Cut 17 and a bite 12). Both `race.chitinid`, numbers set beside the megascarab
and megaspider. Both are in the Hive's `hive.insects`. `Acid` is a new damage type (elemental, burns). Models: Neon high,
original designs (sneed's own exception to "no AI creatures", for these two only), `tools/neon_assets/Chitinid_*.md`.
Every part sits fully on its own bone.

- **Hive colours.** The Hive def's `hive.chitinColours` (6). Unreal picks one by the nearest hive's 40 m square and sets
  it on the `BaseColorFactor` of the model's `*_Chitin` material slots (`ASimAnimalActor::TintChitin`). The grey chitin
  texture takes the colour; the darker markings stay darker. Cosmetic.
- **Death.** A dead insect goes the wreck way (`UpdateWreck`): its pose freezes, about half its limbs, wings and
  abdomen pieces are thrown off, and it topples. Each piece spurts the insect's own yellow blood (`InsectBlood`
  filth, via `UBloodSubsystem`) instead of a machine's sparks.

## Tunnel wyrm and burrowers (sneed 2026-12-06: "a burrowing centipede thing that can burrow and emerge")

`Chitinid_Tunnelwyrm`: a 4.6 m, 18-segment armoured centipede (Neon high, sneed's exception to "no AI creatures" for
this request, `tools/neon_assets/Chitinid_Tunnelwyrm.md`), fangs Bite 20 and a head shield Blunt 14, `CentipedeHitboxes`.
It is in the Hive's insects. Its numbers sit between the megaspider and a thrumbo; nothing in RimWorld matches.

A def's `burrow` block makes any creature a **burrower** (`AnimalBurrow.cpp`): chasing an enemy on the ground at least
`minDistance` m away, it dives (`diveSteps`, `BurrowDived`), leaves the map (despawned, so nothing can see, shoot or hit
it) and tunnels at `underSpeed` m a step toward its quarry, under walls. Within `emergeDistance` (or after `maxUnderSteps`,
or with nobody left) it bursts up on the nearest walkable cell, knocking down and hitting (`burstDamage` of
`burstDamageDef`) every non-friendly pawn within `burstRadius` (`BurrowEmerged`, `count` how many), then waits
`cooldownSteps` before it may dive again. Snapshot `burrows` lists the tunnellers (Unreal draws a moving ridge of earth),
`ThingView::burrowPhase` the dive/emerge for the Burrow and Emerge clips. Saved in `animals` 3.

The Warrior (`Chitinid_Warrior`, Neon) is the megaspider's new model. Hives also scatter `hive.props` (jelly combs,
eggs, cocoons, resin, husks; Codex, rigid moving parts) around each hive: `propsPerHive` within `propRadius` m.
**Ragdoll wrecks (sneed 2026-12-04: "when I kill a scyther / reaper it needs a rag doll corpse (or any mech) ... and it's
solid").** A dead machine now falls as a real **physics ragdoll** (`ASimAnimalActor::StartWreckRagdoll`): its skeletal body,
on the physics asset its import made (every remnant model has one, `<model>_PhysicsAsset`), goes limp from the pose death
caught it in, with a small push, onto an unseen slab laid on the ground under it (an engine cube, three machines wide, flat
to the height map or the drawn floor; the drawn ground has no collision), as pawns' ragdolls do. Limbs blown off as it dies
are hidden on the body with their physics bodies ended (`HideBoneByName`, `PBO_Term`); parts it shed while it fought stay off.
Once every part is slower than 6 cm/s for 0.6 s (or after 10 s) it sleeps, so steel resting on steel never twitches; a shot
or a blow knocks a lying wreck about and wakes it (`Jolt`), and the slab follows it if a blast throws it. Lifted with X, the
pose it lies in moves onto the poseable copy that the carry moves (`EndWreckRagdoll`); set down, it falls as before. A
model with no physics bodies still topples the old way. A wreck seen first on a load starts from the end of its death clip.
The sim keeps the wreck solid where it died (`race.bodyRadiusM`).

## Juggernaut, sentinel and bastion (sneed 2026-12-10: "new mechs - get Neon high to make the three mechanoids, rigging etc, and you determine stats mirroring other RimWorld mechs")

From sneed's concept art (`tools/neon_assets/Mech_*_reference.png`), Neon high models with rigs and clips:
- **Remnant juggernaut** (`Mech_Juggernaut`, ours): the gorilla-like brute with two hooked three-finger claws. RimWorld has
  no clawed super-heavy, so it takes the centurion's frame (300% health, body size 3.6, 216 kg, combat power 250, armour
  75/25) and the tunneler's walk (1.9 c/s) and power claws (22 scratch, 33% AP, 2.9 s), plus a leap at its target like
  the reaper's pounce (3-8 m at 9 m/s, every 10 s). No gun.
- **Remnant sentinel** (`Mech_Legionary`, RimWorld's legionary): the slim long-legged marksman with the long rifle:
  needle launcher (`Gun_NeedleLauncher`: 24.9 range, 2.5 s warmup, 2.1 s cooldown, the needle gun's 15-damage 35% AP
  needle), 4.3 c/s, 72% health, armour 40/20, combat power 150. Its broadshield is not simulated.
- **Remnant bastion** (`Mech_Centurion`, RimWorld's centurion): the four-legged gun platform with the twin-barrelled
  turret (`Gun_ChargeBlasterTurret`: 44.9 range, no warmup, 2.5 s cooldown, the heavy charge blaster's 15-damage bolt),
  1.6 c/s, 300% health, armour 75/25, combat power 250. Its 300 hp shield bubble is not simulated.

## Strikes (sneed 2026-12-04: "the reaper has no good attack animations, it just stares then I take damage")

The strike clips were there, but each played at its own pace the moment a swing began: the reaper's 0.6 s slash peaks 0.27 s
in, its wind-up is 22 steps (0.73 s), so the blade was back at rest before the hit came, and then it stood through its
recovery. Now each strike is **timed to the sim's hit** (`ASimAnimalActor::UpdateFromSim`): `strikeAt` in
`assets/animal_art.json` says where in each clip the blow lands (measured from the clips: the frame where the striking arm,
blade, leg or body is furthest from its start); while the swing winds up the clip's draw-back is slowed to fill the spare
time and its last 40% (the stroke) runs at about its own pace, ending exactly on the hit step (`meleeStepsLeft`), then it
follows through. `strikes` picks the clip for the tool the sim swings with: the reaper's left blade slashes with its left
arm (`AttackL`), the right with its right (`Attack`), the stabs with both (`AttackStab`); the breacher's left claw drills with
its left. Every remnant also **flinches** as a blow or shot lands (its `Hit` clip, now imported), unless it is striking.

**Breacher's reach.** The breacher (0.8 m wide) chased its prey and never swung: it stopped against it with its middle
further off than its claws reach. A big attacker's own flank now counts towards its reach (`MeleeSystem::engageDistance`), as
a big target's did. Smoke `mechs` checks both strikes (blow within 0.1 s of the hit) and every machine's ragdoll wreck.

## `MonsterSystem` (no state, so nothing in the save)

`StartThreatCommand{kind, points, edge}`, "Infestation" or "RemnantCluster", points 0 meaning what the
colony is worth now (the raid rule). The narrator's T3 incidents (`Infestation`, `RemnantCluster`) can call
`sim.monsters().infest(points, error)` and `.remnantCluster(points, edge, error)`.

**Infestation.** One brood mound for every 500 points (1 to 4), on a roofed cell 20 to 60 m from the
middle of the colony and at least 20 m from every colonist (open ground if nowhere is roofed); the points
buy insects like raiders by combat power, who come out as manhunters after the nearest colonist.
**The narrator's** incident (C25) is RimWorld's: the first mound comes up only **under overhead mountain** (a thick
rock roof, `Roof::Thick`), a random such cell in that ring, and the incident fails ("no overhead mountain near the
colony") when there is none. Before, it came up under the colony's own built roofs, or on open ground, and in the
year run it wiped out all three colonies between days 34 and 45. The dev command (`StartThreatCommand`) still
takes any roof or open ground.

**Mounds** (`Hive` building, 130 hit points, RimWorld's): check every 30 game seconds; each mound's
timings come from its entity id and the clock, so they need no saved state:
- **Jelly**: 20 every 26,000 to 30,000 RimWorld ticks (0.433 to 0.5 day) while fewer than 40 lie on the
  cells around it. A destroyed mound leaves 30.
- **Brood** (ours): one new insect every 0.4 to 0.6 day while the map has fewer than 6 per mound.
- **Spread** (interval ours, 2 to 3.5 days): a new mound on a random roofed free cell within 10 m, not
  touching another mound, up to 30 mounds.
- **Insects guard their mounds** (C25, RimWorld's hive defence; the distances are ours): an insect goes for a colonist
  who comes within 18 m of a mound (`kMonsterDefendRange`), and once no colonist, or not the one it chases, is within
  30 m of a mound (`kMonsterLeash`) it calms down and walks back to within 8 m of the nearest mound
  (`AnimalSystem::walkBack`); it never walks off the map. A new insect only comes out angry if a colonist is that near.
  With every mound gone, the insects left hunt any colonist within 60 m of them. Before, every insect hunted any colonist
  within 60 m, and the year run's infestations killed colonies that never went near the hive. Insects are animals, so
  they walk straight lines (no pathing round walls yet) and flee nothing.
- **The colony keeps clear** (`raids.md`): the alarm's shelter cell is never within 20 m of an enemy or a mound
  (`shelterDanger`; overhead mountain counts as indoors, so the nearest roofed cell was often the hive's own cave), and a
  defender's point between home and the threat is pulled back home until it is 20 m from every mound.

**Remnant cluster.** Mechs bought with the points (random among those still affordable, at least one) walk
in at an edge cell that can reach the colony, 3 m apart in a block. Each gets the `Remnant` faction,
its weapon, and a `Fighter` that advances to the colony: the fighter AI, alarm and defense roles treat
them like raiders. They never rout or give up.

## Monsters: never down, gored only in death (sneed 2026-12-24)

sneed: "gore is only when its killed ... never dismember while living. monsters dont get downed they fight to the death (or until
ordered to flee)". The switch is `race.monster` in the creature's data: the Guess and every hive insect have it.

- **They never go down.** Pain doesn't stop one, and where another body would be downed (nothing left to stand on), it dies.
- **Brood insects can still be caught**: while a holding platform stands empty they go down like other animals (`healthWantedAlive`), so there
  is something to chain up ([facilities.md](facilities.md)). Without one, or with all of them taken, they fight to the death too.
- **They stay whole while alive.** No part comes off; a leg with nothing left to give passes the rest of the blow on to the trunk
  (`HealthSystem::hitPart`). So a rig's movement never has to do with a missing leg.
- **Dying**: the killing blow opens what it struck (`tearDead`): a leg, or the head, comes off; a blow to the trunk lays it open
  (`kSeveredTorn`); a crushing blow or a blast leaves bits and no whole piece (`kSeveredBurst`); a blast of `dismemberOverkill` times the
  trunk's hit points leaves no trunk (`PawnGibbed`). Fire, cold and gas tear nothing. More shots at the body don't burst it.
- **Drawn** for creatures of flesh (`rig.carry.flesh`, the colour of their skin; `rig.sever`, the bones each part starts at) by
  `ASimAnimalActor::TearFlesh`: the lost part flies as a real piece of its own mesh and slaps down, both raw ends are the shared gore's
  (`GoreMakeStump`, fitted to the skin's own edge by `FSimMachineWreck::MeasureCut`), an open trunk shows meat and broken ribs
  (`MeasureWound`). A body loaded dead has its wounds, and nothing flies. Hive insects break up their own way, as before.
- **It falls limp** (sneed 2026-12-25: "weighted ragdool physics ... relaxed arms joints etc so its not rigid"): from the pose it died in and
  at the speed it had, as heavy as its `massKg`, every joint loose, by the one rule for loose things (`ASimAnimalActor::FallDead`,
  `ULooseSubsystem::TakePosed`, [loose-things.md](loose-things.md)). One that stood goes over away from whoever it faced. It keeps the pose it
  comes to rest in; a vehicle takes it up again. Its Death clip is only for its sounds, for a body found dead, and while the rule is off.
  `rig.carry.limp` says what each bone is as a joint; `tools/monsters/limp.py` shows how it lies without Unreal.

## Hunting (`race.hunter`, FighterHunt.cpp; tests: HunterTests.cpp)

A monster with this block fights by its own head instead of charging the nearest. All its numbers are ours, in metres: how much further it
would go for it.

- **Prey**: nearest, but people beside it (`companyMetres`, `gunMetres`) push it away, wounds and empty hands (`weakMetres`) and darkness
  (`darkMetres`) bring it nearer; prey it can't get to comes last. It keeps to the one it is at.
- **Stalk**: beyond `strikeRange` it first makes for a place within `lairRange` of its prey: out of the guns' sight, dark, behind its back,
  higher up, away from the others, and not the side it came from last time. The way there goes round guns and fire (`avoidFor`).
- **Strike**: straight in, past others unless they are swinging at it. Never across flames.
- **Break off**: when a strike has cost it `breakLoss` of its trunk's hit points and there is a place near (`hideMin` to `hideMax`) that no gun
  sees. It hides `hideSeconds` and comes back from another side; after `breaks` of these it stays in until it is dead.
- When the people it came with are gone, it hunts on alone for `aloneSeconds`, then leaves the map.

Doors and walls are the pathfinder's: it goes round or through a door. It costs a few hundred map look-ups per plan and hunter.

Measured (`simrun --faction-raids 2 --raid-faction PartyLine --faction-points 1800`, seeds 3 and 50, 93 raids with a Guess; the lines
starting `beast:` count its part):

| | blows landed | people it bit who went down | shot dead |
| --- | --- | --- | --- |
| before (nearest enemy, leaves with the raid) | 4.8 | 1.1 | 20% |
| charges the nearest, stays 40 s | 10.4 | 2.3 | 100% |
| hunts, stays 40 s | 10.6 | 2.4 | 97% |

Most of the gain is staying on and going for the weak. Breaking off more readily (at 0.3, four times) cost it a fifth of its victims, because
coming back in costs it as many bullets as going out saved; hence only twice, late, and only where cover is near.

## The other three (sneed 2026-12-25)

After the Guess ([party-line.md](party-line.md)). Data: `Things/Monsters.json`; made with [monster-making.md](monster-making.md). All three are `race.monster` and `race.hunter`.

| | the Porch Light | the Cradle | the Undertow |
|---|---|---|---|
| looks | 4 m, two legs, a lamp for a head | a bed of ribs on six legs, two long arms, telephone bells | a heap on six arms made of arms, nine more reaching up |
| runs (a real second) | 7 m | 6.2 m | 5 m |
| blows | lamp jab 24, lamp swing 15, kick 15 | slaps 11, both hands 20 | lashes 13, all raised arms 22 |
| its grab | lamp shuts on somebody, shakes and throws them | lays them in the ribs and **runs home with them** | drags them in, dunks them three times, throws them |
| goes for | whoever is alone in the dark | anybody it can carry | whoever is near it; hardest to kill |
| comes | by night from the edge ([haunts.md](haunts.md)) | with Party Line raids of 800 points | by night out of the water |
| to know | its light goes out as it strikes; it knocks three times | kill it and they climb out | keep away from the bank |

A hunter with a `grab` reaches for its prey before it strikes ([thrown-bodies.md](thrown-bodies.md) "Monsters that grab").

## Not done

- Nobody attacks a mound on purpose (colonists only shoot pawns); stray shots, fire and blasts hurt it.
  A "destroy the hive" order is a backlog item.
- No letter or narrator hook yet (the `Infestation` and `RemnantCluster` incident defs exist, T3 sends them).
- Dormant hives in caves, jelly eating and the jelly recreation, centipede burner and gunner variants,
  termites, EMP stun and fire immunity of mechs, mech death wrecks.
- All numbers marked `unverified` in the defs are recalled; the mech guns' spacing and the brood and
  spread intervals are ours.

## Insects think (branch ud3xgp)

Before, an insect ran straight at a colonist and wandered at random when a wall was in the way, and nothing but a colonist
within 18 m of a mound ever woke a nest. Code: `AnimalTrack.cpp` (paths), `Mounds.h/.cpp` (what a nest hears, drilling, the
order). Tests: `MoundTests.cpp`. Numbers: `nest` on the Hive def.

- **Paths** (`race.tracker`, on all six chitinids): with no clear straight way it asks the pathfinder, runs on while it waits,
  and asks again when its enemy has moved a good part of the way left. A shut door on the way is broken down. With no way in at
  all it looks along lines from its enemy outward for a wall it can reach from outside, and breaks that. A calm insect also
  walks home by a path, so it no longer sticks behind a cave corner. RimWorld: insects attack structures in their way.
- **Noise**: every mound adds up shots (as far as animals hear that gun, so a bow is quiet), blasts (70 m), rock breaking and
  picks at work (18 m) and drills at work (40 m), less the further off; half is forgotten in 20 game
  minutes (`halfLife`). From `scoutAt` two insects go and look: they attack whoever they see within 12 m, look round and go
  home. From `angryAt`, with somebody near the noise, the whole nest (mounds within 20 m of each other) comes out and
  follows to 60 m instead of 30.
- **Hurt one, wake all**: an insect hurt by a person turns out its nest (RimWorld's hive defence). Insects no longer run from
  gunfire as other animals do.
- **Drilling too deep** (RimWorld): a deep drill at work has a chance (17 days of drilling on average, unverified) to wake
  insects below. A letter warns, the ground heaves in circles that close in, and 840 s later they come up beside the drill, with
  no mound. Not again within 7 days for a drill within 10 m.
- **Destroy nest**: a button on a selected mound (`ThingMark::DestroyNest`). Goes: those the player drafted, else everyone armed
  and able. Each fights freely with an angry insect within 12 m, else shoots or hacks the mound; then the next marked mound;
  then those the order called up go back to work. Undraft somebody to take them out of it.

Not done: idle insects digging at random walls, a nest that repairs itself, insects opening up a new tunnel to a noise.

## China and wood (sneed 2026-12-25: "three more that are different types")

Nothing of flesh in them. Data: `Things/MonstersHard.json`; made with [monster-making.md](monster-making.md); both `race.monster` and `race.hunter`, all melee.

| | the Clatter | the Widow Fig |
|---|---|---|
| is | a dinner service mended with gold so often it mends itself, dog size, never alone | a strangler fig with nothing left inside but a kitchen chair, 5.2 m |
| runs (a real second) | 7.5 m, on walls 9.5 m ([wall-running.md](wall-running.md)) | 4.5 m, six roots |
| blows | teeth 9, plate claws 8, knife tail 12, leap off a wall 11 | either arm 17, both 28; reaches 3.3 m |
| comes | at night over the roofs, three to five | stands among the trees until somebody is 4 m off |
| weak to | clubs; a blade slides off it | fire (+60 %), axes |


There was a third, a stone gateway; sneed didn't like it (2026-12-25), so no more monsters that are doors or buildings.

**What they are made of** (`race.madeOf`: china, wood; the same word in the art entry's `rig.carry.madeOf`). Any later monster gets this by the word alone:

- Hit: china chips and the shot may ring off; wood splinters and shows a little white sap. Never blood. `race.bloodFilth` says what lies about after (`BrokenChina`, `FigSap`).
- The rule of all monsters holds: never downed, nothing lost while alive, the killing blow takes the part it hit (`rig.sever`).
- Dead: china all at once into its pieces. Wood goes over limp, its trunk stiff and its roots and arms loose, and once its crown is halfway down boughs and arms break off and leaves fly.
- `bone` and `shroud`: [undead.md](undead.md).
- Code: `HardBreak.h/.cpp` (stuff, bits, spills), `ASimAnimalActor::BreakHard`. Pieces are real ones of the model, by bone, through the same code as the machines' lost parts.

## All eyes (sneed 2026-12-26)

The Onlooker, its young and the old one: a floating body with a great eye, a mouth and nine small eyes that burn, freeze, throw and rot. The first monster that hurts from afar. All of it: [onlooker.md](onlooker.md).
