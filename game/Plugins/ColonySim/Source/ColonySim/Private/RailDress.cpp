#include "ColonySim/RailDress.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Solids.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kRailDressDeg = 57.29578f;

// A place on the ground with a direction: pieces are put at metres along and to the right of it.
struct RailFrame {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float dirX = 1.0f, dirY = 0.0f;
};

struct RailDresser {
    district::Output& out;
    Rng rng;

    void put(const std::string& piece, const RailFrame& f, float u, float v, float up, float turn = 0.0f, float lit = 1.0f, float tall = 1.0f,
             float pitch = 0.0f) {
        district::Instance i{};
        i.x = f.x + f.dirX * u - f.dirY * v;
        i.y = f.y + f.dirY * u + f.dirX * v;
        i.z = f.z + up;
        i.yaw = std::atan2(f.dirY, f.dirX) * kRailDressDeg + turn;
        i.pitch = pitch;
        i.sx = i.sy = 1.0f;
        i.sz = tall;
        i.seed = rng.unit();
        i.style = std::floor(rng.unit() * 7.99f);
        i.lit = lit;
        out.pieces[piece].push_back(i);
    }
};

RailFrame railFrameAt(const RailRoute& r, float s, float side) {
    const RailPose p = r.at(s, side);
    return RailFrame{p.x, p.y, p.z, p.dirX, p.dirY};
}

void railDressStop(RailDresser& d, const RailLayout& layout, const RailRules& rules) {
    const RailRoute& line = layout.routes.front();
    if (!layout.station || layout.city || line.stopAt < 0.0f) {
        return;
    }
    constexpr float kFoot = -0.2f;  // the ground at the platform's foot under the top of the rails
    const float half = rules.platformLengthM() * 0.5f;
    const float floor = kFoot + rules.platformUpM;
    for (const float side : {-1.0f, 1.0f}) {
        const float turn = side > 0.0f ? 0.0f : 180.0f;  // the pieces look at the track
        const auto at = [&](float s) { return railFrameAt(line, line.stopAt + s, side * kRailPlatformM); };
        const auto in = [&](float v) { return side * v; };
        for (float s = -half + 2.0f; s < half; s += 4.0f) {
            d.put("VN_RW_Edge", at(s), 0.0f, 0.0f, kFoot, turn);
        }
        for (const float end : {-1.0f, 1.0f}) {
            // Down towards the open end; the ramp's +x is its foot, its +y the platform's depth.
            const bool turned = side < 0.0f;
            const float yaw = (end > 0.0f) ? 0.0f : 180.0f;
            const bool swapped = (yaw > 90.0f) != turned;  // then its depth would point at the track: start from the back edge
            d.put("VN_RW_Ramp", at(end * half), 0.0f, in(swapped ? rules.platformM : 0.0f), kFoot, yaw);
            d.put("VN_RW_NameBoard", at(end * (half - 14.0f)), 0.0f, in(rules.platformM - 0.6f), floor, turn);
        }
        d.put("VN_RW_Shelter", at(side * 9.0f), 0.0f, in(rules.platformM - 2.0f), floor, turn);
        for (const float s : {-54.0f, -34.0f, 34.0f, 54.0f}) {
            if (std::fabs(s) < half - 4.0f) {
                d.put("VN_RW_Lamp", at(s), 0.0f, in(2.6f), floor, turn);
            }
        }
        d.put("VN_SN_Bench", at(side * -9.0f), 0.0f, in(3.6f), floor, turn);
        d.put("VN_SN_Trolley", at(side * -16.0f + 4.0f * d.rng.unit()), 0.0f, in(3.2f), floor, turn + 20.0f - 40.0f * d.rng.unit());
        d.put(layout.port ? "VN_PO_BoxesB" : "VN_SN_Bench", at(side * -27.0f), 0.0f, in(3.4f), floor, turn);
        // A signal past the end each train of that side leaves by.
        const float s = side * (half + 16.0f);
        if (line.stopAt + s > 6.0f && line.stopAt + s < line.length() - 6.0f) {
            d.put("VN_RW_Signal", railFrameAt(line, line.stopAt + s, side * 6.0f), 0.0f, 0.0f, -0.5f, side > 0.0f ? 270.0f : 90.0f);
        }
    }
    if (layout.port) {
        d.put("VN_SN_Clock", railFrameAt(line, line.stopAt, kRailPlatformM), 2.0f, 2.8f, floor - 0.38f, 90.0f);
    }
}

