// Built city roads and pavements (docs/design/roads.md, sneed 2026-12-15): the network, its shape, its cells, lanes and
// damage. Only + - * / and sqrt: the same cells on every platform.
#include "ColonySim/Roads.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace colony {

namespace {

RoadVec roadAdd(RoadVec a, RoadVec b) { return RoadVec{a.x + b.x, a.y + b.y}; }
RoadVec roadSub(RoadVec a, RoadVec b) { return RoadVec{a.x - b.x, a.y - b.y}; }
RoadVec roadMul(RoadVec a, float k) { return RoadVec{a.x * k, a.y * k}; }
float roadDot(RoadVec a, RoadVec b) { return a.x * b.x + a.y * b.y; }
float roadCross(RoadVec a, RoadVec b) { return a.x * b.y - a.y * b.x; }
float roadLen(RoadVec a) { return std::sqrt(a.x * a.x + a.y * a.y); }
RoadVec roadNorm(RoadVec a) {
    const float l = roadLen(a);
    return l > 1.0e-6f ? RoadVec{a.x / l, a.y / l} : RoadVec{1.0f, 0.0f};
}
RoadVec roadLeft(RoadVec d) { return RoadVec{-d.y, d.x}; }   // counter-clockwise
RoadVec roadRight(RoadVec d) { return RoadVec{d.y, -d.x}; }

// An angle stand-in in [0, 4) that sorts directions counter-clockwise from +x, with no trigonometry.
float roadPseudoAngle(RoadVec d) {
    const float s = std::fabs(d.x) + std::fabs(d.y);
    if (s <= 0.0f) return 0.0f;
    const float p = d.x / s;
    return d.y >= 0.0f ? 1.0f - p : 3.0f + p;
}

// Points on a circle about `c` from `a` to `b` (both on it), the short way, about every 0.5 m.
void roadArc(RoadVec c, RoadVec a, RoadVec b, std::vector<RoadVec>& out) {
    const RoadVec u = roadSub(a, c);
    const RoadVec v = roadSub(b, c);
    const float r = 0.5f * (roadLen(u) + roadLen(v));
    RoadVec mid = roadAdd(roadNorm(u), roadNorm(v));
    if (roadLen(mid) < 1.0e-4f) mid = roadLeft(roadNorm(u));  // half a circle: the side does not matter here
    mid = roadMul(roadNorm(mid), r);
    const float chord = roadLen(roadSub(a, b));
    const int half = std::clamp(static_cast<int>(chord / 1.0f) + 1, 1, 24);
    const RoadVec ends[3] = {u, mid, v};
    out.push_back(a);
    for (int part = 0; part < 2; ++part) {
        for (int i = 1; i <= half; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(half);
            const RoadVec p = roadAdd(roadMul(ends[part], 1.0f - t), roadMul(ends[part + 1], t));
            out.push_back(roadAdd(c, roadMul(roadNorm(p), r)));
        }
    }
}

// Intersection of p + t d and q + s e; false when they are parallel.
bool roadMeet(RoadVec p, RoadVec d, RoadVec q, RoadVec e, float& t, float& s) {
    const float den = roadCross(d, e);
    if (std::fabs(den) < 1.0e-5f) return false;
    const RoadVec w = roadSub(q, p);
    t = roadCross(w, e) / den;
    s = roadCross(w, d) / den;
    return true;
}

bool roadInside(const std::vector<RoadVec>& poly, RoadVec p) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const RoadVec a = poly[i];
        const RoadVec b = poly[j];
        if ((a.y > p.y) != (b.y > p.y)) {
            const float x = a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y);
            if (p.x < x) in = !in;
        }
    }
    return in;
}

struct RoadNear {
    float dist = std::numeric_limits<float>::max();
    float along = 0.0f;     // metres along the line, clamped to the range asked
    float side = 0.0f;      // + left of the line's direction
    RoadVec tangent{1.0f, 0.0f};
    bool beyond = false;    // the point lies past an end of the range
};

// The nearest point of a segment's line between `a` and `b` metres along it.
RoadNear roadNearest(const RoadSegment& s, RoadVec p, float a, float b) {
    RoadNear best;
    for (size_t i = 0; i + 1 < s.line.size(); ++i) {
        const float a0 = s.along[i];
        const float a1 = s.along[i + 1];
        if (a1 < a || a0 > b || a1 - a0 <= 1.0e-6f) continue;
        const RoadVec d = roadSub(s.line[i + 1], s.line[i]);
        const float l2 = roadDot(d, d);
        float t = roadDot(roadSub(p, s.line[i]), d) / l2;
        const float lo = std::max(0.0f, (a - a0) / (a1 - a0));
        const float hi = std::min(1.0f, (b - a0) / (a1 - a0));
        bool beyond = false;
        if (t < lo) { beyond = a0 + t * (a1 - a0) < a - 1.0e-3f; t = lo; }
        if (t > hi) { beyond = beyond || a0 + t * (a1 - a0) > b + 1.0e-3f; t = hi; }
        const RoadVec q = roadAdd(s.line[i], roadMul(d, t));
        const float dist = roadLen(roadSub(p, q));
        if (dist < best.dist) {
            best.dist = dist;
            best.along = a0 + t * (a1 - a0);
            best.tangent = roadNorm(d);
            best.side = roadCross(best.tangent, roadSub(p, q));
            best.beyond = beyond;
        }
    }
    return best;
}

}  // namespace

Roads::Roads(const Map& map, const DefDatabase& defs) : map_(map), defs_(defs) { loadDefs(); }

void Roads::loadDefs() {
    for (const DefId id : defs_.idsOfKind("Roads")) {
        const Def& d = defs_.get(id);
        if (d.flag("abstract")) continue;
        if (d.text("type") == "kind") {
            RoadKindInfo k;
            k.def = id;
            k.width = static_cast<float>(d.number("width", 7.0));
            k.lanes = static_cast<int>(d.number("lanes", 2.0));
            k.shoulder = static_cast<float>(d.number("shoulder", 0.0));
            k.pavement = static_cast<float>(d.number("pavement", 2.0));
            k.cornerRadius = static_cast<float>(d.number("cornerRadius", 6.0));
            k.speedKmh = static_cast<float>(d.number("speedKmh", 50.0));
            k.kerbs = d.flag("kerbs", true);
            k.footpath = d.flag("footpath", false);
            k.autoCrossings = d.flag("autoCrossings", true);
            k.centreLine = d.text("centreLine", "none");
            k.laneLine = d.text("laneLine", "none");
            k.edgeLine = d.text("edgeLine", "none");
            kinds_.push_back(std::move(k));
        } else if (d.text("type") == "surface") {
            RoadSurfaceInfo s;
            s.def = id;
            s.floor = defs_.idOf("Terrain", d.text("floor"));
            const std::string stuff = d.text("stuff");
            s.stuff = stuff.empty() ? DefId{} : defs_.idOf("Things", stuff);
            s.pavement = d.flag("pavement", false);
            s.look = d.text("look", d.defName());
            surfaces_.push_back(std::move(s));
        }
    }
}

