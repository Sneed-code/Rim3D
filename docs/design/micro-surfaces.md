# Close-up surfaces: no plain materials

sneed (2026-12-23), looking at a plain grey bolt: every material needs realistic grain and detail, as a rule for everything
from now on; and not everything needs dirt. Clean things are clean but rich in detail, dirt comes from a cause.

## How it works

- **One grain for all models.** `tools/micro_surfaces.py` makes 23 tiling layers from CC0 ambientCG scans (cast, machined,
  forged and sheet metal, paint, rubber, plastic, enamel, canvas, twill, fine cloth, knit, leather, wood, ballistic cloth,
  granite, marble, sandstone, limestone, slate, brass, pine, other stone). A layer has no colour: it leans the model's own bumps, gloss and tone.
- **Put in at one place.** The WetLook commandlet lays it into every lit material under `Generated`, before cracks, wear and
  rain (`MicroSurface.h`, `MicroSurfaceShader.hlsl`). No model is imported again.
- **Real size.** The grain lies in the model's own space, in metres, from three sides, and counts how large the thing is
  drawn. Clothes hold it in the rest pose, so nothing slides. It fades out when a pixel covers 1 to 2 cm.
- **Which grain.** Per pixel from the model's own maps: smooth metal is machined, rough metal cast, dark and dull is rubber,
  the rest paint. `assets/micro_surfaces.json` `rules` name the rest (cloth, wood, leather, stone) by material name.
- **Clean and dirty are two numbers.** Furniture and machines (`PropMaterials.h`) have `WearAmount` (scratches, dents, chips,
  finger marks; 0.06) and `DirtAmount` (dust, grime, drips, rust; 0.03): near zero unless something caused it
  (`condition.md`). The list's `age` sets others: old places by the mix of a ruin, workshops and fires a little, clinics and
  electronics hardly any. Real damage adds its own. `rust: 0` there turns the rust painted into a model's
  own picture into bare grey metal. Base wear adds age and weather on top as time passes, and ruins start old.
- **Not touched** (`left`, each with its reason): living things, ground, water, effects, walls and floors, the city district,
  the imperial ship and suits. They have their own scans.
- The option "Surface detail" (off, low, full) turns the grain down too.

## The check

`python3 tools/check_surfaces.py <model or folder>` before handing in any new model. It measures every loose part at the size
of a hand and of a finger, and fails a model when more than a third has no tone, bumps or gloss of its own (`big`), a slot has
no colour or bump picture (`nomap`), or most of it has under 100 pixels a metre (`blurred`). `--parts` says where. The grain
doesn't excuse these: they need panels, seams or a better scan, never wear laid on to get through. `known` in the list holds the exceptions, with reasons.
Without a model it checks the lists and that no material folder escapes the grain unexplained; GitHub runs that on every PR.

First run (2026-12-23, 325 models in cloud storage; the older ones on the PC are still to be measured): worst were the
biosculpter pod's shell (40 pixels a metre), the concrete ceilings, and the robotics kit's rubber, plastic and graphite, whose
bump maps were too weak to see. The tunneler mech failed at 69 pixels a metre and was painted again (482 now, `tools/worker_mechs/repaint.py`).

The materials themselves, the tests for texture placement, clay and stamped ornament, and the city game: `materials.md`.

## Looking at it

`tools/micro_preview/preview.js` draws any GLB with and without, using the game's own shader text (how to run it: top of the
file). It isn't Unreal: light and shadows differ.

## Lessons

- A scan's bumps are strengthened to a set slope, not used as they come.
- Tone and gloss matter as much as bumps. Metal with bumps only looks like leather.
- Look at all layers side by side: two picked by name turned out to be the same surface.
- Clean without patches of slightly different tone and gloss looks like plastic. Take the dirt out, leave the patches in.
