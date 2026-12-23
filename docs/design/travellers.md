# Travellers: the first day's side quest

sneed 2026-12-23. Sim: `Travellers.h/.cpp`. Data: `data/defs/Quests/Travellers.json`, the incident `TravellerArrives`.

On the first day, between 9:00 and 15:00, somebody of a friendly faction walks up to the camp and asks for something. One of three quests is drawn
by chance, and the faction by chance among those with `firstFriend` (tribal, medieval, industrial). The player can refuse: they walk on and nobody
minds. Until day 3 (`quietDays`) nothing else comes by chance.

| Quest | Asked | Pays |
|---|---|---|
| `Traveller_Guest` | keep them safe for 2 days | 5 XP, reputation +2 |
| `Traveller_Raptor` | hunt one odd-coloured raptor (6 colours) within 2 days | 10 XP, reputation +3 |
| `Traveller_Hunted` | fight off two raiders of the faction's `rival` 1 to 2.5 hours later | 10 XP, reputation +3 |

- **The guest** (`HouseGuest`) lives with the colony: works, eats, sleeps, fights. Orders to them are refused (`Sim::guestOrdered`; an order to a group
  goes to the others). They don't make raids bigger and don't count for the bedrooms of the first quest.
- They join the raptor hunt once it is marked, hurt, or somebody under arms is within 60 m, and go for the raiders within 60 m.
- **The end**: two days after the yes, or one day after the raptor or the raiders are dead, a caravan of their people comes. It trades like any other and
  the guest leaves with it. Left undone: the caravan comes all the same, without reputation or XP. If the guest dies: failed, reputation -2.
- For another start: give the incident other `hours`, or take it out.
