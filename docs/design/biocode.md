# Owner-locked weapons (biocoding)

sneed 2026-12-22: the Concord's guns are biocoded, only their owner can use them. RimWorld has the same rule for the
gear of the Empire's soldiers.

- A weapon def with `"biocoded": true` has no owner when it is made. The first pawn that takes it in hand (or slings it)
  becomes the owner, for good: the `Biocode` component on the item (`ColonySim/Combat.h`).
- Nobody else can equip it, sling it or hold it in the off hand (`CombatSystem::biocodeAllows`), and colonists looking
  for a better weapon walk past it. Anyone can still carry it in a bag, haul it, store it or smelt it.
- When the owner's body is gone the weapon stays locked for good.
- Its market value is 0 in the item window, as RimWorld's bonded weapons ("no value, both for trade and for raid
  points"). **Not done:** the trade window and raid wealth price items by def, so they don't know about the lock yet.
- The item window says who it is locked to. Saves have a "biocode" section; the lock is in the state hash only when
  there is one, so older replays are unchanged.

Weapons: `data/defs/Things/ConcordWeapons.json`. The carbine has the charge rifle's numbers and the rotary cannon the
minigun's; armour and swords are not locked. Tests: `Tests/BiocodeTests.cpp`.
