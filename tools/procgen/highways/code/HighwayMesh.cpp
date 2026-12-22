#include "HighwayMesh.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony::highways {

namespace {

constexpr double kHwMeshDegToRad = 3.14159265358979323846 / 180.0;
constexpr double kHwMeshPaintLift = 0.006;

struct HwMeshFrame {
    Vec3 origin;
    Vec2 left;
    double bank = 0.0;
    double chainage = 0.0;
    double halfWidth = 9.0;
    double drop = 0.0;  // sunk a little where it crosses into a deck that was built first
    bool leftOpen = false;
    bool rightOpen = false;

    // `across` is metres to the left of the centre line, `up` is metres above the road surface.
    Vec3 at(double across, double up) const {
        return Vec3{origin.x + left.x * across, origin.y + left.y * across,
                    origin.z + across * bank + up - drop};
    }
};

struct HwMeshProfilePoint {
    double across = 0.0;
    double up = 0.0;
};

const CrossSectionRule &hwMeshSection(const HighwayRules &rules, RouteKind kind) {
    static const CrossSectionRule fallback;
    const auto it = rules.crossSections.find(routeKindName(kind));
    return it != rules.crossSections.end() ? it->second : fallback;
}

void hwMeshVertex(DeckMesh &mesh, const Vec3 &p, double u, double v) {
    mesh.positions.push_back(static_cast<float>(p.x));
    mesh.positions.push_back(static_cast<float>(p.y));
    mesh.positions.push_back(static_cast<float>(p.z));
    mesh.uvs.push_back(static_cast<float>(u));
    mesh.uvs.push_back(static_cast<float>(v));
}

// Corners in counter-clockwise order seen from outside. Every quad owns its corners, which keeps the edges crisp.
void hwMeshQuad(DeckMesh &mesh, const std::array<Vec3, 4> &p, const std::array<Vec2, 4> &uv) {
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.positions.size() / 3U);
    for (std::size_t k = 0U; k < 4U; ++k) {
        hwMeshVertex(mesh, p[k], uv[k].x, uv[k].y);
    }
    for (const std::uint32_t k : {0U, 1U, 2U, 0U, 2U, 3U}) {
        mesh.indices.push_back(base + k);
    }
}

// Sweeps an open profile between two frames. The profile runs clockwise seen along the route's direction, with +across
// to the left, so its outside faces outward.
void hwMeshSweep(DeckMesh &mesh, const HwMeshFrame &a, const HwMeshFrame &b,
                 const std::vector<HwMeshProfilePoint> &profA, const std::vector<HwMeshProfilePoint> &profB) {
    double v = 0.0;
    for (std::size_t k = 1U; k < profA.size(); ++k) {
        const HwMeshProfilePoint &a0 = profA[k - 1U];
        const HwMeshProfilePoint &a1 = profA[k];
        const HwMeshProfilePoint &b0 = profB[k - 1U];
        const HwMeshProfilePoint &b1 = profB[k];
        const double next = v + std::hypot(a1.across - a0.across, a1.up - a0.up);
        hwMeshQuad(mesh, {a.at(a0.across, a0.up), a.at(a1.across, a1.up), b.at(b1.across, b1.up), b.at(b0.across, b0.up)},
                   {Vec2{a.chainage, v}, Vec2{a.chainage, next}, Vec2{b.chainage, next}, Vec2{b.chainage, v}});
        v = next;
    }
}

void hwMeshCap(DeckMesh &mesh, const HwMeshFrame &f, const std::vector<HwMeshProfilePoint> &prof, bool facesForward) {
    // The profiles here are close enough to convex for a fan round their middle.
    HwMeshProfilePoint mid;
    for (const HwMeshProfilePoint &p : prof) {
        mid.across += p.across / static_cast<double>(prof.size());
        mid.up += p.up / static_cast<double>(prof.size());
    }
    const std::uint32_t base = static_cast<std::uint32_t>(mesh.positions.size() / 3U);
    hwMeshVertex(mesh, f.at(mid.across, mid.up), mid.across, mid.up);
    for (const HwMeshProfilePoint &p : prof) {
        hwMeshVertex(mesh, f.at(p.across, p.up), p.across, p.up);
    }
    const std::uint32_t n = static_cast<std::uint32_t>(prof.size());
    for (std::uint32_t k = 0U; k < n; ++k) {
        const std::uint32_t i = base + 1U + k;
        const std::uint32_t j = base + 1U + (k + 1U) % n;
        mesh.indices.push_back(base);
        mesh.indices.push_back(facesForward ? j : i);
        mesh.indices.push_back(facesForward ? i : j);
    }
}

