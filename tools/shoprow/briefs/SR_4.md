# Job SR_4: rainwater, sills, grilles and balconies (10 pieces)

Uses `SR_Library.blend` (copied into this folder). All attachments (origin on the wall's outside face, y 0 = face).
- `SR_Gutter`: 1 m PVC or galvanised half-round gutter on brackets, run along the top of the parapet's outside face
  (origin at its back centre, z 0 = gutter top), sagging slightly, a plant growing in it on 1 in 10 (separate tiny
  variant not needed: put a removable `<Piece>_Weed` object).
- `SR_GutterOutlet`: 0.5 m gutter end with an outlet that feeds a downpipe below.
- `SR_Downpipe`: 3 m storey-height downpipe segment (z 0..3), 0.1 m round, two wall clips, cast iron painted
  (tint) with rust; segments stack storey on storey (spigot joint at the top).
- `SR_DownpipeShoe`: the bottom 1 m segment with a shoe that spills onto the pavement, a wet stain and algae.
- `SR_Sill_A`, `_B`: window sill under a 0.75 m opening: A precast concrete sill 0.9 m wide with drip and streaks
  under it (decal card below); B painted steel flower-box on brackets with dead plants. Origin at the opening's
  bottom centre (z 0 = top of the sill).
- `SR_Grille_A`, `_B`: steel security grille that boxes out over a 0.75 x 1.35 m window: A square bars with a top
  scroll, painted (tint); B a deep "birdcage" grille 0.4 m out from the wall, used as a shelf for pots and a hanging
  bag. Origin at the opening's bottom centre.
- `SR_Balcony_A`: 1 m wide, 0.9 m deep cantilever slab with a 1.1 m steel railing (bars and a mesh panel),
  washing hung on the rail (cloth `<Piece>_Cloth`, the game sways it), a plastic chair. Origin at the slab's back
  centre on the face, z 0 = floor top. Its sides are open so two in a row form a 2 m balcony; give it rail ends
  `<Piece>_EndL` and `_EndR` as separate objects the game hides between neighbours.
- `SR_Balcony_B`: the same balcony enclosed (the commonest tenement mod): a welded steel cage to 2.4 m with
  corrugated roof sheet, plants, a bird cage, an old fridge.

Assembly test: a 4-cell x 3-storey facade of SR_1 walls with sills, grilles, two balconies stacked, a gutter along the
parapet line and a downpipe from outlet to shoe.
