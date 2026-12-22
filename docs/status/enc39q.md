# Coil shotgun (Claude's model and sound test beside Astra) - finished in the cloud, NOT in the game

New gun `Gun_CoilShotgun`, a variant of Astra's `Gun_ChainShotgun`. Astra's guns are untouched. No PR yet, never tested in Unreal.

- Model: 317,056 tris (231,704 new, 85,352 kept from Astra), one new 4K set beside Astra's two, rigid rig, 10 clips at 30 fps.
  GLB, maps and `manifest.json` (bones, S_/G_ points, clips, glow keys) are in project files `enc39q/model`.
- Checked: all new parts closed; GLB read back with every clip matching the plan (557 samples, 0.0 mm off).
- Glow has four slots (`_Glow1.._Glow3`, `_GlowCell`), so stages can light in turn; the brightness keys are in `manifest.json`
  because glTF does not carry them. The game's `chargeFx` lights everything together today, so wiring needs a small change for that.
- Sounds: `enc39q/sounds` (set 1) and `enc39q/sounds_v2` (set 2, buckshot). Measured, not heard by Claude. Both kept.
- Sources and licences: `tools/coil_shotgun/sources.json` (all CC0 except six CC-BY Freesound files that need credit).

Rebuild (work folder `COIL_WORK`, scripts run as `blender -b --python <file> -- <args>`):
`paint.py 4096` (about 20 min on 4 cores) -> `rig.py` -> `look.py` / `pair.py` stills, `film.py 0 510` + `cut.py` video.
Inputs: Astra's GLBs in `work/astra` (PC `Rim3D_Codex/_claude_techshotgun/x/guns.tar`), ambientCG 2K JPG sets in `work/tex/<asset>/`.

Next, if sneed picks it: def + sound cues + install step, hold it in the gun range, one PC proof when the line is clear.
