# Re-rig an existing Rim3D war machine (read all of this first)

You are re-rigging ONE existing, finished war machine ("mech") for Rim3D, a realistic 3D colony survival game in Unreal
Engine 5.8. The model already exists, is textured, rigged, animated and wired into the game. Its rig is weak: hard
pistons are welded to one bone (they bend with the limb instead of sliding), some joints pivot in the wrong place, parts
stretch or pass through each other in the clips, and the pieces it sheds when damaged or broken into as a wreck leave
holes or come off as odd shapes. Your job is a **proper mechanical rig and clean clips for the same machine**. You are
NOT making a new model: same look, same size, same textures, same place in the game.

Work only inside the current folder. `src/` holds the current machine: `<Name>.glb` (mesh + armature + clips, the file
the game uses now), its texture PNGs, `rig.json`, `README.md`, the original build scripts and preview pictures. Do not
edit `src/`; write everything new next to it. Use Blender 5.x from the command line (`blender -b --factory-startup -P
<script>.py`; find blender.exe under C:\Program Files\Blender Foundation\ if it is not on PATH) and Python
(numpy/Pillow). Keep every script you write in this folder so the result can be remade.

## Never change (the game depends on these)
1. **Look**: the same mesh shapes, materials and textures (reuse the embedded images; one material as now). You may cut
   the mesh into pieces, re-weight it, add small closing caps and add or re-cut piston/ram geometry so it can slide,
   but the machine must look the same at rest. No new texture sets; caps and new piston parts use existing areas of the
   current UV atlas (dark interior metal, bare steel, chrome rod) so they match.
2. **Rest pose and placement**: the rest pose mesh stays where it is, to within 1 cm: Blender +Z up, facing -Y, metres,
   origin on the ground under the body, `Root` bone at (0,0,0). Real-world scale unchanged.
3. **Every bone name the game uses** (listed in the machine's part below): keep each one, as a bone of the same name
   moving the same part, with its pivot at the real joint. You may add bones and re-parent, but these names must stay
   and must still move what they move now. Bones named in `shed` and `sever` must still each carry exactly that part
   (and what hangs from it).
4. **Clip names and timing**: the same actions with the same names (listed below), the same length (within 0.05 s),
   looping clips loop seamlessly, in place (the root does not travel), at 30 fps. The blow in each attack clip lands at
   the same fraction of the clip (`strikeAt` below, within 0.03). Walk and run keep their ground speed (walkCm and
   gallopCm below are cm per second) with planted feet that do not slide.
5. **Export**: one GLB, `<Name>.glb`, from Blender's glTF exporter at default settings (Y up, as glTF requires; do NOT
   turn it off), textures embedded, one skinned mesh object plus one armature, every action exported (NLA tracks or
   actions, as the original did), no constraints/drivers/shape keys/IK bones left in the export (bake everything to FK
   keys on deform bones), at most 4 bone influences per vertex.

## Do
A. **Working pistons and hydraulics.** Every piston, ram, hydraulic cylinder and actuator that crosses a joint becomes
   two rigid pieces on two bones: the barrel `Pist_<Joint>_<n>_Cyl` (parented to the bone on the barrel's side, pivot at
   its mount eye) and the rod `Pist_<Joint>_<n>_Rod` (parented to the bone on the other side, pivot at its mount eye).
   While animating use damped-track / stretch-free constraints so the barrel aims at the rod's eye and the rod aims at
   the barrel's eye; the rod slides in and out of the barrel as the joint moves and never bends, stretches, leaves a
   gap or sticks out of the back of the barrel. Then bake them to keys in every clip. Cable bundles and hoses may bend
   (smooth 2-bone weights), plates and castings never do. Make sure the joint's own range in the clips stays inside what
   the piston can reach (rod never fully out of the barrel).
B. **Real joint pivots and clean rigid skinning.** Every hard-surface part 100% on one bone; pivots at the real hinge
   pins, axles and ball joints; no part passes through another in any clip (check the extremes of each clip).
