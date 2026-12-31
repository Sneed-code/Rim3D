#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class DepartmentSystem;
class JobSystem;
class Things;
struct Colonist;
struct GameTime;
struct Job;
struct WorkSettings;

// Job titles (sneed 2026-12-24, docs/design/job-titles.md): "farmer", "builder", "miner" next to a person's name, from the work
// they really do most, with their work priorities deciding while there is little to go by. Only for the eye: nothing in the
// sim depends on it, so it is not in the state hash.

// On each of the colony's own people (saved with them, so it goes along when they travel).
struct WorkRecord {
    std::vector<std::pair<std::string, float>> done;  // WorkTypes defName, game minutes spent on it; old work fades. In defName order
    std::string title;                                // the WorkTypes defName the title comes from, or empty
};

// The numbers in the JobTitleRules def (with these values when it is missing).
struct JobTitleNumbers {
    double halfLifeDays = 3.0;  // work done this long ago counts half
    int checkMinutes = 10;      // game minutes between two looks at the title
    float changeBy = 1.25f;     // another job must weigh this many times the present one before the title changes
    std::array<float, 4> startMinutes{480.0f, 240.0f, 120.0f, 60.0f};  // by priority 1 to 4: what set work counts for before any is done
    std::array<float, 4> weight{1.5f, 1.15f, 1.0f, 0.9f};              // by priority 1 to 4: what a minute of it counts for
    float perLevel = 12.0f;         // start minutes per skill level, so equal priorities go by what they are good at
    float perPassion = 36.0f;       // and per flame of passion
    float fillWeight = 0.6f;        // what `fill` work counts for unless it is set first: everybody carries and sweeps in between
    std::vector<std::string> fill;  // WorkTypes
};

class COLONY_API JobTitles {
public:
    JobTitles(Things& things, const JobSystem& jobs, const DepartmentSystem& departments, const DefDatabase& defs, const GameTime& time);

    const JobTitleNumbers& numbers() const { return numbers_; }
    // The title to show in the middle of a line ("farmer"), or empty: not one of the colony's people, or no work they do has one.
    std::string titleOf(Entity pawn) const;
    // Game minutes spent on a kind of work (WorkTypes defName), old work faded.
    float minutesOn(Entity pawn, const std::string& workType) const;

    // Once a calendar step: counts each game minute what people work on and looks at the titles now and then.
    void step();

private:
    struct Kind {
        std::string workType;
        std::string title;
        std::string skill;  // the first of its relevant skills, or empty
        bool fill = false;
    };
    // Index in kinds_ (as in JobSystem::workTypes()) of the work a job is, or -1.
    int kindOf(const Job& job) const;
    // What a kind of work weighs for somebody; 0 for work they don't do.
    float weigh(const WorkRecord& record, const Colonist& person, const WorkSettings& work, size_t kind) const;
    void look(WorkRecord& record, const Colonist& person, const WorkSettings& work) const;

    Things& things_;
    const JobSystem& jobs_;
    const DepartmentSystem& departments_;
    const DefDatabase& defs_;
    const GameTime& time_;
    JobTitleNumbers numbers_;
    std::vector<Kind> kinds_;
};

}  // namespace colony
