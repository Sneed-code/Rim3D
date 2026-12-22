# v4wpke: imperial janissaries, their weapons and city robots

Branch `claude/project-thread-v4wpke`, on top of the guard robots (tzogm3, which holds hiry0r). Cloud only, no PR until the line is clear.

**Done (22 Dec):** first janissary (armour, helmet, draped cape and coat), long rifle, sabre and scabbard, and the first city robot
(Robot_Warden: Akrite's part names and jobs, so the guard robot code can drive it). All modelled and painted by script in `tools/imperial/`,
shown to sneed at eye level. Finished models and pictures: project files `v4wpke/`.

**Not done:** sneed's verdict; other ranks, the women's fit, more weapons, robots and drones; lower-detail versions (the armour is 314k
triangles); export as worn garments; defs, factions, damage, sounds, tests, `naming.md` rows, art steps. Nothing has been in Unreal.

**How to remake:** `body.py` dumps the game's body to an npz, `drape.py` hangs the cloth, `run_paint.sh <work> [armour helmet LongRifle Kilij
Scabbard warden]` paints, `dress.py <shots.json>` poses and photographs. Scans come from ambientCG (names in the palettes).

**Shared change:** `tools/robots/paint.py` now bakes all parts as one joined object (the part-number pass on the armour fell from 135 s to a few
seconds), can leave tarnish in gold (`patina`), and takes `edge_reach` so thin plates aren't treated as all edge and chipped bare.
