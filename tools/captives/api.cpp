// The rule for chained bodies (ColonySim/Bound.h) for the Python tools here. Built by bound.py.
#include "ColonySim/Bound.h"
#include "ColonySim/WireRope.h"

#include <vector>

using namespace colony;
using arm::V3;

namespace {
V3 get(const double* p) { return {p[0], p[1], p[2]}; }
void put(const V3& a, double* p) {
    p[0] = a.x;
    p[1] = a.y;
    p[2] = a.z;
}
int put(const std::vector<bound::Link>& links, double* out) {
    for (size_t i = 0; i < links.size(); ++i) {
        put(links[i].at, out + 9 * i);
        put(links[i].along, out + 9 * i + 3);
        put(links[i].flat, out + 9 * i + 6);
    }
    return static_cast<int>(links.size());
}
}  // namespace

extern "C" {

// in: the 53 numbers of a body (tools/mocap/pair/api.cpp), then both ankles, both toes, then the four rings. how: wrists, ankles, hogtied, rope.
// out: for each hand weight, wrist, fingers, palm, elbow pole (13); for each foot weight, ankle, knee pole (7).
void cb_solve(const double* in, const int* how, int ringed, double weight, double* out) {
    pairfit::Body b;
    V3* const joints[] = {&b.pelvis, &b.chest, &b.neck, &b.head, &b.shoulder[0], &b.shoulder[1], &b.elbow[0], &b.elbow[1],
                          &b.wrist[0], &b.wrist[1], &b.knuckle[0], &b.knuckle[1], &b.hip[0], &b.hip[1], &b.knee[0], &b.knee[1]};
    for (int i = 0; i < 16; ++i) {
        *joints[i] = get(in + 3 * i);
    }
    b.size = in[48];
    b.girth = in[49];
    b.front = get(in + 50);
    bound::Feet feet{{get(in + 53), get(in + 56)}, {get(in + 59), get(in + 62)}};
    bound::Rings rings{{get(in + 65), get(in + 68)}, {get(in + 71), get(in + 74)}};
    bound::Holds holds;
    holds.wrists = static_cast<bound::Wrists>(how[0]);
    holds.ankles = how[1] != 0;
    holds.hogtied = how[2] != 0;
    holds.rope = how[3] != 0;
    const bound::Pose p = bound::solve(b, feet, holds, ringed != 0 ? &rings : nullptr, V3{0.0, 0.0, 1.0}, weight);
    for (int s = 0; s < 2; ++s) {
        double* q = out + 13 * s;
        q[0] = p.wrist[s].weight;
        put(p.wrist[s].at, q + 1);
        put(p.hand[s].fingers, q + 4);
        put(p.hand[s].palm, q + 7);
        put(p.elbow[s], q + 10);
        double* f = out + 26 + 7 * s;
        f[0] = p.ankle[s].weight;
        put(p.ankle[s].at, f + 1);
        put(p.knee[s], f + 4);
    }
}

// A short chain between two held ends. out: 9 numbers a link.
int cb_sag(const double* a, const double* b, double length, double pitch, int turned, double* out) {
    std::vector<V3> line;
    std::vector<bound::Link> links;
    bound::sagLine(get(a), get(b), length, V3{0.0, 0.0, 1.0}, 12, line);
    bound::linksAlong(line, pitch, turned != 0, links);
    return put(links, out);
}

// A long one that swings by itself (WireRope), over flat ground.
void* cb_rope() { return new WireRope(); }
int cb_swing(void* rope, const double* a, const double* b, double length, double pitch, double seconds, int fresh, double* out) {
    WireRope& r = *static_cast<WireRope*>(rope);
    const auto point = [](const double* p) { return WirePoint{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])}; };
    if (fresh != 0) {
        std::vector<V3> line;
        bound::sagLine(get(a), get(b), length, V3{0.0, 0.0, 1.0}, 16, line);
        std::vector<WirePoint> at;
        for (const V3& p : line) {
            const double q[] = {p.x, p.y, p.z};
            at.push_back(point(q));
        }
        r.lay(at, 16, static_cast<float>(length));
        r.holdEnd(true);
    }
    r.step(bound::chainRope(), static_cast<float>(seconds), point(a), point(b), WirePoint{}, [](float, float) { return 0.0f; });
    std::vector<V3> line;
    std::vector<bound::Link> links;
    for (const WirePoint& p : r.points()) {
        line.push_back({static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)});
    }
    bound::linksAlong(line, pitch, true, links);
    return put(links, out);
}
}
