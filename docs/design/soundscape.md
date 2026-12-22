# The living soundscape

sneed (2026-12-22): ambient sounds of the jungle that change with where you are, the time of day and the weather; no music.
Before, each biome had one 45 s loop by day and one by night. Now the ambience is a mix of layers and single calls chosen by
rules from what is around the ears. [sound.md](sound.md) has the rest of the game's sound.

## Where it lives

| Part | File |
| --- | --- |
| The rules (all numbers) | `data/defs/Rules/Soundscape.json` |
| Reading the place, choosing, timing and crossfading | `Soundscape.h/.cpp` in the sim library (no sim state, own random stream) |
| Playing it | `USoundSubsystem::UpdateScape` |
| Tests | `Tests/SoundscapeTests.cpp` |
| Hearing and measuring it without Unreal | `Tools/soundscape` (`./build/soundscape --stats`, `--wav out.wav`) |
| The recordings, their authors and licences | `assets/sound_ambience.json`, cut by `tools/sounds/ambience.py`; `CREDITS.txt` |

## What the rules can ask

Read a few times a second from the ears' place (the camera, or what the overseer looks at): `canopy` (trees within 30 m),
`leaves` (trees and bushes within 10 m), `river`, `stillWater`, `marsh`, `sea` (open still water within 80 m), `rain`,
`afterRain` (falls to 0 over 4 minutes), `snow`, `wind`, `temperature`, `roofed`, `cave`, `people` (awake within 45 m),
`height` over the ground. A layer's loudness is its `gain`, times its share at this `hour`, times every factor in `by`
(0 at `from`, 1 at `to`, eased; the other way round when `from` is the larger).

`canopy` and `leaves` are scaled to what generated maps really have (`--stats` prints it).

## Layers (loops)

The biome's own bed is still there, as a layer. On top: cicadas by day and katydids by night (thicker forest, louder), frogs
from the marsh or the pond, wind in the trees or over open ground, rain on leaves, rain on the roof, the river, a lapping
shore, surf, a crowd. Rivers, frogs, shores and crowds are heard from where they are; the rest is all round.

**No loop to hear.** Each layer plays one *take* of a recording from a random point, and after 25 to 90 s crosses over 6 s
into another recording or another part of the same one. It also swells and sinks by itself on two slow waves that never line
up. A mono recording that is all round plays half a clip apart in the two ears, so it surrounds you instead of sitting in
the middle of your head.

**Silence after a shot.** A shot or blast within 60 m (less and less out to 600 m) silences insects, frogs and crowds at
once; after 12 s they start again over 45 s. Water, wind and rain carry on.

**Indoors** the layers outside go on, a wall's worth quieter and duller (2.5 walls' under the mountain).

## Calls (single sounds)

Frogs at the water, geckos in the dark, gibbons and howlers far off at dawn, drops off the leaves after rain, drips in
caves. Each has a gap (`every`, seconds), a distance and a height, and comes rarer where its rule is weaker. Never the same
recording twice running when a cue has more than one.

## sneed's earlier choices, kept

- **Birds** keep their own rule (`UpdateBirds`): dawn, dusk and before rain, on 3 days in 5, under 2% of the day.
- **Insect sounds** off (Sound settings) silences the insect layers too.
- **No ambience** on the title screen or while making the colony. **No music** in the game.
- The **Ambience** slider covers all of it. `Sound.Soundscape 0` goes back to the single bed.

## To change something

Loudness, hours, places and gaps are numbers in `Soundscape.json`; a new layer is a new entry there plus a `SoundCues` def and
recordings in `game/Content/Rim3D/Sounds/cues/<Cue>/`. A cue with no recordings is left out. Then run
`./build/soundscape --wav out.wav` and listen.
