# Jump, gun range, climbing, melee and aircraft smokes: the real causes fixed (2026-12-22)

sneed 2026-12-22 ("do it all", item 1): the smokes `jump` and `gunrange` had never passed on the PC, and blocked 638 and
644; `parkour`, `melee` (block, duel) and `aircraft` were added by the coordinator. Builds on `claude/project-thread-lzz56h`
(= draft PR 706 + main), so **this PR replaces 706**. Causes read from the PC's saved logs, clips and gun models.

- **Jump** (game bug, `PawnActor.cpp`): the landing clips were started about 0.1 s late in themselves, so the hips dropped
  6 to 37 cm in one frame. Detail: `souls-combat.md` "The jump's landing". The check now measures speed, not cm a frame,
  and also fails a landing that stands straight and then sinks (the old bug).
- **Roll landing** (game bug): the placing let go in one frame at the end; now it fades with the clip.
- **Climbing** (sim bug, `Parkour.cpp` `startDrop`): after a slow frame the body stuck on a wall's top. New unit test.
- **Gun range** (game bugs): the gun ran one frame ahead of the hands (`WeaponDrawSubsystem::OnHandsFinal`), and the
  stocks of 17 big guns sat inside the arm (`hold.places` in the gun defs). `weapon-hold.md` "Arms clear of the gun".
  The check compares gun and arm of the same drawn pose; the slow-frame allowance from lzz56h is gone.
- **Melee block and duel** (stale test): weapon guarding is off since sneed's 2026-12-02 wish; the test follows the game.
- **Aircraft** (stale test): the war sky pack's tank is 200 s since #584; the fuel check and the burst fit that, and the
  quad bike is asked for again if the rider was still busy.
- Kept from 706/lzz56h: melee, fire, horizon and levels allowances for slow frames, the battle fps note
  (`docs/setup/smoke-switches.md`). `jumpSlowFrames` and `gunrangeSlowFrames` are gone.

- **Slow frames, pre-flight 2026-12-22** (main with 640 merged in): at 8 to 15 fps the jump smoke takes the ground from the
  standing jump, the climb from standing waits a third of a second (not 20 frames), and the motion smoke half a second (not
  30 frames). The gun range's Tab check is a note when nobody is alive within 20 m. The protagonist's skills start at 0
  now: the melee smoke's gladius still lands 6 blows in its 9 s (sim run, seed 42).

## First PC test (2026-12-22 evening): it compiled, 8 of 11 smokes passed; the other three fixed

- **gunrange** (1170 of 16353 hand-frames with an arm in the gun, 371 off the grip): real holds. The first search had the
  wrong left hand place for guns with a real model. 16 guns and the magnet gauntlets re-fitted, `offHand` in
  `assets/guns.json` included (so the art step `gun-art` runs once, under a minute). The smoke's note counts the bad
  frames per gun.
- **jump** (hips 469 cm/s for one frame, a foot 13 cm off its line): the landing clip ran one frame ahead of the body, and
  the take-off clip blended in too fast out of a stride (`PawnActor.cpp`).
- **parkour** (never vaulted): the test before it kept running to the map's edge, where the sandbags stood. It stops
  after the wall now.

## Second PC test (2026-12-22, 10:37pm): parkour passes; jump and gunrange each failed on one thing

- **jump** (`jump_run`, a foot 45 cm off its line in one frame): the take-off always played the left foot's clip from its
  start, so at half of all strides the legs swapped over in the air. Old behaviour, in main too. Now the clip and the
  moment in it are picked by where the feet are. Model over 160 jumps a gait at 25 to 80 fps: none over the limit.
- **gunrange** (319 of 8370 hand-frames, limit 167): a target had come to arm's length and hit the player, so the view
  whipped round and the aimed gun swung up to 60 degrees off the body, through the left arm (also in main, and what took
  the left hand 5 to 19 cm off the launchers). Lead limited, and the gun follows a body that is thrown back. The Hellcat
  and charge rifles' holds were on a knife's edge: nine guns re-fitted with room to spare, the hand lower on the grip.
  Detail: `weapon-hold.md` "Arms clear of the gun".

## Third PC test (2026-12-23, 11am): jump, gunrange, parkour, melee and aircraft pass; motion failed by chance

- **gunrange**: 9 of 8350 hand-frames with an arm in the gun (limit 167), 15 off the grip. **jump**: nothing over a limit.
- **motion** (`Motion_SidestepRight`: "the pawn actor never played the clip"): the PC froze for 5.8 s in one frame, the sim
  caught up the 0.4 s it may, and that is the whole sidestep, so no picture was drawn during it. The smoke now plays a clip
  again (at most three times) when a frozen frame took all of it; one missed at a normal frame rate still fails.
- The same freezes (5 to 6 s, now and then) are in the logs of PRs 652 and 644 of 12-20 and 12-21, so they are not from here.
  Cause unknown.

**For PR 638:** the parkour fails in its runs (foot 50 cm in the wall, a metre's snap on the top) come from its settle
layer, not from main: patch and merge notes in `/mnt/project-files/ef3uyw/`.
