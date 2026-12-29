# Golems, and bodies that come apart in lumps

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster."
Nine monsters that are not of flesh, each in three looks. Same family: [gargoyles.md](gargoyles.md), [old-growth.md](old-growth.md), [elementals.md](elementals.md).
Numbers and texts: `data/defs/Things/MonstersStone.json`, when they come: [haunts.md](haunts.md). All are ours; no door, no building (sneed 2026-12-26).

| Golem | Made of | Looks | Blows | Weak to | How it comes apart |
|---|---|---|---|---|---|
| **the Tor**, 3.0 m, 1.9 t | a hill's loose rocks, held together by nothing you can see | field stone with moss, basalt columns, red sandstone | boulder fist, back of the hand, both fists down | hammers, shells | lets go from the top down and is a heap |
| **the Firebox**, 2.8 m, 1.45 t | a riveted boiler with legs, fire behind the grate | furnace, copper still, sea wreck | ram arm, rail spear, both arms | electricity | strikes the ground whole, then its limbs come off at the joints |
| **the Hogshead**, 3.0 m, 420 kg | casks, hoops, rope and shipyard oak | wine cask, tarred hulk, half burnt | cask fist, claw, its own head as a ram | fire | bursts: staves fly, hoops roll |
| **the Slip**, 2.4 m, 900 kg | wet river clay with straw and handprints in it | river clay, terracotta, kaolin | long fist, long arm, both; **its arms stretch as they strike** | blades, frost | slumps in slow heavy lumps |

A look keeps the order above. `race.coats: 3` gives each its look for life; a look is a model of its own
(`<Name><Look>`, `variants` in `assets/animal_art.json`), so it may have its own shape.

## Coming apart

Only the dead come apart (sneed's rule). What a body is made of (`race.madeOf`, `carry.madeOf` in `tools/monsters/rigs.json`) picks one line of one table:
`bodyshards::Falls` in `game/Source/Rim3D/BodyShards.h` (plain C++, tested without Unreal in `BodyShardsTests.cpp`).

| madeOf | When | In what |
|---|---|---|
| stone | it lets go as it dies, from the top down | lumps of rock |
| statue | falls stiff as it stood, breaks where it **strikes the ground** | big pieces, wings first |
| iron | strikes the ground, then | whole limbs and plates |
| cask | bursts at once | staves |
| clay | sags for a moment, then slides apart from the bottom up | soft lumps, slow |
| slag | the fire goes out and the crust drops | clinker |
| ice, glass | shatter within a few frames | long shards; many small ones |
| wood, china | the older way ([monsters.md](monsters.md) "China and wood") | |

- The lumps are cut out of the body's **own skin as it is posed that moment**: same picture outside, closed with a craggy broken face inside. Nothing is swapped for a stand-in.
- They fall by the one rule for loose things (`LooseRules.json`), weigh what they weigh, and stay.
- One piece never flies on its own out of a heap: speeds are per stuff (`Slow`, `Fast`, `Up`), and what is blown open by a shell goes at once.
- Another body that should break this way needs one word in its data. Another way of breaking is one line in the table.
- `python3 tools/monsters/breakup.py` runs the same rule in the cloud and draws it frame by frame.

## Making them

`tools/monsters`: shapes `stone_golem.py`, `iron_golem.py`, `wood_golem.py`, `clay_golem.py`, `gargoyle.py`, `old_growth.py`, `elementals.py`, their detail `more_j1..4.py`, paints `stuff.py` and
`paint_j1..4.py` (shapes and paints finished by Astra, checked and partly repainted), movements `acts_golem.py` and `acts_wing.py`. `LOOK=<look>` picks a look for the shape and the bake.
Weight is in the timing: the big ones hit in 0.3 s and take twice that to get the arm back.
