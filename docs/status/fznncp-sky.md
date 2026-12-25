# Long simulated games, round 2 (fznncp-sky)

On top of mks6fz-sky (53969b9c). Cloud only, no PR: the packing thread merges this branch into sky. Sim code and tests only;
nothing here was compiled in Unreal. How the games are played: `docs/status/fznncp.md` (the test player itself is on the
throwaway branch `claude/project-thread-fznncp-sky-tools`).

Games: the 1 km start map, a quiet one, 50 people, a jungle; with quests, raids, factions, oil and pipes, wires, reloading,
talents, gliders and jumps, harpies, floating mountains, trips to other places and parties into the insect lair.

Fixed, each with a test:

1. A shot that starts or ends right at the insect lair's mouth ran forever and crashed the game.
2. An upper floor ordered over the map's edge crashed the game.
3. The river's current was worked out again every few hundred steps on the 1 km map though nothing had changed (0.2 s freezes).
4. A torn live wire was dead for the first step after loading (new save section `powerWatts`, old saves load as before).
5. The first day's traveller came while the main character was away on another map.
6. Doctors, wardens and food carriers only saw patients, prisoners and beds on their own floor: people bled out upstairs and
   in the lair. They now cross floors for tending, rescue, sick beds, feeding, taking prisoners and talking to them.
7. Somebody ordered to "work here" who then fell too ill to work started and dropped the same job every step for hours.
8. A body let go on a wide roof or a mountain's top stayed there for good. It walks (or crawls) to the nearest edge now.
9. Somebody who fell onto a mountain ended up inside the rock for good. They lie on its top now, then get down (8).
10. A weapon swing in the same moment the pawn left the map crashed the game.
11. The nests deep in the insect lair counted as enemies beside whoever stood on the ground above: nobody was rescued or tended there.
12. Road damage was counted differently in a loaded game (the check only, not the roads).
13. A patient stayed held in place for hours when the doctor was sent off the map in the middle of a bandage.
14. Somebody on an upper floor with no way down starved up there. They let themselves down at the edge (docs/design/levels.md).
15. A road or railway cut through a mountain got its rock roof back after loading.
16. What the player set by hand for the main character's work was forgotten when saving while they were on another map.
17. The old holders of a claimed place came to take it back in the middle of another attack.
18. In its first second a loaded game took the time to be zero for fires, climbs and aircraft, so it could go its own way from there.
19. A bed's owner destroyed in the same second as the save made the loaded game look different (the check only).
20. **A game with anything built where rock had been mined out could not be loaded at all** (the buildings were put back before
    the rock was opened). Such saves load now, old ones too. Main has the same fault; its own small fix is `fznncp-savefix`.
21. A live torn wire shocked one person, then everyone who came to help, until they died (79 deaths in the 50-people game).
    They keep clear of it now (docs/design/power-wires.md). New numbers in WireRules: throwSpeed, throwUp (ours).
22. One animal far off sent everybody who came to help the wounded back to the shelter, again and again, until the wounded had bled
    to death. Helpers and unarmed people turn back only within 20 m of it now (docs/design/raids.md).
23. A save listed a bed's owner who had died in that very second (harmless; the loaded game wrote another file).
24. A lair insect out at the hole's mouth went for somebody a little too far out, let go, and went for them again every few seconds;
    the colony's alarm went on and off with it all night, waking sleepers and turning back whoever helped the wounded.
25. Somebody set down right against a tree past the map's edge could not take a step and starved there.
26. The copper of a wire whose two ends were gone lay a metre further on in a loaded game, and the two games went their own ways.
27. People out past the map's edge walked at twice their pace and could coast into the rock at the edge and stay in it for good.
    They walk at their own pace, round trees by the shortest way and round the map's corners (docs/design/outland.md).
28. A crowd round a live torn wire was still shocked again and again (fix 21 only helped who was alone), and people went back to a bed,
    a building site or a meal beside it until they died. A shock throws them clear now and they keep away from what lies there.
29. People went one after another to help the wounded who lay under the gun of an old ruin and were shot down there (7 of 14 in the
    jungle game). They keep out of its sights now unless the player orders it; behind a wall the wounded are fetched (docs/design/field-care.md).
30. The game crashed when a gun turret's target got into a vehicle or was carried off while the gun warmed up (1 km game, day 1).
    The main game holds the same fault.
31. Somebody who had a breakdown out past the map's edge stood still there until it was over, ten hours and more, sick or hurt. They walk
    home first (docs/design/outland.md).
32. In a loaded game the wreck of a Concord shuttle had its way in open to shots, so bullets struck elsewhere than in the game it was
    saved from.
33. A fire on a wood floor or carpet never went out: the floor counted as fuel and only went once the fire was out. It burns away after
    three hours now, as in RimWorld (docs/design/fire.md).
34. The game crashed when a predator finished eating an animal in the very second that carcass was due for its own look at the clock
    (1 km game, day 1).
35. Where two shell craters on a road overlapped, walkers paid for the crater twice until the game was loaded again.
36. A bridge built where the ground beside it had been dug or raised lay at another height in a loaded game (0.2 m to 2 m), so people
    took other ways. Saves hold each deck's height now, section "decks" (docs/design/roads-bridges.md).
37. A train standing at a platform was not there in the first step after loading, so whoever set off just then walked through it.
38. A Remnant weather machine whose cluster was taken off the map at once (the "clear event" button) went on heating or cooling the air,
    or darkening the sky, until the game was loaded again.
39. A game saved within half a minute of a brood mound being destroyed could not be loaded ("a bad brood mound"). Its lists drop what is
    gone at the end of every step now, and those sent at the last mound go home at once.
40. A game saved just after somebody in a commanded squad (the player's or a raid's) left the map could not be loaded ("a squad with a
    pawn that isn't there"). The same cure.
41. A game saved within 15 seconds of a visitor or trader being gone for good could not be loaded ("a visit with a pawn that isn't there").
    The same cure as 39 and 40.
42. Ground to be levelled with a tree on it, under a building plan that was then blown up or burnt: nobody was ever told to cut the tree,
    so the digging waited forever (until the game was loaded). Looked at once a minute now.
43. Where roads cut each other, a loaded game gave some cells to another of the roads, so other paving was planned there.
44. A blown-up road cell that got other paving, which a road planned later wanted, stayed broken until the game was loaded; and a road that
    was taken away left its kind behind, so the loaded game counted as another one.
45. A raised shield eases the bodies in front of it apart one after the other, in the order the game happens to keep them, which is another
    one after loading: a crowded fight went differently. In id order now.

Every other kind of order (272, 5,365 orders) given to somebody who has left the map, is dead or is no pawn: no crash.
