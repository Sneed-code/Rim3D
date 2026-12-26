# Drool

sneed (2026-12-26): "is that actual drool or a permannt 3d thing ... its gotta be animated alive". So spittle is never part of a model. It is worked out
while the creature moves, by one rule for any creature with a mouth: `ColonySim/Drool.h` (plain C++, only looks; tests: DroolTests.cpp).

- **Beads** fill at the tips of teeth and under the chin. A full one lets itself down on a thread: slowly, then faster, thinner as it gets longer. It
  swings with the head, streams back in a run, never goes into the chin, breaks when it is too long, too thin or jerked, springs back above and falls below.
- **Between two teeth** a thread sticks when the jaw is nearly shut. Opening draws it out; shutting lets it sag; then it snaps.
- **Wetter**: at rest `rest` (0.5), after somebody 1: more threads, faster drips. A jaw torn open or snapped shut throws drops.
- **On the ground** a drop leaves a small damp spot (the blood's own `AddDamp`), at most one every 1.6 s for each creature.
- **Dead** or out of sight, all of it lets go and falls.

## Giving it to a creature

A `drool` block on its entry in `assets/animal_art.json`: `rest`, and `places`, each with its `bone`, `at` (from that bone's joint in the rest pose, metres at
the model's own size: ahead, to its left, up), `out` (out of the body there), `wet` (against the others; 0: only the lower end of a thread), `free` (how far down
nothing is in the way; under 1 a drop ends there, inside the mouth) and `with` (the tooth of the other jaw it sticks to). A dozen upper teeth, the lower teeth under them
and five places on the chin are plenty. For our own monsters `tools/monsters/slobber.py` finds them; for a scanned animal two canines and the lower lip by hand do.

## On screen

`AnimalActorDrool.cpp` says each frame where the mouth is, `UDroolSubsystem` does the rest: within 26 m, twelve mouths at most, one mesh for all, look `M_SpellDrool`
(art step `spell-art`). Without that material nothing drools. The film tool uses the very same code (`tools/monsters/drool.py`).
