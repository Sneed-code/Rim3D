# Combined branch 7, progress: how you get ahead in the game (2026-12-23)

On top of `mks6fz-empire`, never inside it. Its PR comes after empire's, when the coordinator says.

- **Holds:** `p8gwn4` cd3421fb9 (fly-anywhere camera, F4), `0zbfaf` 85b8473ca (levels 1 to 100 from quest XP, first talents, high jump, night vision, one rule for
  every fall), `3nrc2z` af7d7ab52 (fast travel between visited places, caravans in real time), `h88fip` 671d21f35 (a menu to spawn any event), `7wu4mf` 2e8c8008d
  (railway, port town, roads between towns, with the fixed start map `bn7uf0` 9e4188dc5), `dr2gnq` 3767654aa (real magazines and reloading, with Astra's 26 guns
  `e0y45k`), `favtxw` 3206fd6e9 (first quests, difficulty, event timing), `5avmlk` 818099b64 (power poles and hanging wires), `gcu6pv` (oil, pipes,
  refinery, plastic, fuel), `85hmdp` 1cd8cfd9c (factions, reputation, raids with goals). Each has its own note here.
- The joined world (`qqbk8o`) has its own group, `mks6fz-world`, last of all.
- **Compiled in Unreal 12-23:** 306645d2e (only the first three). What came after it has not been compiled.
- **PC files first:** `7wu4mf/railway-pack` (project files) Astra's guns (`e0y45k.md`), `5avmlk/powerlines-pack`, `gcu6pv/oil-models` (replaces the old `Chemfuel` model).
- **Not here:** floating mountains `7hxvjo` (it contains the harpies, so it goes with the bodies merge), then insectoids and caves `ud3xgp`.
- **Clashes solved:** the lists of keys (`KeyBindings.h`) and of smokes (`smoke_map.json`); both sides kept; the bigger
  magazine talent now counts in every gun's real magazine (`combatGunOf`).
- **World generators:** 1 noise, 2 planet with the first factions, 3 the home world, 4 planet with all factions. The home world has all factions round its own five towns.
- **The cruiser's crew are elite now** (factions) and everybody reloads: a dozen riflemen without armour lose the fight aboard, in marine armour with
  charge rifles they take the ship with 11 of 12 up (ShipDeckTests).
- **Bug fixed:** a caravan leaving where deep water lies past the edge stepped from side to side for days and never set off.
- **Changed while merging:** the wreck of the Long Mercy lies on the place the start map keeps for the ship (`holds` on the area); shots at
  somebody up a power pole go up there; a torn wire lies on the floor under its end; poles never need plastic.
- **Smokes:** quests, wires, oil, power, flymode, devtravel, screens, profile, hud, load, parkour, horizon, orders, jump, saves, devevents, railway, gunrange, melee. `flymode` and devtravel's two fast travel phases are new.
- **Smokes to add by hand:** `quests wires oil power flymode devtravel screens profile hud load parkour horizon orders jump saves devevents railway "gunrange -GunRangeScript" melee`.
  `trade_gift` is off the list: it has no pass on the PC on record. Play it once alone in a gap.

## The gate before its PC slot, 12-25 (`tools/pack_gate.py`; lessons: project memory pr-lessons.md)

- Test older than the rule: 34 changed defs are named by tests. Looked at: the Concord never turns hostile now, `landers` still passes (its lander fires all the
  same); tanks start full, so the aircraft tests fly; story chapter 1 has 3 steps and chapter 2 has 1, as `quests` wants; no test times a reload.
- Scene that can't work: the sim halves of `landers`, `devevents`, `wires`, `oil`, `quests` and `railway` ran in the cloud on this pack's data. **Found and
  fixed:** `devevents` would have failed, its wood left no clear ground for a lander. `flymode` has no sim half; its limits leave wide room at 8 fps.
