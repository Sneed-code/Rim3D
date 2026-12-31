#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AircraftSystem;
class FishingSystem;
class Map;
class RidingSystem;
class StateHasher;
class Things;
struct Aircraft;
struct AircraftSpec;
struct GameTime;

// What the colony's boats are used for (docs/design/boats.md). The hull itself, how it floats, moves and sinks, is an Aircraft
// (AircraftBoats.cpp); this is its hold, its berth, its orders, and the trips a crew makes with nobody of the player's at the
// helm: out to the fishing ground, fish until the hold is full or the day is done, home, and the catch ashore.

enum class BoatTask : uint8_t {
    None,      // moored, or somebody steers it by hand
    ToGround,  // on the way to where the fish are
    Fishing,
    Home,      // back to the berth; unloads there and the crew goes ashore
    SailTo,    // where the player sent it; it stays there
    Leave,     // to the open edge of the map (a sea voyage: ShuttleTrips.cpp)
    ComeIn     // in from the edge to a landing; as Home after that
};
COLONY_API const char* boatTaskName(BoatTask task);

using BoatGoods = std::vector<std::pair<DefId, int>>;

struct BoatState {
    uint32_t craft = 0;
    BoatGoods hold;
    BoatGoods wanted;           // still to be carried aboard
    bool work = true;           // the colony's fishers may take it out
    bool unloading = false;     // the hold goes ashore, a stack at a time
    BoatTask task = BoatTask::None;
    float homeX = 0.0f;         // the berth: where it last lay when a trip began
    float homeY = 0.0f;
    float homeYaw = 0.0f;
    float goalX = 0.0f;
    float goalY = 0.0f;
    std::vector<CellPos> route;
    uint32_t next = 0;
    double due = 0.0;           // part of the next fish
    int still = 0;              // steps it has got nowhere with the throttle open
    int backing = 0;            // steps left of backing off
    int tries = 0;
    int64_t since = 0;          // the step the task began
};

struct BoatSaved {
    uint32_t craft = 0;
    std::vector<std::pair<std::string, int>> hold;
    std::vector<std::pair<std::string, int>> wanted;
    BoatState state;            // its hold and wanted left empty
};

class COLONY_API BoatSystem {
public:
    struct Links {
        std::function<double(Entity pawn)> speed;         // how fast it fishes
        std::function<double(Entity pawn)> yield;         // and how much it lands
        std::function<void(Entity pawn, double xp)> learn;
        std::function<bool(Entity pawn)> wantsHome;       // hungry, tired, drafted off, hurt
        std::function<void(DefId item, int count, CellPos cell)> drop;  // ashore, near a cell
        std::function<bool()> danger;                     // enemies about
    };

    BoatSystem(const Map& map, Things& things, AircraftSystem& aircraft, RidingSystem& riding, FishingSystem& fishing, const DefDatabase& defs,
               const GameTime& time);
    void setLinks(Links links) { links_ = std::move(links); }

    const std::vector<BoatState>& all() const { return boats_; }
    const BoatState* find(uint32_t craft) const;

    // ---- The hold
    double holdKg(const BoatState& b) const;
    int roomFor(uint32_t craft, DefId item) const;   // how many more of an item it takes
    int load(uint32_t craft, DefId item, int count);  // returns what went in
    bool want(uint32_t craft, DefId item, int count, std::string& error);  // 0: no more of it
    int wantedOf(uint32_t craft, DefId item) const;
    void setHold(uint32_t craft, BoatGoods goods);
    BoatGoods emptyHold(uint32_t craft);
    // Plain goods that stack and carry no quality of their own.
    bool canStow(DefId item) const;
    bool unload(uint32_t craft, std::string& error);

    // ---- Orders
    bool setWork(uint32_t craft, bool on);
    bool sailTo(uint32_t craft, float x, float y, std::string& error);
    bool stop(uint32_t craft);
    // The nearest place on the map's edge where the sea (or a river wide enough) goes on, and a way there.
    bool leave(uint32_t craft, std::string& error);
    // In from an edge to a landing near (x, y).
    bool comeIn(uint32_t craft, std::string& error);
    // Where on the map's edge a boat of this kind can come in, nearest the way (wayX, wayY) points; false if nowhere.
    bool openEdge(const AircraftSpec& s, float wayX, float wayY, float& x, float& y, float& yaw) const;

    // ---- Fishing trips
    // Whether a boat is fit to go out fishing now, and there is somewhere to go.
    bool wantsCrew(uint32_t craft) const;
    bool startTrip(uint32_t craft);
    // Lines or net out where it lies, whoever is at the helm; the player's boat stops fishing as soon as it is steered.
    bool fishHere(uint32_t craft, std::string& error);

    // Every step, before the boats move.
    void step();

    // A way over the water for a hull this wide and deep, in cells; empty if there is none.
    std::vector<CellPos> findWay(const AircraftSpec& s, float x0, float y0, float x1, float y1) const;

    std::vector<BoatSaved> saved() const;
    bool restore(const std::vector<BoatSaved>& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    BoatState* get(uint32_t craft);
    void keepUp();
    void begin(BoatState& b, BoatTask task);
    bool setCourse(BoatState& b, const Aircraft& a, const AircraftSpec& s, float x, float y);
    bool follow(BoatState& b, const Aircraft& a, const AircraftSpec& s);  // true once there
    void hold(const Aircraft& a);
    void fish(BoatState& b, const Aircraft& a, const AircraftSpec& s);
    void arrive(BoatState& b, const Aircraft& a);
    void goHome(BoatState& b, const Aircraft& a, const AircraftSpec& s);
    void putAshore(BoatState& b, const Aircraft& a);
    bool pickGround(const Aircraft& a, const AircraftSpec& s, float& x, float& y) const;
    bool floats(const AircraftSpec& s, int x, int y) const;
    std::vector<Entity> crewOf(uint32_t craft) const;

    const Map& map_;
    Things& things_;
    AircraftSystem& aircraft_;
    RidingSystem& riding_;
    FishingSystem& fishing_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Links links_;
    std::vector<BoatState> boats_;  // in craft order
};

}  // namespace colony
