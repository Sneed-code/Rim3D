# Wild fire

sneed, 2026-12 (with a night screenshot of GTA 6: reeds beside a road burning in uneven clumps): fire at that level in the game, "could use
in other projects that way reusable asset".

- The kit: `game/Plugins/WildFire` (its `README.md` says what it is and how another project uses it). It knows nothing of this game.
- The game's side: `game/Source/Rim3D/GameFireSubsystem.*`. `Fire.Wild 0` goes back to a Niagara simulation for every fire, trees, people and explosions too.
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
| Burning walls | the kit's map, with flames as high as the wall and 1 m more; close by they climb its faces and top (`Clad` in the solver) |
| Burning trees | the kit's shapes: the trunk, then (1.5 s later) the crown; the tree's own copy still wears the char |
| Burning people and animals | the kit's shapes: a capsule that burns all over; what the wind of running tears off trails behind |
| Fireballs of explosions and incendiaries | the fireball spell's live gas (`USpellGasSubsystem::BurstBare`), which goes round walls and people |
| Light on the surroundings | `UFireSubsystem`'s point lights, with a new flicker that has no beat |

- **How high**: 0.7 m plus 1.3 m for each size of the sim's fire (0.1 to 1.75), and more where clumps are rich.
- **How long** (`Lasts`): grass 0.3, so the front goes over it and leaves it black while the cell still burns in the sim, with some spots left.
  Goods, walls, trees and fuel 1: they burn for as long as the sim says.
- **Solid things**: `colony::fireBlocks`, as for the spells, for the storey the nearest fire is on. Doors that open and walls that fall are seen.
- **Shapes** within the near box are worked out in it (14 at most). Elsewhere, and above its 5.4 m, single flames stand for them: up to six each,
  one each from 32 m on. The 96 nearest are drawn. A forest on fire beyond that shows its ground fire and smoke only.
- **Explosions**: two at once are worked out live within 70 m (`Spells.LiveFires`, `Spells.LiveMetres`), farther ones play the same gas from a
  volume. With five on the screen the next ones are the old Niagara blasts, and past those the flipbooks.
- **Pause** holds the fire still. Another game, a load or a moved world origin clears the kit, and it is told everything again.
- **Burnt ground** takes the place of the scorch marks. Only the lowest hand's breadth over the ground is blackened, so nobody gets black shins.

- **Tips**: no flame may end along a line. Whatever has a top (a box, the height the march looks to) must have let go of the flame before it, at
  a height that differs from place to place and climbs with the fire.

## Tuning, in this order

`WildFireSolver.ush`: `Lift` (how fast it rises), `Whirl` and `Rough` (how torn), `Rich` (how much burns), then the cooling line in `KBurn`
(more: shorter and redder). `WildFireLook.ush`: `WfGlow` for the colours. Check with `tools/wildfire/preview.cpp` before anything goes to the PC.
