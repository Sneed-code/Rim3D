# The Party Line

sneed, 2026-12-24: cultists, hostile, who build a strange portal for something that is never named, and get power for their service. No
quest talk or cinematics yet: the faction, its attacks and its town.

## The idea

When the big old exchange in the hills went dead, its operators stayed at their desks. After eleven days one of the dead lines rang, and they
answered it. Whatever is on the other end is polite, asks small practical questions and never gives a name. It has learned people entirely
from listening to them. Now it wants to come through, and has explained to them, part by part over the telephone, how to build a door.

- They look like a telephone company: linemen, spotters, gasmen, operators. Hide masks with a mouthpiece, a brass horn over one ear, the
  other ear sealed with wax.
- They carry people off because the door needs voices to test it with. People taken may come home (below).
- It is never drawn, named or explained. What it says is always ordinary: a stove, a drawer, how many beds. That is the frightening part.

## Attacks

They raid as in [factions.md](factions.md): at night, without a letter, unseen until close, gas, then away with whoever is down. New:
**operators**, a few in the bigger raids, with powers nobody can learn (`granted` in `Powers/Resonance.json`):

| Power | From door | What it does |
|---|---|---|
| Hold please | 0 % | one person stands and waits for 5 seconds |
| Cut the line | 30 % | guns, shields and machines within 7 m stop for 12 seconds |
| Put through | 60 % | one person is suddenly standing next to the operator |

A sealed ear makes a person deaf to all three (not the guns: those have no ears).

## The call (`Caller.h`, `Rules/PartyLineRules.json`)

- At night a colonist awake and alone in the dark may be spoken to by a voice they know. A letter says what about. More likely when a raid of
  theirs is near: a warning, if you know it.
- It leaves the hediff **on the line**. Below 30 % it fades by itself. Above, it grows: they break off work to listen, forget names, at 80 %
  start ringing the others, and at last get up and walk out to the door.
- **Cure:** the operation *seal an ear*. It costs half the hearing and ends it. A bionic ear can go in later.
- About two in three of the people they carry off come home after 7 to 14 days: clean, fed, in somebody else's shirt, knowing nobody, and badly on
  the line.

## The door

One number, 0 to 1, for the whole world: starts at 12 %, a little every day, 4 % for each person taken, 5 % for each who walks out. The Factions window shows
it. Letters tell of the second and third ring. Smash `TW_LineDoor` in the middle of their town and it falls to 2 %, and the operators'
powers with it. **What happens at 100 % is left for the story**: nothing does yet.

## Their town

Style `PartyLine` in `TownStyles.json`, planned like every other ([faction-towns.md](faction-towns.md)): exchange, relay house, canteen, spare parts,
joiners' shop, sealing room, booths, waiting rooms, bunks and small houses, round the open place where the door stands. Tarred boards and white
glazed tile, tin, porcelain insulators, thousands of metres of cable over the streets that all end in one place. Pieces `LR_*`
and `TW_*` in `tools/towns/line.py`; what people wear in `tools/towns/wear.py`.

The door: a ring of dark metal nobody has a name for, one lip of it curled the wrong way, with their own scaffolding, cable combs and spare ear pieces round it. It
can be walked through, and nothing happens.

## The Guess (sneed 2026-12-24: "rig that guess up", "fast fluid spider like")

It has heard thousands of people and seen none of them, so this is its guess at one. An ear in the place of a head with a mouth where the hole should be, a chest
that is only a bellows, hands with seven fingers because nobody ever told it how many, and a fifth arm to hold the receiver, its cord torn off. 2.75 m tall. Built
from bones and flesh by rules (`tools/party_line/guess.py`), no picture or model of a living thing went in.

**When it comes** (`brings` on the faction in `Factions.json`, read by `Raids.cpp`; any faction may have one): only after a raid of `minPoints` 1500 and up, one of
them, never with scouts or a siege. Its `cost` comes out of the raid's points. It follows `afterSeconds` (900, half a real minute) behind the people, belongs to no
squad and hunts by itself. When the raid is beaten or has gone, it hunts on alone for 40 seconds, then runs off the map; if there is no way out it fights on.

**What it is** (`Things/PartyLine.json`, `race.intelligence: "Horror"`): `tireless` (flat out wherever it goes, no stamina, runs straight at prey in front of it
without waiting for a plan), `sightless` (the dark doesn't slow it), `unfeeling` (no pain, no blood, never lies wounded). About 10 m a real second. It rakes with
either hand and bites, a blow about every second; a tool's `windup` (5 steps) is its own time to the hit. It leaps 3 to 8 m.

### How it moves

Everything is one rule, in the game and in the film: the foot solver of the hive insects (`LegGait`, [insect-motion.md](insect-motion.md)) with rules of its own
(`tools/party_line/guess_gait.json`, copied to `rig.gait` in `assets/animal_art.json`).

- Steps get longer with speed instead of quicker (`reachFast`). A foot lifts while the one beside it is still coming down (`overlapFrom`), a step is over in 45 to
  130 ms. A hand on the ground doesn't slide, turn or tip until it leaves (`flatFoot`); its fingers gather as it lifts and are thrown wide to land.
- The body has weight: a sudden start, stop or turn swings it, and it settles in a tenth of a second (`surgeRate`, `surgeDamp`). The spine bends into a turn front
  first, the neck whips on a dead stop and the ear stays level (`rig.carry`).
- It looks ahead (`lookAhead`): the body rises before a crate, hands go on top of it, and an arm that can hardly reach any more steps at once. An arm goes round its
  own neck (`turnClear`).
- Blows (`acts.py`) start from whatever the body is doing. A rake lands in 0.15 s, a bite in 0.13 s, and the hand that struck comes down as the next step.
- Its clips fade into one another in 0.07 s and it turns 900 degrees a second, where a machine takes 0.3 s and turns 110.

`body.py` makes the mesh (59,641 triangles), skeleton (108 bones), weights and pictures; `moves.py` the ten clips at 60 pictures a second, and it fails if a foot
slides more than 4 mm, a hand sinks more than 12 mm, a joint jumps or limbs go more than 14 mm into one another; `pack.py` the GLB; `film.py` the film.
**On the PC**: `party-guess.tar.gz` goes into `Rim3D_Codex`, then the steps codex-models and animal-art.

It picks lone and weak people, comes round out of the guns' sight and breaks off behind cover when a strike goes badly; it never goes down
and is torn only by the blow that kills it: [monsters.md](monsters.md) "Hunting" and "Monsters: never down, gored only in death".

`brings` is a list: any number of monsters, each with its own points, cost and delay.

Its voice (cues `Guess_Idle`, `Guess_Hurt`, `Guess_Pain`, not used now that it never goes down, `Guess_Effort` with every blow, `Guess_Death`) came with `hewip4` ([voices.md](voices.md)). Each slot lists its own cue first and the hive insects' after it, for a game without them. `Guess_Anger` and `Guess_Fear` have no moment in the game yet.

Tests: `Tests/CustomsTests.cpp`. Bench: `./build/simrun --faction-raids N --raid-faction PartyLine`.

## The Cradle (sneed 2026-12-25)

The callers kept asking for somebody to come and fetch them, and this is what they pictured. It comes with raids of 800 points and up, 600 seconds behind them, costs 200 of
their points, and carries people off by itself: into its ribs and away at 6.2 m a second. Whoever it gets off the map goes to the door as if a raider had taken them.
Everything else about it: [monsters.md](monsters.md) "The other three".
