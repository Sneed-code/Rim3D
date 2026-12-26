# Background birds

sneed, 2026-12-23: "try a free crow on fab ... only if its quick easy and good"; cheap, and universal rules. So: a few crows
round the camera, purely for show. Nothing of them is in the sim or in a save, and nobody can hunt them.

## Rules, the same for every kind (`Birds.h`, `Private/Birds.cpp`, tests `BirdsTests.cpp`)

- Up to `Birds.Max` (8) fly in from 140 m away, one every few seconds, and look for a perch 12 to 75 m from the camera: the
  top of a tree over 3 m, a wall top or a pitched roof. Half the time they pick one next to a bird that already sits.
- They sit 20 to 90 seconds, glance aside, then move on. In flight they flap and glide by turns, bank into turns, keep 3 m
  over tree tops and roofs, go round cliffs, and slow down to land.
- Noise sends the near ones up and away, nearest first: a shot (60 m, or the weapon's own `noiseRadius`), a blast (120 m), a
  falling tree (22 m). These are the animals' own numbers (`AnimalRules` `hearShot`, `scareRadius`). They stay away for half a
  minute or so.
- At night (19:00 to 6:00) and in a storm they stay on their perch. If its tree or roof goes, they fly.
- None on a map without plants (ships, space). While roofs are hidden (overseer view) they only use trees.

## Drawing (`UBirdSubsystem`)

No skeletons and no animation: `tools/animals/bird_prep.py` cuts a rigged model into 14 poses of one wingbeat and 3 of
sitting, 3,000 triangles each, and commandlet `BirdArt` imports them. Each pose is one instanced mesh; a flying bird moves from
pose to pose. No shadows, no collision, gone beyond 250 m. A sitting bird does no drawing work at all.

## Adding a kind

One entry in `assets/bird_art.json`: the file, one wingbeat's frames, a few sitting frames, its length, speed and share. The
model must have **one rig that both flies and stands with folded wings**; that is what most free birds lack.

Looked at on 2026-12-23:

| Bird | Result |
| --- | --- |
| Game ready crow (Charlie catling, Fab, free) | Used: flies, lands and stands in one clip |
| Crow in Protofactor's ANIMAL VARIETY PACK (Fab, free) | Only as an Unreal project file, so it can't be prepared in the cloud |
| Toucan | Only flies; the wings don't fold cleanly |
| Lovebird, mallard | Only stand, no usable wings |
