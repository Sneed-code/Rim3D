# vkx5yl: three more monsters (2026-12-25)

On top of 1d5facab0. Built in the cloud, **no PR until the line is clear, never compiled in Unreal**.

- **The Porch Light** (jungle at night, from day 9): four metres tall, its head a lantern on a long neck. Knocks three times, runs at whoever comes to look, puts its light out to strike.
- **The Cradle** (behind Party Line raids of 800 points and up): six legs under a basket of ribs with bells on them. Lifts people in, shuts, and carries them off; killed or driven to drop them in time, they are free.
- **The Undertow** (water at night, from day 12): six long arms of many elbows and a crown of raised ones. Comes out of the sea and drags people under.
- What each does and its numbers: [monsters.md](../design/monsters.md) "The other three". Bodies, skeletons, movements and films all by rule: [monster-making.md](../design/monster-making.md).
- New for anyone: a monster that takes hold of people ([thrown-bodies.md](../design/thrown-bodies.md)), events for creatures that come by themselves ([haunts.md](../design/haunts.md)),
  a faction's `brings` may be a list, a `lamp` on a creature, sounds timed to a movement for any bone, `LegGait` rules `stretchMost` and `roomShare`.
- Sounds: 94 files, 24 cues, all from free recordings ([voices.md](../design/voices.md)), in Git.

Film with the game's sounds: project files `vkx5yl/three-monsters.mp4`.
**Before the PC test**: unpack `vkx5yl/monsters.tar.gz` (project files) into `Rim3D_Codex`, then art steps codex-models and animal-art (both exist already).
Smokes: animals, melee, gore, thrown bodies if there is one by then. No new smoke.
**Look at first in Unreal**: the Porch Light's lamp going out as it strikes and coming back; hands of all three on the ground at full speed and when they stop hard;
someone lifted into the Cradle (does the body lie in the ribs, not through them) and let go when it dies; the Undertow's raised arms not through one another.
Spawn them with the developer menu's "Spawn an event"; the Cradle with the event for the Party Line at 1000 points.
Known: someone already downed is hit, not picked up.
Cloud, 12-25: every test passes but "Terrain rules: every piece seated", which failed on the packed branch before this too. 72 Party Line raids at 1000 points: with the Cradle (cost 200)
85 % got what they came for and took 90 people, without it 79 % and 85.