const RoadKindInfo* Roads::kindInfo(DefId kind) const {
    for (const RoadKindInfo& k : kinds_) if (k.def == kind) return &k;
    return nullptr;
}

const RoadSurfaceInfo* Roads::surfaceInfo(DefId surface) const {
    for (const RoadSurfaceInfo& s : surfaces_) if (s.def == surface) return &s;
    return nullptr;
}

DefId Roads::kindByName(const std::string& name) const {
    const DefId id = defs_.idOf("Roads", name);
    return kindInfo(id) != nullptr ? id : DefId{};
}

DefId Roads::surfaceByName(const std::string& name) const {
    const DefId id = defs_.idOf("Roads", name);
    return surfaceInfo(id) != nullptr ? id : DefId{};
}

DefId Roads::defaultSurface(DefId kind) const {
    return kindInfo(kind) != nullptr ? surfaceByName(defs_.get(kind).text("surface")) : DefId{};
}

DefId Roads::defaultPavement(DefId kind) const {
    return kindInfo(kind) != nullptr ? surfaceByName(defs_.get(kind).text("pavementSurface")) : DefId{};
}

RoadVec Roads::snap(DefId kind, RoadVec p) const {
    const RoadKindInfo* k = kindInfo(kind);
    const bool odd = k != nullptr && (static_cast<int>(k->width + 0.5f) % 2) == 1;
    const float off = odd ? 0.5f : 0.0f;
    return RoadVec{std::floor(p.x - off + 0.5f) + off, std::floor(p.y - off + 0.5f) + off};
}

float Roads::halfWidth(const RoadSegment& s) const {
    const RoadKindInfo* k = kindInfo(s.kind);
    return k != nullptr ? k->width * 0.5f : 3.5f;
}

float Roads::pavementWidth(const RoadSegment& s) const {
    const RoadKindInfo* k = kindInfo(s.kind);
    return k != nullptr && s.pavement.valid() && !k->footpath ? k->pavement : 0.0f;
}

const RoadSegment* Roads::segment(int id) const {
    return id >= 0 && id < static_cast<int>(segments_.size()) && segments_[static_cast<size_t>(id)].from >= 0
               ? &segments_[static_cast<size_t>(id)]
               : nullptr;
}

const RoadNode* Roads::node(int id) const {
    return id >= 0 && id < static_cast<int>(nodes_.size()) ? &nodes_[static_cast<size_t>(id)] : nullptr;
}

int Roads::newNode(RoadVec at) {
    RoadNode n;
    n.id = static_cast<int>(nodes_.size());
    n.at = at;
    nodes_.push_back(std::move(n));
    return nodes_.back().id;
}

int Roads::nodeNear(RoadVec at, float reach) const {
    int best = -1;
    float bestD = reach;
    for (const RoadNode& n : nodes_) {
        if (n.segments.empty()) continue;
        const float d = roadLen(roadSub(n.at, at));
        if (d <= bestD) {
            bestD = d;
            best = n.id;
        }
    }
    return best;
}

bool Roads::nearSegment(RoadVec at, float reach, int& seg) const {
    float best = std::numeric_limits<float>::max();
    seg = -1;
    for (const RoadSegment& s : segments_) {
        if (s.from < 0) continue;
        const RoadNear n = roadNearest(s, at, 0.0f, s.length());
        if (n.dist <= halfWidth(s) + reach && n.dist < best) {
            best = n.dist;
            seg = s.id;
        }
    }
    return seg >= 0;
}

void Roads::buildLine(RoadSegment& s) const {
    s.line.clear();
    s.along.clear();
    s.controlLine.clear();
    const std::vector<RoadVec>& p = s.control;
    const size_t n = p.size();
    for (size_t i = 0; i + 1 < n; ++i) {
        const RoadVec p0 = i == 0 ? p[i] : p[i - 1];
        const RoadVec p1 = p[i];
        const RoadVec p2 = p[i + 1];
        const RoadVec p3 = i + 2 < n ? p[i + 2] : p[i + 1];
        const float chord = roadLen(roadSub(p2, p1));
        const int steps = std::clamp(static_cast<int>(chord / kSampleStep) + 1, 1, 4000);
        s.controlLine.push_back(static_cast<int>(s.line.size()));
        for (int k = 0; k < steps; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(steps);
            const float t2 = t * t;
            const float t3 = t2 * t;
            // Catmull-Rom (uniform): passes through every point dragged.
            const float a = -0.5f * t3 + t2 - 0.5f * t;
            const float b = 1.5f * t3 - 2.5f * t2 + 1.0f;
            const float c = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
            const float d = 0.5f * t3 - 0.5f * t2;
            s.line.push_back(RoadVec{a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y});
        }
    }
    s.controlLine.push_back(static_cast<int>(s.line.size()));
    s.line.push_back(p.back());
    s.along.resize(s.line.size(), 0.0f);
    for (size_t i = 1; i < s.line.size(); ++i) {
        s.along[i] = s.along[i - 1] + roadLen(roadSub(s.line[i], s.line[i - 1]));
    }
}

