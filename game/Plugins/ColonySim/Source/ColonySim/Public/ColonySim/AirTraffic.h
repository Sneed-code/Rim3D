#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace colony {

class AircraftSystem;
class LandingSystem;
class Map;
class Plants;
class StarPortSystem;
class Things;
struct Aircraft;
struct AircraftSpec;
struct AirBody;

// Who sets down where (docs/design/air-traffic.md): the one rule for every craft that stands on the ground, whatever it is and
// whoever flies it. A craft takes the room of its own `aircraft.size`; a place is good when nothing solid, no roof and no other
// craft is in that room, standing there or on its way to it. AircraftSystem asks here for places, LandingSystem for what is taken.

// The room a craft takes on the ground: metres, its nose along `yaw`.
struct CraftBox {
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    float length = 1.0f;
    float width = 1.0f;
};
// Whether two of them come nearer each other than `gap` metres.
COLONY_API bool craftBoxesMeet(const CraftBox& a, const CraftBox& b, float gap);
// Whether a point is in it, or within `margin` metres of its sides.
COLONY_API bool craftBoxHolds(const CraftBox& box, float x, float y, float margin);

enum class AirSpotKind : uint8_t {
    Home,    // where it last took off
    Pad,     // landing pad slabs (StarPorts.h)
    Zone,    // the landing zone the player paints (Landing.h)
    Ground,  // open ground
};

struct AirSpot {
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    int level = 0;
    AirSpotKind kind = AirSpotKind::Ground;
};

// Where a parked craft can roll to.
enum class RollWay : uint8_t { None, Taken, Open };

class COLONY_API AirTraffic {
public:
    AirTraffic(Things& things, Map& map, Plants& plants, const DefDatabase& defs, AircraftSystem& aircraft, LandingSystem& landing, StarPortSystem& ports);

    // Something that is no craft yet and holds a place (the starship being built). Unset: nothing.
    void setTaken(std::function<bool(float x, float y)> taken) { taken_ = std::move(taken); }

    static CraftBox boxOf(const AircraftSpec& s, float x, float y, float yaw);
    // The storey (or floating top) something at height z stands on there.
    int levelAt(float x, float y, float z) const;

    // Nothing hard in it, no roof over it and flat enough. `stood`: for one that stood there before, trees, slope and a flat roof
    // under it don't matter.
    bool open(const CraftBox& box, int level, bool stood = false) const;
    // Another craft stands in it, rolls to it, or is on its way down to it.
    bool occupied(const CraftBox& box, int level, uint32_t self) const;

    // The place for a craft that wants to come down: where it took off, else a pad, else the landing zone; with `ground` also
    // the nearest open ground. Another side's craft and guard robots only go home or to open ground. False when all are taken.
    bool find(const Aircraft& a, const AircraftSpec& s, bool ground, AirSpot& out) const;
    // The first of those alone: where it took off, if nothing was built there and nobody stands on it.
    bool home(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const;
    // Whether the colony has any place made for landing, a pad or a zone.
    bool places() const;
    // The open ground nearest (x, y), itself first.
    bool findGround(const Aircraft& a, const AircraftSpec& s, float x, float y, float reach, AirSpot& out) const;
    // Whether it could come straight down where it is over: open, and nobody there.
    bool freeHere(const Aircraft& a, const AircraftSpec& s) const;
    // Whether the place it was given is still free for it.
    bool holds(const Aircraft& a, const AircraftSpec& s) const;

    // ---- On wheels ----
    bool underRoof(const Aircraft& a, const AircraftSpec& s) const;
    // Straight out along its nose or its tail to where it can take off: the pad on that line, else the first open place.
    RollWay wayOut(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const;
    // A free stand (a building with `aircraftStand`) straight behind the pad it is on, that it fits and can be rolled to.
    bool standFor(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const;

    // ---- Those underneath ----
    // Moves everybody in the box towards its nearest side by `step` metres (its downwash, or a craft being rolled; 0: only
    // counts them); returns how many are still in it.
    int clearPeople(const CraftBox& box, int level, float step);
    // The visitors' and raiders' shuttles going up or down now.
    void shuttlesInAir(std::vector<AirBody>& out) const;
    // Whether one of LandingSystem's may stand on those cells: no flying machine there or on its way.
    bool freeForShuttle(const CellRect& rect) const;

private:
    struct TakenBox {
        CraftBox box;
        int level = 0;
    };
    struct Stand {
        float x = 0.0f;
        float y = 0.0f;
        float yaw = 0.0f;  // where the nose points: out
        int level = 0;
        float length = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
    };
    const std::vector<Stand>& stands() const;
    // Whether a stand lies straight behind (x, y), and how far off.
    bool behind(const Stand& stand, float x, float y, int level, float& far) const;
    bool fits(const Stand& stand, const AircraftSpec& s) const;
    // Whether it can be rolled from one place to the other, straight on, through nothing but doors.
    bool rolls(const CraftBox& from, float toX, float toY, int level) const;
    // `anyone`: also a pad another craft took off from and will come back to.
    bool padSpot(const Aircraft& a, const AircraftSpec& s, bool anyone, AirSpot& out) const;
    // Everything that is taken: where craft stand, roll to and are bound for, and the shuttles.
    void taken(uint32_t self, bool shuttles, std::vector<TakenBox>& out) const;
    bool meetsTaken(const CraftBox& box, int level) const;
    bool zoneSpot(const Aircraft& a, const AircraftSpec& s, AirSpot& out) const;

    Things& things_;
    Map& map_;
    Plants& plants_;
    const DefDatabase& defs_;
    AircraftSystem& aircraft_;
    LandingSystem& landing_;
    StarPortSystem& ports_;
    std::function<bool(float, float)> taken_;
    mutable std::vector<TakenBox> now_;  // taken(), for one question
    mutable std::vector<Stand> stands_;
    mutable uint64_t standsAt_ = ~0ULL;  // Map::buildingChanges they were read at
};

}  // namespace colony
