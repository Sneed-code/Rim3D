# ToolkitTools_Build (budget 40k tris for ALL tools together, 2048 textures, one material)
Game use: the **workshop half of the colonist's toolkit**: realistic **industrial-age hand tools** a colonist takes out
of the toolkit and **holds in the right hand** while doing a matching job (building, carpentry, metalwork, repairs,
stonecutting). Each tool is its own object in this one file. Photoreal, used, original (no brand marks or logos).
## Tools (each a separate named mesh object; real sizes)
- `Tool_Hammer`: a steel **claw hammer**, 0.33 m, forged head (polished striking face, dark curved claw), hickory
  handle with a black rubber grip.
- `Tool_Handsaw`: a **panel handsaw**, 0.62 m, steel blade with real modelled teeth along the lower edge, a slight
  sheen and rust spots, a closed wooden handle with three brass screws.
- `Tool_Hacksaw`: a steel-frame **hacksaw**, 0.42 m, tensioned thin blade with fine teeth, a pistol grip.
- `Tool_Hatchet`: a **hatchet**, 0.38 m, forged head with a ground edge, ash handle.
- `Tool_Chisel`: a **cold/stone chisel**, 0.22 m, octagonal steel shank with a mushroomed striking end.
- `Tool_Wrench`: a big **adjustable wrench**, 0.30 m, forged steel with a knurled worm screw, worn grip.
- `Tool_Blowtorch`: a **cutting/brazing blowtorch**, ~0.45 m: a brass torch head with two knurled valve knobs and a
  long copper neck ending in a nozzle, on a steel **fuel canister** (handle and pump), a short hose; the nozzle tip is
  heat-blued and sooty.
- `Tool_TapeMeasure`: a **steel tape measure** case, 0.08 m, with a hook (small detail).
## Materials and wear
Forged steel (bright where worn, dark and lightly rusty elsewhere), brass and copper with patina, wood with worn
varnish and sweat-darkened grips, black rubber, chipped yellow or red paint where a tool is painted. Dirt and sawdust.
No baked lighting/AO in the colour.
## Axis (IMPORTANT, per tool)
Each tool object's **origin is where the right hand's palm holds it** (the grip/handle centre), the tool's working
end along **+X** (hammer head, saw tip, chisel edge, torch nozzle at the +X end), +Z up, the tool's right side towards
-Y. Lay the tools out side by side in the file with gaps between them (move each object; do not offset the mesh from
its origin). For each tool add an empty named `<ToolName>_TIP` (e.g. `Tool_Hammer_TIP`) at the working point (hammer
face centre, saw teeth middle, chisel edge, torch nozzle tip, wrench jaws), parented to the tool.
## Previews
In addition to the usual five: `preview_lineup.png` (all tools laid out on a neutral surface, labelled), and
`preview_hand.png` (each tool held by a plain grey hand/arm stand-in to show the grip and scale).
README: list each tool, its size and triangle count.
