# Things answer blows

Tipping over is the sim's (`solids.md`). This is what a thing does when it is **not** tipped, by one rule and its weight:

- **Stands** (whatever could be tipped over): rocks up on its edge and rattles still, 6 degrees at most, under 2 s.
- **Hangs** (`building.hangsFromCeiling`): swings from its hook for a while.
- **Loose** items: hop and tumble in a blast, and drop to their place out of a mined rock, a broken plant, a wreck or a dying hand.

All end exactly where they stood; the sim's place never changes. Walls, doors, turrets, bridges, cables, wall-mounted things and
those with moving parts stand firm. `colony::ThingJolt` is the motion; `UThingJoltSubsystem` hears the hits and blasts and moves the
instances `UBuildingSubsystem::FindDrawn` names, knowing each by where it last put it, since the instances change places as
chunks are redrawn. Lamps' light does not swing with them.

It also puts exhaust on running generators that burn fuel. Console `ThingJolt.Enable`, `.Metres` 45, `.Max` 64, `.Exhaust`.
