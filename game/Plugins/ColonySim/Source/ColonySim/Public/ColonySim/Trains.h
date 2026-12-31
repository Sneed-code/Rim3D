// Trains (docs/design/railway.md "Trains"). Their timetable is worked out from the world map and the clock alone, so a train is
// where it should be on every tile, visited or not, and nothing of it is saved. On a map the railway crosses, TrainSystem says
// where each car is, keeps people off a standing train and lets a moving one strike whoever is on the line.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Railway.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace colony {

class Map;
class Rng;
class ThrowSystem;
class World;
struct GameTime;

// Whose a standing train's solid shapes are in the SolidLayer (one id a train on the map, counted down): no thing of the game.
inline constexpr uint32_t kTrainSolids = 0xFFEEFFFFu;

struct TrainPass {          // a train on or near one tile
    int line = 0;           // index into World::railLines()
    int number = 0;         // which of the line's trains
    bool outward = true;    // away from the city
    bool standing = false;
    float s = 0.0f;         // metres of its middle past the tile's middle (or stop), along the way away from the city
    float speed = 0.0f;     // metres a real second, below 0 towards the city
    bool front = true;      // it has yet to come to the tile's middle or stop
};

// When trains run. Steps are sim steps since the game began.
class COLONY_API RailTimetable {
public:
    RailTimetable() = default;
    RailTimetable(const World& world, const RailRules& rules);
    bool any() const { return !lines_.empty(); }
    int lines() const { return static_cast<int>(lines_.size()); }
    int trainsOf(int line) const { return lines_[static_cast<size_t>(line)].trains; }
    // The trains within `reach` metres of a tile's middle.
    void near(int tile, int64_t step, float reach, std::vector<TrainPass>& out) const;
    // Steps until the next train stands at (or passes) the tile's middle; -1 when none ever does.
    int64_t nextAt(int tile, int64_t step) const;
    // Steps a train takes from one stop to another, from leaving to coming to a stand; -1 when no line has both. For travel.
    int64_t travelSteps(int fromTile, int toTile) const;
    // For the world map: the train is `share` of the way from tileA to tileB.
    struct OnMap {
        int line = 0;
        int tileA = 0;
        int tileB = 0;
        float share = 0.0f;
        bool outward = true;
    };
    void onMap(int64_t step, std::vector<OnMap>& out) const;

private:
    struct Call {
        int tile = 0;
        bool stop = false;
        int64_t arrive = 0;  // steps after leaving the city
        int64_t leave = 0;
    };
    struct Line {
        std::vector<Call> calls;
        int64_t offset = 0;
        int64_t cycle = 0;
        int64_t back = 0;    // the phase at which it leaves the last town again
        int trains = 0;
    };
    struct Place {
        float m = 0.0f;      // metres from the city's stop
        float speed = 0.0f;  // away from the city
        bool outward = true;
        bool standing = false;
    };
    int64_t phase(const Line& line, int number, int64_t step) const;
    float covered(int64_t steps) const;  // metres from a stand in so many steps
    float placeAt(const Line& line, int64_t t, bool* standing) const;
    Place place(const Line& line, int number, int64_t step) const;

    std::vector<Line> lines_;
    float speed_ = 0.0f;  // metres a step
    float accel_ = 0.0f;  // metres a step a step
    float tileM_ = 1000.0f;
    int64_t headway_ = 1;
};

struct TrainCar {
    RailPose pose;       // its middle
    bool head = false;   // a driving car
    bool flipped = false;  // it faces the city
    bool off = false;      // in a tunnel or high on its piers: nobody on the ground meets it
};

struct TrainView {
    int line = 0;
    int number = 0;
    int route = 0;
    bool outward = true;
    bool standing = false;
    float speed = 0.0f;  // metres a real second, never below 0
    float s = 0.0f;      // metres along the route, of its middle
    std::vector<TrainCar> cars;  // from the city's end to the other
};

struct TrainSeat {
    RailPose pose;       // the middle of its cushion's top
    float looks = 1.0f;  // whoever sits there faces along pose.dir, below 0 against it (the armchairs stand in pairs, face to face)
    float side = 1.0f;   // which side of the aisle: metres to the left of pose.dir
    float speed = 0.0f;  // metres a real second along pose.dir, below 0 towards the city
    float s = 0.0f;      // metres along the route
    int route = 0;
    bool standing = false;
};

// A train that stands on a map longer than its timetable says, or stopped where it has no business to: something lay on the
// line, or people are fighting round it (Convoys.h). It is taken out of the timetable's trains until it has gone. Saved.
struct HeldTrain {
    int line = 0;
    int number = 0;
    bool outward = true;
    float s = 0.0f;       // metres along its route, of its middle
    float speed = 0.0f;   // metres a real second, never below 0
    float stopAt = 0.0f;  // where it comes to a stand
    int8_t going = 0;     // 0 it stops, or stands; 1 it goes on; -1 it goes back the way it came
};

