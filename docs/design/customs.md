# What each faction believes, and how it shows

sneed, 2026-12-23: beliefs and culture for every faction, as data, with small effects you can see. One `Customs` def per
`Factions` def of the same name, in `data/defs/Customs/Customs.json` (16 of them). The rules are `Customs.h`; nothing in them is
about one faction.

| Field | What it does in the game |
|---|---|
| `creed` | one line, always shown in the Factions window |
| `habits` | two or three odd facts, shown when Customs is opened there |
| `tastes` | what a gift is worth to them: `factor` times its market value. Below 0 it is an insult and costs reputation. `say` comes back in the letter |
| `brings` | goods their caravans carry on top of the trader's own |
| `minds` | what a guest notices on a look round (slaves, prisoners, machines, bodies, filth, crops, certain things): a letter with `say`, and `rep` |
| `dress` | clothes their guests and fighters wear on top of their kind's own, by chance, from each person's own seed |
| `dead` | what they want done with a guest of theirs who dies here: `Grave`, `Fire` or `Leave`; `alone`: not with others; `things`: only these burial places. Done right it earns `rep`; left lying, it costs |
| `holidays` | a day of the year (0 to 59), what happens that day, a `giftFactor`, how likely they raid that day, holiday clothes |

- A holiday is told by letter on its morning, for factions the colony has met. The colony's own days are 0, 22 and 44
  (`festivals.md`); no faction shares them.
- Nothing here takes a number from the game's shared random rolls, so an old save plays on as it would have.
- The gift window lists what they like and what insults them, and the reputation it foretells counts taste and holiday.
- Saved: what guests have already said, dead guests waiting for burial, which visits had their look round (section `customs`).

**Writing.** Short, concrete, a trade or an object in every line, a little funny if it can be. No prophecy and no fog. The word list to
keep away from is in [naming.md](naming.md).

A new faction needs a `Customs` def only if it should have beliefs; without one it behaves as before. Tests: `Tests/CustomsTests.cpp`.
