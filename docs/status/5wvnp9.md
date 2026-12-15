# Unreal 5.9 port: trial build job (2026-12-15)

sneed asked (2026-12-15) to move to Unreal 5.9 as soon as possible. Plan and risks: `docs/plans/ue59-port.md`. This PR
adds the trial job `tools/ue59/port.py` (tests in `tools/tests/test_ue59_port.py`): it builds the game with 5.9 in its
own copy `C:\Dev\Rim3D-ue59` (real Content copy, never a junction) and runs the full smoke set there, writing
`C:\Dev\Rim3D\game\Saved\ue59\summary.json` and `errors.txt`. No game code changes yet: **the game folder stays on 5.8
until the copy passes.** Next: fix the compile errors with `UE_VERSION_*` guards so main builds on both, then the
switch PR. **NVIDIA's 5.9 DLSS plugin is still a beta for 5.9 Preview 2**; the trial falls back to DLSS off.