void Roads::buildNode(RoadNode& n) {
    n.area.clear();
    n.corners.clear();
    n.arms.clear();
    if (n.segments.empty()) return;
    struct Arm {
        int seg;
        bool atStart;
        RoadVec dir;
        float hw, pw, radius;
        float key;
        float trim = 0.0f;
    };
    std::vector<Arm> arms;
    for (const int id : n.segments) {
        const RoadSegment& s = segments_[static_cast<size_t>(id)];
        const bool atStart = s.from == n.id;
        // Away from the node along the road, from a point about 1.5 m out (the first bend's way).
        const float reach = std::min(1.5f, s.length() * 0.5f);
        RoadVec far = atStart ? s.line.back() : s.line.front();
        for (size_t k = 0; k < s.line.size(); ++k) {
            const size_t i = atStart ? k : s.line.size() - 1 - k;
            const float d = atStart ? s.along[i] : s.length() - s.along[i];
            if (d >= reach) {
                far = s.line[i];
                break;
            }
        }
        const RoadKindInfo* k = kindInfo(s.kind);
        Arm a{id, atStart, roadNorm(roadSub(far, n.at)), halfWidth(s), pavementWidth(s), k != nullptr ? k->cornerRadius : 4.0f, 0.0f};
        a.key = roadPseudoAngle(a.dir);
        arms.push_back(a);
    }
    std::sort(arms.begin(), arms.end(), [](const Arm& a, const Arm& b) { return a.key != b.key ? a.key < b.key : a.seg < b.seg; });
    for (const Arm& a : arms) n.arms.push_back(a.seg);

    if (arms.size() == 1) {
        // A dead end: the road ends in a half circle (a turning head), its kerb round it.
        const Arm& a = arms[0];
        RoadCorner c;
        const RoadVec left = roadAdd(n.at, roadMul(roadLeft(a.dir), a.hw));
        const RoadVec right = roadAdd(n.at, roadMul(roadRight(a.dir), a.hw));
        const RoadVec back = roadAdd(n.at, roadMul(a.dir, -a.hw));
        roadArc(n.at, left, back, c.kerb);
        std::vector<RoadVec> rest;
        roadArc(n.at, back, right, rest);
        c.kerb.insert(c.kerb.end(), rest.begin() + 1, rest.end());
        if (a.pw > 0.0f) {
            const float r = a.hw + a.pw;
            const RoadVec l2 = roadAdd(n.at, roadMul(roadLeft(a.dir), r));
            const RoadVec r2 = roadAdd(n.at, roadMul(roadRight(a.dir), r));
            const RoadVec b2 = roadAdd(n.at, roadMul(a.dir, -r));
            roadArc(n.at, l2, b2, c.outer);
            rest.clear();
            roadArc(n.at, b2, r2, rest);
            c.outer.insert(c.outer.end(), rest.begin() + 1, rest.end());
        }
        n.area = c.kerb;
        n.corners.push_back(std::move(c));
        RoadSegment& s = segments_[static_cast<size_t>(a.seg)];
        (a.atStart ? s.trimStart : s.trimEnd) = 0.0f;
        return;
    }

    // Each corner: arm A's left edge to the next arm B's right edge, rounded with the bigger of their corner radii.
    struct Corner {
        RoadVec ta, tb, centre;
        float r = 0.0f;
        bool fillet = false;
    };
    std::vector<Corner> corners(arms.size());
    for (size_t i = 0; i < arms.size(); ++i) {
        Arm& a = arms[i];
        Arm& b = arms[(i + 1) % arms.size()];
        Corner& c = corners[i];
        const float r = std::max(a.radius, b.radius);
        const float turn = roadCross(a.dir, b.dir);       // > 0: B is less than a half turn on from A
        const float ahead = roadDot(a.dir, b.dir);
        if (turn > 0.05f || (turn > -0.05f && ahead > 0.0f)) {
            float t = 0.0f;
            float s = 0.0f;
            const RoadVec pa = roadAdd(n.at, roadMul(roadLeft(a.dir), a.hw + r));
            const RoadVec pb = roadAdd(n.at, roadMul(roadRight(b.dir), b.hw + r));
            if (turn > 0.05f && roadMeet(pa, a.dir, pb, b.dir, t, s)) {
                t = std::max(t, 0.0f);
                s = std::max(s, 0.0f);
                c.centre = roadAdd(pa, roadMul(a.dir, t));
                c.ta = roadAdd(n.at, roadAdd(roadMul(roadLeft(a.dir), a.hw), roadMul(a.dir, t)));
                c.tb = roadAdd(n.at, roadAdd(roadMul(roadRight(b.dir), b.hw), roadMul(b.dir, s)));
                c.r = r;
                c.fillet = true;
                a.trim = std::max(a.trim, t);
                b.trim = std::max(b.trim, s);
                continue;
            }
        }
        c.fillet = false;  // the outside of a bend (or a straight run on): joined round the node later
    }
    // Arms keep clear of their segment's other end.
    for (Arm& a : arms) {
        const RoadSegment& s = segments_[static_cast<size_t>(a.seg)];
        a.trim = std::min(a.trim, std::max(0.0f, s.length() * 0.5f - 0.5f));
    }
    for (size_t i = 0; i < arms.size(); ++i) {
        const Arm& a = arms[i];
        const Arm& b = arms[(i + 1) % arms.size()];
        const Corner& k = corners[i];
        RoadCorner c;
        const RoadVec la = roadAdd(n.at, roadAdd(roadMul(roadLeft(a.dir), a.hw), roadMul(a.dir, a.trim)));
        const RoadVec rb = roadAdd(n.at, roadAdd(roadMul(roadRight(b.dir), b.hw), roadMul(b.dir, b.trim)));
        const bool walk = a.pw > 0.0f && b.pw > 0.0f;
        const float pw = std::min(a.pw, b.pw);
        if (k.fillet) {
            c.kerb.push_back(la);
            std::vector<RoadVec> arc;
            roadArc(k.centre, k.ta, k.tb, arc);
            for (const RoadVec& p : arc) {
                if (roadLen(roadSub(p, c.kerb.back())) > 0.05f) c.kerb.push_back(p);
            }
            if (roadLen(roadSub(rb, c.kerb.back())) > 0.05f) c.kerb.push_back(rb);
            if (walk) {
                const float ro = std::max(k.r - pw, 0.25f);
                const RoadVec oa = roadAdd(k.centre, roadMul(roadNorm(roadSub(k.ta, k.centre)), ro));
                const RoadVec ob = roadAdd(k.centre, roadMul(roadNorm(roadSub(k.tb, k.centre)), ro));
                c.outer.push_back(roadAdd(la, roadMul(roadLeft(a.dir), pw)));
                arc.clear();
                roadArc(k.centre, oa, ob, arc);
                for (const RoadVec& p : arc) c.outer.push_back(p);
                c.outer.push_back(roadAdd(rb, roadMul(roadRight(b.dir), pw)));
            }
        } else {
            // The outside of a bend. Untrimmed arms: round the node. Trimmed arms (the far side of a junction):
            // the two edges run on to where they meet, or straight across when they are in line.
            const RoadVec oa = roadAdd(la, roadMul(roadLeft(a.dir), pw));
            const RoadVec ob = roadAdd(rb, roadMul(roadRight(b.dir), pw));
            if (a.trim < 0.01f && b.trim < 0.01f) {
                roadArc(n.at, la, rb, c.kerb);
                if (walk) roadArc(n.at, oa, ob, c.outer);
            } else {
                const auto edge = [&](RoadVec p, RoadVec q, float trimA, float trimB, std::vector<RoadVec>& out) {
                    out.push_back(p);
                    float t = 0.0f;
                    float u = 0.0f;
                    const RoadVec back = roadMul(a.dir, -1.0f);
                    const RoadVec backB = roadMul(b.dir, -1.0f);
                    if (std::fabs(roadCross(a.dir, b.dir)) > 0.05f && roadMeet(p, back, q, backB, t, u) && t > 0.0f &&
                        u > 0.0f && t <= trimA + a.hw && u <= trimB + b.hw) {
                        out.push_back(roadAdd(p, roadMul(back, t)));
                    }
                    out.push_back(q);
                };
                edge(la, rb, a.trim, b.trim, c.kerb);
                if (walk) edge(oa, ob, a.trim, b.trim, c.outer);
            }
        }
        n.corners.push_back(std::move(c));
    }
    // The junction's carriageway: each arm's end (right then left), then the corner on to the next arm.
    for (size_t i = 0; i < arms.size(); ++i) {
        const Arm& a = arms[i];
        n.area.push_back(roadAdd(n.at, roadAdd(roadMul(roadRight(a.dir), a.hw), roadMul(a.dir, a.trim))));
        for (const RoadVec& p : n.corners[i].kerb) {
            if (n.area.empty() || roadLen(roadSub(p, n.area.back())) > 0.05f) n.area.push_back(p);
        }
    }
    if (arms.size() == 2 && corners[0].fillet == false && corners[1].fillet == false) {
        // A straight run on: no area of its own.
        n.area.clear();
    }
    for (const Arm& a : arms) {
        RoadSegment& s = segments_[static_cast<size_t>(a.seg)];
        (a.atStart ? s.trimStart : s.trimEnd) = a.trim;
    }
}

