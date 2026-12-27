# Medium pack "people" (branch mks6fz-people, on mks6fz-arcana)

| Branch | What |
|---|---|
| ia71q7 af9ddfbb8 | launchers need ammo; ammo crates |
| h65c05 053062c7c | the void rift, a spell and an event monsters climb out of |
| 9qjkqq a52e0637 | casual clothes, outfit looks |
| 47tlkc 7fb68f10 | lifelike faces and skin, second round: scanned skins, pores, makeup and wet lips, looser hair. Art steps scan-skin-export, scan-skin-bake, creator-bodies, makehuman-bodies, skin-rules, hair-grow, hair-life, hair-grooms (in this order; hair-life logs a clipping number per style, look for "TOO MUCH"). Look first at the brows and at slicked, braided and shaved styles in `newgame` |
| qv70nm 0b64e3eef | twisters and cyclones, a spell (key /, bar slot 15) and an event |
| eae9vc 20adb0f27 | the picture's tone curves, a live choice in Settings > Graphics; cleaner shade and sharper textures (switch in Settings > Graphics, off in every smoke but `look`). Runs again: terrain-textures, stuff-textures, terrain-materials, surface-materials, wet-look; look at the frame rate at High (docs/status/eae9vc.md) |

Joined by hand: a pawn's pace counts the rift and the storm (`Sim.cpp`), the command list holds `SetOutfitLookCommand` and `CycloneCommand`, the storm's sounds have their source line.

## Before its PC test
- Files into the repo root: `ia71q7/ammo_crates.zip`, `9qjkqq/clothes-pack.tar.gz`.
- Art steps, once each: `codex-models`, `codex-art`, `spell-art`, `cyclone-art`, `foliage-materials`, `creator-bodies`, `garments-fit`, `makehuman-bodies`, `makehuman-garments`, `scan-skin-export`, `scan-skin-bake`, `race-parts`, `race-art`, `skin-rules`, `hair-grow`, `hair-life`, `hair-grooms`, `wet-look`.
- **Smokes to add by hand:** `"gunrange -GunRangeScript" profile orders hud spells animals devevents load newgame cyclone`.
- `clothes` comes by itself (its files changed) and has no pass since 12-18: it needs a run on main in a gap before this pack.
- Not on the pack, once alone in a gap: `inventory` (last pass 12-03) and `look` (never one noted; the tone curves' pictures come from it).
- Look at: Saved/Smoke/look/tone_*.png side by side to sneed; pictures newgame_lifelike_*, fireball, cone of cold and maw (their live gas code changed), the climbs of OnlookerYoung and PartyGuess, plants round a storm.
- Compile: watch SkinRulesCommandlet.cpp, SmokeTestCreator.cpp.

## The gate (project memory pr-lessons.md, `tools/pack_gate.py --base 7e01f4bee`)
2 the sim half of the new smoke `cyclone` played on this pack (seeds 42 and 7): 14 of 28 wooden walls fall by step 300, all 28 stone ones stand, the wide cyclone comes; `spells_rift` was played by its own thread. 3 both wait for the sim's steps, not for seconds.
1 the only changed numbers a smoke names are the T-shirt's cuts and the price of two grenades: no smoke judges either. 7 every file that isn't in Git is in `assets/pc_files.txt`. 18 `cyclone` has its rule. 9 uecheck 0, no function without a body, the sim as one file has no errors.
- flyf6t 8b85b34d: the smoke `idle` judges feet by the newer rules. Its walk-to-run change and starts and stops are not solved, so `idle` is not a check for this pack; its log goes to thread "Fix sliding feet and carried bodies" when it is run once.
- 47tlkc 7fb68f10 brings lifelike faces for the seven other races; `newgame` has four new pictures (newgame_lifelike_drow_*, _orcoid_*) that never ran on the PC.
