#include "ColonySim/Solids.h"

#include "ColonySim/Cover.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

// A twelve-sided ring for round parts (cos, sin of 0, 30, ... 330 degrees), written out so every machine gets the same bits.
constexpr float kSolidRing[12][2] = {{1.0f, 0.0f},        {0.8660254f, 0.5f},  {0.5f, 0.8660254f},  {0.0f, 1.0f},
                                     {-0.5f, 0.8660254f}, {-0.8660254f, 0.5f}, {-1.0f, 0.0f},       {-0.8660254f, -0.5f},
                                     {-0.5f, -0.8660254f}, {0.0f, -1.0f},       {0.5f, -0.8660254f}, {0.8660254f, -0.5f}};
// A drawn round part's ring is inside the true circle by cos(15 degrees); the hull goes round the circle instead.
constexpr float kSolidRingOut = 1.0352762f;

float solidCross(float ox, float oy, float ax, float ay, float bx, float by) {
    return (ax - ox) * (by - oy) - (ay - oy) * (bx - ox);
}

void solidAddBox(SolidShape& shape, float x0, float y0, float x1, float y1, float z0, float z1) {
    SolidHull hull;
    for (const float z : {z0, z1}) {
        for (const float y : {y0, y1}) {
            for (const float x : {x0, x1}) {
                hull.xyz.insert(hull.xyz.end(), {x, y, z});
            }
        }
    }
    shape.hulls.push_back(std::move(hull));
}

void solidAddRound(SolidShape& shape, float cx, float cy, float rx, float ry, float z0, float z1, bool cone) {
    SolidHull hull;
    for (const auto& r : kSolidRing) {
        hull.xyz.insert(hull.xyz.end(), {cx + r[0] * rx * kSolidRingOut, cy + r[1] * ry * kSolidRingOut, z0});
        if (!cone) {
            hull.xyz.insert(hull.xyz.end(), {cx + r[0] * rx * kSolidRingOut, cy + r[1] * ry * kSolidRingOut, z1});
        }
    }
    if (cone) {
        hull.xyz.insert(hull.xyz.end(), {cx, cy, z1});
    }
    shape.hulls.push_back(std::move(hull));
}

// The def's drawn parts (visual.parts, as Unreal's VisualMesh reads them): boxes and round parts standing at `at`, sizes
// of 0 or less measured from the footprint, `corners` repeating a part at the four corners. A part's own turn (`rot`) is
// left out: its upright box stands in for it.
void solidFromParts(const Def& def, float footX, float footY, SolidShape& shape) {
    const size_t count = def.count("visual.parts");
    for (size_t i = 0; i < count; ++i) {
        const std::string base = "visual.parts." + std::to_string(i) + ".";
        const auto field = [&base](const char* name) { return base + name; };
        const std::string kind = def.text(field("shape").c_str(), "box");
        const std::string at = field("at");
        const float ax = static_cast<float>(def.numberAt(at.c_str(), 0, 0.0));
        const float ay = static_cast<float>(def.numberAt(at.c_str(), 1, 0.0));
        const float az = static_cast<float>(def.numberAt(at.c_str(), 2, 0.0));
        float sx = 0.0f;
        float sy = 0.0f;
        float sz = 0.0f;
        const bool box = kind != "cylinder" && kind != "sphere" && kind != "cone";
        if (box) {
            const std::string size = field("size");
            sx = static_cast<float>(def.numberAt(size.c_str(), 0, 0.0));
            sy = static_cast<float>(def.numberAt(size.c_str(), 1, 0.0));
            sz = static_cast<float>(def.numberAt(size.c_str(), 2, 0.5));
            sx = sx > 0.0f ? sx : std::max(footX + sx, 0.01f);
            sy = sy > 0.0f ? sy : std::max(footY + sy, 0.01f);
        } else {
            sx = static_cast<float>(def.number(field("radius").c_str(), 0.3));
            sy = sx;
            sz = static_cast<float>(def.number(field("height").c_str(), 0.5));
        }
        if (sz <= 0.0f) {
            continue;
        }
        std::vector<std::array<float, 2>> places;
        const std::string corners = field("corners");
        if (def.count(corners.c_str()) >= 2) {
            const float inX = static_cast<float>(def.numberAt(corners.c_str(), 0, 0.0));
            const float inY = static_cast<float>(def.numberAt(corners.c_str(), 1, 0.0));
            for (const float gx : {-1.0f, 1.0f}) {
                for (const float gy : {-1.0f, 1.0f}) {
                    places.push_back({gx * (footX * 0.5f - inX), gy * (footY * 0.5f - inY)});
                }
            }
        } else {
            places.push_back({ax, ay});
        }
        // Kept within the footprint: a placeholder part that pokes out of it (corner legs as big as the seat) isn't solid
        // past the thing's own cells.
        const float hx = footX * 0.5f;
        const float hy = footY * 0.5f;
        for (const auto& p : places) {
            if (box) {
                const float x0 = std::max(p[0] - sx * 0.5f, -hx);
                const float y0 = std::max(p[1] - sy * 0.5f, -hy);
                const float x1 = std::min(p[0] + sx * 0.5f, hx);
                const float y1 = std::min(p[1] + sy * 0.5f, hy);
                if (x1 - x0 < 0.005f || y1 - y0 < 0.005f) {
                    continue;
                }
                solidAddBox(shape, x0, y0, x1, y1, az, az + sz);
            } else {
                solidAddRound(shape, p[0], p[1], sx, sy, az, az + sz, kind == "cone");
            }
        }
    }
}

}  // namespace