void railDressEnds(RailDresser& d, const RailLayout& layout) {
    for (const RailRoute& r : layout.routes) {
        if (layout.city) {
            return;
        }
        for (const bool end : {false, true}) {
            if ((end ? r.to : r.from) >= 0 || (end && r.ownTo <= r.ownFrom)) {
                continue;
            }
            for (const float track : {-kRailTrackM, kRailTrackM}) {
                d.put("VN_RW_Buffer", railFrameAt(r, end ? r.length() - 1.5f : 1.5f, track), 0.0f, 0.0f, 0.0f, end ? 180.0f : 0.0f);
            }
        }
    }
}

// A wall with the line's way through it wherever it goes into a hill, looking out along the line.
void railDressMouths(RailDresser& d, const RailLayout& layout) {
    for (const RailRoute& r : layout.routes) {
        for (int i = std::max(1, r.ownFrom); i < r.ownTo; ++i) {
            const size_t k = static_cast<size_t>(i);
            const bool in = r.deck[k] == kRailTunnel;
            if (in == (r.deck[k - 1] == kRailTunnel)) {
                continue;
            }
            const float s = static_cast<float>(in ? i - 1 : i) * kRailStepM + (in ? kRailMouthM : -kRailMouthM);
            d.put("VN_RW_Portal", railFrameAt(r, s, 0.0f), 0.0f, 0.0f, 0.0f, in ? -90.0f : 90.0f);
        }
    }
}

void railDressHarbour(RailDresser& d, const RailHarbour& q) {
    if (!q.any()) {
        return;
    }
    const RailFrame f{q.x, q.y, q.z, q.dirX, q.dirY};
    const float half = q.lengthM * 0.5f;
    for (float u = -half + 4.0f; u < half; u += 8.0f) {
        d.put("VN_PO_Quay", f, u, 0.0f, 0.0f);
        for (float v = 6.0f; v + 9.0f <= q.deepM + 0.1f; v += 9.0f) {
            d.put(v < 7.0f ? "VN_PO_ApronRail" : "VN_PO_Apron", f, u, v, 0.0f);
        }
    }
    // One crane for every 40 m, their legs over the two crane rails; the ship under them.
    const int cranes = std::max(1, static_cast<int>(q.lengthM / 40.0f));
    for (int i = 0; i < cranes; ++i) {
        const float u = -half + q.lengthM * (static_cast<float>(i) + 0.5f) / static_cast<float>(cranes) + 6.0f * d.rng.unit() - 3.0f;
        d.put("VN_PO_Crane", f, u, 5.6f, 0.0f);
    }
    d.put("VN_PO_Ship", f, half > 24.0f ? -half + 25.0f : 0.0f, -4.9f, q.water - q.z, 0.0f, 0.8f);
    if (half > 40.0f) {
        d.put("VN_PO_Boat", f, half - 14.0f, -2.6f, q.water - q.z, 180.0f, 0.8f);
    }
    // Goods in rows behind the cranes with ways between them, a shed at the back.
    d.put("VN_PO_Shed", f, half - 16.0f, q.deepM - 6.0f, 0.0f);
    float u = -half + 6.0f;
    while (u < half - 32.0f) {
        const int what = static_cast<int>(d.rng.unit() * 5.0f);
        if (what != 4) {
            d.put(what < 2 ? "VN_PO_BoxesA" : "VN_PO_BoxesB", f, u, q.deepM - 4.5f + d.rng.unit(), 0.0f, what == 3 ? 180.0f : 0.0f);
        }
        u += 9.5f + 3.0f * d.rng.unit();
    }
    for (float s = -half + 12.0f; s < half; s += 24.0f) {
        d.put("VN_RW_Lamp", f, s, 12.4f, 0.0f);
    }
}

}  // namespace

district::Output railStands(const Map& map, const RailLayout& layout, const RailRules& rules, uint64_t seed) {
    (void)map;
    district::Output out;
    if (!layout.any() || layout.viaduct) {
        return out;
    }
    RailDresser d{out, Rng(splitMix64(seed ^ 0x7261696C73746EULL))};
    railDressStop(d, layout, rules);
    railDressEnds(d, layout);
    railDressMouths(d, layout);
    railDressHarbour(d, layout.harbour);
    return out;
}

constexpr float kRailGirderM = 2.8f;  // the girders of a span under the top of its rails

