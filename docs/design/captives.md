# Captives: cuffs, irons, collars, ropes and shackles

What holds people, how they move in it and when (sneed 2027-01-02). RimWorld draws none of this, so every number here is ours.

Restraints are for **anybody who is held**: prisoners, arrested colonists, caught raiders, captives in enemy bases and people for sale. They
say nothing about clothes: they fit over whatever somebody wears, or nothing, and never change it. Adults only, as every pawn is, and `CaptiveSystem::find` leaves out anybody younger than `kAdultAge` besides. Nothing
here touches romance, and a colony's own slaves wear no irons: they go about their work.

## Who is held, and in what
`CaptiveSystem` (`Captives.h`) works it out every step from what the sim knows already. Nothing of it is saved.

| Who | Holds | What they do with nothing to do |
|---|---|---|
| Prisoners of the colony, arrested colonists | cuffed before the belly, leg irons | stand restless, sit down, shuffle |
| The same in wall shackles or a frame | each wrist and ankle on its own ring | hang tired, shift their weight, lift the head, pull at the chains |
| For sale, with a slave caravan | cuffs, leg irons, collar; chained neck to neck while it walks | shuffle in line, now and then one stumbles to the knees |
| For sale, at a market's stall | the same without the line, every second one's hands behind the back | stand, sit, kneel |
| Held in an enemy's base | tied with rope, hands behind; about one in three hogtied | kneel, sit; lie, and struggle at times |
| Carried off or carried to a cell | tied with rope | over the shoulder, limp |
| Let go | nothing | rub their wrists for four seconds |

Numbers: `data/defs/Rules/CaptiveRules.json`. Which clip: `when` "captive ..." in the `Motions` defs. The clips: `mocap-clips.md`.

In real cold the game gives people for sale something warm (`Sim::dressForCold`), as it does everybody it brings in, or they would freeze at the stall.

## The line
The first one walks where the caravan goes. Each of the others is drawn along behind the one before, as a trailer is, 1.12 m apart. The whole
visit goes no faster than the shortest pair of irons in the line lets it. When somebody stumbles, all wait. One who is down is left off the
chain and the next takes their place; one who is further off than 2.5 m walks by themselves until they are near again.

## Shackles as furniture
`WallShackles` (needs a wall) and `ShackleFrame` (stands anywhere), both `building.shackles`. A prisoner in the same room with nothing better
to do hangs in them for up to 4 hours, then rests from them for one. They still eat, sleep and are tended as usual. `building.hangM` is where
they hang, `building.rings` where the rings are. Both are broken, burnt and taken down like any other furniture.

## One rule for every body
`Bound.h`. The clip says where hands and feet would like to be, and the rule pulls them to where their chain lets them be: no further apart than
the chain is long, never in the belly or the back, on any size and build. So nobody needs a clip of their own for being hit, falling, kneeling or
getting up in irons. Chain lengths grow with the body.

- **In and out**: the rule has a weight that eases in and out over a third of a second. Somebody let go keeps the old hold until the weight is
  nothing, and one hold changes into another by way of none. No body jumps (the no-pop rule).
- **Hit, downed, killed, carried**: a limp body's wrists, ankles and, hogtied, the two together are tied by the physics
  (`URestraintSubsystem::Tie`), no further apart than the chain.
- **Cuffs** (`URestraintSubsystem`): one model of each. How thick the limb is where a cuff goes is read once for each body and outfit, skin and
  cloth. Over a fitting sleeve it goes round the sleeve, under a wide one the cloth hangs over it. A limb that is gone has no cuff.
- **Chains** hang and swing (`WireRope`) within 30 m, further off they only hang. A cuff that is taken off falls and lies there for a while.

`Captives.Draw 0` switches the drawing off.

## The models
`tools/captives/props.py`: cuff, leg iron, collar, two sizes of link, rope and its wrap, the wall shackles and the frame, in scanned iron, oak and
cord. They become game meshes by the art steps `captives-models` and `captives-art`.
`tools/captives/film.py` shows motions on men and women with the same rule (previews are always dressed).

## Checks
`Tests/CaptivesTests.cpp`, smoke `captives` (records only), `tools/clipping/check.py` and `tools/mocap/shoulder_check.py` on all 15 clips.