namespace {
// A fence (building.fence): the rails along its links, drawn `visual.link.thickness` thick, as a plus through the cell (its
// links go any way; the bar along a link that isn't there pokes out no more than the post's own width would).
void solidFenceRails(const Def& def, SolidShape& shape) {
    const float half = 0.5f * std::max(0.04f, static_cast<float>(def.number("visual.link.thickness", 0.12)));
    float height = 0.0f;
    for (size_t i = 0, n = def.count("visual.parts"); i < n; ++i) {
        const std::string size = "visual.parts." + std::to_string(i) + ".size";
        height = std::max(height, static_cast<float>(def.numberAt(size.c_str(), 2, 0.0)));
    }
    height = height > 0.0f ? height : 1.1f;
    solidAddBox(shape, -0.5f, -half, 0.5f, half, 0.0f, height);
    solidAddBox(shape, -half, -0.5f, half, 0.5f, 0.0f, height);
}

// The hulls a Solids def measured, into `shape` (none if it has none).
void solidReadMeasured(const Def& measured, SolidShape& shape) {
    for (size_t h = 0, n = measured.count("hulls"); h < n; ++h) {
        const std::string path = "hulls." + std::to_string(h);
        const size_t values = measured.count(path.c_str());
        SolidHull hull;
        hull.xyz.reserve(values);
        for (size_t v = 0; v + 2 < values; v += 3) {
            for (size_t k = 0; k < 3; ++k) {
                hull.xyz.push_back(static_cast<float>(measured.numberAt(path.c_str(), v + k, 0.0)));
            }
        }
        if (hull.xyz.size() >= 9) {
            shape.hulls.push_back(std::move(hull));
        }
    }
}

// A machine (a Things def with an `aircraft` block: vehicles, aircraft; docs/design/solids.md "Machines"): its measured
// model in its own frame (metres forward, left, up of its middle, as AircraftSystem::bodyPoint), or else its hit spheres as
// round pieces.
SolidShape solidMachineShape(const DefDatabase& defs, const Def& def) {
    SolidShape shape;
    if (const Def* measured = defs.find("Solids", def.defName()); measured != nullptr) {
        solidReadMeasured(*measured, shape);
        if (!shape.hulls.empty()) {
            shape.source = SolidSource::Mesh;
            return shape;
        }
    }
    const size_t n = def.count("aircraft.hitSpheres");
    for (size_t i = 0; i + 3 < n; i += 4) {
        const float f = static_cast<float>(def.numberAt("aircraft.hitSpheres", i, 0.0));
        const float l = static_cast<float>(def.numberAt("aircraft.hitSpheres", i + 1, 0.0));
        const float u = static_cast<float>(def.numberAt("aircraft.hitSpheres", i + 2, 0.0));
        const float r = static_cast<float>(def.numberAt("aircraft.hitSpheres", i + 3, 0.0));
        if (r > 0.0f) {
            solidAddRound(shape, f, l, r, r, std::max(0.0f, u - r), u + r, false);
        }
    }
    if (!shape.hulls.empty()) {
        shape.source = SolidSource::Parts;
    }
    return shape;
}

SolidShape solidShapeRaw(const DefDatabase& defs, const Def& def) {
    SolidShape shape;
    if (def.kind() == "Things" && def.has("aircraft")) {
        return solidMachineShape(defs, def);
    }
    if (def.kind() != "Things" || def.text("category") != "Building") {
        return shape;
    }
    // Things that never stand in a walker's way as a shape: doors and gates (they open for walkers), a vac barrier over a
    // wall gap (a field, walked through like a door), the ground's own works (bridges, floor plans), stairs and ladders
    // (their own climbing), traps (walked onto), and anything drawn by another system (walls and the like). Nothing else can
    // opt out (sneed 2026-12-15: "i never ever want to see clipping issues again").
    if (def.text("thingClass") == "Building_Door" || def.flag("building.gate") || def.flag("building.canPlaceOverWall") ||
        def.has("building.bridge") || def.has("building.climb") || def.has("trap") || def.flag("building.floorPlan") ||
        !def.text("visual.drawnBy").empty()) {
        return shape;
    }
    const Def* measured = defs.find("Solids", def.defName());
    const std::string source = measured != nullptr ? measured->text("source", "mesh") : std::string();
    if (measured != nullptr && (source == "mesh" || source == "walk")) {
        solidReadMeasured(*measured, shape);
        const size_t cells = measured->count("floor.cm");
        const int nx = static_cast<int>(measured->numberAt("floor.size", 0, 0.0));
        const int ny = static_cast<int>(measured->numberAt("floor.size", 1, 0.0));
        if (nx > 0 && ny > 0 && cells == static_cast<size_t>(nx) * static_cast<size_t>(ny)) {
            shape.floor.x0 = static_cast<float>(measured->numberAt("floor.at", 0, 0.0));
            shape.floor.y0 = static_cast<float>(measured->numberAt("floor.at", 1, 0.0));
            shape.floor.step = std::max(0.01f, static_cast<float>(measured->number("floor.step", 0.05)));
            shape.floor.nx = nx;
            shape.floor.ny = ny;
            shape.floor.cm.resize(cells);
            for (size_t i = 0; i < cells; ++i) {
                shape.floor.cm[i] = static_cast<int16_t>(std::clamp(measured->numberAt("floor.cm", i, 0.0), -32000.0, 32000.0));
            }
        }
        if (!shape.hulls.empty() || !shape.floor.empty()) {
            shape.source = SolidSource::Mesh;
            return shape;
        }
    }
    // An Impassable thing with no measured model blocks its whole cells already: a rough shape adds nothing.
    if (def.text("passability") == "Impassable") {
        return shape;
    }
    if (def.flag("building.fence")) {
        solidFenceRails(def, shape);
        shape.source = SolidSource::Parts;
        return shape;
    }
    const float footX = std::max(1.0f, static_cast<float>(def.numberAt("size", 0, 1.0)));
    const float footY = std::max(1.0f, static_cast<float>(def.numberAt("size", 1, 1.0)));
    solidFromParts(def, footX, footY, shape);
    if (!shape.hulls.empty()) {
        shape.source = SolidSource::Parts;
        return shape;
    }
    // No model measured and nothing drawn: a box of the footprint, 5 cm in from its edges, as tall as its fillPercent says
    // (all of it: 2 m; ours).
    const double fill = def.number("fillPercent", 0.0);
    if (fill <= 0.0) {
        return shape;
    }
    const float height = std::clamp(static_cast<float>(fill) * 2.0f, 0.35f, 2.5f);
    solidAddBox(shape, -footX * 0.5f + 0.05f, -footY * 0.5f + 0.05f, footX * 0.5f - 0.05f, footY * 0.5f - 0.05f, 0.0f, height);
    shape.source = SolidSource::Box;
    return shape;
}

}  // namespace