// Where a viaduct's first panel begins, so that its piers stand where the city left room for them: at or before `from`, by whole
// spans of two panels. `spans` is how many panels of the beat from pier to pier are over there already.
static float railDressViaductStart(const RailRoute& r, const RailLayout& layout, float from, float panel, int& spans) {
    float least = 4.0f;
    float at = from;
    for (size_t i = static_cast<size_t>(std::max(0, r.ownFrom)); i < r.x.size(); ++i) {
        for (const std::array<float, 2>& p : layout.piers) {
            const float d = std::hypot(r.x[i] - p[0], r.y[i] - p[1]);
            if (d < least) {
                least = d;
                at = static_cast<float>(i) * kRailStepM;
            }
        }
    }
    const float beat = panel * 4.0f;
    float before = std::fmod(at - from, beat);
    before += before < 0.0f ? beat : 0.0f;  // from `from` to the first pier
    spans = before > 0.0f && before <= beat * 0.5f ? 2 : 0;
    return before > 0.0f ? from + before - (spans > 0 ? beat * 0.5f : beat) : from;
}

// `floors` null: nobody asks where a road crosses.
static district::Output railDressTrack(const Map& map, const DefDatabase& defs, const Floors* floors, const RailLayout& layout, uint64_t seed, float beyondM) {
    district::Output out;
    if (!layout.any()) {
        return out;
    }
    if (layout.onward) {
        beyondM = 0.0f;  // the next tile lays its own
    }
    RailDresser d{out, Rng(splitMix64(seed ^ 0x747261636BULL))};
    constexpr float kPanel = 4.0f;
    for (const RailRoute& r : layout.routes) {
        if (r.ownTo <= r.ownFrom) {
            continue;
        }
        const float from = static_cast<float>(r.ownFrom) * kRailStepM - (r.from >= 0 && r.ownFrom == 0 ? beyondM : 0.0f);
        const float to = static_cast<float>(r.ownTo - 1) * kRailStepM + (r.to >= 0 ? beyondM : 0.0f);
        int bridged = 0;
        const float begin = layout.viaduct || layout.city ? railDressViaductStart(r, layout, from, kPanel, bridged) : from;
        for (float s = begin + kPanel * 0.5f; s < to; s += kPanel) {
            const RailFrame f = railFrameAt(r, s, 0.0f);
            const RailPose pose = r.at(s);
            const float pitch = -std::atan(pose.slope) * kRailDressDeg;  // as in the city: turned from up towards ahead
            const CellPos c{static_cast<int>(std::floor(f.x)), static_cast<int>(std::floor(f.y)), 0};
            const bool inside = map.inBounds(c);
            const size_t i = static_cast<size_t>(std::clamp(s / kRailStepM, 0.0f, static_cast<float>(r.deck.size() - 1)));
            if (layout.city && (r.to < 0 || !railCarried(r.deck[i]))) {
                continue;  // the city's streets carry their own rails
            }
            if (r.deck[i] == kRailTunnel) {
                bridged = 0;
                if (i > 2 && i + 3 < r.deck.size() && r.deck[i - 3] == kRailTunnel && r.deck[i + 3] == kRailTunnel) {
                    continue;  // nobody sees in so far
                }
            }
            if ((inside || layout.onward || layout.viaduct) && railCarried(r.deck[i])) {
                // Bridge spans are twice as long; a pier under every other one.
                if (bridged % 2 == 0) {
                    const RailFrame b = railFrameAt(r, s + kPanel * 0.5f, 0.0f);
                    d.put("VN_RW_Bridge", b, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, pitch);
                    if (const float up = b.z - map.heightAt(b.x, b.y); layout.city && up > kRailGirderM && up < static_cast<float>(district::kLinkRampM)) {
                        d.put("VN_RW_Bridge", b, 0.0f, 0.0f, kRailGirderM - up, 0.0f, 1.0f, 1.0f, pitch);  // a ramp has walls down to the street
                    }
                    if (bridged % 4 == 0) {
                        const CellPos under{std::clamp(static_cast<int>(b.x), 0, map.width() - 1), std::clamp(static_cast<int>(b.y), 0, map.height() - 1), 0};
                        const auto here = [&](const std::array<float, 2>& p) { return std::hypot(p[0] - (b.x - 4.0f * b.dirX), p[1] - (b.y - 4.0f * b.dirY)) < 3.0f; };
                        if ((layout.viaduct || layout.city) && inside && std::none_of(layout.piers.begin(), layout.piers.end(), here)) {
                            ++bridged;  // a street or a raised road goes through there
                            continue;
                        }
                        const float deep = b.z - 2.9f - (inside ? map.groundHeight(under) : map.heightAt(b.x, b.y)) + 0.8f;
                        d.put("VN_RW_PierCap", b, -4.0f, 0.0f, 0.0f);
                        if (deep > 0.0f) {
                            d.put("VN_RW_Pier", b, -4.0f, 0.0f, -2.9f, 0.0f, 1.0f, deep);
                        }
                    }
                }
                ++bridged;
                continue;
            }
            if (bridged % 2 != 0) {  // the span before this one reaches over it already
                bridged = 0;
                continue;
            }
            bridged = 0;
            bool road = false;
            if (inside) {
                const DefId floor = floors != nullptr ? floors->at(c) : DefId{};
                const std::string name = floor.valid() ? defs.get(floor).defName() : std::string();
                road = name == "BrokenAsphalt" || name == "PackedDirt" || name == "Flagstone" || name == "RoadAsphalt";
            }
            if (road) {
                d.put("VN_RW_Crossing", f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, pitch);
            } else {
                d.put(d.rng.unit() < 0.06f ? "VN_RW_TrackB" : "VN_RW_TrackA", f, 0.0f, 0.0f, 0.0f, d.rng.unit() < 0.5f ? 0.0f : 180.0f, 1.0f, 1.0f, pitch);
            }
        }
    }
    return out;
}