void Roads::rebuild() {
    liveSegments_ = 0;
    for (RoadSegment& s : segments_) {
        if (s.from < 0) continue;
        ++liveSegments_;
        buildLine(s);
        s.trimStart = 0.0f;
        s.trimEnd = 0.0f;
    }
    for (RoadNode& n : nodes_) buildNode(n);
    // Junction crossings: a zebra on each arm that has pavements on both sides, just clear of the junction.
    for (RoadSegment& s : segments_) {
        s.autoCrossings.clear();
        if (s.from < 0) continue;
        const RoadKindInfo* k = kindInfo(s.kind);
        if (k == nullptr || !k->autoCrossings || !s.pavement.valid()) continue;
        const float c = kCrossingWidth * 0.5f + 0.5f;
        if (nodes_[static_cast<size_t>(s.from)].segments.size() >= 3 && s.trimStart + c * 2.0f < s.length() * 0.5f) {
            s.autoCrossings.push_back(s.trimStart + c);
        }
        if (nodes_[static_cast<size_t>(s.to)].segments.size() >= 3 && s.trimEnd + c * 2.0f < s.length() * 0.5f) {
            s.autoCrossings.push_back(s.length() - s.trimEnd - c);
        }
    }
    rasterise();
    ++changes_;
}

void Roads::rasterise() {
    const size_t cells = static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height());
    if (liveSegments_ == 0) {
        zone_.clear();
        owner_.clear();
        nodeOf_.clear();
        walkCost_.clear();
        for (RoadSegment& s : segments_) s.cells = 0;
        return;
    }
    zone_.assign(cells, 0);
    owner_.assign(cells, -1);
    nodeOf_.assign(cells, -1);
    const int w = map_.width();
    const int h = map_.height();
    const auto box = [&](const std::vector<RoadVec>& pts, float grow, int& x0, int& y0, int& x1, int& y1) {
        float minX = std::numeric_limits<float>::max(), minY = minX, maxX = -minX, maxY = -minX;
        for (const RoadVec& p : pts) {
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
        }
        x0 = std::max(0, static_cast<int>(std::floor(minX - grow)));
        y0 = std::max(0, static_cast<int>(std::floor(minY - grow)));
        x1 = std::min(w - 1, static_cast<int>(std::floor(maxX + grow)));
        y1 = std::min(h - 1, static_cast<int>(std::floor(maxY + grow)));
    };
    // Junctions first: their area is carriageway, the corners' pavements pavement.
    for (const RoadNode& n : nodes_) {
        if (n.segments.size() < 2 || n.area.size() < 3) continue;
        std::vector<RoadVec> outer;  // the area with each walkable corner swapped for its pavement's back
        for (size_t i = 0; i < n.corners.size(); ++i) {
            const RoadCorner& c = n.corners[i];
            const std::vector<RoadVec>& use = c.outer.empty() ? c.kerb : c.outer;
            outer.insert(outer.end(), use.begin(), use.end());
        }
        int x0, y0, x1, y1;
        box(outer.size() >= 3 ? outer : n.area, 0.5f, x0, y0, x1, y1);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const RoadVec p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
                const size_t i = static_cast<size_t>(y * w + x);
                uint8_t z = 0;
                if (roadInside(n.area, p)) {
                    z = static_cast<uint8_t>(RoadZone::Carriageway);
                } else if (outer.size() >= 3 && roadInside(outer, p)) {
                    z = static_cast<uint8_t>(RoadZone::Pavement);
                }
                if (z == 0 || (zone_[i] != 0 && zone_[i] <= z)) continue;  // carriageway wins over pavement
                zone_[i] = z;
                nodeOf_[i] = n.id;
                // The arm whose end is nearest owns it (a junction's cells count to the roads that meet there).
                float best = std::numeric_limits<float>::max();
                for (const int id : n.segments) {
                    const RoadSegment& s = segments_[static_cast<size_t>(id)];
                    if (z == static_cast<uint8_t>(RoadZone::Pavement) && !s.pavement.valid()) continue;
                    const RoadNear near = roadNearest(s, p, 0.0f, s.length());
                    if (near.dist < best) {
                        best = near.dist;
                        owner_[i] = id;
                    }
                }
            }
        }
    }
    for (RoadSegment& s : segments_) {
        if (s.from < 0) continue;
        const RoadKindInfo* k = kindInfo(s.kind);
        const float hw = halfWidth(s);
        const float pw = pavementWidth(s);
        const float a = s.trimStart;
        const float b = s.length() - s.trimEnd;
        if (b - a < 0.01f) continue;
        const bool roundStart = nodes_[static_cast<size_t>(s.from)].segments.size() == 1;
        const bool roundEnd = nodes_[static_cast<size_t>(s.to)].segments.size() == 1;
        int x0, y0, x1, y1;
        box(s.line, hw + pw + 1.0f, x0, y0, x1, y1);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const RoadVec p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
                const RoadNear near = roadNearest(s, p, a, b);
                if (near.dist > hw + pw) continue;
                if (near.beyond) {
                    // Past a trimmed end: the junction's; a dead end is rounded (its turning head).
                    const bool atStart = near.along <= a + 1.0e-3f;
                    if (!(atStart ? roundStart : roundEnd)) continue;
                }
                const size_t i = static_cast<size_t>(y * w + x);
                if (nodeOf_[i] >= 0 && zone_[i] == static_cast<uint8_t>(RoadZone::Carriageway)) continue;
                uint8_t z;
                if (near.dist <= hw) {
                    z = static_cast<uint8_t>(k != nullptr && k->footpath ? RoadZone::Pavement : RoadZone::Carriageway);
                    if (z == static_cast<uint8_t>(RoadZone::Carriageway)) {
                        for (const std::vector<float>* list : {&s.crossings, &s.autoCrossings}) {
                            for (const float c : *list) {
                                if (std::fabs(near.along - c) <= kCrossingWidth * 0.5f) z = static_cast<uint8_t>(RoadZone::Crossing);
                            }
                        }
                    }
                } else {
                    z = static_cast<uint8_t>(RoadZone::Pavement);
                }
                const uint8_t was = zone_[i];
                const bool carriageway = z != static_cast<uint8_t>(RoadZone::Pavement);
                const bool wasCarriageway = was != 0 && was != static_cast<uint8_t>(RoadZone::Pavement);
                if (was != 0 && (wasCarriageway || !carriageway)) {
                    if (!(wasCarriageway && carriageway && z == static_cast<uint8_t>(RoadZone::Crossing))) continue;
                }
                zone_[i] = z;
                owner_[i] = s.id;
            }
        }
    }
    walkCost_.assign(cells, 0);
    for (RoadSegment& s : segments_) s.cells = 0;
    for (size_t i = 0; i < cells; ++i) {
        if (zone_[i] == 0) continue;
        if (owner_[i] >= 0) ++segments_[static_cast<size_t>(owner_[i])].cells;
        int cost = zone_[i] == static_cast<uint8_t>(RoadZone::Carriageway) ? kCarriagewayCost : 0;
        if (!crater_.empty() && crater_[i] == 1) cost += kCraterCost;
        walkCost_[i] = static_cast<uint8_t>(std::min(cost, 255));
    }
}

