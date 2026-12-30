#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Sites.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class AnimalSystem;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class LootSystem;
class Map;
class MonsterSystem;
class Rng;
class StateHasher;
class Things;
struct GameTime;

// Who lives in the great insect lair (docs/design/insect-lair.md). The lair's shape is Map::lair(); this fills it when
// somebody first comes near, lets its insects guard their chambers, hatches more while the queen lives, and ends it with her.
struct LairState {
    bool found = false;    // somebody has been near the hole
    bool entered = false;  // one of the colony's has gone down
    bool filled = false;   // its mounds and insects have been made
    bool cleared = false;  // the queen is dead
    Entity queen = kNoEntity;
    float points = 0.0f;   // what its insects were worth when they were made
    int garrison = 0;      // how many there were: the queen's brood makes it up to that again
    int64_t nextHatch = 0;
    int64_t nextCall = 0;  // the queen doesn't call again before
    std::vector<Entity> brood;  // its living insects without the queen, by entity
    friend bool operator==(const LairState&, const LairState&) = default;
};

class COLONY_API LairSystem {
public:
    LairSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, AnimalSystem& animals, MonsterSystem& monsters,
               LootSystem& loot, const DefDatabase& defs, const GameTime& time, Rng& rng);

    static constexpr const char* kKey = "lair.home";  // its key for the quests, like a site's

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // What the lair's insects should be worth (the quests' difficulty); asked once, when somebody first comes near. None: LairRules.
    void setPoints(std::function<float()> points) { points_ = std::move(points); }

    bool there() const;  // this map has a lair
    const LairRules& rules() const { return rules_; }
    const LairState& state() const { return state_; }
    // As a place to explore, for the quests, the map marker and the quest list. `cleared`: the queen is dead.
    SiteStatus status() const;
    int nestsLeft() const;
    int nestsAtStart() const;
    // One of the lair's own, the queen included: MonsterSystem leaves them alone.
    bool owns(Entity insect) const;
    Entity queen() const { return state_.queen; }
    // How far an insect of this kind reaches from its middle, metres: its legs, not only its body.
    float reachOf(DefId kind) const;

    // Makes its insects now (a dev tool and test hook; else when somebody comes within `wakeM` of the hole).
    void fill();

    void step(const std::vector<Event>& events, size_t from);

    bool restore(LairState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct Person {
        Entity pawn = kNoEntity;
        float x = 0.0f, y = 0.0f;
        int level = 0;
        float toHole = 0.0f;
    };
    std::vector<Person> people() const;
    bool up(Entity e) const;  // spawned, alive and on its feet
    Entity hatch(DefId kind, const LairRoom& room);
    void guard(const std::vector<Person>& people);
    void callNest(const std::vector<Person>& people, Entity target);
    void hatchStep(const std::vector<Person>& people);
    void goHome(Entity e, const std::vector<Entity>& mounds);
    void say(const std::string& text, int kind);
    void tell(EventType type);

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    AnimalSystem& animals_;
    MonsterSystem& monsters_;
    LootSystem& loot_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    LairRules rules_;
    std::vector<DefId> guards_, tenders_, sleepers_;
    DefId queenDef_, record_;
    std::function<float()> points_;
    std::vector<Event>* events_ = nullptr;
    LairState state_;
};

}  // namespace colony
