# Medium pack "arcana" (branch mks6fz-arcana, on mks6fz-fights)

All spells, and mana in place of psy. Shield belts and Astra's weapon sounds join when their threads call them final. No executions (sneed's yes first).

| Branch | What |
|---|---|
| qnecy8 33457689e | knell, frostbolt, starless maw, blink; the rename psy to mana; it holds 4h55sp (cone of cold, fireball, thunderbolt, telekinesis) |

Made to fit here: `Abilities.json` keeps the finished `ability_*` icons of kkk71h for the four older spells. After the merge no text, def or code still calls the resource psy
(the talent tree "Psy" and the save's own keys stay).

## Before its PC test
- Art steps: `spell-art`, `mind-art`, once.
- Smokes by hand: `spells mind profile feel`.
- Look at: how black the maw is from inside and out, by day and night; the camera's glide after a blink; the slowed time; the ice on the splinter; GPU stat `LiveGas` with a maw open at 4K.

## Still to come in
- pw44lf (shield belts): needs ro6qp7's sounds before or with it. Clashes: `SimSpells.cpp` setDomes (`bolt ? FieldFlyer::Shot : FieldFlyer::Burst`), `AnimalActor.h`, `SkyFallSubsystem.cpp` (kk0xs1's Splinter fall).

## The gate (project memory pr-lessons.md, `tools/pack_gate.py --base 1772ae313`)
1 only the four spells' `psy` became `mana`; the smokes `spells` and `mind` of this branch read it by its new name. 2 the four new phases' sim halves (spells4.cpp) on this pack: see below. 8 no new commandlet.
18 no new smoke. 37 the art order check (`tools/tests/test_update.py`) is clean.
9 every function a game/Source header declares has its body (checked by script on playtest, sky and this pack; tried first on a copy with two bodies taken out: it named both); uecheck 0; the sim as one file has no errors.