- Pointers freed while in use, bones' axes, easing by the frame, clock checks, ragdolls, absolute paths: the script finds nothing new in this pack.
- Models in other units, unlit models: no new animals in this pack. Rows off the map: no test's list grew.
- Art steps: the pictures `wire-art` reads and the models of `astra-guns` are on `assets/pc_files.txt`. Blender steps stop on a crash now.

**Added 12-27: mbb1ej deb56da9**, the smoke `fights` rewritten (docs/status/mbb1ej.md). Run it once alone after this pack's PC build; it goes on a list only after a pass. Its fail lines
and the note `turn_and_shoot` go to that thread. Joined by hand: it stops after 12 shots, and a reload counts as the refill it waits for.

**Added 12-27: 816wfz a76752e3**: by day under trees the camera may open up 3.5 stops (`canopyBrighterEV` in data/look.json); noon in a forest was nearly black in `gunflash`'s
pictures. Look at `gunflash_noon` (readable?) and at a sunlit clearing seen from under trees (not burnt out; else lower the number). Smokes `gunflash look`.

**Added 12-27: the known fault of `carry` (docs/status/mks6fz-playtest.md) at its likely cause.** The deepest spot was the furthest point of the one back against the nearest of the
other anywhere in the same 2 by 3 cm cell. A body tipped 58 degrees over a jump pack's top edge falls about 3 cm within one cell, so a body just touching counted as up to 3 cm
deep. Now both are compared at the same places (`depthIn` in CarryPose.cpp; tests with slopes up to 58 degrees and with a real 3 cm spot, which is still found). The limits are
unchanged; the branch "KNOWN FAULT" is gone from the smoke. The fit uses the same measure, so on a pack the body should also lie closer. **Not run on the PC yet:** `carry` four
times alone after this pack's build. If a spot over 4 cm still shows, it is real: read the "BodyCarry backs" lines.

**Mended 12-28 after this pack's trial on the PC (hud, oil, railway passed):**
- `melee`, swing_flow: a blow drawn 2.8 steps late with no slow frame. The picture now catches up by the blow itself (`UpdateMotionClip`), and a blow over 2 steps late writes
  "Blow drawn ..." with its clip, drift and last hit-stop into the log. Three runs then showed the cause: somebody struck
  just before their own blow was held by the hit-stop. Such a stop now lasts only as long as the blow can make up (`ASimPawnActor::HitStop`, bStruck).
- `wires`: the tool was picked in the same frame as the game started, before the build menu had read the new game's list. A phase `wires_place` comes first now
  (tools/check_lessons.py menu-at-start finds this fault).
- `carry` with a jump pack: 4.8 to 8 cm "deep" at the pack's top edge, where the carried body falls away by up to 70 degrees. The depth was read straight out; it is now read by the
  shortest way out (3 cm straight out of a 58 degree slope are 1.6 cm), and the body is laid 1.5 cm further off a pack than before. Limits unchanged.
- `fights`, ragdoll: 400 damage burst the target, so there was no body to look at. 110 kills (12 of 12 in the cloud) and leaves it whole,
  once the target is healed first (on a torso shot in the phases before it burst too).
- `carry` with a jump pack, second round: backs right in four of four runs, heads 0.3 and 0.6 cm into each other in one. Over a pack the fit now keeps 5.5 cm between them instead of 3.
- `quests`, quests_list: it looked for the story's list after quests_errand had started a game of its own without the story. It now comes before the errand.

**Mended 12-29 after PR 737's test (37 of 38 smokes passed, `gunrange` failed):** the holds of 13 guns fitted to the new models, and guns
that are loaded far from the body come within reach of the loading hand (docs/design/weapon-hold.md, reloading.md). `gunrange` had
its pass from before the new guns: `pack_gate.py` now refuses a pass older than what the smoke draws. `gunrange` passed twice in a row on the PC on
fd4035f89 (before: 1295 frames with an arm in the gun and 760 with a hand off its grip; now about 110 and 20). Still open: the rocket launcher at rest touches the right arm by up to 3.2 cm.
