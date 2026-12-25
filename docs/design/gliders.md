# Gliders, parachutes and paratroopers

Asked for by sneed on 2026-12-23: "easy to do? gliders can be hotkeyed so i have a way to jump off high places and descend
rapidly - pawns can too and it should be in their ai". Built by thread rzdgv5. Sim: `Glide.h` (flying), `GlideWay.h` (colonists),
`Airdrop.h` (paratroopers). Unreal: `PawnGlider.cpp` (drawing), `UGliderSubsystem` (keys, sounds, settings).

## 1. sneed's rules

- A glider is **in the bag, not worn**, and is pulled out in mid-air (Palworld).
- **Hold Space in the air** with at least 2 m under the feet. It stays open until solid ground, a roof or water. Holding Space
  again folds it.
- Nobody under one dies of the fall. The simple one is early tech.
- 1.5 m ahead for 1 m down (simple), 4 for 1 (modern). All fall equally fast, so the modern one flies about 2.7 times faster.
- Wind and gusts push it; pawns turn into the wind to get where they want.
- Colonists use it by themselves to get home from high places, and never jump without one.
- Everything can be changed in the developer settings.

## 2. The kinds (`data/defs/Things/Gliders.json`)

| | ahead for 1 down | speed | needs | character |
|---|---|---|---|---|
| Patched glider | 1.5 | 4.5 m/s | nothing to learn; 30 fabric, 10 wood, by hand at a crafting spot | the same flight, two thirds as strong; sewn from scraps on crooked branches |
| Cloth glider | 1.5 | 4.5 m/s | Complex clothing; 40 fabric, 15 wood | simple, forgiving |
| Delta glider | 4 | 12 m/s | Modern gliders; fabric, composite, a component | stiff: hardly feels gusts, turns wide |
| Wing canopy | 4 | 12 m/s | Modern gliders; 90 fabric, steel | soft: turns tightly, feels every gust |
| Parachute | 0.35 | falls 1.5 times as fast | Modern gliders; 70 fabric, steel | goes where the wind goes; holds somebody knocked out |

**Against the real thing.** A hang glider goes 10 to 15 m ahead for 1 down and sinks 1 m/s, a paraglider 8 to 10; a round
parachute comes down at 5 to 6 m/s and hardly steers. Ours come down sooner so a glide stays a way down, not a way round the map.
`farther` and `sinkMps` make them real.

## 3. Flying (`GlideSystem`)

A wing without a motor flies through the *air*: its own speed ahead, its own sink, and the air moves over the ground.

- **Wind:** `Weather::windStrength` times 2.5 m/s, more higher up, less near the ground; gusts 45 m across come and go (from the
  seed, so a game replays the same); wind meeting a slope or a cliff rises and can carry a glider up.
- **Turning** banks it, 0.65 radians at most: a fast wing turns wider.
- **Lean:** sprint held dives (1.7 times the speed, 2.6 times the sink); S brakes.
- **Flare:** the last metres it slows down by itself and lands as a light landing.
- **Opening** takes 0.35 s and brakes a fall harder when the ground is near, so one pulled at 2 m still holds.
- **Damage:** a shot through the cloth costs it 6% of its health; a torn one sinks faster; one in shreds or burnt lets go.
- Hands are busy: no shooting, no carrying. Knocked out, one falls from a glider but not from a parachute.
- The bearer keeps clear of walls, trees and floating rocks when it steers itself.

## 4. Colonists

- Nobody with wings takes one: nothing goes on a winged back ([flight.md](flight.md)).
- Each takes a glider from a stockpile when there is one to spare, the best first.
- `GlideWay` is one of the ways over (`WayOver.h`, shared with wings and craft): from a floating top to anywhere below within its
  glide; off a cliff when that saves at least 6 s of walking. It checks the whole path for ground, roofs and rock first.
- Landing: it circles off spare height, brakes when close, dives when it has far to go.
- One that finds itself falling pulls it out after 0.4 s.
- It never goes up. Going up, being stranded and waiting belong to the floating rocks' work (`sky-rocks.md`).

## 5. Paratroopers (`AirdropSystem`)

A faction with a `paradrop` block can send a raid by air. Its own craft flies over at 100 to 140 m, never landing; they jump
0.6 to 0.8 s apart, drift with the wind (the craft flies upwind to allow for it), land spread out within about 130 m and
gather before they attack. Pirates, the Fray Compact and the Remnant use parachutes, the Concord wing canopies.
Chance 10 to 50% of their raids from 500 to 800 points up.

## 6. On screen

- The body hangs by its real motion capture hang (`Traversal/HangingIdle`), hands on the bar, and swings with the turns and gusts.
- **Cloth** (`GlideCloth.h`, on `cloth.md`'s solver; the fabrics `sail` and `parachute` are in `ClothRules.json`). `data/gliders/<Name>.json`
  has the points, how it is held, its fabric and its battens. A coarse sheet is really simulated and carries the fine one that is drawn.
  - The nearest three within 30 m are real cloth: they fill as they open, tear where they are shot and flap there, and when their bearer
    lands the poles close and the cloth gathers (1 s), or the canopy sinks to the ground (about 4 s) and is gathered up.
  - The nearest six within 60 m only ripple; the others have the still model. Setting `Gfx.Cloth` below 2: ripple only.
  - Cost: 1.2 to 1.9 ms each at 30 steps a second.
- The camera goes back to 2.1 times its distance. A line shows speed, height and wind.
- Sounds `Glide_Open`, `Glide_Air`, `Glide_Cloth`.
- **Settings:** F10 > Developer options > Gliders and parachutes: eleven sliders, and a button for each kind that puts you 100 m up
  with one in the bag. Kept in `Saved/GliderTuning.txt`. Paratroopers: the events window, "From the air".

## 7. Models

`tools/gliders/textures.py` (from CC0 scans), `model.py` (shapes, Unreal's files and the cloth's points), `look.py` (pictures).
`build/cloth --sail <Name> x.film` writes the game's own cloth opening, tearing and folding; `film.py` makes pictures of it, with
`--person` a dressed person on the bar (`person.py`, after `tools/mocap/pair/setup.sh`).
The bar runs along x at the origin, hands at x = 0.25 either side. No loops round the wrists: hands of every size would clip them.
In the game: `assets/codex_art.json`, step `codex-art`; raw files in the project files, `rzdgv5/glider_pack.zip`.