int Roads::index(CellPos c) const { return map_.index(c); }

bool Roads::hasCell(CellPos c) const {
    return !zone_.empty() && map_.onGround(c) && zone_[static_cast<size_t>(index(c))] != 0;
}

RoadZone Roads::zoneAt(CellPos c) const {
    return hasCell(c) ? static_cast<RoadZone>(zone_[static_cast<size_t>(index(c))]) : RoadZone::None;
}

int Roads::segmentAt(CellPos c) const { return hasCell(c) ? owner_[static_cast<size_t>(index(c))] : -1; }
int Roads::nodeAt(CellPos c) const { return hasCell(c) ? nodeOf_[static_cast<size_t>(index(c))] : -1; }

DefId Roads::floorWanted(CellPos c, DefId* stuff) const {
    if (stuff != nullptr) *stuff = DefId{};
    const RoadZone z = zoneAt(c);
    const RoadSegment* s = segment(segmentAt(c));
    if (z == RoadZone::None || s == nullptr) return DefId{};
    const RoadSurfaceInfo* info = surfaceInfo(z == RoadZone::Pavement && s->pavement.valid() ? s->pavement : s->surface);
    if (info == nullptr) return DefId{};
    if (stuff != nullptr) *stuff = info->stuff;
    return info->floor;
}

std::vector<int> Roads::cells() const {
    std::vector<int> out;
    for (size_t i = 0; i < zone_.size(); ++i) if (zone_[i] != 0) out.push_back(static_cast<int>(i));
    return out;
}

std::vector<int> Roads::cellsOf(int segment) const {
    std::vector<int> out;
    for (size_t i = 0; i < zone_.size(); ++i) if (zone_[i] != 0 && owner_[i] == segment) out.push_back(static_cast<int>(i));
    return out;
}

bool Roads::nodeComplete(int id) const {
    const RoadNode* n = node(id);
    if (n == nullptr || n->segments.empty()) return false;
    for (const int s : n->segments) {
        if (!segments_[static_cast<size_t>(s)].complete()) return false;
    }
    return true;
}

bool Roads::drawnAsRoad(CellPos c) const {
    if (!hasCell(c)) return false;
    const size_t i = static_cast<size_t>(index(c));
    if (!crater_.empty() && crater_[i] != 0) return false;
    const RoadSegment* s = segment(owner_[i]);
    if (s == nullptr || !s->complete()) return false;
    return nodeOf_[i] < 0 || nodeComplete(nodeOf_[i]);
}

float Roads::raiseAt(CellPos c) const {
    if (zoneAt(c) != RoadZone::Pavement || !drawnAsRoad(c)) return 0.0f;
    const RoadSegment* s = segment(owner_[static_cast<size_t>(index(c))]);
    const RoadKindInfo* k = s != nullptr ? kindInfo(s->kind) : nullptr;
    return k != nullptr && k->kerbs && !k->footpath ? kKerbHeight : 0.0f;
}

int Roads::split(int id, RoadVec at) {
    RoadSegment& s = segments_[static_cast<size_t>(id)];
    const RoadNear near = roadNearest(s, at, 0.0f, s.length());
    if (near.along < 2.0f || near.along > s.length() - 2.0f) return -1;
    // The line point nearest the cut.
    size_t cut = 0;
    float best = std::numeric_limits<float>::max();
    for (size_t i = 0; i < s.line.size(); ++i) {
        const float d = std::fabs(s.along[i] - near.along);
        if (d < best) {
            best = d;
            cut = i;
        }
    }
    // The junction sits on the road's own grid (cell middles for odd widths) at the foot of the cut.
    const RoadVec foot{at.x + near.side * near.tangent.y, at.y - near.side * near.tangent.x};
    const RoadVec point = snap(s.kind, foot);
    const float cutAlong = s.along[cut];
    const int node = newNode(point);
    RoadSegment b;
    b.id = static_cast<int>(segments_.size());
    RoadSegment& a = segments_[static_cast<size_t>(id)];  // (no reallocation before the push below)
    b.from = node;
    b.to = a.to;
    b.kind = a.kind;
    b.surface = a.surface;
    b.pavement = a.pavement;
    b.autoRepair = a.autoRepair;
    std::vector<RoadVec> first{a.control.front()};
    b.control.push_back(point);
    for (size_t k = 1; k + 1 < a.control.size(); ++k) {
        const int li = a.controlLine[k];
        if (static_cast<size_t>(li) < cut - std::min<size_t>(cut, 1)) {
            first.push_back(a.control[k]);
        } else if (static_cast<size_t>(li) > cut + 1) {
            b.control.push_back(a.control[k]);
        }
    }
    first.push_back(point);
    b.control.push_back(a.control.back());
    for (const float c : a.crossings) {
        if (c > cutAlong) b.crossings.push_back(c - cutAlong);
    }
    std::erase_if(a.crossings, [&](float c) { return c > cutAlong; });
    a.control = std::move(first);
    RoadNode& oldEnd = nodes_[static_cast<size_t>(a.to)];
    std::replace(oldEnd.segments.begin(), oldEnd.segments.end(), id, b.id);
    std::sort(oldEnd.segments.begin(), oldEnd.segments.end());  // as a loaded game has them: the first of equals owns a cell
    a.to = node;
    nodes_[static_cast<size_t>(node)].segments = {id, b.id};
    buildLine(a);
    buildLine(b);
    segments_.push_back(std::move(b));
    return node;
}

