# The void rift

sneed (2026-12-26): "the ground creates a 3d low settling miasma that allows (monsters) to crawl out of it ... monsters could be anything but it needs a spell. could serve other purposes. probably not soemthing the player casts more like a hostile thing".

The ground comes open, a heavy bruise-coloured vapour wells up out of the hole, runs out over the ground and lies there knee deep, and things climb out through it. After a while it shuts and the vapour goes back down.

## One rule, many uses

A rift is data plus one call. `data/defs/Rifts/Rifts.json` says how wide the hole is, how far the vapour lies, how long it stands, how often something starts to climb, and what may come (`monsters`, by weight; each costs its `race.combatPower` of the rift's points).

| Who opens it | How |
|---|---|
| The event `VoidRift` (from day 10, 300 points and up, by day or night) | `RiftSystem::come`; an incident with a `rift` block. 16 to 42 m from somebody of ours |
| The developer menu, "Spawn an event" | the same event, where you point |
| A story quest's step `Fight` ([story.md](story.md)) | `Sim::sendFight`: a few holes round the main character, never into each other. `HiveBreach`: insectoids, smaller holes |
| A spell, later | `sim.rifts().open(def, x, y, level, caster, side, wish, why)`; `wish` may name other monsters, another hole, other seconds, other points |

What comes out fights for the side that opened it, so a caster of ours would get helpers. Any `Things` def may be asked for by name; it need not be in the list.

- No room (rock, walls, water within the hole): no rift, and `why` says so.
- Others wade through the vapour at 70% of their pace. Walls keep it out, doors that stand open let it in.
- One that is killed before its body is over the edge falls back in and leaves nothing. That is the way to fight it: shoot the hands.
- `light` [r, g, b] is the colour that shines out of it and tints the vapour: violet for the void, amber (ochre dust) for the insects.
- It is saved and loaded at any moment, also with somebody half way out.

## Climbing out (`ClimbOut.h`)

One rule for every body. It hangs in the dark, nose up. One hand slaps down on the edge, then the other; it heaves itself up in three quick pulls; the legs behind come over the edge one after the other; it ends exactly as it stands. What floats is let go of slowly, turns, and settles. All of it follows from one number, 0 to 1, so nothing can jump, and a save needs one number.

- The sim (`Rifts.cpp`) moves the place and lifts the hitboxes by it. `LegGait::climb` puts the feet on the edge. `ASimAnimalActor::PlaceRising` draws it.
- **A new monster**: add it to `monsters` with `backM` (how far behind its middle its hindmost foot stands), then run `python3 tools/monsters/climb.py sheet.jpg <Name>.glb`. It says whether it shows before it starts and whether a hand misses its hold, in seconds.
- A creature on two legs has no hands the rule knows of yet: it would come out feet first. The Porch Light is left out for that.

## The miasma

Real vapour, worked out live on the graphics card like the fire, the icy wind and the starless maw (abilities.md "Live fire"), kernel `KMiasma` in `LiveGasKernels.ush`, look `LiveMiasma` in `LiveGasLook.ush`.

- Its box is 256 x 256 x 32 cells: as many as the others', but twice as wide and a quarter as high. **It follows the ground**: each column begins at its own ground (`colony::fireCellsOver`), and the slope pulls the vapour downhill, so it fills hollows.
- It wells up in slow lumps, mostly along the rim. Up to a person's knees it bears itself; above that it is heavy and sinks. Without the first it lies as thin as water, without the second it stands up as a cone.
- It has to even out sideways a little, or its foot runs out in fine spokes.
- People, monsters and climbers push it about. It goes round walls, crates and trees.
- Where a line of sight ends on the ground inside the hole there is no ground, only depth with something faint moving in it. No hole is cut in the land.
- Two at once at most, up to 140 m away; they don't take a fireball's place. Farther off it has no vapour until somebody comes near.

## Light, earth, sound

`URiftFxSubsystem`: violet light from just over the hole, breathing slowly, so what climbs out stands black against it; earth thrown up as it opens; dirt torn loose under each hand. Sounds `Rift_Open`, `Rift_Hold`, `Rift_Close`, `Rift_Climb`, `Rift_Grip`, `Rift_Rise`: CC0 recordings (soil cracking, a rockslide, breathing in a tomb, mud, a body on dirt), cut by `tools/make_spell_sounds.py <folder> rift`.

## Looking at it without the game

`tools/spellfilm/rift.py` (how in its head): the same vapour, the same climb and feet, on plain ground. Smoke `spells`, phase `spells_rift`.
