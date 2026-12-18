# Status: keep Astra busy (thread aamamy, 2026-12-15)

- PC queue runner v4: the side lane runs up to 3 jobs at once (`sideSlots`; extras only with 6 GB RAM free);
  same-thread side jobs stay in order unless marked `parallel`. Selftest covers it. Goes live by self-update the
  next time the queue is idle.
- Astra backlog (`tools/astra_backlog/`): 4 briefs staged on the PC and queued as side jobs: Mech_Disruptor_v2,
  NeonRemake_GunsCore, AncientRuinWalls, FencesBridges. Time and tokens per job land in `_backlog\ledger.csv`.
- Next: wire each landed job in its own PR.
