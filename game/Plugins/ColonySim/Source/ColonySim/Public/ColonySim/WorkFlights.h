#pragma once

#include "ColonySim/Aircraft.h"
#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/WayOver.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace colony {

class HealthSystem;
class JobSystem;
class Map;
class StateHasher;
class Things;
struct GameTime;
struct Snapshot;

// Colonists take a free craft up to the floating tops for work, share it, and bring it back (sneed 2026-12-23,
// docs/design/sky-rocks.md "By craft"): the skyrider alone, the shuttle with whoever else has work up there. Which machines
// they may take is the player's (`Aircraft::workUse`).

// On a colonist who is going by craft: on its way to it, or aboard. Every field is saved.
struct CraftFare {
    static constexpr uint8_t kNoSeat = 255;
    uint32_t craft = 0;
    uint8_t seat = kNoSeat;  // 0 the controls, 1 on the seats behind; kNoSeat: still walking there
    CellPos to;              // where it wants to get
    int64_t since = 0;       // the step it set out
    int64_t job = 0;         // the job it goes for (Job::startedAt)
    float lift = 0.0f;       // metres it is held over the ground of the map under it, aboard
};

// On a colonist on a floating top with no way down. It stays there and goes on living; nobody jumps.
struct Stranded {
    int64_t since = 0;
    bool told = false;
};

enum class WorkFlightStage : uint8_t { Boarding, Flying, Landing };

struct WorkFlight {
    uint32_t craft = 0;
    WorkFlightStage stage = WorkFlightStage::Boarding;
    int64_t since = 0;      // the step the stage began
    CellPos pad;            // where it sets down
    float yaw = 0.0f;
    bool up = true;         // to a top; false: home
    int next = 0;           // of `way`
    std::vector<std::array<float, 3>> way;  // metres
};

// Where a craft stood on the ground before it went up: it is brought back there.
struct CraftBase {
    uint32_t craft = 0;
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
};

// A place on a top where a machine up to `radius` metres round has room to set down.
struct CraftPad {
    CellPos cell;
    int radius = 0;
};

struct WorkFlightsSaved {
    std::vector<WorkFlight> flights;
    std::vector<CraftPad> pads;   // looked for again from time to time
    int64_t padsAt = -1;
    std::vector<CraftBase> bases;
    Entity fetcher = kNoEntity;   // flies up for...
    Entity fetched = kNoEntity;   // ...this one
};

class AirTraffic;

class COLONY_API WorkFlights : public WayOver {
public:
    WorkFlights(Things& things, Map& map, AircraftSystem& aircraft, HealthSystem& health, JobSystem& jobs, const GameTime& time);
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setTraffic(const AirTraffic* traffic) { traffic_ = traffic; }
    // Puts a pawn on its feet beside (x, y), at the height it is let out.
    void setPutDown(std::function<void(Entity, float x, float y, float z)> putDown) { putDown_ = std::move(putDown); }

    // ---- WayOver ----
    bool has(Entity pawn) override;
    bool reaches(Entity pawn, CellPos from, CellPos to) override;
    bool setOut(Entity pawn, CellPos to, CellPos& walk) override;
    bool travel(Entity pawn) override;
    bool busy(Entity pawn) const override;
    void comeDown(Entity pawn) override;

    // A call for a colonist (JobSystem::setCalls): the craft it came with is about to leave the top, or it was picked to fly
    // up for somebody who can't get down.
    bool called(Entity pawn, CellPos& to);

    // Each step, before the aircraft move.
    void step();
    // After they have moved: those aboard are where their seat is.
    void sync();

    // Whether colonists may take the machine at all, and now (parked, whole, free, allowed for work).
    bool suits(const Aircraft& a) const;
    bool free(const Aircraft& a) const;
    // An open spot near `near` big enough for the machine, from which `near` can be walked to.
    bool padNear(const Aircraft& a, CellPos near, CellPos& pad);
    int places(const Aircraft& a) const;  // seats in all
    int levelOf(const Aircraft& a) const;
    const std::vector<WorkFlight>& flights() const { return saved_.flights; }
    uint64_t flown() const { return flown_; }  // landings (tests)

    void writeView(Snapshot& out) const;
    const WorkFlightsSaved& saved() const { return saved_; }
    void restore(const WorkFlightsSaved& saved) { saved_ = saved; }
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

private:
    int64_t now() const;
    WorkFlight* flightOf(uint32_t craft);
    const WorkFlight* flightOf(uint32_t craft) const;
    bool boardCell(const Aircraft& a, CellPos from, CellPos& out) const;
    int aboard(uint32_t craft) const;
    bool usable(const Aircraft& a, CellPos at, CellPos to);
    const Aircraft* pick(Entity pawn, CellPos from, CellPos to);
    int radiusOf(const Aircraft& a) const;
    // `stood`: it stood there before, so only what has been put there since is in its way.
    bool padFits(CellPos c, int radius, uint32_t self, bool stood = false) const;
    void lookForPads();
    bool startFlight(const Aircraft& a, CellPos to);
    bool planWay(const Aircraft& a, WorkFlight& f) const;
    bool columnClear(float x, float y, float z, float radius) const;
    bool sideWay(float x, float y, float z, float radius, float& outX, float& outY) const;
    void finish(WorkFlight& f, const Aircraft* a);
    void lookAfterStranded();
    void sendForStranded(const std::vector<Entity>& waiting);
    void bringEmptyHome();
    std::vector<Entity> people(int level) const;

    Things& things_;
    Map& map_;
    AircraftSystem& aircraft_;
    HealthSystem& health_;
    JobSystem& jobs_;
    const GameTime& time_;
    const AirTraffic* traffic_ = nullptr;
    std::vector<Event>* events_ = nullptr;
    std::function<void(Entity, float, float, float)> putDown_;
    WorkFlightsSaved saved_;
    // What `padNear` answered this step, by the machine's radius, the walking group and the 16 m block asked about.
    std::map<std::tuple<int, uint32_t, int, int, int>, CellPos> asked_;
    int64_t askedAt_ = -1;
    uint64_t flown_ = 0;
};

}  // namespace colony
