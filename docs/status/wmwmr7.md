# Crowd frame rate: savings that look the same, and a run to measure them (2026-12-22)

sneed 2026-12-22 (useful cloud work): find what costs the most frame time with many people on screen and fix the safe parts.
Unreal: pawn looks, clothes shapes, weapon holds and unseen faces are kept until they change instead of worked out every frame
(`Pawns.CrowdSavings`, 1); new graphics tick box "Simpler movement for faraway people" (`Pawns.FarBodiesSlow`, off); timers in
`CrowdTiming.h`; the battle scene takes `-BattleCvars=` and `-BattleCsv`. Sim: `PawnLooksView` can be compared (one test). Ranked list
and the PC run (`tools/crowd_fps.py`): `docs/design/crowd-fps.md`.

**Not compiled in Unreal and not measured yet: all gains are estimates.** The largest cost left is most likely that MakeHuman bodies and
clothes have no simpler far version. **Unreal code that changes a worn garment, limb or stump mesh must set `GarmentMorphHash = 0`**, or
it misses the body's shape.
