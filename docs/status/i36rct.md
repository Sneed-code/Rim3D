# Status: motion clips and references from Grok videos (branch claude/project-thread-i36rct, on top of 58ea81)

2026-12-27. sneed has a free Grok plan (about 100 ten-second videos a week). Used for motion capture source videos and for reference
videos (weather, fire, collapse, water, vehicles, animals). Which clip is for what: `docs/design/mocap-clips.md`, "Grok batch".

- Source videos: project files `Mocap/grok/`, and on the PC `D:\Archive\Projects\Rimworld-Rim3D\Grok-clips\mocap-videos`. Prompts: `Mocap/prompts/grok1.md`.
- Reference videos: project files `grok-reference/`, PC `...\Grok-clips\reference-videos`. AI pictures: good for look and timing, not proof of physics.
- Cuts: `assets/mocap_clips.json` (`grok_100` onwards). Only clips also listed in `assets/animations.json` are tracked, cleaned and checked.
- `clip_clean.py`: `hold` and `reverse` now work together (DismountTall is MountTall played backwards).
- Every registered clip passes `tools/clipping/check.py` (branch uqvyde) on its 7 bodies.

- `floor` in a cut lifts a fallen or lying body above the floor; `hipsHeight` gives the climbs (LadderClimb, ClimbWall) their real height.
- One person of a pair (CprPress, CarryBeamEnd, ArmWrestle, ToastDrink): red dummy cut out with `tools/mocap/cloud/solo_person.py`, tracked alone.
- All 90 videos are filed: `Grok-clips\` on D: (53 mocap, 37 reference) and the project files. Not made into motions: 101, 129, 130, 132 (130 and 132 are faulty, 129 hides one person behind the other).
Nothing here plays in the game yet: it needs the FBX files copied to `game\Saved\Mocap\<Name>\` on the PC, the art step, and the Unreal hook-up.
No PR until the line is clear.

2026-12-30, everyday life for towns, villages and the fantasy city: 17 more clips from the free CMU recordings (246 registered in all),
37 videos filmed (9 Omni, 12 Meta Muse, 16 Grok; to 2027-01-01), not tracked yet: they wait on the PC's Desktop for a gap between tests. What was filmed and what
comes next: project files `Mocap/prompts/batch8.md`. The one index of all clips: project files `Mocap/INDEX.md` (`tools/mocap/clip_index.py`).

## 1 Jan, smoking and drugs (sneed, first in line)
28 videos filmed with Grok (Muse used up until about 6 Jan, Omni until 2 Jan 6pm), 27 good, waiting on the PC desktop; names and plan: project files Mocap/prompts/batch9_smoking.md. SmokeStandB (free CMU 80_28) is finished and passes the clipping check on 7 bodies. Game side: thread "Add smoking and drug motions".
2 Jan, 3:20am QLD: all smoking and drug clips done (table in docs/design/mocap-clips.md), each passes the clipping check on 7 bodies and the shoulder check. Two-person videos now keep both people (names ending in `_pair`). SmokeLounge was replaced the same day (2 Jan, noon) and SmokeChair, SmokeRailing, SmokeNervous added; all four pass the same checks.

## 2 Jan, 2pm QLD: town life done
All 37 town life videos are motions (38 cuts: the haggling became PairHaggle and PairSealDeal), table "Town life" in docs/design/mocap-clips.md. Each passes the clipping check on 7 bodies and the shoulder check, each preview was looked at; none has run in the game. Whoever merges this runs `tools/mocap/shoulder_check.py <Names> --write` once (branch 2zbqeb), or check_defs there fails for clips missing in assets/shoulders_checked.json.
To know: PairLoadCart has both people on one floor, raise the Partner by the platform; PairPorters needs a chest about 1.3 m long between them; seated clips need a seat at the height in the table.
Grok is stopped (sneed, 2 Jan). If a clip must be filmed: Gemini Omni in the browser.
Left: a copy of videos 218 to 221 on D: (they are in the project files and as grok_batch_smoke4.tar on the Desktop).

