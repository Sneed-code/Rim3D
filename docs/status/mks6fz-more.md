# Packed group "more" (2026-12-24)

Branch `claude/project-thread-mks6fz-more`, on top of `mks6fz-sky`. No PR until the coordinator says so. **Never compiled in Unreal.**

**Holds:** `j1te75` 4e369df97 (slave overseeing), `xsjp30` c9e77c7ef (job titles beside names), `31sfau` dba3334ad (natural ground smooth by one rule),
`dwphya` 998c7ede5 (jungle that holds up close), `rm19xx` 391c89dc0 (the ship's persona Dunnage, a page on the character screen, and the quest that opens the talents; no gynoid). 
Added 12-24 at once: `dprq3q` ae52e28d6 (living economy), `iytdq6` 25856a6a8 (beliefs, the Party Line, towns of 60), `3rk0iu` 4097cbe7a (boats, fishing), `bc2w0h` 2990a2e6b
(motions round 2), `8739yj` 0c034c329 (feasts, weddings, holidays), `rppb7h` 29f072bff (concubines, the role, massage), `h4cfdf` 7e2c6c2a0 (wildlife). `puuo1a` a111db4f2 (swimming, pools).
Later on 12-24: `iytdq6` 29c0dc0cc (the Guess), `8bzruw` f1b428366 (loose things), `hewip4` d7b762c29 (race voices), `rppb7h` c828da5f8 (massage for
everyone), `pqcpx5` 6d823a658 (smokes boats, feasts, scenes, insectlair), `au80ad` 851e65f57 (the few children of Thalassa).
`bap06y` 586aae913 (telekinesis, ability bar; art step mind-art, smokes mind profile riding) and `dprq3q` ba207cf13 (goods wagons, freight trains; `dprq3q/wagons-pack.tar.gz` into
Rim3D_Codex; smokes convoys railway trade hud).
12-24 evening, final versions: `8bzruw` 39836b42 (loose limbs, wheels), `t608v0` b04aef736 (fireball, thunderbolt, grenade path; holds bap06y b4ca317d), `dprq3q` 1ba0f59f0
(wagons, packs fitted to each animal), `37qaqp` 0bfebb8b1 (melee, holds PR 638), `olpy5e` 2a615620d (all cloth), `hewip4` 8aa3f71a (race voices), `5vezlm` c2f190fc (a people, a town and
raids for every race), `ise5x4` cefb64274 (12 animals with bodies of their own; muffalo and yak got their own packs here), `iytdq6` c7efb838 (monsters, the Guess hunts), `t608v0` 2939cc254 (spell effects).
Not in: `0xse71` executions (sneed rejected the moves 12-24; they are being redone).
Fixed here: town children walked through the market and the pit on their way (their paths now go round, `TownChildren::goesAstray`).
Each has its own note here. Later finished branches join this group.

**On the PC, in this order**

1. Everything `mks6fz-sky.md` names, the files `j1te75.md` names, and `9fzws3/ship-core-models.tar.gz` unpacked into Rim3D_Codex (`rm19xx.md`).
2. Only right before this group's own test: `_cloud/dwphya/PlantLibrary_new` over `PlantLibrary` (`dwphya.md`). Earlier groups use the old plant models.
3. From project files: `3rk0iu/boats-pack.tar.gz.part-*`, `iytdq6/town-kit.tar.gz` (instead of sodt7p's pack), `8739yj/feast-pack/`, `rppb7h/models/MassageTable`.
4. `puuo1a/pack/pool-pack.tar.gz.part*` (sums beside it): PL_* into Rim3D_Codex, assets/raw/pools, the six Swim clips and PoolSitIn, PoolPullOut, PoolLadderIn, PoolLadderOut.
5. New clips in `game/Saved/Mocap/clean`: those of `8739yj.md`, PairShoulderRubA and B, PetAnimal, SeatedIdle. PairSurgery and PairSurgeryPartner are new files under old names.
6. `au80ad/children/Child_*.glb` into assets/raw/children, `iytdq6/party-guess.tar.gz` into Rim3D_Codex.

7. `ise5x4/animals/*.glb` into assets/raw/sketchfab/rim3d-animals-4/clean. `WG_facts.json` of the newest `dprq3q/wagons-pack.tar.gz` (the rest of it is there already).
8. Only right before this group's own test: the whole `5vezlm/town-kit.tar.gz` over Rim3D_Codex (784 pieces, 254 of them new versions; it replaces every older town kit and the feast pieces).

Read the log of step `convoy-packs`: for the muffalo and the yak it says `PACKS WARNING` 25 and 20 mm (their belly at a gallop), which the long coat hides; for any other animal look at it.

`python tools/pack_files.py --ref origin/<branch>` names whatever is still missing (list: assets/pc_files.txt).

State 12-24 5:50pm QLD: every file of points 1 and 3 to 6 is on the PC and checked, except the ones that replace a file older groups still use: they wait in
`C:\Dev\Rim3D-cloudxfer\mks6fz\swap` (22 town pieces, now replaced by point 8; Chemfuel); swap them in right before the test of the group that lists them.

**Joined up here:** who may be with whom has one check, `SocialSystem::romanceAllowed` (from `j1te75`); `rppb7h`'s concubine rules (free adults only) sit on top of it.
Caimans eat out of the fish stock people catch from (`Sim::wireWaters`).

**Smokes to add by hand:** `profile quests hud panels sky fire water roads levels horizon load animals pool oil boats feasts scenes insectlair melee devtravel spells mind feel convoys railway buildings motion clothes gore screens rest fights`.

Not asked for until each has a pass on main (pr-lessons 43): `hurt handson trade sound world`; `sites` and `animals_close` are no smokes, `duel` never ends. Five smokes only write down what
they measure for now: docs/setup/record-only-checks.md. By hand: frame rate on a hillside with
"Smooth ground" Off, Low and High, stutter while sprinting and driving; the forest's edge from 2 m and 10 m.

12-25: `fznncp-more` 1a2f1611d (47 fixes from long games). Blasts reach cloth by the wind only (`UWindSubsystem::Blow`); `UClothSubsystem::Blast` is gone, it would have pushed twice.

## 12-25: wounds of the winged races

- 65ojmo d1024323c is in: holes and rips in hurt wings, a torn neck edge, a wing mends by itself. The art step harpy-art runs again; smokes gore, flight.
- Every Blender art step now fails when its script crashes (tools/update.py). Before, it counted as done and the next step failed.

- 5vezlm 3d486f3a (towns on floating islands; town-kit.tar.gz 873 pieces, remade 12-25), rppb7h 8a494c980 (massage table, clips PairBackRubTableA and BackRubTableLie),
  t608v0 e5f6cb10 (casting motion; spell-art runs again; smokes spells, mind).
- No town belongs to a people without pawn kinds any more (the sleepers in sealed pods owned some: they stood empty). Their places go to the next people.
- Goods trucks take no climb steeper than they can step up (`ConvoySystem::plan`): they backed off and tried again for hours. No gentle road: they come with animals.
- Robbers whose truck got away go home.

Added 2026-12-25, evening: `65ojmo` d6803f0bf (loose heads and limbs, jaw and tongue; no new files) and `4b78f7` e79d0f765 (softer carry in both arms, with the
tails of `zapxou` f05642ed). Art steps `kin-parts`, `kin-art` and `creator-bodies` run again; smokes `gore` and `flight`. The towns' 69 surface sheets are in project files
`mks6fz-later/town-sheets` and go into `Rim3D_Codex\TN_Textures` right before this pack's test.

12-25, night: `4h55sp` c2732e0e2 (cone of cold on key 7, casting as a push of the whole body; the one branch for all spells). Art steps `spell-art` and `mind-art` run again. Smokes
`spells`, `mind`, `profile`, `feel`, `gore`. To measure: the GPU stat `LiveGas` while the cold wind blows, `worstShowMs` in the log of `spells`; first look at the ice in the engine's light.

12-25, night: `uvqf7f` 38e3e42bb (skin that stretches, with the newest egg laying of `x9nzvn` f0f187ccf). Art steps `makehuman-garments` and `suit-art`, then `cloth-art`, run again by themselves.

## The gate before its PC slot, 12-25 (`tools/pack_gate.py --base` the pack sky; lessons: project memory pr-lessons.md)

- Test older than the rule: 34 changed defs are named by tests; what changed is looks, word lists, recoil and a monster flag. `motion` and `idle` read the clips' numbers from the data.
- Scene that can't work: the sim halves of all nine new tests ran in the cloud. **Three would have failed, fixed:** `convoys` had no world, so no goods on the road;
  `rest` made three men lay eggs (only women do, now they are); in `spells` the two people who are to be frozen walked off or jumped aside (now they stand and look away).
  `boats`, `feasts`, `insectlair`, `mind`, `pool`, `scenes` do what their tests wait for.
- Pointers freed while in use, bones' axes, easing by the frame, clock checks, absolute paths: nothing new. Ragdolls: one new line in `AnimalActor.cpp`, the
  carcass that already falls by its clip when its model is in other units.
- Art steps: `child-art`, `mind-art`, `spell-art`, `convoy-packs`, `eggs`: every file they stop on is in Git, made by a step before, or on `assets/pc_files.txt`.

12-25, night: `qimiaf` 861f3339a (face sliders of their own for the animal races, feather patterns). Art steps `creator-bodies`, `garments-fit`, `stumps-fit`, `kin-parts`, `kin-art`
and `harpy-art` run again, once for all the races' branches here. Smoke `rest`; `creator` is a play mode without an end, never in the line.
Two faults of the game found by a caravan's visit to a town (seed 42) and fixed: the town fell asleep round its visitors after an hour, so they could never leave (most colonists carry
no side, the check looked only for those with one); and a town beside a river was levelled lower than its water and flooded (fixed in the pack progress).

12-26: the smoke `flight` made its Serpentrix from a bare pawn, which can't become another people: `flight_arms` could never have passed. Fixed (they get looks first), its two carrying phases played through in the
cloud: 336 steps in the air, 65 walking with somebody in both arms. New automatic check `bare-pawn` in `tools/check_lessons.py`.

## 12-27: tested in two halves

The first half, town life, is the pack `town` (docs/status/mks6fz-town.md) and goes to the PC right before this one, so what this pack adds is: melee 37qaqp, cloth olpy5e, voices hewip4, animal
bodies ise5x4, casting and spells t608v0 and 4h55sp, race towns 5vezlm, Serpentrix and Buteos 4b78f7, wings at rest zapxou, lizard-kin klsapb, gore 65ojmo, eggs and stretching skin uvqf7f,
face sliders qimiaf, and the long-game fixes fznncp-more. The town kit of 5vezlm (873 pieces) and its 69 sheets are swapped in after the town pack's test, right before this one's.