// The underside of a prestressed box girder: thin cantilever wings, sloping webs, flat soffit.
std::vector<HwMeshProfilePoint> hwMeshGirder(double halfWidth, double depth) {
    const double web = halfWidth * 0.56;
    const double soffit = halfWidth * 0.40;
    return {{halfWidth, 0.0},   {halfWidth, -0.24}, {web, -0.46},     {soffit, -depth},
            {-soffit, -depth}, {-web, -0.46},      {-halfWidth, -0.24}, {-halfWidth, 0.0}};
}

// New Jersey profile, standing with its outer face `edge` metres from the centre line. side is +1 left, -1 right.
std::vector<HwMeshProfilePoint> hwMeshParapet(double edge, double side, double width, double height) {
    std::vector<HwMeshProfilePoint> p = {{edge, -0.02},
                                         {edge, height},
                                         {edge - width * 0.40, height},
                                         {edge - width * 0.55, 0.33},
                                         {edge - width, 0.08},
                                         {edge - width, -0.02}};
    if (side < 0.0) {
        for (HwMeshProfilePoint &q : p) q.across = -q.across;
        std::reverse(p.begin(), p.end());
    }
    // Swept surfaces want clockwise order seen along the route: from the left foot over the top to the right foot.
    return p;
}

std::vector<HwMeshProfilePoint> hwMeshMedian(double width, double height) {
    const double foot = width * 0.5;
    const double top = width * 0.22;
    return {{foot, -0.02}, {foot, 0.08},   {top + 0.03, 0.33}, {top, height},
            {-top, height}, {-top - 0.03, 0.33}, {-foot, 0.08},  {-foot, -0.02}};
}

struct HwMeshBounds {
    double x0 = 1e18;
    double y0 = 1e18;
    double x1 = -1e18;
    double y1 = -1e18;
};

std::vector<HwMeshBounds> hwMeshRouteBounds(const HighwayOutput &output) {
    std::vector<HwMeshBounds> all;
    for (const HighwayRouteInput &rt : output.resolvedRoutes) {
        HwMeshBounds b;
        for (const RouteStation &st : rt.stations) {
            b.x0 = std::min(b.x0, st.x - st.widthM);
            b.y0 = std::min(b.y0, st.y - st.widthM);
            b.x1 = std::max(b.x1, st.x + st.widthM);
            b.y1 = std::max(b.y1, st.y + st.widthM);
        }
        all.push_back(b);
    }
    return all;
}

// A painted line between two frames, cut into dashes by chainage. Solid lines pass dash = 0.
void hwMeshLine(DeckMesh &mesh, const HwMeshFrame &a, const HwMeshFrame &b, double across, double width, double dash,
                double gap) {
    const double len = b.chainage - a.chainage;
    if (len <= 1e-6) return;
    const auto stripe = [&](double s0, double s1) {
        const auto lerpAt = [&](double s, double off) {
            const double t = (s - a.chainage) / len;
            const Vec3 p = a.at(across + off, kHwMeshPaintLift);
            const Vec3 q = b.at(across + off, kHwMeshPaintLift);
            return Vec3{p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t};
        };
        const double h = width * 0.5;
        hwMeshQuad(mesh, {lerpAt(s0, h), lerpAt(s0, -h), lerpAt(s1, -h), lerpAt(s1, h)},
                   {Vec2{s0, h}, Vec2{s0, -h}, Vec2{s1, -h}, Vec2{s1, h}});
    };
    if (dash <= 0.0) {
        stripe(a.chainage, b.chainage);
        return;
    }
    const double period = dash + gap;
    for (double start = std::floor(a.chainage / period) * period; start < b.chainage; start += period) {
        const double s0 = std::max(start, a.chainage);
        const double s1 = std::min(start + dash, b.chainage);
        if (s1 - s0 > 0.02) stripe(s0, s1);
    }
}

// Lane edges measured to the left of the centre line, plus the two solid edge lines.
struct HwMeshLaneLayout {
    std::vector<double> dashed;
    std::vector<double> solid;
    std::vector<std::pair<double, bool>> centres;  // offset, runs forward
};

