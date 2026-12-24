#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Sim;

// The colony at a glance (docs/design/departments.md): what is short, who is idle and what is stuck, with what to do about it.
// Made when asked for (the Colony screen asks about once a second); nothing in the sim depends on it and it isn't saved.

struct DepartmentReport {
    uint32_t id = 0;
    int people = 0;
    int target = 0;  // 0: nobody joins by rule
    int working = 0;  // now
    int off = 0;
    int idle = 0;
    int unable = 0;
    float idleShare = 0.0f;  // of the time they could have worked, over the last 24 hours
    int waiting = 0;         // free jobs of the department's own work, now
    int span = 0;            // people the head can look after
};

struct ColonyIssue {
    enum class Kind : uint8_t { Short, Idle, Stuck };
    Kind kind = Kind::Short;
    int weight = 1;  // 3: people suffer, 2: work stands still, 1: could be better
    std::string text;
    std::string advice;
    bool hasPlace = false;
    CellPos place;
    // One press that helps, when there is one: `fixLabel` on the button, `fix` the order it gives.
    std::string fixLabel;
    DepartmentCommand fix;
};

struct ColonyReport {
    int people = 0;
    int working = 0;
    int idle = 0;
    int off = 0;
    int unable = 0;
    int noDepartment = 0;     // people in none (the player's own colonist not counted)
    float foodDays = 0.0f;    // how long what people can eat lasts
    std::vector<DepartmentReport> departments;  // as DepartmentSystem::departments()
    std::vector<ColonyIssue> issues;            // the worst first
};

COLONY_API ColonyReport colonyReport(Sim& sim);

}  // namespace colony
