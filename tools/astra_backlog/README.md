# Astra backlog (standing art jobs for Codex Astra 6.3 HIGH)

**Final quality (sneed, 2026-12-15, standing):** every Astra/Neon art job runs at **HIGH** effort and iterates until
it is finished: references, build, passes A form, B surface, C inspection (three lights,
full-resolution close-ups, game distance), then D, E only for a visible or functional fault (cap 5), re-import check. The rules are `tools/astra_final_quality.md`;
`run_astra.py` and `tools/presets/run_ft.ps1` append them to every brief (and strip the old "lower detail beats a
perfect half" / "do it once" lines from older briefs). Efficiency comes from small jobs (a few models each), no probe
runs and never redoing parts that already pass, never from less detail. `polish_jobs.py` queues the High redos of the
medium-era outputs into `Rim3D_Codex\_polish\<Name>\` (originals untouched until a wiring PR swaps them).

sneed has more Astra quota than threads use (it resets every few days), so a standing backlog of art jobs runs in the
PC queue's side lane, up to three at once beside builds (runner v4, `docs/setup/pcqueue.md`).

- `briefs/<Job>.md` + `briefs/_shared.md` (+ `../astra_final_quality.md`, appended at run time): one complete brief
  per job (no probe or follow-up runs; the job itself iterates to final quality).
  On the PC each job folder is `Rim3D_Codex\_backlog\<Job>\` with `BRIEF.md` = job brief + shared rules, and its
  inputs (references, the old model being remade).
- `run_astra.py <Job> --want <files>`: the queue job. gpt-6.3-astra HIGH only (wrong model killed); `--part k` runs
  `BRIEF_P<k>.md` of a split job; needs `astra_final_quality.md` beside it on the PC, below-normal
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
| MountainCliffKit (12-16, 0k35e8) | cliff face pieces 1/4/8 m, corners | lay along every rock face (docs/design/mountains.md "Art") |
| MountainCliffEdges (12-16, 0k35e8) | cliff foot, lip, boulders | foot/lip along faces, boulders on range tops |
| WaterfallRocks (12-16, 0k35e8) | lip notch, wet face, pool rim and bed | at each `Map::waterfalls()` entry |

Gun remake jobs (waiting for sneed's OK, `docs/plans/gun-remake.md`): `Guns_Pistols`, `Guns_Rifles`, `Guns_Shotguns`,
`Guns_Heavies`, `Guns_Launchers`, `Guns_Energy` (models: BRIEF.md = `_shared.md` + `_guns_shared.md` + job, inputs
`old/<Def>/`) and `Guns_Sounds_A`, `Guns_Sounds_B`, `Guns_Sounds_Shared` (BRIEF.md = `_shared.md` + `_guns_sounds.md`
+ job, inputs `sounds_in/`). `Guns_Heavies` replaces the minigun and LMG half of `NeonRemake_GunsCore`.

Each landed job is wired in its own small PR (Sonnet medium) through the normal PC test, merge and update.
Next ideas when these are done: more old Neon props (BACKLOG.md "Neon models"), moving turret heads' parts check,
5.9 content once the engine port lands. Never: the preset buildings (hko25u owns them), hair (q2dags), living things.
