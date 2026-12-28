#pragma once

#include "ColonySim/Sim.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace colony {

class DefDatabase;

// One connected world (sneed 2026-12-23, docs/design/joined-world.md): the tiles are only a grid laid over one land.
// Every other tile is still a sim of its own (OtherMaps.h); this puts them all in one frame, cuts their ground out of the
// land the colony's horizon already draws, makes them ahead on a worker thread as somebody walks up, hands a pawn from
// one to the next where they meet, and puts those nobody is near to sleep.

// The numbers (JoinedWorldRules in data/defs/Rules, all ours; the tile's width from WorldTravelRules `tileMetres`).
struct JoinedWorldRules {
    int tileMetres = 1000;     // from one tile's middle to the next one's (never less than the colony's map is wide)
    int mapSize = 1000;        // cells a side of the full detail in each tile; smaller leaves plain land between them
    float prepareM = 250.0f;   // a tile's map starts to be made when somebody is this near it
    float prepareSeconds = 8;  // and this much sooner still for a mover, by its speed
    float joinM = 100.0f;      // and is there, whatever it takes, when they are this near
    float sleepM = 300.0f;     // nobody nearer than this: it goes to sleep
    // An empty tile (no town, ruin or quest place) is made for whoever will walk it, not for a farm hand at the fence: so near
    // for those not in the player's hand, and not at all for anybody faster than this, who only passes over the land.
    float workerJoinM = 15.0f;
    float workerPrepareM = 60.0f;
    float lightSpeed = 15.0f;  // metres a second
    // Thalassa is a harbour: the land over the sea is pressed down to this share of its height there, all of it back this far out.
    float cityLowShare = 0.12f;
    float cityLowReach = 1600.0f;
    float crossM = 2.0f;       // a pawn goes over once it is this far inside the other map, so nobody flickers on the line
    // Enemies in a fight with somebody who goes over a tile's edge come after them.
    float chaseM = 60.0f;      // from this near
    int chaseMost = 12;        // at a time
    int chaseSeconds = 900;    // game seconds without seeing anybody before they go back
    int catchUpDays = 15;      // at most this much growing is made up for after a sleep
    static JoinedWorldRules read(const DefDatabase& defs);
};

// A tile's map being made, or woken, on a worker thread.
struct JoinedPending {
    int tile = -1;
    bool fresh = true;          // made new; false: woken from its save
    int64_t madeAt = 0;
    int64_t grownFrom = 0;      // woken: slept from here,
    int64_t grownTo = 0;        // and grown up to here so far
    std::unique_ptr<Sim> sim;
    std::string error;
    double workMs = 0.0;
    std::atomic<bool> done{false};
    std::thread thread;
    ~JoinedPending() {
        if (thread.joinable()) {
            thread.join();
        }
    }
};

// A tile's map being packed into its save on a worker thread.
struct JoinedPacking {
    SleepingMap map;
    std::unique_ptr<Sim> sim;
    std::thread thread;
    ~JoinedPacking() {
        if (thread.joinable()) {
            thread.join();
        }
    }
};

}  // namespace colony
