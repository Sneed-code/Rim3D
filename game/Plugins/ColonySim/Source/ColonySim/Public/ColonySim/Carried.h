#pragma once

// What people have in their hands while they do something, from the moment it comes out until it is gone again
// (docs/design/body-motion.md "What is in the hand"). One rule for every motion: a thing never appears in a hand or vanishes out
// of it where somebody can see it. Small things come out of a belt or pocket and go back there; goods come out of the pile they are
// taken from; a thing given goes from hand to hand; a big one is set down and lies there; and whoever is hit, thrown down or called
// to arms lets go of it, and it falls. Only for drawing: Unreal says where the body is, and this says where each thing is.

#include "ColonySim/Api.h"
#include "ColonySim/HandHolds.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {
class DefDatabase;
}

namespace colony::carried {

using arm::V3;
using holds::Bearer;
using holds::Hold;
using holds::Placed;

enum class By : uint8_t { Right, Left, Both };
enum class Source : uint8_t { Belt, Goods, Ground, Partner };
enum class End : uint8_t { Belt, Goods, Ground, Stay, Partner };

// One thing in a motion (Motions `things`).
struct COLONY_API Span {
    std::string thing;   // WorkTools motionTools
    By by = By::Right;
    float from = 0.0f;   // seconds into the clip, as it lies or leaves the belt
    float to = 0.0f;     // as it is let go of (0: to the clip's end)
    Source source = Source::Belt;
    End end = End::Belt;
    // Three balls in the air: when each throw leaves a hand, seconds, and whether the right one throws first.
    std::vector<float> throws;
    bool rightFirst = true;
    Hold hold = Hold::None;  // else held like this (a basket lifted in both hands goes onto the head)
};

// Where both hands take hold of a thing (WorkTools motionTools `grip`), cm from its origin: at each end of it, `x` along or `y` across.
// One who has it alone has a hand at either end; of two who share it each has both hands at the end before them, `spread` apart.
struct Grip {
    bool on = false;
    bool bar = false;    // a handle the fist goes round; else its lower edge, the fingers under it
    bool mouth = false;  // a flute: the left hand at `x`, the right one `spread` further out, as they were filmed turned
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double spread = 0.0;
};

// A thing as the rules know it (WorkTools motionTools).
struct COLONY_API Kind {
    std::string name;
    Hold hold = Hold::Fist;
    double thick = 1.0;   // cm
    bool big = false;     // no pocket holds it
    bool round = false;   // it rolls
    int liesUp = 2;       // which of its axes points up as it lies: 0 x, 1 y, 2 z
    double lies = 1.0;    // cm from its origin down to the ground then
    double tip = 0.0;     // cm from its origin to its far ends along x, ahead and behind: a long thing topples over its end
    double tail = 0.0;
    bool shared = false;  // two carry it: it hangs between the hands of both, across the line from one to the other
    Grip grip;
    double wide = 0.0;    // cm between the two palms that hold a sheet by its handles: it is as wide as this body holds it
};
COLONY_API std::vector<Kind> readKinds(const DefDatabase& defs);

// How somebody leaves a motion.
enum class Leaves : uint8_t {
    Calm,   // it is over, or another one follows
    Runs,   // off in a hurry: big things are dropped, small ones put away on the run
    Loses,  // hit, thrown down, called to arms: everything falls
};

// A thing nobody has any more: it falls, turns onto the side it lies on, and stays there.
class COLONY_API Loose {
public:
    Loose() = default;
    Loose(const Kind& kind, const Placed& at, const V3& speed, bool placed);
    // `floor`: the height of the ground under it (along `up`, as `at.z`).
    void step(double dt, double floor);
    bool still() const { return still_; }
    void rest() { still_ = true; }  // it hangs or stands where it is
    const Placed& at() const { return at_; }
    const std::string& thing() const { return kind_.name; }

private:
    Kind kind_;
    Placed at_;
    V3 speed_;
    double turned_ = 0.0;  // 0 as it was let go, 1 as it lies
    Placed from_;
    bool still_ = false;
    bool bounced_ = false;
};

// One thing shown with a body this frame.
struct Shown {
    int id = 0;  // the same from frame to frame
    std::string thing;
    Placed at;
    double scale = 1.0;
};

class COLONY_API Carrier {
public:
    struct Ask {
        const std::vector<Span>* spans = nullptr;  // of the clip on show, null for none
        float time = 0.0f;                         // seconds into it
        float length = 0.0f;
        uint32_t serial = 0;                       // a new number: the clip began afresh
        Leaves leaves = Leaves::Calm;              // when `spans` is null or lacks what is in the hand
        Bearer body;
        double floor = 0.0;
        double dt = 0.0;
        const Carrier* partner = nullptr;
        std::vector<Loose>* lying = nullptr;       // what lies about near: picked up from there, and where it is let go to
    };
    void step(const std::vector<Kind>& kinds, const Ask& ask);
    const std::vector<Shown>& shown() const { return shown_; }
    bool empty() const { return items_.empty(); }
    bool has(const std::string& thing, Placed& at) const;
    // Whether this hand still has something to hold, with no clip closing it round it (the fingers stay shut).
    bool holds(bool right) const;

private:
    struct Item {
        int id = 0;
        Kind kind;
        By by = By::Right;
        int span = -1;
        End end = End::Belt;
        Placed at;          // as last shown
        V3 speed;
        // Blending from where it was, kept relative to the body, to where the hand has it.
        Placed offset;      // local: where it was, in the body's own frame
        double blend = 1.0;
        double blendTime = 0.25;
        double scale = 1.0;
        double scaleFrom = 1.0;
        bool going = false;   // on its way back to the belt
        bool into = false;    // or into the pile it lies with
        bool stays = false;   // held on through a gap between two motions
        double gap = 0.0;
        int ball = -1;
        V3 thrownFrom;
        int thrown = -1;      // the throw it is in the air by
        bool claimed = false;
    };
    const Item* has(const std::string& thing) const;
    Placed held(const Item& item, const Ask& ask) const;
    double size(const Item& item, const Ask& ask) const;
    Placed belt(const Item& item, const Ask& ask) const;
    static void letGo(const Item& item, const Ask& ask, bool placed);
    static void start(Item& item, const Placed& from, double seconds, const Ask& ask);
    void juggle(Item& item, const Span& span, const Ask& ask, Placed& out) const;
    void come(const Span& span, const Kind& kind, int index, int ball, const Ask& ask);

