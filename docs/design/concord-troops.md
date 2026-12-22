# Concord troops: armour, weapons, pawn kinds

Looks: sneed's five pictures (2026-12-22). Worn ivory plate, crimson cloth, gold trim, navy under-parts, the orbit star, no crowns.
Every number is an existing item's (RimWorld's), so nothing here needs its own balance.

| Suit | Numbers of | Kind | Points | Weapon (numbers of) |
|---|---|---|---|---|
| Concord guard | marine | city guard | 100 | carbine (charge rifle) |
| janissary trooper | recon | trooper | 100 | carbine |
| janissary breaker | marine | breaker | 100 | plasma gun (incendiary launcher) |
| janissary gunner | recon | gunner | 100 | machine gun (LMG) |
| janissary assault | marine | assault | 100 | cleaver (axe) or drum shotgun (chain shotgun) |
| Concord cataphract | cataphract | gunner, marksman, breacher, blade, captain (by helmet) | 150 | rotary cannon (minigun), coil rifle (charge lance), hammer (zeushammer), power sword (plasma sword) with tower shield, plasma gun |

- Points are RimWorld's: janissary and champion 100, cataphract and stellic guard 150.
- All the guns are owner-locked (`biocode.md`), so a dead soldier's gun is only scrap. Blades, hammer, shield and armour are not.
- Raid weights in `Factions.json` are ours: mostly common Concord troopers, some janissaries, a cataphract now and then. Guards of Concord
  parties are city guards.
- The suits are armour any pawn can wear, not people. The heavy ones make the wearer larger (`docs/status/v4wpke.md`).
- Files: `data/defs/Things/ConcordArmor.json`, `ConcordWeapons.json`, `data/defs/PawnKinds/ConcordKinds.json`. Models: `tools/imperial/`.
