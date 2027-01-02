// The big city's breaking on its map (docs/design/city-breaking.md): what district::Breaking says, with everything on the map that hangs on it. Shots,
// blows, blasts and wind come in through CombatSystem's city hooks; what falls blocks the way, hurts who stands under it, and is run from. Saved
// as a short list of marks; mends by itself when nobody of the player's is there to see it.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/CityBreak.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

class DefDatabase;
class HealthSystem;
class Rng;
class StateHasher;
class Things;
struct Event;
struct GrenadeDanger;
struct RoofNumbers;

// What a spell presses on the game's own walls with (CycloneSystem::bears), as CityDamage::press counts it: the city's pieces are reckoned so much
// stronger than the same stuff in a wall of the game (glass 3000 in data/city/breaking.json, 1050 in CycloneRules).
constexpr float kCityPerWall = 2.9f;

class COLONY_API CityDamage {
public:
    CityDamage(Map& map, Things& things, HealthSystem& health, const DefDatabase& defs, std::shared_ptr<district::Breaking> breaking, float originX, float originY);

    // The exact shape of the city stands in for the blocked cell: a shot goes by a corner, and through a hole.
    bool breakable(CellPos c) const;
    // The first of it on the way, 0 to 1. Map metres, z above sea level, as everything here.
    bool ray(float ax, float ay, float az, float bx, float by, float bz, float& t) const;
    // `amount` in hit points of a building; without a way (0, 0, 0) whatever is nearest. What it took.
    int hit(float x, float y, float z, float dx, float dy, float dz, float amount);
    void blast(float x, float y, float z, float radius, float walls, float things, float edge);
    int press(float x, float y, float radius, float pascals, float dirX, float dirY, float low, float high, int most);

    void step(uint64_t steps, int64_t seconds, const RoofNumbers& numbers, Rng& rng);
    // Whoever stands where part of a house is coming down runs (FighterSystem::setWarnings).
    void dangers(std::vector<GrenadeDanger>& out) const;
    // Off screen: what is older than its kind takes is as new.
    void mend(int64_t seconds);

    std::vector<district::BreakMark> marks() const { return breaking_->marks(); }
    void restore(const std::vector<district::BreakMark>& marks, int64_t seconds);

    void hashState(StateHasher& h) const;

    const district::Breaking& breaking() const { return *breaking_; }
    float originX() const { return originX_; }
    float originY() const { return originY_; }
    float originZ() const { return originZ_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }

private:
    struct Fall {
        float x = 0.0f, y = 0.0f, hx = 0.0f, hy = 0.0f, yaw = 0.0f;
        uint64_t since = 0;
        uint64_t due = 0;
    };
    struct Undo {  // what to put back when it mends
        std::vector<SolidPlate> plates;
        std::vector<std::pair<CellPos, std::pair<Passage, uint8_t>>> cells;
    };

    void ground(const RoofNumbers* numbers, Rng* rng);
    void gone(const district::BreakGround& g);
    void landed(const district::BreakGround& g, const RoofNumbers* numbers, Rng* rng);
    void tell(const std::string& what, float x, float y, float z, float amount, int count = 0);
    void setCell(CellPos c, Passage passage, uint8_t dm);

    Map& map_;
    Things& things_;
    HealthSystem& health_;
    std::shared_ptr<district::Breaking> breaking_;
    float originX_ = 0.0f;
    float originY_ = 0.0f;
    float originZ_ = 0.0f;
    DefId crush_;
    std::vector<Event>* events_ = nullptr;
    std::vector<Fall> falls_;
    Undo undo_;
    mutable std::unordered_map<int, bool> cells_;  // breakable(), once asked
    uint64_t steps_ = 0;
    std::size_t told_ = 0;                         // of the ops, as events
};

}  // namespace colony