HwMeshLaneLayout hwMeshLanes(const CrossSectionRule &sec) {
    HwMeshLaneLayout out;
    const int n = std::max(1, sec.lanesPerDirection);
    if (sec.bidirectional) {
        const double start = sec.medianWidthM * 0.5 + sec.innerShoulderM;
        for (const double side : {1.0, -1.0}) {
            // Traffic keeps left, as on a tropical Commonwealth coast: the left half runs forward.
            for (int k = 0; k < n; ++k) {
                out.centres.push_back({side * (start + (k + 0.5) * sec.laneWidthM), side > 0.0});
                if (k > 0) out.dashed.push_back(side * (start + k * sec.laneWidthM));
            }
            out.solid.push_back(side * start);
            out.solid.push_back(side * (start + n * sec.laneWidthM));
        }
    } else {
        const double total = n * sec.laneWidthM;
        const double left = total * 0.5 + (sec.outerShoulderM - sec.innerShoulderM) * -0.5;
        for (int k = 0; k < n; ++k) {
            out.centres.push_back({left - (k + 0.5) * sec.laneWidthM, true});
            if (k > 0) out.dashed.push_back(left - k * sec.laneWidthM);
        }
        out.solid.push_back(left);
        out.solid.push_back(left - total);
    }
    return out;
}

}  // namespace

const char *deckMeshRoleName(DeckMeshRole role) {
    switch (role) {
        case DeckMeshRole::Asphalt: return "asphalt";
        case DeckMeshRole::Concrete: return "concrete";
        case DeckMeshRole::Barrier: return "barrier";
        case DeckMeshRole::Paint: return "paint";
        case DeckMeshRole::Steel: return "steel";
    }
    return "concrete";
}

