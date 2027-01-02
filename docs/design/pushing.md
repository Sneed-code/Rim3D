# Pushing: one rule for running into something

sneed, 2026-12-29: "you push through most things, limited with weight / size". Code: `Push.h/.cpp`, numbers: `Rules/PushRules.json` (all ours).
Used by dash, heroic leap, whirlwind and steel wind strike; meant for whatever charges or shoves next (shadowbolt is the first spell that does; use `PushSystem`, don't write another).

What comes has a weight, a speed and a `force` of the move's own (how much heavier it makes them). Momentum is shared between the two, as `ThrowSystem` does it.
**Somebody met** has a weight and poise. One of four comes out:

1. **Stands**: the one who came would keep under 0.3 of their speed. They are stopped and thrown back 0.45 m.
2. **Shoved**: gives ground on their feet, 0.22 m for each m/s of the knock, in the stagger clips' own steps (`carryClip` makes a clip go just so far); animals without such clips are simply moved.
3. **Down**: a knock of 7 m/s for ordinary poise (10); twice the poise takes twice the knock, poise worn down takes less.
4. **Through**: down, and the one who came keeps at least 0.42 of their speed: they go on.

**Something built** has hit points: 90 joules break one hit point's worth, and a big building holds more for every square it stands on. A wooden wall gives way to
a dash, a stone one doesn't and takes half of it as harm. Whoever flies is `ThrowSystem`'s from there on ([thrown-bodies.md](thrown-bodies.md)), loose things are
`FlungSystem`'s ([loose-things.md](loose-things.md)).
