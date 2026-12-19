# Live 3D fire

sneed, 2026-12-10: "flipbooks look terrible i can tell even from a distance ... it would apply to all fire. i assume we
can easily modify the range rules if its an issue but i really wanna see what niagara can pull off."

Code: `game/Source/Rim3D/LiveFireSubsystem.*` (`ULiveFireSubsystem`), fed by `UFireSubsystem` (burning cells, lamps,
burning pawns) and `UBlastFxSubsystem` (burning fuel pools from molotovs, napalm, the incendiary launcher; fireballs in
`BlastFluid.cpp`). Art step `live-fire` (`Rim3DEditor/LiveFireArtCommandlet.*`, data `assets/live_fire.json`). Smoke test:
`fire` (phases `fire_burning`, `fire_pawn`, `fire_big`, `fire_big_edge`, `fire_big_far`, `fire_day_grass`, `fire_tree`,
`fire_incendiary`, `fire_incendiary_burning`) and `feel` (`blast_fireball`,
`blast_molotov`). Unreal side only: the sim decides what burns.

## What it is

Every fire the player can see is a **real 3D gas simulation on the GPU**: Unreal's Niagara Fluids fire templates (a grid
of moving gas carrying temperature, density and velocity, solved every frame with buoyancy, turbulence and a pressure
solve, drawn by ray marching through the grid, the flames lighting their own smoke). No flipbooks, no cards.

- **Ground fire**: the sim's burning cells, campfire and torch flames, and burning fuel pools are gathered into blocks of
  `Fire.Live.BlockM` (3 m). Each block with fire is one simulation (`NS_LiveFire_Ground`, from `Grid3D_Gas_Fire`), sized to
  the fire in it (wider for a stronger fire). A fire that spreads well past its box, or burns down to half of it, gets a
  new simulation and the old one burns out.
- **Burning bodies**: `NS_LiveFire_Moving` (from `Grid3D_MovingGridFire`, a grid that follows its owner) attached to the
  body's pelvis, kept upright. The body's physics asset is handed to the gas as a solid (`User.Collide_PhysicsAsset`), so
  the flames part round the limbs and lick up the back instead of floating over the body. The skin and clothes blacken
  with soot and char as it burns (`UGrimeSubsystem`: about 6 s to full, fades over about ten minutes).
- **Fireballs**: the nearest `Blast.FluidMax` (3) blasts within `Blast.FluidRange` (150 m) are a live explosion
  simulation (`NS_LiveFire_Blast`, from `Grid3D_Gas_Explosion`, `Blast.FluidRes` 128 cells), the bounds box that showed
  as a flat orange box in 2026-12-03's test turned off.
- **Incendiary bursts** (incendiary launcher shells, napalm, molotov bursts): a live explosion simulation of its own,
  `NS_LiveFire_Burst` (from `Grid3D_Gas_Explosion`, hotter and sootier than the plain fireball), sized by the blast
  radius (`Blast.BurstScale`) and alive `Blast.BurstSeconds` (9 s). The old painted whoomp sprites and billow are not
  drawn while live fire is on; the fuel pool it leaves burns as ground fire.
- **Burning trees** (sneed 2026-12-14: "only an orange glow on the bark"): a burning plant cell with a tree gets its own
  `NS_LiveFire_Ground` sim that emits from **the tree's own mesh** (`User.StaticMesh` = the tree mesh, placed and scaled
  like the tree, box from the tree's size, `Fire.Live.TreeResScale` 1.25 times the cells), so the flames climb the trunk
  and crown. The tree is swapped for a copy (the terrain hides its instance, `UTerrainSubsystem::SetPlantSuppressed`) that
  carries a char overlay (`M_TreeChar`, made by the art step): soot patches that blacken over `Fire.TreeCharSeconds`
  (12 s) up to 95%, and dim glowing ember cracks while it burns (`Fire.TreeGlow` 0.6, fading 20 s after). `Fire.Live.Trees 0`
  turns tree sims off.
