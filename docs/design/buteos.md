# Buteos

sneed, 2026-12-24: "same as harpy but normal feet, normal ears etc". So a woman pawn with the harpy's feathered wings and nothing else:
her own feet, ears, face and clothes. Everything about the wings is [harpies.md](harpies.md); everything about the flight is
[flight.md](flight.md).

- **Women only**, like the harpies (`womenOnly` on the lineage).
- **Gene `ButeosBody`**: `visual.wings: "Feathers"` puts the wings on; its `flight` block is the harpy's without `talons`.
- **No talons, no grabs.** `FlightSpec::talons` is true only when a gene's `flight` has a `talons` block. Without it `dive()` takes only
  weapon passes, and the fighter AI strikes with its weapon, drops stones, circles and shoots, or lands to fight.
- **Carries people off in both arms** ([flight.md](flight.md) "In its arms"), 10 kg less than a harpy's talons hold.
- **Good at** aiming (10% better); **bad at** working in the dark (10% slower) and taking blows (10% fewer hit points: hollow bones).
- **Nothing on her back** ([flight.md](flight.md) "Nothing on the back"). Voices are human (`"voice": "Baseline"`).
- **Her feet land like a person's** ([serpentrix.md](serpentrix.md) "Landing").
- **Looks**: `HarpyArt.h` marks each slider and colour with the part it belongs to (`EHarpyPart`), so the creator shows a Buteos no leg,
  talon or ear settings. Colourings are buzzards' (`ButeosRandomLook`): brown, rusty tail, dark, pale; most have feathers like their hair
  instead (`harpies.md`, "Feathers and hair").
- **Their people** is the Weather Office, on mountain islands in the air ([sky-towns.md](sky-towns.md)).

## Wounds

By the rules of every race ([body-health.md](body-health.md), Grown parts): nothing of its own. Hurt feathered wings show gaps and broken feathers until they mend, and a lost one ends
flying for good ([flight.md](flight.md), "A hurt wing").
