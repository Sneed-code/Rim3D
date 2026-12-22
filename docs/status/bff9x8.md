# Bases age (branch bff9x8, 2026-12-22)

- Done in the cloud, NOT compiled or run in Unreal yet: rain streaks, moss, rust, mud splashes, door scuffs, soot, worn
  floors, muddy paths and old roofs on whatever players build, by rules in `BaseWearRules.json`, saved. Repairs, cleaning
  and rebuilding take it off. Option "Base wear" under graphics. Design: `docs/design/base-wear.md`.
- New builds are detailed from the start (sneed 12-22): grain, dents, seams, screws, nails and tone from scans, with the
  weather on top; moss and rust have real bumps; steel is a clean scan instead of a rusty one. Option "Surface detail".
- On top of `pihk7g` (big bases) and with `lg7ley` (wet ground) merged in: merge after both, or after `ce4ogk-looks`.
- New art step `wear-textures`; `stuff-textures`, `surface-materials` and `wet-look` run again and patch every building material (rebuilds its shaders once).
- Next: when the line is clear, PR with smokes `bigbase walls fire load`; look at the four `bigbase_wear_*` pictures and
  their frame rates.

- Preview pictures (new, a season, three years): project files `bff9x8/`; the scripts that made them in `bff9x8/preview-tools/`.