namespace {
// The plate's bounds reach into the rectangle (a cheap, generous test).
bool solidCircleOverlapsRect(const SolidPlate& p, float x0, float y0, float x1, float y1) {
    return p.maxX > x0 && p.minX < x1 && p.maxY > y0 && p.minY < y1;
}
}  // namespace

Entity solidMachineKey(uint32_t machineId) {
    // Indexes 0xF0000 up (of entt's 20 bits): a registry would need nearly a million things alive to reach them.
    return static_cast<Entity>(0xF0000u + machineId % 0xFFFEu);
}

bool solidIsMachineKey(Entity key) {
    const uint32_t raw = static_cast<uint32_t>(key);
    return key != kNoEntity && raw >= 0xF0000u && raw < 0xFFFFFu;
}

SolidShape solidShapeOf(const DefDatabase& defs, const Def& def) {
    // Low things are solid too: a walker whose path crosses one vaults it (ParkourSystem::vaultable); none is walked through.
    return solidShapeRaw(defs, def);
}

float SolidFloor::at(float x, float y) const {
    if (cm.empty()) {
        return 0.0f;
    }
    const int ix = static_cast<int>(std::floor((x - x0) / step));
    const int iy = static_cast<int>(std::floor((y - y0) / step));
    if (ix < 0 || iy < 0 || ix >= nx || iy >= ny) {
        return 0.0f;
    }
    return static_cast<float>(cm[static_cast<size_t>(iy) * static_cast<size_t>(nx) + static_cast<size_t>(ix)]) * 0.01f;
}

