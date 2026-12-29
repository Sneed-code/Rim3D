# Tieflings (branch claude/project-thread-3cfxse) - PAUSED 2026-12-29

Paused on sneed's order: human eyes and skin first, then the other races. Cloud only, no PR. Nothing is in the game's files yet, never seen in Unreal.

## Done (tools/races/tiefling/)
- Sixteen head shapes fitted to sneed's pictures (eight human-like, eight fiendish), ears, horns, first hair, first colours.
- First man (0) and woman (4) with the lifelike people's skin rules under the race's colour: `skin47.py` is a port of the head rules in
  `SkinRulesCommandlet.cpp` (not a run of them), `close.py` shows one head in shaped light through the Natural curve.
- The full body stays complete. Underwear is paint in previews only: export from `whole_<sex>.npy` with `dressed(wear=False)`.

## Not done
- The accepted human skin and eyes under the tiefling colours, then on all sixteen. Heads 0 and 4 were redone; the other fourteen still have the old skin.
- Woman's (4) front hairline is a hard straight edge; a few hairs pass through the man's (0) ear; brows read as solid shapes.
- "How fiendish" slider, wings on or off, game files (merge branch rlwv6x first), old look behind its tick box, clothes and clipping.
- No checks run yet: check_surfaces, check_defs, uecheck, test_races.
- On the first PC build: look at an unclothed body.
