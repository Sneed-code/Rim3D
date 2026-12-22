# v4wpke: imperial janissaries, their weapons and city robots

Branch `claude/project-thread-v4wpke`, on top of the guard robots (tzogm3, which holds hiry0r). Cloud only, no PR until the line is clear.

**Style (sneed, 22 Dec, five pictures):** heavy worn ivory plate, crimson cloth, gold trim, navy under-parts, lots of grit. Armour any pawn
can wear, not a person. No crowns: the emblem is the ship's orbit star. The first style (blue capes, `janissary.py`, `weapons.py`) is dropped.

**Done:** city guard, cataphract with five helmets, and the four janissary kinds (breaker, trooper, assault, gunner), each as separate pieces in
four sheets (helmet, torso, limbs, cloth), all from one suit by a settings table (`FAMILY` in `legion.py`). Weapons: carbine, sabre, rotary
cannon (`arsenal.py`), coil rifle, plasma gun, pistol, power sword, hammer, tower shield (`elite_arms.py`), machine gun, drum shotgun, cleaver
(`janissary_arms.py`). Owner-locked guns in the sim (`docs/design/biocode.md`). Game data for all of them, and ten Concord pawn kinds
(`docs/design/concord-troops.md`).

**In the game (written in the cloud, never compiled or run in Unreal):** `docs/design/suit-body.md`. The suits are worn as their own skinned
models by any pawn; a bulky one makes its wearer larger (held under 2.16 m for doors, 2.05 m for beds, no extra size in a saddle or cockpit), with
thicker soles, longer arms and bigger hands, and the body goes back when it comes off. Weapons, shield and the Warden robot
(`Robot_Warden`, the akrite's numbers, no recipe) have import lists, grips and muzzles from their own models.

**Robots' guns:** a guard robot's shots now meet at the target (`AircraftSystem::fireGun`). Before, guns set wide apart fired straight ahead and the
Warden's passed a person on both sides (four people at 22 m: never, now about 27 s together). Every guard robot and gun drone uses it.

**Models:** project files `v4wpke/models/concord` and `v4wpke/suits`, checksums in `v4wpke/SHA256SUMS.txt`.

**PC steps:** copy `models/concord` to `Rim3D_Codex\_claude_concord\models`, `suits` to `Rim3D_Codex\_claude_concord\suits` and `SHA256SUMS.txt`
to `Rim3D_Codex\_claude_concord` (add only, hidden, about 1.8 GB). The guard robots' pack (`_claude_robots`, tzogm3) goes with it. Then the updater runs
`concord-pack` (stops if a file is missing or damaged), `concord-models`, `suit-art`, `concord-art`. Smokes: `suits`, `holsters`, `gunrange`, `aircraft`.

**Only the PC can prove:** the compile, the suit import on the creator's skeleton (levels of detail through `USkeletalMeshEditorSubsystem::ImportLOD`),
hands on the grips, the skin hidden inside, speed with many suits (about 200,000 to 250,000 triangles close up, 6 % of the full model far away).

**Women:** `womens_fit.py` changes the trunk's shape on the finished thin suits (guard, trooper, gunner): same points, same paint, so a morph in
the game. The bulky suits are the same for everyone.

**Warden robot** (`warden.py`): rebuilt in the same look, with the part names and pivots the guard robot code already moves.

**Lighter versions:** `lods.py` writes 45, 18 and 6 % copies beside each model.

**Not done:** nothing has been in Unreal. Suits have no own look lying on the ground as items (they use the marine, recon and cataphract models), and
their shoulder plates touch the frame in a one-cell doorway.

**How to remake:** `tools/imperial/run_paint.sh <work> Guard_torso Cataphract_helmetBlade Carbine CoilRifle ...` paints (two 4K pieces at a
time at most, memory), `dress.py <shots.json>` poses and photographs, `quick.py` gives a fast look at a shape. `relief.py` is the toolkit
(worn plates with trim, panel lines, rivets, dents). Scans come from ambientCG. Finished models: project files `v4wpke/models/concord` (clean paint inside the .glb, damaged and burnt sheets beside it).

**Shared change:** `tools/robots/paint.py` bakes all parts as one object, can leave tarnish in gold (`patina`), takes `edge_reach` so thin
plates aren't chipped bare, and `grit` for flaked paint, stains and runs.