std::vector<RouteMesh> buildRouteMeshes(const HighwayOutput &output, const HighwayRules &rules) {
    std::vector<RouteMesh> meshes;
    const std::vector<HwMeshBounds> bounds = hwMeshRouteBounds(output);

    for (std::size_t r = 0U; r < output.resolvedRoutes.size(); ++r) {
        const HighwayRouteInput &rt = output.resolvedRoutes[r];
        if (rt.kind == RouteKind::Maglev || rt.stations.size() < 2U) continue;  // the guideway is its own kit
        const CrossSectionRule &sec = hwMeshSection(rules, rt.kind);
        RouteMesh rm;
        rm.routeId = rt.id;

        const auto onOther = [&](double x, double y, double z, double inset, bool earlierOnly) {
            for (std::size_t o = 0U; o < output.resolvedRoutes.size(); ++o) {
                if (o == r || (earlierOnly && o > r) || output.resolvedRoutes[o].kind == RouteKind::Maglev) continue;
                const HwMeshBounds &b = bounds[o];
                if (x < b.x0 || x > b.x1 || y < b.y0 || y > b.y1) continue;
                if (pointOnDeck(output.resolvedRoutes[o], x, y, z, inset)) return true;
            }
            return false;
        };

        std::vector<HwMeshFrame> frames;
        for (const RouteStation &st : rt.stations) {
            HwMeshFrame f;
            const double yaw = st.yawDeg * kHwMeshDegToRad;
            f.origin = Vec3{st.x, st.y, st.deckZ};
            f.left = Vec2{-std::sin(yaw), std::cos(yaw)};
            f.bank = std::tan(st.rollDeg * kHwMeshDegToRad);
            f.chainage = st.chainageM;
            f.halfWidth = 0.5 * st.widthM;
            // The parapet stands on the outer 0.45 m, so it opens as soon as that strip reaches the other road.
            const Vec3 l = f.at(f.halfWidth - 0.3, 0.0);
            const Vec3 g = f.at(-f.halfWidth + 0.3, 0.0);
            f.leftOpen = onOther(l.x, l.y, l.z, 0.25, false);
            f.rightOpen = onOther(g.x, g.y, g.z, 0.25, false);
            if (onOther(l.x, l.y, l.z, 0.0, true) || onOther(g.x, g.y, g.z, 0.0, true)) f.drop = 0.02;
            frames.push_back(f);
        }
        // Where a ramp still shares its surface with the other road it lies as flat as that road; it leans into its own curve
        // over the next 30 m, or its inner edge would stand up through the road beside it.
        for (std::size_t i = 0U; i < frames.size(); ++i) {
            double away = 30.0;
            for (const HwMeshFrame &m : frames) {
                if (m.drop > 0.0) away = std::min(away, std::fabs(m.chainage - frames[i].chainage));
            }
            frames[i].bank *= away / 30.0;
        }
        if (rt.closedLoop) {
            HwMeshFrame wrap = frames.front();
            wrap.chainage = frames.back().chainage +
                            std::hypot(wrap.origin.x - frames.back().origin.x, wrap.origin.y - frames.back().origin.y);
            if (wrap.chainage - frames.back().chainage > 0.05) frames.push_back(wrap);
        }

        DeckMesh &asphalt = rm.parts[static_cast<std::size_t>(DeckMeshRole::Asphalt)];
        DeckMesh &concrete = rm.parts[static_cast<std::size_t>(DeckMeshRole::Concrete)];
        DeckMesh &barrier = rm.parts[static_cast<std::size_t>(DeckMeshRole::Barrier)];
        DeckMesh &paint = rm.parts[static_cast<std::size_t>(DeckMeshRole::Paint)];
        DeckMesh &steel = rm.parts[static_cast<std::size_t>(DeckMeshRole::Steel)];
        const HwMeshLaneLayout lanes = hwMeshLanes(sec);
        const double parapetW = 0.45;
        const double parapetH = rules.jerseyBarrierHeightM;
        const bool median = sec.bidirectional && sec.hasMedianBarrier;

        for (std::size_t k = 1U; k < frames.size(); ++k) {
            const HwMeshFrame &a = frames[k - 1U];
            const HwMeshFrame &b = frames[k];
            // Road surface, split at the centre line so a banked deck stays flat across each half.
            hwMeshSweep(asphalt, a, b, {{a.halfWidth, 0.0}, {0.0, 0.0}, {-a.halfWidth, 0.0}},
                        {{b.halfWidth, 0.0}, {0.0, 0.0}, {-b.halfWidth, 0.0}});
            std::vector<HwMeshProfilePoint> ga = hwMeshGirder(a.halfWidth, sec.deckThicknessM);
            std::vector<HwMeshProfilePoint> gb = hwMeshGirder(b.halfWidth, sec.deckThicknessM);
            std::reverse(ga.begin(), ga.end());
            std::reverse(gb.begin(), gb.end());
            hwMeshSweep(concrete, a, b, ga, gb);

            for (const double side : {1.0, -1.0}) {
                if (!sec.hasOuterBarrier) break;
                const bool open = side > 0.0 ? (a.leftOpen || b.leftOpen) : (a.rightOpen || b.rightOpen);
                if (open) continue;
                const auto pa = hwMeshParapet(a.halfWidth, side, parapetW, parapetH);
                const auto pb = hwMeshParapet(b.halfWidth, side, parapetW, parapetH);
                hwMeshSweep(barrier, a, b, pa, pb);
                const auto openAt = [&](std::size_t i) { return side > 0.0 ? frames[i].leftOpen : frames[i].rightOpen; };
                if (k == 1U ? !rt.closedLoop : openAt(k - 2U)) hwMeshCap(barrier, a, pa, false);
                if (k + 1U == frames.size() ? !rt.closedLoop : openAt(k + 1U)) hwMeshCap(barrier, b, pb, true);
            }
            if (median) {
                const auto m = hwMeshMedian(sec.medianWidthM, parapetH);
                hwMeshSweep(barrier, a, b, m, m);
                if (k == 1U && !rt.closedLoop) hwMeshCap(barrier, a, m, false);
                if (k + 1U == frames.size() && !rt.closedLoop) hwMeshCap(barrier, b, m, true);
            }

            for (const double off : lanes.dashed) hwMeshLine(paint, a, b, off, 0.12, 3.0, 9.0);
            for (const double off : lanes.solid) {
                const bool left = off > 0.0;
                const bool outer = std::abs(off) > a.halfWidth * 0.5;
                const bool merging = outer && (left ? (a.leftOpen && b.leftOpen) : (a.rightOpen && b.rightOpen));
                hwMeshLine(paint, a, b, off, 0.15, merging ? 1.0 : 0.0, 3.0);
            }

            // Steel finger joint, one hand-width across the road, at every expansion gap.
            const double joint = std::floor(b.chainage / rules.expansionJointSpacingM) * rules.expansionJointSpacingM;
            if (joint > a.chainage && joint > 1.0) {
                const double t = (joint - a.chainage) / (b.chainage - a.chainage);
                HwMeshFrame j0 = a;
                j0.origin = Vec3{a.origin.x + (b.origin.x - a.origin.x) * t, a.origin.y + (b.origin.y - a.origin.y) * t,
                                 a.origin.z + (b.origin.z - a.origin.z) * t};
                HwMeshFrame j1 = j0;
                j1.origin.x += j0.left.y * 0.22;
                j1.origin.y -= j0.left.x * 0.22;
                j1.chainage += 0.22;
                const double h = a.halfWidth - parapetW;
                hwMeshSweep(steel, j0, j1, {{h, 0.008}, {-h, 0.008}}, {{h, 0.008}, {-h, 0.008}});
            }
        }
        if (!rt.closedLoop) {
            const auto g0 = hwMeshGirder(frames.front().halfWidth, sec.deckThicknessM);
            const auto g1 = hwMeshGirder(frames.back().halfWidth, sec.deckThicknessM);
            hwMeshCap(concrete, frames.front(), g0, true);
            hwMeshCap(concrete, frames.back(), g1, false);
        }
        meshes.push_back(std::move(rm));
    }
    return meshes;
}

