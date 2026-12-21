# Job SR_5: services and signs on the walls (9 pieces)

Uses `SR_Library.blend` (copied into this folder). Up to 2 new materials (AC plastic/metal, sign paint). All
attachments (origin on the wall face, y 0 = face).
- `SR_AC_A`, `SR_AC_B`: split AC outdoor units on wall brackets (A 0.8 x 0.3 x 0.55 m, B 0.7 m older yellowed unit
  with a rusted case), fan grille with the fan `<Piece>_Fan` (spins about local Y), refrigerant pipes in lagging
  going into the wall, a condensate drip pipe and a drip stain down the wall (decal card). Origin at the bracket
  centre on the wall, z 0 = bracket bottom.
- `SR_AC_Window`: a through-the-wall box AC that sits in the lower part of a 0.75 m window opening (origin at the
  opening's bottom centre), timber packing round it, a towel stuffed in the gap.
- `SR_Blade_A`, `SR_Blade_B`: projecting blade signs on brackets out 0.9 m from the wall, double-sided panels with a
  blank sign area (decal UV1 0..1 per face): A painted steel box sign with a thin frame (lit: `_Emissive` mask on the
  sign face), B old enamel-look plate on a scroll bracket, rust round the bolts. Origin at the bracket's wall plate,
  z 0 = bottom of the plate.
- `SR_CableRun`: 1 m horizontal bundle of 6-12 black and grey cables clipped along a wall (sags between clips,
  one cable looped), ends at x +-0.5 meet the next cell. Origin at the bundle centre on the wall.
- `SR_CableDrop`: a vertical 3 m bundle dropping down a wall with a junction box and a few cables peeling off.
- `SR_PipeRun`: 1 m pair of thin water pipes (PVC and galvanised) on saddle clips along a wall, a tap tee on 1 of
  them.
- `SR_MeterBank`: a 0.9 x 1.2 m bank of electricity meters behind a steel mesh door `<Piece>_Door`, fuses, a tangle
  of tails going up; origin bottom centre on the wall.

Assembly test: a 5-cell x 2-storey SR_1 facade carrying two AC units, a window AC, a blade sign, a cable run across
all 5 cells feeding a cable drop, a pipe run and the meter bank.
