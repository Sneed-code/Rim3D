# WallTorchLamp (budget 12k tris, 2048 textures, at most 2 materials)
Game use: the **wall torch lamp**, a wood-burning torch fixed to the side of a wall (RimWorld's wall torch lamp). It
lights and slightly warms a room. The game draws a live fire at the flame point, so model **no flame**.
## Size and shape
- A forged iron **wall bracket** (back plate ~0.14 x 0.22 m with four hand-forged nails/bolts, a scrolled arm
  reaching ~0.28 m out) holding a **cup basket** of iron straps with a stout wooden torch (0.45 m, charred,
  pitch-soaked rag wrapping at the top, glowing-ember look is NOT wanted, just charred black and soot).
- Below it a small soot stain is NOT part of the model (the wall is separate).
- Materials: black forged iron with hammer marks and rust, charred wood and tarred cloth, soot on the top 10 cm.
## Mounting (important)
The **back plate lies flat on the plane y = +0.0 facing -Y** (it touches the wall there); everything else sticks
out towards -Y. Height: the back plate's centre at **z = 1.75 m**. X centred on 0.
## Parts
`Body` only. Empties: `FLAME` (where the flame sits, the top of the torch).
## Axis
Wall-mounted: back plate on y = 0, sticking out towards -Y, floor at z = 0.