int Roads::add(DefId kind, DefId surface, DefId pavement, const std::vector<RoadVec>& points, std::string& error) {
    const RoadKindInfo* k = kindInfo(kind);
    const RoadSurfaceInfo* sf = surfaceInfo(surface);
    if (k == nullptr) {
        error = "unknown road kind";
        return -1;
    }
    if (sf == nullptr || sf->pavement != k->footpath) {
        error = k->footpath ? "a footpath takes a pavement surface" : "a road takes a road surface (asphalt, concrete, cobbles or gravel)";
        return -1;
    }
    if (pavement.valid()) {
        const RoadSurfaceInfo* pv = surfaceInfo(pavement);
        if (pv == nullptr || !pv->pavement) {
            error = "that is not a pavement surface";
            return -1;
        }
        if (k->footpath || k->pavement <= 0.0f) pavement = DefId{};
    }
    std::vector<RoadVec> pts;
    for (const RoadVec& raw : points) {
        const RoadVec p = snap(kind, raw);
        if (p.x < 0.0f || p.y < 0.0f || p.x > static_cast<float>(map_.width()) || p.y > static_cast<float>(map_.height())) {
            error = "the road runs off the map";
            return -1;
        }
        if (pts.empty() || roadLen(roadSub(p, pts.back())) > 0.25f) pts.push_back(p);
    }
    float length = 0.0f;
    for (size_t i = 1; i < pts.size(); ++i) length += roadLen(roadSub(pts[i], pts[i - 1]));
    if (pts.size() < 2 || length < 2.0f) {
        error = "a road must be at least 2 m long";
        return -1;
    }
    const auto endNode = [&](RoadVec p) {
        int n = nodeNear(p, kNodeReach);
        if (n < 0) {
            int seg = -1;
            if (nearSegment(p, 0.5f, seg)) n = split(seg, p);
        }
        return n >= 0 ? n : newNode(p);
    };
    const int from = endNode(pts.front());
    const int to = endNode(pts.back());
    if (from == to) {
        error = "a road can't end where it starts";
        if (nodes_[static_cast<size_t>(from)].segments.empty()) nodes_.pop_back();
        return -1;
    }
    pts.front() = nodes_[static_cast<size_t>(from)].at;
    pts.back() = nodes_[static_cast<size_t>(to)].at;
    RoadSegment s;
    s.id = static_cast<int>(segments_.size());
    s.from = from;
    s.to = to;
    s.kind = kind;
    s.surface = surface;
    s.pavement = pavement;
    s.control = std::move(pts);
    nodes_[static_cast<size_t>(from)].segments.push_back(s.id);
    nodes_[static_cast<size_t>(to)].segments.push_back(s.id);
    segments_.push_back(std::move(s));
    rebuild();
    return segments_.back().id;
}

bool Roads::remove(int id) {
    if (segment(id) == nullptr) return false;
    RoadSegment& s = segments_[static_cast<size_t>(id)];
    for (const int n : {s.from, s.to}) {
        std::erase(nodes_[static_cast<size_t>(n)].segments, id);
    }
    s = RoadSegment{};  // nothing of it stays, as in a loaded game; the number is not used again
    s.id = id;
    rebuild();
    return true;
}

bool Roads::addCrossing(int id, RoadVec at, std::string& error) {
    if (segment(id) == nullptr) {
        error = "no such road";
        return false;
    }
    RoadSegment& s = segments_[static_cast<size_t>(id)];
    const RoadKindInfo* k = kindInfo(s.kind);
    if (k == nullptr || k->footpath || k->lanes == 0) {
        error = "a footpath has no crossings";
        return false;
    }
    const RoadNear near = roadNearest(s, at, s.trimStart, s.length() - s.trimEnd);
    if (near.dist > halfWidth(s) + 1.0f) {
        error = "that is not on the road";
        return false;
    }
    for (const float c : s.crossings) {
        if (std::fabs(c - near.along) < kCrossingWidth) {
            error = "there is a crossing there already";
            return false;
        }
    }
    s.crossings.push_back(near.along);
    std::sort(s.crossings.begin(), s.crossings.end());
    rebuild();
    return true;
}

void Roads::setAutoRepair(int id, bool on) {
    if (segment(id) != nullptr) segments_[static_cast<size_t>(id)].autoRepair = on;
}

RoadLane Roads::laneAt(RoadVec p) const {
    RoadLane out;
    const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
    const RoadZone z = zoneAt(c);
    if (z != RoadZone::Carriageway && z != RoadZone::Crossing) return out;
    const RoadSegment* s = segment(segmentAt(c));
    const RoadKindInfo* k = s != nullptr ? kindInfo(s->kind) : nullptr;
    if (s == nullptr || k == nullptr || k->lanes == 0) return out;
    const RoadNear near = roadNearest(*s, p, 0.0f, s->length());
    out.segment = s->id;
    out.forward = near.side <= 0.0f;  // right-hand traffic: the right of the line goes from -> to
    out.heading = out.forward ? near.tangent : roadMul(near.tangent, -1.0f);
    out.speedKmh = k->speedKmh;
    const int perSide = std::max(1, k->lanes / 2);
    const float laneW = k->lanes >= 2 ? (k->width - 2.0f * k->shoulder) / static_cast<float>(k->lanes) : k->width * 0.5f;
    out.lane = std::clamp(static_cast<int>(std::fabs(near.side) / laneW), 0, perSide - 1);
    return out;
}

std::vector<RoadVec> Roads::lanePath(int id, bool forward, int lane) const {
    std::vector<RoadVec> out;
    const RoadSegment* s = segment(id);
    const RoadKindInfo* k = s != nullptr ? kindInfo(s->kind) : nullptr;
    if (s == nullptr || k == nullptr || s->line.size() < 2) return out;
    const float laneW = k->lanes >= 2 ? (k->width - 2.0f * k->shoulder) / static_cast<float>(k->lanes) : k->width * 0.5f;
    const int perSide = std::max(1, k->lanes / 2);
    const float offset = k->lanes >= 2 ? (static_cast<float>(std::clamp(lane, 0, perSide - 1)) + 0.5f) * laneW : laneW * 0.5f;
    for (size_t i = 0; i < s->line.size(); ++i) {
        const RoadVec a = s->line[i > 0 ? i - 1 : i];
        const RoadVec b = s->line[i + 1 < s->line.size() ? i + 1 : i];
        const RoadVec t = roadNorm(roadSub(b, a));
        // The right of the direction of travel.
        out.push_back(roadAdd(s->line[i], roadMul(forward ? roadRight(t) : roadLeft(t), offset)));
    }
    if (!forward) std::reverse(out.begin(), out.end());
    return out;
}

