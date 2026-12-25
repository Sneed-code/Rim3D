# Wings and tails at rest

sneed, 2026-12-24: wings get "a non-flight compressed version where they retract them fully" for sitting, sleeping and doors, and
open "gracefully, fluidly" for anything else. Tails (cats, wolves, foxes, lizards, all of them): "it just hangs off the side", "just rest
down". A little clipping with their OWN body while folded is fine where nobody sees it; into furniture, other people or anything
seen it is not.

## The rule

One rule for every winged body and one for every tailed one, now and later (`ColonySim/RestPose.h`). Neither knows a race, a clip
or a piece of furniture. Numbers: `data/defs/Rules/RestPose.json`. Cosmetic only: the sim never reads it.

**Wings** (`WingRest`) are in one of three states on the ground:

| State | When |
|---|---|
| Folded | standing, walking, working |
| Tight | a way narrower than 1.3 m ahead (a door, a gap), or somebody within 0.75 m |
| Packed | sitting, lying, riding, carried, down |

Packed, the feathers slide in under each other as far as the seat leaves room (`FlightPoser::packWing`), the arm comes down to shoulder height and
the whole lies flat; flatter against a chair's back, shorter (62%) and narrower in bed. Every part of the wing has a spring of its
own: closing, the hand folds first and the feathers slide in last; opening, the arm lifts first and the feathers fan out after it, a
little too far, and settle. About a second each way. Taking off before they are out mixes the packed wing into the flight (`over`).

**Tails** (`TailRest`) get a way to lie from the body's own bones and the seat's measured size, then are pushed out of the seat, the
floor, the owner's own legs and whoever is near, keep their length and never bend sharper than their thickness allows:

- chair: out over the side, down, and round on the floor beside the foot; with arms, between the thigh and the arm and over the front;
- stool: straight off the back, down, and round on the floor;
- bed, on a side: on the mattress behind, in a bow to the feet; on the front: down over one thigh; on the back: out to one side;
- ground: round to one side, as a cat sits.

It goes to the side with more room, else always the same side for the same person. It is held clear of the chair from the moment
somebody stands at one until they are a metre away, so it never swings through the backrest. No bone of it turns faster than 4
radians a second. The tip moves a little while its owner is awake.

Someone with a thick tail, or wings and a chair back, sits up to 9 cm further forward (`seatForward`).

**Squatting** (`WingRoom::squats`, egg-laying.md): packed, and the lower ends held out behind (`squatSwing`, 0.40 radians), so that no feather goes into the ground.

## In the game

- `PawnRest.cpp`: finds the seat (`FindRestSeat`), reads its shape once off its model (`SeatShape`: how high it is every 2.5 cm, so new
  chairs need no numbers), measures the tail's thickness off its skin (fur apart), looks round 8 times a second.
- `FMakeHumanTailNode::LayDown`: the tail's bones, over the usual swish. `FHarpyWingAnimProxy`: the wings' bones, shorter along
  themselves by `WingPose::drawn`.
- Nobody with wings or a tail sleeps on their back (`PickBedPose`).
- Sleepers on their side (`tools/makehuman/sleep_poses.py`, `on_side`): the upper leg and arm come down onto the bed. For everybody, not only these races.
- Smoke `rest`: a harpy, a lizard-kin and a panther-kin eat on three kinds of seat and go to bed.

## For another race

- Tail: seven bones `tail_01` to `tail_07` under the pelvis, `SetTailAmount` above 0.3. Nothing else.
- Wings: the 19 bones a side of `wingBoneName`. The packed form works on any `WingPose`; a wing of another shape needs its own folded and tight
  shapes in `foldedWing`, `WingRest` says when and how far.
