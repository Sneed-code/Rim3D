# Body builds faster (branch claude/project-thread-dptve9, from main c09e12f1d, no PR)

**Not for any waiting pack, the test line or the PC until all packs of 2026-12-31 have merged (promised to sneed).**

- `kin-art` and `race-art` no longer run again only because `makehuman-garments` ran: that step moved from `after` to
  `waitsFor` (order only) in `tools/art_steps.json`. Neither commandlet reads a garment; they read the bodies' skeletons and
  head shapes and their own parts. `makehuman-garments` does not save a body or a skeleton. The files stay as they are.
- Saves about 64 minutes (3493 + 363 s, PC 2026-12-30) whenever clothes change and bodies and kin do not, as in the
  town pack. Saves nothing when the bodies or the kin's parts themselves change.
- `after` and `waitsFor` are not part of a step's fingerprint, so joining this makes no step run again. It can go in any
  later PR; `mks6fz-last` has the same lines to change.
- Checked in the cloud: `test_update.py`, with a new test on the real step list. Not run on the PC.

## Inside kin-art (from the PC's log, one of 8 meshes, 587 s)

269 s before the first FBX line (not known what runs there), 94 s to LOD1, LOD1 165 s, LOD2 36 s, LOD3 21 s, some 15 s after each
level. 700 to 800 shapes on the furred ones (8 to 14 min each), 404 and 286 on the lizards (1 to 2 min). Not changed: Unreal is
not in the cloud, so neither the cause nor an equal result could be measured there.

## Blender steps in the cloud: no

Not a clear gain. The clothes' source site is blocked in the cloud, the MetaHuman hair and limb models are only on the PC, no
file from the PC was here to compare a Linux result with, and the project storage has about 3 GB left.

## The whole build list, read the same way (second round)

Fixed, only where the code shows the step never reads it (minutes from the PC logs of sky and town, 2026-12-30):

| Step | Ran again because | Minutes | Now |
|---|---|---|---|
| `codex-models`, and behind it `gun-art`, `concord-art`, `codex-fx`, `insect-shells` | anything changed in `codex_art.json`, though `codex_prep.py` reads only its `prep` table | sky: 51 for nothing (`prep` was word for word the same); 31 more with the insects, which were new then | `inputsPart`: only `prep` counts |
| `plant-art` | `foliage-materials` ran | 12 to 14 | `waitsFor` |

- `codex-models` saves only when a pack changes no `prep` entry (sky, world). A pack that brings one new model still makes all of them.
- Joining: `inputsPart` changes the fingerprint of `codex-models`, so it and what follows run ONCE more. Free in a pack that changes
  `prep` anyway (the small pack does: town stairs); don't join it in one that doesn't. `plant-art` makes nothing run again.
- Tests (`test_update.py`): each on the real step list, plus a look at the scripts: they fail when `codex_prep.py` reads another part
  of the file or `PlantArt` uses the master in another way. Nothing run on the PC or in Unreal.

**`waitsFor` plus `raw` is NOT a safe swap for `after`:** the planner reads the `raw` folders once, before any step runs. A step that reads what
an earlier step writes must keep it in `after`, or it stays stale until the next update. So these stay as they are.

Left alone, doubtful or needing new machinery (minutes per pack):

- Only the changed models in `codex-models` (27 to 32), then guns (21 to 30), insects (31), `concord-art` (2): most packs change a few of
  about 1,500 models. Biggest gain by far, about 1.5 hours, but needs a record per model and a planner that looks again after each step.
- `codex-art` (27 to 28): imports all buildings when one changes; its shared masters are made anew in the same run.
- `animal-art` (10 to 22), `animal-tack` and `animal-coat` (12 to 15): run for any animal, need a few; same planner limit.
- `breakables` (19 to 33), `solid-shapes` (13 to 15), `building-detail` (2): list all buildings' defs; which fields matter isn't proven.
- `harpy-art` (1): needs no garment in main, but the waiting packs rewrote it; not worth a clash.
- `suit-art` (17), hair, `pawn-faces`, `blood-art`, `wire-art`, `cloth-art`: read something the step before writes, or can't be ruled out.
- `terrain-props-models` and `-art`, `rock-kit-models` and `-art` (13 together in town): file times on the PC changed, cause not visible from here.
