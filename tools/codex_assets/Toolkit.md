# Toolkit (budget 25k tris, 2048 textures)
Game use: the **toolkit**, a colonist's portable steel **toolbox** that holds a full set of industrial-age hand tools
(hammer, saws, hatchet, chisels, wrench, pliers, blowtorch, sowing bag, watering can and more). One comes out of the
crashed ship at the start. It lies on the ground or a shelf as an item, and is carried in a colonist's bag.
ORIGINAL design (no brand or logo).
## Size and shape
- A **cantilever steel toolbox**: about **0.56 m long, 0.26 m deep, 0.30 m tall** closed, 9 kg loaded. A box body with
  a **lid split in two halves** that hinge up and open out on **cantilever arms**, lifting two stepped trays; a folding
  steel carry handle on top, two latches with padlock loops, rubber feet.
- Visible inside the open trays (modelled, simple but real): screwdriver handles, a pair of pliers, a tape measure,
  a roll of electrical tape, sockets in a rack, a pencil, assorted screws; in the bottom well the heads of a hammer and
  a wrench.
- Materials: **chipped red-orange enamel** worn to dark steel on edges and corners, dents, oily fingerprints round the
  latches, a strip of masking tape with a scribble (no readable text), light rust in seams, dust.
## Parts (rigid, separate named objects, each origin at its real pivot)
- `Body` (box, bottom well and its tools, feet, latches' fixed halves, joined).
- `LidL`, `LidR` (each lid half with its tray and cantilever arm, hinged so they swing up and out; pivot at each
  half's lower arm pivot on the box side; the hinge axis runs along Blender X; note the open angle in README).
- `Handle` (folding carry handle; pivot on its two hinge pins).
- Empties: `GRIP` (centre of the carry handle when raised: where the hand holds it).
- glTF action `Open` 1.5 s (lids swing open, handle folds down) for the preview only. At rest everything is CLOSED.
## Axis
Small item lying on the ground: origin at the bottom centre, long side along Blender X, the latches facing -Y.
Extra preview: `preview_open.png` (lids fully open showing the trays).
