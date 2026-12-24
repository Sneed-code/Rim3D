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
- **Smokes:** newgame, creator, profile, flight, melee, motion, riding, sky, hud, load.
