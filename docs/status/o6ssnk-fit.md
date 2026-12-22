# Garments and stumps: fit only what changed; hair bases side by side (branch o6ssnk-fit, 2026-12-22)

Built on PR 667 (MetaHuman-layout head, garments and stumps art cache) and PR 718 (hair keys). Merge it after both.

- garments-fit (87 min on 667) and stumps-fit (55 min) used to refit every base whenever creator-bodies ran. Now
  each base has a key: its creator.json settings and morphs, its garments and limbs, the limb models' sizes and times,
  and every repo file its Blender runs read last time. tools/makehuman/fit_trace.py records those files through Python's
  open audit hook, so it catches data as well as modules. A base with an unchanged key and all of its files is kept.
- First run after the merge: the fits already there are kept (keys written, nothing fitted). That needs the step's
  last run to have the old fingerprint for today's files, stamped after creator-bodies. So the merge itself refits
  nothing.
- hair-grow's two Blender runs (female and male base) start together when free RAM covers 2 x 6 GB above the 4 GB
  reserve. Otherwise they run one by one as before. One run peaked at 3.8 GB in the cloud: a 60,000-strand long
  style on a dense test body. MetaHuman styles weren't measured (their strand files are only on the PC), hence
  6 GB per run. Off switch: RIM3D_SIDE_BY_SIDE=off.
- Not done: per-garment keys. The time goes into one body build per body-shape slider, which every garment shares.
