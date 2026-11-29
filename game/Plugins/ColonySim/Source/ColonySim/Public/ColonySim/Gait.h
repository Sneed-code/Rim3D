#pragma once

#include "ColonySim/Api.h"

#include <cstdint>

namespace colony {

class DefDatabase;

// Walk, run and sprint (sneed 2026-11-29, docs/design/gait.md). Every person moves in one of three gaits, each with its
// own speed (a share of the pawn's normal pace, RimWorld's MoveSpeed) and its own leg animations in Unreal. The player
// picks theirs with keys (the ` key walks or runs, Left Shift sprints); AI pawns get theirs from what they are doing.
// Sprinting drains stamina, and after a sprint the stamina doesn't come back for a share of the time spent sprinting
// (catching a breath).
enum class Gait : uint8_t {
    Walk = 0,
    Run = 1,
    Sprint = 2,
};
inline constexpr uint8_t kGaitCount = 3;

// The numbers (Rules/GaitRules). sneed's: walking 40% of the old pace, running 140%, sprinting 210%, 10 stamina a second
// while sprinting, and no stamina back for 33% of the sprint's time after it.
struct GaitRules {
    float walkFactor = 0.4f;
    float runFactor = 1.4f;
    float sprintFactor = 2.1f;
    // AI pawns: their everyday pace (work, hauling, going to bed) stays RimWorld's (so the colony's work speed is
    // RimWorld's); in a fight they run and sprint like the player.
    float aiEverydayFactor = 1.0f;
    float sprintStaminaPerSecond = 10.0f;
    float breatherShare = 0.33f;
    // A pawn that ran its stamina out sprinting can't sprint again until its bar is back to this share (AI pawns; the
    // player's sprint key just turns off).
    float windedRecoverShare = 0.5f;
    // Moving slower than this (metres per real second) doesn't count as sprinting (no drain standing still with the
    // sprint on).
    float sprintMinSpeed = 1.0f;
    // A sprint stopped this long or less (a skid, a bump, a vault) goes on counting as the same sprint (steps).
    int sprintPauseSteps = 10;
    // Below this pace (metres per real second) an AI pawn's legs walk instead of run.
    float aiWalkBelow = 2.6f;

    float factor(Gait gait) const {
        return gait == Gait::Walk ? walkFactor : (gait == Gait::Sprint ? sprintFactor : runFactor);
    }
};

COLONY_API GaitRules gaitRulesFrom(const DefDatabase& defs);
COLONY_API const char* gaitName(Gait gait);

// A person's gait clock. Absent: running (the player) or the gait its doing gives it (AI), no sprint under way, no
// breather. Saved (section "gait").
struct GaitState {
    Gait chosen = Gait::Run;     // the player's pick (SetGaitCommand); unused for AI pawns
    bool winded = false;         // ran out of stamina sprinting: no sprint until windedRecoverShare
    int32_t sprintSteps = 0;     // steps of the sprint under way
    int32_t pauseSteps = 0;      // steps it has been stopped (up to GaitRules sprintPauseSteps it is the same sprint)
    int64_t breathUntil = 0;     // no stamina comes back before this step
};

}  // namespace colony
