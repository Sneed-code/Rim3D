# Coil shotgun (Claude's model and sound test beside Astra) - PAUSED 2026-12-22 10:35 QLD, usage limit

New gun `Gun_CoilShotgun`, a variant of Astra's `Gun_ChainShotgun` (Astra's `Gun_TechShotgun` already exists and stays). No PR.

- `tools/coil_shotgun/shape.py`: new geometry, done, all parts closed (231,704 tris + 85,352 kept from Astra).
- `base.py`: cuts Astra's GLB down to receiver, grip, stock, action. Never writes to the original.
- `paint.py`: unwrap + bake, runs clean at 1024 (95 s). NOT looked at yet. Final bake is `-- 4096`.
- `preview.py`: quick flat-colour renders. Run as `blender -b --python <file> -- <args>`; work folder `~/work` (= /root/work) (`COIL_WORK`).
- `sounds/`: 11 cues, 32 files, measured, not heard by a person. Output in project files `enc39q/sounds`, demos in `enc39q/demo`.

Inputs for a fresh machine: PC `Rim3D_Codex/_claude_techshotgun/x/guns.tar` -> `~/work/astra`; ambientCG 2K JPG sets named in `paint.py` SPEC/scans -> `~/work/tex/<asset>/`.

Next: look at the paint, fix, bake 4K. Rig bones Root Body Trigger Safety MagRelease Bolt Extractor ChargingHandle BoltRelease JawTop JawBottom Coil1-3 Charge1-3 Cell CellGlow Radiator + S_/G_ points.
Clips at 30 fps: Charge (36 f, coils lock at 0.36 / 0.74 / 1.12 s like the sound; strokes in `COIL_RUN`), ChargeHold, Overcharge, Fire, FireFull, CellOut, CellIn, Prime, Dry, Reload.
Then compare renders with Astra's gun in the same light, turntable/animation with sound, honest score, sources.json with licences from `used.json`.
