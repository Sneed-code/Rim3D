# Vanguard warsuit (thread 7n3hom)

sneed 2026-12-15: a 3.4 m pilot suit with an opening back, five weapon choices (greatsword, warhammer, war axe, battle
rifle, plasma cannon) holstered on the back, climb-in/out and eject animations, sounds, damage states, weight. Made by
Codex Astra 6.3 medium from `tools/astra_suit/BRIEF.md` (one run on sneed's PC, outputs in
`Rim3D_Codex\_suit\Vanguard`). Built on the Goliath branch (#630), whose PC build failed only on a header order error
(FMachine used before it was declared), fixed here.

## Log
- cloud 2026-12-15: Astra's run done (14:16 QLD, ~33 min): suit, 74 clips, 5 weapons, wreck, pilot clips, 53 sounds.
  Wired in: sim rules + tests pass, Unreal suit drawing, art steps vanguard-copy/-art/-pilot-clips, sounds committed.
  PC test: tools/vanguard_test.ps1 via pcqueue (appends its result line here).
- cloud 2026-12-20: PC test art steps failed: goliath-prep (Blender 5.3 has no slice steps on vertices) and vanguard-copy (test copy has no Mixamo clip list). Both fixed; vanguard-copy now copies the suit anyway and only skips listing the pilot clips there.

## To do when PR 648 (tank) merges (coordinator, 2026-12-21)

Both PRs raise the save section "commands" to version 15 and "aircraft" to version 4 in Save.cpp, but with different
fields. Git won't flag this. 648 goes first, so after merging main this PR must:
- take commands 16 and aircraft 5 for its own fields (heavy/reload, suit state),
- keep loading saves written at 648's versions (15/4) and older ones,
- add a doctest that loads a 648-version save and a new save, and checks both come back right.
