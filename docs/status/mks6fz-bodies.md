# Combined branch 8, bodies: body builds, no clipping, loose cloth, kin (2026-12-23)

On top of `mks6fz-empire`, never inside it. Its PR comes when the coordinator says. Nothing in it has been seen in Unreal. Its base alone (`uqvyde`) was compiled 12-23: one fault, in `HarpyMaterials.h`, fixed here.

- **Holds:** `x9nzvn` a879ff50d (the finished harpies: flight, with a Settings tick box for the softer one, fighting, abductions, nests; it brings floating mountains `7hxvjo` 8d98c70e with it), `uqvyde` 708803ca2 (one rule against clipping; in it the body builds `3ior03` 97b91c950 and an older harpies `x9nzvn` 75c5b15ce),
  `hhe281` 2a265c6ff (loose cloth), `t39zkd` 174324086 (panther-, wolf- and fox-kin, with moods in the ears and tail), `n528qn` 44506b3c8 (new looks for the older races: their bodies are part of the same long rebuild), `65ojmo` 5157a0ad3 (blood, wounds and stumps on every race, wings that come off, feather sprays; smokes `gore`, `flight`; art steps stumps-fit and blood-art run again), `klsapb` d7164924c (lizard-kin with the women's frill; the newest `klsapb/lizard_pack.zip` unzipped at the repo root, beside kin_pack.zip), `qsop71` 15dc8b9ce (everyone's eyes look around). Each has its own note here.
- **On top of this and progress:** `mks6fz-sky` (the newest floating mountains, gliders, later the insect lair).
- **Changed while merging:**
  - Cloth read a third parameter collection, and Unreal draws a material with three in its plain default look. Its clock (`ClothGo`) now lives in MPC_Wind.
  - The kin's fur pictures use the engine's shared samplers: the skin material may have 16 of its own, and the skin rules, muscles and scales are in it too.
  - Veins: the person's slider and the muscular build together (the stronger one); the slider at nothing still means none.
- **PC files first:** `t39zkd/kin_pack.zip` (the one of 12-24, 25,400,621 bytes or newer; the parts build needs its new raw files) to `assets/raw/kin`; `x9nzvn/harpy_pack.zip` (the one of 12-24 3:32pm, 73,432,934 bytes or newer, with toe shapes; docs/status/x9nzvn.md); the packs in `mks6fz-empire.md`.
- **Art steps, long:** creator-bodies, garments-fit, stumps-fit, kin-parts, suit-builds, makehuman-bodies, skin-rules, makehuman-garments, harpy-art, kin-art,
  suit-art, foliage-materials, cloth-art, metahuman-eyes, wet-look.
- **Smokes to add by hand:** `newgame profile flight skyrocks gore melee motion riding sky hud load`.
  (`creator` is a play mode that never ends, so it isn't on this line.) All of them passed on the PC since 12-28.

## The trial on the PC, 12-29 and 12-30, before its PR

- Every art step ran with the real files; four failed first and are mended: `wire-art` (couldn't run twice), `kin-parts` (a path from the working folder), `makehuman-bodies` (out of memory with
  all bodies in one run), `cloth-art` (an empty package cleared away). Project memory pr-lessons 77 to 80.
- `gunrange` failed: the new step against clipping moved arms that hold a gun. Such an arm is `still` now; three passes in a row after it (81).
- `water` and `flood` failed: their map seed 42 has no river since the hills of PR 737. They take the first of several seeds that serves (82).
- Passed too: clothes, flight, skyrocks, sky, gore, holsters, suits, profile.
- To look at later: `flood`'s pictures of the sandbags stand inside palms on the new map (its numbers prove them); broad dark bands on the water in `river_wake`; the rocket launcher held ready
  goes up to 3.3 cm into the right arm (within the limit).

## The gate before its PC slot, 12-25 (`tools/pack_gate.py`; lessons: project memory pr-lessons.md)

- Test older than the rule: only looks changed (races' bodies, how cloth tears); `clothes`, `holsters`, `profile` name those garments but test nothing of them that changed.
- Scene that can't work: the sim halves of `flight` and `skyrocks` ran in the cloud on this pack's data. Both find their map with the first seed (4 nests, 2 waterfalls);
  the first blow from the air falls after 5,819 steps, which the smoke's own hurrying reaches in under a minute at 8 fps.
- Art steps: every picture `harpy-art`, `kin-art` and `race-art` read is in Git or on `assets/pc_files.txt`. **Found and fixed:** `cloth-art` failed as a whole when a
  single material can't be cloth or a model came in without one; such a model hangs still now (`STIFF:` in the step's log), and the step fails only when saving fails or nothing works.
- Told from the sim's last step (`step-edge`), pointers freed while in use, bones' axes, easing by the frame, clock checks, ragdolls, absolute paths, new models in other
  units or unlit, rows off the map: the scripts find nothing new in this pack.
