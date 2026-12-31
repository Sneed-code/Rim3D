# Body builds faster (branch claude/project-thread-dptve9, from main c09e12f1d, no PR)

**Not for any waiting pack, the test line or the PC until all packs of 2026-12-31 have merged (promised to sneed).**

- `kin-art` and `race-art` no longer run again only because `makehuman-garments` ran: that step moved from `after` to
  `waitsFor` (order only) in `tools/art_steps.json`. Neither commandlet reads a garment; they read the bodies' skeletons and
  head shapes and their own parts. `makehuman-garments` does not save a body or a skeleton. The files stay as they are.
- Saves about 64 minutes (3493 + 363 s, PC 2026-12-30) whenever clothes change and bodies and kin do not, as in the
  town pack. Saves nothing when the bodies or the kin's parts themselves change.
- `after` and `waitsFor` are not part of a step's fingerprint, so joining this makes no step run again. It can go in any
  later PR; the same two lines are in `mks6fz-last`.
- Checked in the cloud: `test_update.py`, with a new test on the real step list. Not run on the PC.

## Inside kin-art (from the PC's log, one of 8 meshes, 587 s)

269 s before the first FBX line (not known what runs there), 94 s to LOD1, LOD1 165 s, LOD2 36 s, LOD3 21 s, some 15 s after each
level. 700 to 800 shapes on the furred ones (8 to 14 min each), 404 and 286 on the lizards (1 to 2 min). Not changed: Unreal is
not in the cloud, so neither the cause nor an equal result could be measured there.

## Blender steps in the cloud: no

Not a clear gain. The clothes' source site is blocked in the cloud, the MetaHuman hair and limb models are only on the PC, no
file from the PC was here to compare a Linux result with, and the project storage has about 3 GB left.