bool solidPlateFromPoints(const float* xyz, size_t count, SolidPlate& out) {
    if (count < 3) {
        return false;
    }
    std::vector<std::array<float, 2>> pts;
    pts.reserve(count);
    out.zMin = xyz[2];
    out.zMax = xyz[2];
    for (size_t i = 0; i < count; ++i) {
        pts.push_back({xyz[i * 3], xyz[i * 3 + 1]});
        out.zMin = std::min(out.zMin, xyz[i * 3 + 2]);
        out.zMax = std::max(out.zMax, xyz[i * 3 + 2]);
    }
    std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]); });
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) {
        return false;
    }
    // Andrew's monotone chain: lower then upper half, counter-clockwise, no three in a line.
    std::vector<std::array<float, 2>> hull(pts.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && solidCross(hull[k - 2][0], hull[k - 2][1], hull[k - 1][0], hull[k - 1][1], pts[i][0], pts[i][1]) <= 1.0e-7f) {
            --k;
        }
        hull[k++] = pts[i];
    }
    for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && solidCross(hull[k - 2][0], hull[k - 2][1], hull[k - 1][0], hull[k - 1][1], pts[i - 1][0], pts[i - 1][1]) <= 1.0e-7f) {
            --k;
        }
        hull[k++] = pts[i - 1];
    }
    hull.resize(k > 1 ? k - 1 : 0);
    if (hull.size() < 3) {
        return false;
    }
    // Too many corners: drop the one whose loss takes the least area off, until it fits.
    while (hull.size() > static_cast<size_t>(kSolidMaxCorners)) {
        size_t best = 0;
        float bestArea = 1.0e30f;
        for (size_t i = 0; i < hull.size(); ++i) {
            const auto& a = hull[(i + hull.size() - 1) % hull.size()];
            const auto& b = hull[i];
            const auto& c = hull[(i + 1) % hull.size()];
            const float area = std::fabs(solidCross(a[0], a[1], b[0], b[1], c[0], c[1]));
            if (area < bestArea) {
                bestArea = area;
                best = i;
            }
        }
        hull.erase(hull.begin() + static_cast<std::ptrdiff_t>(best));
    }
    out.corners = static_cast<uint8_t>(hull.size());
    out.minX = out.maxX = hull[0][0];
    out.minY = out.maxY = hull[0][1];
    for (size_t i = 0; i < hull.size(); ++i) {
        out.x[i] = hull[i][0];
        out.y[i] = hull[i][1];
        out.minX = std::min(out.minX, hull[i][0]);
        out.maxX = std::max(out.maxX, hull[i][0]);
        out.minY = std::min(out.minY, hull[i][1]);
        out.maxY = std::max(out.maxY, hull[i][1]);
    }
    return true;
}

bool solidCircleOverlaps(const SolidPlate& p, float x, float y, float radius) {
    if (x + radius <= p.minX || x - radius >= p.maxX || y + radius <= p.minY || y - radius >= p.maxY) {
        return false;
    }
    bool inside = true;
    float nearest = 1.0e30f;
    for (int i = 0; i < p.corners; ++i) {
        const int j = i + 1 == p.corners ? 0 : i + 1;
        const float ex = p.x[j] - p.x[i];
        const float ey = p.y[j] - p.y[i];
        const float px = x - p.x[i];
        const float py = y - p.y[i];
        if (ex * py - ey * px < 0.0f) {
            inside = false;
        }
        const float len2 = ex * ex + ey * ey;
        const float t = len2 > 1.0e-12f ? std::clamp((px * ex + py * ey) / len2, 0.0f, 1.0f) : 0.0f;
        const float dx = px - ex * t;
        const float dy = py - ey * t;
        nearest = std::min(nearest, dx * dx + dy * dy);
    }
    return inside || nearest < radius * radius;
}

namespace {

// Whether axis (ax, ay) separates the two outlines.
bool solidSeparates(const SolidPlate& a, const SolidPlate& b, float ax, float ay) {
    float aMin = 1.0e30f;
    float aMax = -1.0e30f;
    float bMin = 1.0e30f;
    float bMax = -1.0e30f;
    for (int i = 0; i < a.corners; ++i) {
        const float d = a.x[i] * ax + a.y[i] * ay;
        aMin = std::min(aMin, d);
        aMax = std::max(aMax, d);
    }
    for (int i = 0; i < b.corners; ++i) {
        const float d = b.x[i] * ax + b.y[i] * ay;
        bMin = std::min(bMin, d);
        bMax = std::max(bMax, d);
    }
    return aMax <= bMin || bMax <= aMin;
}

}  // namespace

namespace {
// How far the circle reaches into the plate's outline (metres; 0 or less when clear): its radius less the signed distance from
// its centre to the outline (negative inside).
float solidPenetration(const SolidPlate& p, float x, float y, float radius) {
    bool inside = true;
    float nearest = 1.0e30f;
    for (int i = 0; i < p.corners; ++i) {
        const int j = i + 1 == p.corners ? 0 : i + 1;
        const float ex = p.x[j] - p.x[i];
        const float ey = p.y[j] - p.y[i];
        const float px = x - p.x[i];
        const float py = y - p.y[i];
        if (ex * py - ey * px < 0.0f) {
            inside = false;
        }
        const float len2 = ex * ex + ey * ey;
        const float t = len2 > 1.0e-12f ? std::clamp((px * ex + py * ey) / len2, 0.0f, 1.0f) : 0.0f;
        const float dx = px - ex * t;
        const float dy = py - ey * t;
        nearest = std::min(nearest, dx * dx + dy * dy);
    }
    const float d = std::sqrt(nearest);
    return radius - (inside ? -d : d);
}

// A move from (fromX, fromY) to (x, y) takes the circle into the plate, or deeper into it than it already was (a body
// overlapping a shape may only walk out of it, never further in or along inside it).
bool solidMoveEnters(const SolidPlate& p, float fromX, float fromY, float x, float y, float radius) {
    if (!solidCircleOverlaps(p, x, y, radius)) {
        return false;
    }
    if (!solidCircleOverlaps(p, fromX, fromY, radius)) {
        return true;
    }
    return solidPenetration(p, x, y, radius) > solidPenetration(p, fromX, fromY, radius) + 1.0e-4f;
}
}  // namespace

