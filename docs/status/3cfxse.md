# Impids as tieflings (branch claude/project-thread-3cfxse)

Cloud only, no PR: for a pack. NEVER COMPILED OR SEEN IN UNREAL. Base: `claude/project-thread-mks6fz-story` e44311247 with `rm1h66` d202f9601 merged in.
What it is and how it is made: `docs/design/tieflings.md`.

## In it
- Sixteen heads (8 a sex), one body a sex, ears, tail, horns, spurs, fangs, broken horns; skin sheets; the slider "Human-like to fiendish".
- One impid in four has leather wings and real flight (gene `EmberWings`, `"sometimes"` on a lineage; `PawnLooksView::wings`). Tick box in the creator.
- Impids are now as tall as people (before: 0.85 of a human); hit boxes follow (`Lineages.json` size).
- Race number stays 1 (`Imp`): impids ARE the tieflings. The 12 kept free for them is not used.
- New shapes stand at the END of `tools/makehuman/creator.json`; `mh_races.write_config` keeps every old one in its place.
- Old look: the tick box "New race looks" off.

## For the pack and the first PC build
- Art steps: creator-bodies, garments-fit, race-parts, suit-builds, makehuman-bodies, makehuman-garments, race-art. No PC files.
- Smokes: newgame, clothes, hud, load, flight.
- LOOK AT, in words only: an unclothed impid (the separate anatomy parts must follow the body); horns through hats and helmets; wings together with the tail;
  hair round the horns; the scaled skin's edge at the neck.
- The body is whole: nothing removed, covered or smoothed. The underwear in our pictures is paint on the pictures only.
- Eyes and close-up skin of the accepted human version go on unchanged when they are ready (`tieflings.md` "Eyes and skin are on loan").

## Checked in the cloud
Passed: check_defs, uecheck, simcheck on the changed Unreal files, all tool tests, surfaces/edges/doubles on both bodies, clothes (as on humans),
eyes centred in the lids on all sixteen (within 0.2 mm), the sim's whole test run (Linux). No Windows build, no online run.
Three faults with winged people, found by these tests and mended by rule (every race):
- Big battles count who has wings person by person (`Battlefield.cpp`); raiders born with wings get no shield (`Raids.cpp`).
- A guest or townsman with wings walks to any place on the map it can walk to (`FighterFlight.cpp`). Before, one flew round its post and never stood there.
- A fighter in the air with nobody to fight and nowhere to go circles one spot for 20 s, then lands. Before, it drifted to the map's corner for good.
