# Twisters and cyclones

sneed, 2026-12-26: a cyclone "with real cylconic wind forces" that damages buildings and breaks things apart, bigger or smaller, other wind,
an event and a spell. One system does all of it, from a 10 m twister to a storm that crosses the map.

## How it works

- **The wind is one formula** (`ColonySim/CycloneWind.h`): round a calm eye, hardest on the eye's wall (`core` metres out), drawn in
  near the ground, up in the wall, falling off as one over the distance (twister) or one over its root (cyclone), with gusts. The sim
  asks it for what breaks, Unreal for what bends, flies and is drawn, the cloud films too. Never add a second wind.
- **What breaks is reckoned, not simulated plank by plank** (`Cyclone.h`). Each second every wall, door, window and roof square near
  the storm is weighed: the wind's pressure on it (0.6 v², stagnation in front, suction behind and over a roof) against what it
  bears. Under that it isn't touched at all. Over it, it takes damage by how far over, and gives way.
  - A wall bears `wallBase + wallPerHitPoint x hit points^1.5`, less when damaged. No roof square left round it: only `openTop` of that.
  - A roof square bears a share of what the nearest wall does. Wind that got in through a hole pushes it from below as well.
  - So roofs go first, then wooden walls, then the rest in turn as the holes grow. Behind a standing house it is calmer.
- Trees over their wind (thicker ones stand more) snap and fall with the wind. Crops are flattened.
- Loose items slide and are picked up (at most `flying` at once), and hurt whoever they hit.
- **People and animals** in the open: from 36 km/h walking against it gets slow (down to a third of the pace), with it a little faster (`moveFactor`,
  the player too). From 100 km/h they stagger, from about 160 km/h (70 kg; heavier ones later, lying down helps) they are lifted and thrown by the ordinary
  thrown-body rule. What breaks off a house strikes who stands downwind (`boards`). Lying down, a wall to windward or a roof helps.
  Nobody under a roof is.
- At most `breaks` walls and `roofs` roof squares give way at once, so a big town is stretched over seconds, not one frame.

What it comes to (8 x 8 m house, the wall passing over it at 4 m/s):

| Hardest wind | Wood | Granite |
|---|---|---|
| 95 km/h | nothing | nothing |
| 180 km/h | most of the roof, a wall or two | much of the roof |
| 225 km/h | roof and most walls | roof; walls stand |
| 270 km/h | gone | roof and about half the walls |

## Where it comes from

- **Events** `Twister` and `Cyclone` (`Incidents.json`). A twister warns half an hour ahead, a cyclone three game hours. The storm starts off the
  map and crosses it. While it is near, colonists outdoors go under the nearest roof. A cyclone brings its rain.
- **Developer options > Spawn an event > Twister or Cyclone**: small, usual or great, from which side, or through where you look. Below it,
  "make your own, now": sliders for size, wind and travel. Every storm that is on has its own three sliders and "Let it die down".
- **Spell** `Twister` (`Abilities.json`, action bar slot 15, key /): 40 mana, 18 s, up to 40 m off. The ground shows the way it will go.
  It spares its caster and nothing else.
- In code: `CycloneCommand` (`Make`, `Change`, `End`). Saved, replayed, part of the state hash.

## The look

`CycloneLook.ush` in the material `M_Cyclone` (art step `cyclone-art`): the funnel, the dirt at its foot and the rain wall are thickness in the
air that is marched through in 3D, wound round by the same wind. No cards. `Cyclone.Steps` sets how finely.

`UCycloneSubsystem` draws it, throws boards, sheets and stones where the sim says something broke (`CycloneDebris.h`: flat boxes the
wind pushes on every face of), scatters twigs, plays the roar and shakes the ground near by. At most `Cyclone.Pieces` (400) at once; they lie 25 s.
Plants, smoke and cloth bend by `UWindSubsystem`; loose things on the ground by `LooseWorld::gale`.

Previews without the game: `tools/cyclone` (`film_sim.cpp` runs the game's own sim, `film.py` draws house and boards, `look.cpp` + `comp.py` the storm over it).

## Numbers

All in `data/defs/Rules/CycloneRules.json`, all ours: RimWorld's tornado only grinds what it passes over.

Tests: `CycloneTests.cpp`, `LooseTests.cpp` (gale). In the game: smoke `cyclone`.
