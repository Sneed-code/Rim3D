# The arena: matches, screens, spectators

Thalassa's stadium (the building: `city-venues.md`) holds real matches. RimWorld has no arena, so the match rules are ours
(`data/defs/Rules/ArenaRules.json`, every number there); the fighting itself is the game's own melee.

## The match (sim: `ColonySim/Arena.h`)

- Opens by itself on a map whose city has a pit, once the town's visit is friendly. Four fighters, one of each `Arena*Fighter` pawn kind, with
  ordinary gear and weapons (tribalwear and a club, flak vest and a mace, ...). They belong to the visit with `VisitorRole::Arena`: nobody defends them,
  and what happens to them costs no goodwill.
- Bout: out of the tunnel (walk), rounds with a break between, result, rest. Who meets whom follows from the bout's number, so saves and replays agree.
- Points come from the blows that land (`MeleeHit` events): one, or more for a heavy one. A fighter whose head or trunk falls to `stopLife`, or who
  has lost `stopBlood`, is stopped before it kills. One unlucky blow could still have killed (1 bout in 24), so blows between the two are pulled:
  each leaves the head or trunk a little life (`MeleeSystem::setPulled`). Anyone else's blow kills them as usual; after the bout the ring doctor patches both up (`HealthSystem::patchUp`).
- Odds: each one's strength from melee skill and record, less the house's share. Betting itself is not in yet.
- Saved in section `arena`; hashed. `Snapshot::arena` (`ArenaView`) is all the screens need. Tests: `ArenaTests.cpp`.

## The screens (Unreal: `UArenaShowSubsystem`)

- Slot `VN_SCREEN` has its own master, `M_DistrictScreen`: `LiveOn` 0 shows the still sheet of `venue_broadcast.py`, 1 the live picture `Live`. The
  shader lays the lamps, dead rows, stuck lamps, module tones and dirt over any picture, so a live one looks as old as the screen.
- The live picture is one 512 x 512 target, a pixel per lamp, drawn by canvas in the still sheet's layout (WIDE, TALL, CARD): names, called, faction, record,
  round, clock, points, odds, body, blood lost, what just happened, who is next. To put a video there, give the same `Live` parameter a media texture.
- Moving picture: a 644 x 280 camera over the sand, 8 a second, five places with cuts, no Lumen, fog or bloom, nothing beyond 90 m. Fighters' faces are taken once a bout.
- **Only while a screen is in sight** (in the view, within 140 m), at most one camera picture a frame. On Low no camera: the two faces, and the
  numbers stay live. Without a match the still sheet shows.
- Expected cost, **a guess until the PC has measured it**: 0.5 to 1.5 ms on a frame the camera takes, a fraction of that for the sheet. If the smoke says more: raise `ArenaShowPitSeconds` first.

## The nearest spectators (same subsystem)

- The stands stay full of cheap figures. Those within 9 m of the camera are swapped for the game's own pawns: same sex, skin and clothes colours, seated
  with the clip the figure was made from, everybody at another moment of it. 0 / 5 / 10 / 16 of them on Low / Medium / High / Ultra; the nearest four in full detail.
  They go back beyond 11.5 m. One is made per quarter second, and the cheap figure stays until the pawn sits there dressed.
- When a bout ends they cheer.

## To look at on the PC (smoke `devtravel`, phase `devtravel_arena`)

- Brightness of the picture by day (`Day` in the material, 4) and its tones: the camera's target is written for a display (`TargetGamma` 2.2) and the shader undoes that. Washed out or murky means that number.
- The spectators' hips over the seats, knees against the row in front; whether 16 are affordable.
- Letters: condensed bold must still read at 10 lamps high.
