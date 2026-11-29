# Scanned skin, PC test shots (2026-11-29)

Creator smoke test (`tools/smoke.ps1 -Test creator`, 4K skin = the new `skin_scan*.png`), branch claude/project-thread-ga3on8.
- `female_*` / `male_*`: light (Northern European) and deep (West African) skin; face, torso, hands.
- `old2k_*`: the same view with the old 2K MakeHuman skin (`-Creator2K`) to compare.
- `sheet_*.jpg`: contact sheets. `texture_*`: the baked colour map. `landmarks_*`: the 68 face landmarks found on the
  base (target) and the MetaHuman (source) drawings.

## Round 2 (follow-ups)
- `v2_male_*`: male head colour from synth Bruce (no green stubble tint), short hair, level lit camera; deep-skin torso
  and groin after the groin was evened to the body's tone (compare with `male_deep_torso.jpg` / `male_deep_hands.jpg`).
- `male_head_presets_recoloured.jpg`: the 13 synth faces recoloured to CreatorMale's tone (how Bruce was picked).
- `sheet_v2_male.jpg`: top row new (light face, deep face, deep torso); bottom: new groin, old deep torso, old hands.

## Round 3
- `v3_*_light_face`: scanned skin together with the MetaHuman-style eyes from #491 (branch at aa42da8c, MakeHumanArt rerun).
