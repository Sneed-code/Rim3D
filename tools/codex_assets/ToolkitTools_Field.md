# ToolkitTools_Field (budget 40k tris for ALL tools together, 2048 textures, one material)
Game use: the **field and kitchen half of the colonist's toolkit**: realistic **industrial-age hand tools** a colonist
takes out of the toolkit and **holds** while doing a matching job (sowing, watering and tending crops, harvesting,
digging earthworks, butchering, cooking, tailoring, shearing animals, doctoring). Each tool is its own object in this
one file. Photoreal, used, original (no brand marks or logos).
## Tools (each a separate named mesh object; real sizes)
- `Tool_SowingBag`: a canvas **seed sowing bag** worn on a shoulder strap, ~0.35 m wide, the open mouth showing seeds,
  a leather-reinforced rim; the strap modelled as a loop (it is held at the strap where it meets the bag).
- `Tool_WateringCan`: a galvanised steel **watering can**, 8 L, ~0.55 m long with the spout, a perforated brass rose on
  the spout, a top handle; dented, water stains and white mineral crust.
- `Tool_Sickle`: a curved steel **sickle**, 0.45 m, with a wooden handle.
- `Tool_Shovel`: a **round-point shovel**, 1.20 m, steel blade with mud, wooden shaft, a D-grip.
- `Tool_Cleaver`: a heavy **butcher's cleaver**, 0.32 m, rectangular blade, riveted wooden handle.
- `Tool_Ladle`: a steel **ladle / cooking spoon**, 0.35 m.
- `Tool_Shears`: a pair of spring-steel **sheep shears / tailor's shears**, 0.30 m.
- `Tool_MedKit`: a small canvas **first-aid roll** with a red cross patch replaced by a plain white diamond (no cross,
  no text), ~0.25 m, rolled and strapped, held at its strap.
## Materials and wear
Galvanised and forged steel, canvas with stitching and frayed edges, leather straps, worn wood, dirt, mud on the
shovel, sap on the sickle. No baked lighting/AO in the colour.
## Axis (IMPORTANT, per tool)
Each tool object's **origin is where the right hand's palm holds it** (the grip/handle/strap centre), the tool's
working end along **+X** (spout, sickle blade, shovel blade, cleaver blade, ladle bowl, shear blades), +Z up, the
tool's right side towards -Y. The shovel is held by its shaft near the middle (origin there). Lay the tools out side by
side in the file with gaps between them (move each object; do not offset the mesh from its origin). For each tool add
an empty named `<ToolName>_TIP` at the working point (spout rose, blade middle, bag mouth, bowl), parented to the tool.
## Previews
In addition to the usual five: `preview_lineup.png` (all tools laid out, labelled) and `preview_hand.png` (each tool
held by a plain grey hand/arm stand-in to show the grip and scale).
README: list each tool, its size and triangle count.
