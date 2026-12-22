The main story (sneed, 2026-12-22; `docs/design/story.md`): chapters 1 to 3 as quests with steps. 1 build a base; 2 walk to the
wreck of the *Long Mercy* on the home map and read what the crew left; 3 travel to its rear half. Nine readable entries in a log
book, experience for each chapter, two talents opened by each of chapters 2 and 3, and the Vigil's scouts after chapter 2.
The quest window shows the chapter, its steps and the log book; walking you see the open steps, a marker over the wreck and
the page you just found. The opening: after the landing film the ship goes down burning in the distance, then pieces of it keep
falling for a few minutes, each crash heard late. Contains branches c8ivgi (character profile) and
80c2db (places to explore: the wreck is one of its crashed ships); marks the far half on the travel map when branch 6ul6be is in
too, and burns with branch n2t2mo's entry heating when that is. **Not yet compiled or played in Unreal.**

**Checked in the cloud 2026-12-22** (main at PR 715 plus c8ivgi, and 80c2db at 22ea027): all sim tests and all 42 ctest checks
pass, `check_defs.py` and `uecheck.py` are clean, and the main character walks the real wreck and opens chapter 3 on three 512 m
world maps. The trip to chapter 3's place has no test yet. **Order: c8ivgi and 80c2db go in before this** (c8ivgi alone still wants
PR #640 first, see its note). Before its PR: merge main and check the `quests`, `newgame`, `profile` and `load` smokes' limits. The
wording of the quest and log text is waiting for sneed's choice of writing style.
