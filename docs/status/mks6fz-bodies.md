# Combined branch 8, bodies: body builds, no clipping, loose cloth, kin (2026-12-23)

On top of `mks6fz-empire`, never inside it. Its PR comes when the coordinator says. Nothing in it has been seen in Unreal. Its base alone (`uqvyde`) was compiled 12-23: one fault, in `HarpyMaterials.h`, fixed here.

- **Holds:** `uqvyde` 708803ca2 (one rule against clipping; in it the body builds `3ior03` 97b91c950 and an older harpies `x9nzvn` 75c5b15ce),
  `hhe281` 2a265c6ff (loose cloth), `t39zkd` ce6169c0 (panther-, wolf- and fox-kin), `qsop71` 15dc8b9ce (everyone's eyes look around). Each has its own note here.
- **Still to come:** the finished harpies (`x9nzvn`; keep the kin's `SetHarpy` call in `CreatorApply`, once),
  then floating mountains `7hxvjo`,
  then insectoids and caves `ud3xgp`.
- **Changed while merging:**
  - Cloth read a third parameter collection, and Unreal draws a material with three in its plain default look. Its clock (`ClothGo`) now lives in MPC_Wind.
  - The kin's fur pictures use the engine's shared samplers: the skin material may have 16 of its own, and the skin rules, muscles and scales are in it too.
  - Veins: the person's slider and the muscular build together (the stronger one); the slider at nothing still means none.
- **PC files first:** `t39zkd/kin_pack.zip` to `assets/raw/kin`; the packs in `mks6fz-empire.md`.
- **Art steps, long:** creator-bodies, garments-fit, stumps-fit, kin-parts, suit-builds, makehuman-bodies, skin-rules, makehuman-garments, harpy-art, kin-art,
  suit-art, foliage-materials, cloth-art, metahuman-eyes, wet-look.
- **Smokes:** newgame, creator, profile, melee, motion, riding, sky, hud, load.
