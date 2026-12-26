# lgi1a3: three more pre-made buildings (12-26)

Asked by sneed: three more blueprints in great detail, ideas first, made by Astra in the cloud. Armoury with real weapons on racks and ammo.

- Floor plans 19 mech growing hall, 20 boathouse and fishery, 21 colony armoury, with 47 new kit pieces (`docs/design/preset-buildings.md`, end).
- Racks hold stored weapons upright, hung, on edge or flat (`StorePose`, `docs/design/storage-buildings.md`, "Poses"). Never compiled in Unreal.
- Storage groups Guns, Melee, Ammo, Subcores. The tall vat says where the growing body floats and how big it is drawn (`visual.vatBodyAt`, `vatBodyScale`).
- sneed 12-26: only three vats, big enough for the largest mechs, built empty, mech repair beside them; racks start empty, weapons hang in tight rows.
- The repair bay is a place to stand, binders still mend by hand.
- Models: seven Astra jobs plus one round of fixes, briefs and results in `/mnt/project-files/ro6qp7/fn-briefs/`.
- Not in the game yet: like the first 18, a building appears once `make_preset.py` has the `pieces.json` of every piece it uses (the shared
  FT kit from the PC as well). The boathouse also waits for the boats branch (3rk0iu).
- Vehicle repair in the garage is branch sb13qg, not here.
- Kit pieces' loose parts (rack bars, vat liquid, repair arms, fans) were never drawn; now they are, standing still. Tinted glass, liquid and ice
  come through to the game (`docs/design/preset-buildings.md`, "See-through and tinted pieces").
- Look at on the PC: vat liquid and glass, ice, the gun case, stored guns in the racks (muzzle up), colours of the faded red vests.
