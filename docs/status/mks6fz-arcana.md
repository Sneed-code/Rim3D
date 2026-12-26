# Medium pack "arcana" (branch mks6fz-arcana, on mks6fz-fights)

All spells, and mana in place of psy. No executions (sneed's yes first).

| Branch | What |
|---|---|
| qnecy8 434dacec | knell, frostbolt, starless maw, blink; the rename psy to mana; it holds 4h55sp (cone of cold, fireball, thunderbolt, telekinesis) |
| hku3qo 2a8889be4 | focus: time slows while aiming; an action bar of 14 slots whose keys and order can be changed |
| rjaht2 4c5fc4475 | the Onlooker, a floating eye monster whose looks hurt, with real drool (three sizes, five hides) |
| pw44lf 7ac40a3fc | three shield belts that work, one round force field for belts, domes and the seraph |
| ro6qp7 f72559869 | Astra's sounds for every weapon, blasts, fire, belts and spells; a cue with her files plays only those |

Made to fit here: a straight spell bolt meets a field as a shot, a spreading spell as a burst (`SimSpells.cpp`). `Abilities.json` keeps the finished `ability_*` icons of kkk71h for the four older spells. After the merge no text, def or code still calls the resource psy
(the talent tree "Psy" and the save's own keys stay).

## Before its PC test
- Files into `Rim3D_Codex`: `pw44lf/shield-belts.tar.gz`, `rjaht2/onlooker.tar.gz`. File into `Rim3D_Codex\_backlog`: `ro6qp7/Weapon_Sounds_2.tar.gz` (its thread copies it once 730 is through).
- Art steps, once each: `spell-art`, `mind-art`, `codex-models`, `codex-art`, `animal-art`, `belt-art`, `wet-look`, `astra-gun-sounds`.
- Smokes by hand: `spells mind profile feel hud belts clusters animals load`.
- Look at: how black the maw is from inside and out, by day and night; the camera's glide after a blink; the slowed time; the ice on the splinter; GPU stat `LiveGas` with a maw open at 4K; the belt's bubble round a
  running person and the Centurion's dome. Listen for: loudness, long bursts, the flamethrower's joins.

## The gate (project memory pr-lessons.md, `tools/pack_gate.py --base 1772ae313`)
1 only the four spells' `psy` became `mana`; the smokes `spells` and `mind` of this branch read it by its new name. 2 the four new phases' sim halves (spells4.cpp) and of `belts`, `spells`, `mind` played on this pack: on the smokes' seed 42 the knell has 3 pulses, the splinter its cold burst, the maw opens, the blink goes 12 m; 4 of 4 shots stopped, belt breaks, dome up; steel and a person thrown. 8 new commandlet BeltArt: all its pictures are in its pack, none optional.
18 new smoke `belts` has its rule; the rest of its gate is ticked in pw44lf.md. 37 the art order check (`tools/tests/test_update.py`) is clean.
9 every function a game/Source header declares has its body (checked by script on playtest, sky and this pack; tried first on a copy with two bodies taken out: it named both); uecheck 0; the sim as one file has no errors.
12-26, for hku3qo and the newer qnecy8: 3 `mind_focus` waits for the slowed time itself; its clock only reports seconds, and the focus (4 s of the player's own time) is 0.8 s of the 3 s the phase has. 1 only the slot numbers of the bar changed, no smoke names a key. Custom depth stencils 45 to 48 are used by nothing else. 2 the sim halves of `spells`, `mind` and `belts` ran again on this commit: all three pulses strike the same person (seeds 42, 7 and 3) and move them 2 to 10 m, the maw opens, the blink goes 11 to 12 m.
12-26, for rjaht2: 7 every creature the PC makes is on the art list, a test looks now (two of the monsters in `fights` were not). 9 merge kept the pack's own clock for limp bodies.
