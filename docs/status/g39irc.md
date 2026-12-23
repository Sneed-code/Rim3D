# Close-up grain on every material (2026-12-23)

sneed: no plain grey parts, realistic grain on everything as a rule; clean where clean makes sense.

- On top of `mks6fz-empire`. Done in the cloud, **never compiled or run in Unreal**. Design: `docs/design/micro-surfaces.md`.
- 16 scanned grains laid on every model by the WetLook step; furniture and machines have dirt apart from wear; labs, clinics
  and electronics are clean. New check `tools/check_surfaces.py` (CI runs its list part; run it on every new model).
- Art steps: `micro-surfaces` is new (download, seconds). `wet-look` patches every material and rebuilds its shaders once.
  `codex-art` runs again for `PropMaterials.h`, which it does on this group anyway. Nothing else reruns; garments don't.
- PC proof needed: the editor build (`MicroSurface.h` uses expression nodes no other file here does), smokes `load` and
  `gunrange`, one close look at a gun, a shirt and a bed, and the frame rate with "Surface detail" on and off.
- The breacher (`Mech_Tunneler`) is painted again: slightly whitish, red eyes, no yellow stripes. Before the PC test copy project files
  `g39irc/Mech_Tunneler/` to `Rim3D_Codex\_claude_workers\Mech_Tunneler\` (NOT the older one in `nndwmp/`); step `worker-mechs` installs it.
- Cloth looked at on a worn shirt and jeans at 0.3 m: threads and twill show, nothing dirtier. No change needed.
- When the PC line has a gap: `python tools\check_surfaces.py <Rim3D_Codex> --jobs 1 --json surfaces.json` for the about 900 older
  models, then fix the worst.
- Left: the imperial ship and suits have the same kind of sheets of their own (branch bhmdtz).
