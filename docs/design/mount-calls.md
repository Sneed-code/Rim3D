# Calling your own mounts

sneed 2026-12-27: "a mount summoning system kind of like cyberpunk where you can summon a horse / ridable mount / motorcycle ...
if its destroyed / killed it goes on a respawn timer ... cannot be harvested for resources ... horse could work like roach ...
again in 10m and can be dismissed (or left and its just spawned when ur far away)". And later that day: "it doesn't just appear
next to you - its just like a cooldown before you can summon another. it has its own management tab and you can use any tamed beast to
ride - or motorcycle you own".

## What the player does

- **`.` (Period), tapped:** the mount called, ridden or picked last comes. When it stands within 7 m it is sent away instead. Sitting on
  an animal or motorcycle that isn't one of theirs yet, the tap makes it one.
- **`.` held:** a small list of their mounts with what each is doing; it steps through them, and letting go calls the one lit up.
- **The Mounts tab** (bottom bar): "Yours", with health, where it is, and Call, Key (what `.` calls), Send away and Give up; and "Others
  you could ride", every other grown tame animal that can be ridden and motorcycle of the colony's, with Call and Take as mine.
- The key can be changed under Controls. It isn't on the action bar: all 15 slots are taken. (Paused, `.` still steps the game.)

## Rules

- **Which:** any animal with a `riding` block (horse, dromedary, elephant, utahraptor, T-rex) that is tame and grown, and any machine whose
  def says `callable`: only the motorcycle. No tanks or buggies. As many as they like. The first of each kind the player rides is theirs by itself.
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
- **Dead or wrecked:** no mount at all can be called for 10 real minutes at 1x (18000 steps), whichever it was. Nothing comes by
  itself afterwards. The lost one can then be called again like the others (the same coat, name and sex). Meanwhile the others can still be
  walked to and ridden.
- **No resources, ever:** not slaughtered, butchered, released, bred, milked or shorn, dead or alive, also after it was given up or
  another took its place (`OwnMount::former`). Animals can't be sold in this game, and a wrecked motorcycle leaves nothing.

Numbers: `data/defs/Rules/MountCallRules.json`.

## How it is built

- `MountCallSystem` (MountCalls.h, one a map): the ways, and moving one on its way. An animal then carries `Called` and a `Mount` without
  a rider, so nothing else moves it or thinks for it. A machine has `Aircraft::alone` and is given an `AircraftInput` each step. The same
  system brings other people theirs (`ask`; riding.md "Long ways"): those runs have `mount` 0 and use the shared pathfinder.
- `SimMountCalls.cpp` (the colony's sim alone): a `CallRecord` for each of the player's mounts, by an id that is never used again, the
  command, whose it is, death and the wait, other maps. A body carries `OwnMount` (`Aircraft::own`) with that id and a serial number;
  one left on a map that slept, while a newer body came, is removed when that map wakes.
- `MountCallCommand` goes to the colony's sim whichever map is viewed. Event `MountCall`: `count` the id, `part` 0 called, 1 there,
  2 can't get nearer, 3 sent away, 4 now the player's, 5 dead.
- Save: section `mountCalls` 1, `aircraft` 6.
- Unreal: `UMountCallSubsystem` (key, list, orders, whistle `Player_Whistle`) and `ColonyHudMounts.cpp` (the tab). The animals and
  machines are drawn as ever.
- Tests: `MountCallTests.cpp`. Smoke `riding`, phase `riding_call` (only notes what it saw until it has passed once), and `hud` opens the tab.

Another machine: `"callable": true` in its def. Another animal: its `riding` block is enough.
