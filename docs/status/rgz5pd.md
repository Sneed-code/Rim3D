# Every mugshot alike (2026-12-26)

sneed, 2026-12-26: "the mugshots on pawns are still bad and vary and have different angles". On top of `mks6fz-playtest`, for the playtest pack.

- **Why it still varied:** the fix of 2026-12-11 (PR 619, branch `5szf02`) was never merged. The game still photographed the living pawn, mid-idle.
  PR 619's own test pictures also showed that a photo double alone isn't enough: heads tipped down by the idle, faces at different heights, black backdrop.
- **Now** (`ColonyHudMugshots.cpp`, design in `docs/design/ui-layout.md` "Colonists"): a photo double, with the camera, lights and backdrop fastened to its head and
  sized by its measured head. Works by rule for every body and race; checked in the cloud on the real heads of women, men, orc, panther-, wolf-, fox-, lizard-kin and
  Serpentrix (project files `rgz5pd/mugshots-before-after.jpg`, plain heads without hair or fur).
- **Never compiled or run in Unreal.** Smoke `hud`: `hud_mugshots` (a picture each, head measured, same backdrop colour in all) and `hud_mugshots_steady`; look at the pictures
  in Saved/Smoke/hud/mugshots_a. If faces are too bright or dark: `Hud.MugshotLight`.
- **Not taken from PR 619:** the Alt item labels, the Wear order and deconstruct damage. They are still only on `5szf02`.
- **Merging into later packs:** the mugshot code left `ColonyHudSubsystem.cpp`; the packs' copies of `UpdateMugshots`, `GetMugshot` and `HudLookSignature` there must go.

pr-lessons by hand: 1, 2 the smoke's colony is the one `hud` always used; 3, 4, 5 waits for `Ready`, the double counts frames as well as seconds; 8, 11, 12, 13, 21, 25, 26, 28 don't apply
(the head's axes come from the bind pose, not the bone's Z); 10 all actors, targets and the backdrop are UPROPERTYs.
