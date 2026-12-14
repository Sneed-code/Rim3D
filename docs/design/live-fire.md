# Live 3D fire

sneed, 2026-12-10: "flipbooks look terrible i can tell even from a distance ... it would apply to all fire. i assume we
can easily modify the range rules if its an issue but i really wanna see what niagara can pull off."

Code: `game/Source/Rim3D/LiveFireSubsystem.*` (`ULiveFireSubsystem`), fed by `UFireSubsystem` (burning cells, lamps,
burning pawns) and `UBlastFxSubsystem` (burning fuel pools from molotovs, napalm, the incendiary launcher; fireballs in
`BlastFluid.cpp`). Art step `live-fire` (`Rim3DEditor/LiveFireArtCommandlet.*`, data `assets/live_fire.json`). Smoke test:
`fire` (phases `fire_burning`, `fire_pawn`, `fire_big`, `fire_big_edge`, `fire_big_far`) and `feel` (`blast_fireball`,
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
- Embers and the fire lights stay `UFireSubsystem`'s (point lights that flicker and light the ground and bodies).

## Range rules (all console variables, change them live)

| Distance | Tier | Cells along the longest side |
| --- | --- | --- |
| up to `Fire.Live.NearM` (20 m) | near | `Fire.Live.NearRes` 128 |
| to `Fire.Live.MidM` (60 m) | mid | `Fire.Live.MidRes` 64 |
| to `Fire.Live.FarM` (150 m) | far | `Fire.Live.FarRes` 32 |
| beyond | none | the old flames (and past 150 m nothing is drawn anyway) |

Burning bodies count as half their distance (the eye goes to them first). **Budget**: at most `Fire.Live.MaxSims` (40)
simulations and `Fire.Live.BudgetCells` (8 million) cells; over it, the farthest fires drop a tier at a time until it
fits. A fire must want another tier for `Fire.Live.TierHold` (1.5 s) before it is swapped: the new simulation starts, and
the old one is switched off and burns out over `Fire.Live.DieSeconds` (4 s), so there is no pop. The old flames under a
new simulation stop only after `Fire.Live.ClaimSeconds` (0.8 s), once it has caught.

Other knobs: `Fire.Live` (0 turns it all off), `Fire.Live.Scale`, `Fire.Live.ScaleMode` (1: the template scaled as a
whole; 0: its `WorldSpaceSize` set to the fire's box, `Fire.Live.HeightRatio`), `Fire.Live.Lift`, `Fire.Live.BodySizeM`,
`Fire.Live.BodyLift`, `Fire.Live.BodyCollide`, `Fire.Live.GroundMesh` (what ground fire burns from), `Fire.Live.DrawBounds`.

## The art step

`LiveFireArt` copies each template in `assets/live_fire.json` into `/Game/Rim3D/Generated/LiveFire`, sets the template
constants listed under `set` (by their full names, e.g. `Constants.Grid3D_Gas_Master_Emitter.Grid3D_Gas_Buoyancy.TemperatureBuoyancy`),
compiles and saves them, and writes `game/Saved/LiveFire/dump_<name>.txt` with every user parameter, renderer, material
and constant, to find what to tune. Without the copies the game uses the templates straight from the plugin.

## Cost

Measured in the `fire` smoke on the RTX 5080 (see the `docs/status/` notes for the latest numbers).
