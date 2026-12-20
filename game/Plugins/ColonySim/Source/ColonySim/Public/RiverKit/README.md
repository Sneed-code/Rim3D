# RiverKit

River water physics for games, in two files of plain C++20 (`RiverKit.h`, `RiverKit.cpp`). No engine, no
dependencies, no exceptions or RTTI. Made for Rim3D and kept in its own folder so it can be copied into any other game.
Ideas and numbers ported from [Sierra Water](https://patch.gg/rehan/sierra-water) by Rehan (MIT, see `LICENSE.md`).

## What it does

| Part | What you get | Cost |
| --- | --- | --- |
| `solveCurrents` | The river's current routed round anything standing in it: faster through gaps, slack behind piers, turning round islands, no water lost. Bit-identical on every platform (sqrt only, fixed iterations), so it can drive gameplay in a lockstep or replayed game. | About 200 sweeps over the wet cells; run it when the river's shape changes, not every frame. |
| `surfaceRelief` | Standing waves: the pile-up in front of an obstacle (its stagnation head U²/2g), the dip in its lee, standing waves over fast shallow water, and a 0..1 churn (foam) value per cell. | One pass, after `solveCurrents`. |
| `Shedding` | The vortex street behind each pier or rock: swirls leave alternate sides at f = 0.21 U / d and ride downstream at 0.85 U. Use the swirl list to push a ripple simulation or place swirl decals, and `velocityAt` to wobble floating things. | Tiny. |
| `Ripples` | A live wave field on the same grid: rings and wakes spread at sqrt(g h), reflect off banks, calm in churned water and drift downstream with the current. Splashes conserve water (a dip with a rim). Only rows with waves cost anything. | 32 steps a second over the active rows. |
| `HullRide` | A floating body (boat, log, crate) rides the surface: seven probes round the hull give a waterplane; heave, pitch and roll follow it through a damped spring solved exactly, so a hitch never makes it jump. | Seven surface samples a frame. |
| `windChop` | Three Stokes waves from the wind, the same formula a water shader can use, so floating bodies ride what is drawn. | A few trig calls. |

## Use it

1. Copy this folder into your project and compile `RiverKit.cpp` with it. In Unreal, put it in a module's source folder
   (it defines `RIVERKIT_API` as nothing unless it finds Rim3D's `ColonySim/Api.h`; define `RIVERKIT_API` yourself to
   export it from a DLL).
2. Fill a `riverkit::Field`: `resize(nx, ny, cellMetres)`, then `depth` per cell (metres of water, 0 or less is dry)
   and optionally `solid` (1 where something stands in the water).
3. Give each wet cell the current it would have with nothing in the way (`baseVx`, `baseVy`, m/s), e.g. along the
   channel and fastest in its middle, and call `solveCurrents(field, baseVx, baseVy)`. Read `field.vx` / `field.vy`, or
   `field.currentAt(x, y)` for a smooth value anywhere.
4. Optional per frame: `surfaceRelief` once after a solve; `Shedding::build` after a solve and `advance(dt)` each frame;
   `Ripples::disturb` for splashes and `advance(dt)` each frame; `HullRide::update` per floating body with a function
   that returns the water's height (relief + ripples + chop) at a point.

```cpp
riverkit::Field river;
river.resize(64, 32, 1.0f);
// ... depth, solid, base current ...
riverkit::solveCurrents(river, baseVx, baseVy);
riverkit::Relief relief;
riverkit::surfaceRelief(river, relief);
riverkit::Ripples ripples;
ripples.reset(river);
ripples.disturb(river, 10.5f, 16.0f, 0.08f, 0.6f);  // a stone thrown in
ripples.advance(river, dt, &relief.churn);
```

Grids are row major (`y * nx + x`); cell (0, 0) covers [0, cell) on both axes; positions are metres from the grid's
corner. Units are metres, seconds and metres a second throughout.

## How it relates to Sierra Water

- Sierra splits a river's discharge across each cross-section by Manning conveyance and smooths it along streamlines
  in channel coordinates. RiverKit does the same on any grid: the least conveyance-weighted change to the given current
  that carries no water through banks or obstacles (a potential solved by SOR). It uses Chezy's h^1.5 instead of
  Manning's h^5/3 so that only sqrt is needed and every platform gets the same bits.
- Surface terms (bow pile-up, lee dip, Froude standing waves with Sierra's height limit min(.245, .18 Fr², .35 h),
  turbulence from the Froude number and wakes), the shallow-water ripple layer with harmonic face depths, churn drag
  and semi-Lagrangian drift, the mass-conserving disturbance, the Strouhal number 0.21 for shedding, the seven-probe
  hull and its exactly integrated damped spring are all Sierra's, with its numbers.
- Not ported: sediment and bed erosion, the waterfall and plunge pool, the whirlpool, rendering and sound.

## Tests

Rim3D tests it in `game/Plugins/ColonySim/Tests/RiverKitTests.cpp` (doctest): an empty channel keeps its current, a
pier makes a jet and slack water and loses no water, the solve is bit-repeatable, bow and lee waves, alternate swirls,
ripples conserve water, drift downstream and die away, a hull settles and pitches the right way.