- **No flat cards**: with live fire on, nothing falls back to the old flipbook flames (`Fire.Live.Fallback` 0): a fire the
  budget can't take a sim for yet shows no flame until it gets one. Trails of falling burning drops are sparks.
- Embers and the fire lights stay `UFireSubsystem`'s (point lights that flicker and light the ground and bodies).

## Range rules (all console variables, change them live)

| Distance | Tier | Cells along the longest side |
| --- | --- | --- |
| up to `Fire.Live.NearM` (20 m) | near | `Fire.Live.NearRes` 128 |
| to `Fire.Live.MidM` (60 m) | mid | `Fire.Live.MidRes` 64 |
| to `Fire.Live.FarM` (300 m) | far | `Fire.Live.FarRes` 32 |
| beyond | none | nothing (`Fire.Live.Fallback 1` brings the old flames back) |

Burning bodies count as half their distance (the eye goes to them first). **Budget**: at most `Fire.Live.MaxSims` (48)
simulations and `Fire.Live.BudgetCells` (10 million) cells; over it, the farthest fires drop a tier at a time until it
fits. A fire must want another tier for `Fire.Live.TierHold` (1.5 s) before it is swapped: the new simulation starts, and
the old one is switched off and burns out over `Fire.Live.DieSeconds` (4 s), so there is no pop. The old flames under a
new simulation stop only after `Fire.Live.ClaimSeconds` (0.8 s), once it has caught.
The budget also counts what is burning out: over it, a fire that should be coarser drops at once (no 1.5 s wait), a new
fire starts no finer than the room left, and with no room it waits for another to go (PC test 2026-12-18).

Other knobs: `Fire.Live` (0 turns it all off), `Fire.Live.Scale`, `Fire.Live.ScaleMode` (1: the template scaled as a
whole; 0: its `WorldSpaceSize` set to the fire's box, `Fire.Live.HeightRatio`), `Fire.Live.Lift`, `Fire.Live.BodySizeM`,
`Fire.Live.BodyLift`, `Fire.Live.BodyCollide`, `Fire.Live.GroundMesh` (what ground fire burns from), `Fire.Live.DrawBounds`.

## Colour and brightness

The game's light is physical (sun 110,000 lux, the camera's exposure follows the sky, EV 15 at noon). The templates'
flame emission was made for a plain test scene: in the game it showed nothing at noon and burned out to white at night.
The art step adds a user parameter `User.LiveFireGain` to each system, binds the volume material's `FireGain` to it and
gives it `assets/live_fire.json`'s `gain.default` (0.3 to 0.45: the emission at EV 9); the game sets it every frame to that value times `Fire.Live.Gain` (1)
times `2^(Fire.Live.GainFollow (0.85) * (EV - Fire.Live.GainRefEV (9)))` (PC test 2026-12-14: the template's own value
showed nothing at noon and white at night), so flames keep their orange-red core and dark sooty smoke at noon and don't glare at night. Smoke colours are set per
system in `assets/live_fire.json` (`Smoke Color`, and `Density Albedo` 0.3 for fire, 0.12 to 0.15 for blasts: the
templates' 1.0 lit the smoke into white walls), with `Fire Color` tinting the flames toward a wood fire's orange.

## The art step

`LiveFireArt` copies each template in `assets/live_fire.json` into `/Game/Rim3D/Generated/LiveFire`, sets the template
constants listed under `set` (by their full names, e.g. `Constants.Grid3D_Gas_Master_Emitter.Grid3D_Gas_Buoyancy.TemperatureBuoyancy`),
compiles and saves them, and writes `game/Saved/LiveFire/dump_<name>.txt` with every user parameter, renderer, material
and constant, to find what to tune. Without the copies the game uses the templates straight from the plugin.

## Cost

Measured in the `fire` smoke on the RTX 5080 (see the `docs/status/` notes for the latest numbers).
