# mks6fz-fights: the second medium pack, monsters and fights (2026-12-26)

Branch `claude/project-thread-mks6fz-fights`, on the pack `atlas`. Never compiled in Unreal.

| Holds | What it is |
|---|---|
| kk0xs1 85f872075 (with vkx5yl 2c3add0c0) | five new monsters (the Tollgate is gone), running on walls, dead monsters fall limp by their weight |
| 4binnb 360a9e7e2 | Debug battle 100 against 100 with every people, flyers that move like crows, aim and dive from behind, limp wings |
| 4b78f7 678f1e436 | bigger heads for Serpentrix and lizard-kin |
| 6exwbg 2e1dff867 | the story text rewritten (words only: quests, logs, places, peoples; no code, no art, no smoke) |

Made to fit here:
- The kin with a person's face (Skink, row 6) has no muzzle and keeps its own head size (`GetMuzzleReach`).
- The cap of a cut neck keeps the narrow way across an animal's neck (0.84) and grows with a neck drawn thicker (`SeveredPieceActor.cpp`).

## Before its PC test
- Files into `Rim3D_Codex`: `vkx5yl/monsters.tar.gz`, `kk0xs1/monsters-hard.tar.gz`.
- Art steps: `codex-models`, `animal-art`.
- **Smokes to add by hand:** `animals load melee gore flight rest "battle -BattleMinutes=1"`.
- Look at: feet on a wall round a corner, a Clatter shot off a roof, how each dead monster falls, the weapon in the hands of an archer in the air, wings of one shot down (behind the back, not in front),
  the Serpentrix's neck and head cut off, frame rate of the battle (`python tools\crowd_fps.py --only new far`).
