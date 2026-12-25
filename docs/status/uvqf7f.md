# uvqf7f: skin that stretches (2026-12-25)

Branch `claude/project-thread-uvqf7f`, on top of 4b78f7 (Serpentrix) and x9nzvn (egg laying); no PR until the line is clear. Asked for by sneed 12-25. Design and cost: `docs/design/skin-stretch.md`.

- **One rule** for a skin with something moving under it (`SkinStretch.h`, `.cpp`, `.hlsl` in the sim plugin, cosmetic): bulge, springy return, muscle ring, scales that part.
- **First use**: a Serpentrix swallows a whole egg (preview film only, `tools/stretch/swallow.py`).
- Thirteen tests (`SkinStretchTests.cpp`, `EggBellyTests.cpp`); the shader file passes a shader compiler and agrees with the C++ within 0.3 mm.

**In the game now, never compiled or run in Unreal**: the egg in the belly of a laying harpy, Serpentrix or lizard-kin (`EggBelly.h`, `PawnEgg.cpp`; the
outside of the lower belly only), by `USkinStretchSubsystem` and one node in every skin, garment and suit material (`StretchMaterials.h`). Costs
one comparison a point when nobody lays. The swallow can use the same calls; it still needs its path, the jaw and the scale sheets.

**The PC needs**: art steps `makehuman-garments` and `suit-art` again (they start by themselves), then `cloth-art` after them. Smoke: `rest` (phase
`rest_egg` measures the bulge, `bellySwellCm`). Look for: seams between body and clothes on the belly, and the skin's light while it is lifted.

**Next, only if sneed wants more**: other creatures (big monsters, things under a hide, insects). Never human-like people's birth canal or genitals.

Tests in the cloud (12-25, after merging x9nzvn f0f187cc): full build, all unit tests, 48 other `ctest` runs, `check_defs.py`, `uecheck.py`. The same
three fail as before the merge. No other code uses this work, so they come from the branch below (not checked by running that branch alone);
**look at the last two before the pack gets a PR**:
- "story: the real wreck lies on the home map" (known since 4b78f7).
- `simrun_visit`, seed 42: "that colonist can't walk", so the caravan never comes home.
- `townplan_sound`: 2 of 840 towns are not sound: PartyLine size 3, seeds 24 and 44, no room for `tp_machine_shop`.

A speed check in `TerrainRulesTests.cpp` (dressing time) can miss its limit when other programs share the cores; alone it passes.
