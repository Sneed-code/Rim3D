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
by its own size, wear from a second shared sheet. The pieces are Nanite meshes, which thin themselves out;
beyond 3 km the whole ship is one model of 36,000, 9,000 and 2,600 triangles. All placed pieces up close are about 1.03 million triangles; frame rate not measured yet.

## Engine fire
Real gas simulation (`FireSim.h`, `Scene::Jet`), 64 frames that loop, on one card a nozzle that turns to the camera; the
nozzle metal glows by its distance from the throat. Used by the ship and the fighters (`M_ImperialJet`, `IS_JetCard`).

## Guns (sim: `ShipBattery` in `ColonySim/ShipGuns.h`)
38 guns of six kinds in `data/defs/ShipGuns`, their places in `data/defs/Ships`. Shell, warm-up, burst and cooldown are those of the
RimWorld gun named in `like`; `ours` lists the few numbers that are ours (range, turning speed, recoil). A gun turns and tilts at its own
speed, only shoots what it can reach, and never through its own hull. Same seed, same fight.

## Parts that break (sim, same class)
38 guns and 13 loose pieces (masts, domes, dishes, solar panels) have health. At half health they spark, at none they come off; a gun
that is off never fires again. Left out on purpose (sneed: only if cheap): holes in the hull, wrecked rooms, the ship crashing.
Falling and sparks are looks only: a broken part drops as its own model, tumbling, until it meets the ground.

## In the game
`UImperialShipSubsystem` draws the ship from `data/ships/imperial_cruiser.json` and plays what `ShipBattery` decides: `Show`, `MoveTo`
(hovering, later the climb to orbit), `SetEnginePower`, `StartDrill` (two fighters circle and shoot back, only to give the guns
something to do), `Repair`, `ShowRoom`. Debug scene "Imperial ship" and smoke test `imperial` show all of it.
Not placed over Thalassa yet: the city view (`UDistrictSubsystem`, branch dhl24z) is not merged; there one call of `Show` is enough.

## Inside
Rooms are separate pieces so that the game loads only the one you are near.
- **Hangar** 23 x 15 x 7 m, open to one side, crane, tie-downs, control windows, door to the corridor.
- **Corridor** 3 x 3.1 m, ribs every 2 m, lit grating, doors, shrines, pipes.
- **Bridge** same plan as the outside piece: ring of windows, twelve desks with crew seats, chart table with a world drawn in light,
  racks at the back, and the **command cradle** in the middle: a jointed spine out of the deck that carries a reclining shell, control
  arms, and behind the head the mind link, an open ring with probes (sneed 2026-12-22: no goofy throne, no crowns).
  About 0.6 million triangles, a Nanite mesh.
- Furniture is in `tools/imperial/furniture.py`; what the screens show is one sheet by `make_screens.py`.
- **Engine room** 17 x 15 x 7.6 m: burning gas in four magnet rings, feeds to the four engines, gallery and stairs, racks and desks.
- **Crew quarters** 7 x 11 x 3.1 m: eight double berths with curtains and screens, lockers, table, wash place.
- **Mess** 9.6 x 11 x 3.3 m: three long tables, nutrient paste machines, serving counter, open side to the sky, the star.
- **Armoury** 7.4 x 10 x 3.3 m: six gun racks, mending bench, cage with five stands (`SUITS` in `decks.py`) for the guards' own suits,
  which are not part of the room's model.
- These four are in `decks.py`, 70 to 190 thousand triangles each; walls, floors and doors of all rooms are in `roomkit.py`.

## Still open
What the ship does in the game besides floating and shooting is sneed's to decide.
