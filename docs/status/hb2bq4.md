# Faster PC builds and tests: warm test copy, batched PR tests, side lane (2026-12-15)

sneed asked (2026-12-15) to speed up PC builds and tests: 14 jobs were waiting while each PR test cloned and built its
own copy (1-3 h each) and a cloud-only Astra job held the whole queue for 5 h. Tools only (no sim change):
`tools/pcqueue/pcqueue.py` now has **two lanes** (side lane for Neon/Codex/Astra jobs beside the build lane; same-thread
jobs keep their order), **batched PR tests** (`pcqueue.py test`), `expires`, daily jobs (21:30 `warm-main`: warm build +
full smokes) and a `restart` flag for installs. New `tools/pcqueue/prtest.py` runs PR tests in **one shared warm copy
`C:\Dev\Rim3D-warm`**: skips PRs with red CI, resets it exactly (reset --hard, clean, Content/raw/plugins mirrored with
robocopy /MIR /XJ, game folder's commit + the PRs), compiles only when code changed (rule changes clean first, a failed
build retries from clean), runs the branch's art steps and the smokes from `tools/pcqueue/smoke_map.json`, blames
batch failures by re-running alone, and merges on green CI from `C:\Dev\Rim3D-merge` with one coalesced game update.
Compile jobs are capped by free RAM (update.py, smoke.ps1, prtest.py: 6 GB a job), `Rim3D.Build.cs` unity files
192 KB, Live Coding off. DDC/shaders were already shared (Zen in %LOCALAPPDATA%). Detail: `docs/setup/pcqueue.md`.
**All threads: queue PR tests with `backlog.py add <PR number>` (`docs/setup/pcqueue.md`), not your own clone. Add a smoke_map rule with each new smoke.**
