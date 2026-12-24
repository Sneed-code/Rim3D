#pragma once

#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony::unclip {

// Nothing drawn goes through anything else (docs/design/no-clipping.md; sneed 2026-12-23: "i hate seeing clipping. we should
// have rules to avoid bespoking everything a hundred times").
//
// Two rules, for every body there is or will be:
//  1. measure: a body's own model, whatever it is (a person of any build, an animal, a machine), becomes round-ended tubes
//     just inside its skin, bone by bone. Nobody types a size in.
//  2. solve: after the animation, a limb that is inside a tube, its own body's or somebody else's, is eased out of it. The
//     hand or foot is the last to move, joints never stretch, and what has been moved comes back softly.
//
// No rule knows a clip, a creature or a pair by name. Plain geometry, no Unreal; metres or centimetres, as the caller likes
// (`Tuning` is in metres and is scaled by `unit`).

using arm::V3;

// A bone's place and turn: its three axes and where it is.
struct Frame {
    V3 at;
    V3 x{1.0, 0.0, 0.0};
    V3 y{0.0, 1.0, 0.0};
    V3 z{0.0, 0.0, 1.0};
};
COLONY_API V3 toWorld(const Frame& f, const V3& local);
COLONY_API V3 toLocal(const Frame& f, const V3& world);

// Everything within `ra` of a, `rb` of b, and in between: a tube with round ends that may be thicker at one of them.
struct Tube {
    V3 a;
    V3 b;
    double ra = 0.0;
    double rb = 0.0;
};

// How deep two tubes are in each other (negative: how far apart), where along each (0 a .. 1 b), and the way out for p.
struct Contact {
    double depth = 0.0;
    double apart = 0.0;  // the two lines, there
    double onP = 0.0;
    double onQ = 0.0;
    V3 out;
};
COLONY_API Contact contact(const Tube& p, const Tube& q);

// ---- 1. Measuring

struct Skin {
    V3 at;         // in the resting model
    int bone = 0;  // the bone that moves it most
};

struct BoneTube {
    int bone = 0;
    Tube tube;  // in the bone's own space
};

// Tubes for every bone that carries at least `least` of the skin's points: along the longest way through them, as many side
// by side as the shape is wider than deep (four at most), each end as thick as the skin there leaves room for. A bone whose
// skin stands out more than `far` from them is measured in halves, then quarters.
COLONY_API std::vector<BoneTube> measure(const std::vector<int>& parent, const std::vector<Frame>& rest, const std::vector<Skin>& skin,
                                          int least = 12, double far = 0.05);

// ---- 2. Solving

// A limb: the bones from the one that turns on the body to the one at the end (thigh, calf, foot; neck, head). The end
// keeps the turn the animation gave it (a foot on the ground, a hand on a gun) or `turns` with the bone before it, so that a
// free wrist bends no more than it did; what hangs on it (a foot, a hand, a weapon in the hand) goes where it goes.
struct Limb {
    std::vector<int> bones;
    double loose = 0.3;  // how readily the end gives way, against the joints between (1 as they do, 0 never: a hand on a grip)
    bool turns = false;
    bool folds = false;  // its first bone folds onto its own body, flesh on flesh (a thigh against the belly, a neck): no clipping
};

struct Tuning {
    double skin = 0.010;      // flesh and cloth give this much: touching isn't clipping (m)
    double socket = 0.30;     // the first share of a limb, where it grows out of the body, is left alone
    double back = 0.20;       // seconds for a moved limb to come back by two thirds
    double speed = 2.0;       // the fastest a joint is moved off its animation (m/s): what comes on suddenly is eased
    double farthest = 1.2;    // the most a joint is moved, as a share of its limb's length
    double shift = 0.20;      // the most a whole body steps back, level, when its trunk is in somebody else's (0: seated, held)
    double margin = 0.0;      // others count as this much thicker (m): a tube is drawn inside the skin it stands for, and two in a struggle show it
    double lift = 0.0;        // the most a kneeling or lying body is raised off the floor by its own thickness (m; 0: never) ...
    double squash = 0.03;     // ... past what flesh on the ground flattens
    double gripped = 0.0;     // held round the middle by jaws: the legs leave them within this (a cosine) of `lane`
    V3 lane;                  // the way between those jaws, from side to side; zero for the way the body lies
    // Where the lips let a leg out: `gap` is a point half way between the lips in the middle of the mouth, `open` the way
    // from the lower jaw to the upper and `lips` the distance from the middle out to them. A thigh then slopes to the gap
    // instead of going straight out through the snout. With `lips` 0 it only goes straight along `lane`.
    V3 gap;
    V3 open;
    double lips = 0.0;
    V3 up{0.0, 0.0, 1.0};
    unsigned fixed = 0;       // one bit a limb: its end must stay where it is (a hand on a rifle's grip), only the joints between give way
    int rounds = 18;
    double unit = 1.0;        // 100 when the caller counts in centimetres
};

