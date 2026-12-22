# Imperial cruiser

sneed's picture of 2026-12-22 built as a ship that floats over Thalassa and can later leave for orbit and be fought through.
Style: `imperial-style.md`. Scripts: `tools/imperial/README.md`. **Nothing here has run in Unreal yet.**

## Size
181.6 m long, 59.2 m wide, 74.8 m tall with masts. Hangar mouths 13.6 x 5.7 m, fighter 12.5 m. The size came from the picture:
its camera was solved, then everything set by the windows, doors and rails. sneed looked at a longer one (about 350 m)
and decided to keep it as it is, because longer might look cartoonish.

## Outside
Built from repeated pieces (ribs, guns, windows, nozzles) placed by a list, so the game draws each piece many times cheaply.
Close detail (rivets, seams, hatches) comes from one shared detail sheet laid on each plate
by its own size, wear from a second shared sheet. Each piece is
exported with four detail levels (100, 45, 18, 6 %); the whole ship also exists as one model of 36,000, 9,000 and 2,600 triangles
for the skyline. All placed pieces up close are about 1.03 million triangles; frame rate not measured yet.

## Engine fire
Real gas simulation (`FireSim.h`, `Scene::Jet`), 64 frames that loop, drawn on crossed cards; the nozzle metal glows by its
distance from the throat. Used by the ship and the fighters. The Unreal texture and material are still to be written
(BlastArtCommandlet).

## Guns (sim: `ShipBattery` in `ColonySim/ShipGuns.h`)
38 guns of six kinds in `data/defs/ShipGuns`, their places in `data/defs/Ships`. Shell, warm-up, burst and cooldown are those of the
RimWorld gun named in `like`; `ours` lists the few numbers that are ours (range, turning speed, recoil). A gun turns and tilts at its own
speed, only shoots what it can reach, and never through its own hull. Same seed, same fight.

## Parts that break (sim, same class)
38 guns and 13 loose pieces (masts, domes, dishes, solar panels) have health. At half health they spark, at none they come off; a gun
that is off never fires again. Left out on purpose (sneed: only if cheap): holes in the hull, wrecked rooms, the ship crashing.
Falling and sparks are looks only: use the guard robots' part-loss code (branch tzogm3) and the spark shower of the blast effects.

## Inside
Rooms are separate pieces so that the game loads only the one you are near.
- **Hangar** 23 x 15 x 7 m, open to one side, crane, tie-downs, control windows, door to the corridor.
- **Corridor** 3 x 3.1 m, ribs every 2 m, lit grating, doors, shrines, pipes.
- **Bridge** same plan as the outside piece: ring of windows, desks, chart table, throne under the crown.
More rooms wait until sneed has seen these three.

## Still open
What the ship does in the game besides floating and shooting is sneed's to decide.