district::Output railTrack(const Map& map, const DefDatabase& defs, const Floors& floors, const RailLayout& layout, uint64_t seed, float beyondM) {
    return railDressTrack(map, defs, &floors, layout, seed, beyondM);
}

district::Output railPiers(const Map& map, const DefDatabase& defs, const RailLayout& layout) {
    district::Output out;
    if (layout.viaduct || std::none_of(layout.routes.begin(), layout.routes.end(), [](const RailRoute& r) { return std::find(r.deck.begin(), r.deck.end(), kRailHigh) != r.deck.end(); })) {
        return out;
    }
    district::Output track = railDressTrack(map, defs, nullptr, layout, 0, 0.0f);
    if (const auto at = track.pieces.find("VN_RW_Pier"); at != track.pieces.end()) {
        out.pieces[at->first] = std::move(at->second);
    }
    return out;
}

int railSolids(Map& map, const DefDatabase& defs, const district::Output& stands) {
    if (stands.pieces.empty() || defs.dataRoot().empty()) {
        return 0;
    }
    std::ifstream file(defs.dataRoot() + "/city/district_pieces.json", std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    district::PieceBook book;
    if (!file || !district::readPieceBook(text.str(), book)) {
        return 0;
    }
    const float w = static_cast<float>(map.width());
    const float h = static_cast<float>(map.height());
    std::vector<SolidPlate> plates = district::placedSolids(stands, book, {w * 0.5, h * 0.5}, std::hypot(w, h));
    std::erase_if(plates, [&](SolidPlate& p) {
        if (p.maxX <= 0.0f || p.maxY <= 0.0f || p.minX >= w || p.minY >= h) {
            return true;
        }
        // Shapes count from the ground they stand on; a platform's own slabs are that ground.
        const CellPos c{std::clamp(static_cast<int>((p.minX + p.maxX) * 0.5f), 0, map.width() - 1),
                        std::clamp(static_cast<int>((p.minY + p.maxY) * 0.5f), 0, map.height() - 1), 0};
        const float floor = map.hasDeck(c) ? map.deckHeight(c) : map.groundHeight(c);
        p.zMin -= floor;
        p.zMax -= floor;
        return !p.blocksWalkers();
    });
    for (size_t i = 0; i < plates.size(); ++i) {
        plates[i].building = kRailStandSolids;
        plates[i].level = 0;
        plates[i].piece = static_cast<uint16_t>(i & 0xFFFFu);
    }
    // Blocking a cell takes room from its neighbours, so look again until nothing changes (as the city does).
    for (int round = 0; round < 6; ++round) {
        map.solids().set(kRailStandSolids, plates, map);
        bool changed = false;
        for (const SolidPlate& p : plates) {
            for (int y = std::max(0, static_cast<int>(p.minY) - 1); y <= std::min(map.height() - 1, static_cast<int>(p.maxY) + 1); ++y) {
                for (int x = std::max(0, static_cast<int>(p.minX) - 1); x <= std::min(map.width() - 1, static_cast<int>(p.maxX) + 1); ++x) {
                    const CellPos c{x, y, 0};
                    if (!map.walkable(c) || map.solids().cellState(c) != SolidCell::Full) {
                        continue;
                    }
                    const float top = p.zMax;
                    map.setBuilding(c, kNoEntity, Passage::Blocked, static_cast<uint8_t>(std::clamp(top * 10.0f, 1.0f, 254.0f)));
                    changed = true;
                }
            }
        }
        if (!changed) {
            break;
        }
    }
    return static_cast<int>(plates.size());
}

}  // namespace colony