// Two who struggle on the ground (executions.md): drawn into and off one another quicker than people who chat, closer, and lying.
inline void struggle(Tuning& t) {
    t.speed = 4.0;
    t.margin = 0.035;
    t.lift = 0.20;
    t.shift = 0.20;
}

// A body as it is built: which tubes belong to which limb, and which tubes rest in each other by nature.
class COLONY_API Rig {
public:
    // `parent` per bone (-1 for the first), `rest` as in measure. Tubes of a hand's fingers ride on the hand.
    void build(const std::vector<int>& parent, const std::vector<Frame>& rest, const std::vector<BoneTube>& tubes, const std::vector<Limb>& limbs);
    bool ready() const { return !limbs_.empty(); }
    const std::vector<BoneTube>& tubes() const { return tubes_; }
    const std::vector<Limb>& limbs() const { return limbs_; }
    int limbOf(int tube) const { return limb_[static_cast<size_t>(tube)]; }  // -1 the trunk
    int linkOf(int tube) const { return link_[static_cast<size_t>(tube)]; }  // which bone of the limb
    // How far along its bone (0 the joint it turns on, 1 the next) a spot of a limb's tube lies.
    double along(int tube, double on) const { return from_[static_cast<size_t>(tube)] + (to_[static_cast<size_t>(tube)] - from_[static_cast<size_t>(tube)]) * on; }
    double allowed(int tubeA, int tubeB) const { return allow_[static_cast<size_t>(tubeA) * tubes_.size() + static_cast<size_t>(tubeB)]; }

private:
    std::vector<BoneTube> tubes_;
    std::vector<Limb> limbs_;
    std::vector<int> limb_;
    std::vector<int> link_;
    std::vector<double> from_;
    std::vector<double> to_;
    std::vector<double> allow_;  // tube by tube: how deep they are in each other at rest; huge for neighbours
};

COLONY_API std::vector<Tube> place(const std::vector<BoneTube>& tubes, const std::vector<Frame>& pose);

// Something else a limb must stay out of: another body's tubes as drawn now, a mount's, a jaw's, a machine's, a weapon's.
struct Other {
    const Tube* tubes = nullptr;
    int count = 0;
    double share = 1.0;  // 0.5 when the other one gives way as well
    const unsigned char* trunk = nullptr;  // per tube: whether it is of the other's trunk (none given: nothing here gives way, all are)
};

// The ground, or any flat thing. Off when `n` is zero.
struct Floor {
    V3 at;
    V3 n;
};

// Something held or worn on a limb's last bone, or on the trunk (a weapon, a pack), in that bone's space.
struct Held {
    BoneTube tube;
};

struct Report {
    double before = 0.0;  // the deepest any limb was in anything, past what is allowed
    double after = 0.0;
    double moved = 0.0;   // the most a joint was moved
    V3 shift;             // how far the whole body stepped back
    int tests = 0;        // tube against tube
};

// One body from frame to frame.
class COLONY_API Solver {
public:
    // Eases the limbs of `pose` (every bone, any space) out of what they are in, and writes them back: bones of a limb
    // turned and moved, and `children` below them carried along. Returns how it went.
    Report step(const Rig& rig, const std::vector<int>& parent, std::vector<Frame>& pose, const std::vector<Other>& others, const Floor& floor,
                double seconds, const Tuning& tuning = Tuning{}, const std::vector<Held>& held = {});
    void reset() {
        offset_.clear();
        lay_.clear();
        shift_ = V3{};
        lift_ = 0.0;
        wedged_ = false;
    }
    bool idle() const;

private:
    V3 shift_;
    double lift_ = 0.0;
    bool wedged_ = false;  // an arm still between two trunks
    std::vector<V3> lay_;  // each limb's end, turned to lie on what it touches (axis times angle, in the same space)
    std::vector<V3> offset_;  // each joint's, from where the animation has it, in the space of the limb's root's parent
};

// How far a body sitting on something has to go along `up` until its trunk is no deeper in it than `give`: a seat sets the hip
// joints, but not what hangs below and in front of them. `own` as if it sat with no rise at all. At most `most`.
COLONY_API double seatRise(const Rig& rig, const std::vector<Tube>& own, const Other& seat, const V3& up, double give, double most);

// How deep a posed body's limbs are in itself and in others, without moving anything (the checker's measure). `worstA` and
// `worstB` name the two tubes (B counts on from this body's own into the others').
COLONY_API double clipping(const Rig& rig, const std::vector<Tube>& own, const std::vector<Other>& others, const Floor& floor, const Tuning& tuning,
                           int* worstA = nullptr, int* worstB = nullptr);

}  // namespace colony::unclip
