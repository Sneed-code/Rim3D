# The Gutterfiend

A gargoyle off some roof, in limestone, basalt or marble: 1.9 m, 240 kg, wings 4 m across. One to three of them.

- **A statue** until somebody comes within 6.5 m (`race.ambush`, "open"): it stands in the grass overnight with a letter that only says there is a statue nobody ordered.
- **On foot**: 8.5 m a second on all but its hands, claws in 0.18 s, teeth, both wings at once. It **leaps** up to 7.5 m (`pounce`, its Charge clip).
- **In the air it really flies**: a `flight` block on its def, so the sim does all of it as for the harpies ([flight.md](flight.md)): up when its prey is over 5 m off, round behind
  them, down claws first, away again, and down on the ground when its breath is gone. It carries nobody off and drops nothing. A wing shot to pieces keeps it down.
- **Killed in the air** it falls as the stone it is, and breaks where it lands ([golems.md](golems.md) "Coming apart", `statue`).
- Hammers hurt it most, blades least.

Drawing: `ASimAnimalActor::PlaceFlying` and `PoseFlying`. Any creature with a `flight` block and a `Fly` clip gets it: `Glide`, `Hover` and `Dive` are used if they are there. It leans into turns about its middle.
The dive's clip is paced by the sim's steps to the blow, so its end (wings open, feet and claws ahead) is the blow.
