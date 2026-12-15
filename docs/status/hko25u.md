# Building the 18 preset buildings with Astra (thread hko25u, 2026-12-15)

sneed asked for all 18 Frontier Tropical preset buildings (spec: PR #654, `docs/design/preset-buildings.md`) built by
Astra 6.3 medium as Pre-made blueprints, all parts destructible with their own HP, sounds, repairs.

- Astra batches run through pcqueue's side lane, one job each (`tools/presets/run_ft.ps1`), in order FT_Shell, FT_Sounds,
  FT_Base, FT_Props_Living, FT_Props_Care, FT_Props_Work, FT_Props_Social, FT_Assembly. Each pushes a line below when done.
- `run_ft.ps1` now prints a heartbeat every 5 min (pcqueue v3 watchdog) and its suggested timeout is 360 (the side cap).

## PC notes
