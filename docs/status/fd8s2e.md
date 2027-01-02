# fd8s2e: breasts move twice as far, with weight (2027-01-02)

Branch `claude/project-thread-fd8s2e` on rm1h66 `efa074a1c`. No PR of its own. Design: `docs/design/soft-body.md` "Breasts".

**The larger sizes are scrapped (sneed 2027-01-02).** The new shape, the longer slider and the extra clothes fitting of commit `9ab13e7d2` are out again:
`creator.json`, everything in `tools/makehuman`, the garments and the slider are exactly rm1h66's. No body or clothes rebuild comes from this branch.

## What changed
- **Movement** at today's sizes: about twice as far (walking up and down 0.5 to 1.0 cm at the middle size, 0.8 to 1.7 at the largest). It lags at a start, swings on
  at a stop or turn and settles slowly; larger is heavier, so further and slower. The sum is `colony::soft` in the sim, with tests. A few sums per person and frame.
- **Arms and guns** keep out of each breast where it is, no longer out of one ball before the breastbone. Changes only women above about 0.4 on the slider.
- `tools/softbody/swing.py` measures old against new on real clips.

## Look at on the PC
- Never compiled in Unreal. Smoke: `motion`.
- A dressed woman at the slider's 0 and 1: walk, run, jump, turn, stop. Snug tops and dresses in motion: skin coming through was not measured with the larger swing.
- A rifle held and aimed at 1, praying, clapping: forearms beside the chest, not in it.

## Found, not changed
- PunkTop has no obese shape: the rule makes it with six points fewer on that body, so it is left out without a word (107 cm2 of skin through it on a very fat body).
  Cure, tried and working, in `tools/makehuman/mh_common.py` of `9ab13e7d2` (`make_rule_garments`, `_arm_skin`).
- KnitDress lets 29 cm2 of skin through at the breast slider's 1. The chest pass in `mh_build_keys.py` of `9ab13e7d2` brought it to 11.
- `tools/clipping/check.py` fails `LeapOne` on `giantobese` (4.3 cm) and `giant` (2.1 cm), a hand in the thigh.
