Screens for things the game could do but the player could not order (gap 7, 2026-12-22; `docs/design/workshop-screen.md`):
a **Workshop** page in the character profile (repair gear, fit gun parts, with the reason in plain words when it can't start),
**bill order and bill details** (skill range, ingredient distance, stockpiles, rest and restart, ingredients) and a **Drugs** window
(each colonist's policy drug by drug). Fixed: the Assign tab always showed "Social drugs" whatever policy was picked.

**Goes in after the character profile branch (c8ivgi)**, which it contains, and so after PR #640. The story branch g4wdww also contains c8ivgi.

Checked in the cloud: the sim tests, `uecheck.py`, and the real drawing code drawn and clicked with ImGui. **Not yet compiled or
played in Unreal.** Only Unreal can prove: that it compiles; the pictures of guns and of the character; the small buttons on top
of draggable weapon boxes; the alerts; the layout on a 4K screen. Smokes: `load profile panels hud`.
