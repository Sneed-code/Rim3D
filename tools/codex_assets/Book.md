# Book (budget 4k tris, 1024 textures)
Game use: a **book** item: a novel, textbook or schematic a colonist reads for recreation and learning; lies on the
ground, on a shelf or in a bookcase, and is held open in the hands while reading. ORIGINAL design, **no readable text**
(plain cover with an embossed abstract emblem and gilt bands).
## Size and shape
- A **hardback book**, 0.24 x 0.17 x 0.04 m, rounded spine, cloth-bound boards with worn corners showing the board
  underneath, slightly wavy page block (cream pages with modelled page-edge ridges), a ribbon bookmark hanging out.
- Materials: faded dark-green cloth (the game tints it per book), scuffed gilt, yellowed pages, a coffee ring.
## Parts (rigid, each origin at its real pivot)
- `Body` (back board, spine, page block: the half that stays).
- `Cover` (front board with half the page block; pivot on the spine hinge axis; opens 170 degrees so the book lies
  open; at rest CLOSED).
- glTF action `Open` 1 s for the preview only. Extra preview `preview_open.png`.
## Axis
Small item lying on the ground: origin at the bottom centre, long side along Blender X, closed, front cover up.
