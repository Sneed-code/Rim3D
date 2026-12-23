# uqvyde: one no-clipping rule for every body

On top of `claude/project-thread-mks6fz-empire`. No PR until the line is clear. Design: `docs/design/no-clipping.md`.

- **Done:** `Unclip.h/.cpp` (measured tubes, solver) with tests; `tools/clipping` (checker for clips, pairs, riding, jaws; before/after film); Unreal side: `BodyTubes`,
  `UnclipNode`, `ASimPawnActor::UpdateUnclip` for people, partners and mounts.
- **Never compiled or seen in Unreal.** On the PC look at: hugs and arguments, sitting by a fire, riding, aiming a rifle (hands must stay on it), and the log's `BODY tubes` lines.
- **Overlaps:** PR 638 (arms against the own body, runs before this), 7n9xzd (the T-rex's held pawn is a ragdoll: `KeepThighsInLane` does the legs; it should slope to the gap between the lips, `leadOut` in Unclip.cpp).
- **Next:** held weapons in the solve, limbs against furniture, tight hugs.
- **Holds 3ior03 and x9nzvn too** (merged 12-23; 3ior03 up to its final 97b91c95). The checker tests the final builds too; very big people now get their real room beside others (`kFitHuge` in PairFit.cpp). Gaps in open coats and blouses on the biggest bodies closed by `tools/makehuman/mh_cover_gaps.py`, garments unchanged; runs inside garments-fit. Also fixed there: women's trousers cut strips of skin off a forearm, ribs and thighs (seam slivers, `at_seam`). Look on the PC: men's cargo trousers at the crotch when sitting (should read as shaded cloth), and a giant with his arms up in a T-shirt (skin shows at the shoulders, up to 149 cm2, from the garment fit).
- **Thick riders** sit higher by their own measure (`seatRise`, `SeatRiseCm` in PawnActor.cpp). On the PC look at an obese pawn on a horse, and at climbing on and off (the climb clip doesn't know the extra height, up to 15 cm).
- **Seen in the preview, not solved:** on a sofa the giant's arm reaches past a small partner and his hand hangs in the air.