C. **Aiming joints.** Where the machine carries a turret or gun, the yaw bone turns about the vertical axis through the
   turret ring's centre only, and the pitch bone about the trunnion's horizontal axis only, so the game can turn them at
   run time; `Muzzle` sits at the barrel mouth, its Y axis (bone direction) pointing out of the barrel. Turning the yaw
   bone to its limit both ways and the pitch bone to its limits (below) must not tear the mesh or push the gun through the hull.
D. **Damage states.** The bones in `shed` are knocked off one after another as the machine loses health, and the bones in
   `sever` are shot off. For each: the part is a clean, closed piece (its own geometry, 100% on that bone and its
   children, nothing else weighted to them), and what it leaves behind is closed too (a socket, stub, flange or torn
   mount under it, modelled and textured, so hiding the part shows no hole or see-through backface). Suggest 3 to 6 more
   good shed parts (armour plates, antennas, tanks, sensor pods, ammo boxes) and make them the same way on bones named
   `Shed_<Part>`; list them with a suggested health fraction in `rig_report.json`.
E. **Wreck pieces.** When the machine dies the game throws its limbs off as separate pieces: a "limb" is the highest bone
   whose subtree holds between 2% and 35% of the mesh's vertices (arms, legs, head, turret, gun, tail sections, big
   plates). Shape the hierarchy so each of those is a sensible chunk a real machine would break into, and the remaining
   chassis is one solid core. Give each limb a closed break face (as in D). Keep tiny bones (pistons, fingers) under
   the limb they belong to so they fly off with it.
F. **Clips.** Re-bake the clips on the new rig with the pistons working. Improve weight and mechanical feel where cheap
   (heavy feet land and settle, servos overshoot a little and settle, the chassis dips on a heavy step) but keep the
   timing rules in "Never change". Keep Death ending on the ground in a stable pose.

## Must deliver (in this folder, next to src/)
1. `<Name>.glb` as in "Never change" 5.
2. `rig.json`: every bone with parent, head and tail (Blender metres), and its role (deform / piston cyl / piston rod /
   shed / sever / aim).
3. `rig_report.json`: bone count; for every game bone name listed below: present true/false; for every clip: name,
   seconds, loops, and the measured strike fraction; max influences per vertex; per piston the min and max rod
   extension over all clips and whether it ever leaves the barrel; every shed/sever/Shed_ part with its vertex share
   and whether its cap is closed (non-manifold edge count of the part and of the rest after removing it); the wreck
   limbs found by the 2%..35% rule with their vertex shares; the worst mesh interpenetration you measured per clip;
   the rest-pose difference from `src/<Name>.glb` (max vertex distance, cm); any `Shed_` suggestions with health.
   Measure these from the exported GLB re-imported into a fresh Blender scene, not from your working scene.
4. Previews rendered from the GLB re-imported into a fresh scene (neutral grey studio, soft key + sky light, 1600x1200):
   `preview_34.png` (rest, three-quarter front), `preview_rig.png` (same view, bones drawn over a see-through mesh,
   pistons coloured), `preview_pistons.png` (close-up of a leg or arm at two extremes side by side: the rods slide),
   `preview_damaged.png` (every shed and Shed_ part removed: closed sockets), `preview_wreck.png` (exploded view: core
   and each wreck limb pulled apart 40 cm along its direction from the centre), `preview_aim.png` (yaw 90 degrees and
   pitch at max, if it has aiming joints; otherwise the Attack clip at its strike frame), and `anim_strip.png` (6 frames
   from each of Walk and Attack). Then `contact_sheet.jpg` with `src/preview_34.png` ("before") first and then all of
   the above, quality 85, at most 2400 px wide.
5. `README.md`: what you changed and why, the bone list, pistons, shed/sever/Shed_ parts, wreck limbs, the clips, the
   checks in rig_report.json, and anything not finished or that you would do with more time.

## Quality bar
Before finishing, look at your own previews like a picky technical animator: pistons that bend or gap, plates that
stretch, holes behind shed parts, feet sliding, a gun clipping the hull at full yaw, a strike frame that moved. Fix what
you find and do at least one improvement pass after the first full export. Be honest in README.md about anything left.
Nobody will answer questions: work fully autonomously to the end.
