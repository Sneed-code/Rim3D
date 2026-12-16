# Job: remake three older Neon models (minigun, LMG, ship computer core)

Three models made early by another AI look wrong in game (sneed's notes): the **minigun's heat tint is a rainbow**,
the **LMG's colours look toy-like**, the **ship computer core's crystal looks like paper**. Remake all three at photoreal
quality as **drop-in replacements**.

Inputs: `old/<Name>/` for each of `Gun_Minigun`, `Gun_LMG`, `ShipComputerCore`: the old `BRIEF.md` (the full
contract: size, parts, sockets, grip points, animations), `README.md`, the old `.glb` and `contact_sheet.jpg`.

For each model:
- Same overall size (+-5 %), same origin, orientation, object/part names, pivots, sockets (grips, muzzle, ejection,
  mag) and **animation names and frame ranges** as the old GLB (read them from the old GLB with Blender and list them
  in `manifest.json`). The LMG keeps `Reload` and `BipodDeploy`, the minigun keeps its barrel-spin part/clip, the core
  keeps its moving/glowing parts.
- **Gun_Minigun**: a real six-barrel rotary gun: blued and parkerised steel, worn edges, oily sheen; barrel heat is a
  physically plausible **dull red to orange glow only near the muzzle end**, delivered as a separate
  `T_Gun_Minigun_HeatMask.png` (white = hottest) instead of painting colours; no rainbow anywhere.
- **Gun_LMG**: a believable future light machine gun: dark polymer furniture with fine texture, matte black/grey
  steel, olive or tan as at most one accent; no bright saturated colours; feed tray, box mag, bipod in metal.
- **ShipComputerCore**: a spacecraft computer core: brushed and anodised metal frame, server-style blades, cable
  looms; the crystal is a **thick, refractive, slightly cloudy crystal/glass** (own object, own material with
  transmission and a separate `_Emissive.png` for its inner glow), never a flat card.
- Weapons need no chunks. The core is a building: give it chunks.

Deliver per model `<Name>/<Name>.glb` + its PNGs (`<Name>_BaseColor.png`, `_Normal.png`, `_ORM.png`, extras as named
above) beside it, plus one `manifest.json`, `contact_sheet.jpg` (old vs new for each), `REPORT.md` for the job.
