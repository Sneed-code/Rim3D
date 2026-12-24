# olpy5e: all cloth moves, wrinkles, reacts and frays

On top of `claude/project-thread-mks6fz-more` (dcefad7e). No PR until the line is clear; meant for the pack "more". Design: `docs/design/cloth.md` (Worn, Wrinkles, What stirs it, Holes and fraying, Torn cloth).

- **Done:** every garment near the camera moves by its material (sleeves, legs, trunk, skirts), wrinkles, reacts to wind, blows, shots, blasts, vehicles and rotor wash; holes, slashes, burns, thin knees and frayed
  hems from what the sim remembers of each garment (saved, repaired away); cloth on burst pieces goes limp and settles; new models and garments are picked up by rule.
- **Never compiled or run in Unreal.** Seen only in Blender, moved by the game's own code. The shader text compiles with Microsoft's dxc; the Unreal C++ passed `uecheck.py`.
- **Tests (cloud, Linux):** all test files of the sim passed, 386 tool tests, all repo checks. No Windows (MSVC) build yet.
- **On the PC:** art steps `cloth-art`, `makehuman-garments` (with garments-fit), `blood-art`, `wet-look`; smokes `sky clothes gore load`; `Cloth.Dump` and fps with "Moving cloth" Off, Low, High in a crowd and in a fight. Look at the
  pictures: crotch, armpits and hems first.
- **Save:** apparel section v6 (marks), older saves load without marks.
- **Merging:** `T_ClothLive` is 72 wide with other header rows: `cloth-art` must run again or cloth is drawn wrong. Clashes likely in `MakeHumanArtCommandlet` (GarmentLook), `GoreTorso.cpp`, `GoreGibActor.*`, `tools/art_steps.json`.
- **Not done:** sleeves on loose limbs (their own thread), an open coat as two sides.
- An awning's loose front, thrown up by a blast, stops in front of its own roof (`Sheet::under`, every hang with a valance; 33 cm through it before, 0 after).
- Film: `/mnt/project-files/olpy5e/cloth-before-after.mp4`.
- **Capes (12-24):** any cape on any body moves as one open sheet, by name or by shape; walks, runs, rolls, falls and blasts tested. No garment has one yet. New setting "Moving clothes" (`Gfx.ClothWorn` Off, Low, High)
  apart from "Moving cloth". On the PC: `makehuman-garments` must run again (the garments' material text changed), and look at the fps with it Off and High in a crowd.
- Film of the capes: `/mnt/project-files/olpy5e/cape.mp4`.
