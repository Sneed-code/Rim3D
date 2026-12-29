# Nine monsters of stone, iron, wood, clay, fire, ice and glass (2026-12-27)

sneed (2026-12-27): "id like to see variations of fantasy world monsters ... quality fluid movements physisc etc. and dismemberment on death as a thing too like other monster."

- **Golems**: the Tor (rock), the Firebox (iron), the Hogshead (casks), the Slip (wet clay): [golems.md](../design/golems.md). **The Gutterfiend**, a gargoyle that waits as a statue and really flies:
  [gargoyles.md](../design/gargoyles.md). **The Old Growth**, a walking oak: [old-growth.md](../design/old-growth.md). **Fire, ice and lightning**: the Slagheart, the Calving, the Fulgurite: [elementals.md](../design/elementals.md).
- Three looks each, with a shape of their own: 27 models. Movements, 86 sound cues, incidents, hitboxes, texts.
- **Dead ones come apart in lumps cut from their own skin**, eight ways by one table (`BodyShards.h`). Any other body can use it.
- **Animals and monsters with wings fly**: a `flight` block and a `Fly` clip is all it takes (`ASimAnimalActor::PlaceFlying`).

- **Live fire, lightning and light on a body**: the `live` and `lamp` blocks of `assets/animal_art.json` ([elementals.md](../design/elementals.md)). The Slagheart also climbs out of void rifts.
- Models: nine packs in the project files, `oci0ou/<Monster>.tar.gz`, listed in `assets/pc_files.txt`. Then the art steps for codex models, animal art and sounds.

**Never compiled or seen in Unreal yet**; `uecheck.py` and `simcheck.py` are clean. To look at there first: the frame rate when ice or glass shatters, fire on a moving body, how lightning looks by day, sounds.
Online tests (2026-12-27): all the monsters' own pass; `PresetBuildingsTests` (hospital and hangar, from the branch under this one) fail. No PR: it goes in a pack when the coordinator says so.
The blossoming oak's petals are open sheets; `check_edges.py` calls them a tear (15 right angles), which they are not.

## 2026-12-28: natural movement, quiet falling apart, no clones

sneed: "movements seem rigid robotic, needs natural full body fluid motions", "gargoyles no fluid at all flying", "chunks vibrates wierdly", "proc gen too to make them not all look like clones", and anything that flies has relaxed feet and lands properly.

- **Movement** is recorded from people and carried onto each body (`tools/monsters/recorded.py`, `rigs.json` "moves"); in the game those walks keep their own steps (`"steps": "own"`). The Slagheart has no legs: only its blows are recorded.
- **The Gutterfiend** flies in strokes of different strength, feet hanging, and takes off and lands on its clips `TakeOff` and `Land`, timed to the sim (`PoseFlying`, `LandingAt`).
- **Lumps** no longer shiver: heaps tire, ease apart and sleep (`Loose.cpp`, `LooseRules.json`: 80 bodies fully solved, 120 awake). One rule for every loose thing in the game.
- **No two alike**: size, build, colour, glow and four kinds of marks from each one's id ([monster-making.md](../design/monster-making.md) "No two alike"). Works for trolls and the dead too, once their mark sheets are packed.
- PC: the nine packs again (new movement in all of them) and `oci0ou/Marks.tar.gz` (unpack to `assets/raw/`), then codex-models, animal-art and the new step `monster-marks`.
- This branch now holds dqobqy and h89diy.

**Still never compiled or seen in Unreal.** Look there at: feet on slopes with recorded steps, the moment of touching down, how strong the marks are and what the overlay costs, the frame rate when a golem falls apart with others near.
