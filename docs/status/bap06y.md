# Telekinesis and the ability bar (branch bap06y, 2026-12-24)

On top of mks6fz-more, with 8bzruw (loose things) merged in. How it works: [abilities.md](../design/abilities.md).

- Done: the sim (psy, cooldowns, hold, throw, things in the air, one law for blows), key 0, bar at the foot of the screen (the
  talent moves moved onto it), aim display, outlines, bent air, grit, arm, sounds, developer tick boxes, smoke test `mind`.
- Tests: the whole sim suite (3,277), the one-file check, uecheck and the data checks pass. Film (cloud preview with separate
  physics, not the game): project files `bap06y/telekinesis.mp4`, its scripts in `bap06y/film-kit`.
- Sounds in the game: strain, break loose (`Mind_Loose`), hum while held, throw, hold breaking, and blows by weight, force and both
  materials (`USoundSubsystem::PlayBlow`). To check by ear: the balance of the two voices of a blow. The film has the older mix.
- Never compiled or seen in Unreal. Look at first: that the bent air has no visible edge; the outline's thickness at 4K; the
  hand (does the palm face the weight on both rigs); a held person's limbs (float, not jitter); that a thing which comes to
  rest doesn't jump; the bar not covering the gun box.
- On the PC: art step `mind-art` once (a minute). Smokes: `mind`, `profile`; `riding` because thrown people share the code.
- New save sections (abilities, things in the air); older saves load without them.
- Next: which talent or story piece teaches it; a filmed motion for the caster; more abilities.
