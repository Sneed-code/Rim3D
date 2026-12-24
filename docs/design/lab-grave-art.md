# Lab and grave art: vat bodies, serums, subcores, mass grave, pyre

Branch `qkc8rh`, 2026-12-22 (sneed: "do all 4": finish the leftover art). Scripts: `tools/lab_grave/`. No made-up people or
animals: machine bodies are machines, and the dead are never seen, only the sheet round them.

## What there is

| Models | Where | Notes |
|---|---|---|
| `VatBody_<Light, Medium, Heavy>_<1-4>` | inside the growth vat | 1 a core on a stub of spine, 2 the skeleton, 3 muscle and the first plates, 4 finished. Hoses, needle arms and tiny assemblers work on it. Origin: the middle of the liquid's floor |
| `MechBody<Light, Medium, Heavy>` | item | the finished body strapped on a steel carrying cradle |
| `JuggernautSerum`, `MetalbloodSerum`, `MindNumbSerum`, `BroodIchor` | items | glass and liquid are parts of their own |
| `SubcoreBasic`, `SubcoreStandard`, `SubcoreHigh`, `BinderLink`, `ResonantSeed` | items | found on the way: they were grey blocks or borrowed a relic's model |
| `MassGrave`, `MassGraveFilled` | mass grave | the open pit; the mound is laid over it once it is filled in, so the marker and spades stay |
| `Pyre`, `PyreBurning` | pyre | the second is a thin charred, glowing skin over the first while it burns |
| `Shroud_<A-D>`, `Shroud_<A-D>_Burnt` | in the pit, on the pyre | four wrapped bodies, all different |

## Who draws what where

`colony::insidePieces` (sim, `InsideView.h`, tests in `InsideViewTests.cpp`) lists each model with its place, from state the sim has
anyway: a vat's progress picks one of four stages, a mass grave shows one wrapped body for each name in its book (five, four and
three to a layer, head by foot), a pyre up to four. `UInsideViewSubsystem` (Unreal) draws that list, one instanced mesh a model,
and draws again only when it changed. `Inside.Draw 0` turns it off. Nothing here is saved or collides.

**The vat's glass is solid in today's game**, so the growing body is only seen once branch `80c2db` (see-through glass and liquid)
is in. The materials `<Name>_Glass` and `<Name>_Fluid` of the serums follow that branch's rule (GLB alpha mode BLEND, "fluid" in the name).

## How they are made

1. `lab.py` adds surfaces (bone, muscle, bark, earth, linen...) and growing shapes to the worker machines' kit; `mechbody.py`,
   `vials.py` and `graves.py` are the models. `quick.py` shows shapes in grey in seconds.
2. `shroud.py` lays MakeHuman's own base body out flat, wraps it in a sheet with Blender's cloth simulation and ties it.
3. `make.py` paints with `tools/worker_mechs/paint.py` and writes a small GLB. Small things are painted 4 to 6 times too big, so that
   wear made for machines comes out in proportion. It stops on a flat colour map or a dead normal map.
4. `solids.py` measures the solid shapes of the two buildings. `look.py` renders finished files on a scanned floor.

New in `paint.py`, for every machine: `M.soft` (one surface going over into another with soft edges), `along` (wood grain along an axis),
`M.relief` (how steep fine bumps are: the photo scans' own heights were up to 40 times too weak to see).

Far versions: Nanite for solid models; the ones with glass get three thinner versions by the new `"lods"` line in `assets/codex_art.json`.

## Licences

All free for any use, no credit needed: ambientCG scans (CC0), MakeHuman base body (CC0, only as the shape under the sheets),
Poly Haven skies (CC0, previews only).

## No safety colours (sneed)

24 lab buildings had yellow and black stripes, warning signs or safety yellow panels; all are repainted by `tools/lab_grave/unstripe.py`.
Narrow yellow takes the dark paint beside it, broad yellow (drums, hoppers, panels) becomes a dull paint; scratches, chips and rust stay.
Only the colour and shine sheets change, checked byte for byte: shape, parts, bumps and glow are the same.

- Repainted: Autobong, BandNode, BiosculpterPod, CryptosleepCasket, GeneAssembler, GeneBank, GeneExtractor, GrowthVat, HoldingPlatform,
  MechBooster, MechGestator, MechRecharger, MultiAnalyzer, NeuralSupercharger, OrbitalScanner, OxygenPump, SerumCentrifuge,
  ShipLandingBeacon, SubcoreEncoder, SubcoreRipscanner, SubcoreSoftscanner, ToxifierGenerator, VacBarrier, WastepackAtomizer.
- Clean already: DrugLab, SimpleResearchBench, HiTechResearchBench (by their pictures), SleepAccelerator.
- Left on purpose: lamps and screens, serum in vials, copper and orange cables, the red arm of the ripscanner, red stop buttons.
- The new files are `<Name>_NoStripes.glb`, to lie beside the old `<Name>.glb` in `Rim3D_Codex\<Name>\`. `"file"` in `assets/codex_art.json`
  (prep) names them; `codex_prep.py` uses the old file while the new one is missing.
- The model brief `tools/codex_assets/_common.md` no longer allows stripes. Buildings outside the lab were not looked at.
- See many models at once: `python3 tools/lab_grave/turntable.py -- <out> 20 <glb>...`.
