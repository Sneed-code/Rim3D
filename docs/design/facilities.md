# Buildings with an effect of their own

Sim: `Facilities.h/.cpp`, `FacilityJobs.cpp`. Screen: `FacilityPanel.cpp` (called from the inspect box). Tests:
`Tests/FacilityTests.cpp`. Gap 8 of the 2026-12-22 gap list: buildings a player could build that did nothing.

## How it works

A Things def with a `facility` block gets a `Facility` part. `kind` names the rule in the code, `effect` is the first line
of its panel, and the rest are that rule's numbers. A machine that takes time has `cycles.<id>` with `label`, `hours` and
`costs`; costs come straight out of storage when the cycle starts. Numbers that are ours are listed in the def's `ours`.

- The panel asks `lines()`, `actions()` and `candidates()`, and sends a `FacilityCommand{building, action, pawn}`.
- A person or body inside is off the map (`InsideFacility`). Hunger, rest and health stand still for them. If the building
  goes, they come out where they went in. A cycle without power for a day puts its person out, sick.
- Someone who can walk goes there by the `UseFacility` job; a helpless person or a body is brought by the hauling task
  `CarryToFacility`.
- What happens is told by the `FacilityNote` event.

## The kinds

| Kind | Buildings | Effect |
|---|---|---|
| Burial | grave, sarcophagus | Holds a body. Rules on who is buried, funerals and grief: the graves thread's `Burials` |
| Cage, Spike | gibbet cage, skullspike | Slaves near it fear more, three sources at most |
| Instrument | piano, harp, harpsichord, drum | Listeners nearby enjoy the music |
| DanceLight, Speaker | lightball, loudspeaker | Dancing in free time, better parties |
| SmokePot, SmokeCloud | burnbong, autobong | Smoking for fun; smoke that gets a room high. Both burn smokeleaf leaves |
| SleepBoost | sleep accelerator | Beds beside it: sleep x1.35, hunger x1.2 |
| Stasis | cryptosleep casket | Freezes a person |
| Biosculpter | biosculpter pod | Heal, regrow, one year younger, pleasure |
| Supercharger | neural supercharger | One person a day: +10% consciousness, +25% learning, +20% hunger |
| Gestator, Recharger, BandNode, Booster | the machine workshop | Friendly machines: grown, charged, limited by bandwidth, faster near a booster |
| Subcore | softscanner, ripscanner | Standard subcore from a person; high subcore from a prisoner, who dies |
| WasteMaker | toxifier generator | Power, and a wastepack every 3 days. In the open, wastepacks leak tox gas |
| GeneExtractor, GeneBank, GeneAssembler | gene machines | Copy a gene, keep it, give it to someone |
| Focus | altar, ideogram, throne, reliquary | A place to meditate; the reliquary needs a relic on show |
| Lectern | lectern | A speech changes the listeners' mood for 8 days |
| AirPump | oxygen pump | Clears gas from a closed room |
| SiteScanner | orbital scanner | A quest every 6 days, when one fits |
| Beacon | ship landing beacon | Four in the corners of a rectangle, 6 to 40 m apart, mark a landing place |
| Passive | subcore encoder, wastepack atomizer, slab bed, vac barrier | Work through bills, fuel, mood and gas; only the panel line is here |

## Machines

The colony can run 6 points of machines once it has a gestator, recharger or band node, plus 1 for each powered node. A
machine is a pawn with a `ColonyMech` part and no `Faction`, always drafted. The standing order for all of them is guard,
follow or recharge. Energy falls 3% a day standing and 10% busy; at 5% it goes to a recharger; at 0 it shuts down.

## Not done

- The skyhull flight set (pilot console, chemfuel tanks, thrusters, lift field extender, lift engine, signal jammer)
  needs flying the skyhull, a job of its own.
- Recommended for removal, still in the game: growth vat (children are dropped), deathrest casket (no deathrest), holding
  platform and serum centrifuge (no Anomaly entities).
- There is no vacuum, so the vac barrier and oxygen pump only deal with gas.