bool solidPlatesOverlap(const SolidPlate& a, const SolidPlate& b) {
    if (a.maxX <= b.minX || b.maxX <= a.minX || a.maxY <= b.minY || b.maxY <= a.minY) {
        return false;
    }
    for (const SolidPlate* p : {&a, &b}) {
        for (int i = 0; i < p->corners; ++i) {
            const int j = i + 1 == p->corners ? 0 : i + 1;
            if (solidSeparates(a, b, -(p->y[j] - p->y[i]), p->x[j] - p->x[i])) {
                return false;
            }
        }
    }
    return true;
}

bool solidPlateOverlapsCell(const SolidPlate& plate, int cx, int cy) {
    SolidPlate cell;
    cell.corners = 4;
    const float x0 = static_cast<float>(cx);
    const float y0 = static_cast<float>(cy);
    cell.x = {x0, x0 + 1.0f, x0 + 1.0f, x0};
    cell.y = {y0, y0, y0 + 1.0f, y0 + 1.0f};
    cell.minX = x0;
    cell.minY = y0;
    cell.maxX = x0 + 1.0f;
    cell.maxY = y0 + 1.0f;
    return solidPlatesOverlap(plate, cell);
}

float solidPlateArea(const SolidPlate& p, float& cx, float& cy) {
    float area = 0.0f;
    float sx = 0.0f;
    float sy = 0.0f;
    for (int i = 0; i < p.corners; ++i) {
        const int j = i + 1 == p.corners ? 0 : i + 1;
        const float c = p.x[i] * p.y[j] - p.x[j] * p.y[i];
        area += c;
        sx += (p.x[i] + p.x[j]) * c;
        sy += (p.y[i] + p.y[j]) * c;
    }
    area *= 0.5f;
    if (std::fabs(area) < 1.0e-9f) {
        cx = (p.minX + p.maxX) * 0.5f;
        cy = (p.minY + p.maxY) * 0.5f;
        return 0.0f;
    }
    cx = sx / (6.0f * area);
    cy = sy / (6.0f * area);
    return std::fabs(area);
}

// ---- SolidLayer ------------------------------------------------------------------------------

namespace {
const std::vector<int>& solidNoPlates() {
    static const std::vector<int> none;
    return none;
}
}  // namespace

void SolidLayer::resize(int width, int height) {
    width_ = width;
    height_ = height;
    plates_.clear();
    free_.clear();
    byBuilding_.clear();
    cells_.clear();
    groundState_.clear();
    upperState_.clear();
    walkPoints_.clear();
    perLevel_.fill(0);
    ++changes_;
}

std::vector<SolidPlate> SolidLayer::platesOf(Entity building) const {
    std::vector<SolidPlate> out;
    if (const auto it = byBuilding_.find(building); it != byBuilding_.end()) {
        for (const int index : it->second) {
            out.push_back(plates_[static_cast<size_t>(index)]);
        }
    }
    return out;
}

void SolidLayer::addToCells(int index) {
    const SolidPlate& p = plates_[static_cast<size_t>(index)];
    const int x0 = std::max(0, static_cast<int>(std::floor(p.minX)));
    const int y0 = std::max(0, static_cast<int>(std::floor(p.minY)));
    const int x1 = std::min(width_ - 1, static_cast<int>(std::floor(p.maxX)));
    const int y1 = std::min(height_ - 1, static_cast<int>(std::floor(p.maxY)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (!solidPlateOverlapsCell(p, x, y)) {
                continue;
            }
            std::vector<int>& list = cells_[key(x, y, p.level)];
            const auto before = [this](int a, int b) {
                const SolidPlate& pa = plates_[static_cast<size_t>(a)];
                const SolidPlate& pb = plates_[static_cast<size_t>(b)];
                return pa.building < pb.building || (pa.building == pb.building && pa.piece < pb.piece);
            };
            list.insert(std::upper_bound(list.begin(), list.end(), index, before), index);
        }
    }
}

void SolidLayer::removeFromCells(int index) {
    const SolidPlate& p = plates_[static_cast<size_t>(index)];
    const int x0 = std::max(0, static_cast<int>(std::floor(p.minX)));
    const int y0 = std::max(0, static_cast<int>(std::floor(p.minY)));
    const int x1 = std::min(width_ - 1, static_cast<int>(std::floor(p.maxX)));
    const int y1 = std::min(height_ - 1, static_cast<int>(std::floor(p.maxY)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const auto it = cells_.find(key(x, y, p.level));
            if (it == cells_.end()) {
                continue;
            }
            it->second.erase(std::remove(it->second.begin(), it->second.end(), index), it->second.end());
            if (it->second.empty()) {
                cells_.erase(it);
            }
        }
    }
}

