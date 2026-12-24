#pragma once
// Bug watch for long simrun games (docs/design/colony-scenario.md "Soak watch"): looks at a running sim for things that are
// wrong in any game (pawns stuck or starving beside food, broken numbers, visits that never end), and keeps a copy made by
// saving and loading that plays along with the same commands, so anything a save leaves out shows as a different state hash.
#include "ColonySim/Sim.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace soakwatch {

inline int gAskedEvents = 0;  // events the test player asked for so far

class SoakWatch {
public:
    // `reloadHours`: the copy is made anew from a save this often (0: no copy). `dumpBase`: path start for the files written
    // at the first of each kind of trouble ("" for none).
    SoakWatch(std::shared_ptr<const colony::DefDatabase> defs, int reloadHours, std::string dumpBase);
    ~SoakWatch();
    SoakWatch(const SoakWatch&) = delete;
    SoakWatch& operator=(const SoakWatch&) = delete;

    // The playing-along copy, or null. Whatever is done to the sim outside step() must be done to it too.
    colony::Sim* copy() { return copy_.get(); }
    // Right after every sim.step().
    void afterStep(colony::Sim& sim);
    // JSON lines on stdout: one per kind of trouble, then a line a day.
    void report() const;
    // Save and load troubles only (the rest is for reading).
    int saveTroubles() const { return saveTroubles_; }

private:
    struct Issue {
        int count = 0;
        int64_t firstAt = 0;
        std::string first;
        std::string last;
    };
    struct Pawn {
        uint64_t still = 0;
        int64_t stillSince = 0;
        int64_t downSince = -1;
        int64_t hungrySince = -1;
        int64_t tiredSince = -1;
        int64_t blockedSince = -1;
        int jobsThisHour = 0;
        std::map<int, int> jobKinds;
        std::vector<std::string> hurts;  // its last injuries, newest last
        std::string lastEnd;  // the last job it ended, and how
    };
    struct Day {
        size_t things = 0;
        size_t items = 0;
        size_t animals = 0;
        size_t people = 0;
        size_t saveBytes = 0;
    };
    void issue(const colony::Sim& sim, const std::string& kind, const std::string& detail);
    void runCopy(colony::Sim& sim);
    void events(const colony::Sim& sim);
    void minute(colony::Sim& sim);
    void hour(colony::Sim& sim);
    void daily(const colony::Sim& sim);

    std::shared_ptr<const colony::DefDatabase> defs_;
    int reloadHours_ = 0;
    std::string dumpBase_;
    std::unique_ptr<colony::Sim> copy_;
    std::vector<uint8_t> lastSave_;  // what the last copy was loaded from
    int64_t copyFrom_ = 0;
    int64_t copyFor_ = 0;
    int64_t fineFrom_ = -1;
    int64_t keepAt_ = -1;
    int saveTroubles_ = 0;
    int loads_ = 0;
    std::map<std::string, Issue> issues_;
    std::map<std::string, int> jobFails_;
    std::map<colony::Entity, Pawn> pawns_;
    std::map<colony::Entity, int64_t> sites_;
    std::map<uint32_t, bool> visitSaid_;
    std::map<uint32_t, bool> squadSaid_;
    int64_t fireSince_ = -1;
    int64_t alarmSince_ = -1;
    void overlap(const colony::Sim& sim);
    int askedWere_ = 0;
    int askedLeft_ = 0;
    void where(const colony::Sim& sim);  // SOAK_CALM: events that come on top of one another
    bool calm_ = false;
    std::string busyWas_;     // why nothing new should come, after the step before; empty: nothing under way
    uint32_t eventsWere_ = 0;
    uint32_t squadsWere_ = 0; // the highest raid id so far
    std::vector<Day> days_;
};

}  // namespace soakwatch
