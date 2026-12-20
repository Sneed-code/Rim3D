# Shop row kit and generator, cloud trial (2026-12-20)

sneed (2026-12-20) wanted his spare Astra quota spent on a first procedural-building trial for Thalassa: a kit of
small snap-together pieces for one building type, the **shop row tenement**, and a seeded generator. This branch adds
the kit design and six Astra briefs (`tools/shoprow/briefs/`, jobs SR_1 to SR_6, about 50 pieces, shared textures
with tint/grime/wear/wet masks), the cloud job runner (`tools/shoprow/cloud_jobs.py`), the sim generator
`ColonySim/ShopRow.h` (five-pass shape grammar, per-piece hit points, damage saved as piece index plus hit points;
tests `ShopRowTests.cpp`), `simrun --shoprow row.json` and the Blender preview `tools/shoprow/preview.py`. Design:
`docs/design/shop-row.md`. All six Astra jobs ran in the cloud (79 min, 1.16 million tokens, 57 pieces; results in the design doc).
**Nothing in Unreal yet and no PC work: cloud only until the coordinator says the PC test
line is clear.** The packed kit is in project files `shoprow/kit_parts/` (not yet on the PC);
import, Unreal drawing, real walls in the sim, interiors and city placement are the code tasks at the end of the doc.
