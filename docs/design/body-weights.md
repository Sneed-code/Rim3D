# Body weights

sneed 2026-12-07: "add weight to every thing (mechs pawns etc) be realistic with weights and these are important the
physics will use these! so it affects how corpses react ... when I say ragdoll I don't mean weightless ... just don't
interfere with motion we have due to weight, this is primarily for ragdoll mechanics and stuff like explosions, corpses".

## The number

Every race def has `race.massKg`, its real weight (ours; RimWorld has none for bodies): a person 70 kg, a scyther or
lancer of steel 240, a pikeman 260, a militor 110, a scorcher 170, a hunter drone 18, a termite 650, a tunneler 1.9 t, a
centipede 2.4 t, the seraph 320; animals as their species weigh (a hare 3 kg, a muffalo 750, an elephant 5 t, a T-rex
8 t); the giant insects by their size (a megaspider 160, a tunnel wyrm 950). `colony::bodyMassKg(def, scale)`
(`ColonySim/BodyMass.h`) reads it, times the drawn size cubed (a person drawn 10% taller weighs a third more). Anything
that needs a body's weight (ragdolls, blasts, carrying) reads that one function. A race without one falls back to its
`stats.mass`, else 60 kg per unit of body size; the test `BodyMassTests` makes every race have its own.

Walking, running and every animation are untouched: the weight is for limp bodies and what pushes them.

## Ragdolls

- A pawn going limp (`ASimPawnActor::StartRagdoll`) has its physics asset's parts weighed so the whole body is
  `bodyMassKg` (each part keeps its share, from its volume). A machine's wreck (`ASimAnimalActor::StartWreckRagdoll`) the
  same. Bodies landing on each other, gibs and wrecks knock each other as heavy as they are.
- Every push a ragdoll gets was a velocity change tuned on people; now it is a push sized for a 70 kg person shared out by
  the body's weight (`GetPushShare`, 70 / kg, 0.05 to 3): the death throw, a shot or blow on a corpse, a blast. A 2.4 t
  centipede wreck barely rocks where a corpse is thrown, a hare flies. Wrecks: sized for a 240 kg machine.

## Heavy thrown weapons

A projectile with `projectile.massKg` (the pila: 4 kg, its own weight) carries momentum, its weight times its speed
(4 kg at 18 m/s = 72 kg m/s). On a person that is about 1 m/s: a full flinch from 0.8 m/s, a stagger from 0.6 whatever the
sim decided; on a corpse every part takes that velocity on top of the usual push; a machine is jolted by it against its
own weight (a scyther about 0.3 m/s).

## Wrecks are solid all over

sneed 2026-12-07: "I can still walk inside mech corpses (with no collision)". A dead machine was solid only within its
standing body radius, but it lies stretched out over far more. `race.wreckRadiusM` (ours) is how far round its middle a
wreck is in the way: scyther 0.85 m, centipede 1.6, tunneler 1.8. The player's walk (`BodyMotionSystem::bodiesClear`) and
everyone else's steering (`MovementSystem`, as round tree trunks) keep out of it; X picks a wreck up from its edge
(`PawnCarrier` reach + its wreck radius).
