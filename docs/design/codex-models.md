# Codex models: the 15 things free Fab didn't have

> **Rule (sneed, 2026-11-27, standing): never make living things (animals, insects, any creature) with Neon or
> Codex.** They looked awful. Living things come from free Fab or Sketchfab models only; Neon and Codex make
> machines (mechanoids), buildings and items. The AI-made animals (batches 7 to 9, PRs #472, #476, #481) and the
> two chitinids were taken out again and their briefs deleted.


sneed asked on 2026-11-19 for 15 models the game needs that free Fab doesn't have, made with Codex (GPT 6.2 Sol)
on his PC. Fab was searched first (free listings); good free models exist for the frag grenade, a single-tube
rocket launcher (the doomsday launcher), an EMP-style grenade, solar panels, a wind turbine and a ration pack, so
those were left to Fab.

| Model | Def it draws | Notes |
| --- | --- | --- |
| GrenadeLauncher | `Gun_GrenadeLauncher` (guns.json) | break-open 40 mm; second pass after round 1 looked like a toy |
| TripleRocketLauncher | `Gun_TripleRocketLauncher` (guns.json) | three tubes, rockets inside |
| Molotov | `Grenade_Molotov` | bottle, fuel, rag; glass is drawn opaque (M_GunPBR has no translucency) |
| ComponentIndustrial | `ComponentIndustrial` | the stack object in the GLB is left out |
| MiniTurret, AutocannonTurret, Mortar | `Turret_Mini`, `Turret_Autocannon`, `Turret_Mortar` | head and barrel at rest, joined (see Not yet) |
| IEDTrap | `TrapIEDExplosive` | second pass (real shells and wires) |
| NutrientPasteDispenser, CommsConsole, HiTechResearchBench | same names | emissive screens and lamps |
| TransportPod, GeothermalGenerator, DeepDrill, BiofuelRefinery | same names (`TransportPod`, ...) | |

### Batches 2 and 3 (2026-11-19/20)

sneed asked for 20 more, then 20 more again. Batch 2 (all 20 made and wired in): hydroponics basin, ship
cryptosleep casket, multi-analyzer, fabrication bench, simple research bench, electric smelter, crematorium, drug
lab, chemfuel generator, watermill generator, moisture pump, orbital trade beacon, long-range mineral scanner,
ground-penetrating scanner, pod launcher, foam turret, firefoam popper, rocketswarm and uranium slug turrets, hive.
Batch 3 (15 of 20 made before the ChatGPT usage limit; 13 wired in): vitals monitor, fermenting barrel, hopper,
passive cooler, flood light, telescope, tube television, poker table, horseshoes pin, animal sleeping box, animal
bed (all `visual.mesh`), monosword and plasma sword (`assets/guns.json` melee, palm at the origin, so no
`autoOrient`). The autodoor (frame plus two sliding leaves) and the in-wall cooler are made but not wired in: a door's
mesh is one sliding leaf and the cooler def is a wall-height block. Zeushammer, breach axe, HE mortar shell,
spacer component and bionic arm were cut off by the limit; their briefs stay, rerun them later.

### Batch 3b and batch 4 (2026-11-22, high effort)

After the usage limit reset, the 5 cut-off models were made (zeushammer and breach axe in `assets/guns.json`
melee; HE mortar shell, spacer component, bionic arm by `visual.mesh`). Batch 4 ran with `CODEX_EFFORT=high`
(sneed: quality matters): 8 guns in `assets/guns.json` (chain shotgun, charge rifle, heavy SMG, machine pistol,
revolver, sniper rifle, charge lance, needle gun; hold points first guesses from the model bounds and Muzzle
sockets, tune on the PC), and by `visual.mesh` the double bed, flatscreen TV, spike trap, ship engine, ship
reactor, sandbags, barricade, bionic leg, EMP grenade and industrial medicine. Made but not wired in: the recurve
bow (no bow entry in guns.json yet) and the vent (like the cooler, the def is a wall-height block). Neon made the
LMG, minigun, hatchery, power switch, ship computer core and sensor cluster, so Codex skipped them.

### Batch 5 (2026-11-24): remnants, chitinids and the stand-ins

sneed asked for 10 on Neon high (the hardest, animated, most detailed) and 20 on Codex 6.2 Sol high. Neon
(`tools/neon_assets/`): `Mech_Scyther`, `Mech_Lancer`, `Mech_Pikeman`, `Mech_Centipede`, `Megaspider`, `Spelopede` as
**rigged creatures** (one armature, rigid-skinned plates, in-place clips `Idle`, `Walk`, `Run`, `Attack`, `Hit`,
`Death`, plus `Shoot`/`Aim` for the gunners and `Charge` for the reaper; facing Blender -Y), and `WoodFiredGenerator`,
`FueledSmithy`, `ElectricSmithy`, `TailorBenchElectric` with moving parts (`Running`, `Working`, `Idle` clips). Codex:
butcher, stonecutter, machining and hand tailor benches, fueled and electric stoves, bed, hospital bed, chess and
billiards tables, battery, heater, sun lamp, standing lamp, torch lamp, campfire, dresser, end table, armchair and the
megascreen TV, replacing the Poly Haven stand-ins in `assets/placeholder_art.json` (entries removed).

- Creatures: prep kind `creature` copies the GLB to `assets/raw/codex/<Name>/<Name>.glb`; `assets/animal_art.json`
  `imports` name the clips (`Run` is the gallop role; `Attack` and `Shoot` are new roles). The remnants are pawns, not
  animals: `USimAnimalSubsystem::DrawsMachine` takes any non-animal pawn whose def has a model in the art table's `defs`,
  and `USimPawnSubsystem` skips it. The actor plays `Attack` once when a melee swing winds up and `Shoot` once when a shot
  goes (the gun's cooldown starts again); a downed remnant lies in its death pose. The pikeman model is drawn at 0.6.
- Moving benches: `visual.moving` rules `working` (a pawn on a bill or butchering stands within reach of it) and
  `fueled` (fuel in it), next to `always`, `running`, `on`, `off`.

#### Batch 13 (2026-11-29): projectiles in flight and spent cases

sneed asked for 9 more Codex models with nothing already made. A full sweep found every non-living thing def with a
model (the rest are code-built on purpose: walls, bridges, conduit, fence; or living: plants, animals), so batch 13
fills what is still drawn as plain shapes: `Arrow_Short`, `Arrow_Recurve`, `Arrow_Great`, `Rocket_Swarm` and the three
spent cases `CasingRifle`, `CasingPistol`, `ShotgunShell` (medium), `Rocket_Triple` and `Rocket_Doomsday` (high). They are
prepped as kind `gun` so the brief's frame stays: origin at the centre of mass, nose or mouth to +X.

- A Projectiles def's `visual.mesh` draws it in flight. Arrows and the pila (`UFightSubsystem`): the model replaces the
  tracer streak, its point (`visual.tip`, metres ahead of the origin) where the sim's projectile is, and one that lands
  anywhere but a body stays stuck there with its point 10 cm in, 60 s, 64 at most. Explosive ones
  (`UShooterFeelSubsystem`): rockets spin about their length, shells fly nose first, grenades tumble and lie still once
  landed; the rocket shape and the grenade blob stay for any def without a model.
- The thrown pila is the held pila's model again (`PilaFlight` in `buildings`), the mortar shell in flight is the
  `Shell_HighExplosive` item and the frag, EMP and molotov grenades are their item models.
- The spent cases are loaded by name by `UFightSubsystem` (boxes until they are imported).

#### Batch 14 (2026-11-30): 25 RimWorld things the game lacked

sneed asked for 25 more Codex models with no duplicates. With every non-living def modelled, batch 14 adds new defs
for real RimWorld (and Royalty/Ideology) things, each with its own model and the wiki's numbers. High (6.2 Sol high):
`RoyalBed`, `Throne`, `GrandThrone`, `Piano`, `Harp`, `Harpsichord`, `Drum`, `ToolCabinet`, `ShipLandingBeacon`,
`Brazier`, `DarklightBrazier`, `Drape`, `MealLavish`. Medium: `Bedroll`, `DoubleBedroll`, `Shelf`, `ShelfSmall`,
`Table3x3`, `Hoopstone`, `ChunkSlagSteel`, `RawAgave`, `TrapIEDIncendiary`, `TrapIEDEMP`, `TrapIEDSmoke`,
`TrapIEDFirefoam`. Defs in `data/defs/Things/FurnitureMore.json`, `Defense.json` and `Items.json`.

- Play they bring: beds and seats work as beds and chairs; the instruments are a new recreation kind `Music`
  (activity `PlayInstrument`, any building with `building.isInstrument`); `Hoopstone` is a dexterity game; braziers are
  wood-fuelled lights that heat; `CookMealLavish` (Cooking 8) at the stoves; `SmeltSlag` gives 15 steel; wild agave
  yields agave fruit; the incendiary IED burns (Burn 10, 3.9 m); the firefoam IED is a hidden firefoam popper.
- Not simulated yet (data kept, see BACKLOG): shelf storage, the tool cabinet's work-speed bonus, landing pads, throne
  rooms and listeners at a concert. The EMP and smoke IEDs go off and are spent but hurt nothing (`trap.harmless`), as
  the sim has no EMP or smoke cloud yet (the EMP grenade and smoke launcher are the same).

#### Batch 15 (2026-12-01): face gear, relics, the reaper and the dragoon

sneed asked for 1 Neon high asset, 20 Codex assets (cyberscope goggles and the like, no duplicates), and a new Scyther
and Pikeman (called the dragoon) on Sol high, rigged. New defs in `data/defs/Things/GearRelics.json`. High:
`Apparel_Cyberscope` (ours), `Apparel_Gunlink`, `Apparel_VisageMask`, `Apparel_AirwireHeadset`, `Apparel_Crown`,
`AIPersonaCore`, `Neurotrainer`, `Sarcophagus`, `ShipChunk`, `NeuralSupercharger`. Medium: `Apparel_GasMask`,
`Apparel_HatTop`, `Apparel_WarMask`, `Apparel_Blindfold`, `Apparel_TribalHeaddress`, `TechprofSubpersonaCore`,
`MechSerumHealer`, `MechSerumResurrector`, `Wastepack`, `GibbetCage`. Neon high: `BiosculpterPod` (parts `Canopy`,
`Arms`, `Glow`, `Panel`; clips `Idle`, `Working`, `Open`, `Close`). A sniper turret and a bowler hat were dropped from the
list: the uranium slug turret and the cowboy hat's bowler cut already are them.

- **Face pieces** (goggles, gunlink, masks, headset, blindfold): gear kind `Other`, new layer `EyeCover` (after
  `Overhead` in `apparelLayersOuterFirst`) and body part group `Eyes`, so they go on beside a hat and a helmet but not
  beside each other; `visual.headProp.keepHair` leaves the hair drawn. Hats and the crown are `Clothing` on `Head`.
  `equippedStatOffsets` (cyberscope aim, gunlink, gas mask) are data only until worn-gear bonuses are simulated.
- **Where they come from**: recipes for the top hat, blindfold, tribal headdress (tailoring), war mask (crafting spot),
  gas mask (machining table) and cyberscope (fabrication bench); the relics (neurotrainer, subpersona core, mech serums,
  AI persona core, cyberscope, gunlink, airwire headset, visage mask, crown) are rare in ancient dangers. Two ship chunks
  lie near the Crash Landed landing (scenario `wreckage`). Their uses (skills, healing, research, burial, the supercharger
  and biosculpter cycles) are not simulated yet (BACKLOG).
- **Remnant reaper** (`Mech_Reaper` model for `Mech_Scyther`): a hunched blade-armed sprinter, humanoid bone layout,
  clips `Idle`, `Walk`, `Run`, `Attack`, `AttackL`, `AttackStab`, `Charge`, `Hit`, `Death`; its pounce is in
  [monsters.md](monsters.md) "Pounce". **Remnant dragoon** (`Mech_Dragoon` model for `Mech_Pikeman`, label now "remnant
  dragoon"): a four-legged needle-rifle walker; the MachineRig turns `TurretYaw` all the way round and tilts `GunPitch`
  (-10 to 30). Both replace the batch-5 Neon models (kept on disk, no longer drawn).

#### Batch 17 (2026-12-02): bullets in flight, two more remnants, seven buildings

sneed: "neon high x2 mechanoids (what are we missing?) + 20 more codex assets, sol high for detail, medium for low stuff
... include bullets for various guns, the UE5 one is kinda weak, at least 10, really good (this includes charge laser
etc)". Checked first: every def of a non-living thing already has a model (the rest are shared looks, code-built
shapes, turret guns that are part of their turret, plants, rocks and shields), so the 20 are 13 projectile models and 7
RimWorld buildings the game lacked.

- **Bullets in flight** (Codex; high: `Tracer_Rifle`, `Tracer_Sniper`, `Bolt_Charge`, `Bolt_ChargeLance`,
  `Bolt_HeavyCharge`, `Slug_TechShotgun`; medium: `Tracer_Pistol`, `Tracer_Pellet`, `Needle_Dart`, `Slug_Uranium`,
  `Shell_Autocannon`, `Shell_Thump`, `Shell_Launcher`). Each has two materials: `<Name>_Core`, the solid bullet, slug,
  dart or the white-hot nucleus of a bolt (M_GunPBR), and `<Name>_Glow`, the light: crossed ribbons and spindle shells
  whose emissive map holds the colour and its fade to black at every edge. The GunArt commandlet gives a slot ending in
  `_Glow` **M_GunGlow**: unlit, additive, two-sided, `EmissiveMap x GlowStrength` (2, `glowStrength` on the art) through
  the inverse exposure, so a tracer reads as light at noon and at night and has no hard edge. Flight is +X with the tip at
  the origin (`visual.tip` 0). Which gun fires which: pistol tracer (revolver, autopistol, machine pistol, heavy SMG),
  rifle tracer (assault, hellcat and bolt-action rifles, LMG, minigun, mini-turret), sniper tracer, buckshot pellet
  (pump and chain shotguns, the trooper's mini-shotgun), charge bolt (charge rifle), charge lance bolt (the striker's
  lance; its old instant `visual.beam` line is gone), heavy charge blob (heavy charge blaster), needle (needle gun),
  uranium slug, autocannon shell, tech shotgun slug, thump shell (the borer), 40 mm shell (incendiary, EMP, smoke,
  toxbomb and grenade launchers). `UFightSubsystem` draws a bullet's model at its head as it did arrows, but
  `visual.stick: false` keeps it from staying stuck where it lands, and `visual.length` (the model's length with its
  streak) squeezes it into the distance flown so far, so the streak never pokes out behind the muzzle. **Streaks you can see** (sneed 2026-12-07: "bring back the bullets that we can see, like hot lead"): a
  rifle bullet flies 210 m/s, so its 1.4 m model jumped 3 to 7 m between frames and was never seen; the streak is now
  stretched to the distance the bullet flies in 0.03 s of game time (6 m for a rifle, never shorter than the model or
  longer than 12 m, never back past the muzzle). **Lasers** (`visual.laser`: charge rifle, charge lance, heavy charge
  blaster, pulse laser) draw their bolt's shape as pure light, `M_GunGlow` instances with a one-pixel colour map: a pale
  core in a **green** sheath when fired by the player's side, **red** from anyone else. Shells with an
  explosion are drawn by `UShooterFeelSubsystem` with the same mesh.
- **Buildings** (`data/defs/Things/Batch17.json`, wiki numbers): `Grave` (1x2, medium), `MechGestator` (3x2),
  `SubcoreEncoder` (3x2), `BandNode` (2x2), `ToxifierGenerator` (2x2, makes 1400 W), `WastepackAtomizer` (3x2),
  `SleepAccelerator` (1x1, Microelectronics). Burial, machine gestation, subcores, bandwidth, pollution, wastepack
  destruction and faster sleep are not simulated (BACKLOG); they build, draw, use and make power.
- **Remnant borer and breacher** (Neon high): see [monsters.md](monsters.md).

#### Batch 19 (2026-12-04): the quad bike, the remnant seraph, five effects and 18 more

sneed: "do 25 new codex assets sol 6.2 high ... a ridable quad bike (that you fall off of if it flips upside down!) ... a
mechanoid floating sphere thats white ... a central scope that rotates around its center 360 that fires pulse lasers but
also spawns a magnetic field ... sparks fire lightning etc ... make 5 of these". How the bike drives:
[vehicles.md](vehicles.md). The seraph and the two Neon hive insects: [monsters.md](monsters.md). The effects:
[blast-draw.md](blast-draw.md) "Codex effects".

- **Codex high:** `Vehicle_QuadBike` (parts `Handlebar`, `SteerFL/FR`, `WheelFL/FR/BL/BR`, `ShockFL/FR/B`; drawn by
  `UAircraftSubsystem`), `Mech_Seraph` (rigged: `ScopeYaw` about the sphere's centre, `ScopePitch`, `Muzzle`, fins),
  `FX_SparkShower`, `FX_ElectricArc`, `FX_PlasmaImpact`, `FX_MagneticField`, `FX_PsychicDistortion` (prep kind `fx`,
  art step `codex-fx`), and the RimWorld war-cluster buildings `PsychicDroner`, `WeatherController`, `SmokeSpewer`,
  `SunBlocker`, `EMIDynamo`, `MechAssembler`, `Turret_ChargeBlaster` (the cluster's auto charge turret), plus
  `CryptosleepCasket` and `InfiniteChemreactor`.
- **Codex medium:** `Lightball`, `Loudspeaker`, `Burnbong`, `Autobong`, `Reliquary`, `SlabBed`, `PsychicEmanator`,
  `PsychicAnimalPulser`, `SerumCentrifuge`.
- Defs in `data/defs/Things/Batch19.json` use wiki numbers. The cluster buildings are 6x6 and so on in RimWorld but
  briefed about 2 m across, so they carry `visual.scale` 2.5 (BuildingSubsystem draws the model that much bigger). What
  the cluster buildings do (psychic drone, weather, smoke, dark, EMP), dance parties, drugs from bongs, relics and
  serums are not simulated (BACKLOG). They build, draw and take damage.

#### Batch 18 (2026-12-03): the jump pack, the kestrel gunship, the skyrider drone and 19 more

sneed: "on neon high make: a jetpack (jump pack) (blue flames) ... a gun ship ... scaled to size and accurate ... also
make 20 codex assets - ensure its nothing made yet - one of those assets should include a ridable drone ... with a turret
at the front ... do that on sol high, rest are other assets do medium for simple stuff". How they fly and what they do:
[aircraft.md](aircraft.md). The gunship is an original design (twin fan rings on short wings), not a copy.

- **Neon high:** `Apparel_PackJumpNeon` (the jump pack, worn on the back, parts `FlameL`/`FlameR` shown only while it
  burns) and `Gunship_Kestrel` (13.5 m, parts `NacelleL/R`, `FanL/R`, `GearNose/L/R`, `ChinTurret`, `ChinGun`, `Barrels`).
- **Codex high:** `Drone_Skyrider` (a saddle on four ducted fans with a twin gun at the front; parts `DuctFL/FR/BL/BR`,
  `FanFL/FR/BL/BR`, `Turret`, `Gun`).
- **Codex, 19 RimWorld things the game lacked** (`data/defs/Things/Batch18.json`, wiki numbers): buildings `GrowthVat`,
  `GeneAssembler`, `GeneExtractor`, `DeathrestCasket`, `SubcoreSoftscanner`, `SubcoreRipscanner`,
  `VanometricPowerCell` (makes 1000 W), `HoldingPlatform`, `MechBooster`, `GeneBank`, `Lectern`, `Pew`, `Skullspike`,
  `Darktorch`; items `HemogenPack`, `OrbitalTargeterPowerBeam`, `PsychicShockLance`, `PsychicInsanityLance`,
  `Apparel_AdvancedHelmet`. Moving parts where they have one (vat fluid, assembler arms, extractor canopy, casket lid,
  scan ring, needle arm, floating sphere, booster dish, torch flame). Genes, deathrest, subcores, psychic lances, hemogen
  and holding entities are not simulated (BACKLOG); they build, draw and make power or light.

## Batch 6 (2026-11-25)

sneed asked for 15 on Codex 6.2 Sol (high first for the harder ones, then medium for simple ones) and 7 on Neon high
(the most detailed props, buildings and missing weapons). Neon: `Gun_DoomsdayLauncher`, `Gun_Greatbow`, `Gun_EMPLauncher`
(guns.json), `SculptureGrand`, `SculptureLarge`, `SteamGeyser` (parts `Water`, `Bubbles`, `Throat`, clip `Bubbling`
always; kept under 0.35 m so the geothermal generator sits over it), `ShipStructuralBeam` (parts `StatusLights`,
`JackFeet`, clip `Idle` always; its one-shot `Settle` is unused). Codex high: `Gun_ShortBow`, `Gun_Pila` (guns.json),
`SculptureSmall`, `MedicineLumen`; medium: `Grenade_Frag`, `MealSurvivalPack`, `Pemmican`, `Beer`, `MealNutrientPaste`,
`Chemfuel`, `Kibble`, `FenceGate`, `Column`, `MeditationSpot`, `AnimalSleepingSpot` (all `visual.mesh`). The whole batch
took about 70 minutes on the PC (3 Neon and 3 Codex jobs at a time). Also wired: `Gun_RecurveBow` (batch 4) and
`Gun_IncendiaryLauncher` / `Gun_SmokeLauncher` on the GrenadeLauncher model. Bows are made upright but the bow hand frame wants
the limbs along X, so their prep entries carry `"turn": "xz-swap"` (codex_prep swaps X and Z about the grip). The pila is
held in one hand tilted up like a sword (no javelin pose yet). Sculptures and the column ignore the stuff tint (one stone look).

## How a model is made

`tools/codex_assets/`: `_common.md` is the brief every job shares (GLB in metres, +Z up, real scale, PBR BaseColor /
Normal (OpenGL) / ORM 2048 maps, named moving parts, axis rules, previews and a contact sheet, a self-critique pass),
`<Name>.md` the asset's own brief, `critiques/<Name>.md` a second-pass critique. `run_codex_assets.sh` runs the briefs
three at a time with `codex exec` (Git Bash on sneed's PC, `CODEX_MODEL=gpt-6.2-sol`); `run_critique.sh` runs the
second passes. Each job's folder is `C:\Users\thill\OneDrive\Documents\ChatGPT\Models\Rim3D_Codex\<Name>\` (not in
Git): BRIEF.md, the build script Codex wrote, the GLB, textures, previews, contact_sheet.jpg, README.md and the log.
The whole batch of 15 took 1 h 48 min, 16 to 34 minutes a model.

## Into the game

1. `blender -b --factory-startup -P tools/codex_prep.py -- <Rim3D_Codex folder>` (from the repo root) reads each
   `<Name>.glb` and writes `assets/raw/codex/<Name>/` (not in Git): `<Name>_Game.fbx`, `T_<slot>_BaseColor/Normal/ORM
   (/Emissive).png` per material and `<Name>_info.json` (size, parts, sockets and slots in Unreal's frame, cm).
   Buildings and items are joined into one object, stood up if the GLB was written Z-up into glTF (the bounds are
   matched against the expected size in `assets/codex_art.json` `prep`), set with the footprint middle at the origin
   (`centerOn` picks the base for turrets, so the barrel doesn't shift it) and the bottom at z = 0. The front stays at
   Blender -Y, which the FBX import makes Unreal +Y: the sim's north, the way building meshes face. Guns keep their
   origin (the palm on the grip, +X out of the muzzle) and are joined into one mesh named after the file.
2. `UnrealEditor-Cmd.exe Rim3D.uproject -run=GunArt -List=assets/codex_art.json -unattended -nosplash -nullrhi`
   imports the buildings and items: GunArt's new `buildings` list puts each combined mesh at
   `/Game/Rim3D/Generated/Buildings/<Name>/SM_<Name>`, which the def's `visual.mesh` names, and its new
   `slotTextureDir` gives every material slot an `M_GunPBR` instance from its `T_<slot>_*` maps. `M_GunPBR` is now marked
   for instanced meshes (buildings are drawn instanced).
3. `UnrealEditor-Cmd.exe Rim3D.uproject -run=GunArt -unattended -nosplash -nullrhi` (assets/guns.json) imports the two
   launchers into `/Game/Rim3D/Generated/Guns/<Name>/`.

Without these steps the defs' box parts are drawn, as before (the `buildings` smoke test lists the missing meshes).

#### Batch 22 (2026-12-11): interior features, the skyhull and orbital parts

sneed asked for 20 Codex (6.2 Sol high) and two Neon high models of things still missing, interior features first, and
whether free photoreal assets were better. Poly Haven (CC0) has photoreal framed paintings, sofas, lamps, clocks and a
mirror but no rugs, so those come from it and Codex makes the rest. Defs in `data/defs/Things/Batch22.json`.

- **Poly Haven** (`assets/polyhaven_models.json`, fetched on the PC by `tools/polyhaven_models.py` into the Rim3D_Codex
  folder as `<Name>.glb`, then prepped like a Codex model): `PaintingFancyA` (landscape), `PaintingFancyB` (town street),
  `PaintingHangingC` (old photograph), `Couch` (2x1 seat), `Ottoman`, `Chandelier`, `CeilingLamp`, `WallLamp`
  (RimWorld 1.5's wall lamp numbers), `GrandfatherClock`, `WallClock`, `WallMirror`. Two empty frames and a 2.7 m sofa
  were downloaded and left out.
- **Codex**: four rugs (`RugWoven` 2x3, `RugRound` 2x2, `RugRunner` 1x3, `RugLarge` 3x4: standable, 7 cloth a cell like
  RimWorld's carpet), `WallTorchLamp` (RimWorld 1.5), `Curtains`; the Odyssey skyhull and orbital parts with the wiki's
  numbers: `PilotConsole`, `ChemfuelTankSmall`, `ChemfuelTankLarge`, `ThrusterSmall`, `VacBarrier` (goes over a wall like
  a door; its film is left out of the model), `OxygenPump`, `LiftFieldExtender`, `SignalJammer`, `LiftAnchor`,
  `OrbitalScanner`; items `LiftPanel` (recipe at the fabrication bench), `LiftCore`, `BlocksVoidstone`, `ChunkVoidstone`
  (cut at the stonecutter). Names: RimWorld's grav is our **lift**, gravship **skyhull**, vacstone **voidstone**
  (`naming.md`). Research: basic, standard and advanced lift tech and orbital tech (`ShipResearch.json`, costs ours).
- **Neon** (moving parts, `visual.moving`): `LiftEngine` (3x3: three nested gimbal rings, pulsing core, eight crown
  vanes, clamps, pump flywheels; clips Idle, Running, SpinUp, SpinDown) and `ThrusterLarge` (2x2: gimbal ring and
  engine, hydraulic actuators, 12 nozzle petals, 4 vanes, turbopump; clips Idle, Firing, Gimbal, Ignite, Shutdown).
- **Wall-mounted** (`building.wallMounted`, `Construction::whyNotMounted`): wall lamp, wall torch, paintings, curtains,
  clock, mirror, oxygen pump need a wall, rock or blocking building (built or planned) right behind their back side (south
  of the cell when facing North). Unlike RimWorld they still take the cell in front of the wall. `codex_prep.py`'s
  `mount` puts the model's back on the wall face (0.75 m behind the cell's middle) at a set height; `glower.back` moves the
  light and flame back to the wall (`FireSubsystem`). **Ceiling lights** (`building.hangsFromCeiling`: chandelier,
  ceiling lamp) need a roof or ceiling over them; `mount.topZ` hangs them under a 3 m ceiling.
- Not simulated yet (BACKLOG): flying the skyhull, air and vacuum, filling and bursting the tanks, orbital sites, where lift
  cores and voidstone come from, wall things falling when their wall goes, rugs under furniture.

### Centroid and trooper (2026-11-29): procedural war machines

sneed asked for the centipede, which the game now calls the **Centroid** (`Mech_Centipede`, label "centroid"), from his
ChatGPT picture (`tools/codex_assets/Mech_Centroid_reference.png`, copied into the job folder as `reference.png`;
`run_codex_assets.sh` does that for any `<Name>_reference.png`), and an original militor-like machine, the **remnant
trooper** (`Mech_Militor`, RimWorld militor numbers, its `Gun_MiniShotgun`). Both on Codex 6.2 Sol high
(`tools/codex_assets/Mech_Centroid.md`, `Mech_Militor.md`). The written brief sets the size and every moving part;
the picture only sets the look (a picture can't give sizes, pivots or what moves).

- **Model**: rigid plates on bones, one skinned mesh, each plate 100% on one bone (only bellows blend). Centroid: 5.2 m
  long, shells 1.35 m high, turret top 1.75 m; a chain `Seg01`..`Seg08` (each bone's head at the joint with the segment
  in front), a pair of legs per segment, `TurretYaw` (360 degrees), `GunPitch` (-10 to +30), `Barrels` (spin),
  `Muzzle`. Shells overlap 12 to 15 cm so a joint bends 18 degrees sideways and 10 up or down with no gap. Trooper:
  1.2 m biped, `Torso` waist swivel (120 each way), `Gun` (-15 to +40), `Muzzle`. Both still bake clips (`Idle`,
  `Walk`, `Run`, `Shoot`, `Attack`, `Hit`, `Death`) like batch 5.
- **Procedural rig** (`MachineRig.h`, `rig` on the model's entry in `assets/animal_art.json` imports): the hidden
  skeletal body plays the clips; a `UPoseableMeshComponent` copy is drawn, posed each frame from the clip and then
  - the segments laid along the trail the front segment's joint left on the ground (follow the leader, each joint
    clamped to `bendYaw`/`bendPitch`), at the ground height where the front passed, so the body snakes round corners
    and ripples over bumps, with the clip's own rise and fall (the caterpillar wave) on top;
  - `yaw` turned toward the fight target at `yawRate` (all the way round when `yawLimit` is 180, the short way),
    `pitch` tilted to the target's chest within `pitchMin`/`pitchMax`, `spin` spun up on each shot and wound down;
  - `"shootClip": false` keeps the Centroid crawling while it fires (no Shoot clip over the body).
  Far machines (frozen pose) skip it. Smoke `animals` phase `remnants` fails if either has no working rig and notes
  the trail, largest bend, turret and gun angles.
- The Centroid now carries the minigun (RimWorld's centipede gunner) instead of the heavy charge blaster.

## Not yet

- Turret heads don't turn to their target and barrels don't recoil: the head, gun and barrel are joined. The GLBs keep
  them as separate objects (`Head`, `Gun`, `Barrel`, pivots in each README) for a later turret-drawing task.
- The rocket launcher's rockets don't leave the tubes as it fires; the launcher's trigger doesn't move.
- The molotov's glass is opaque. The grenade launchers' 40 mm rounds in flight are still the grenade blob.

#### Machines in a fight (2026-11-30)

- **Never downed.** A mechanoid never goes down, unconscious or crawling (`Health.cpp` derive): it fights on until its
  wounds kill it (zoned or not), then it is destroyed. Raiding machines never rout either (Monsters.cpp).
- **Armed when spawned.** `SpawnThingCommand` on a Mechanoid def spawns and equips its `race.weapon` (no worker, no looks),
  so the debug spawner and the gun range get armed machines.
- **Sheds parts.** The snapshot carries `wholeHealth` (mean of zones, else part HP over max HP). A rig's `shed` list in
  `assets/animal_art.json` names bones that drop off below each fraction; the Centroid loses legs at 85/72/60/45/15% and its
  tail segment at 30%, each with sparks, chips, arcs and smoke where it came off (`MachineRig::ApplyShed`).
- **Loses the parts the sim cuts off.** A rig's `sever` list maps the sim's severed bits (`leftArm`, `leftForearm`,
  `rightLeg`, `head`...) to bones that come off when that part is destroyed (`MachineRig::ApplySever`, same sparks). The
  reaper loses blade arms, shins and head that way and its claws by health; the dragoon its front legs by part and its
  magazine and other feet by health. Their hull (10% off blunt, 20% off sharp), guns, part loss and death are checked in
  `MonsterTests`.
- **Shots leave the turret.** Machine muzzle flashes and bullets start at the rig's muzzle bone, not the body centre.
- **Gun range.** M (or Debug > "Gun range, machines", `-GunRangeMachines`) puts two troopers, a centroid, a **reaper**
  (Mech_Scyther) and a **dragoon** (Mech_Pikeman) down range (sneed 2026-12-01), neutral. Shoot one and it turns hostile and fights with its own gun using the normal raid AI (cover, range keeping).
  The scripted run reports `machines_turned` and fails if a machine is ever downed.
