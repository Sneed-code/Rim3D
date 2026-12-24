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

## Monsters: one drawing, waiting for sneed

**The Guess** (`tools/party_line/guess.py`, picture by `show_guess.py`): it has heard thousands of people and seen none of them, so this is its guess at one.
An ear in the place of a head with a mouth where the hole should be, a chest that is only a bellows, hands with seven fingers because nobody ever told it how many, and a
fifth arm to hold the receiver. 2.75 m tall. Built from bones and flesh by rules, no picture or model of a living thing went in.
Not in the game: no def, no skeleton, no moves. If sneed likes it, next are a rig, a walk, and one of them in the biggest raids only.

Tests: `Tests/CustomsTests.cpp`. Bench: `./build/simrun --faction-raids N --raid-faction PartyLine`.
