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

## Only what a body change touches (third round, 2027-01-02; how it works: docs/setup/shape-store.md)

`creator-bodies`, `garments-fit`, `stumps-fit`, `hair-grow`, `hair-life`: kept per shape, per garment and per style. Measured in the cloud on
4 cores, the woman only, 15 clothes made by rule (the bought clothes are only on the PC):

| Clothes | Before | Breast shape changed | Leg shape changed | New race |
|---|---|---|---|---|
| the shapes | 1130 s (123) | about 40 s (1 new) | about 40 s (1 new) | about 60 s (2 new) |
| putting together | 1026 s | 776 s | 404 s | 546 s, before the last speed-up |

- In all 36 minutes before; 14 (breast), 7 (leg), 10 (race) now. A breast is dearest: 9 of these 15 pieces are tops, whose close-up level is made again.
- Estimate for the PC, not measured: `garments-fit` 83, `stumps-fit` 59, `creator-bodies` 21 to 29 minutes before; about 2 of these nearly 3 hours go. What stays
  after any body change: Unreal reading the whole body (about an hour) and the animal kin (1 to 3 hours).
- Stumps, 9 shapes: 49 s to 58 s before, 12 s, 13 s and 19 s now. Bodies, 9 shapes: 138 to 145 s before, 104 to 120 s now (most of what is left is writing
  the two body files; with all shapes the share is far bigger).
- Hair, 4 styles: nothing grown or loosened in all three cases, where `hair-life` did every style again after any body change (about 10 s a
  style here) and any change in a hair script grew all of them (55 s a style here). The braid code changed: only `Braid` grown.
- **Proof:** for each case a run that used kept results and a fresh run with the store off, every file compared by every number (only object ids, dates
  and folder names left out): bodies 2 of 2 files, stumps 18 of 18, clothes 77 of 77, hair and loosened hair byte for byte but the date.
- Today's finished hair keeps counting: keys of the old kind are taken over (tried on two styles grown by today's code).
- Against today's code: bodies and stumps the same. Hair that is grown again differs in single strands, as searches are made on a part of the body
  (same number in the skin). Clothes at normal distance the same; of the close-up level, trousers and skirts within 0.01 mm on ordinary
  bodies, tops up to 0.35 mm, and on the biggest builds single spots shift by up to 3 cm, as they do with any change to the breasts;
  how well it fits (`still short`, all 15 added up) is the same, 389 mm against 386.
- Joining: these steps run once more in full (`tools/art_steps.json` inputs changed), which fills the store. Do it in a pack that
  changes a body anyway. Not tried: the PC, Windows, the man's clothes, the bought clothes, limbs.
- Tool tests: all pass but `test_voices` and `test_mh_headtopo` (need `scipy` and Blender's `mathutils`, the same without this).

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
