# Every mugshot alike (2026-12-26)

sneed, 2026-12-26: "the mugshots on pawns are still bad and vary and have different angles". On top of `mks6fz-playtest`, for the playtest pack.

- **Why it still varied:** the fix of 2026-12-11 (PR 619, branch `5szf02`) was never merged. The game still photographed the living pawn, mid-idle.
  PR 619's own test pictures also showed that a photo double alone isn't enough: heads tipped down by the idle, faces at different heights, black backdrop.
- **Now** (`ColonyHudMugshots.cpp`, design in `docs/design/ui-layout.md` "Colonists"): a photo double, with the camera, lights and backdrop fastened to its head and
  sized by its measured head. Works by rule for every body and race; checked in the cloud on the real heads of women, men, orc, panther-, wolf-, fox-, lizard-kin and
  Serpentrix (project files `rgz5pd/mugshots-before-after.jpg`, plain heads without hair or fur).
- **Never compiled or run in Unreal.** Smoke `hud`: `hud_mugshots` (a picture each, head measured, same backdrop colour in all) and `hud_mugshots_steady`; look at the pictures
  in Saved/Smoke/hud/mugshots_a. If faces are too bright or dark: `Hud.MugshotLight`.
- **The rest of PR 619, brought back in a second commit** (none of the packs had any of it; PR 619 is replaced by this branch, close it once this has merged):
  - hold Alt in the overseer view: a name label on every item lying about (`OverseerLabels.cpp`);
  - right-click clothes or armour with a colonist selected: "Wear ...", and the outfit leaves that piece on. New against 619: a shelf offers each piece on it,
    a piece put in the bag is no longer forced, and the save has its own section `forcedWear` (`apparel` 6 is taken by the pack `more`);
  - a building being taken down loses hit points, shows a bar and numbers, and falls to pieces. New against 619: nobody ducks from it, and a wall making way
    for a door doesn't burst. Smoke `hud`: `hud_item_labels`, `hud_deconstruct` (waits for the first number, not for seconds); also `orders`.
- **Merging into later packs:** the mugshot code left `ColonyHudSubsystem.cpp`; the packs' copies of `UpdateMugshots`, `GetMugshot` and `HudLookSignature` there must go.

pr-lessons by hand: 1, 2 the smoke's colony is the one `hud` always used; 3, 4, 5 waits for `Ready`, the double counts frames as well as seconds; 8, 11, 12, 13, 21, 25, 26, 28 don't apply
(the head's axes come from the bind pose, not the bone's Z); 10 all actors, targets and the backdrop are UPROPERTYs.
