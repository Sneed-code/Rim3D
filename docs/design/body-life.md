# People look alive

One rule for everybody near the camera, laid over whatever clip plays. Cosmetic: no sim state, own random numbers.

- **Looks.** The head (15% chest, 35% neck, 50% head) turns to the strongest of: the player's own view (their body), a bang, an
  enemy close by, whom it talks with (glancing away a quarter of the time), what it suspects, a body, whoever stands and watches them, a
  passer-by (once, then not for 25 s), those around them ([looks-between-people.md](looks-between-people.md), faces too), or just a glance round. At most 55 degrees (42, and gently, for anything but a fright); what is behind is let go. It follows by a spring, so it never jumps.
- **Bangs.** Shots, blasts and falling buildings within reach: heads turn, the unarmed duck (fighters a third as much, the
  player's body not at all). Each bang takes 45% of the jump out of the next; it comes back over 14 s.
- **Breath.** Sprinting winds them in about 9 s: chest and shoulders heave, and standing spent they stoop. Back in about 17 s.
- **Leaning.** Into a climb, back on a descent, into a strong wind, forward under a heavy load; the eyes stay level (the neck
  takes 70% back). Aiming keeps 35% of it. In the cold they hunch and shiver.
- **Animals' kin** also pant when spent or hot, lick their lips and groom a free hand ([kin.md](kin.md), Tongue).
- **Somebody on the back** (`braced`): the back holds still as one piece. No load lean (the carry has its own), no breath,
  shiver or look in the chest; slope and wind lean from the lowest joint, the look is the neck's and the head's.
- Off while limp, lying, rolling, jumping, climbing, swimming, or in a whole-body clip.

Numbers `data/defs/Rules/BodyLife.json`. Rules `colony::BodyLife` (tests `LivelyTests.cpp`), fed by `UBodyLifeSubsystem`, put on
the bones by `FSimPawnLifeNode`, the graph's root above the hit layer. Console `BodyLife.Enable`, `.Metres` 45, `.Max` 80.
The eyes jump there first and the head follows: [eyes.md](eyes.md).
