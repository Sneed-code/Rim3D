#pragma once
// The war machines' own moves (docs/design/mech-moves.md): a juggernaut's ground slam, claw sweep and grab-and-throw, a
// centroid's ram, a reaper's combo and parry, a trooper's dodge, and the bosses' abilities (a cannon with a long wind-up,
// a burst of fire, a brood of spikers, raising dead machines, leaps). A Things def lists them under `moves`; this file has
// the components and the read-in numbers, Sim's SimMechMoves.cpp runs them. Unreal plays each move's own clip.

#include "ColonySim/Entity.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

inline constexpr size_t kMostMechMoves = 6;

enum class MechMoveKind : uint8_t {
    Hit,    // one or more blows at its target, each at its own time (kick, heavy blow, combo)
    Area,   // every enemy in reach round it, or in an arc before it (slam, claw sweep, leg swipe, fire burst)
    Grab,   // seizes its target at the first blow time and throws it at the second
    Ram,    // runs straight on and hurls whoever it meets aside
    Leap,   // springs at its target and strikes where it lands
    Away,   // springs back from somebody at its throat
    Dodge,  // steps aside from a gun aimed at it
    Parry,  // turns a blow that is on its way
    Shell,  // aims a long time at one spot, then fires its `weapon` there: whoever moves off is safe
    Brood,  // lets out small machines
    Raise,  // puts dead machines back on their feet
};

struct MechMoveSpec {
    std::string clip;       // the clip Unreal plays; `clipOther` when it goes to its other side (Dodge)
    std::string clipOther;
    MechMoveKind kind = MechMoveKind::Hit;
    float minRange = 0.0f;  // metres between the two bodies
    float maxRange = 1.0f;
    int steps = 30;         // the whole move
    std::vector<int> strikes;  // steps into it each blow lands
    int cooldown = 300;
    float chance = 1.0f;    // it is taken up at a look (every 5 steps) when it may be
    float damage = 0.0f;    // already in points: the machine's best tool times `power`, or `damage` itself
    float penetration = 0.0f;
    DefId damageType;
    float radius = 0.0f;
    float arcCos = -2.0f;   // Area: how far to the side it reaches (-2: all round)
    float push = 0.0f;      // metres it throws a body
    bool down = false;      // it knocks people off their feet
    int foes = 1;           // Area: this many enemies in reach before it bothers
    bool ignites = false;
    float speed = 0.0f;     // metres a step, from step `from` to step `to`
    int from = 0;
    int to = 0;
    DefId weapon;           // Shell
    DefId makes;            // Brood
    int count = 0;
    int charges = -1;       // -1: as often as it likes
    float share = 1.0f;     // only under this share of its health (1: always)
    bool struckOnly = false;  // only while somebody hurts or aims at it
};

struct MechMoveSet {
    std::vector<MechMoveSpec> moves;
    int lifeSteps = 0;        // it falls apart this long after it was made (0: never)
    int deathStunSteps = 0;   // its death shuts its whole side's machines down this long
    int drone = -1;           // the psychic drone it gives off while it lives (ClusterSystem::droneOn's levels), -1 none
    bool any() const { return !moves.empty() || lifeSteps > 0 || deathStunSteps > 0 || drone >= 0; }
};

// On a machine with moves: the one under way (`move` -1: none), how far in it is, and the waits.
struct MechMove {
    int move = -1;
    int step = 0;
    int serial = 0;          // counts up with every move it starts, so Unreal sees the same one twice in a row
    bool other = false;      // to its other side
    float dirX = 1.0f;
    float dirY = 0.0f;
    float aimX = 0.0f;
    float aimY = 0.0f;
    float aimZ = 0.0f;
    Entity target = kNoEntity;
    int rest = 0;            // steps before the next move of any kind
    int age = 0;             // of one with a short life
    int struck = 0;          // steps left of "somebody just hurt it"
    std::array<int, kMostMechMoves> wait{};
    std::array<int, kMostMechMoves> charges{};
};

// On a dead machine: the step it fell, for the raising.
struct MechWreck {
    int64_t fellAt = 0;
};

}  // namespace colony
