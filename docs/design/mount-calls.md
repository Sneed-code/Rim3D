# Calling your own horse, raptor or motorcycle

sneed 2026-12-27: "a mount summoning system kind of like cyberpunk where you can summon a horse / ridable mount / motorcycle ...
if its destroyed / killed it goes on a respawn timer ... cannot be harvested for resources ... horse could work like roach ... just
motorcycle and a horse / raptor for now ... again in 10m and can be dismissed (or left and its just spawned when ur far away)".

## What the player does

- **`.` (Period), tapped:** the mount called or ridden last comes. When it stands within 7 m it is sent away instead. Sitting on
  another horse, raptor or motorcycle than their own, the tap makes that one theirs.
- **`.` held:** a small list of the three with what each is doing (here, on its way, resting 4 min, lost, another in 9 min); it steps
  through the ones they have, and letting go calls the one lit up.
- The key can be changed under Controls. It isn't on the action bar: all 15 slots are taken. (Paused, `.` still steps the game.)

## Rules

- **Whose:** one horse, one utahraptor, one motorcycle. The first of each kind the player rides is theirs. In the defs: `callAs`
  (`horse`, `raptor`, `motorcycle`) on Horse, Utahraptor and Vehicle_Motorcycle. No tanks, buggies or T-rex: they have no `callAs`.
- **Coming:** nearer than 90 m it comes from where it stands. Farther, on another map, or sent away before, it appears about 50 m of
  way off, never nearer than 18 m, where the caller can't see it, and not in front of the view if there is a choice. With nowhere hidden,
  open ground behind their back at 42 m or more. The way is a real one (a flood over the ground from the caller outward, so a place it
  can't walk or drive from is never picked). A horse gallops, slows for corners and stops about 3 m off; the motorcycle is driven like any
  other, by its throttle and bars. Both brake for people.
- **Not:** under a roof, on another storey, aboard a ship, in the air, lying down, while riding, or where there is no way. The sim
  says which (CommandFailed, shown on the screen).
- **Sent away or left:** sent away it goes off out of sight and is kept; it needs no food there. Just left, it stays where it is until called.
  A colonist doesn't borrow it for a far job.
- **Hurt:** it comes with its wounds. Sent away with less than 90% of its health it rests for the missing share of ten minutes.
- **Dead or wrecked:** another comes 10 real minutes later at 1x (18000 steps), the same coat, name and sex.
- **No resources, ever:** not slaughtered, butchered, released, bred, milked or shorn, dead or alive, also after another took its place
  (`OwnMount::former`). Animals can't be sold in this game, and a wrecked motorcycle leaves nothing.

Numbers: `data/defs/Rules/MountCallRules.json`.

## How it is built

- `MountCallSystem` (MountCalls.h, one a map): the ways, and moving one on its way. An animal then carries `Called` and a `Mount` without
  a rider, so nothing else moves it or thinks for it. A machine has `Aircraft::alone` and is given an `AircraftInput` each step.
- `SimMountCalls.cpp` (the colony's sim alone): `CallRecord` for each kind, the command, whose it is, death and the wait, other maps.
  A body carries `OwnMount` (`Aircraft::own`) with a serial number; one left on a map that slept, while a newer body came, is removed when
  that map wakes.
- `MountCallCommand` goes to the colony's sim whichever map is viewed. Event `MountCall`: `part` 0 called, 1 there, 2 can't get
  nearer, 3 sent away, 4 now the player's, 5 dead.
- Save: section `mountCalls` 1, `aircraft` 6.
- Unreal: `UMountCallSubsystem` (key, list, whistle `Player_Whistle`), nothing else: the horse and the motorcycle are drawn as ever.
- Tests: `MountCallTests.cpp`. Smoke `riding`, phase `riding_call` (only notes what it saw until it has passed once).

Another kind: `callAs` in its def, a `CallKind`, `kindOf`, its names in SimMountCalls.cpp and MountCallSubsystem.cpp, a group in the save.
