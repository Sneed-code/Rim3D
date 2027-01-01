# People look at each other (branch buo47y, 2027-01-01)

On mks6fz-next 27caec79a. No PR of its own: it goes in the pack after it. Never compiled or seen in Unreal.

**What is new:** passers-by, somebody who stands and watches, eyes that meet, glances in company, and faces that say what they think of the other. All in
`docs/design/looks-between-people.md`. Every race, towards the player and each other.

**Since 3523cf794:** the head turns less and more gently and tips slightly up or down ("How the head moves"); `look.yawMax` 72 to 55. A check that every race, also a later one, has the
faces: `tools/tests/test_feelings_faces.py` and smoke phase `gaze_races` (records only).

**Checked in the cloud:** `LooksBetweenPeopleTests.cpp` (8) and the old `LivelyTests.cpp` pass; 80 people cost 0.1 ms a frame; uecheck, simcheck of the changed files, check_defs.
The sim half of smoke `gaze` was played: the friend looks back 78% of the time with a smile (0.77), nobody looks once the player turns away, blood gives disgust (0.60) and some fear
(0.36). It found one fault in the scene: an opinion given before the first second is lost.

**On the PC:** nothing to copy, no art step. Smoke `gaze` (records only, `docs/setup/record-only-checks.md`), then `idle` if it has a pass. Look at the pictures of `gaze_watch` and
`gaze_bloody`: is the face readable at 1.8 m, and not too much?

**When joining**
- `BodyLife::choose` takes the sim as its first argument, and the order of `LookWhy` has two new entries (`Watcher`, `Company`): keep both sides' entries, strongest first.
- `PawnActor.cpp`, `UpdateLiveFace`: the block "What it makes of whoever it looks at" stands right before "The fight faces on top". Branch h25p5u changes the same file and `eyes.md`.
- Branch k8bd1r (cutscenes) adds `BodyLife::direct` and `undirect`; scenes set a face with `feelsNow`. While a scene directs somebody, `choose` must not run for them.
- A new race needs nothing. A new kind of fright or friendship goes in `BodyLife::feelFor`.
