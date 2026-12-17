# cjao2k: PC queue speed-ups (runner v8), 2026-12-16

sneed approved three speed-ups to the PC job queue (`tools/pcqueue`):

1. Art jobs (Neon/agy, Codex, Astra, Blender-only) always run in the side lane, so PR tests never wait behind them. An
   art job ending in `update.py` waits for the build lane inside update.py, then holds update.lock. The side lane's
   own Blender no longer blocks the build lane as "busy".
2. Light PRs (docs, briefs, status notes, queue scripts) skip the PC test and merge on green CI. Switch off with
   `"lightPrSkipTest": false` in `PcQueue\settings.json`. When the build lane is idle and main moved, main is built and
   smoke-tested in the warm copy; failures go to problems.log + `main-health.json`, are bisected over the merges, and
   update.py refuses a failing main (exit 3) until a newer one passes.
3. Batches of up to 8 when 8+ PR tests wait (else 4); heavy weight now also covers hair, bodies, MetaHuman, editor
   commandlets.

The runner self-updates from main once its build lane is idle (side jobs keep running). Details: `docs/setup/pcqueue.md`
"Speed-ups (runner v8)". This PR is itself light: merged on green CI, no PC test.
