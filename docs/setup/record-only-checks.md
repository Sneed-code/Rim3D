# Checks that only write their numbers down

The one list of smoke test rules that measure something but don't fail the test. A rule goes on this list only when it is new
and has never passed on the PC; a rule that already fails tests on main never moves here to get a PR through. A line leaves the
list when it is a real check again. Whoever adds a rule that only records adds its line in the same commit.

| Rule | Tests | Since, why | Where it shows | What turns it back into a check |
|---|---|---|---|---|
| No-pop rule for the controlled colonist (hips, head, feet) | all, whenever somebody is controlled | 12-26. Broke in melee, gunrange, parkour, jump and motion on 12-19 (PR 638), never passed since | `NO-POP CHECK` in the notes, `popWorstShare` (over 1 is a break) | One whole round on the PC with every `popWorstShare` at 1 or less: `Smoke.PopsFail` to 1 in `SmokeTest.cpp`. Breaks that show are bugs to fix first, by test |
| Pops at the end of a clip and on waking | motion | 12-26, new, same reason | same | same switch |
| Feet and pops at the landing of the five falls | jump | 12-26, new, same reason. That each fall lands and ends still fails | same | same switch |
| Other bodies: pops and sliding feet while they react | hurt, fights, duel, melee, motion, handson | 12-19, limits never tuned on the PC | `REACTION CHECK (advisory)`, `reactionPopShare`, `fastPlantDriftCm` | Two rounds under the limits: `Notes.Add` to `Fail` in `FinishPhase` |
| Palms on fixed grips | gunrange | 12-19, limits never tuned | `ASTRA CHECK (advisory)`, `fixed_grip_misses` | Two rounds under 1%: `Fail` in `SmokeTestGunRange.cpp` |
| A weapon jumps while it is drawn or put away. That every weapon is drawn and put away still fails | holsters (phase holsters_draw) | 12-26, new, limit never tuned | `DRAW JUMP CHECK (advisory)`, `draw_jump_share` (over 1 is a jump) | One PC round at 1 or less: `Notes.Add` to `Fail` in `SmokeTestHolsters.cpp` |
| No freeze on an ordinary hit, swing plays to its end | melee | 12-19, never seen on the PC | `ASTRA CHECK (advisory)` | One round without the note: `Fail` in `SmokeTestMelee.cpp` |
| The picture stands still for over 400 ms at the line between two tiles | joinedwalk (comes with the world pack) | 12-26, new, nobody has measured it yet | `NO-POP CHECK` in the notes, `longest frame at the line` | One PC round with every crossing under 400 ms: same switch |
| Chain lightning leaps on to three; flight lifts, steers and sets down (phases spells_chain, spells_flight, spells_flight_land) | spells | 12-27, new, never run on the PC | `CHAIN CHECK`, `FLIGHT CHECK` in the notes; `chainHops`, `floatHighest`, `floatTilt`, `floatBehind` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| Swinging where you click turns the body to the view by the blow (phase swing_click) | melee | 12-27, new, never run on the PC | `CLICK CHECK (advisory)` in the notes | One PC round with a swing, under 35 degrees off and no turn over 60 in one frame: `Notes.Add` to `Fail` in `SmokeTestMelee.cpp` |
| Walking slowly under a swing, planted for the blow (phase swing_walk) | melee | 12-27, new, never run on the PC | `WALK CHECK (advisory)` in the notes | One PC round with 2 swings, over 0.2 m winding up and no frame over 0.4 m: `Notes.Add` to `Fail` in `SmokeTestMelee.cpp` |
| A singularity opens, is drawn, takes what lies loose, a wall leans to it and stands straight again (phase spells_singularity) | spells | 12-27, new, never run on the PC | `WELL CHECK` in the notes; `wellFlying`, `wellLeant`, `wellLeantCm`, `wellWorstMs` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| Time stops: the world's clock stands, nobody else moves, whoever cast it keeps their colours, and it runs on (phase spells_time_stop) | spells | 12-28, new, never run on the PC | `STOP CHECK` in the notes; `stopFrames`, `stopPace`, `stopMarked`, `stopStirredM` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| Shockwave, blast wave and dragon's breath go off, are drawn, throw a raider, and the two fires are live (phases spells_shock, spells_blast, spells_breath) | spells | 12-28, new, never run on the PC | `SURGE CHECK` in the notes; `surgeFrames`, `surgeFront`, `surgeLive`, `surgeThrownM` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| Roots come up round a man and round a muffalo, break the ground, hold them where they stand, and come apart when torn (phases spells_roots, spells_roots_beast, spells_roots_torn) | spells | 12-28, new, never run on the PC | `ROOTS CHECK` in the notes; `rootsLateSeconds`, `rootsWorstMs`, `rootsHeldMoved`, `rootsPieces` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| A meteor is called, falls, strikes, throws up earth and sheds lumps (phase spells_meteor) | spells | 12-28, new, never run on the PC | `METEOR CHECK` in the notes; `meteorFallFrames`, `meteorEarthFrames`, `meteorLumps`, `meteorWorstMs` | One PC round without a note: `Notes.Add` to `Fail` in `SmokeTestSpells.cpp` |
| Battle frame rate against the last run | battle | 12-19, sneed uses the PC during tests | `FPS WARNING (report only...)` | Stays a report: the frame rate depends on what else runs |

After every PC round the thread that owns the PR reads these numbers and updates or removes the lines.