void SolidLayer::set(Entity building, std::vector<SolidPlate> plates, const Map& map) {
    if (width_ <= 0) {
        return;
    }
    // Every cell the old and the new plates touch, a cell round, is worked out again.
    int dirty[kSolidLevels][4];
    for (auto& d : dirty) {
        d[0] = width_;
        d[1] = height_;
        d[2] = -1;
        d[3] = -1;
    }
    const auto mark = [&](const SolidPlate& p) {
        if (p.level < 0 || p.level >= kSolidLevels) {
            return;
        }
        int* d = dirty[p.level];
        d[0] = std::min(d[0], static_cast<int>(std::floor(p.minX)) - 1);
        d[1] = std::min(d[1], static_cast<int>(std::floor(p.minY)) - 1);
        d[2] = std::max(d[2], static_cast<int>(std::floor(p.maxX)) + 1);
        d[3] = std::max(d[3], static_cast<int>(std::floor(p.maxY)) + 1);
    };
    if (const auto it = byBuilding_.find(building); it != byBuilding_.end()) {
        for (const int index : it->second) {
            mark(plates_[static_cast<size_t>(index)]);
            removeFromCells(index);
            --perLevel_[static_cast<size_t>(std::clamp<int>(plates_[static_cast<size_t>(index)].level, 0, kSolidLevels - 1))];
            plates_[static_cast<size_t>(index)] = SolidPlate{};
            free_.push_back(index);
        }
        byBuilding_.erase(it);
    }
    std::sort(free_.begin(), free_.end(), std::greater<int>());  // reuse the lowest slot first, the same way every time
    if (!plates.empty()) {
        std::vector<int>& mine = byBuilding_[building];
        uint16_t piece = 0;
        for (SolidPlate& p : plates) {
            if (p.level < 0 || p.level >= kSolidLevels || p.corners < 3) {
                continue;
            }
            p.building = building;
            p.piece = piece++;
            int index = 0;
            if (!free_.empty()) {
                index = free_.back();
                free_.pop_back();
                plates_[static_cast<size_t>(index)] = p;
            } else {
                index = static_cast<int>(plates_.size());
                plates_.push_back(p);
            }
            mine.push_back(index);
            ++perLevel_[static_cast<size_t>(p.level)];
            addToCells(index);
            mark(p);
        }
        if (mine.empty()) {
            byBuilding_.erase(building);
        }
    }
    for (int level = 0; level < kSolidLevels; ++level) {
        if (dirty[level][2] >= 0) {
            refreshCells(dirty[level][0], dirty[level][1], dirty[level][2], dirty[level][3], level, map);
        }
    }
    ++changes_;
}

const std::vector<int>& SolidLayer::platesInCell(CellPos c) const {
    if (c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_ || c.level < 0 || c.level >= kSolidLevels || !any(c.level)) {
        return solidNoPlates();
    }
    const auto it = cells_.find(key(c.x, c.y, c.level));
    return it == cells_.end() ? solidNoPlates() : it->second;
}

bool SolidLayer::hits(float x, float y, float radius, int level, Entity ignoreA, Entity ignoreB) const {
    if (!any(level)) {
        return false;
    }
    const int x0 = static_cast<int>(std::floor(x - radius));
    const int x1 = static_cast<int>(std::floor(x + radius));
    const int y0 = static_cast<int>(std::floor(y - radius));
    const int y1 = static_cast<int>(std::floor(y + radius));
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            for (const int index : platesInCell(CellPos{cx, cy, level})) {
                const SolidPlate& p = plates_[static_cast<size_t>(index)];
                if (p.building != ignoreA && p.building != ignoreB && p.blocksWalkers() && solidCircleOverlaps(p, x, y, radius)) {
                    return true;
                }
            }
        }
    }
    return false;
}

Entity SolidLayer::firstHitFrom(float fromX, float fromY, float x, float y, float radius, int level, Entity ignoreA,
                                Entity ignoreB) const {
    if (!any(level)) {
        return kNoEntity;
    }
    Entity best = kNoEntity;
    const int x0 = static_cast<int>(std::floor(x - radius));
    const int x1 = static_cast<int>(std::floor(x + radius));
    const int y0 = static_cast<int>(std::floor(y - radius));
    const int y1 = static_cast<int>(std::floor(y + radius));
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            for (const int index : platesInCell(CellPos{cx, cy, level})) {
                const SolidPlate& p = plates_[static_cast<size_t>(index)];
                if (p.building == ignoreA || p.building == ignoreB || !p.blocksWalkers() || (best != kNoEntity && !(p.building < best))) {
                    continue;
                }
                if (solidMoveEnters(p, fromX, fromY, x, y, radius)) {
                    best = p.building;
                }
            }
        }
    }
    return best;
}

