# Wild fire

sneed, 2026-12 (with a night screenshot of GTA 6: reeds beside a road burning in uneven clumps): fire at that level in the game, "could use
in other projects that way reusable asset".

- The kit: `game/Plugins/WildFire` (its `README.md` says what it is and how another project uses it). It knows nothing of this game.
- The game's side: `game/Source/Rim3D/GameFireSubsystem.*`. `Fire.Wild 0` goes back to a Niagara simulation for every fire.
- Art step `wild-fire-art` (commandlet `WildFireArt`), smoke `fire`, previews `tools/wildfire/`.

## Why not recordings, and why not a simulation for every fire

A recorded fireball was turned down earlier: fire has to be live. One Niagara simulation for each 3 m of fire (`live-fire.md`) is live, but a
big blaze ran at 20 to 45 fps and incendiaries at 4 to 15. Here the number of simulations is fixed: one close to the eye that sees walls and
people, one box with four fires that every other flame is taken from with a delay of its own, and one for the smoke. Nothing is stored on
disk. A blaze of 400 cells costs what one of 10 does; what grows is only the share of the screen it fills. No frame rate has been measured yet.

## What goes where

| Fire | Drawn by |
| --- | --- |
| Burning cells, fuel pools (molotov, napalm, incendiary), burnt ground | the kit's map |
| Torches, campfires, braziers, pyres, burning oil and gas | the kit's single flames |
| Burning trees, bodies, bursts and fireballs | Niagara, `live-fire.md` |
| Light on the surroundings | `UFireSubsystem`'s point lights, with a new flicker that has no beat |

- **How high**: 0.7 m plus 1.3 m for each size of the sim's fire (0.1 to 1.75), and more where clumps are rich.
- **How long** (`Lasts`): grass 0.3, so the front goes over it and leaves it black while the cell still burns in the sim, with some spots left.
  Goods, walls, trees and fuel 1: they burn for as long as the sim says.
- **Solid things**: `colony::fireBlocks`, as for the spells, for the storey the nearest fire is on. Doors that open and walls that fall are seen.
- **Pause** holds the fire still. Another game, a load or a moved world origin clears the kit, and it is told everything again.
- **Burnt ground** takes the place of the scorch marks. Only the lowest hand's breadth over the ground is blackened, so nobody gets black shins.

## Tuning, in this order

`WildFireSolver.ush`: `Lift` (how fast it rises), `Whirl` and `Rough` (how torn), `Rich` (how much burns), then the cooling line in `KBurn`
(more: shorter and redder). `WildFireLook.ush`: `WfGlow` for the colours. Check with `tools/wildfire/preview.cpp` before anything goes to the PC.
