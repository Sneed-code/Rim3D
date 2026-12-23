#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class AnimalSystem;
class CombatSystem;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class MoundSystem;
class RaidSystem;
class Rng;
class Things;
struct GameTime;

class Def;

// The gun an enemy machine comes with: `race.weapon`, or one of `race.weapons` where the kind has more than one (RimWorld's three
// centipedes are one machine with three guns). Picked by the machine itself, so it takes no roll from anybody's Rng.
COLONY_API std::string machineWeapon(const Def& def, Entity machine);

// Mechanoids (the Remnant) and chitinid hives (task T3 part, docs/design/monsters.md).
//
// Two incidents the narrator or a dev command can call:
//  - `infest`: brood mounds (`Hive`) grow in a roofed place near the colony and their insects (brood
//    scarabs, delvers, stalkers) come out hunting. The mounds then make jelly, breed insects, and spread.
//  - `remnantCluster`: mechanoids walk in at a map edge, bought with points by `race.combatPower`, and
//    fight with the fighter AI until they are destroyed (they do not rout).
//
// The system keeps no state of its own and so adds nothing to the save: a mound's jelly, brood and
// spread are due at times worked out from its entity id and the clock, and an insect is an animal that
// is enraged again whenever a colonist is near.
class COLONY_API MonsterSystem {
public:
    MonsterSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FighterSystem& fighters,
                  RaidSystem& raids, AnimalSystem& animals, const DefDatabase& defs, const GameTime& time, Rng& rng);
    ~MonsterSystem();
    MonsterSystem(const MonsterSystem&) = delete;
    MonsterSystem& operator=(const MonsterSystem&) = delete;

    // `points` 0: what the colony is worth now (the raid rule). False, with a reason, when it can't be done.
    // `underMountain` (the narrator's incident): only under a thick rock roof (RimWorld's overhead mountain), as
    // RimWorld's infestations; otherwise (the dev command) any roof, or open ground if nowhere is roofed.
    bool infest(float points, std::string& error, bool underMountain = false);
    bool remnantCluster(float points, int edge, std::string& error);
    // A single mound at `cell`, with hive props scattered round it or without.
    Entity spawnHive(CellPos cell, bool props = true);

    // Once a game second, with the events of the step (a destroyed mound leaves jelly behind).
    void step(const std::vector<Event>& events, size_t from);

    size_t hiveCount() const;
    bool isHive(DefId def) const;
    bool isInsect(DefId def) const;
    std::vector<Entity> hives() const;  // the mounds, by entity
    // Insects worth `points` dig their way up round `cell` and go for whoever is near; no mound comes with them. How many did.
    int emerge(CellPos cell, float points, int most);
    float threatPoints() const;  // what the colony is worth now (the raid rule)
    // Which nests are angry (they follow further from home). None: none is.
    void setNests(const MoundSystem* nests);
    // The great lair's own insects (LairLife.h), which it leads itself; its mounds make jelly here, but no brood and no new mounds.
    void setLed(std::function<bool(Entity)> led);

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace colony
