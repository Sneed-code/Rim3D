# hewip4: a voice for every race, second round (2026-12-24)

**2026-12-25, now on top of `4b78f7`** (Serpentrix and Buteos): Buteos speak with the human voices, their own first set is gone; the
Serpentrix have a snake's voice of their own from eight new hiss recordings. Only data, sounds and `tools/sounds/voices.py` changed. The
`voices:` tests pass on the new data with the test program built before the merge; the C++ of `4b78f7` was not rebuilt here.

Since then also `Strain` and `Relief` for the egg laying (women of the harpies, Serpentrix and lizard-kin); the egg-laying branch plays them.

2026-12-25: egg-laying sounds remade from women only (sneed: too masculine), and the women's grunts, moans and last breaths that came from men too.

First on top of `mks6fz-more` (which holds the first round). Built in the cloud, **no PR until the line is clear, never compiled in Unreal**.

- sneed liked the first set but heard abrupt endings and a tinny, robotic tone: all sounds made anew, with a check that turns such sounds down.
- New: grunts at a light, strong and vicious blow and behind a guard or a shove, 3 each; 1 in 3 chance, 10 s wait (one for blows, one for guards).
- Humans have the same full set now, made from sneed's recordings; harpies are human voices with a bird's trill.
- Final pass after sneed listened: no spoken words, animal and person in one throat for the kin, four harpy voices with an even chance
  (one each for life), no AI-made human sounds left, and new cues `Plead` and `Last` for the executions thread.
- The sim tells of a critical or felling blow (MeleeHit `count` 4) and of a shield shove (`ShieldShoved`).
- How it works and how to add a race: [voices.md](../design/voices.md). Listening files: project files `hewip4/round2/`.
- No art step and no file to copy: the sounds are in Git (about 88 MB; the first round's stay in its history).

**For the PC test**: smokes `sound`, `melee`. By ear is sneed's part.

**Tests**: all pass except two that have nothing to do with sound and touch nothing this branch changes (the base was not run): "Town children" (3115 steps astray) and
"Terrain rules: every piece seated" (dressing 3026 over a limit of 2954).
