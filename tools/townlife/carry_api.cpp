// The rule for what is in people's hands (ColonySim/Carried.h) for film.py: plain arrays in and out, in the game's axes (cm, left-handed).
#include "ColonySim/Carried.h"
#include "ColonySim/Defs.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace colony;
using namespace colony::carried;

namespace {
std::vector<Kind> kKinds;
struct One {
    Carrier carrier;
    std::vector<Span> spans;
    bool on = false;
};
V3 get(const double* p) { return {p[0], p[1], p[2]}; }
int put(double* out, int at, int kind, const Placed& p, double scale, int id) {
    const double row[] = {static_cast<double>(kind), static_cast<double>(id), p.at.x, p.at.y, p.at.z, p.x.x, p.x.y, p.x.z, p.z.x, p.z.y, p.z.z, scale};
    std::copy(row, row + 12, out + 12 * at);
    return at + 1;
}
int kindOf(const std::string& name) {
    const auto it = std::find_if(kKinds.begin(), kKinds.end(), [&name](const Kind& k) { return k.name == name; });
    return it == kKinds.end() ? -1 : static_cast<int>(it - kKinds.begin());
}
}  // namespace

extern "C" {
int cr_read(const char* data) {
    DefDatabase db;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(data, db, errors);
    kKinds = readKinds(db);
    return static_cast<int>(kKinds.size());
}
const char* cr_name(int kind) { return kKinds[static_cast<size_t>(kind)].name.c_str(); }
double cr_lies(int kind) { return kKinds[static_cast<size_t>(kind)].lies; }
void* cr_new() { return new One(); }
void* cr_ground() { return new std::vector<Loose>(); }
void cr_lay(void* ground, const char* name, const double* p) {
    Placed at;
    at.at = get(p);
    at.x = get(p + 3);
    at.z = get(p + 6);
    std::vector<Loose>& all = *static_cast<std::vector<Loose>*>(ground);
    all.emplace_back(kKinds[static_cast<size_t>(kindOf(name))], at, V3{}, true);
    all.back().rest();
}
void cr_clear(void* one) { static_cast<One*>(one)->spans.clear(); static_cast<One*>(one)->on = true; }
void cr_span(void* one, const char* name, int by, double from, double to, int source, int end, const char* hold, const double* throws, int count, int rightFirst) {
    Span s;
    s.thing = name;
    s.by = static_cast<By>(by);
    s.from = static_cast<float>(from);
    s.to = static_cast<float>(to);
    s.source = static_cast<Source>(source);
    s.end = static_cast<End>(end);
    s.hold = holds::holdFrom(hold);
    for (int i = 0; i < count; ++i) s.throws.push_back(static_cast<float>(throws[i]));
    s.rightFirst = rightFirst != 0;
    static_cast<One*>(one)->spans.push_back(s);
}
// body: right hand (8 joints), left hand (8), head, shoulders r l, hips r l, ahead; size. Returns how many rows of 12 it wrote.
int cr_step(void* one, void* ground, void* partner, const double* b, double size, int on, double time, double length, int serial, int leaves, double dt, double* out) {
    One& me = *static_cast<One*>(one);
    Carrier::Ask ask;
    for (int h = 0; h < 2; ++h) {
        holds::Hand& hand = h == 0 ? ask.body.right : ask.body.left;
        V3* const joints[] = {&hand.wrist, &hand.index1, &hand.index2, &hand.index3, &hand.middle1, &hand.middle2, &hand.pinky1, &hand.thumb3};
        for (int i = 0; i < 8; ++i) *joints[i] = get(b + 24 * h + 3 * i);
        hand.right = h == 0;
        hand.size = size;
    }
    ask.body.head = get(b + 48);
    ask.body.shoulderR = get(b + 51);
    ask.body.shoulderL = get(b + 54);
    ask.body.hipR = get(b + 57);
    ask.body.hipL = get(b + 60);
    ask.body.ahead = get(b + 63);
    ask.body.size = size;
    ask.spans = on != 0 ? &me.spans : nullptr;
    ask.time = static_cast<float>(time);
    ask.length = static_cast<float>(length);
    ask.serial = static_cast<uint32_t>(serial);
    ask.leaves = static_cast<Leaves>(leaves);
    ask.dt = dt;
    ask.partner = partner != nullptr ? &static_cast<One*>(partner)->carrier : nullptr;
    ask.lying = static_cast<std::vector<Loose>*>(ground);
    me.carrier.step(kKinds, ask);
    int n = 0;
    for (const Shown& s : me.carrier.shown()) n = put(out, n, kindOf(s.thing), s.at, s.scale, s.id);
    return n;
}
int cr_lying(void* ground, double dt, double* out) {
    int n = 0;
    for (Loose& l : *static_cast<std::vector<Loose>*>(ground)) {
        l.step(dt, 0.0);
        n = put(out, n, kindOf(l.thing()), l.at(), 1.0, n);
    }
    return n;
}
}
