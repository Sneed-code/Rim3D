# Colony bugs found by playing years with every new system (2026-12-22)

Branches `claude/project-thread-fznncp` (on the packed group `mks6fz-colony`) and `claude/project-thread-fznncp-story` (one
fix that needs the places to explore, on `mks6fz-story`). Sim only, no Unreal code. Found with the soak tool
(`docs/design/colony-scenario.md` "Soak watch") plus a made-up player who uses all the new systems and gives random orders.

**Fixed, each with a test that fails on the old code:**
1. Room ratings (impressiveness, space) missed about half of all walls put up or taken down, until something else changed.
2. A crawler thrown by a blast lost its moment of rest when the game was saved and loaded (new save section "punted").
3. An order to haul or take a drug, given to a drafted colonist or one the alarm had called up, was accepted and then nothing
   happened until the alarm was over. It is carried out at once now.
4. Somebody in a mental break, a fist fight, a prison or on its way off the map accepted jobs, parties and funerals and never
   went. Orders are refused with the reason; parties and funerals call somebody else (`JobSystem::takesOrders`).
5. A doctor whose hands barely work (2%) bandaged for eleven hours while the patient had to stand still. Tending goes at a
   tenth of full speed at least (`MedicineRules.tendSpeedMin`; marked unverified, the wiki gives no minimum).
6. **Whoever was about to die when the game was saved was dead right after loading, with no message and no body looked after.**
   They die in the next step now, as in the game that was saved.
7. (story branch) A colony with no houses ran for shelter into the nearest ruin at every alarm, guards and traps or not.
8. Somebody whose hands barely work (7%) beat a fire slower than it grew, and stood at it for hours. The beat is the same for
   everybody now, as in RimWorld.
9. After a load, a cruise missile from afar came down on somebody else: it picked from the colonists in the order they lay in
   memory. They are sorted now.
10. **At an alarm everybody without a weapon ran into the nearest house even when it was on fire** (498 C), stood there and
   died: 99 of 100 in one run. Nobody shelters where it is much hotter than outside and too hot for them, and they leave a
   shelter that burns.
11. **People ran out of a burning dining room with heatstroke and went straight back in for their meal**, or to beat flames, until
   31 of 40 were dead. No job of their own takes anybody into deadly heat now (RimWorld's rule), and somebody with a serious
   heatstroke leaves the fire in there to the others (`JobSystem::tooHotToWork`).
12. After a load, a room over 235 C set other things alight than in the game that was saved: the dice hung on the room's id,
   and a loaded game numbers its rooms anew. Rolled per cell now. **Never seed dice with a room or region id.**
13. A starving prisoner nobody fed got up and lay down every two seconds all night: it woke to eat, but a prisoner only eats
   what a warden brings.
14. **A protagonist who visited another map had no talents there, and lost them for good if the game was saved meanwhile.** They
   go along and come home now, with what was learnt there. Talents of a dead one were never cleared, so a save made then was
   not the same game after loading.
15. A wall counted as being outside, so people went into a house at 498 C to mend its walls or beat them out (27 more dead).
16. Somebody hungry who ran for shelter was let off at the first corner, saw the enemy again and ran again, in and out of one
   door all day. They run on until they are there.
17. Ash or rubble that fell in the first step after a load didn't know its age, so the loaded game drifted off from the first.
18. Fighters (drafted, defending, raiders) and animals that caught fire stood in the flames and carried on until they burned to
   death: the biggest killer in the last runs. RimWorld puts fire before drafting; now they run about until it is out.
19. When a burning house lost a wall, the rooms got new numbers half way through the fire's turn, and the heat of that house set
   a cool house next door alight. (It also made a loaded game drift off.)
20. People frozen in a cryptosleep casket (or any pod) still sobered up, went through withdrawal and had moods. All of it stands
   still now, as in RimWorld.
21. Two foals that set off after their mother in the same second asked for their ways in another order after a load, so the
   loaded game drifted off.
22. Doctors walked one after another to people lying beside an insect brood 250 m from home, and were mauled too: 60 of 100 people died
   in five days. As in RimWorld nobody goes to rescue, treat or feed the downed by themselves with an enemy (or a brood mound) within 40 m; an order still works.
23. A patient who happened to stand on a bed lay down in it even when someone was already lying there, and the bed's booking was lost
   when one of the jobs on it ended, so a loaded game went another way. The bed is checked first, and a booking goes back to who is left.
24. People went 140 m from home, one after another, to fetch bodies, bows and stone lying in front of a temple's guards, and were killed
   there. Work more than 60 m from home with an enemy or a brood mound within 40 m of it now waits; an order still works, and so does hunting.
25. The last raider of a beaten raid, cornered and with nobody left to fight, stood there for good and the alarm never ended. It goes home now.
26. Everybody who joined after the start (wanderers, crash survivors, quest guests and refugees) came naked, and froze in the first cold night.
   They come in what the first colonists wear, with a warm hat in the cold. This one is in the game on `main` too.
27. Beside a new or removed wall or shape, the spots people walk to and the steps too tight between trunks stayed as they were, but a
   loaded game worked them out new: the two walked different ways days later. A save made in the moment a wall changed while a long
   route was being worked out could also refuse to load; the route now starts again.
28. A load redid a half-done route search before mined rock, roads and fires were back, so the loaded game began it again
   and drifted. It is redone last now (`Pathfinder::redoSearch`).
29. Somebody climbing out of a stream against the current crept 4 cm a second, so a horse resting in the way held them for hours on the
   way to dinner. Walking through the others now lasts long enough to get a metre on, and the current alone leaves 6% of the pace.
30. A step that ended with toxic buildup or cold going up a stage walked one more step at the old pace, a loaded game did not: they
   drifted apart. Paces and senses are worked out at the step's end now (`HealthSystem::settlePending`); going down still waits.
31. Somebody poisoned to the brink (consciousness under 0.3: RimWorld lays them down, here they stay up) went on working at a tenth of
   the speed; as a doctor they held their patient for three hours. They do nobody's work now (`JobSystem::fitToWork`).
32. A patient on bed rest and somebody who is down only grew more tired: a prisoner healing in bed was at no rest at all for a day. They
   sleep where they lie now, as in RimWorld (`NeedsSystem::step`).
33. An animal that stopped inside a building (walking through it after being stuck) never found a walk that started there and stood in
   it for days: a camel in a reliquary. It goes straight to the nearest free cell now (`AnimalSystem::walkOutOfSolid`).
34. With a raider on the map out of sight and an angry animal coming in and out of it, the colony was called up and let go with every
   glimpse, up to 170 times an hour. Whether only strays are about is judged by all enemies on the map now, seen or not (`Raids.cpp`).

**For later tasks:** a new job giver outside the think list must ask `takesOrders` first, and `Fighter` too unless it calls
`FighterSystem::beginJob`. A new component on a pawn must be written in `Save.cpp` and in the state hash.
