# Wildlife that lives by itself (2026-12-24)

sneed asked for it ("do them all"). On top of `mks6fz-sky`, cloud only, no PR until the line is clear. Never compiled in
Unreal. Design and numbers: [docs/design/wildlife.md](../design/wildlife.md).

Sim: `WildlifeSystem` (heads of each kind on the tiles round the colony), `AnimalRange.cpp` (long walks, unrest, births,
crops, carcasses), `Plants::sprout` (wild plants grow back). Unreal: a table at the top of the Wildlife tab
(`HudTabCountry`). Data: `Rules/WildlifeRules.json`, new keys in `AnimalRules.json`, `PlantRules.regrowHours`,
`race.fisher`, seven letters.

**HOOK FOR FISH (branch 3rk0iu, not in here): `AnimalSystem::setFishing(take)`.** There is no fish count on this branch.
The hook asks for food (nutrition) at the bank cell the animal drinks from; `FishingSystem::take` counts whole fish (0.25 each)
in a water cell. Once both are in one branch, add to the `Sim` constructor, after both systems are made:

```
animals_->setFishing([this](CellPos bank, float wanted) {
    for (int i = 0; i < 25; ++i) {  // the water beside it
        const CellPos c{bank.x + i % 5 - 2, bank.y + i / 5 - 2, 0};
        if (fishing_->densityAt(c) > 0.1f) {  // it leaves the last of them alone
            return 0.25f * static_cast<float>(fishing_->take(c, static_cast<int>(std::ceil(wanted / 0.25f))));
        }
    }
    return 0.0f;
});
```

Only the alligator has `race.fisher`; any other fish-eater needs just that word in its def.

**Watch when merging**
- Save: section "animals" is version 5, new section "wildlife" 1 at the end. New enum values at the end of `EventType`
  (`WildlifeNews`) and `AnimalMode` (`Trek` = 23).
- Joined world (qqbk8o) keeps a map per tile and swaps them: each needs `wildlife_->setOwner` like `OtherMaps.cpp`, and
  `mapDropped(tile)` when a map is thrown away.
- Bare ground no longer stays bare: a test that clears plants and counts on it calls `plants().setSprouting(nullptr)`.
- A predator no longer makes a carcass vanish; it stays until 90 % is eaten.

**To look at on the PC:** the Wildlife tab; new grass coming up on the ground; a herd walking in and out.

Tools: `simrun --wildlife <heads hunted a day> --home --size 256 --days 12`; with `--wild-numbers` only the numbers, years in
a moment.
