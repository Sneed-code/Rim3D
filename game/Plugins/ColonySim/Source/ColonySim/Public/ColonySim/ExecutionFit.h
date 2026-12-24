#pragma once

#include <string>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/Unclip.h"

namespace colony {
class DefDatabase;
}

namespace colony::execfit {

// The executions carried over to bodies and weapons of any size (docs/design/executions.md). The clips give both bodies' motion;
// this gives the weapon's path through it, and holds whatever touches the victim to the place it touches: a blade to the
// throat as it is drawn this moment, a fist to the hair, a hand to the wrist it pulls. Found from the motion itself by
// tools/executions/export.py (Rules/ExecutionTracks). Plain geometry, no Unreal; the previews run the same code.

using arm::V3;

// The weapon at one moment: where the right fist is and which way the weapon runs out of it. Metres for people 1.80 m tall,
// from the victim's middle as the move begins: ahead (towards its head), right, up.
struct PathRow {
    double t = 0.0;
    V3 grip;
    V3 way;
    double two = 0.0;  // 1 the left hand is on it too
};

// Something resting on the victim: a place `off` from one of its joints (the same three ways).
struct TouchRow {
    double t = 0.0;
    int bone = 0;
    double weight = 0.0;
    V3 off;
    double along = 0.0;  // of the weapon: how far from the fist to its far end, 0 to 1
};

struct Track {
    std::string name;     // the Motions def's without its "Exec"
    std::string kind;
    double reach = 0.0;   // from the fist to the far end of the weapon it was made with
    std::vector<PathRow> path;
    std::vector<TouchRow> weapon;
    std::vector<TouchRow> hand[2];  // 0 left, 1 right: the wrist
};

struct COLONY_API Book {
    std::vector<std::string> bones;  // the victim's joints the rows count in (the clips' names: "Neck", "LeftArm")
    std::vector<Track> tracks;
    static Book read(const DefDatabase& defs);
    const Track* find(const std::string& motion) const;  // "ExecSlashQuick"
};

// Where the move lies in the world. `unit`: a metre in the world's units; `size`: the two bodies' mean share of 1.80 m.
struct Frame {
    V3 origin;
    V3 ahead;
    V3 right;
    V3 up;
    double unit = 100.0;
    double size = 1.0;
};

struct Weapon {
    bool on = false;
    V3 grip;
    V3 way;
    double two = 0.0;
    double touching = 0.0;  // how much it is held to the victim
};

// The weapon at `time`. `joints`: the victim's joints as drawn, in the order of `bones`. `reach`: from the fist to the far end
// of the weapon in hand, world units.
COLONY_API Weapon weaponAt(const Track& track, double time, const Frame& frame, const std::vector<V3>& joints, double reach);

// Where a hand rests on the victim at `time`: its weight, 0 for not at all.
COLONY_API double handAt(const Track& track, int hand, double time, const Frame& frame, const std::vector<V3>& joints, V3& wrist);

// How far up or down a shaft the fists go so that its far end is as far from them as in the move: a longer spear is held
// further back, as long as there is shaft (`behind`: how much of it there is behind the fist). World units, back is above 0.
COLONY_API double slide(const Track& track, const Frame& frame, double reach, double behind);

// Turns and moves the weapon out of what it would go through: the bearer's own trunk, legs and head, and the victim wherever it
// isn't cutting. The fist gives way least, the far ends most. `reach` ahead of the fist, `behind` it, `thick` its half width;
// `share` 0 to 1: how much of the way out to go (1 less what `touching` says for the victim). Same units as the tubes.
COLONY_API void clearOf(Weapon& weapon, double reach, double behind, double thick, const std::vector<unclip::Tube>& tubes, double share, double unit);

// Keeps the grip where the fist can be: no further from the shoulder than the arm is long (one who had to step back from a thick
// body pushes the blade less far instead of letting go of it).
COLONY_API void withinReach(Weapon& weapon, const V3& shoulder, double arm);

}  // namespace colony::execfit
