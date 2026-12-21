# Smoke switches (slow-frame allowances and the battle fps compare)

Added 2026-12-19 (branch `claude/project-thread-n4u998`). The PC smokes run in real time at whatever frame rate the PC
manages; with other work running that is 8 to 15 frames a second, and some checks assumed about 30. These fixes give
those checks an allowance that only kicks in on frames slower than 30 fps (or, for the two build-time checks, in
proportion to how slow the PC's frames were), so on an idle PC every check is exactly as strict as before.

Each fix has its own switch. They live in one file on the PC, shared by every copy (the game folder, the PR line's
copies) and read at the start of every smoke run, so a switch takes effect from the next run with no PR:

`%LOCALAPPDATA%\Rim3D\SmokeSwitches.json`

No file, or a switch left out, means **on** (the new behaviour). `false` turns that one fix off and brings back the old
strict check. A run with any switch off says so in its notes ("Smoke switches off (old strict checks): ...").

| Switch | Smoke | On (new) | Off (old) |
|---|---|---|---|
| `jumpSlowFrames` | jump | hips may move 6 cm per frame at 30 fps or faster, the same 180 cm/s over a longer frame | flat 6 cm per frame |
| `meleeSlowFrames` | melee | swing_blow: 0.13 s, plus how much the frame was longer than 30 fps; swing_flow: a late blow on a frame under 30 fps, late by no more than that frame's steps, is noted, not failed | flat 0.13 s; any late blow fails |
| `gunrangeSlowFrames` | gunrange | arm-in-gun: on a frame under 30 fps where the arm was solved clear of the gun but the gun was drawn more than 2.5 cm from where it was solved (it moved since), the frame is counted as frame lag and noted, not failed | every such frame counts toward the 2% limit |
| `fireChunkTiming` | fire | 50 ms per ground chunk, times how busy the PC was (phase mean frame over 50 ms, at least 1) | flat 50 ms |
| `horizonBuildTiming` | horizon | 8 s first build, times how busy the PC was (phase mean frame over 33 ms, at least 1) | flat 8 s |
| `levelsMorning` | levels | the clock runs on to 10:00 in one frame | 30 ms of steps a frame for 8.5 s |
| `battleFpsCompare` | battle | report-only fps compare (below) | nothing written or compared |

One switch works the other way round: `steadyClock` is **off** unless set to `true` (`steady-clock.md`).

To turn one off, paste this in PowerShell on the PC (change the name; add more lines inside the braces for more):

```
New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\Rim3D" | Out-Null
Set-Content "$env:LOCALAPPDATA\Rim3D\SmokeSwitches.json" '{ "meleeSlowFrames": false }'
```

To turn everything back on: `Remove-Item "$env:LOCALAPPDATA\Rim3D\SmokeSwitches.json"`.

The mechs strike check got its own slow-frame allowance on `main` (0.1 s plus the longest frame, at most 0.1 s), so it
has no switch here.

## Battle fps compare (report only)

Every `battle` smoke run (not the Debug page's battle to watch) appends a line to
`%LOCALAPPDATA%\Rim3D\SmokeFps\battle.jsonl`: time, commit, branch, average fps, battle minutes, and whether other heavy
work was running (compilers, shader workers, Blender, robocopy, Codex/agy, a second Unreal). A run is "clean" when none
was. A clean run on `main` (the game folder) is a baseline. A clean run from a PR copy is compared with the newest clean
main baseline of the same length; a drop of more than 10% is written into the smoke's notes and the log as
`FPS WARNING (report only, not a fail)`. It never fails a PR. Without a clean main run on the PC there is nothing to
compare with, and the note says so. The battle's seed changes every run, so a single warning is a hint, not proof.