bool Roads::route(RoadVec from, RoadVec to, std::vector<RoadVec>& out) const {
    out.clear();
    const auto onto = [&](RoadVec p, int& seg, float& along) {
        seg = -1;
        float best = std::numeric_limits<float>::max();
        for (const RoadSegment& s : segments_) {
            if (s.from < 0) continue;
            const RoadKindInfo* k = kindInfo(s.kind);
            if (k == nullptr || k->lanes == 0) continue;
            const RoadNear n = roadNearest(s, p, 0.0f, s.length());
            if (n.dist <= halfWidth(s) + 2.0f && n.dist < best) {
                best = n.dist;
                seg = s.id;
                along = n.along;
            }
        }
        return seg >= 0;
    };
    int sa = -1, sb = -1;
    float aa = 0.0f, ab = 0.0f;
    if (!onto(from, sa, aa) || !onto(to, sb, ab)) return false;
    const auto cutPath = [&](int seg, bool forward, float a0, float a1) {
        // The lane line between a0 and a1 metres along the segment (from-to measure).
        const RoadSegment& s = segments_[static_cast<size_t>(seg)];
        std::vector<RoadVec> lane = lanePath(seg, forward, 0);
        std::vector<RoadVec> part;
        for (size_t i = 0; i < lane.size(); ++i) {
            const float al = forward ? s.along[i] : s.length() - s.along[i];
            const float lo = forward ? a0 : s.length() - a0;
            const float hi = forward ? a1 : s.length() - a1;
            if (al >= std::min(lo, hi) - 1.0e-3f && al <= std::max(lo, hi) + 1.0e-3f) part.push_back(lane[i]);
        }
        out.insert(out.end(), part.begin(), part.end());
    };
    if (sa == sb) {
        cutPath(sa, ab >= aa, aa, ab);
        return !out.empty();
    }
    // Dijkstra over the nodes, from both ends of the start segment.
    const size_t nn = nodes_.size();
    std::vector<float> dist(nn, std::numeric_limits<float>::max());
    std::vector<int> viaSeg(nn, -1), prev(nn, -1);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    const RoadSegment& s0 = segments_[static_cast<size_t>(sa)];
    dist[static_cast<size_t>(s0.from)] = aa;
    dist[static_cast<size_t>(s0.to)] = s0.length() - aa;
    open.push({aa, s0.from});
    open.push({s0.length() - aa, s0.to});
    while (!open.empty()) {
        const auto [d, n] = open.top();
        open.pop();
        if (d > dist[static_cast<size_t>(n)]) continue;
        for (const int id : nodes_[static_cast<size_t>(n)].segments) {
            if (id == sa) continue;
            const RoadSegment& s = segments_[static_cast<size_t>(id)];
            const RoadKindInfo* k = kindInfo(s.kind);
            if (k == nullptr || k->lanes == 0) continue;
            const int m = s.from == n ? s.to : s.from;
            const float nd = d + s.length();
            if (nd < dist[static_cast<size_t>(m)]) {
                dist[static_cast<size_t>(m)] = nd;
                viaSeg[static_cast<size_t>(m)] = id;
                prev[static_cast<size_t>(m)] = n;
                open.push({nd, m});
            }
        }
    }
    const RoadSegment& s1 = segments_[static_cast<size_t>(sb)];
    const float viaFrom = dist[static_cast<size_t>(s1.from)] + ab;
    const float viaTo = dist[static_cast<size_t>(s1.to)] + (s1.length() - ab);
    const int last = viaFrom <= viaTo ? s1.from : s1.to;
    if (dist[static_cast<size_t>(last)] == std::numeric_limits<float>::max()) return false;
    std::vector<std::pair<int, int>> chain;  // (segment, node entered from)
    for (int n = last; viaSeg[static_cast<size_t>(n)] >= 0; n = prev[static_cast<size_t>(n)]) {
        chain.push_back({viaSeg[static_cast<size_t>(n)], prev[static_cast<size_t>(n)]});
    }
    std::reverse(chain.begin(), chain.end());
    const int first = chain.empty() ? last : chain.front().second;
    cutPath(sa, first == s0.to, aa, first == s0.to ? s0.length() : 0.0f);
    for (const auto& [id, enter] : chain) {
        const RoadSegment& s = segments_[static_cast<size_t>(id)];
        cutPath(id, enter == s.from, 0.0f, s.length());
    }
    cutPath(sb, last == s1.from, last == s1.from ? 0.0f : s1.length(), ab);
    return !out.empty();
}

