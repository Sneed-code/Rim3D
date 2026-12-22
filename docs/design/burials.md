# The dead: graves, funerals, pyres

`Burials` (`Burials.h/.cpp`, `BurialJobs.cpp`) sits on top of the burial places of `Facilities` (facilities.md), which
own the building, the body inside and the hauling job (`CarryToFacility`). Numbers: `Rules/BurialRules`. Tests:
`BurialTests.cpp`.

## Whose dead matter

- **Only our own.** sneed, 2026-12-22: "this is going to be an issue with large numbers. enemy deaths dont matter, or
  graves." Nobody hauls, buries, burns, mourns or mentions a dead enemy or stranger, and none leaves a `DeathRecord`.
- **Their bodies are cleared away**: once a minute, those that have lain `strangers.goneHours` (48, as severed parts) go
  with all they carried, at most `strangers.perMinute` (20) a minute, without a job or a message. One within
  `strangers.seenM` (25 m) of the pawn the player walks waits until the player is gone, or for twice as long. A body the
  player gave an order for, or marked to be stripped, stays.
- An empty **gibbet cage** is offered one stranger, the nearest that has lain a day, however many there are.
- **Grief only through bonds** (decision 0011). The social system writes down who loved, married or befriended the dead
  *before* the bond ends with the death (`DeathRecord::mourners`). Nobody else's mood changes. So there is no colony-wide
  "colonist left unburied" and no mood for seeing a body, unlike RimWorld. The main character has no mood at all.

## Graves

- Haulers bring our own dead at once: sarcophagus, then grave, then mass grave; the nearest of each.
- **Filling in** (`GraveWork`, Hauling, a shovel in hand): 288 s of work. Then the grave has its name, age, dates and
  cause of death, and who misses them. **Digging up**: 576 s; the body then lies there until told otherwise.
- A grave can be **kept for** one of the dead.
- By hand: X carries a dead person as it does a downed one (pawn-carry.md); X again beside an open grave lays them in it;
  F fills it in. X offers a dead enemy only if the player gave an order for that body.
- **Orders for a body** (overseer box): bury now, burn, leave here. The same button again takes it back. This is the only
  way an enemy gets a grave.

## Funerals

A filled grave of someone who is missed is owed a funeral. It starts by itself between 8:00 and 19:00 once at least half
of the mourners are free (after a day: any of them), never while enemies are about, or on order. After three days without
anybody free it is dropped. Guests are the mourners plus whoever thinks +10 or better of the dead; they stand round the
grave for an hour. A raid breaks it off, and it is held another day.

Quality = 70% for how many came of those who could (full at 10) and 30% for the best speaker (Social / 20; the main
character counts as full). Outcomes 5 / 15 / 60 / 20 as in RimWorld, the two good ones weighted by quality: moods -3, -1,
+5, +8 for six days, for mourners who were there. Source: RimWorld wiki, Rituals and Thoughts/Ritual Quality.

**Visiting** a grave is a pastime (`VisitGrave`). Mourners go to their own dead and get +3 for two days (ours).

## Mass graves and pyres (ours)

- **Mass grave**, 3x3, 12 bodies: our own dead when no grave is free. Clothes and weapons are laid beside it, only the
  names are kept. Filled in when full or on order.
- **Pyre**, 2x2, 30 logs, 4 bodies: only bodies the player says to burn. Lit when full, six hours after the first, or on
  order; burns three hours and leaves ash. It can't set anything else alight.
- The crematorium's bill burns animals as before, but a person only when the player says to burn that body.
- Their models, and the wrapped bodies seen in them: [lab-grave-art.md](lab-grave-art.md).

## Saving

Save section `burials` (v1): graves, orders for bodies, death records; all in `Sim::stateHash`.
