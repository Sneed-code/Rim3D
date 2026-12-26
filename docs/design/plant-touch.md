# Plants give way

One rule for every plant, done in the plants' own materials, so it costs nothing per plant on the processor.

- **Parted.** Leaves within reach of a person, animal or vehicle are pushed out round it and spring back behind. Short plants
  move whole; past about 1.3 to 2.6 m only the branches do, up to the body's height. A lying body presses them down lower.
- **Blasts** whip every plant within `6 + 3.5 x radius` metres away, and back, dying out.
- **Trees shudder** at each blow of the axe (on the beat of its sound), a little when picked or shot.

`colony::PlantTouch` keeps 16 touches: the 13 bodies nearest the camera and room for blasts and blows, all eased in and out.
`UGroundTouchSubsystem` writes them into `MPC_Wind` (`TouchN`, `TouchA0..15`, `TouchB0..15`); `FolTouchCode` in the
`FoliageMaterials` commandlet does the bending (skipped when there are none). **Needs the art step `foliage-materials` again**
(then `plant-art` and `wet-look`, which come after it); without it the log says so and plants stand as before.
Console `GroundTouch.Plants`, `GroundTouch.Metres` 30.
