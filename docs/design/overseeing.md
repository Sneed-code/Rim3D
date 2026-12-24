# Overseeing: keeping slaves in check

sneed 2026-12-24: overseeing is a job under wardening. Overseers keep slaves in check with brief, infrequent sessions (about
every three days) whose act varies: whipping one time, spanking the next. Never sexual, always clothed. Slaves have no breaks from
their mood; this upkeep is what they need instead. Code: `Prisoners.h/.cpp` (Overseeing), `PrisonerJobs.cpp`
(`OverseeSlavesGiver`, `chatWork`), `SimMotions.cpp`. Tests: `OverseeTests.cpp`, `SlaveTests.cpp`. Numbers: `PrisonerRules` `slaves`.

- **The numbers.** Suppression falls 16% a day, whatever it is at (`suppressionFall`). At 50% or less (`suppressBelow`) an overseer
  comes. A session gives back 65 points of the bar (`suppressGain`), to 100% at most. So 100% lasts (100 - 50) / 16 = 3.1 days, sneed's
  "every 3 days". (Read as "65% of what was lost" it would level off at a session every two days; one number changes it.) Social
  skill no longer changes what a session gives; it still earns `suppressXp`.
- **Who.** Anybody who does Warden work, by its own task `OverseeSlaves` (before talking to prisoners). Never another slave. Nobody
  is woken for it, nor held while in somebody's hands, in bed with somebody, or fighting.
- **A session** (`beginSession`): the overseer walks up; the slave stops what it does and stays put; `Talking` shows the act on
  both for `showSeconds`; then `suppress` raises the suppression, and the slave cowers `cowerSeconds` where the act suits it. If the
  slave is called away (hurt, an alarm), nothing is gained and it starts again later.
- **The acts** are `Interactions` defs with an `overseeing` block (`weight`, `cowerSeconds`) and `selectionWeight` 0, so nobody does
  them in small talk. Picked by weight, never the one this slave had last. A new act: one Interactions def and one Motions def.

| Act | Overseer's clip | Slave's clip | In hand | Real seconds at 1x |
|---|---|---|---|---|
| Whipping | BeatOutFire | Cower, turned away | whip | 8 |
| Caning | SmithAnvil | SlaveBrace (hands on knees), turned away | cane | 8 |
| Spanking | SmithAnvil, slower | SlaveBrace, turned away | paddle | 8 |
| Made to kneel | TrainAnimal (points down) | SlaveKneel | - | 9 |
| Dressing-down | PairArgument | PairArgumentB | - | 6 |
| Punishment drill | TrainAnimal | PushUps | - | 9 |

- **Clips.** All from our own mocap; `SlaveBrace` and `SlaveKneel` are cut by `tools/mocap/game_prep.py` from Vomit and Surrender.
  All six pairs pass `tools/clipping/check.py pairs` on its seven pairs of bodies. The three strikes are stand-ins. **Still to film:** a whip stroke, a one-handed
  cane stroke, a spanking for two (one bent forward, the other striking with a paddle), somebody standing who flinches.
- **Things in hand:** `tools/overseer_tools.py` (own models, scanned leather, rattan and wood); `WorkTools` `motionTools` with `hold` "fist".
- **No breaks:** `MentalBreakSystem::natural` skips slaves (`slaves.moodBreaks` false), they get no inspirations, and mood no longer
  counts in a rebellion (`rebellionMood` flat). Low suppression still does: neglect them and they rise up.
- **The player's order:** select a colonist, right-click a slave, "Discipline" (`SlaveCommand` Oversee). Allowed while the suppression is
  under 95% (`suppressOrderBelow`); greyed with the reason otherwise (`overseeReason`). Concubines: `lovin.md`.
- **Save:** `prisoners` version 5 (`lastAct`, `cowerUntil`, `attached`, `concubine`), `social` version 5 (`concubine`).
