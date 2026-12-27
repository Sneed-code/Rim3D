# WildFire

Fire over any stretch of ground for Unreal Engine 5.8: flames, embers, smoke lit from below, light on what stands around, and
black ground behind. A plugin by itself: it needs nothing of the game it is used in, no textures and no recordings.

All of it is worked out live on the graphics card, and costs about the same however much burns:

- **The near fire**: one box of air (16 m wide, 5.4 m high, 8.5 cm cells) that follows the fire closest to the eye. It goes round
  walls and people.
- **The stock**: four fires of different sizes that always burn out of sight. Every other flame, near the horizon or in a torch, is
  one of these as it was a moment ago, so no two do the same at once and none of them costs a simulation of its own.
- **The smoke**: one big, coarse box over the fire, ten times a second, lit from below by what burns.
- **The map**: half a metre a dot, 512 m each way. You say which square metres burn; it says where in them the front is now, leaves
  gaps, lets clumps flare up, and remembers what is black.
- One single walk of each screen dot through all of that draws flames, smoke and the burnt ground together.

## Put it into a project

1. Copy the folder `WildFire` into the project's `Plugins` folder, and switch it on (Edit, Plugins, or the `.uproject` file).
2. Build the project (it needs a C++ project, so that Unreal can compile the plugin).
3. Make its three materials once. Editor closed, on a command line:
   `UnrealEditor-Cmd.exe <your>.uproject -run=WildFireArt -AllowCommandletRendering`. They land in the plugin's `Content` folder.
4. Drag a **Wild Fire Source** into the level and press Play. Its settings: how wide the fire gets, how fast it spreads, how high the
   flames go, how long what burns there lasts.

Compute shaders with typed volume writes are needed (any DirectX 12 card of the last ten years).

## From code or Blueprints

`UWildFireSubsystem` is a world subsystem. `WildFireSubsystem.h` explains each call.

```cpp
UWildFireSubsystem* Fire = GetWorld()->GetSubsystem<UWildFireSubsystem>();
FWildFireSpot Spot;
Spot.Where = Here;          // on the ground, cm
Spot.WideCm = 400.0f;       // a square; the fire breaks its edges up by itself
Spot.FlamesCm = 250.0f;     // 60 short grass, 250 tall reeds, 600 a wood pile
Spot.Lasts = 0.3f;          // 0.1 dry grass, gone at once; from 0.95 on it burns until you say otherwise
Fire->SetFires(this, {Spot});         // all that burns, of what you look after; say it again when it changes
Fire->SetBurnt(this, BlackPatches);   // stays black
Fire->SetFlame(this, 1, TorchHead, 30.0f, 12.0f);  // one flame by itself
FWildFireShape Runner;                             // burns all over: a person, an animal, a trunk; bAir: a tree's crown
Runner.Body = {Hips, Head, 20.0f, Velocity};       // a capsule; say it again every frame it moves
Fire->SetShape(this, 2, Runner);                   // Burn = 0 puts it out
```

Whatever is solid where a tall fire burns (a wall, a crate, a trunk) burns up its sides by itself: give the spot a `FlamesCm` higher than it.

Left alone it asks the level for the ground (a trace down), what is solid (simple collision), who moves (pawns) and where the sun is.
A game that knows better sets `Ground`, `Solids`, `SolidsKey`, `Bodies` and `SetDaylight`. `SetLights(0)` when the game has its own lights.

## Dials

| Console | |
| --- | --- |
| `WildFire.Enable` | 0 draws none |
| `WildFire.Near` | 0 draws the fire close by like the distant ones (cheapest) |
| `WildFire.Steps` | how finely the eye walks through it: 80 rough, 160 as made, 320 fine |
| `WildFire.Bright` | the flames next to what the screen shows as white |
| `WildFire.Smoke`, `WildFire.Embers` | how much of each |

How it burns: the constants at the top of `Shaders/Private/WildFireSolver.ush`. How it looks: `WildFireLook.ush` (run the commandlet again).
`tools/wildfire/preview.cpp` in the repository it comes from runs the very same shader text without Unreal and writes pictures.

## What it doesn't do

- Set anything alight: it draws what it is told. `AWildFireSource` has a simple spread of its own.
- Fires on two storeys above each other share one map: the upper one wins there.
- More than 14 burning shapes round the eye worked out one by one, or 96 single flames at once: the nearest are drawn.
- Explosions: flames that are flung out need a box that grows with them.
- Shimmering hot air.
