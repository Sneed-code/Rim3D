# What stands along Thalassa's streets

Asked by sneed 2026-12-27: Astra's street pieces (24) and street furniture (23) go into the city by its street rules, in the place of weaker old ones. Code: `CityDistrictFurniture.cpp`,
last of all on what the other rules have built. Data: `"better"` and `"furniture"` in `data/city/districts.json`. Models: `tools/citygen/district/street_set.py` (names start with `RD_`).

## Better pieces for old ones: `"better"`

One row: every `old` piece, wherever any rule put it, becomes `by`. `above` picks those on raised roads, `each` is the length of one where the old one was a wall stretched to any length,
`with` hangs something on some of them (a telephone on a pole, a guard round a tree). A better model later is one row here, not a change in each rule. All of these are lighter to draw than what they replace,
or Nanite.

## Where streets meet

- A crossing is every place two streets come together; what lies within 26 m is one crossing, or lights next to each other would say different things.
- The second widest street there is 11 m or more: traffic lights at every arm, over the road where the arm is 14 m wide, on a post otherwise or under a raised road. One direction is green, the other red.
- Narrower: who comes out of the lesser street has a stop sign (onto 12 m or more) or a give way sign.
- One street name at a corner. They drive on the right: a sign stands on the right of those it is for and looks at them. A mast looks along its own +X, everything else along its own -Y.

## The rest

- **Boulevards** between districts: double lamps down the middle every 30 m, counted from the tile's middle, so both maps agree; each lamp stands 5 cm to the side of the line and belongs to one map only.
  The kerbs there have low lamps for walkers. Every 240 m a sign over the lanes, every 170 m a speed sign. Causeways keep their lamps along the walls.
- **Market lanes**: posts across both ends, a no entry sign.
- **Roadworks**: at most three a district. Cones lead out, barriers close both ends, and no car stands or drives there.
- **Yards** with `"barrier": true` in `"grounds"` have a raised arm at each side of the gate.
- **Kerbs and walls**: the rows of `"furniture"`, in order of rank, `in` or `notIn` some districts. Rich districts get no bins at the walls and no rubbish. A thing is only put where its own measured box is
  free of everything that stands there, before no gate and on no other street.

## Traps

- `Packer::streets()` is a street with its pavements: a corner is on two of them, so posts at corners ask for the asphalt itself (`onRoad`).
- The boxes come from `district_pieces.json` through `planLinks`; pieces borrowed from the older kits have none and count as 1.2 m wide.
- Two rules put vehicles on a street, those that drive and those that wait at the kerb. `furnTraffic` takes away who drives where somebody waits (one lorry in six at the docks stood in another).
