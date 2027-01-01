# The player's party

sneed, 2027-01-01: "drafting is one thing but party is diff. a party is where you basically get pawns to join your party and they act
on their own volition to assist your goals (you dont micro them) but they have common sense." Any number of them; raids, quests,
mining, woodcutting, travelling.

**Not drafting.** Drafting is as it was: a drafted member obeys your clicks and comes back to the party when you stand them down.

## Who is in it

| You do | What happens |
|---|---|
| select people any way (click, drag a box, the faces at the top), **P** | they join; all of them in already: they leave |
| walking, look at somebody, **P** | that one joins or leaves |
| **P** with nobody selected or looked at | the party window |
| **Shift+P** | at home: they come to you and stay near, or go back to their own work |
| window: **groups 1 to 9** | one click takes a group along, another lets it go; "keep as group" makes one of the selected, or of the party as it is |
| window: **wait here / come along** | for all, or for one in the list |
| window: **send home** | leaves the party; from another place they travel back by themselves |
| window: **leave / let all go** | out of the party, they stay where they are; groups are kept |

Anybody of yours fits: people and the colony's machines (machines stay on their own map). Not prisoners, guests or you.

## What they do

- **At home** (toggle off, the start): their normal lives. Walk over the line to the next tile and they come after you.
- **Everywhere else, or called**: with you. `PlayerParty::think`, every 15 steps, gives each a place in a loose ring behind you
  (sunflower spiral, so two or two hundred fit), and how fast: 7 m behind they run, 22 m behind they sprint.
- **Copying.** You dig: they dig round the same rock, ore of the same kind first within 18 m (every sixth rock under a mountain
  stays, so the roof does). You cut: they cut that kind. Farming, building, hauling and the rest: the work itself is done within 24 m
  of you. Your own marks (mine, cut) come first. Whoever can't (no skill, no hands) hauls or helps with something else. They go on
  for 25 s after your last stroke while you stay there. A mark they made for themselves goes away again when they stop.
- **Fighting** when there is a fight: an enemy within 50 m who knows of somebody, or whom you attack (up to 80 m, for 8 s after your
  last shot). People unaware of you are left alone, so sneaking works. Armed and able ones fight with the whole fighter AI (cover,
  flanks, falling back) on a leash round you; the rest keep 16 m behind and look after the hurt. 5 s after the last enemy they go on.
- **Common sense.** You creep: they creep. Somebody's traps near: they walk in your footsteps, in a row, and do no work. You ride:
  they take the mounts and seats within 30 m and get off when you do. A friend goes down: tended, and carried along when you go on.
  Ill ones stay in bed at home. Told to wait: they stay within 9 m of the spot, eat, sleep, defend it.
- **A hall full**: who finds no free cell near you takes the nearest one further out.

## Travel

| You | They |
|---|---|
| walk, ride or drive over the line to the next tile | on their own feet, mounts or seats after you, in sight all the way |
| take a door, ramp, stairs to another place, a city's street | there a step after you, on clear ground round you |
| fast travel (only to places you have reached yourself) | with you, the hurt and the dead too. Not: who was told to wait, has a breakdown, or is on a train |
| take a train | those within 60 m of you board first; no seat: they walk after you |
| take a shuttle | party first, within 15 m; no seat: they stay |
| send a caravan | the trip window starts with the party picked |

## For other systems

- **Who is in it**: `Sim::party()` (`PlayerParty.h`), one list over all maps: tile, entity there, colonist at home, waits, with, sameMap,
  downed, dead. Quests, reputation and the temple's way home use this, no list of their own.
- **Is this pawn taken?** `partyWith(reg, pawn)`: whatever gives people things to do leaves them alone when true (duties, alarm, outings).
- New ways of moving the player from map to map need nothing: `Sim::sharePartyLead` sees that they stand on another map and brings the party.
  Walking over a line (`crossTo`) is the exception: nobody is moved, they walk.
- A new kind of work is copied by itself when it is a work type; a new one with marks needs a line in `thinkPartyWork` (`FollowJobs.cpp`).
- Numbers: `data/defs/Rules/PartyRules.json`. RimWorld has no party, they are all ours.
- Social parties (`JobType::Party`, `PartyJobs.cpp`) are something else.

Tests: `PlayerPartyTests.cpp`; smoke `party`. Code: `PlayerParty.cpp` (what each should do), `FollowJobs.cpp` (the work), `SimParty.cpp`
(maps, commands), `PartyPanelSubsystem.cpp` (key, window).
