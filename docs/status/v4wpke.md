# v4wpke: imperial janissaries, their weapons and city robots

Branch `claude/project-thread-v4wpke`, on top of the guard robots (tzogm3, which holds hiry0r). Cloud only, no PR until the line is clear.

**Style (sneed, 22 Dec, five pictures):** heavy worn ivory plate, crimson cloth, gold trim, navy under-parts, lots of grit. Armour any pawn
can wear, not a person. No crowns: the emblem is the ship's orbit star. The first style (blue capes, `janissary.py`, `weapons.py`) is dropped.

**Done:** city guard, cataphract with five helmets, and the four janissary kinds (breaker, trooper, assault, gunner), each as separate pieces in
four sheets (helmet, torso, limbs, cloth), all from one suit by a settings table (`FAMILY` in `legion.py`). Weapons: carbine, sabre, rotary
cannon (`arsenal.py`), coil rifle, plasma gun, pistol, power sword, hammer, tower shield (`elite_arms.py`), machine gun, drum shotgun, cleaver
(`janissary_arms.py`). Owner-locked guns in the sim (`docs/design/biocode.md`). Game data for all of them, and ten Concord pawn kinds
(`docs/design/concord-troops.md`); the suits stand in with the marine, recon and cataphract models until the new ones are imported.

**What the bulky suit breaks (read from the code, not tried in the game):** the wearer is 1.09 times larger plus a 5.5 cm sole: 2.02 m on a
1.80 m pawn, about 1 m over the shoulders. The arm bones are 13% longer in a heavy suit (5% in a thin one) so the elbows show below the
pauldrons. Doors are 2.2 m high and one cell wide, so the tallest pawns touch the lintel. `parts.json`
beside each model holds the numbers (`worn`: scale, sole, arm and leg offsets, `long`). Needed on the Unreal side: body scale and sole lift from
the worn suit, hands 1.22 times larger, wider grips, the body hidden under the suit, no quad bike.

**Women:** `womens_fit.py` changes the trunk's shape on the finished thin suits (guard, trooper, gunner): same points, same paint, so a morph in
the game. The bulky suits are the same for everyone.

**Warden robot** (`warden.py`): rebuilt in the same look, with the part names and pivots the guard robot code already moves.

**Lighter versions:** `lods.py` writes 45, 18 and 6 % copies beside each model.

**Not done:** import into Unreal as worn garments (with the larger body, longer arms and bigger hands), the art steps for it. Nothing has been in
Unreal, so size, fit in motion and speed are not proven.

**How to remake:** `tools/imperial/run_paint.sh <work> Guard_torso Cataphract_helmetBlade Carbine CoilRifle ...` paints (two 4K pieces at a
time at most, memory), `dress.py <shots.json>` poses and photographs, `quick.py` gives a fast look at a shape. `relief.py` is the toolkit
(worn plates with trim, panel lines, rivets, dents). Scans come from ambientCG. Finished models: project files `v4wpke/models/concord` (clean paint inside the .glb, damaged and burnt sheets beside it).

**Shared change:** `tools/robots/paint.py` bakes all parts as one object, can leave tarnish in gold (`patina`), takes `edge_reach` so thin
plates aren't chipped bare, and `grit` for flaked paint, stains and runs.
