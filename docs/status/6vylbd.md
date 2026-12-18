# Astra pass audit and runner fix (thread 6vylbd, 2026-12-17)

- Audit of the 42 Frontier Tropical preset parts (Astra 6.3 HIGH, 12-15/16): 3-5 passes per part (12 had 3, 19 had 4,
  10 had 5, one had 9), about 40 min and roughly 150-250k tokens per part. Passes after the third took 17 % of the
  run time (likely ~20 % of tokens, as context grows) and in most parts changed under 0.3 % of the compare sheets.
- Stopping rule in `tools/astra_final_quality.md`: passes A, B, C; C fixes every defect it finds, 100 % crop nits
  included; D and E only for a fault still visible (three lights, game distance, reference) or functional; re-render
  only changed pieces; cap 5 (more only for failed checks).
- Bug: PR 661 dropped run_astra.py's constants (NO_WINDOW, MIN_CLI, ...). Every run_astra job since then failed in
  10 s: 73 polish redos, 4 aamamy backlog, 32 gun remake, Disruptor_v2, 3 mountain jobs. Fixed, with a unit test.
- run_ft.ps1 now records tokens (the number is on the line after "tokens used") and the exit code, and adds a row
  to `_backlog\ledger.csv` like run_astra.py.
- PC: fixed run_astra.py + rules copied to Rim3D_Codex\_backlog; failed jobs requeued star port + mechs first.
