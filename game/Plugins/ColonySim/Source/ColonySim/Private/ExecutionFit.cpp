#include "ColonySim/ExecutionFit.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>

namespace colony::execfit {

namespace {

V3 fitAdd(const V3& a, const V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 fitSub(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 fitMul(const V3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
V3 fitMix(const V3& a, const V3& b, double w) { return fitAdd(fitMul(a, 1.0 - w), fitMul(b, w)); }

V3 fitUnit(const V3& a) {
    const double l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return l > 1.0e-9 ? fitMul(a, 1.0 / l) : V3{1.0, 0.0, 0.0};
}

V3 fitTurn(const Frame& f, const V3& v) { return fitAdd(fitAdd(fitMul(f.ahead, v.x), fitMul(f.right, v.y)), fitMul(f.up, v.z)); }

// The two rows about a time and how far between them; false before the first or after the last one by more than a moment.
template <typename Row>
bool fitRows(const std::vector<Row>& rows, double t, const Row*& a, const Row*& b, double& w) {
    constexpr double kNear = 0.1;  // rows come every 1/15 s: a longer gap is a time of no touch
    if (rows.empty() || t < rows.front().t - kNear || t > rows.back().t + kNear) {
        return false;
    }
    const auto next = std::lower_bound(rows.begin(), rows.end(), t, [](const Row& r, double v) { return r.t < v; });
    b = next != rows.end() ? &*next : &rows.back();
    a = next != rows.begin() ? &*(next - 1) : &rows.front();
    if (next == rows.end()) {
        a = b;
    }
    w = b->t > a->t ? std::clamp((t - a->t) / (b->t - a->t), 0.0, 1.0) : 0.0;
    return true;
}

double fitTouch(const std::vector<TouchRow>& rows, double t, const Frame& f, const std::vector<V3>& joints, V3& at, double& along) {
    const TouchRow* a = nullptr;
    const TouchRow* b = nullptr;
    double w = 0.0;
    if (!fitRows(rows, t, a, b, w)) {
        return 0.0;
    }
    if (b->t - a->t > 0.1) {  // between two touches
        if (t - a->t > 0.1 && b->t - t > 0.1) {
            return 0.0;
        }
        (t - a->t <= 0.1 ? b : a) = t - a->t <= 0.1 ? a : b;
        w = 0.0;
    }
    const auto place = [&](const TouchRow& r) {
        const size_t i = static_cast<size_t>(std::max(0, r.bone));
        return i < joints.size() ? fitAdd(joints[i], fitMul(fitTurn(f, r.off), f.unit * f.size)) : f.origin;
    };
    at = fitMix(place(*a), place(*b), w);
    along = a->along + (b->along - a->along) * w;
    const double weight = a->weight + (b->weight - a->weight) * w;
    return weight * weight * (3.0 - 2.0 * weight);
}

void fitRead(const Def& def, const std::string& path, std::vector<TouchRow>& out) {
    const size_t n = def.count(path.c_str());
    const auto at = [&](size_t i) { return def.numberAt(path.c_str(), i); };
    for (size_t i = 0; i + 6 < n; i += 7) {
        out.push_back({at(i), static_cast<int>(at(i + 1)), at(i + 2), {at(i + 3), at(i + 4), at(i + 5)}, at(i + 6)});
    }
}

}  // namespace

Book Book::read(const DefDatabase& defs) {
    Book book;
    const Def* def = defs.find("Rules", "ExecutionTracks");
    if (def == nullptr) {
        return book;
    }
    for (size_t i = 0; i < def->count("bones"); ++i) {
        book.bones.push_back(def->textAt("bones", i));
    }
    for (size_t i = 0; i < def->count("tracks"); ++i) {
        const std::string at = "tracks." + std::to_string(i);
        Track t;
        t.name = def->text((at + ".name").c_str());
        t.kind = def->text((at + ".kind").c_str());
        t.reach = def->number((at + ".reach").c_str());
        const std::string path = at + ".path";
        const size_t n = def->count(path.c_str());
        const auto num = [&](size_t k) { return def->numberAt(path.c_str(), k); };
        for (size_t k = 0; k + 7 < n; k += 8) {
            t.path.push_back({num(k), {num(k + 1), num(k + 2), num(k + 3)}, {num(k + 4), num(k + 5), num(k + 6)}, num(k + 7)});
        }
        fitRead(*def, at + ".weapon", t.weapon);
        fitRead(*def, at + ".left", t.hand[0]);
        fitRead(*def, at + ".right", t.hand[1]);
        book.tracks.push_back(std::move(t));
    }
    return book;
}

const Track* Book::find(const std::string& motion) const {
    for (const Track& t : tracks) {
        if (motion.size() == t.name.size() + 4 && motion.compare(0, 4, "Exec") == 0 && motion.compare(4, std::string::npos, t.name) == 0) {
            return &t;
        }
    }
    return nullptr;
}

Weapon weaponAt(const Track& track, double time, const Frame& frame, const std::vector<V3>& joints, double reach) {
    Weapon out;
    const PathRow* a = nullptr;
    const PathRow* b = nullptr;
    double w = 0.0;
    if (track.path.empty() || !fitRows(track.path, std::clamp(time, track.path.front().t, track.path.back().t), a, b, w)) {
        return out;
    }
    out.on = true;
    out.grip = fitAdd(frame.origin, fitMul(fitTurn(frame, fitMix(a->grip, b->grip, w)), frame.unit * frame.size));
    out.way = fitUnit(fitTurn(frame, fitUnit(fitMix(a->way, b->way, w))));
    out.two = a->two + (b->two - a->two) * w;
    V3 want;
    double along = 1.0;
    out.touching = fitTouch(track.weapon, time, frame, joints, want, along);
    if (out.touching > 0.0) {
        const V3 have = fitAdd(out.grip, fitMul(out.way, along * reach));
        out.grip = fitAdd(out.grip, fitMul(fitSub(want, have), out.touching));
    }
    return out;
}

double handAt(const Track& track, int hand, double time, const Frame& frame, const std::vector<V3>& joints, V3& wrist) {
    double along = 0.0;
    return fitTouch(track.hand[hand == 0 ? 0 : 1], time, frame, joints, wrist, along);
}

double slide(const Track& track, const Frame& frame, double reach, double behind) {
    const double want = track.reach * frame.unit * frame.size;
    // Never the last hand's breadth of the shaft, and never more than half a metre up it.
    return std::clamp(want - reach, -0.5 * frame.unit, std::max(0.0, behind - 0.12 * frame.unit));
}

}  // namespace colony::execfit
