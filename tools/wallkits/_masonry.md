## Masonry layout rules (for your demo assembly, and so your pieces fit)

- Courses are `H` high (the kit's course height, below); a 3.00 m storey is exactly 3.00 / H courses. Blocks are 0.50 m
  long (`Block_*`), halves 0.25 m (`Half_*`), every block goes right through the 0.25 m wall (both faces are block faces).
- Joints are about 12 mm (the kit's joint): a piece's ACTUAL size is its nominal minus the joint in X and Z (not in Y).
  Behind the joints sits the `Fill` piece (mortar), recessed so the joints read as real recessed mortar joints about
  10-15 mm deep.
- Running bond: every other course is shifted half a block (0.25 m).
- A **free end** is toothed: alternate courses stop flush at the end and 0.25 m short of it (the stepped, unfinished edge
  of a wall still being built). A **lone 1 m wall** is toothed at both ends.
- **Corners** interlock: courses alternate which of the two walls runs through the corner. **T-joins**: the through
  wall stays whole; alternate courses of the branch wall bond into it.
- Over a window opening (about 0.8 m wide) a single `Lintel_A` stone spans the opening.

## Pieces (exact names; nominal box X x Y x Z in metres; origin at the nominal box centre)

| name | nominal | notes | tris max |
|---|---|---|---|
| `Block_A` .. `Block_F` | 0.50 x 0.25 x H | six clearly different blocks | 8,000 each |
| `Half_A` .. `Half_C` | 0.25 x 0.25 x H | three halves (also used as corner closers) | 5,000 each |
| `Lintel_A` | 1.00 x 0.25 x H | one long stone over openings, slight sag crack allowed | 10,000 |
| `Fill` | 1.00 x 0.20 x 1.00 | mortar core: a plain box (12 tris is fine) in material `<KitName>_Fill`, UVs in metres; the game stretches it behind the joints | 12 |

Fill material: real lime/cement mortar, coarse sand grains, crumbling at the edges, darker and greener low down, with
tooling marks; 2048 tiling every 1 m.

`kit.json` also gives: `"course": H, "blockLength": 0.5, "joint": <m>, "fillRecess": <m from each face to the Fill's face>`.
