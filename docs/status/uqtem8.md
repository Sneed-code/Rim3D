# Shields sit right, clear back while carrying (2026-12-25)

sneed: shields floated off the back and arm; no shield beside a two-handed weapon; nothing on the back while carrying; winged people show weapons only
while drawn. One rule: `ColonySim/GearShown.h`, design in `docs/design/shields.md` ("Where it is drawn"). Based on PR 730's branch. No new files for the PC, no art steps, no saves changed.

- **Why it floated:** on the back a fixed spot 26 cm behind the figure, not the measured back; on the arm the straps' rearmost
  point stood 5.5 cm outside the forearm bone, and the shield flipped over as the arm swung.
- **Protection is unchanged.** A shield beside a two-handed weapon already gave neither protection nor block (`ApparelStats::activeShield`, ShieldTests).
- **Checked in the cloud:** the rule and the fit (GearShownTests), the fit on 12 generated shield models, stills on small to huge bodies
  (project files `uqtem8/shield-before-now.jpg`, a copy of the rule in Blender), uecheck, all unit tests and simrun checks. **Never compiled in Unreal, never seen in the game.**
- **Not explained:** why the rifle was still drawn over the carried body in sneed's picture; the code before this should have hidden it already. The
  hiding is stricter now (it also covers the moment of picking up), and smoke `carry` fails if a shield or back weapon is drawn while a body is held.
- **PC:** smokes `carry melee holsters`. Look at: the round steel medium shield (a downloaded model, fitted at run time; log line `SHIELD FIT`), the
  shield in first person, a very big body's arm.
- pr-lessons ticks: 1 (melee's raised-shield limits widened to the new place), 2 (both smokes use kit that exists), 4/5 (seen over whole phases), 9 (uecheck), 11 (up comes from the hand and forearm,
  not a bone's Z), 13 (shield placed on the final pose). Others don't apply.

## Merging into later packs (tried 2026-12-25, nothing pushed)

- Clean: `mks6fz-playtest`, `mks6fz-bodies`, `uqvyde`. One file clashes, `WeaponDrawSubsystem.cpp`: `mks6fz-progress`, `-sky`, `-more`, `-world`,
  `37qaqp`, `zapxou`, `4b78f7`. Joined for `more` and `world`, uecheck passes on both; the joined files and the script that joins them
  (`python3 join.py <file>` on the file with its conflict marks) are in project files `uqtem8/`.
- By hand: keep this branch's `UpdateShield` whole (no fixed `WeaponShield...` places, no `GetHarpy()` in it: wings come from the race now);
  keep theirs for `WeaponHitStopExecute` and `bStanding || View.reloading`; in `world` `HoldsHere` must also accept a mesh that carries the shield.
- From `4b78f7` on also set `Use.carrying = View.carryingPawn != colony::kNoEntity || (View.flying.arms && View.flying.prey != colony::kNoEntity);`
  (flyers who carry somebody in both arms). No text clash points at this line.
