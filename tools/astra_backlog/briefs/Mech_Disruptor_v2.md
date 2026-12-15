# Job: Mech_Disruptor v2 (closer to sneed's reference)

The first Astra run made `Mech_Disruptor` (a big four-legged mechanoid that fires an EMP pulse and hacks other
machines; sneed's own idea). sneed's verdict: it came out **boxier than his reference**. Remake it so the silhouette
and proportions match `ref.png` closely, at the same photoreal quality, as a **drop-in replacement**.

Inputs in this folder: `ref.png` (sneed's reference: THE look), `v1/` (the first run: `BRIEF.md` = the original full
contract, `manifest.json`, `rig.json`, `contact_sheet.jpg`, `REPORT.md`, `Mech_Disruptor.glb`).

1. First compare `ref.png` with `v1/contact_sheet.jpg` and write 5-10 bullet points at the top of `REPORT.md`: what
   differs (silhouette, curvature, leg shape and stance, head/optics, armour plate shapes, proportions, colour).
2. Rebuild the body to fix every point: rounder/organic-industrial forms where the reference has them, the same leg
   count and stance as the reference, matching plate breakup and colour scheme.
3. **Keep the contract identical** so the game's wiring keeps working: the same bone names and hierarchy as
   `v1/rig.json` (you may move bone positions to fit the new body), the same sockets, the same animation clip names
   and frame ranges as `v1/manifest.json` (re-target or re-key them to the new body; no animation may pop or reset),
   the same damage-stage materials/masks, shed parts, wreck groups and Fx bones the v1 brief asks for, same scale
   envelope within +-15 %. The v1 sounds stay; make no sounds.
4. Deliver `Mech_Disruptor.glb`, `Textures/`, `manifest.json`, `rig.json`, `contact_sheet.jpg` (include `ref.png`
   beside your new render from the same angle, and v1 beside them), `clips_sheet.jpg`, `REPORT.md`, all in this
   folder (not in v1/). Follow the v1 brief for everything this page doesn't change.
