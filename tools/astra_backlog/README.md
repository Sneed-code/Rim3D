# Astra backlog (standing art jobs for Codex Astra 6.3 medium)

sneed has more Astra quota than threads use (it resets every few days), so a standing backlog of art jobs runs in the
PC queue's side lane, up to three at once beside builds (runner v4, `docs/setup/pcqueue.md`).

- `briefs/<Job>.md` + `briefs/_shared.md`: one complete brief per job (sneed's token rule: one run, no follow-ups).
  On the PC each job folder is `Rim3D_Codex\_backlog\<Job>\` with `BRIEF.md` = job brief + shared rules, and its
  inputs (references, the old model being remade).
- `run_astra.py <Job> --want <files>`: the queue job. gpt-6.3-astra medium only (wrong model killed), below-normal
  priority, a line every 5 min for the watchdog, `DONE.txt` when finished (so a retry never reruns a finished job),
  and one line per run in `_backlog\ledger.csv` (minutes, tokens, outputs). `python run_astra.py --report` prints it:
  that is how sneed sees Astra getting faster.
- `queue_jobs.py`: writes the side-lane job files (`"lane": "side"`, `"parallel": true`, tag `aamamy`).

## Jobs (queued 2026-12-15)

| Job | What | Wiring when it lands |
| --- | --- | --- |
| Mech_Disruptor_v2 | Disruptor closer to sneed's reference, same rig/clips (drop-in) | copy over `_mechs\Mech_Disruptor`, rerun the astra-mechs art step |
| NeonRemake_GunsCore | minigun (no rainbow heat), LMG (no toy colours), computer core (real crystal) | replace `Rim3D_Codex\<Name>`, rerun codex-models / gun-art |
| AncientRuinWalls | ruin wall kit (straight/corner/tee/cross/end/broken/window/doorway/rubble) | AncientWall visual pieces like the wall kits (#635) |
| FencesBridges | fence kit x3 materials, light and heavy bridge kits | Fence/Bridge/HeavyBridge visuals |

Gun remake jobs (waiting for sneed's OK, `docs/plans/gun-remake.md`): `Guns_Pistols`, `Guns_Rifles`, `Guns_Shotguns`,
`Guns_Heavies`, `Guns_Launchers`, `Guns_Energy` (models: BRIEF.md = `_shared.md` + `_guns_shared.md` + job, inputs
`old/<Def>/`) and `Guns_Sounds_A`, `Guns_Sounds_B`, `Guns_Sounds_Shared` (BRIEF.md = `_shared.md` + `_guns_sounds.md`
+ job, inputs `sounds_in/`). `Guns_Heavies` replaces the minigun and LMG half of `NeonRemake_GunsCore`.

Each landed job is wired in its own small PR (Sonnet medium) through the normal PC test, merge and update.
Next ideas when these are done: more old Neon props (BACKLOG.md "Neon models"), moving turret heads' parts check,
5.9 content once the engine port lands. Never: the preset buildings (hko25u owns them), hair (q2dags), living things.
