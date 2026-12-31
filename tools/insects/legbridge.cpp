// The game's own foot solver (ColonySim/LegGait.h) as a small library the Blender scripts call, so a film shows what the
// game does. Built by gait.py: g++ -O2 -shared -fPIC legbridge.cpp LegGait.cpp ClimbOut.cpp StrikeDrive.cpp.
#include "ColonySim/ClimbOut.h"
#include "ColonySim/LegGait.h"
#include "ColonySim/StrikeDrive.h"

#include <vector>

using namespace colony;

namespace {
struct Bridge {
    LegGait gait;
    LegGait::Ground ground;
};
LegFrame bridgeFrame(const float* f) {  // at, forward, left, up
    return LegFrame{{f[0], f[1], f[2]}, {f[3], f[4], f[5]}, {f[6], f[7], f[8]}, {f[9], f[10], f[11]}};
}
}  // namespace

LegGaitRules bridgeRules;  // for the next leg_new

extern "C" {
int leg_rule(const char* name, float value) { return setLegRule(bridgeRules, name, value) ? 1 : 0; }
typedef int (*GroundFn)(const float* near, float* out);

// `joints`: xyz of every joint of every leg in the body's space, `count` joints a leg. `side` 1 left, `pair` 0 in front.
void* leg_new(int legs, int count, const float* joints, const int* side, const int* pair, GroundFn fn) {
    auto* b = new Bridge;
    std::vector<LegChain> chains;
    for (int i = 0; i < legs; ++i) {
        LegChain c;
        c.leftSide = side[i] != 0;
        c.pair = pair[i];
        for (int j = 0; j < count; ++j, joints += 3) {
            c.rest.push_back({joints[0], joints[1], joints[2]});
        }
        chains.push_back(c);
    }
    b->gait.init(chains, bridgeRules);
    bridgeRules = LegGaitRules{};
    b->ground = [fn](LegVec near, LegVec& out) {
        const float n[3] = {near.x, near.y, near.z};
        float o[3];
        if (fn(n, o) == 0) {
            return false;
        }
        out = {o[0], o[1], o[2]};
        return true;
    };
    return b;
}
void leg_free(void* b) { delete static_cast<Bridge*>(b); }
void leg_reset(void* b, const float* frame) {
    auto* s = static_cast<Bridge*>(b);
    s->gait.reset(bridgeFrame(frame), s->ground);
}
// `drawn`: 12 floats, where to draw the body.
void leg_step(void* b, float seconds, const float* frame, int hold, float* drawn) {
    auto* s = static_cast<Bridge*>(b);
    s->gait.step(seconds, bridgeFrame(frame), s->ground, hold != 0);
    const LegFrame& f = s->gait.frame();
    const LegVec v[4] = {f.at, f.forward, f.left, f.up};
    for (int i = 0; i < 4; ++i) {
        drawn[i * 3] = v[i].x;
        drawn[i * 3 + 1] = v[i].y;
        drawn[i * 3 + 2] = v[i].z;
    }
}
// One that climbs out of a hole (LegGait::climb): `hole` its middle, its radius, the way and depth it hangs at, the middle of the body.
void leg_climb(void* b, float share, const float* stand, const float* hole, float* drawn) {
    auto* s = static_cast<Bridge*>(b);
    s->gait.climb(share, bridgeFrame(stand), {{hole[0], hole[1], hole[2]}, hole[3], hole[4], hole[5], hole[6]}, s->ground);
    const LegFrame& f = s->gait.frame();
    const LegVec v[4] = {f.at, f.forward, f.left, f.up};
    for (int i = 0; i < 4; ++i) {
        drawn[i * 3] = v[i].x;
        drawn[i * 3 + 1] = v[i].y;
        drawn[i * 3 + 2] = v[i].z;
    }
}
float climb_turn(float share) { return climb::turnAt(share); }
int leg_foot(void* b, int leg, float* at) {  // 1 when it came down in the last step, 2 in the air
    const LegFoot& f = static_cast<Bridge*>(b)->gait.foot(static_cast<size_t>(leg));
    at[0] = f.at.x;
    at[1] = f.at.y;
    at[2] = f.at.z;
    return f.landed ? 1 : f.swing >= 0.0f ? 2 : 0;
}
void leg_bend(void* b, int leg, int count, float* joints) {
    std::vector<LegVec> j;
    for (int i = 0; i < count; ++i) {
        j.push_back({joints[i * 3], joints[i * 3 + 1], joints[i * 3 + 2]});
    }
    static_cast<Bridge*>(b)->gait.bend(static_cast<size_t>(leg), j, &static_cast<Bridge*>(b)->ground);
    for (int i = 0; i < count; ++i) {
        joints[i * 3] = j[static_cast<size_t>(i)].x;
        joints[i * 3 + 1] = j[static_cast<size_t>(i)].y;
        joints[i * 3 + 2] = j[static_cast<size_t>(i)].z;
    }
}
void leg_keep_up(void* b, int count, float* joints) {
    std::vector<LegVec> j;
    for (int i = 0; i < count; ++i) {
        j.push_back({joints[i * 3], joints[i * 3 + 1], joints[i * 3 + 2]});
    }
    auto* s = static_cast<Bridge*>(b);
    s->gait.keepUp(j, s->ground);
    for (int i = 0; i < count; ++i) {
        joints[i * 3] = j[static_cast<size_t>(i)].x;
        joints[i * 3 + 1] = j[static_cast<size_t>(i)].y;
        joints[i * 3 + 2] = j[static_cast<size_t>(i)].z;
    }
}
// A foot that keeps its lie (LegGait::footFrame): at, forward, left, up, then its toes and 1 while it stands.
void leg_foot_frame(void* b, int leg, float* out) {
    auto* s = static_cast<Bridge*>(b);
    const size_t i = static_cast<size_t>(leg);
    const LegFrame f = s->gait.footFrame(i, s->ground);
    const LegVec v[4] = {f.at, f.forward, f.left, f.up};
    for (int j = 0; j < 4; ++j) {
        out[j * 3] = v[j].x;
        out[j * 3 + 1] = v[j].y;
        out[j * 3 + 2] = v[j].z;
    }
    out[12] = s->gait.toes(i);
    out[13] = s->gait.foot(i).swing < 0.0f ? 1.0f : 0.0f;
}
void leg_bend_to(void* b, int count, float* joints, const float* ankle) {
    std::vector<LegVec> j;
    for (int i = 0; i < count; ++i) {
        j.push_back({joints[i * 3], joints[i * 3 + 1], joints[i * 3 + 2]});
    }
    auto* s = static_cast<Bridge*>(b);
    s->gait.bendTo(j, {ankle[0], ankle[1], ankle[2]}, &s->ground);
    for (int i = 0; i < count; ++i) {
        joints[i * 3] = j[static_cast<size_t>(i)].x;
        joints[i * 3 + 1] = j[static_cast<size_t>(i)].y;
        joints[i * 3 + 2] = j[static_cast<size_t>(i)].z;
    }
}
void leg_turn_clear(int count, float* joints, const float* neck, float room) {  // `neck`: its two ends
    std::vector<LegVec> j;
    for (int i = 0; i < count; ++i) {
        j.push_back({joints[i * 3], joints[i * 3 + 1], joints[i * 3 + 2]});
    }
    LegGait::turnClear(j, {neck[0], neck[1], neck[2]}, {neck[3], neck[4], neck[5]}, room);
    for (int i = 0; i < count; ++i) {
        joints[i * 3] = j[static_cast<size_t>(i)].x;
        joints[i * 3 + 1] = j[static_cast<size_t>(i)].y;
        joints[i * 3 + 2] = j[static_cast<size_t>(i)].z;
    }
}
float leg_bow(void* b) { return static_cast<Bridge*>(b)->gait.bow(); }
float leg_throw(void* b) { return static_cast<Bridge*>(b)->gait.throwAhead(); }
float leg_rough(void* b) { return static_cast<Bridge*>(b)->gait.roughness(); }
int leg_slips(void* b) { return static_cast<Bridge*>(b)->gait.slips(); }
float leg_size(void* b) { return static_cast<Bridge*>(b)->gait.size(); }
// The body's place in a strike (StrikeDrive.h): ahead, up, nose up in degrees.
void strike_body(float t, float hitAt, float size, float room, float kg, float* out) {
    const StrikeBody s = strikeBody(t, hitAt, size, room, kg);
    out[0] = s.ahead;
    out[1] = s.up;
    out[2] = s.pitchDeg;
}
// The legs findLegs sees in a skeleton: writes each one's bones after its count, returns how many legs.
int legs_find(int count, const int* parents, const float* at, int* out) {
    std::vector<LegBone> bones;
    for (int i = 0; i < count; ++i) {
        bones.push_back({parents[i], {at[i * 3], at[i * 3 + 1], at[i * 3 + 2]}});
    }
    const std::vector<LegFound> legs = findLegs(bones);
    for (const LegFound& leg : legs) {
        *out++ = static_cast<int>(leg.bones.size());
        for (const int b : leg.bones) {
            *out++ = b;
        }
    }
    return static_cast<int>(legs.size());
}
}
