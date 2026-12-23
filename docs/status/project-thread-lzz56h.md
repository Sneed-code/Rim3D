# Flaky smoke checks, part 2 (branch claude/project-thread-lzz56h, 2026-12-21)

Builds on draft PR 706 (branch `claude/project-thread-n4u998`, slow-frame allowances with switches), merged with
main. This branch carries all of 706, so 706 can be closed in favour of this one when it goes in the line.

- **Merge with main:** mechs strike timing was fixed on main in its own way (0.1 s plus the longest frame); main's
  version kept, 706's `mechsSlowFrames` switch dropped.
- **gunrange arm-in-gun:** slow frames (under 30 fps) where the solver had the arm clear but the gun was drawn more than
  2.5 cm from where it was solved are counted as frame lag (`arm_in_gun_frame_lag`), noted, not failed. Switch
  `gunrangeSlowFrames`. Frames where the solver itself put the arm in the gun still count.
- **newgame stagger:** pods' touchdowns are recorded at their planned time, not the frame they were seen on.
- **jump:** JUMPTRACE now also logs the air frames, for reading the landing pop.

## What PC logs showed (PR 644 run, 2026-12-20)

- **jump is not an fps problem.** It ran at 60 to 67 fps and still failed: the hips drop 6 to 9 cm in one 13 to 18 ms
  frame about 0.08 s after touch-down (stand, run, sprint), and 37 cm on the walk's landing frame. That is a real snap
  in the landing animation (PawnActor.cpp StartJumpLanding), so 706's slow-frame allowance cannot make jump pass. It
  needs a game fix tuned on the PC.
- **gunrange arm-in-gun is mostly real.** At 14 fps, 836 of 5207 hand-frames had an arm over 2.5 cm in. Many notes show
  the solver's own result inside the gun too (solver 3 to 7 cm, gun 0 to 3 cm from the drawn one), which is the hold,
  not the frame rate. Only part is frame lag (solver clear, gun drawn 10 to 50 cm away). The 4 to 7 "arm outside human
  joint limits" frames are also real or lag; unchanged.

## Not done

- No PR yet (coordinator opens the slot). Not PC-tested. Needs PC proof runs like 706's.
- The jump landing snap and the gun holds are game bugs, left for a PC tuning thread.
