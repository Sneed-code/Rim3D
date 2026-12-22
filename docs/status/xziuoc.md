Quests that use the world (sneed's gap list, item 9; `docs/design/world-quests.md`): ten jobs (rescue, salvage, hunt, investigate,
raid, defend, escort, deliver, trade, break a town) drawn by rules from places, towns, people, goods and 13 twists, each with choices that
cost or pay something, and a choice at the end. All wording is in `data/defs/QuestTexts/QuestTexts.json`, waiting for sneed's
choice of writing style; the tests keep it from giving the story away. A cleared place can be made the colony's own (its old
holders may come back for it). Known places are marked on a new small map in the overseer view, on the world map and in the
quest window. sneed can tune all side quests, the six older ones too, in a menu in the quest window. **Not yet compiled or played in Unreal.**

**Order:** after c8ivgi, 80c2db, g4wdww and 6ul6be, which it contains. Overlaps: `QuestPanelSubsystem`, `SimSubsystem.cpp`,
`Sites.*` (80c2db has newer work in SiteGen/SiteDress, not merged here), save sections `quests` 3 and `sites` 2.

**What only Unreal can prove** (smoke `quests`, three new steps `quests_map`, `quests_errand` and `quests_tune`; also run `load`, `hud`, `screens`):
- it compiles; the small map draws, is readable, and does not sit on top of other panels bottom right;
- the map picture costs no visible hitch every 8 seconds on a 1024 m map with a large base;
- a click or drag on the small map moves the camera to the right spot, north the right way up;
- the quest window's choices, hints and place list fit at sneed's screen size, and long texts wrap;
- the marker over a quest's place in the walking view stands on the right spot on an away map;
- the world map's marks and "plan the trip" button for several places at once;
- a held person, a guest and a claimed place look right (guests use the ordinary colonist bodies).
- the tuning menu: sliders, Copy and Paste, and `Saved/QuestTuning.txt` coming back after a restart (smokes don't touch the file).

**Checked in the cloud 2026-12-22:** all unit tests (ten parts) and the other 42 ctest checks pass, `check_defs.py` and `uecheck.py` are clean. A
24 day run with random answers: 79 offers of 13 kinds, no quest stuck, every save loads to the same game. Before its PR: merge main.