bool SolidLayer::hitsFrom(float fromX, float fromY, float x, float y, float radius, int level, Entity ignoreA, Entity ignoreB) const {
    if (!any(level)) {
        return false;
    }
    const int x0 = static_cast<int>(std::floor(x - radius));
    const int x1 = static_cast<int>(std::floor(x + radius));
    const int y0 = static_cast<int>(std::floor(y - radius));
    const int y1 = static_cast<int>(std::floor(y + radius));
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            for (const int index : platesInCell(CellPos{cx, cy, level})) {
                const SolidPlate& p = plates_[static_cast<size_t>(index)];
                if (p.building != ignoreA && p.building != ignoreB && p.blocksWalkers() && solidMoveEnters(p, fromX, fromY, x, y, radius)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool SolidLayer::pushOut(float fromX, float fromY, float& x, float& y, float radius, int level, Entity ignoreA, Entity ignoreB) const {
    if (!any(level)) {
        return true;
    }
    for (int pass = 0; pass < 3; ++pass) {
        bool moved = false;
        const int x0 = static_cast<int>(std::floor(x - radius));
        const int x1 = static_cast<int>(std::floor(x + radius));
        const int y0 = static_cast<int>(std::floor(y - radius));
        const int y1 = static_cast<int>(std::floor(y + radius));
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                for (const int index : platesInCell(CellPos{cx, cy, level})) {
                    const SolidPlate& p = plates_[static_cast<size_t>(index)];
                    if (p.building == ignoreA || p.building == ignoreB || !p.blocksWalkers() || !solidCircleOverlaps(p, x, y, radius)) {
                        continue;
                    }
                    // How far off the outline it ends up: its radius, or for a body already grazing it (pushed onto a
                    // corner) no nearer than it was, so it slides round the corner instead of standing there.
                    float reach = radius * 1.001f;
                    if (solidCircleOverlaps(p, fromX, fromY, radius)) {
                        if (!solidMoveEnters(p, fromX, fromY, x, y, radius)) {
                            continue;
                        }
                        reach = radius - solidPenetration(p, fromX, fromY, radius) + 1.0e-5f;
                        if (reach < 0.02f) {
                            continue;  // deep inside (centre in or by the outline): only walking out helps, checked below
                        }
                    }
                    // The shortest way out: the nearest point of the outline, then the radius beyond it (outward from the
                    // edge when the centre is inside).
                    float bestD2 = 1.0e30f;
                    float nx = 0.0f;
                    float ny = 0.0f;
                    float ex = 0.0f;
                    float ey = 0.0f;
                    bool inside = true;
                    for (int i = 0; i < p.corners; ++i) {
                        const int j = i + 1 == p.corners ? 0 : i + 1;
                        const float sx = p.x[j] - p.x[i];
                        const float sy = p.y[j] - p.y[i];
                        const float px = x - p.x[i];
                        const float py = y - p.y[i];
                        if (sx * py - sy * px < 0.0f) {
                            inside = false;
                        }
                        const float len2 = sx * sx + sy * sy;
                        const float t = len2 > 1.0e-12f ? std::clamp((px * sx + py * sy) / len2, 0.0f, 1.0f) : 0.0f;
                        const float qx = p.x[i] + sx * t;
                        const float qy = p.y[i] + sy * t;
                        const float d2 = (x - qx) * (x - qx) + (y - qy) * (y - qy);
                        if (d2 < bestD2) {
                            bestD2 = d2;
                            nx = qx;
                            ny = qy;
                            const float len = std::sqrt(len2);
                            ex = len > 1.0e-6f ? sy / len : 1.0f;  // the edge's outward normal (counter-clockwise outline)
                            ey = len > 1.0e-6f ? -sx / len : 0.0f;
                        }
                    }
                    if (inside) {
                        x = nx + ex * reach;
                        y = ny + ey * reach;
                    } else {
                        const float d = std::sqrt(bestD2);
                        if (d < 1.0e-6f) {
                            x = nx + ex * reach;
                            y = ny + ey * reach;
                        } else {
                            x = nx + (x - nx) / d * reach;
                            y = ny + (y - ny) / d * reach;
                        }
                    }
                    moved = true;
                }
            }
        }
        if (!moved) {
            return true;
        }
    }
    return !hitsFrom(fromX, fromY, x, y, radius, level, ignoreA, ignoreB);
}

float SolidLayer::blockingTop(Entity building) const {
    float top = 0.0f;
    const auto it = byBuilding_.find(building);
    if (it == byBuilding_.end()) {
        return top;
    }
    for (const int index : it->second) {
        const SolidPlate& p = plates_[static_cast<size_t>(index)];
        if (p.blocksWalkers()) {
            top = std::max(top, p.zMax);
        }
    }
    return top;
}

SolidCell SolidLayer::cellState(CellPos c) const {
    if (c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_ || c.level < 0 || c.level >= kSolidLevels) {
        return SolidCell::Clear;
    }
    if (c.level == 0) {
        return groundState_.empty() ? SolidCell::Clear : static_cast<SolidCell>(groundState_[static_cast<size_t>(c.y * width_ + c.x)]);
    }
    const auto it = upperState_.find(key(c.x, c.y, c.level));
    return it == upperState_.end() ? SolidCell::Clear : static_cast<SolidCell>(it->second);
}

bool SolidLayer::walkPoint(CellPos c, float& x, float& y) const {
    if (c.x < 0 || c.y < 0 || c.x >= width_ || c.y >= height_ || c.level < 0 || c.level >= kSolidLevels) {
        return false;
    }
    const auto it = walkPoints_.find(key(c.x, c.y, c.level));
    if (it == walkPoints_.end()) {
        return false;
    }
    x = it->second[0];
    y = it->second[1];
    return true;
}

void SolidLayer::refreshCells(int minX, int minY, int maxX, int maxY, int level, const Map& map) {
    minX = std::max(minX, 0);
    minY = std::max(minY, 0);
    maxX = std::min(maxX, width_ - 1);
    maxY = std::min(maxY, height_ - 1);
    const float body = kPawnRadius * kSolidBodyShare;
    for (int cy = minY; cy <= maxY; ++cy) {
        for (int cx = minX; cx <= maxX; ++cx) {
            const int k = key(cx, cy, level);
            walkPoints_.erase(k);
            // Blocking plates near enough to touch a walker standing in this cell.
            bool near = false;
            for (int ny = cy - 1; ny <= cy + 1 && !near; ++ny) {
                for (int nx = cx - 1; nx <= cx + 1 && !near; ++nx) {
                    for (const int index : platesInCell(CellPos{nx, ny, level})) {
                        if (plates_[static_cast<size_t>(index)].blocksWalkers()) {
                            near = true;
                            break;
                        }
                    }
                }
            }
            SolidCell state = SolidCell::Clear;
            if (near) {
                const float centreX = static_cast<float>(cx) + 0.5f;
                const float centreY = static_cast<float>(cy) + 0.5f;
                if (!hits(centreX, centreY, body, level)) {
                    // The centre is free; only a step past a plate costs a path a little more.
                    bool inCell = false;
                    for (const int index : platesInCell(CellPos{cx, cy, level})) {
                        inCell = inCell || plates_[static_cast<size_t>(index)].blocksWalkers();
                    }
                    state = inCell ? SolidCell::Partial : SolidCell::Clear;
                } else {
                    // The free spot nearest the centre, from a grid 10 cm apart that keeps the body clear of walls.
                    float bestD2 = 1.0e30f;
                    float bestX = centreX;
                    float bestY = centreY;
                    for (int gy = 0; gy < 8; ++gy) {
                        for (int gx = 0; gx < 8; ++gx) {
                            const float px = static_cast<float>(cx) + 0.15f + 0.1f * static_cast<float>(gx);
                            const float py = static_cast<float>(cy) + 0.15f + 0.1f * static_cast<float>(gy);
                            const float d2 = (px - centreX) * (px - centreX) + (py - centreY) * (py - centreY);
                            if (d2 >= bestD2 || hits(px, py, body, level)) {
                                continue;
                            }
                            bool wallsClear = true;
                            for (int wy = static_cast<int>(std::floor(py - kPawnRadius)); wy <= static_cast<int>(std::floor(py + kPawnRadius)) && wallsClear; ++wy) {
                                for (int wx = static_cast<int>(std::floor(px - kPawnRadius)); wx <= static_cast<int>(std::floor(px + kPawnRadius)); ++wx) {
                                    if (map.walkable(CellPos{wx, wy, level})) {
                                        continue;
                                    }
                                    const float qx = std::clamp(px, static_cast<float>(wx), static_cast<float>(wx + 1));
                                    const float qy = std::clamp(py, static_cast<float>(wy), static_cast<float>(wy + 1));
                                    if ((px - qx) * (px - qx) + (py - qy) * (py - qy) < kPawnRadius * kPawnRadius) {
                                        wallsClear = false;
                                        break;
                                    }
                                }
                            }
                            if (wallsClear) {
                                bestD2 = d2;
                                bestX = px;
                                bestY = py;
                            }
                        }
                    }
                    if (bestD2 < 1.0e29f) {
                        state = SolidCell::Partial;
                        walkPoints_[k] = {bestX, bestY};
                    } else {
                        // Crossed only by vaulting what fills it: so it must have a shape of its own there, and nothing in
                        // reach of a walker in it may be too tall to vault (else it is High: walked round).
                        bool own = false;
                        for (const int index : platesInCell(CellPos{cx, cy, level})) {
                            own = own || plates_[static_cast<size_t>(index)].blocksWalkers();
                        }
                        bool tall = !own;
                        for (int ny = cy - 1; ny <= cy + 1 && !tall; ++ny) {
                            for (int nx = cx - 1; nx <= cx + 1 && !tall; ++nx) {
                                for (const int index : platesInCell(CellPos{nx, ny, level})) {
                                    const SolidPlate& p = plates_[static_cast<size_t>(index)];
                                    if (p.blocksWalkers() && p.zMax > kSolidVaultMaxTopM &&
                                        solidCircleOverlapsRect(p, static_cast<float>(cx) - body, static_cast<float>(cy) - body,
                                                                static_cast<float>(cx + 1) + body, static_cast<float>(cy + 1) + body)) {
                                        tall = true;
                                        break;
                                    }
                                }
                            }
                        }
                        state = tall ? SolidCell::High : SolidCell::Full;
                    }
                }
            }
            if (level == 0) {
                if (groundState_.empty()) {
                    if (state == SolidCell::Clear) {
                        continue;
                    }
                    groundState_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), uint8_t{0});
                }
                groundState_[static_cast<size_t>(cy * width_ + cx)] = static_cast<uint8_t>(state);
            } else if (state == SolidCell::Clear) {
                upperState_.erase(k);
            } else {
                upperState_[k] = static_cast<uint8_t>(state);
            }
        }
    }
}

}  // namespace colony