std::vector<CellPos> Roads::blast(float x, float y, float radius, bool cratering, uint32_t seed) {
    std::vector<CellPos> gone;
    if (zone_.empty() || radius <= 0.0f) return gone;
    const size_t cells = zone_.size();
    if (scorch_.empty()) scorch_.assign(cells, 0);
    if (wear_.empty()) wear_.assign(cells, 0);
    const int w = map_.width();
    const int h = map_.height();
    const float reach = radius * 1.5f;
    bool changed = false;
    for (int cy = std::max(0, static_cast<int>(y - reach)); cy <= std::min(h - 1, static_cast<int>(y + reach)); ++cy) {
        for (int cx = std::max(0, static_cast<int>(x - reach)); cx <= std::min(w - 1, static_cast<int>(x + reach)); ++cx) {
            const size_t i = static_cast<size_t>(cy * w + cx);
            if (zone_[i] == 0) continue;
            const float d = roadLen(RoadVec{static_cast<float>(cx) + 0.5f - x, static_cast<float>(cy) + 0.5f - y});
            if (d <= radius) {
                const int s = static_cast<int>(255.0f * (1.0f - 0.6f * d / radius));
                scorch_[i] = static_cast<uint8_t>(std::max<int>(scorch_[i], s));
                changed = true;
            }
            if (cratering && d <= reach) {
                const int add = static_cast<int>(150.0f * (1.0f - d / reach));
                wear_[i] = static_cast<uint8_t>(std::min(255, wear_[i] + add));
                changed = true;
            }
        }
    }
    const CellPos mid{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (cratering && hasCell(mid) && !crateredAt(mid)) {
        const int size = radius < 2.5f ? 1 : radius < 4.5f ? 3 : 5;
        if (crater_.empty()) crater_.assign(cells, 0);
        if (patched_.empty()) patched_.assign(cells, 0);
        const int half = size / 2;
        for (int dy = -half; dy <= half; ++dy) {
            for (int dx = -half; dx <= half; ++dx) {
                const CellPos c{mid.x + dx, mid.y + dy, 0};
                if (!hasCell(c)) continue;
                const size_t i = static_cast<size_t>(index(c));
                const bool counted = crater_[i] == 1;  // under the edge of an older crater: its cost is in already
                crater_[i] = 1;
                patched_[i] = 0;
                if (!counted) walkCost_[i] = static_cast<uint8_t>(std::min(255, walkCost_[i] + kCraterCost));
                gone.push_back(c);
            }
        }
        craters_.push_back(RoadCrater{mid, size, seed});
        changed = true;
    }
    if (changed) ++damageChanges_;
    return gone;
}

uint8_t Roads::wearAt(CellPos c) const { return hasCell(c) && !wear_.empty() ? wear_[static_cast<size_t>(index(c))] : 0; }
uint8_t Roads::scorchAt(CellPos c) const { return hasCell(c) && !scorch_.empty() ? scorch_[static_cast<size_t>(index(c))] : 0; }
bool Roads::crateredAt(CellPos c) const { return hasCell(c) && !crater_.empty() && crater_[static_cast<size_t>(index(c))] == 1; }
bool Roads::patchedAt(CellPos c) const { return hasCell(c) && !patched_.empty() && patched_[static_cast<size_t>(index(c))] != 0; }

void Roads::relaid(CellPos c) {
    if (!hasCell(c)) return;
    const size_t i = static_cast<size_t>(index(c));
    const bool was = !crater_.empty() && crater_[i] != 0;
    if (!was) return;
    if (!crater_.empty() && crater_[i] != 0) {
        if (crater_[i] == 1) walkCost_[i] = static_cast<uint8_t>(std::max(0, walkCost_[i] - kCraterCost));
        crater_[i] = 0;
    }
    if (!wear_.empty()) wear_[i] = 0;
    if (!scorch_.empty()) scorch_[i] = 0;
    if (patched_.empty()) patched_.assign(zone_.size(), 0);
    patched_[i] = 1;
    // A crater is gone once none of its cells is still broken.
    std::erase_if(craters_, [&](const RoadCrater& k) {
        const int half = k.size / 2;
        for (int dy = -half; dy <= half; ++dy) {
            for (int dx = -half; dx <= half; ++dx) {
                if (crateredAt(CellPos{k.cell.x + dx, k.cell.y + dy, 0})) return false;
            }
        }
        return true;
    });
    ++damageChanges_;
}

void Roads::markDug(CellPos c) {
    if (!hasCell(c)) return;
    if (crater_.empty()) crater_.assign(zone_.size(), 0);
    if (crater_[static_cast<size_t>(index(c))] == 0) crater_[static_cast<size_t>(index(c))] = 2;
    ++damageChanges_;
}

std::vector<int> Roads::brokenCells() const {
    std::vector<int> out;
    for (size_t i = 0; i < crater_.size(); ++i) if (crater_[i] != 0 && i < zone_.size() && zone_[i] != 0) out.push_back(static_cast<int>(i));
    return out;
}

std::vector<int> Roads::needingRepair(int id, int wear) const {
    std::vector<int> out;
    for (size_t i = 0; i < zone_.size(); ++i) {
        if (zone_[i] == 0 || owner_[i] != id) continue;
        const bool broken = !crater_.empty() && crater_[i] != 0;
        const bool cracked = !wear_.empty() && wear_[i] >= wear;
        if (broken || cracked) out.push_back(static_cast<int>(i));
    }
    return out;
}

void Roads::weather() {
    bool changed = false;
    for (uint8_t& s : scorch_) {
        if (s > 0) {
            s = static_cast<uint8_t>(std::max(0, s - 4));
            changed = true;
        }
    }
    if (changed) ++damageChanges_;
}

void Roads::hashState(StateHasher& h) const {
    if (segments_.empty() && nodes_.empty()) return;  // hashes as before roads were built
    h.add(static_cast<uint64_t>(nodes_.size()));
    for (const RoadNode& n : nodes_) {
        h.add(n.at.x);
        h.add(n.at.y);
        h.add(static_cast<uint64_t>(n.segments.size()));
    }
    h.add(static_cast<uint64_t>(segments_.size()));
    for (const RoadSegment& s : segments_) {
        h.add(s.from);
        h.add(s.to);
        h.add(s.kind.value);
        h.add(s.surface.value);
        h.add(s.pavement.value);
        h.add(s.autoRepair);
        for (const RoadVec& p : s.control) {
            h.add(p.x);
            h.add(p.y);
        }
        for (const float c : s.crossings) h.add(c);
    }
    // Only the cells with damage, and which: a layer nobody has marked yet may be empty here and full of noughts in a loaded
    // game, or the other way round.
    uint64_t damage = 0;
    const auto layer = [&](const std::vector<uint8_t>& marks) {
        for (size_t i = 0; i < marks.size(); ++i) {
            damage = marks[i] != 0 ? (damage * 31u + i) * 31u + marks[i] : damage;
        }
        damage = damage * 37u + 1u;
    };
    layer(wear_);
    layer(scorch_);
    layer(crater_);
    h.add(damage);
    h.add(static_cast<uint64_t>(craters_.size()));
}

Roads::Saved Roads::save() const {
    Saved out;
    for (const RoadNode& n : nodes_) out.nodes.push_back(n.at);
    for (const RoadSegment& s : segments_) {
        SavedSegment v;
        if (s.from >= 0) {
            v.kind = defs_.get(s.kind).defName();
            v.surface = defs_.get(s.surface).defName();
            v.pavement = s.pavement.valid() ? defs_.get(s.pavement).defName() : std::string();
            v.from = s.from;
            v.to = s.to;
            v.control = s.control;
            v.crossings = s.crossings;
            v.autoRepair = s.autoRepair;
        }
        out.segments.push_back(std::move(v));
    }
    for (size_t i = 0; i < wear_.size(); ++i) if (wear_[i] != 0) out.wear.push_back({static_cast<int>(i), wear_[i]});
    for (size_t i = 0; i < scorch_.size(); ++i) if (scorch_[i] != 0) out.scorch.push_back({static_cast<int>(i), scorch_[i]});
    for (size_t i = 0; i < patched_.size(); ++i) if (patched_[i] != 0) out.patched.push_back(static_cast<int>(i));
    for (size_t i = 0; i < crater_.size(); ++i) if (crater_[i] != 0) out.broken.push_back({static_cast<int>(i), crater_[i]});
    out.craters = craters_;
    return out;
}

bool Roads::restore(const Saved& saved, std::string& error) {
    nodes_.clear();
    segments_.clear();
    wear_.clear();
    scorch_.clear();
    crater_.clear();
    patched_.clear();
    craters_.clear();
    for (const RoadVec& p : saved.nodes) newNode(p);
    for (const SavedSegment& v : saved.segments) {
        RoadSegment s;
        s.id = static_cast<int>(segments_.size());
        if (v.from >= 0) {
            s.kind = kindByName(v.kind);
            s.surface = surfaceByName(v.surface);
            s.pavement = v.pavement.empty() ? DefId{} : surfaceByName(v.pavement);
            if (!s.kind.valid() || !s.surface.valid() || v.from >= static_cast<int>(nodes_.size()) ||
                v.to >= static_cast<int>(nodes_.size()) || v.to < 0 || v.control.size() < 2) {
                error = "the save file has a bad road (" + v.kind + ")";
                return false;
            }
            s.from = v.from;
            s.to = v.to;
            s.control = v.control;
            s.crossings = v.crossings;
            s.autoRepair = v.autoRepair;
            nodes_[static_cast<size_t>(s.from)].segments.push_back(s.id);
            nodes_[static_cast<size_t>(s.to)].segments.push_back(s.id);
        }
        segments_.push_back(std::move(s));
    }
    const size_t cells = static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height());
    const auto fill = [&](std::vector<uint8_t>& layer, int i, uint8_t v) {
        if (i < 0 || static_cast<size_t>(i) >= cells) return false;
        if (layer.empty()) layer.assign(cells, 0);
        layer[static_cast<size_t>(i)] = v;
        return true;
    };
    for (const auto& [i, v] : saved.wear) if (!fill(wear_, i, v)) { error = "the save file has a road cell off the map"; return false; }
    for (const auto& [i, v] : saved.scorch) if (!fill(scorch_, i, v)) { error = "the save file has a road cell off the map"; return false; }
    for (const int i : saved.patched) if (!fill(patched_, i, 1)) { error = "the save file has a road cell off the map"; return false; }
    for (const auto& [i, v] : saved.broken) if (!fill(crater_, i, v)) { error = "the save file has a road cell off the map"; return false; }
    craters_ = saved.craters;
    rebuild();
    rasterise();  // walking costs with the craters
    return true;
}

}  // namespace colony