    std::vector<Item> items_;
    std::vector<Shown> shown_;
    V3 palms_;            // between this body's two hands, as last drawn: a partner who carries the same thing asks for it
    bool drawn_ = false;
    int nextId_ = 1;
    uint32_t serial_ = 0;
    int rounds_ = 0;
    float lastTime_ = 0.0f;
};

// Where a hand has to be.
struct Want {
    double weight = 0.0;  // 0 where the clip has it .. 1 there
    V3 wrist;
    bool turned = false;  // false: turned as the clip has it
    arm::HandFrame frame;
};

// Brings the hands to what they carry, whatever the clip was filmed with and whoever plays it: to the handles or the lower edge of
// a box, for one or for two, from just before it is taken up until just after it is let go of. The thing leads, the hands follow.
class COLONY_API Gripper {
public:
    struct Ask {
        const std::vector<Span>* spans = nullptr;  // of whoever has the thing: this one, or the partner who shares it
        float time = 0.0f;
        const Carrier* holder = nullptr;
        bool helps = false;      // it is the partner's
        bool loses = false;
        Bearer body;             // the hands as the clip has them
        const std::vector<Loose>* lying = nullptr;
        double floor = 0.0;
        double dt = 0.0;
    };
    void step(const std::vector<Kind>& kinds, const Ask& ask);
    const Want& hand(bool right) const { return now_[right ? 1 : 0]; }
    bool idle() const { return now_[0].weight <= 0.0 && now_[1].weight <= 0.0; }
    bool bar() const { return bar_; }

private:
    Want now_[2];
    double come_[2] = {0.0, 0.0};
    V3 offset_[2];   // the wrist from the middle of the hips, for the moment it lets go
    bool bar_ = false;
};
// The middle of the palm of a hand whose wrist and turn these are: what the check measures from.
COLONY_API V3 palmOf(const V3& wrist, const arm::HandFrame& frame, double size);
// Where this hand's palm belongs on a thing that lies or hangs at `at`: a handle, or the box itself, near the top of its side while
// its carrier is bent down to the ground at `floor`, by its lower edge once they stand.
COLONY_API V3 gripAt(const Kind& kind, const Placed& at, const Bearer& body, bool right, double floor = 0.0);

}  // namespace colony::carried
