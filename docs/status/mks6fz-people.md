# Medium pack "people" (branch mks6fz-people, on mks6fz-arcana)

| Branch | What |
|---|---|
| ia71q7 af9ddfbb8 | launchers need ammo; ammo crates |
| h65c05 053062c7c | the void rift, a spell and an event monsters climb out of |
| 9qjkqq a52e0637 | casual clothes, outfit looks |
| 47tlkc 983642b2 | lifelike faces and skin |
| qv70nm 0b64e3eef | twisters and cyclones, a spell (key /, bar slot 15) and an event |

Joined by hand: a pawn's pace counts the rift and the storm (`Sim.cpp`), the command list holds `SetOutfitLookCommand` and `CycloneCommand`, the storm's sounds have their source line.

## Before its PC test
- Files into the repo root: `ia71q7/ammo_crates.zip`, `9qjkqq/clothes-pack.tar.gz`.
- Art steps, once each: `codex-models`, `codex-art`, `spell-art`, `cyclone-art`, `foliage-materials`, `creator-bodies`, `garments-fit`, `makehuman-bodies`, `makehuman-garments`, `hair-grow`, `skin-rules`, `wet-look`.
- Smokes by hand: `"gunrange -GunRangeScript" inventory profile orders hud spells animals devevents clothes load newgame cyclone`.
- Look at: pictures newgame_lifelike_*, fireball, cone of cold and maw (their live gas code changed), the climbs of OnlookerYoung and PartyGuess, plants round a storm.
- Compile: watch SkinRulesCommandlet.cpp, SmokeTestCreator.cpp.
