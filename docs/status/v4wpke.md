# v4wpke: imperial janissaries, their weapons and city robots

Branch `claude/project-thread-v4wpke`, on top of the guard robots (tzogm3, which holds hiry0r). Cloud only, no PR until the line is clear.

**Style (sneed, 22 Dec, five pictures):** heavy worn ivory plate, crimson cloth, gold trim, navy under-parts, lots of grit. Armour any pawn
can wear, not a person. No crowns: the emblem is the ship's orbit star. The first style (blue capes, `janissary.py`, `weapons.py`) is dropped.

**Done:** city guard suit and cataphract suit, each as separate pieces in four sheets (helmet, torso, limbs, cloth), with carbine, sabre and
scabbard, rotary cannon; posed on the game's body and shown to sneed side by side with the pictures. Shapes for four more elite helmets
(`IMP_HEAD`) and six more weapons (`elite_arms.py`). Owner-locked guns in the sim (`docs/design/biocode.md`).

**What the bulky suit breaks (read from the code, not tried in the game):** the wearer is 1.09 times larger plus a 5.5 cm sole: 2.02 m on a
1.80 m pawn, about 1 m over the shoulders. Doors are 2.2 m high and one cell wide, so the tallest pawns touch the lintel. `parts.json`
beside each model holds the numbers (`worn`: scale, sole, arm and leg offsets). Needed on the Unreal side: body scale and sole lift from
the worn suit, hands 1.22 times larger, wider grips, the body hidden under the suit, no quad bike.

**Not done:** janissary kinds of picture 2, women's fit, Warden robot in the new look, lower-detail versions (a suit is about 450k
triangles), export as worn garments, damage, sounds, factions, `naming.md` rows, art steps. Nothing has been in Unreal.

**How to remake:** `tools/imperial/run_paint.sh <work> Guard_torso Cataphract_helmetBlade Carbine CoilRifle ...` paints (two 4K pieces at a
time at most, memory), `dress.py <shots.json>` poses and photographs, `quick.py` gives a fast look at a shape. `relief.py` is the toolkit
(worn plates with trim, panel lines, rivets, dents). Scans come from ambientCG. Finished models: project files `v4wpke/models/legion`.

**Shared change:** `tools/robots/paint.py` bakes all parts as one object, can leave tarnish in gold (`patina`), takes `edge_reach` so thin
plates aren't chipped bare, and `grit` for flaked paint, stains and runs.