// Somebody of the towns' on a seat (SimTrainFolk.cpp): real people, made when a train comes to a stop where the player is.
struct TrainFolk {
    uint32_t craft = 0;
    uint32_t visit = 0;  // Trade.h; those of one group are of one people
    int group = 0;
};

class COLONY_API TrainSystem {
public:
    // tools/citygen/district/carriage_kit.py seat_places: the same numbers there and in Trains.cpp (tools/tests/test_carriage.py).
    static constexpr int kSeatsACar = 20;
    // A train as a rider's `craft` (Riding.h kTrainCraft), the same on every tile.
    static uint32_t craftOf(const TrainView& v) { return 0x40000000u + static_cast<uint32_t>(v.line * 256 + v.number); }
    int seats() const { return std::min(254, rules_.cars * kSeatsACar); }
    // Where seat 1.. of a train is now; false when that train is not on this map, or that car is an open one for goods.
    bool seatAt(uint32_t craft, int seat, TrainSeat& out) const;
    // The two open cars in the middle of every train carry the towns' goods (Convoys.h), nobody sits there.
    static bool goodsCar(const TrainView& v, size_t car) {
        return !v.cars[car].head && (car == v.cars.size() / 2 || car == v.cars.size() / 2 + 1);
    }
    // The standing train whose side is within `reach` metres of a place, and the seat nearest to it; 0 for none.
    uint32_t standingBy(float x, float y, float reach, int& seat) const;

    TrainSystem(Map& map, const World& world, int tile, const RailLayout& layout, const RailRules& rules, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const RailTimetable& timetable() const { return timetable_; }
    const RailRules& rules() const { return rules_; }
    // The trains on the map now, and up to a train's length off it.
    const std::vector<TrainView>& trains() const { return trains_; }
    // A bridge is down or something stands on the line: no trains come.
    bool blocked() const { return blocked_; }
    // ---- Trains kept here (Convoys.h) ----
    // Where a train that comes this way has to stop short of what is on the line, along its route; false when the line is clear.
    bool stopShort(int line, bool outward, float& s) const;
    // The trains the timetable has near this tile, even while something is on the line and none comes.
    void due(std::vector<TrainPass>& out) const;
    // The place nearest to `s` metres along the line's way here where a whole train stands on open ground.
    float openNear(int line, float s) const {
        const int r = routeOf(line);
        return r < 0 ? s : layout_.routes[static_cast<size_t>(r)].openNear(s, rules_.trainM() * 0.5f);
    }
    // Metres along its route of a pass, and of its stop or the tile's middle.
    float along(const TrainPass& pass) const;
    // It brakes to a stand at `stopAt` along its route (or where it is, if that is behind it).
    bool hold(int line, int number, bool outward, float s, float speed, float stopAt);
    // It goes on, or `back` the way it came.
    void letGo(int line, int number, bool back);
    const HeldTrain* heldTrain(int line, int number) const;
    const std::vector<HeldTrain>& held() const { return held_; }
    void restoreHeld(std::vector<HeldTrain> held) { held_ = std::move(held); }
    const TrainView* train(int line, int number) const;

    // Seconds (real, at 1x) until a train comes over this point of the ground; below 0 when none does within `within`.
    float comingTo(float x, float y, float within) const;

    void step(ThrowSystem& thrown, Rng& rng);

    // For saves. The trains follow the timetable, but the ones standing at a platform are on the map (people walk round them)
    // from one step to the next, and whether the line is whole is looked at only now and then.
    struct Saved {
        int64_t lookedAt = -1;  // the step the trains were last put on the map; -1: never
        int64_t checked = -1000;
        bool blocked = false;
        std::vector<int> told;
        std::vector<std::pair<float, float>> blocks;  // by route: the first and the last thing on it
    };
    Saved save() const;
    void restore(const Saved& saved);

private:
    void look(int64_t steps);
    void due(std::vector<TrainPass>& out, int64_t steps) const;
    void lineClear();
    void solids();
    float along(const RailRoute& route, float past, float& pace) const;
    float sideOf(const RailRoute& route, float s, bool outward) const;
    int routeOf(int line) const { return line >= 0 && line < static_cast<int>(routeOfLine_.size()) ? routeOfLine_[static_cast<size_t>(line)] : -1; }
    void show(int line, int number, bool outward, bool standing, float s, float speed);
    void stepHeld();

    Map& map_;
    int tile_ = 0;
    const RailLayout& layout_;
    RailRules rules_;
    const GameTime& time_;
    RailTimetable timetable_;
    std::vector<int> routeOfLine_;
    std::vector<TrainView> trains_;
    std::vector<TrainPass> passes_;
    std::vector<int> stood_;  // the trains whose shapes are on the map
    std::vector<int> told_;   // the trains whose coming was told
    std::vector<Event>* events_ = nullptr;
    std::vector<HeldTrain> held_;
    struct Block {
        float from = 0.0f;  // the first and the last thing on a route
        float to = 0.0f;
    };
    std::vector<Block> blocks_;  // by route; from > to: nothing on it
    bool blocked_ = false;
    int64_t checked_ = -1000;
    int64_t lookedAt_ = -1;
};

}  // namespace colony
