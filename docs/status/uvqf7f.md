# uvqf7f: skin that stretches, first trial (2026-12-25)

Branch `claude/project-thread-uvqf7f`, on top of 4b78f7 (Serpentrix); no PR until the line is clear. Asked for by sneed 12-25. Design and cost: `docs/design/skin-stretch.md`.

- **One rule** for a skin with something moving under it (`SkinStretch.h`, `.cpp`, `.hlsl` in the sim plugin, cosmetic): bulge, springy return, muscle ring, scales that part.
- **First use**: a Serpentrix swallows a whole egg (preview film only, `tools/stretch/swallow.py`).
- Six tests (`SkinStretchTests.cpp`); the shader file passes a shader compiler and agrees with the C++ within 0.3 mm.

**Not wired into Unreal**: no commandlet, no material, no command or job in the game yet. The egg starts in the jaws; no hands hold it.
**Next, only if sneed wants more**: other creatures (big monsters, things under a hide, insects). Never human-like people's birth canal or genitals.

Tests in the cloud (12-25): full build, all unit tests and 48 other `ctest` runs, `check_defs.py`, `uecheck.py`. Three fail. No other code uses this work, so
they come from the branch below (not checked by running that branch alone); **look at the last two before the pack gets a PR**:
- "story: the real wreck lies on the home map" (known since 4b78f7).
- `simrun_visit`, seed 42: "that colonist can't walk", so the caravan never comes home.
- `townplan_sound`: 2 of 840 towns are not sound: PartyLine size 3, seeds 24 and 44, no room for `tp_machine_shop`.