std::vector<HighwayLane> buildLanes(const HighwayOutput &output, const HighwayRules &rules) {
    std::vector<HighwayLane> out;
    for (const HighwayRouteInput &rt : output.resolvedRoutes) {
        if (rt.kind == RouteKind::Maglev || rt.stations.size() < 2U) continue;
        const CrossSectionRule &sec = hwMeshSection(rules, rt.kind);
        int laneIndex = 0;
        for (const auto &[offset, forward] : hwMeshLanes(sec).centres) {
            HighwayLane lane;
            lane.routeId = rt.id;
            lane.lane = laneIndex % std::max(1, sec.lanesPerDirection);
            ++laneIndex;
            lane.forward = forward;
            lane.widthM = sec.laneWidthM;
            lane.speedKmh = rt.designSpeedKmh;
            for (const RouteStation &st : rt.stations) {
                const double yaw = st.yawDeg * kHwMeshDegToRad;
                lane.points.push_back(Vec3{st.x - std::sin(yaw) * offset, st.y + std::cos(yaw) * offset,
                                           st.deckZ + offset * std::tan(st.rollDeg * kHwMeshDegToRad)});
            }
            if (!forward) std::reverse(lane.points.begin(), lane.points.end());
            out.push_back(std::move(lane));
        }
    }
    return out;
}

std::vector<int> collapseWithPier(const HighwayOutput &output, int pierIndex) {
    std::vector<int> fallen;
    if (pierIndex < 0 || pierIndex >= static_cast<int>(output.pieces.size())) return fallen;
    const HighwayPieceInstance &pier = output.pieces[static_cast<std::size_t>(pierIndex)];
    const auto isSupport = [](const HighwayPieceInstance &p) {
        return p.kind == PieceKind::Pier || p.kind == PieceKind::Abutment || p.kind == PieceKind::MagPier;
    };
    std::vector<char> down(output.pieces.size(), 0);
    down[static_cast<std::size_t>(pierIndex)] = 1;
    if (isSupport(pier)) {
        double before = -1e18;
        double after = 1e18;
        for (const HighwayPieceInstance &p : output.pieces) {
            // A portal has two legs at one chainage: the other leg is not the next support.
            if (!isSupport(p) || p.routeId != pier.routeId || std::abs(p.chainageM - pier.chainageM) < 1.0) continue;
            if (p.chainageM < pier.chainageM) before = std::max(before, p.chainageM);
            else after = std::min(after, p.chainageM);
        }
        for (const HighwayPieceInstance &p : output.pieces) {
            if (isSupport(p) || p.routeId != pier.routeId) continue;
            if (p.chainageM > before + 0.5 && p.chainageM < after - 0.5) down[static_cast<std::size_t>(p.index)] = 1;
        }
    }
    for (const HighwayPieceInstance &p : output.pieces) {  // parents always come first
        if (p.supportIndex >= 0 && down[static_cast<std::size_t>(p.supportIndex)] != 0 && !isSupport(p)) {
            down[static_cast<std::size_t>(p.index)] = 1;
        }
    }
    for (std::size_t k = 0U; k < down.size(); ++k) {
        if (down[k] != 0) fallen.push_back(static_cast<int>(k));
    }
    return fallen;
}

Json routeMeshesToJson(const std::vector<RouteMesh> &meshes) {
    Json all = Json::array();
    for (const RouteMesh &m : meshes) {
        Json parts = Json::object();
        for (std::size_t k = 0U; k < kDeckMeshRoleCount; ++k) {
            const DeckMesh &d = m.parts[k];
            if (d.indices.empty()) continue;
            parts[deckMeshRoleName(static_cast<DeckMeshRole>(k))] = {
                {"positions", d.positions}, {"uvs", d.uvs}, {"indices", d.indices}};
        }
        all.push_back({{"routeId", m.routeId}, {"parts", parts}});
    }
    return all;
}

}  // namespace colony::highways
