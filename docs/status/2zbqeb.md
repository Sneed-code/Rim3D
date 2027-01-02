# Smoking and drugs as it is seen (2027-01-01)

Branch 2zbqeb on mks6fz-next (3985ee710), asked for by sneed 2027-01-01. Not in the game yet, no PR: for the pack after next.
How it works: `docs/design/smoking.md`.

- **Sim:** each drug is taken its own way for its real time; people carry it to a seat, a wall or company; who shares it remembers it. New
  `Exhale`, `HandHolds`, both drawing only. No new save section.
- **Motions:** 30 ways to smoke, drink, sniff, inject and be high; **every clip is in** (2027-01-02), with pairs: a light given, passing one on
  their feet or on a bench, talking over one. People lean on fences and veranda rails (`building.leanM`).
- **Unreal:** `SmokingSubsystem`, `FaceHold`, hand brought to the face, lips that close and blow, faces for the highs. Passes uecheck and simcheck,
  **never compiled in Unreal**.
- **PC:** put project files `2zbqeb/codex/_smoking` (19 models, 87 pictures, 39 MB) in `Rim3D_Codex\_smoking`, listed in `assets/pc_files.txt`; art steps
  `breath-art`, `smoking-models`, `smoking-art`, and the clips' own import.
- **Smoke:** `smoking`, new, records only.
- **Shoulders** (sneed 2027-01-01): commit af286d078 stands alone and can go into any pack that has `ShoulderHang` (docs/design/weapon-hold.md "Nor do they sink"). Needs `assets/shoulders_checked.json` for every clip.
- **Joining:** `PawnActor.cpp` `UpdateLiveFace` and the hand after `UpdatePairFit` also change in buo47y (looks) and h25p5u (eyes): keep all. The
  face of a high should give way to buo47y's feelings where both want it.
