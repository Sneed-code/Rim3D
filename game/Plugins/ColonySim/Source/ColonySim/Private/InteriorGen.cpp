#include "ColonySim/InteriorGen.h"

#include "ColonySim/Random.h"

#include "ProcgenJson.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <utility>

namespace colony {
namespace interiors {

namespace {

// All internal helpers carry the interiorGen prefix for unity-build safety.

constexpr uint64_t kInteriorGenSaltPartition = 0x1A2B3C4D5E6F7001ULL;
constexpr uint64_t kInteriorGenSaltOpenings  = 0x2B3C4D5E6F708102ULL;
constexpr uint64_t kInteriorGenSaltSurfaces  = 0x3C4D5E6F70819203ULL;
constexpr uint64_t kInteriorGenSaltFurniture = 0x4D5E6F708192A304ULL;
constexpr uint64_t kInteriorGenSaltClutter   = 0x5E6F708192A3B405ULL;
constexpr uint64_t kInteriorGenSaltState     = 0x6F708192A3B4C506ULL;
constexpr uint64_t kInteriorGenSaltLights    = 0x708192A3B4C5D607ULL;

uint64_t interiorGenHashString(uint64_t seed, const std::string& text) {
    uint64_t h = seed;
    for (unsigned char ch : text) {
        h = colony::splitMix64(h ^ static_cast<uint64_t>(ch));
    }
    return h;
}

int interiorGenRoll(colony::Rng& rng, int bound) {
    if (bound <= 1) {
        return 0;
    }
    return static_cast<int>(rng.below(static_cast<uint32_t>(bound)));
}

int interiorGenClamp(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float interiorGenClampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

int interiorGenWealthRank(const std::string& w) {
    if (w == "rich") return 2;
    if (w == "middle") return 1;
    return 0;
}

int interiorGenWealthRankEnum(WealthTier w) {
    return static_cast<int>(w);
}

int interiorGenIdx(int x, int y, int width) {
    return y * width + x;
}

bool interiorGenInBounds(int x, int y, int width, int depth) {
    return x >= 0 && y >= 0 && x < width && y < depth;
}

bool interiorGenIsWalkableCell(CellKind k) {
    return k == CellKind::Floor || k == CellKind::Door || k == CellKind::Stair || k == CellKind::Breach;
}

void interiorGenRotateFootprint(int w, int d, int yawDeg, int& rotW, int& rotD) {
    const int q = ((yawDeg % 360) + 360) % 360;
    if (q == 90 || q == 270) {
        rotW = d;
        rotD = w;
    } else {
        rotW = w;
        rotD = d;
    }
}

void interiorGenRotateLocalCell(int lx, int ly, int w, int d, int yawDeg, int& outDx, int& outDy) {
    const int q = ((yawDeg % 360) + 360) % 360;
    if (q == 0) {
        outDx = lx;
        outDy = ly;
    } else if (q == 90) {
        outDx = d - 1 - ly;
        outDy = lx;
    } else if (q == 180) {
        outDx = w - 1 - lx;
        outDy = d - 1 - ly;
    } else {
        outDx = ly;
        outDy = w - 1 - lx;
    }
}

MountMode interiorGenParseMount(const std::string& s) {
    if (s == "wall") return MountMode::Wall;
    if (s == "ceiling") return MountMode::Ceiling;
    if (s == "rug") return MountMode::Rug;
    if (s == "tabletop") return MountMode::Tabletop;
    return MountMode::Floor;
}

bool interiorGenIsHubRoom(const std::string& rt) {
    return rt == "corridor" || rt == "entry" || rt == "living" || rt == "living_dining" || rt == "guard_room" ||
           rt == "sales_general" || rt == "sales_apothecary" || rt == "sales_arms" ||
           rt == "sales_tailor" || rt == "bar_floor" || rt == "warehouse_bay" ||
           rt == "workshop_bay" || rt == "factory_floor" || rt == "market_hall" ||
           rt == "office_open" || rt == "court_hall" || rt == "nave" ||
           rt == "bunk_hall" || rt == "lab_room" || rt == "ward";
}

bool interiorGenIsPrivateLeaf(const std::string& rt) {
    return rt == "bathroom" || rt == "holding_cell" || rt == "vault" ||
           rt == "evidence_room" || rt == "server_room" || rt == "storage";
}

struct InteriorGenRect {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    std::string roomType;
};

bool interiorGenIsOpenPlan(const std::string& rt) {
    return rt == "living" || rt == "living_dining" || rt == "dining" || rt == "kitchen";
}

int interiorGenMinSpan(const std::string& rt) {
    return (rt == "bathroom") ? 2 : 3;
}

// Splits a strip into rooms whose widths follow their real sizes: a bath stays 2-3 m, big rooms take what is left.
void interiorGenSplitStrip(const InteriorGenRect& strip, bool alongY, std::vector<std::string> types,
                           const Json& roomTypes, colony::Rng& rng, std::vector<InteriorGenRect>& out) {
    const int span = alongY ? (strip.y1 - strip.y0 + 1) : (strip.x1 - strip.x0 + 1);
    const int thick = alongY ? (strip.x1 - strip.x0 + 1) : (strip.y1 - strip.y0 + 1);
    if (span <= 0 || thick <= 0 || types.empty()) {
        return;
    }
    // Too many rooms: drop spare rooms from the end first, a bathroom last of all.
    auto needed = [&]() {
        int n = static_cast<int>(types.size()) - 1;
        for (const std::string& t : types) n += interiorGenMinSpan(t);
        return n;
    };
    while (types.size() > 1 && needed() > span) {
        size_t drop = types.size() - 1;
        if (types[drop] == "bathroom" && drop > 0) --drop;
        types.erase(types.begin() + static_cast<std::ptrdiff_t>(drop));
    }
    std::vector<int> seg;
    std::vector<float> want;
    int used = static_cast<int>(types.size()) - 1;
    for (const std::string& t : types) {
        const float area = roomTypes.contains(t) ? roomTypes[t].value("targetArea", 14.0f) : 14.0f;
        want.push_back(std::max(1.0f, area / static_cast<float>(thick)) * rng.range(0.82f, 1.25f));
        seg.push_back(std::min(interiorGenMinSpan(t), span));
        used += seg.back();
    }
    for (; used < span; ++used) {
        size_t best = seg.size();
        float bestNeed = -1.0f;
        for (size_t i = 0; i < seg.size(); ++i) {
            if (types[i] == "bathroom" && seg[i] >= 3 && types.size() > 1) continue;
            const float need = want[i] / static_cast<float>(seg[i]);
            if (need > bestNeed) {
                bestNeed = need;
                best = i;
            }
        }
        ++seg[best == seg.size() ? 0 : best];
    }
    int cursor = alongY ? strip.y0 : strip.x0;
    for (size_t i = 0; i < seg.size(); ++i) {
        InteriorGenRect r = strip;
        if (alongY) {
            r.y0 = cursor;
            r.y1 = std::min(strip.y1, cursor + seg[i] - 1);
        } else {
            r.x0 = cursor;
            r.x1 = std::min(strip.x1, cursor + seg[i] - 1);
        }
        cursor += seg[i] + 1;  // +1 leaves a 1-cell InnerWall between rooms
        r.roomType = types[i];
        if (r.x1 < r.x0 || r.y1 < r.y0) continue;
        // A deep strip would make a bath like a corridor: keep it 3 m deep and use the rest as a store.
        if (r.roomType == "bathroom" && thick >= 6) {
            InteriorGenRect rest = r;
            rest.roomType = "storage";
            if (alongY) {
                r.x1 = r.x0 + 2;
                rest.x0 = r.x1 + 2;
            } else {
                r.y1 = r.y0 + 2;
                rest.y0 = r.y1 + 2;
            }
            out.push_back(rest);
        }
        out.push_back(r);
    }
}

// Homes: open living, dining and kitchen at the street, a short hall behind them, bedrooms at the back, and the bath
// behind the kitchen so both share one plumbing wall. The first bedroom takes the end of the hall and runs deeper.
bool interiorGenHomeGround(const std::vector<std::string>& roomList, int ix0, int iy0, int ix1, int iy1,
                           bool wetEast, const Json& roomTypes, colony::Rng& rng,
                           std::vector<InteriorGenRect>& outRects) {
    const int iw = ix1 - ix0 + 1;
    const int id = iy1 - iy0 + 1;
    std::vector<std::string> beds;
    bool hasBath = false, hasDining = false, hasKitchen = false;
    for (const std::string& rt : roomList) {
        if (rt == "bathroom") hasBath = true;
        else if (rt == "dining") hasDining = true;
        else if (rt == "kitchen") hasKitchen = true;
        else if (rt != "living" && rt != "entry") beds.push_back(rt);
    }
    if (iw < 9 || id < 10 || beds.empty() || !hasBath) {
        return false;
    }
    auto put = [&](int x0, int y0, int x1, int y1, const std::string& rt) {
        if (!wetEast) {
            const int a = ix0 + ix1 - x1;
            const int b = ix0 + ix1 - x0;
            x0 = a;
            x1 = b;
        }
        outRects.push_back({x0, y0, x1, y1, rt});
    };
    const int rearD = interiorGenClamp(id * (34 + interiorGenRoll(rng, 10)) / 100, 3, std::min(5, id - 7));
    const int rearY = iy1 - rearD + 1;
    const int hallY = rearY - 2;
    const int frontY1 = hallY - 2;
    // Rear row from the dry side: main bedroom, more bedrooms while they fit, bath at the wet end.
    const int bathW = (iw >= 14 && interiorGenRoll(rng, 2) == 0) ? 3 : 2;
    const int bathX0 = ix1 - bathW + 1;
    int left = bathX0 - 2 - ix0 + 1;  // cells for bedrooms and the walls between them
    size_t count = beds.size();
    while (count > 1 && static_cast<int>(count) * 3 + static_cast<int>(count) - 1 > left) --count;
    const int mainW = (count == 1) ? left
                                   : interiorGenClamp(left * (42 + interiorGenRoll(rng, 14)) / 100, 3,
                                                      left - (static_cast<int>(count) - 1) * 4);
    const bool hall = count > 1;
    if (hall) {
        put(ix0, hallY, ix0 + mainW - 1, iy1, beds[0]);
        std::vector<InteriorGenRect> strip;
        interiorGenSplitStrip({ix0 + mainW + 1, rearY, bathX0 - 2, iy1, ""}, false,
                              std::vector<std::string>(beds.begin() + 1, beds.begin() + static_cast<std::ptrdiff_t>(count)),
                              roomTypes, rng, strip);
        for (const InteriorGenRect& r : strip) put(r.x0, r.y0, r.x1, r.y1, r.roomType);
        put(bathX0, rearY, ix1, iy1, "bathroom");
        put(ix0 + mainW + 1, hallY, ix1, hallY, "corridor");
    } else {
        put(ix0, rearY, bathX0 - 2, iy1, beds[0]);
        put(bathX0, rearY, ix1, iy1, "bathroom");
    }
    const int fy1 = hall ? frontY1 : rearY - 2;
    const int fw = iw - (hasKitchen ? 1 : 0);
    if (!hasKitchen) {
        put(ix0, iy0, ix1, fy1, "living");
        return true;
    }
    const int frontD = fy1 - iy0 + 1;
    const int kitW = interiorGenClamp(static_cast<int>(std::lround(13.0f * rng.range(0.85f, 1.2f) / static_cast<float>(frontD))), 4, 5);
    const int kx0 = ix1 - kitW + 1;
    const int day = fw - kitW;
    if (hasDining && day >= 10) {
        const int dinW = interiorGenClamp(day * (36 + interiorGenRoll(rng, 8)) / 100, 4, 5);
        put(ix0, iy0, kx0 - 2 - dinW - 1, fy1, "living");
        put(kx0 - 1 - dinW, iy0, kx0 - 2, fy1, "dining");
    } else {
        put(ix0, iy0, kx0 - 2, fy1, hasDining && day >= 6 ? "living_dining" : "living");
    }
    put(kx0, iy0, ix1, fy1, "kitchen");
    return true;
}

// Rooms on both sides of a hall that sits off centre; the largest room can close the end of the hall.
bool interiorGenTwoSides(const std::vector<std::string>& roomList, int ix0, int iy0, int ix1, int iy1,
                         bool crossRoom, bool wetEast, const Json& roomTypes, colony::Rng& rng,
                         std::vector<InteriorGenRect>& outRects) {
    const int iw = ix1 - ix0 + 1;
    const int id = iy1 - iy0 + 1;
    if (iw < 10 || id < 6) {
        return false;
    }
    const int slack = (iw - 2 - 2) / 2 - 3;  // how far the hall may move from the centre
    int cx0 = ix0 + (iw - 2) / 2;
    if (slack > 0) cx0 += interiorGenRoll(rng, 2 * std::min(slack, 2) + 1) - std::min(slack, 2);
    const int cx1 = cx0 + 1;
    std::vector<std::string> rooms;
    for (const std::string& rt : roomList) {
        if (rt != "entry" && rt != "corridor") rooms.push_back(rt);
    }
    int yEnd = iy1;
    if (crossRoom && rooms.size() >= 4 && id >= 11) {
        size_t big = 0;
        float bigArea = 0.0f;
        for (size_t i = 0; i < rooms.size(); ++i) {
            const float a = roomTypes.contains(rooms[i]) ? roomTypes[rooms[i]].value("targetArea", 14.0f) : 14.0f;
            if (a > bigArea) {
                bigArea = a;
                big = i;
            }
        }
        const int depth = interiorGenClamp(static_cast<int>(std::lround(bigArea / static_cast<float>(iw))) + 1, 4, id - 7);
        outRects.push_back({ix0, iy1 - depth + 1, ix1, iy1, rooms[big]});
        rooms.erase(rooms.begin() + static_cast<std::ptrdiff_t>(big));
        yEnd = iy1 - depth - 1;
    }
    outRects.push_back({cx0, iy0, cx1, yEnd, "corridor"});
    // Wet rooms go to one side so they share pipes; the rest balance by floor area.
    std::vector<std::string> side[2];
    float load[2] = {0.0f, 0.0f};
    const size_t wet = wetEast ? 1 : 0;
    for (const std::string& rt : rooms) {
        const float a = roomTypes.contains(rt) ? roomTypes[rt].value("targetArea", 14.0f) : 14.0f;
        size_t k = (load[0] <= load[1]) ? 0 : 1;
        if (rt == "bathroom" || rt == "kitchen") k = wet;
        side[k].push_back(rt);
        load[k] += a;
    }
    for (std::vector<std::string>& v : side) {
        if (v.empty()) v.push_back("storage");
        std::stable_sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) {
            const auto rank = [](const std::string& t) { return t == "kitchen" ? 1 : (t == "bathroom" ? 2 : 0); };
            return rank(a) < rank(b);
        });
    }
    interiorGenSplitStrip({ix0, iy0, cx0 - 2, yEnd, ""}, true, side[0], roomTypes, rng, outRects);
    interiorGenSplitStrip({cx1 + 2, iy0, ix1, yEnd, ""}, true, side[1], roomTypes, rng, outRects);
    return true;
}

void interiorGenBuildLevelRects(const std::string& pattern, int level,
                                const std::vector<std::string>& roomList,
                                int ix0, int iy0, int ix1, int iy1,
                                bool wetEast, const Json& roomTypes,
                                colony::Rng& rng,
                                std::vector<InteriorGenRect>& outRects) {
    const int iw = ix1 - ix0 + 1;
    const int id = iy1 - iy0 + 1;
    if (iw <= 0 || id <= 0 || roomList.empty()) {
        return;
    }
    if (iw < 5 || id < 5) {
        outRects.push_back({ix0, iy0, ix1, iy1, roomList[0]});
        return;
    }
    const auto tail = [&](size_t from, const char* spare) {
        std::vector<std::string> v;
        for (size_t i = from; i < roomList.size(); ++i) v.push_back(roomList[i]);
        if (v.empty()) v.push_back(spare);
        return v;
    };
    const std::string second = roomList[roomList.size() > 1 ? 1 : 0];

    // Upper floors of shops and houses are homes or bedrooms around a landing, whatever is below them.
    bool sleeps = false;
    for (const std::string& rt : roomList) {
        sleeps = sleeps || rt == "bedroom" || rt == "master_bedroom" || rt == "guest_room";
    }
    if (level > 0 && sleeps &&
        interiorGenTwoSides(roomList, ix0, iy0, ix1, iy1, false, wetEast, roomTypes, rng, outRects)) {
        return;
    }

    if (pattern == "front_back_commercial") {
        // Open shop or bar floor at the street, two or three rooms behind it.
        const int frontFrac = 54 + interiorGenRoll(rng, 13);
        const int yWall = interiorGenClamp(iy0 + (id * frontFrac) / 100, iy0 + 3, iy1 - 3);
        if (yWall - iy0 < 3 || iy1 - yWall < 2) {
            outRects.push_back({ix0, iy0, ix1, iy1, roomList[0]});
            return;
        }
        std::vector<std::string> rear = tail(1, "storage");
        if (!wetEast) std::reverse(rear.begin(), rear.end());
        outRects.push_back({ix0, iy0, ix1, yWall - 1, roomList[0]});
        interiorGenSplitStrip({ix0, yWall + 1, ix1, iy1, ""}, false, rear, roomTypes, rng, outRects);
        return;
    }

    if (pattern == "open_hall_with_ancillary") {
        // One big hall with its support rooms down one side or across the back.
        const std::vector<std::string> aux = tail(1, "storage");
        if (iw >= id + 1 && iw >= 9) {
            const int auxW = interiorGenClamp(iw * (24 + interiorGenRoll(rng, 10)) / 100, 3, 5);
            if (iw - auxW - 1 >= 5) {
                if (wetEast) {
                    outRects.push_back({ix0, iy0, ix1 - auxW - 1, iy1, roomList[0]});
                    interiorGenSplitStrip({ix1 - auxW + 1, iy0, ix1, iy1, ""}, true, aux, roomTypes, rng, outRects);
                } else {
                    outRects.push_back({ix0 + auxW + 1, iy0, ix1, iy1, roomList[0]});
                    interiorGenSplitStrip({ix0, iy0, ix0 + auxW - 1, iy1, ""}, true, aux, roomTypes, rng, outRects);
                }
                return;
            }
        }
        const int auxD = interiorGenClamp(id / 3, 3, 5);
        const int yWall = iy1 - auxD;
        if (yWall - iy0 >= 4) {
            outRects.push_back({ix0, iy0, ix1, yWall - 1, roomList[0]});
            interiorGenSplitStrip({ix0, yWall + 1, ix1, iy1, ""}, false, aux, roomTypes, rng, outRects);
            return;
        }
        outRects.push_back({ix0, iy0, ix1, iy1, roomList[0]});
        return;
    }

    if (pattern == "double_loaded_corridor") {
        if (interiorGenTwoSides(roomList, ix0, iy0, ix1, iy1, true, wetEast, roomTypes, rng, outRects)) {
            return;
        }
        const int yWall = iy0 + id / 2;
        outRects.push_back({ix0, iy0, ix1, yWall - 1, roomList[0]});
        interiorGenSplitStrip({ix0, yWall + 1, ix1, iy1, ""}, false, tail(1, "bedroom"), roomTypes, rng, outRects);
        return;
    }

    if (pattern == "civic_monumental") {
        // Front foyer or guard room, a central hall behind it, wings on one or both sides.
        const int frontD = interiorGenClamp(id * (22 + interiorGenRoll(rng, 8)) / 100, 3, 4);
        const int yFront = iy0 + frontD;
        if (iy1 - yFront < 4) {
            outRects.push_back({ix0, iy0, ix1, iy1, roomList[0]});
            return;
        }
        outRects.push_back({ix0, iy0, ix1, yFront - 1, roomList[0]});
        const int bodyY0 = yFront + 1;
        const std::vector<std::string> wings = tail(2, "storage");
        if (iw >= 14) {
            const int wide = interiorGenClamp(iw / 4 + interiorGenRoll(rng, 2), 3, 5);
            const int slim = interiorGenClamp(wide - interiorGenRoll(rng, 2), 3, 5);
            const int xL = ix0 + (wetEast ? wide : slim);
            const int xR = ix1 - (wetEast ? slim : wide);
            if (xR - xL >= 6) {
                std::vector<std::string> leftW, rightW;
                for (const std::string& rt : wings) {
                    (leftW.size() <= rightW.size() ? leftW : rightW).push_back(rt);
                }
                if (rightW.empty()) rightW.push_back("bathroom");
                outRects.push_back({xL + 1, bodyY0, xR - 1, iy1, second});
                interiorGenSplitStrip({ix0, bodyY0, xL - 1, iy1, ""}, true, leftW, roomTypes, rng, outRects);
                interiorGenSplitStrip({xR + 1, bodyY0, ix1, iy1, ""}, true, rightW, roomTypes, rng, outRects);
                return;
            }
        }
        const int wingW = interiorGenClamp(iw / 3, 3, 5);
        const int xWall = ix1 - wingW;
        if (xWall - ix0 >= 4) {
            outRects.push_back({ix0, bodyY0, xWall - 1, iy1, second});
            interiorGenSplitStrip({xWall + 1, bodyY0, ix1, iy1, ""}, true, wings, roomTypes, rng, outRects);
            return;
        }
        outRects.push_back({ix0, bodyY0, ix1, iy1, second});
        return;
    }

    // "residential_suite"
    if (interiorGenHomeGround(roomList, ix0, iy0, ix1, iy1, wetEast, roomTypes, rng, outRects)) {
        return;
    }
    const int yWall = interiorGenClamp(iy0 + (id * (45 + interiorGenRoll(rng, 10))) / 100, iy0 + 3, iy1 - 3);
    if (yWall - iy0 < 3 || iy1 - yWall < 3) {
        outRects.push_back({ix0, iy0, ix1, iy1, roomList[0]});
        return;
    }
    std::vector<std::string> frontTypes, rearTypes;
    for (const std::string& rt : roomList) {
        (interiorGenIsOpenPlan(rt) || rt == "entry" ? frontTypes : rearTypes).push_back(rt);
    }
    if (frontTypes.empty()) frontTypes.push_back(roomList[0]);
    if (rearTypes.empty()) rearTypes.push_back(second);
    interiorGenSplitStrip({ix0, iy0, ix1, yWall - 1, ""}, false, frontTypes, roomTypes, rng, outRects);
    interiorGenSplitStrip({ix0, yWall + 1, ix1, iy1, ""}, false, rearTypes, roomTypes, rng, outRects);
}

// Pass 1: Footprint mask, perimeter walls, architectural room partitioning, and room records.
void interiorGenPassPartition(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltPartition));
    const Json& btype = db.rules["buildingTypes"][plan.spec.buildingType];
    const std::string pattern = btype.value("layoutPattern", std::string("residential_suite"));

    std::vector<std::string> groundList;
    for (const auto& r : btype["groundRooms"]) {
        groundList.push_back(r.get<std::string>());
    }
    std::vector<std::string> upperList;
    for (const auto& r : btype["upperRooms"]) {
        upperList.push_back(r.get<std::string>());
    }
    if (upperList.empty()) {
        upperList = groundList;
    }

    const int w = plan.spec.width;
    const int d = plan.spec.depth;
    const size_t cellTotal = static_cast<size_t>(w * d);
    const bool wetEast = rng.below(2) == 0;  // kitchens and baths stack on the same side on every floor

    plan.levels.clear();
    plan.rooms.clear();

    for (int lv = 0; lv < plan.spec.storeys; ++lv) {
        const std::vector<uint8_t>* mask = (plan.spec.cellMask.size() == cellTotal) ? &plan.spec.cellMask : nullptr;
        if (static_cast<size_t>(lv) < plan.spec.levelMasks.size() &&
            plan.spec.levelMasks[static_cast<size_t>(lv)].size() == cellTotal) {
            mask = &plan.spec.levelMasks[static_cast<size_t>(lv)];
        }
        auto maskAt = [&](int x, int y) -> bool {
            if (!interiorGenInBounds(x, y, w, d)) return false;
            return mask == nullptr || (*mask)[static_cast<size_t>(interiorGenIdx(x, y, w))] != 0;
        };
        LevelGrid grid;
        grid.level = lv;
        grid.width = w;
        grid.depth = d;
        grid.cells.assign(static_cast<size_t>(w * d), CellKind::Outside);
        grid.roomIds.assign(static_cast<size_t>(w * d), -1);

        int ix0 = w, iy0 = d, ix1 = -1, iy1 = -1;
        for (int y = 0; y < d; ++y) {
            for (int x = 0; x < w; ++x) {
                if (!maskAt(x, y)) continue;
                const bool edge = !maskAt(x - 1, y) || !maskAt(x + 1, y) ||
                                  !maskAt(x, y - 1) || !maskAt(x, y + 1);
                if (edge) {
                    grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] = CellKind::OuterWall;
                } else {
                    grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] = CellKind::InnerWall;
                    ix0 = std::min(ix0, x);
                    iy0 = std::min(iy0, y);
                    ix1 = std::max(ix1, x);
                    iy1 = std::max(iy1, y);
                }
            }
        }

        if (ix1 < ix0 || iy1 < iy0) {
            plan.levels.push_back(std::move(grid));
            continue;
        }

        const std::vector<std::string>& rlist = (lv == 0) ? groundList : upperList;
        std::vector<InteriorGenRect> rects;
        interiorGenBuildLevelRects(pattern, lv, rlist, ix0, iy0, ix1, iy1, wetEast, db.rules["roomTypes"], rng, rects);

        // Paint provisional room labels inside interior cells.
        std::vector<std::string> cellType(static_cast<size_t>(w * d));
        std::vector<int> provId(static_cast<size_t>(w * d), -1);
        for (size_t ri = 0; ri < rects.size(); ++ri) {
            const InteriorGenRect& rc = rects[ri];
            for (int y = rc.y0; y <= rc.y1; ++y) {
                for (int x = rc.x0; x <= rc.x1; ++x) {
                    const size_t idx = static_cast<size_t>(interiorGenIdx(x, y, w));
                    if (grid.cells[idx] == CellKind::InnerWall) {
                        grid.cells[idx] = CellKind::Floor;
                        provId[idx] = static_cast<int>(ri);
                        cellType[idx] = rc.roomType;
                    }
                }
            }
        }

        // Flood-fill each provisional room so even non-rectangular masked footprints yield
        // strictly 4-connected RoomRecords.
        std::vector<uint8_t> visited(static_cast<size_t>(w * d), 0);
        const int dx4[4] = {1, -1, 0, 0};
        const int dy4[4] = {0, 0, 1, -1};
        for (int y = iy0; y <= iy1; ++y) {
            for (int x = ix0; x <= ix1; ++x) {
                const size_t sidx = static_cast<size_t>(interiorGenIdx(x, y, w));
                if (grid.cells[sidx] != CellKind::Floor || visited[sidx]) continue;

                const int pid = provId[sidx];
                const int newRoomId = static_cast<int>(plan.rooms.size());
                RoomRecord rec;
                rec.id = newRoomId;
                rec.level = lv;
                rec.roomType = cellType[sidx];
                const Json& rtJson = db.rules["roomTypes"][rec.roomType];
                rec.rimworldRole = rtJson.value("rimworldRole", std::string("None"));
                rec.floorDef = rtJson.value("floorDef", std::string("WoodFloor"));
                rec.minX = x;
                rec.maxX = x;
                rec.minY = y;
                rec.maxY = y;

                std::queue<std::pair<int, int>> q;
                q.push({x, y});
                visited[sidx] = 1;
                while (!q.empty()) {
                    const auto [cx, cy] = q.front();
                    q.pop();
                    const size_t cidx = static_cast<size_t>(interiorGenIdx(cx, cy, w));
                    grid.roomIds[cidx] = newRoomId;
                    ++rec.cellCount;
                    rec.minX = std::min(rec.minX, cx);
                    rec.maxX = std::max(rec.maxX, cx);
                    rec.minY = std::min(rec.minY, cy);
                    rec.maxY = std::max(rec.maxY, cy);
                    for (int k = 0; k < 4; ++k) {
                        const int nx = cx + dx4[k];
                        const int ny = cy + dy4[k];
                        if (!interiorGenInBounds(nx, ny, w, d)) continue;
                        const size_t nidx = static_cast<size_t>(interiorGenIdx(nx, ny, w));
                        if (!visited[nidx] && grid.cells[nidx] == CellKind::Floor && provId[nidx] == pid) {
                            visited[nidx] = 1;
                            q.push({nx, ny});
                        }
                    }
                }
                plan.rooms.push_back(std::move(rec));
            }
        }

        plan.levels.push_back(std::move(grid));
    }
}

struct InteriorGenWallCand {
    int x = 0;
    int y = 0;
    int roomA = -1;
    int roomB = -1;
    int yawDeg = 0;
};

// Pass 2: Main entry door, interior connecting doors (spanning tree + logical loops),
// exterior windows, and multi-storey stair shaft.
void interiorGenPassOpenings(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltOpenings));
    const Json& eraJson = db.rules["eras"][eraName(plan.spec.era)];
    const bool preferAutodoor = eraJson.value("preferAutodoor", false);
    const int w = plan.spec.width;
    const int d = plan.spec.depth;

    plan.openings.clear();

    // Helper to pick door defName for a room.
    auto doorDefForRoom = [&](int roomId) -> std::string {
        if (roomId < 0 || roomId >= static_cast<int>(plan.rooms.size())) return "Door";
        const Json& rt = db.rules["roomTypes"][plan.rooms[static_cast<size_t>(roomId)].roomType];
        std::string def = rt.value("doorStyle", std::string("Door"));
        if (def == "Door" && preferAutodoor && plan.spec.wealth == WealthTier::Rich) {
            def = "Autodoor";
        }
        return def;
    };

    for (size_t li = 0; li < plan.levels.size(); ++li) {
        LevelGrid& grid = plan.levels[li];
        const int lv = grid.level;

        // 2a. Ground floor exterior entry door facing frontSide (default South y=0).
        if (lv == 0) {
            struct ExtCand {
                int wx, wy, ix, iy, roomId, yaw, score;
            };
            std::vector<ExtCand> cands;
            const int centerX = w / 2;
            const int centerY = d / 2;

            auto tryEdge = [&](int wx, int wy, int ix, int iy, int yaw) {
                if (!interiorGenInBounds(wx, wy, w, d) || !interiorGenInBounds(ix, iy, w, d)) return;
                if (grid.cells[static_cast<size_t>(interiorGenIdx(wx, wy, w))] != CellKind::OuterWall) return;
                if (grid.cells[static_cast<size_t>(interiorGenIdx(ix, iy, w))] != CellKind::Floor) return;
                const int rid = grid.roomIds[static_cast<size_t>(interiorGenIdx(ix, iy, w))];
                if (rid < 0) return;
                const std::string& rt = plan.rooms[static_cast<size_t>(rid)].roomType;
                int score = 100;
                if (rt == "corridor" || rt == "entry") score += 80;
                else if (interiorGenIsHubRoom(rt)) score += 50;
                else if (interiorGenIsPrivateLeaf(rt)) score -= 60;
                score -= std::abs(wx - centerX) * 2 + std::abs(wy - centerY) * 2;
                cands.push_back({wx, wy, ix, iy, rid, yaw, score});
            };

            if (plan.spec.frontSide == FacadeSide::South) {
                for (int x = 1; x < w - 1; ++x) tryEdge(x, 0, x, 1, 0);
            } else if (plan.spec.frontSide == FacadeSide::North) {
                for (int x = 1; x < w - 1; ++x) tryEdge(x, d - 1, x, d - 2, 180);
            } else if (plan.spec.frontSide == FacadeSide::West) {
                for (int y = 1; y < d - 1; ++y) tryEdge(0, y, 1, y, 270);
            } else {
                for (int y = 1; y < d - 1; ++y) tryEdge(w - 1, y, w - 2, y, 90);
            }
            // Fallback for non-rectangular footprints whose front wall is inset.
            if (cands.empty()) {
                for (int y = 0; y < d; ++y) {
                    for (int x = 0; x < w; ++x) {
                        if (grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] != CellKind::OuterWall) continue;
                        tryEdge(x, y, x, y + 1, 0);
                        tryEdge(x, y, x, y - 1, 180);
                        tryEdge(x, y, x + 1, y, 270);
                        tryEdge(x, y, x - 1, y, 90);
                    }
                }
            }
            if (!cands.empty()) {
                std::sort(cands.begin(), cands.end(), [](const ExtCand& a, const ExtCand& b) {
                    if (a.score != b.score) return a.score > b.score;
                    return (a.wy != b.wy) ? (a.wy < b.wy) : (a.wx < b.wx);
                });
                const ExtCand& best = cands[0];
                grid.cells[static_cast<size_t>(interiorGenIdx(best.wx, best.wy, w))] = CellKind::Door;
                grid.entryX = best.ix;
                grid.entryY = best.iy;
                OpeningRecord op;
                op.level = lv;
                op.x = best.wx;
                op.y = best.wy;
                op.isWindow = false;
                op.isExterior = true;
                op.yawDeg = best.yaw;
                op.defName = doorDefForRoom(best.roomId);
                op.roomA = best.roomId;
                op.roomB = -1;
                const int opIdx = static_cast<int>(plan.openings.size());
                plan.openings.push_back(op);
                plan.rooms[static_cast<size_t>(best.roomId)].doorIndices.push_back(opIdx);
            }
        }

        // 2b. Interior connecting doors across InnerWalls between adjacent rooms on this level.
        std::map<std::pair<int, int>, std::vector<InteriorGenWallCand>> edgeCands;
        for (int y = 1; y < d - 1; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                if (grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] != CellKind::InnerWall) continue;
                const int rL = grid.roomIds[static_cast<size_t>(interiorGenIdx(x - 1, y, w))];
                const int rR = grid.roomIds[static_cast<size_t>(interiorGenIdx(x + 1, y, w))];
                const int rD = grid.roomIds[static_cast<size_t>(interiorGenIdx(x, y - 1, w))];
                const int rU = grid.roomIds[static_cast<size_t>(interiorGenIdx(x, y + 1, w))];

                // Vertical wall separating room left & room right
                if (rL >= 0 && rR >= 0 && rL != rR && rD < 0 && rU < 0) {
                    const int a = std::min(rL, rR);
                    const int b = std::max(rL, rR);
                    edgeCands[{a, b}].push_back({x, y, a, b, 90});
                }
                // Horizontal wall separating room below & room above
                if (rD >= 0 && rU >= 0 && rD != rU && rL < 0 && rR < 0) {
                    const int a = std::min(rD, rU);
                    const int b = std::max(rD, rU);
                    edgeCands[{a, b}].push_back({x, y, a, b, 0});
                }
            }
        }

        // Collect rooms on this level.
        std::vector<int> levelRooms;
        for (const RoomRecord& r : plan.rooms) {
            if (r.level == lv) levelRooms.push_back(r.id);
        }

        // Score every candidate room-pair edge and run Kruskal's MST so hubs bridge leaves cleanly.
        struct ScoredEdge {
            int a, b, cost;
        };
        std::vector<ScoredEdge> edges;
        for (const auto& kv : edgeCands) {
            const int a = kv.first.first;
            const int b = kv.first.second;
            const std::string& rtA = plan.rooms[static_cast<size_t>(a)].roomType;
            const std::string& rtB = plan.rooms[static_cast<size_t>(b)].roomType;
            int cost = 50;
            if (rtA == "corridor" || rtB == "corridor" || rtA == "entry" || rtB == "entry") cost -= 35;
            else if (interiorGenIsHubRoom(rtA) || interiorGenIsHubRoom(rtB)) cost -= 20;
            if (interiorGenIsPrivateLeaf(rtA) && interiorGenIsPrivateLeaf(rtB)) cost += 80;
            if ((rtA == "kitchen" && rtB == "dining") || (rtA == "dining" && rtB == "kitchen")) cost -= 25;
            if ((rtA == "living" && rtB == "dining") || (rtA == "dining" && rtB == "living")) cost -= 20;
            // Nobody walks through a bedroom or a bath to get somewhere else, or enters a bath from a kitchen.
            const auto quiet = [](const std::string& t) {
                return t == "bathroom" || t == "bedroom" || t == "master_bedroom" || t == "guest_room" || t == "storage";
            };
            if (quiet(rtA) && quiet(rtB)) cost += 40;
            if ((rtA == "bathroom" && rtB == "kitchen") || (rtA == "kitchen" && rtB == "bathroom")) cost += 30;
            if ((rtA == "corridor" && rtB == "kitchen") || (rtA == "kitchen" && rtB == "corridor")) cost += 25;
            edges.push_back({a, b, cost});
        }
        std::sort(edges.begin(), edges.end(), [](const ScoredEdge& e1, const ScoredEdge& e2) {
            if (e1.cost != e2.cost) return e1.cost < e2.cost;
            return (e1.a != e2.a) ? (e1.a < e2.a) : (e1.b < e2.b);
        });

        std::map<int, int> dsu;
        for (int rid : levelRooms) dsu[rid] = rid;
        auto findRoot = [&](int x) {
            while (dsu[x] != x) {
                dsu[x] = dsu[dsu[x]];
                x = dsu[x];
            }
            return x;
        };

        auto placeDoorOnPair = [&](int a, int b) -> bool {
            const auto it = edgeCands.find({a, b});
            if (it == edgeCands.end() || it->second.empty()) return false;
            const auto& list = it->second;
            // Pick near midpoint of wall run so doors aren't jammed into corners.
            const size_t mid = list.size() / 2;
            const InteriorGenWallCand& chosen = list[mid];
            grid.cells[static_cast<size_t>(interiorGenIdx(chosen.x, chosen.y, w))] = CellKind::Door;
            OpeningRecord op;
            op.level = lv;
            op.x = chosen.x;
            op.y = chosen.y;
            op.isWindow = false;
            op.isExterior = false;
            op.yawDeg = chosen.yawDeg;
            op.defName = doorDefForRoom(a);
            op.roomA = a;
            op.roomB = b;
            const int opIdx = static_cast<int>(plan.openings.size());
            plan.openings.push_back(op);
            plan.rooms[static_cast<size_t>(a)].doorIndices.push_back(opIdx);
            plan.rooms[static_cast<size_t>(b)].doorIndices.push_back(opIdx);
            return true;
        };

        // Open plan: living, dining and kitchen join through a wide gap with no door leaf.
        auto placeArchOnPair = [&](int a, int b) -> bool {
            const auto it = edgeCands.find({a, b});
            if (it == edgeCands.end() || it->second.empty()) return false;
            const std::vector<InteriorGenWallCand>& list = it->second;
            const bool toKitchen = plan.rooms[static_cast<size_t>(a)].roomType == "kitchen" ||
                                   plan.rooms[static_cast<size_t>(b)].roomType == "kitchen";
            const size_t n = std::min<size_t>(toKitchen ? 2 : 3, list.size() > 2 ? list.size() - 1 : list.size());
            const size_t from = toKitchen ? 0 : (list.size() - n) / 2;  // a kitchen keeps its long wall free
            for (size_t i = from; i < from + n; ++i) {
                const InteriorGenWallCand& c = list[i];
                if (i > from && std::abs(c.x - list[i - 1].x) + std::abs(c.y - list[i - 1].y) != 1) break;
                grid.cells[static_cast<size_t>(interiorGenIdx(c.x, c.y, w))] = CellKind::Door;
                OpeningRecord op;
                op.level = lv;
                op.x = c.x;
                op.y = c.y;
                op.isArch = true;
                op.missingLeaf = true;
                op.yawDeg = c.yawDeg;
                op.defName = "Door";
                op.roomA = a;
                op.roomB = b;
                const int opIdx = static_cast<int>(plan.openings.size());
                plan.openings.push_back(op);
                plan.rooms[static_cast<size_t>(a)].doorIndices.push_back(opIdx);
                plan.rooms[static_cast<size_t>(b)].doorIndices.push_back(opIdx);
            }
            return true;
        };

        std::set<std::pair<int, int>> bridged;
        for (const ScoredEdge& e : edges) {
            if (!interiorGenIsOpenPlan(plan.rooms[static_cast<size_t>(e.a)].roomType) ||
                !interiorGenIsOpenPlan(plan.rooms[static_cast<size_t>(e.b)].roomType)) continue;
            const int ra = findRoot(e.a);
            const int rb = findRoot(e.b);
            if (ra != rb && placeArchOnPair(e.a, e.b)) {
                dsu[ra] = rb;
                bridged.insert({e.a, e.b});
            }
        }
        for (const ScoredEdge& e : edges) {
            const int ra = findRoot(e.a);
            const int rb = findRoot(e.b);
            if (ra != rb) {
                dsu[ra] = rb;
                if (placeDoorOnPair(e.a, e.b)) {
                    bridged.insert({e.a, e.b});
                }
            }
        }
        // 2c. Exterior windows on OuterWalls (skipping party walls, corners, doors, T-junctions).
        const int dx4[4] = {0, 1, 0, -1};
        const int dy4[4] = {1, 0, -1, 0};
        const int wallYaw[4] = {0, 270, 180, 90};
        for (int y = 0; y < d; ++y) {
            for (int x = 0; x < w; ++x) {
                if (grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] != CellKind::OuterWall) continue;
                if (x == 0 && plan.spec.partyLeft) continue;
                if (x == w - 1 && plan.spec.partyRight) continue;
                if (y == d - 1 && plan.spec.partyBack) continue;
                // Skip corners (outer wall cells without 2 opposite wall neighbors).
                const bool wallLR = interiorGenInBounds(x - 1, y, w, d) && interiorGenInBounds(x + 1, y, w, d) &&
                                    (grid.cells[static_cast<size_t>(interiorGenIdx(x - 1, y, w))] == CellKind::OuterWall ||
                                     grid.cells[static_cast<size_t>(interiorGenIdx(x - 1, y, w))] == CellKind::Window) &&
                                    (grid.cells[static_cast<size_t>(interiorGenIdx(x + 1, y, w))] == CellKind::OuterWall ||
                                     grid.cells[static_cast<size_t>(interiorGenIdx(x + 1, y, w))] == CellKind::Window);
                const bool wallUD = interiorGenInBounds(x, y - 1, w, d) && interiorGenInBounds(x, y + 1, w, d) &&
                                    (grid.cells[static_cast<size_t>(interiorGenIdx(x, y - 1, w))] == CellKind::OuterWall ||
                                     grid.cells[static_cast<size_t>(interiorGenIdx(x, y - 1, w))] == CellKind::Window) &&
                                    (grid.cells[static_cast<size_t>(interiorGenIdx(x, y + 1, w))] == CellKind::OuterWall ||
                                     grid.cells[static_cast<size_t>(interiorGenIdx(x, y + 1, w))] == CellKind::Window);
                if (!wallLR && !wallUD) continue;

                // Ensure no adjacent Door or Window (keeps spacing crisp) and inward neighbor is a Floor.
                bool nearOpening = false;
                for (int k = 0; k < 4; ++k) {
                    const int nx = x + dx4[k];
                    const int ny = y + dy4[k];
                    if (!interiorGenInBounds(nx, ny, w, d)) continue;
                    const CellKind nk = grid.cells[static_cast<size_t>(interiorGenIdx(nx, ny, w))];
                    if (nk == CellKind::Door || nk == CellKind::Window) nearOpening = true;
                }
                if (nearOpening) continue;

                int inRoom = -1;
                int yaw = 0;
                for (int k = 0; k < 4; ++k) {
                    const int nx = x + dx4[k];
                    const int ny = y + dy4[k];
                    if (!interiorGenInBounds(nx, ny, w, d)) continue;
                    if (grid.cells[static_cast<size_t>(interiorGenIdx(nx, ny, w))] == CellKind::Floor) {
                        inRoom = grid.roomIds[static_cast<size_t>(interiorGenIdx(nx, ny, w))];
                        yaw = wallYaw[k];
                        break;
                    }
                }
                if (inRoom < 0) continue;
                const Json& rt = db.rules["roomTypes"][plan.rooms[static_cast<size_t>(inRoom)].roomType];
                if (!rt.value("windowsAllowed", true)) continue;
                const int spacing = std::max(2, rt.value("windowSpacing", 3));
                const int coord = wallLR ? x : y;
                if ((coord % spacing) != 0) continue;

                grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] = CellKind::Window;
                OpeningRecord op;
                op.level = lv;
                op.x = x;
                op.y = y;
                op.isWindow = true;
                op.isExterior = true;
                op.yawDeg = yaw;
                op.defName = "Window";
                op.roomA = inRoom;
                op.roomB = -1;
                plan.openings.push_back(op);
            }
        }
    }

    // 2d. Multi-storey stair placement (connecting level lv to lv+1).
    if (plan.levels.size() > 1) {
        int bestX = -1, bestY = -1, bestScore = -100000;
        const LevelGrid& g0 = plan.levels[0];
        for (int y = 2; y < d - 3; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                bool okAll = true;
                int score = 0;
                for (size_t li = 0; li < plan.levels.size(); ++li) {
                    const LevelGrid& gl = plan.levels[li];
                    // Need 1x3 stair cells (x, y..y+2) plus clear approach at (x, y-1) all Floor in same room
                    const int r0 = gl.roomIds[static_cast<size_t>(interiorGenIdx(x, y, w))];
                    if (r0 < 0) { okAll = false; break; }
                    for (int dy = -1; dy <= 2; ++dy) {
                        const int cy = y + dy;
                        if (!interiorGenInBounds(x, cy, w, d) ||
                            gl.cells[static_cast<size_t>(interiorGenIdx(x, cy, w))] != CellKind::Floor ||
                            gl.roomIds[static_cast<size_t>(interiorGenIdx(x, cy, w))] != r0) {
                            okAll = false;
                            break;
                        }
                    }
                    if (!okAll) break;
                    // Don't sit directly on level 0 entrance cell
                    if (li == 0 && x == g0.entryX && (y - 1 <= g0.entryY && g0.entryY <= y + 2)) {
                        okAll = false;
                        break;
                    }
                    const std::string& rt = plan.rooms[static_cast<size_t>(r0)].roomType;
                    if (rt == "corridor" || rt == "entry") score += 40;
                    else if (interiorGenIsHubRoom(rt)) score += 20;
                    else if (interiorGenIsPrivateLeaf(rt)) score -= 40;
                }
                if (okAll && score > bestScore) {
                    bestScore = score;
                    bestX = x;
                    bestY = y;
                }
            }
        }
        if (bestX >= 0) {
            for (size_t li = 0; li < plan.levels.size(); ++li) {
                LevelGrid& gl = plan.levels[li];
                if (li > 0) {
                    gl.entryX = bestX;
                    gl.entryY = bestY - 1;
                }
                if (li + 1 < plan.levels.size()) {
                    for (int dy = 0; dy < 3; ++dy) {
                        gl.cells[static_cast<size_t>(interiorGenIdx(bestX, bestY + dy, w))] = CellKind::Stair;
                    }
                }
            }
            // Place actual Stairs pieces on levels 0..storeys-2
            const Json& stairProp = db.props["props"]["Stairs"];
            const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);
            for (size_t li = 0; li + 1 < plan.levels.size(); ++li) {
                PlacedPiece p;
                p.id = static_cast<int>(plan.pieces.size());
                p.level = static_cast<int>(li);
                p.roomId = plan.levels[li].roomIds[static_cast<size_t>(interiorGenIdx(bestX, bestY, w))];
                p.propId = "Stairs";
                p.defName = "Stairs";
                p.source = stairProp.value("source", std::string("reused_game_def"));
                p.category = "access";
                p.mount = MountMode::Floor;
                p.passability = "Standable";
                p.cellX = bestX;
                p.cellY = bestY;
                p.footprintW = 1;
                p.footprintD = 3;
                p.position = {static_cast<float>(bestX) + 0.5f, static_cast<float>(bestY) + 1.5f,
                              static_cast<float>(li) * storeyH};
                p.sizeM = {0.92f, 2.85f, storeyH};
                p.yawDeg = 0.0f;
                p.hasInteract = true;
                p.interactX = bestX;
                p.interactY = bestY - 1;
                p.maxHp = stairProp["stats"].value("maxHitPoints", 200);
                p.hp = p.maxHp;
                plan.pieces.push_back(std::move(p));
            }
        } else {
            // Fallback upper level entry if footprint was too small for a 1x3 stair shaft
            for (size_t li = 1; li < plan.levels.size(); ++li) {
                LevelGrid& gl = plan.levels[li];
                for (int y = 1; y < d - 1 && gl.entryX < 0; ++y) {
                    for (int x = 1; x < w - 1; ++x) {
                        if (gl.cells[static_cast<size_t>(interiorGenIdx(x, y, w))] == CellKind::Floor) {
                            gl.entryX = x;
                            gl.entryY = y;
                            break;
                        }
                    }
                }
            }
        }
    }
    (void)rng;
}

// Pass 3: Floor and wall texture variantGroups & scan blend selection (zero monotony).
void interiorGenPassSurfaces(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltSurfaces));
    const Json& wt = db.rules["wealthTiers"][wealthName(plan.spec.wealth)];
    const Json& era = db.rules["eras"][eraName(plan.spec.era)];
    const Json& st = db.rules["states"][stateName(plan.spec.state)];
    const Json& pools = db.textures["variantPools"];
    const Json& groups = db.textures["variantGroups"];

    const float baseGrime = interiorGenClampF(
        wt.value("baseGrime", 0.28f) + era.value("grimeBias", 0.0f) + st.value("grimeAdd", 0.0f),
        0.0f, 1.0f);

    const auto& palette = era["tintPalette"];

    auto chooseSurface = [&](const std::string& rawPool, const Json& overrides,
                             const RoomRecord& room, uint64_t subSalt) -> SurfaceBlendChoice {
        SurfaceBlendChoice out;
        if (pools.empty()) {
            return out;  // the sim passes no textures: surfaces only matter to a preview
        }
        std::string poolId = rawPool;
        if (overrides.contains(poolId)) {
            poolId = overrides[poolId].get<std::string>();
        }
        if (!pools.contains(poolId) || !pools[poolId].is_array() || pools[poolId].empty()) {
            poolId = "floor_concrete";
        }
        out.poolId = poolId;

        // Spatial + room-seed hash ensures wide variety across rooms and across buildings!
        const uint64_t h = colony::splitMix64(
            plan.spec.seed ^ subSalt ^
            (static_cast<uint64_t>(room.id + 1) * 0x9E3779B97F4A7C15ULL) ^
            (static_cast<uint64_t>(room.minX / 4 + 17) * 0xBF58476D1CE4E5B9ULL) ^
            (static_cast<uint64_t>(room.minY / 4 + 31) * 0x94D049BB133111EBULL));
        colony::Rng localRng(h);

        const auto& grpList = pools[poolId];
        out.groupId = grpList[static_cast<size_t>(interiorGenRoll(localRng, static_cast<int>(grpList.size())))]
                          .get<std::string>();
        const auto& layerList = groups[out.groupId]["layers"];
        const int nLayers = static_cast<int>(layerList.size());
        const int idxA = interiorGenRoll(localRng, nLayers);
        int idxB = interiorGenRoll(localRng, nLayers);
        if (nLayers > 1 && idxB == idxA) {
            idxB = (idxA + 1) % nLayers;
        }
        out.primaryLayerId = layerList[static_cast<size_t>(idxA)].get<std::string>();
        out.secondaryLayerId = layerList[static_cast<size_t>(idxB)].get<std::string>();
        out.secondaryWeight = localRng.range(0.18f, 0.45f);

        if (palette.is_array() && !palette.empty()) {
            const auto& c = palette[static_cast<size_t>(interiorGenRoll(localRng, static_cast<int>(palette.size())))];
            out.tint = {c[0].get<float>(), c[1].get<float>(), c[2].get<float>()};
        }
        out.grime = interiorGenClampF(baseGrime + localRng.range(-0.08f, 0.08f), 0.0f, 1.0f);
        return out;
    };

    for (RoomRecord& room : plan.rooms) {
        const Json& rt = db.rules["roomTypes"][room.roomType];
        const std::string wallPool = rt.value("wallPool", std::string("wall_clean"));
        const std::string floorPool = rt.value("floorPool", std::string("floor_wood"));
        room.wallSurface = chooseSurface(wallPool, wt["wallPoolOverrides"], room, 0x1111ULL);
        room.floorSurface = chooseSurface(floorPool, wt["floorPoolOverrides"], room, 0x2222ULL);
        // Update floorDef if rich/poor override changed it
        if (plan.spec.wealth == WealthTier::Poor && room.floorDef == "Carpet") {
            room.floorDef = "WoodFloor";
        }
    }
    (void)rng;
}

// Local connectivity check: ensures all doors & interaction spots in room remain mutually reachable
// through unblocked floor cells inside the room.
bool interiorGenRoomStillConnected(const LevelGrid& grid,
                                   const std::vector<uint8_t>& blocked,
                                   const RoomRecord& room,
                                   const std::vector<std::pair<int, int>>& mustReach) {
    if (mustReach.empty()) return true;
    const int w = grid.width;
    const int d = grid.depth;

    // Pick first unblocked mustReach cell as BFS seed; if any mustReach cell is blocked, fail!
    for (const auto& pt : mustReach) {
        if (!interiorGenInBounds(pt.first, pt.second, w, d)) return false;
        const size_t idx = static_cast<size_t>(interiorGenIdx(pt.first, pt.second, w));
        if (blocked[idx] != 0) return false;
    }

    const int bw = room.maxX - room.minX + 1;
    const int bd = room.maxY - room.minY + 1;
    std::vector<uint8_t> vis(static_cast<size_t>(bw * bd), 0);
    std::queue<std::pair<int, int>> q;

    const auto start = mustReach[0];
    q.push(start);
    vis[static_cast<size_t>((start.second - room.minY) * bw + (start.first - room.minX))] = 1;

    const int dx4[4] = {1, -1, 0, 0};
    const int dy4[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        const auto [cx, cy] = q.front();
        q.pop();
        for (int k = 0; k < 4; ++k) {
            const int nx = cx + dx4[k];
            const int ny = cy + dy4[k];
            if (nx < room.minX || nx > room.maxX || ny < room.minY || ny > room.maxY) continue;
            const size_t lidx = static_cast<size_t>((ny - room.minY) * bw + (nx - room.minX));
            if (vis[lidx]) continue;
            const size_t gidx = static_cast<size_t>(interiorGenIdx(nx, ny, w));
            if (grid.roomIds[gidx] != room.id) continue;
            if (!interiorGenIsWalkableCell(grid.cells[gidx])) continue;
            if (blocked[gidx] == 1) continue;
            vis[lidx] = 1;
            q.push({nx, ny});
        }
    }

    for (const auto& pt : mustReach) {
        if (pt.first < room.minX || pt.first > room.maxX || pt.second < room.minY || pt.second > room.maxY) {
            return false;
        }
        if (!vis[static_cast<size_t>((pt.second - room.minY) * bw + (pt.first - room.minX))]) {
            return false;
        }
    }
    return true;
}

std::string interiorGenResolvePropId(const RuleDatabase& db, const FootprintSpec& spec, const std::string& rawId) {
    std::string id = rawId;
    const Json& fSubs = db.rules["factions"][factionName(spec.faction)]["substitutions"];
    if (fSubs.contains(id)) {
        id = fSubs[id].get<std::string>();
    }
    const Json& wSubs = db.rules["wealthTiers"][wealthName(spec.wealth)]["substitutions"];
    if (wSubs.contains(id)) {
        id = wSubs[id].get<std::string>();
    }
    if (!db.props["props"].contains(id)) {
        return rawId;
    }
    return id;
}

// Pass 4: Rule-driven furniture, structural columns, rugs, wall decor, and ceiling lighting.
void interiorGenPassFurniture(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltFurniture));
    const int w = plan.spec.width;
    const int d = plan.spec.depth;
    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);
    const int colSpacing = db.rules["grid"].value("columnSpacingCells", 6);
    const int wealthRank = interiorGenWealthRankEnum(plan.spec.wealth);

    for (size_t li = 0; li < plan.levels.size(); ++li) {
        const LevelGrid& grid = plan.levels[li];
        const int lv = grid.level;

        std::vector<uint8_t> solidOcc(static_cast<size_t>(w * d), 0);
        std::vector<uint8_t> rugOcc(static_cast<size_t>(w * d), 0);
        std::vector<uint8_t> wallDecorOcc(static_cast<size_t>(w * d), 0);
        std::vector<uint8_t> doorKeepout(static_cast<size_t>(w * d), 0);
        std::vector<uint8_t> interactKeepout(static_cast<size_t>(w * d), 0);

        // Reserve stairs placed in Pass 2.
        for (const PlacedPiece& existing : plan.pieces) {
            if (existing.level != lv) continue;
            for (int dy = 0; dy < existing.footprintD; ++dy) {
                for (int dx = 0; dx < existing.footprintW; ++dx) {
                    const int cx = existing.cellX + dx;
                    const int cy = existing.cellY + dy;
                    if (interiorGenInBounds(cx, cy, w, d)) {
                        solidOcc[static_cast<size_t>(interiorGenIdx(cx, cy, w))] = 1;
                    }
                }
            }
            if (existing.hasInteract && interiorGenInBounds(existing.interactX, existing.interactY, w, d)) {
                doorKeepout[static_cast<size_t>(interiorGenIdx(existing.interactX, existing.interactY, w))] = 1;
            }
        }

        // Reserve 1-cell keepout on all walkable sides of every door on this level.
        const int dx4[4] = {1, -1, 0, 0};
        const int dy4[4] = {0, 0, 1, -1};
        for (const OpeningRecord& op : plan.openings) {
            if (op.level != lv || op.isWindow) continue;
            for (int k = 0; k < 4; ++k) {
                const int nx = op.x + dx4[k];
                const int ny = op.y + dy4[k];
                if (interiorGenInBounds(nx, ny, w, d) &&
                    grid.cells[static_cast<size_t>(interiorGenIdx(nx, ny, w))] == CellKind::Floor) {
                    doorKeepout[static_cast<size_t>(interiorGenIdx(nx, ny, w))] = 1;
                }
            }
        }
        if (interiorGenInBounds(grid.entryX, grid.entryY, w, d)) {
            doorKeepout[static_cast<size_t>(interiorGenIdx(grid.entryX, grid.entryY, w))] = 1;
        }

        // Process each room on this level.
        for (const RoomRecord& room : plan.rooms) {
            if (room.level != lv) continue;
            const Json& rt = db.rules["roomTypes"][room.roomType];

            // Gather mandatory reachable cells inside this room (every door approach cell + entry).
            std::vector<std::pair<int, int>> mustReach;
            for (int opIdx : room.doorIndices) {
                const OpeningRecord& op = plan.openings[static_cast<size_t>(opIdx)];
                for (int k = 0; k < 4; ++k) {
                    const int nx = op.x + dx4[k];
                    const int ny = op.y + dy4[k];
                    if (interiorGenInBounds(nx, ny, w, d) &&
                        grid.roomIds[static_cast<size_t>(interiorGenIdx(nx, ny, w))] == room.id &&
                        grid.cells[static_cast<size_t>(interiorGenIdx(nx, ny, w))] == CellKind::Floor) {
                        mustReach.push_back({nx, ny});
                    }
                }
            }
            if (interiorGenInBounds(grid.entryX, grid.entryY, w, d) &&
                grid.roomIds[static_cast<size_t>(interiorGenIdx(grid.entryX, grid.entryY, w))] == room.id) {
                mustReach.push_back({grid.entryX, grid.entryY});
            }

            // Track tagged pieces placed in this room for chair/end-table/coffee-table attachment.
            std::map<std::string, std::vector<int>> taggedPieces;
            std::vector<int> runPieces;

            // Helper to try committing a floor piece at (cx, cy, yaw).
            auto tryPlaceFloor = [&](const std::string& propId, const std::string& tag,
                                     int cx, int cy, int yaw) -> bool {
                const Json& pDef = db.props["props"][propId];
                const int pw = pDef["sizeCells"][0].get<int>();
                const int pd = pDef["sizeCells"][1].get<int>();
                int rw = 1, rd = 1;
                interiorGenRotateFootprint(pw, pd, yaw, rw, rd);

                // Validate all footprint cells inside room, floor, free of solid/doorKeepout/interactKeepout.
                for (int dy = 0; dy < rd; ++dy) {
                    for (int dx = 0; dx < rw; ++dx) {
                        const int gx = cx + dx;
                        const int gy = cy + dy;
                        if (!interiorGenInBounds(gx, gy, w, d)) return false;
                        const size_t gidx = static_cast<size_t>(interiorGenIdx(gx, gy, w));
                        if (grid.roomIds[gidx] != room.id) return false;
                        if (grid.cells[gidx] != CellKind::Floor) return false;
                        if (solidOcc[gidx] || doorKeepout[gidx] || interactKeepout[gidx]) return false;
                    }
                }

                // Compute & validate interaction spot (if prop defines one).
                bool hasInter = false;
                int ix = -1, iy = -1;
                if (pDef.contains("interactionSpot")) {
                    hasInter = true;
                    const int lix = pDef["interactionSpot"][0].get<int>();
                    const int liy = pDef["interactionSpot"][1].get<int>();
                    int rdx = 0, rdy = 0;
                    interiorGenRotateLocalCell(lix, liy, pw, pd, yaw, rdx, rdy);
                    ix = cx + rdx;
                    iy = cy + rdy;
                    if (!interiorGenInBounds(ix, iy, w, d)) return false;
                    const size_t iidx = static_cast<size_t>(interiorGenIdx(ix, iy, w));
                    if (grid.roomIds[iidx] != room.id || grid.cells[iidx] != CellKind::Floor || solidOcc[iidx]) {
                        // For beds, try the opposite long side if default side hits wall!
                        if (pDef.value("category", std::string("")) == "bed") {
                            const int altLix = (lix > 0) ? -1 : pw;
                            interiorGenRotateLocalCell(altLix, liy, pw, pd, yaw, rdx, rdy);
                            ix = cx + rdx;
                            iy = cy + rdy;
                            if (!interiorGenInBounds(ix, iy, w, d)) return false;
                            const size_t aidx = static_cast<size_t>(interiorGenIdx(ix, iy, w));
                            if (grid.roomIds[aidx] != room.id || grid.cells[aidx] != CellKind::Floor || solidOcc[aidx]) {
                                return false;
                            }
                        } else {
                            return false;
                        }
                    }
                }

                // Tentatively mark solid occupancy & test room reachability!
                for (int dy = 0; dy < rd; ++dy) {
                    for (int dx = 0; dx < rw; ++dx) {
                        solidOcc[static_cast<size_t>(interiorGenIdx(cx + dx, cy + dy, w))] = 1;
                    }
                }
                std::vector<std::pair<int, int>> checkList = mustReach;
                if (hasInter) {
                    checkList.push_back({ix, iy});
                } else if (pDef.value("category", std::string("")) == "seating") {
                    // Chairs/stools/armchairs must have a free, reachable adjacent access cell,
                    // which we promote to their verified interaction spot so no later piece can box them in!
                    int bestAx = -1, bestAy = -1;
                    // First choice is a cell that is not itself a place at the table, so four chairs fit round one.
                    const auto besideTable = [&](int ax, int ay) {
                        const auto tables = taggedPieces.find("dining_table");
                        if (tables == taggedPieces.end()) return false;
                        for (int pid : tables->second) {
                            const PlacedPiece& tb = plan.pieces[static_cast<size_t>(pid)];
                            const bool inX = ax >= tb.cellX && ax < tb.cellX + tb.footprintW;
                            const bool inY = ay >= tb.cellY && ay < tb.cellY + tb.footprintD;
                            if ((inX && (ay == tb.cellY - 1 || ay == tb.cellY + tb.footprintD)) ||
                                (inY && (ax == tb.cellX - 1 || ax == tb.cellX + tb.footprintW))) {
                                return true;
                            }
                        }
                        return false;
                    };
                    for (int slot = 0; slot < rw * rd * 2 && bestAx < 0; ++slot) {
                        const bool anyCell = slot >= rw * rd;
                        const int dx = (slot % (rw * rd)) % rw;
                        const int dy = (slot % (rw * rd)) / rw;
                        {
                            for (int k = 0; k < 4; ++k) {
                                const int ax = cx + dx + dx4[k];
                                const int ay = cy + dy + dy4[k];
                                if (!anyCell && besideTable(ax, ay)) continue;
                                if (!interiorGenInBounds(ax, ay, w, d)) continue;
                                const size_t aidx = static_cast<size_t>(interiorGenIdx(ax, ay, w));
                                if (grid.roomIds[aidx] != room.id || grid.cells[aidx] != CellKind::Floor || solidOcc[aidx]) {
                                    continue;
                                }
                                std::vector<std::pair<int, int>> candList = mustReach;
                                candList.push_back({ax, ay});
                                if (interiorGenRoomStillConnected(grid, solidOcc, room, candList)) {
                                    bestAx = ax;
                                    bestAy = ay;
                                    break;
                                }
                            }
                        }
                    }
                    if (bestAx < 0) {
                        for (int dy = 0; dy < rd; ++dy) {
                            for (int dx = 0; dx < rw; ++dx) {
                                solidOcc[static_cast<size_t>(interiorGenIdx(cx + dx, cy + dy, w))] = 0;
                            }
                        }
                        return false;
                    }
                    hasInter = true;
                    ix = bestAx;
                    iy = bestAy;
                    checkList.push_back({ix, iy});
                }

                if (!interiorGenRoomStillConnected(grid, solidOcc, room, checkList)) {
                    for (int dy = 0; dy < rd; ++dy) {
                        for (int dx = 0; dx < rw; ++dx) {
                            solidOcc[static_cast<size_t>(interiorGenIdx(cx + dx, cy + dy, w))] = 0;
                        }
                    }
                    return false;
                }

                // Commit piece! Light chairs are kept clear of other furniture but people can still step past them.
                if (propId == "DiningChair" || propId == "Stool" || propId == "BarStool") {
                    solidOcc[static_cast<size_t>(interiorGenIdx(cx, cy, w))] = 2;
                }
                if (hasInter) {
                    interactKeepout[static_cast<size_t>(interiorGenIdx(ix, iy, w))] = 1;
                    mustReach.push_back({ix, iy});
                }
                PlacedPiece p;
                p.id = static_cast<int>(plan.pieces.size());
                p.level = lv;
                p.roomId = room.id;
                p.propId = propId;
                p.defName = pDef.value("defName", propId);
                p.source = pDef.value("source", std::string("reused_game_def"));
                p.category = pDef.value("category", std::string("furniture"));
                p.tag = tag;
                p.mount = MountMode::Floor;
                p.passability = pDef.value("passability", std::string("PassThroughOnly"));
                p.cellX = cx;
                p.cellY = cy;
                p.footprintW = rw;
                p.footprintD = rd;
                p.position = {static_cast<float>(cx) + static_cast<float>(rw) * 0.5f,
                              static_cast<float>(cy) + static_cast<float>(rd) * 0.5f,
                              static_cast<float>(lv) * storeyH};
                const float smx = pDef["sizeM"][0].get<float>();
                const float smy = pDef["sizeM"][1].get<float>();
                const float smz = pDef["sizeM"][2].get<float>();
                p.sizeM = (yaw == 90 || yaw == 270) ? Vec3{smy, smx, smz} : Vec3{smx, smy, smz};
                p.yawDeg = static_cast<float>(yaw);
                p.hasInteract = hasInter;
                p.interactX = ix;
                p.interactY = iy;
                p.maxHp = pDef["stats"].value("maxHitPoints", 100);
                p.hp = p.maxHp;
                p.grime = room.floorSurface.grime;
                const auto& col = pDef["preview"]["color"];
                p.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
                if (!tag.empty()) {
                    taggedPieces[tag].push_back(p.id);
                }
                plan.pieces.push_back(std::move(p));
                return true;
            };

            // 4a. Structural columns for large open halls (RimWorld 6.9 m roof support radius).
            const int roomW = room.maxX - room.minX + 1;
            const int roomD = room.maxY - room.minY + 1;
            if (roomW >= 12 || roomD >= 12) {
                for (int cy = room.minY + colSpacing - 1; cy <= room.maxY - 2; cy += colSpacing) {
                    for (int cx = room.minX + colSpacing - 1; cx <= room.maxX - 2; cx += colSpacing) {
                        tryPlaceFloor("Column", "column", cx, cy, 0);
                    }
                }
            }

            // 4b. Apply room's furniture rules in priority order.
            for (const auto& fr : rt["furniture"]) {
                const std::string wMin = fr.value("wealthMin", std::string("poor"));
                if (wealthRank < interiorGenWealthRank(wMin)) continue;

                const std::string propId = interiorGenResolvePropId(db, plan.spec, fr["propId"].get<std::string>());
                const Json& pDef = db.props["props"][propId];
                const std::string placement = fr.value("placement", std::string("wall_hug"));
                const std::string tag = fr.value("tag", std::string(""));
                const std::string attachTo = fr.value("attachTo", std::string(""));
                const int minC = fr.value("minCount", 1);
                const int maxC = fr.value("maxCount", 1);
                const int perArea = fr.value("perAreaCells", 0);

                int targetCount = minC;
                if (perArea > 0) {
                    targetCount = std::max(minC, room.cellCount / perArea);
                } else if (maxC > minC) {
                    targetCount = minC + interiorGenRoll(rng, maxC - minC + 1);
                }
                targetCount = interiorGenClamp(targetCount, minC, maxC);
                if (targetCount <= 0) continue;

                const MountMode mMode = interiorGenParseMount(pDef.value("mount", std::string("floor")));
                int placedCount = 0;

                if (mMode == MountMode::Rug || placement == "rug") {
                    const int pw = pDef["sizeCells"][0].get<int>();
                    const int pd = pDef["sizeCells"][1].get<int>();
                    for (int attempt = 0; attempt < 20 && placedCount < targetCount; ++attempt) {
                        const int yaw = (attempt % 2 == 0) ? 0 : 90;
                        int rw = 1, rd = 1;
                        interiorGenRotateFootprint(pw, pd, yaw, rw, rd);
                        if (roomW < rw || roomD < rd) continue;
                        const int cx = (attempt < 2)
                                           ? (room.minX + (roomW - rw) / 2)
                                           : (room.minX + interiorGenRoll(rng, roomW - rw + 1));
                        const int cy = (attempt < 2)
                                           ? (room.minY + (roomD - rd) / 2)
                                           : (room.minY + interiorGenRoll(rng, roomD - rd + 1));
                        bool ok = true;
                        for (int dy = 0; dy < rd && ok; ++dy) {
                            for (int dx = 0; dx < rw; ++dx) {
                                const size_t gidx = static_cast<size_t>(interiorGenIdx(cx + dx, cy + dy, w));
                                if (grid.roomIds[gidx] != room.id || grid.cells[gidx] != CellKind::Floor || rugOcc[gidx]) {
                                    ok = false;
                                    break;
                                }
                            }
                        }
                        if (!ok) continue;
                        for (int dy = 0; dy < rd; ++dy) {
                            for (int dx = 0; dx < rw; ++dx) {
                                rugOcc[static_cast<size_t>(interiorGenIdx(cx + dx, cy + dy, w))] = 1;
                            }
                        }
                        PlacedPiece p;
                        p.id = static_cast<int>(plan.pieces.size());
                        p.level = lv;
                        p.roomId = room.id;
                        p.propId = propId;
                        p.defName = pDef.value("defName", propId);
                        p.source = pDef.value("source", std::string("reused_game_def"));
                        p.category = "rug";
                        p.mount = MountMode::Rug;
                        p.passability = "Standable";
                        p.cellX = cx;
                        p.cellY = cy;
                        p.footprintW = rw;
                        p.footprintD = rd;
                        p.position = {static_cast<float>(cx) + static_cast<float>(rw) * 0.5f,
                                      static_cast<float>(cy) + static_cast<float>(rd) * 0.5f,
                                      static_cast<float>(lv) * storeyH + 0.005f};
                        const float smx = pDef["sizeM"][0].get<float>();
                        const float smy = pDef["sizeM"][1].get<float>();
                        const float smz = pDef["sizeM"][2].get<float>();
                        p.sizeM = (yaw == 90) ? Vec3{smy, smx, smz} : Vec3{smx, smy, smz};
                        p.yawDeg = static_cast<float>(yaw);
                        p.maxHp = pDef["stats"].value("maxHitPoints", 60);
                        p.hp = p.maxHp;
                        p.grime = room.floorSurface.grime;
                        const auto& col = pDef["preview"]["color"];
                        p.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
                        plan.pieces.push_back(std::move(p));
                        ++placedCount;
                    }
                    continue;
                }

                if (mMode == MountMode::Wall || placement == "wall_decor") {
                    const bool isCurtain = (propId == "Curtains");
                    struct WallSlot { int fx, fy, yaw; float px, py; };
                    std::vector<WallSlot> slots;
                    for (int y = room.minY; y <= room.maxY; ++y) {
                        for (int x = room.minX; x <= room.maxX; ++x) {
                            const size_t gidx = static_cast<size_t>(interiorGenIdx(x, y, w));
                            if (grid.roomIds[gidx] != room.id || grid.cells[gidx] != CellKind::Floor) continue;
                            if (wallDecorOcc[gidx]) continue;
                            // Check 4 adjacent walls: N(yaw=0), W(yaw=90), S(yaw=180), E(yaw=270)
                            const int wdx[4] = {0, -1, 0, 1};
                            const int wdy[4] = {1, 0, -1, 0};
                            const int wyaw[4] = {0, 90, 180, 270};
                            const float ox[4] = {0.5f, 0.06f, 0.5f, 0.94f};
                            const float oy[4] = {0.94f, 0.5f, 0.06f, 0.5f};
                            for (int k = 0; k < 4; ++k) {
                                const int wx = x + wdx[k];
                                const int wy = y + wdy[k];
                                if (!interiorGenInBounds(wx, wy, w, d)) continue;
                                const CellKind wk = grid.cells[static_cast<size_t>(interiorGenIdx(wx, wy, w))];
                                if (isCurtain) {
                                    if (wk == CellKind::Window) {
                                        slots.push_back({x, y, wyaw[k], static_cast<float>(x) + ox[k], static_cast<float>(y) + oy[k]});
                                    }
                                } else {
                                    if (wk == CellKind::OuterWall || wk == CellKind::InnerWall) {
                                        slots.push_back({x, y, wyaw[k], static_cast<float>(x) + ox[k], static_cast<float>(y) + oy[k]});
                                    }
                                }
                            }
                        }
                    }
                    const std::string above = fr.value("above", std::string(""));
                    if (!above.empty()) {  // mirror over the basin, cabinets over the counters
                        std::vector<WallSlot> over;
                        const auto it = taggedPieces.find(above);
                        if (it != taggedPieces.end()) {
                            for (int pid : it->second) {
                                const PlacedPiece& tp = plan.pieces[static_cast<size_t>(pid)];
                                for (const WallSlot& sl : slots) {
                                    if (sl.fx >= tp.cellX && sl.fx < tp.cellX + tp.footprintW && sl.fy >= tp.cellY &&
                                        sl.fy < tp.cellY + tp.footprintD && sl.yaw == static_cast<int>(tp.yawDeg)) {
                                        over.push_back(sl);
                                    }
                                }
                            }
                        }
                        slots = std::move(over);
                    }
                    // Shuffle deterministically
                    for (size_t i = slots.size(); i > 1; --i) {
                        const size_t j = static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(i)));
                        std::swap(slots[i - 1], slots[j]);
                    }
                    for (const WallSlot& sl : slots) {
                        if (placedCount >= targetCount) break;
                        const size_t gidx = static_cast<size_t>(interiorGenIdx(sl.fx, sl.fy, w));
                        if (wallDecorOcc[gidx]) continue;
                        // No picture behind a bookcase.
                        if (propId.rfind("Painting", 0) == 0 || propId == "WallMirror" || propId == "WallClock") {
                            const bool hidden = std::any_of(plan.pieces.begin(), plan.pieces.end(), [&](const PlacedPiece& t) {
                                return t.level == lv && t.mount == MountMode::Floor && t.sizeM.z > 1.2f && sl.fx >= t.cellX &&
                                       sl.fx < t.cellX + t.footprintW && sl.fy >= t.cellY && sl.fy < t.cellY + t.footprintD;
                            });
                            if (hidden) continue;
                        }
                        wallDecorOcc[gidx] = 1;
                        PlacedPiece p;
                        p.id = static_cast<int>(plan.pieces.size());
                        p.level = lv;
                        p.roomId = room.id;
                        p.propId = propId;
                        p.defName = pDef.value("defName", propId);
                        p.source = pDef.value("source", std::string("reused_game_def"));
                        p.category = pDef.value("category", std::string("wall_decor"));
                        p.mount = MountMode::Wall;
                        p.passability = "Standable";
                        p.cellX = sl.fx;
                        p.cellY = sl.fy;
                        p.footprintW = 1;
                        p.footprintD = 1;
                        float mountZ = 1.55f;
                        if (propId == "WallLamp") mountZ = 2.05f;
                        else if (propId == "Curtains") mountZ = 1.05f;
                        else if (propId == "TH_P_Banner") mountZ = 0.80f;
                        else if (propId == "Chalkboard" || propId == "TH_P_NoticeBoard") mountZ = 1.25f;
                        else if (propId == "KitchenWallCabinet") mountZ = 1.45f;
                        p.position = {sl.px, sl.py, static_cast<float>(lv) * storeyH + mountZ};
                        const float smz = pDef["sizeM"][2].get<float>();
                        p.sizeM = (sl.yaw == 90 || sl.yaw == 270)
                                      ? Vec3{0.08f, 0.78f, smz}
                                      : Vec3{0.78f, 0.08f, smz};
                        p.yawDeg = static_cast<float>(sl.yaw);
                        p.maxHp = pDef["stats"].value("maxHitPoints", 40);
                        p.hp = p.maxHp;
                        p.grime = room.wallSurface.grime;
                        const auto& col = pDef["preview"]["color"];
                        p.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
                        plan.pieces.push_back(std::move(p));
                        ++placedCount;
                    }
                    continue;
                }

                // Floor placement modes!
                if (placement == "around_table" && !attachTo.empty()) {
                    const auto it = taggedPieces.find(attachTo);
                    if (it != taggedPieces.end()) {
                        struct ChairSpot { int x, y, yaw; };
                        std::vector<ChairSpot> spots;
                        for (int pid : it->second) {
                            const PlacedPiece& tp = plan.pieces[static_cast<size_t>(pid)];
                            // South edge (facing N -> yaw 180)
                            for (int dx = 0; dx < tp.footprintW; ++dx)
                                spots.push_back({tp.cellX + dx, tp.cellY - 1, 180});
                            // North edge (facing S -> yaw 0)
                            for (int dx = 0; dx < tp.footprintW; ++dx)
                                spots.push_back({tp.cellX + dx, tp.cellY + tp.footprintD, 0});
                            // West edge (facing E -> yaw 90)
                            for (int dy = 0; dy < tp.footprintD; ++dy)
                                spots.push_back({tp.cellX - 1, tp.cellY + dy, 90});
                            // East edge (facing W -> yaw 270)
                            for (int dy = 0; dy < tp.footprintD; ++dy)
                                spots.push_back({tp.cellX + tp.footprintW, tp.cellY + dy, 270});
                        }
                        for (const ChairSpot& cs : spots) {
                            if (placedCount >= targetCount) break;
                            if (tryPlaceFloor(propId, tag, cs.x, cs.y, cs.yaw)) {
                                ++placedCount;
                            }
                        }
                    }
                    continue;
                }

                if ((placement == "beside_tag" || placement == "near_tag") && !attachTo.empty()) {
                    const auto it = taggedPieces.find(attachTo);
                    if (it != taggedPieces.end()) {
                        const int pw = pDef["sizeCells"][0].get<int>();
                        const int pd = pDef["sizeCells"][1].get<int>();
                        for (int pid : it->second) {
                            if (placedCount >= targetCount) break;
                            const PlacedPiece& tp = plan.pieces[static_cast<size_t>(pid)];
                            const int yaw = static_cast<int>(tp.yawDeg);
                            int rw = 1, rd = 1;
                            interiorGenRotateFootprint(pw, pd, yaw, rw, rd);
                            std::vector<std::pair<int, int>> cands;
                            if (placement == "near_tag") {
                                // Leave 1 cell legroom in front of sofa/altar first, then try directly in front
                                if (yaw == 0) {
                                    cands.push_back({tp.cellX, tp.cellY - rd - 1});
                                    cands.push_back({tp.cellX, tp.cellY - rd});
                                } else if (yaw == 180) {
                                    cands.push_back({tp.cellX, tp.cellY + tp.footprintD + 1});
                                    cands.push_back({tp.cellX, tp.cellY + tp.footprintD});
                                } else if (yaw == 90) {
                                    cands.push_back({tp.cellX + tp.footprintW + 1, tp.cellY});
                                    cands.push_back({tp.cellX + tp.footprintW, tp.cellY});
                                } else {
                                    cands.push_back({tp.cellX - rw - 1, tp.cellY});
                                    cands.push_back({tp.cellX - rw, tp.cellY});
                                }
                            }
                            // Sides of target
                            cands.push_back({tp.cellX - rw, tp.cellY});
                            cands.push_back({tp.cellX + tp.footprintW, tp.cellY});
                            cands.push_back({tp.cellX, tp.cellY - rd});
                            cands.push_back({tp.cellX, tp.cellY + tp.footprintD});
                            for (const auto& c : cands) {
                                if (tryPlaceFloor(propId, tag, c.first, c.second, yaw)) {
                                    ++placedCount;
                                    break;
                                }
                            }
                        }
                    }
                    continue;
                }

                if (placement == "front_counter") {
                    const int pw = pDef["sizeCells"][0].get<int>();
                    const int pd = pDef["sizeCells"][1].get<int>();
                    const int cx = room.minX + std::max(0, (roomW - pw) / 2);
                    const int cy = std::min(room.maxY - pd, room.minY + std::max(1, roomD - 2 - pd));
                    for (int off = 0; off <= 3 && placedCount < targetCount; ++off) {
                        if (tryPlaceFloor(propId, tag, cx, cy - off, 0)) { ++placedCount; continue; }
                        if (tryPlaceFloor(propId, tag, cx - off, cy, 0)) { ++placedCount; continue; }
                        if (tryPlaceFloor(propId, tag, cx + off, cy, 0)) { ++placedCount; continue; }
                    }
                    // Fallback to wall_hug if room is tight
                    if (placedCount >= targetCount) continue;
                }

                if (placement == "center") {
                    std::string chosenId = propId;
                    int pw = pDef["sizeCells"][0].get<int>();
                    int pd = pDef["sizeCells"][1].get<int>();
                    // If a 2x2 table is in a narrow 3-cell room, step down to Table1x2 so chairs fit!
                    if (chosenId == "Table2x2" && (roomW <= 3 || roomD <= 3) && db.props["props"].contains("Table1x2")) {
                        chosenId = "Table1x2";
                        pw = db.props["props"][chosenId]["sizeCells"][0].get<int>();
                        pd = db.props["props"][chosenId]["sizeCells"][1].get<int>();
                    }
                    const int midX = room.minX + std::max(0, (roomW - pw) / 2);
                    const int midY = room.minY + std::max(0, (roomD - pd) / 2);
                    for (int r = 0; r <= 4 && placedCount < targetCount; ++r) {
                        for (int dy = -r; dy <= r && placedCount < targetCount; ++dy) {
                            for (int dx = -r; dx <= r && placedCount < targetCount; ++dx) {
                                if (tryPlaceFloor(chosenId, tag, midX + dx, midY + dy, 0)) {
                                    ++placedCount;
                                } else if (pw != pd && tryPlaceFloor(chosenId, tag, midX + dx, midY + dy, 90)) {
                                    ++placedCount;
                                }
                            }
                        }
                    }
                    continue;
                }

                if (placement == "aisle_rows") {
                    const int pw = pDef["sizeCells"][0].get<int>();
                    const int pd = pDef["sizeCells"][1].get<int>();
                    const int stepX = pw + 1;
                    const int stepY = pd + 2;  // 2-cell aisle between rows for chairs + walking!
                    for (int cy = room.minY + 1; cy <= room.maxY - pd && placedCount < targetCount; cy += stepY) {
                        for (int cx = room.minX + 1; cx <= room.maxX - pw && placedCount < targetCount; cx += stepX) {
                            if (tryPlaceFloor(propId, tag, cx, cy, 0)) {
                                ++placedCount;
                            }
                        }
                    }
                    // Fallback with tighter 1-cell aisle if room is compact
                    for (int cy = room.minY; cy <= room.maxY - pd + 1 && placedCount < targetCount; cy += pd + 1) {
                        for (int cx = room.minX; cx <= room.maxX - pw + 1 && placedCount < targetCount; cx += pw + 1) {
                            if (tryPlaceFloor(propId, tag, cx, cy, 0)) {
                                ++placedCount;
                            }
                        }
                    }
                    continue;
                }

                if (placement == "corner") {
                    const int pw = pDef["sizeCells"][0].get<int>();
                    const int pd = pDef["sizeCells"][1].get<int>();
                    std::array<std::tuple<int, int, int>, 4> corners = {{
                        {room.minX, room.maxY - pd + 1, 0},
                        {room.maxX - pw + 1, room.maxY - pd + 1, 0},
                        {room.minX, room.minY, 180},
                        {room.maxX - pw + 1, room.minY, 180}
                    }};
                    int rotOff = interiorGenRoll(rng, 4);
                    if (pDef.value("category", std::string("")) == "bath" && !mustReach.empty()) {
                        // The shower goes in the corner farthest from the door, so the door side stays open.
                        std::stable_sort(corners.begin(), corners.end(), [&](const auto& a, const auto& b) {
                            const auto far = [&](const auto& c) {
                                return std::abs(std::get<0>(c) - mustReach[0].first) + std::abs(std::get<1>(c) - mustReach[0].second);
                            };
                            return far(a) > far(b);
                        });
                        rotOff = 0;
                    }
                    for (int i = 0; i < 4 && placedCount < targetCount; ++i) {
                        const auto [cx, cy, yaw] = corners[static_cast<size_t>((i + rotOff) % 4)];
                        if (tryPlaceFloor(propId, tag, cx, cy, yaw)) {
                            if (fr.value("run", false)) runPieces.push_back(plan.pieces.back().id);
                            ++placedCount;
                        }
                    }
                    continue;
                }

                // Default: "wall_hug" (back flush against room perimeter wall, front facing inward!)
                const int pw = pDef["sizeCells"][0].get<int>();
                const int pd = pDef["sizeCells"][1].get<int>();
                struct WallCand { int x, y, yaw, score; };
                std::vector<WallCand> wcands;
                // North wall (yaw 0, back at y = room.maxY, faces South -Y)
                for (int x = room.minX; x <= room.maxX - pw + 1; ++x) {
                    const int cy = room.maxY - pd + 1;
                    int sc = (fr.value("facing", std::string("inward")) == "toward_front") ? 40 : 10;
                    if (interiorGenInBounds(x, room.maxY + 1, w, d) &&
                        grid.cells[static_cast<size_t>(interiorGenIdx(x, room.maxY + 1, w))] == CellKind::Window) sc -= 12;
                    wcands.push_back({x, cy, 0, sc});
                }
                // South wall (yaw 180, back at y = room.minY, faces North +Y)
                for (int x = room.minX; x <= room.maxX - pw + 1; ++x) {
                    int sc = 10;
                    if (interiorGenInBounds(x, room.minY - 1, w, d) &&
                        grid.cells[static_cast<size_t>(interiorGenIdx(x, room.minY - 1, w))] == CellKind::Window) sc -= 12;
                    wcands.push_back({x, room.minY, 180, sc});
                }
                // West wall (yaw 90, rotW = pd, rotD = pw, back at x = room.minX, faces East +X)
                for (int y = room.minY; y <= room.maxY - pw + 1; ++y) {
                    int sc = 10;
                    if (interiorGenInBounds(room.minX - 1, y, w, d) &&
                        grid.cells[static_cast<size_t>(interiorGenIdx(room.minX - 1, y, w))] == CellKind::Window) sc -= 12;
                    wcands.push_back({room.minX, y, 90, sc});
                }
                // East wall (yaw 270, rotW = pd, rotD = pw, back at x = room.maxX, faces West -X)
                for (int y = room.minY; y <= room.maxY - pw + 1; ++y) {
                    const int cx = room.maxX - pd + 1;
                    int sc = 10;
                    if (interiorGenInBounds(room.maxX + 1, y, w, d) &&
                        grid.cells[static_cast<size_t>(interiorGenIdx(room.maxX + 1, y, w))] == CellKind::Window) sc -= 12;
                    wcands.push_back({cx, y, 270, sc});
                }
                // A worktop run: each unit wants to touch the last one, in line or round a corner.
                const bool run = fr.value("run", false);
                if (run) {
                    for (WallCand& wc : wcands) {
                        int rw = 1, rd = 1;
                        interiorGenRotateFootprint(pw, pd, wc.yaw, rw, rd);
                        if (runPieces.empty()) {
                            const bool atEnd = wc.x == room.minX || wc.y == room.minY || wc.x + rw - 1 == room.maxX ||
                                               wc.y + rd - 1 == room.maxY;
                            const bool alongX = wc.yaw == 0 || wc.yaw == 180;
                            const bool corner = alongX ? (wc.x == room.minX || wc.x + rw - 1 == room.maxX)
                                                       : (wc.y == room.minY || wc.y + rd - 1 == room.maxY);
                            wc.score += (atEnd && corner) ? 30 : 0;
                            continue;
                        }
                        int bond = 0;
                        for (int pid : runPieces) {
                            const PlacedPiece& rp = plan.pieces[static_cast<size_t>(pid)];
                            const int gapX = std::max(rp.cellX - (wc.x + rw), wc.x - (rp.cellX + rp.footprintW));
                            const int gapY = std::max(rp.cellY - (wc.y + rd), wc.y - (rp.cellY + rp.footprintD));
                            const bool sameWall = static_cast<int>(rp.yawDeg) == wc.yaw;
                            if (std::max(gapX, gapY) == 0 && std::min(gapX, gapY) < 0) bond = std::max(bond, sameWall ? 60 : 40);
                            else if (gapX <= 1 && gapY <= 1 && !sameWall) bond = std::max(bond, 30);
                        }
                        wc.score += bond;
                    }
                }
                // Deterministic shuffle within same score tier
                for (size_t i = wcands.size(); i > 1; --i) {
                    const size_t j = static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(i)));
                    std::swap(wcands[i - 1], wcands[j]);
                }
                std::stable_sort(wcands.begin(), wcands.end(), [](const WallCand& a, const WallCand& b) {
                    return a.score > b.score;
                });
                for (const WallCand& wc : wcands) {
                    if (placedCount >= targetCount) break;
                    if (tryPlaceFloor(propId, tag, wc.x, wc.y, wc.yaw)) {
                        if (run) runPieces.push_back(plan.pieces.back().id);
                        ++placedCount;
                    }
                }
            }

            // 4c. Ceiling / primary room lighting (every room gets at least 1 light!).
            const std::string lightId = interiorGenResolvePropId(
                db, plan.spec, rt.value("lightKind", std::string("CeilingLamp")));
            const Json& lDef = db.props["props"][lightId];
            const MountMode lMount = interiorGenParseMount(lDef.value("mount", std::string("ceiling")));
            const int lightStep = std::max(3, static_cast<int>(std::round(rt.value("lightSpacingM", 5.0f))));
            if (lMount == MountMode::Ceiling) {
                const int nx = std::max(1, (roomW + lightStep - 1) / lightStep);
                const int ny = std::max(1, (roomD + lightStep - 1) / lightStep);
                for (int gy = 0; gy < ny; ++gy) {
                    for (int gx = 0; gx < nx; ++gx) {
                        const int cx = room.minX + (roomW * (2 * gx + 1)) / (2 * nx);
                        const int cy = room.minY + (roomD * (2 * gy + 1)) / (2 * ny);
                        if (!interiorGenInBounds(cx, cy, w, d)) continue;
                        if (grid.roomIds[static_cast<size_t>(interiorGenIdx(cx, cy, w))] != room.id) continue;
                        PlacedPiece lp;
                        lp.id = static_cast<int>(plan.pieces.size());
                        lp.level = lv;
                        lp.roomId = room.id;
                        lp.propId = lightId;
                        lp.defName = lDef.value("defName", lightId);
                        lp.source = lDef.value("source", std::string("reused_game_def"));
                        lp.category = "lighting";
                        lp.mount = MountMode::Ceiling;
                        lp.passability = "Standable";
                        lp.cellX = cx;
                        lp.cellY = cy;
                        lp.footprintW = 1;
                        lp.footprintD = 1;
                        const float lh = lDef["sizeM"][2].get<float>();
                        lp.position = {static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f,
                                       static_cast<float>(lv + 1) * storeyH - lh};
                        lp.sizeM = {lDef["sizeM"][0].get<float>(), lDef["sizeM"][1].get<float>(), lh};
                        lp.maxHp = lDef["stats"].value("maxHitPoints", 35);
                        lp.hp = lp.maxHp;
                        const auto& col = lDef["preview"]["color"];
                        lp.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
                        plan.pieces.push_back(std::move(lp));
                    }
                }
            } else {
                // Floor torch/standing lamp fallback (e.g. Clan style)
                tryPlaceFloor(lightId, "light", room.minX, room.minY, 0);
            }
        }
    }
}

float interiorGenDamageAt(const InteriorPlan& plan, const std::vector<uint8_t>& mask, int lv, int x, int y) {
    const size_t area = static_cast<size_t>(plan.spec.width) * static_cast<size_t>(plan.spec.depth);
    const size_t i = static_cast<size_t>(lv) * area + static_cast<size_t>(interiorGenIdx(x, y, plan.spec.width));
    return i < mask.size() ? static_cast<float>(mask[i]) : 0.0f;
}

// Ruins hand-off: opens breaches where the ruin says an outer wall is gone and notes rooms with no roof.
void interiorGenPassDamage(InteriorPlan& plan) {
    if (plan.spec.wallDamage.empty() && plan.spec.roofOpen.empty()) return;
    const int w = plan.spec.width;
    const int d = plan.spec.depth;
    for (LevelGrid& grid : plan.levels) {
        for (int y = 0; y < d; ++y) {
            for (int x = 0; x < w; ++x) {
                CellKind& c = grid.cells[static_cast<size_t>(interiorGenIdx(x, y, w))];
                const bool wall = c == CellKind::OuterWall || c == CellKind::InnerWall || c == CellKind::Window;
                if (wall && interiorGenDamageAt(plan, plan.spec.wallDamage, grid.level, x, y) >= 160.0f) c = CellKind::Breach;
            }
        }
    }
    plan.openings.erase(std::remove_if(plan.openings.begin(), plan.openings.end(), [&](const OpeningRecord& op) {
        return op.isWindow && plan.levels[static_cast<size_t>(op.level)].cells[static_cast<size_t>(interiorGenIdx(op.x, op.y, w))] == CellKind::Breach;
    }), plan.openings.end());
    for (RoomRecord& r : plan.rooms) {
        r.doorIndices.clear();
        const LevelGrid& grid = plan.levels[static_cast<size_t>(r.level)];
        int open = 0;
        for (int y = r.minY; y <= r.maxY; ++y) {
            for (int x = r.minX; x <= r.maxX; ++x) {
                if (grid.roomIds[static_cast<size_t>(interiorGenIdx(x, y, w))] == r.id &&
                    interiorGenDamageAt(plan, plan.spec.roofOpen, r.level, x, y) > 0.0f) ++open;
            }
        }
        r.openToSky = r.cellCount > 0 ? static_cast<float>(open) / static_cast<float>(r.cellCount) : 0.0f;
    }
    for (size_t i = 0; i < plan.openings.size(); ++i) {  // removing windows moved the indices
        const OpeningRecord& op = plan.openings[i];
        if (op.isWindow) continue;
        if (op.roomA >= 0) plan.rooms[static_cast<size_t>(op.roomA)].doorIndices.push_back(static_cast<int>(i));
        if (op.roomB >= 0) plan.rooms[static_cast<size_t>(op.roomB)].doorIndices.push_back(static_cast<int>(i));
    }
}

// How exposed a cell is: 1 beside a breach or under open sky, 0 inside whole walls.
bool interiorGenExposed(const InteriorPlan& plan, int lv, int x, int y) {
    if (interiorGenDamageAt(plan, plan.spec.roofOpen, lv, x, y) > 0.0f) return true;
    const LevelGrid& grid = plan.levels[static_cast<size_t>(lv)];
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (interiorGenInBounds(x + dx, y + dy, grid.width, grid.depth) &&
                grid.cells[static_cast<size_t>(interiorGenIdx(x + dx, y + dy, grid.width))] == CellKind::Breach) return true;
        }
    }
    return false;
}

// Pass 5: Tabletop clutter (strictly supported on tables/desks/counters) & real stored items in storage slots.
void interiorGenPassClutterAndStock(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltClutter));
    const Json& wt = db.rules["wealthTiers"][wealthName(plan.spec.wealth)];
    const Json& st = db.rules["states"][stateName(plan.spec.state)];
    const float clutterChance = wt.value("clutterChance", 0.65f);
    const float stockRatio = wt.value("stockFillRatio", 0.75f) * st.value("stockKeepMult", 1.0f);
    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);

    // Pre-index stored items by category.
    std::map<std::string, std::vector<std::string>> itemsByCat;
    for (auto it = db.props["storedItems"].begin(); it != db.props["storedItems"].end(); ++it) {
        const std::string cat = it.value().value("category", std::string("material"));
        itemsByCat[cat].push_back(it.key());
    }

    const size_t initialPieceCount = plan.pieces.size();
    plan.pieces.reserve(initialPieceCount * 4 + 16);  // `host` below must stay valid while clutter is appended
    for (size_t i = 0; i < initialPieceCount; ++i) {
        PlacedPiece& host = plan.pieces[i];
        if (host.roomId < 0 || host.roomId >= static_cast<int>(plan.rooms.size())) continue;
        const RoomRecord& room = plan.rooms[static_cast<size_t>(host.roomId)];
        const Json& rt = db.rules["roomTypes"][room.roomType];
        const Json& hostDef = db.props["props"][host.propId];

        // 5a. Real stored item stacks in storage furniture!
        const int slots = hostDef.value("storageSlots", 0);
        if (slots > 0 && rt.contains("storedCategories") && !rt["storedCategories"].empty()) {
            const auto& cats = rt["storedCategories"];
            int fillSlots = static_cast<int>(std::round(static_cast<float>(slots) * stockRatio));
            if (stockRatio > 0.05f && fillSlots == 0 && rng.unit() < stockRatio * 2.0f) {
                fillSlots = 1;
            }
            for (int s = 0; s < fillSlots; ++s) {
                const std::string cat = cats[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(cats.size())))]
                                            .get<std::string>();
                const auto cit = itemsByCat.find(cat);
                if (cit == itemsByCat.end() || cit->second.empty()) continue;
                const std::string itemDef = cit->second[static_cast<size_t>(
                    interiorGenRoll(rng, static_cast<int>(cit->second.size())))];
                const Json& itemJson = db.props["storedItems"][itemDef];
                const int maxStack = itemJson.value("maxStack", 10);
                int qty = 1;
                if (maxStack > 1) {
                    const int lo = std::max(1, maxStack / 5);
                    const int hi = std::max(lo, (maxStack * 3) / 4);
                    qty = lo + interiorGenRoll(rng, hi - lo + 1);
                }
                StoredStack stack;
                stack.itemDefName = itemDef;
                stack.count = qty;
                stack.slotIndex = s;
                stack.marketValue = itemJson.value("marketValue", 10.0f) * static_cast<float>(qty);
                host.storedItems.push_back(std::move(stack));
            }
        }

        // 5b. Small tabletop clutter on supporting tables, counters, desks, dressers.
        if (hostDef.value("supportsClutter", false) &&
            rt.contains("tabletopClutter") && !rt["tabletopClutter"].empty()) {
            const auto& clList = rt["tabletopClutter"];
            const float topZ = static_cast<float>(host.level) * storeyH + hostDef.value("clutterTopZ", 0.76f);
            const int maxItems = std::min(3, host.footprintW * host.footprintD);
            for (int c = 0; c < maxItems; ++c) {
                if (rng.unit() > clutterChance) continue;
                const std::string clId = clList[static_cast<size_t>(
                    interiorGenRoll(rng, static_cast<int>(clList.size())))].get<std::string>();
                if (!db.props["props"].contains(clId)) continue;
                const Json& clDef = db.props["props"][clId];

                const float halfW = std::max(0.12f, host.sizeM.x * 0.32f);
                const float halfD = std::max(0.12f, host.sizeM.y * 0.32f);
                const float ox = rng.range(-halfW, halfW);
                const float oy = rng.range(-halfD, halfD);

                PlacedPiece cl;
                cl.id = static_cast<int>(plan.pieces.size());
                cl.level = host.level;
                cl.roomId = host.roomId;
                cl.propId = clId;
                cl.defName = clDef.value("defName", clId);
                cl.source = clDef.value("source", std::string("new_clutter"));
                cl.category = "tabletop";
                cl.mount = MountMode::Tabletop;
                cl.passability = "Standable";
                cl.cellX = host.cellX;
                cl.cellY = host.cellY;
                cl.footprintW = 1;
                cl.footprintD = 1;
                cl.position = {host.position.x + ox, host.position.y + oy, topZ};
                cl.sizeM = {0.26f, 0.22f, clDef["sizeM"][2].get<float>()};
                cl.yawDeg = rng.range(0.0f, 360.0f);
                cl.supportPieceId = host.id;
                cl.maxHp = clDef["stats"].value("maxHitPoints", 15);
                cl.hp = cl.maxHp;
                cl.grime = host.grime;
                const auto& col = clDef["preview"]["color"];
                cl.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
                plan.pieces.push_back(std::move(cl));
            }
        }
    }
}

float interiorGenSoftLog(float b) {
    if (b >= 1.0f) return 1.0f + std::log(b);
    if (b <= -1.0f) return -(1.0f + std::log(-b));
    return b;
}

const char* interiorGenImpressivenessStage(float v) {
    const float fv = std::floor(v);
    if (fv < 20.0f) return "awful";
    if (fv < 30.0f) return "dull";
    if (fv < 40.0f) return "mediocre";
    if (fv < 50.0f) return "decent";
    if (fv < 65.0f) return "slightly impressive";
    if (fv < 85.0f) return "somewhat impressive";
    if (fv < 120.0f) return "very impressive";
    if (fv < 170.0f) return "extremely impressive";
    if (fv < 240.0f) return "unbelievably impressive";
    return "wondrously impressive";
}

// Pass 6: State wear/damage/ruins (filth, debris, missing door leaves, decals) + RimWorld room stats.
void interiorGenPassStateAndStats(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltState));
    const Json& st = db.rules["states"][stateName(plan.spec.state)];
    const Json& wt = db.rules["wealthTiers"][wealthName(plan.spec.wealth)];
    const Json& rs = db.rules["roomStats"];
    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);

    const float keepChance = st.value("furnitureKeepChance", 1.0f);
    const float yawJitter = st.value("yawJitterDeg", 0.0f);
    const float dmgMin = st.value("damageMinFrac", 1.0f);
    const float missingDoorChance = st.value("missingDoorChance", 0.0f);
    const int filthPerRoom = st.value("filthPerRoom", 0);
    const int debrisPerRoom = st.value("ruinDebrisPerRoom", 0);
    const int decalsPerRoom = st.value("wearDecalsPerRoom", 1);
    const float qualityFactor = wt.value("qualityFactor", 1.0f);

    // 6a. Door leaves torn off in abandoned/looted states.
    for (OpeningRecord& op : plan.openings) {
        if (op.isWindow) continue;
        if (missingDoorChance > 0.0f && rng.unit() < missingDoorChance) {
            op.missingLeaf = true;
        }
    }

    // 6b. Damage, yaw jitter, and looted stripping (never strip stairs, columns, or ceiling lights needed for structure).
    std::set<int> removedIds;
    const bool damaged = !plan.spec.wallDamage.empty() || !plan.spec.roofOpen.empty();
    if (keepChance < 0.999f || damaged) {
        for (const PlacedPiece& p : plan.pieces) {
            if (p.category == "access" || p.category == "structure") continue;
            // Furniture beside a breach or under a fallen roof is mostly crushed or gone; lamps there always are.
            if (damaged && interiorGenExposed(plan, p.level, p.cellX, p.cellY) &&
                (p.mount == MountMode::Ceiling || p.mount == MountMode::Wall || rng.unit() < 0.65f)) {
                removedIds.insert(p.id);
                continue;
            }
            if (p.mount == MountMode::Ceiling) continue;
            if (p.mount == MountMode::Tabletop && removedIds.count(p.supportPieceId)) {
                removedIds.insert(p.id);
                continue;
            }
            if (rng.unit() > keepChance) {
                removedIds.insert(p.id);
            }
        }
        // Also strip any tabletop clutter whose supporting table was removed.
        for (const PlacedPiece& p : plan.pieces) {
            if (p.mount == MountMode::Tabletop && removedIds.count(p.supportPieceId)) {
                removedIds.insert(p.id);
            }
        }
    }

    if (!removedIds.empty()) {
        std::vector<PlacedPiece> kept;
        std::map<int, int> oldToNew;
        kept.reserve(plan.pieces.size());
        for (const PlacedPiece& p : plan.pieces) {
            if (removedIds.count(p.id)) continue;
            PlacedPiece copy = p;
            const int newId = static_cast<int>(kept.size());
            oldToNew[p.id] = newId;
            copy.id = newId;
            kept.push_back(std::move(copy));
        }
        for (PlacedPiece& p : kept) {
            if (p.supportPieceId >= 0) {
                const auto it = oldToNew.find(p.supportPieceId);
                p.supportPieceId = (it != oldToNew.end()) ? it->second : -1;
            }
        }
        plan.pieces = std::move(kept);
    }

    for (PlacedPiece& p : plan.pieces) {
        if (dmgMin < 0.999f) {
            const float frac = rng.range(dmgMin, 1.0f);
            p.hp = std::max(1, static_cast<int>(std::round(static_cast<float>(p.maxHp) * frac)));
        }
        if (yawJitter > 0.0f && p.mount == MountMode::Floor &&
            p.category != "access" && p.category != "structure" &&
            p.footprintW == 1 && p.footprintD == 1) {
            p.yawDeg += rng.range(-yawJitter, yawJitter);
        }
    }

    // 6b2. The state must read at a glance: drawers pulled out, chairs and lamps on their sides.
    const float ransackChance = st.value("ransackChance", 0.0f);
    const float toppleChance = st.value("toppleChance", 0.0f);
    if (ransackChance > 0.0f || toppleChance > 0.0f) {
        std::set<int> hosts;
        for (const PlacedPiece& p : plan.pieces) {
            if (p.supportPieceId >= 0) hosts.insert(p.supportPieceId);
        }
        for (PlacedPiece& p : plan.pieces) {
            if (p.mount != MountMode::Floor && p.category != "wall_storage") continue;
            const Json& pd = db.props["props"][p.propId];
            if (pd.value("storageSlots", 0) > 0 || p.category == "wall_storage") {
                p.ransacked = rng.unit() < ransackChance;
                if (p.ransacked) p.storedItems.clear();
            }
            const bool light1 = p.category == "seating" || p.category == "lighting" || p.category == "decor" ||
                                p.propId == "EndTable" || p.propId == "ShelfSmall" || p.propId == "CoffeeTable";
            if (light1 && p.mount == MountMode::Floor && p.footprintW * p.footprintD <= 2 && hosts.count(p.id) == 0 &&
                rng.unit() < toppleChance) {
                p.toppled = true;
                p.tiltDeg = (rng.below(2) == 0) ? 90.0f : -90.0f;
            }
        }
    }

    // 6c. Filth piles, ruin debris clutter, and Megascans wear decals per room.
    const int w = plan.spec.width;
    const int d = plan.spec.depth;
    std::vector<std::string> floorDecalIds = {"crack_01", "crack_02", "crack_ind", "paper_trash"};
    std::vector<std::string> wallDecalIds = {"leak_01", "leak_02", "leak_tile"};
    if (plan.spec.state == BuildingState::Abandoned || plan.spec.state == BuildingState::Looted) {
        floorDecalIds.push_back("blood_stain");
        wallDecalIds.push_back("graffiti_01");
        wallDecalIds.push_back("graffiti_02");
    }
    const std::array<std::string, 3> ruinPropIds = {"Clutter_TrashBag", "Clutter_Rubble", "Clutter_BrokenTiles"};
    const std::array<std::string, 5> looseIds = {"Clutter_BooksStack", "Clutter_PaperFiles", "Clutter_Bottles",
                                                 "Clutter_DishSet", "Clutter_PlasticCrate"};
    const std::array<std::string, 3> plantIds = {"Clutter_CreepingVine", "Clutter_FernSprout", "Clutter_IvyMat"};
    const int loosePerRoom = st.value("looseItemsPerRoom", 0);
    const int plantsPerRoom = st.value("plantsPerRoom", 0);
    const int leavesPerRoom = st.value("leavesPerRoom", 0);

    for (const RoomRecord& room : plan.rooms) {
        const LevelGrid& grid = plan.levels[static_cast<size_t>(room.level)];
        std::vector<std::pair<int, int>> roomCells;
        for (int y = room.minY; y <= room.maxY; ++y) {
            for (int x = room.minX; x <= room.maxX; ++x) {
                const size_t idx = static_cast<size_t>(interiorGenIdx(x, y, w));
                if (grid.roomIds[idx] == room.id && grid.cells[idx] == CellKind::Floor) {
                    roomCells.push_back({x, y});
                }
            }
        }
        if (roomCells.empty()) continue;

        // Filth piles
        for (int f = 0; f < filthPerRoom; ++f) {
            const auto pt = roomCells[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(roomCells.size())))];
            FilthRecord fr;
            fr.level = room.level;
            fr.roomId = room.id;
            fr.x = pt.first;
            fr.y = pt.second;
            const float r = rng.unit();
            if (plan.spec.state == BuildingState::Looted && r < 0.20f) fr.defName = "Blood";
            else if (r < 0.45f) fr.defName = "Ash";
            else fr.defName = "Dirt";
            fr.thickness = 1 + interiorGenRoll(rng, 3);
            plan.filth.push_back(std::move(fr));
        }

        // Standable floor clutter: debris, looters' leavings, plants and leaves (never blocks movement or doors).
        const auto scatter = [&](const std::string& rpid, int x, int y, const char* category, float shrink) {
            const Json& rDef = db.props["props"][rpid];
            PlacedPiece dp;
            dp.id = static_cast<int>(plan.pieces.size());
            dp.level = room.level;
            dp.roomId = room.id;
            dp.propId = rpid;
            dp.defName = rDef.value("defName", rpid);
            dp.source = rDef.value("source", std::string("megascans_model"));
            dp.category = category;
            dp.mount = MountMode::Floor;
            dp.passability = "Standable";
            dp.cellX = x;
            dp.cellY = y;
            dp.position = {static_cast<float>(x) + rng.range(0.25f, 0.75f), static_cast<float>(y) + rng.range(0.25f, 0.75f),
                           static_cast<float>(room.level) * storeyH};
            dp.sizeM = {rDef["sizeM"][0].get<float>() * shrink, rDef["sizeM"][1].get<float>() * shrink,
                        rDef["sizeM"][2].get<float>()};
            dp.yawDeg = rng.range(0.0f, 360.0f);
            dp.maxHp = rDef["stats"].value("maxHitPoints", 20);
            dp.hp = dp.maxHp;
            dp.grime = 0.85f;
            const auto& col = rDef["preview"]["color"];
            dp.tint = {col[0].get<float>(), col[1].get<float>(), col[2].get<float>()};
            plan.pieces.push_back(std::move(dp));
        };
        const auto anyCell = [&]() {
            return roomCells[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(roomCells.size())))];
        };
        // Cells where damp, light and seeds get in: by windows, outer doors, breaches and under open roof.
        std::vector<std::pair<int, int>> damp;
        for (const auto& c : roomCells) {
            bool by = interiorGenExposed(plan, room.level, c.first, c.second);
            for (int k = 0; k < 4 && !by; ++k) {
                const int nx = c.first + (k == 0 ? 1 : k == 1 ? -1 : 0);
                const int ny = c.second + (k == 2 ? 1 : k == 3 ? -1 : 0);
                by = interiorGenInBounds(nx, ny, w, d) &&
                     grid.cells[static_cast<size_t>(interiorGenIdx(nx, ny, w))] == CellKind::Window;
            }
            if (by) damp.push_back(c);
        }
        for (int i = 0; i < debrisPerRoom; ++i) {
            const auto pt = anyCell();
            scatter(ruinPropIds[static_cast<size_t>(interiorGenRoll(rng, 3))], pt.first, pt.second, "ruin_clutter", 0.65f);
        }
        for (int i = 0; i < loosePerRoom; ++i) {
            const auto pt = anyCell();
            scatter(looseIds[static_cast<size_t>(interiorGenRoll(rng, 5))], pt.first, pt.second, "ruin_clutter", 1.0f);
        }
        for (int i = 0; i < plantsPerRoom && !damp.empty(); ++i) {
            const auto pt = damp[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(damp.size())))];
            scatter(plantIds[static_cast<size_t>(interiorGenRoll(rng, 3))], pt.first, pt.second, "ruin_clutter", rng.range(0.6f, 1.0f));
        }
        for (int i = 0; i < leavesPerRoom && !damp.empty(); ++i) {
            const auto pt = damp[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(damp.size())))];
            scatter("Clutter_LeafDrift", pt.first, pt.second, "ruin_clutter", 1.0f);
        }
        if (damaged) {  // broken masonry fans in from every breach and lies under fallen roof
            for (const auto& c : damp) {
                if (interiorGenExposed(plan, room.level, c.first, c.second) && rng.unit() < 0.45f) {
                    scatter("Clutter_Rubble", c.first, c.second, "ruin_clutter", rng.range(0.6f, 1.05f));
                }
            }
        }

        // Wear decals
        for (int dc = 0; dc < decalsPerRoom; ++dc) {
            const auto pt = roomCells[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(roomCells.size())))];
            WearDecalRecord wd;
            wd.level = room.level;
            wd.roomId = room.id;
            wd.onWall = (dc % 2 == 1);
            if (wd.onWall) {
                wd.decalId = wallDecalIds[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(wallDecalIds.size())))];
                wd.position = {static_cast<float>(room.minX) + 0.05f,
                               static_cast<float>(pt.second) + 0.5f,
                               static_cast<float>(room.level) * storeyH + rng.range(0.6f, 2.0f)};
                wd.yawDeg = 90.0f;
            } else {
                wd.decalId = floorDecalIds[static_cast<size_t>(interiorGenRoll(rng, static_cast<int>(floorDecalIds.size())))];
                wd.position = {static_cast<float>(pt.first) + 0.5f,
                               static_cast<float>(pt.second) + 0.5f,
                               static_cast<float>(room.level) * storeyH + 0.003f};
                wd.yawDeg = rng.range(0.0f, 360.0f);
            }
            wd.scale = rng.range(0.75f, 1.35f);
            wd.opacity = interiorGenClampF(room.floorSurface.grime * 0.9f + 0.15f, 0.2f, 0.9f);
            plan.wearDecals.push_back(std::move(wd));
        }
    }

    // 6d. Exact RimWorld RoomStatRules formulas per room!
    const int fullSize = rs.value("beautyFullSizeCells", 40);
    const float smallBase = rs.value("beautySmallBase", 20.0f);
    const float smallHalf = rs.value("beautySmallHalf", 0.5f);
    const float spacePerCell = rs.value("spacePerCell", 1.4f);
    const float blockerRed = rs.value("spaceBlockerReduction", 0.9f);
    const float wealthDiv = rs.value("wealthDivisor", 1500.0f);
    const float beautyDiv = rs.value("beautyDivisor", 3.0f);
    const float spaceDiv = rs.value("spaceDivisor", 125.0f);
    const float cleanBase = rs.value("cleanlinessBase", 1.0f);
    const float cleanDiv = rs.value("cleanlinessDivisor", 2.5f);
    const float avgW = rs.value("averageWeight", 65.0f);
    const float minW = rs.value("minWeight", 35.0f);
    const float spaceCap = rs.value("spaceCap", 500.0f);
    const float spaceCapKeep = rs.value("spaceCapKeep", 0.25f);

    for (RoomRecord& room : plan.rooms) {
        if (room.cellCount <= 0) continue;

        float floorBeauty = 1.0f;
        float floorClean = 0.0f;
        float floorVal = 12.0f;
        if (room.floorDef == "Carpet") { floorBeauty = 2.0f; floorClean = -0.2f; floorVal = 24.0f; }
        else if (room.floorDef == "SterileTile") { floorBeauty = -0.5f; floorClean = 0.6f; floorVal = 36.0f; }
        else if (room.floorDef == "StoneTile") { floorBeauty = 1.2f; floorClean = 0.2f; floorVal = 22.0f; }
        else if (room.floorDef == "SmoothedStone") { floorBeauty = 1.0f; floorClean = 0.2f; floorVal = 18.0f; }
        else if (room.floorDef == "Flagstone") { floorBeauty = 0.0f; floorClean = 0.0f; floorVal = 14.0f; }
        else if (room.floorDef == "PackedDirt") { floorBeauty = -1.0f; floorClean = -1.0f; floorVal = 0.0f; }

        float totalBeauty = floorBeauty * static_cast<float>(room.cellCount);
        float totalClean = floorClean * static_cast<float>(room.cellCount);
        float totalWealth = floorVal * static_cast<float>(room.cellCount);
        int blockerCells = 0;

        for (const PlacedPiece& p : plan.pieces) {
            if (p.roomId != room.id) continue;
            const Json& pDef = db.props["props"][p.propId];
            const float pb = pDef["stats"].value("beauty", 0.0f) * qualityFactor;
            const float pmv = pDef["stats"].value("marketValue", 0.0f) * qualityFactor;
            totalBeauty += pb;
            totalWealth += pmv;
            for (const StoredStack& ss : p.storedItems) {
                totalWealth += ss.marketValue;
            }
            if (p.mount == MountMode::Floor && p.passability != "Standable") {
                blockerCells += p.footprintW * p.footprintD;
            }
        }
        for (const FilthRecord& fr : plan.filth) {
            if (fr.roomId != room.id) continue;
            totalBeauty -= 5.0f * static_cast<float>(fr.thickness);
            totalClean -= 1.2f * static_cast<float>(fr.thickness);
        }

        const float beautyDenom = (room.cellCount < fullSize)
                                      ? (smallBase + smallHalf * static_cast<float>(room.cellCount))
                                      : static_cast<float>(room.cellCount);
        room.stats.beauty = totalBeauty / beautyDenom;
        room.stats.space = std::max(0.0f, spacePerCell * static_cast<float>(room.cellCount) -
                                              blockerRed * static_cast<float>(blockerCells));
        room.stats.wealth = totalWealth;
        room.stats.cleanliness = totalClean / static_cast<float>(room.cellCount);

        const float wScore = interiorGenSoftLog(room.stats.wealth / wealthDiv);
        const float bScore = interiorGenSoftLog(room.stats.beauty / beautyDiv);
        const float sScore = interiorGenSoftLog(room.stats.space / spaceDiv);
        const float cScore = interiorGenSoftLog(cleanBase + room.stats.cleanliness / cleanDiv);
        float imp = avgW * (wScore + bScore + sScore + cScore) / 4.0f +
                    minW * std::min({wScore, bScore, sScore, cScore});
        const float cap = spaceCap * sScore;
        if (imp > cap) {
            imp = spaceCapKeep * imp + (1.0f - spaceCapKeep) * cap;
        }
        room.stats.impressiveness = std::max(0.0f, imp);
        room.stats.impressivenessStage = interiorGenImpressivenessStage(room.stats.impressiveness);
    }
    (void)d;
}

// Wall-backed furniture and everything hung on a wall is drawn against the plaster, not at the cell edge.
void interiorGenPassWallFit(const RuleDatabase& db, InteriorPlan& plan) {
    const float gap = 0.5f - db.rules["grid"].value("wallThicknessM", 0.25f) * 0.5f;
    for (PlacedPiece& p : plan.pieces) {
        const Json& pd = db.props["props"][p.propId];
        const bool hung = p.mount == MountMode::Wall;
        if (!hung && (p.mount != MountMode::Floor || !pd.value("wallHug", false) || p.toppled)) continue;
        const LevelGrid& grid = plan.levels[static_cast<size_t>(p.level)];
        const int q = ((static_cast<int>(std::lround(p.yawDeg / 90.0f)) % 4) + 4) % 4;
        const int bx = (q == 1) ? -1 : (q == 3) ? 1 : 0;  // the way the back faces
        const int by = (q == 0) ? 1 : (q == 2) ? -1 : 0;
        bool walled = true;
        for (int dy = 0; dy < p.footprintD && walled; ++dy) {
            for (int dx = 0; dx < p.footprintW && walled; ++dx) {
                if ((bx > 0 && dx + 1 < p.footprintW) || (bx < 0 && dx > 0) || (by > 0 && dy + 1 < p.footprintD) ||
                    (by < 0 && dy > 0)) continue;
                const int x = p.cellX + dx + bx;
                const int y = p.cellY + dy + by;
                const CellKind c = interiorGenInBounds(x, y, grid.width, grid.depth)
                                       ? grid.cells[static_cast<size_t>(interiorGenIdx(x, y, grid.width))]
                                       : CellKind::Outside;
                walled = c == CellKind::OuterWall || c == CellKind::InnerWall || c == CellKind::Window;
            }
        }
        if (!walled) continue;
        const float spare = hung ? 0.0f
                                 : 0.5f * (bx != 0 ? static_cast<float>(p.footprintW) - p.sizeM.x
                                                   : static_cast<float>(p.footprintD) - p.sizeM.y);
        p.drawOffset = {static_cast<float>(bx) * (gap + spare), static_cast<float>(by) * (gap + spare), 0.0f};
    }
}

// Pass 7: one light point per lamp, with the room's colour and enough lumens for its floor area.
void interiorGenPassLights(const RuleDatabase& db, InteriorPlan& plan) {
    colony::Rng rng(colony::splitMix64(plan.spec.seed ^ kInteriorGenSaltLights));
    const float litChance = db.rules["states"][stateName(plan.spec.state)].value("litChance", 1.0f);
    const float storeyH = db.rules["grid"].value("storeyHeightM", 3.0f);
    std::vector<float> ceilingLamps(plan.rooms.size(), 0.0f);
    for (const PlacedPiece& p : plan.pieces) {
        if (p.mount == MountMode::Ceiling && p.category == "lighting") ceilingLamps[static_cast<size_t>(p.roomId)] += 1.0f;
    }
    for (const PlacedPiece& p : plan.pieces) {
        const Json& pd = db.props["props"][p.propId];
        if (!pd.contains("light") || p.roomId < 0) continue;
        const RoomRecord& room = plan.rooms[static_cast<size_t>(p.roomId)];
        const Json& rt = db.rules["roomTypes"][room.roomType];
        LightPoint l;
        l.level = p.level;
        l.roomId = p.roomId;
        l.pieceId = p.id;
        l.radiusM = pd["light"].value("radiusM", 6.0f);
        l.kelvin = pd["light"].value("kelvin", 3000);
        const float base = static_cast<float>(p.level) * storeyH;
        const float top = p.mount == MountMode::Ceiling ? p.position.z - 0.06f : p.position.z + p.sizeM.z * 0.9f;
        l.position = {p.position.x, p.position.y, interiorGenClampF(top, base + 0.2f, base + storeyH - 0.15f)};
        l.lumens = 450.0f;
        if (p.mount == MountMode::Ceiling) {
            const Json light = rt.value("light", Json::object());
            l.kelvin = light.value("kelvin", l.kelvin);
            l.lumens = interiorGenClampF(light.value("lumensPerM2", 180.0f) * static_cast<float>(room.cellCount) /
                                             std::max(1.0f, ceilingLamps[static_cast<size_t>(p.roomId)]), 400.0f, 6000.0f);
        }
        l.lit = !p.toppled && rng.unit() < litChance;
        l.flicker = l.lit && litChance < 1.0f;
        plan.lights.push_back(l);
    }
}

}  // namespace

bool RuleDatabase::loadFromText(const std::string& rulesText, const std::string& propsText, const std::string& texturesText) {
    loaded = false;
    error.clear();
    rules = procgen::parseDef(rulesText, "InteriorRules");
    props = procgen::parseDef(propsText, "InteriorProps");
    textures = texturesText.empty() ? Json{{"variantGroups", Json::object()}, {"variantPools", Json::object()}}
                                    : procgen::parseDef(texturesText, "InteriorTextures");
    if (!rules.is_object() || !props.is_object() || !textures.is_object() || !rules.contains("buildingTypes") ||
        !rules.contains("roomTypes") || !props.contains("props") || !textures.contains("variantGroups")) {
        error = "Invalid interior rules";
        return false;
    }
    loaded = true;
    return true;
}

bool RuleDatabase::loadFromFiles(const std::string& rulesPath, const std::string& texturesPath) {
    std::string rulesText;
    std::string texturesText;
    if (!procgen::readFile(rulesPath, rulesText) || !procgen::readFile(texturesPath, texturesText)) {
        loaded = false;
        error = "Cannot open interior rules: " + rulesPath + " or " + texturesPath;
        return false;
    }
    return loadFromText(rulesText, rulesText, texturesText);
}

const char* wealthName(WealthTier w) {
    switch (w) {
        case WealthTier::Poor: return "poor";
        case WealthTier::Middle: return "middle";
        case WealthTier::Rich: return "rich";
    }
    return "middle";
}

const char* eraName(EraKind e) {
    switch (e) {
        case EraKind::Lattice: return "Lattice";
        case EraKind::Fray: return "Fray";
        case EraKind::Reach: return "Reach";
        case EraKind::Concord: return "Concord";
    }
    return "Reach";
}

const char* stateName(BuildingState s) {
    switch (s) {
        case BuildingState::Tidy: return "tidy";
        case BuildingState::LivedIn: return "lived_in";
        case BuildingState::Abandoned: return "abandoned";
        case BuildingState::Looted: return "looted";
    }
    return "lived_in";
}

const char* factionName(FactionStyle f) {
    switch (f) {
        case FactionStyle::FrayCompact: return "FrayCompact";
        case FactionStyle::Concord: return "Concord";
        case FactionStyle::FreeHold: return "FreeHold";
        case FactionStyle::Clan: return "Clan";
        case FactionStyle::Pirate: return "Pirate";
    }
    return "FrayCompact";
}

const char* mountName(MountMode m) {
    switch (m) {
        case MountMode::Floor: return "floor";
        case MountMode::Wall: return "wall";
        case MountMode::Ceiling: return "ceiling";
        case MountMode::Rug: return "rug";
        case MountMode::Tabletop: return "tabletop";
    }
    return "floor";
}

bool parseWealth(const std::string& s, WealthTier& out) {
    if (s == "poor") { out = WealthTier::Poor; return true; }
    if (s == "middle") { out = WealthTier::Middle; return true; }
    if (s == "rich") { out = WealthTier::Rich; return true; }
    return false;
}

bool parseEra(const std::string& s, EraKind& out) {
    if (s == "Lattice" || s == "lattice") { out = EraKind::Lattice; return true; }
    if (s == "Fray" || s == "fray") { out = EraKind::Fray; return true; }
    if (s == "Reach" || s == "reach") { out = EraKind::Reach; return true; }
    if (s == "Concord" || s == "concord") { out = EraKind::Concord; return true; }
    return false;
}

bool parseState(const std::string& s, BuildingState& out) {
    if (s == "tidy") { out = BuildingState::Tidy; return true; }
    if (s == "lived_in" || s == "livedin") { out = BuildingState::LivedIn; return true; }
    if (s == "abandoned") { out = BuildingState::Abandoned; return true; }
    if (s == "looted") { out = BuildingState::Looted; return true; }
    return false;
}

bool parseFaction(const std::string& s, FactionStyle& out) {
    if (s == "FrayCompact" || s == "fray_compact") { out = FactionStyle::FrayCompact; return true; }
    if (s == "Concord" || s == "concord") { out = FactionStyle::Concord; return true; }
    if (s == "FreeHold" || s == "free_hold") { out = FactionStyle::FreeHold; return true; }
    if (s == "Clan" || s == "clan") { out = FactionStyle::Clan; return true; }
    if (s == "Pirate" || s == "pirate") { out = FactionStyle::Pirate; return true; }
    return false;
}

bool footprintFromThalassaPlot(const RuleDatabase& db, const std::string& plotId,
                               const Json& plotJson, uint64_t seed, FootprintSpec& out) {
    if (!db.loaded || !plotJson.is_object()) return false;

    out = FootprintSpec{};
    out.plotId = plotId;
    out.seed = interiorGenHashString(seed, plotId);
    out.worldX = plotJson.value("x", 0.0);
    out.worldY = plotJson.value("y", 0.0);
    out.worldZ = plotJson.value("z", 0.0);
    out.worldYawDeg = plotJson.value("yaw", 0.0);

    std::string pType = plotJson.value("type", std::string(""));
    const std::string dist = plotJson.value("district", std::string("CC"));
    if (pType.empty()) {
        // Dynamic Thalassa plot: derive sensible building type from district & seed.
        if (dist == "PA") pType = "Villa";
        else if (dist == "CC") pType = "Office";
        else if (dist == "HA") pType = "ShopRow";
        else if (dist == "NA") pType = "Warehouse";
        else if (dist == "HG") pType = "Villa";
        else if (dist == "ST") pType = "Tenement";
        else if (dist == "FU") pType = "Factory";
        else if (dist == "DC") pType = "Shack";
        else pType = "Hamlet";
    }

    const Json& mapTable = db.rules["thalassaPlotMapping"];
    std::string bType = "office";
    std::string wStr = "middle";
    std::string eStr = "Reach";
    std::string fStr = "FrayCompact";
    int maxW = 24;
    int maxD = 18;
    if (mapTable.contains(pType)) {
        const Json& m = mapTable[pType];
        bType = m.value("buildingType", bType);
        wStr = m.value("wealth", wStr);
        eStr = m.value("era", eStr);
        fStr = m.value("faction", fStr);
        maxW = m.value("maxW", maxW);
        maxD = m.value("maxD", maxD);
    }

    out.buildingType = bType;
    parseWealth(wStr, out.wealth);
    parseEra(eStr, out.era);
    parseFaction(fStr, out.faction);

    // Override era if plot explicitly has one
    if (plotJson.contains("era") && plotJson["era"].is_string()) {
        parseEra(plotJson["era"].get<std::string>(), out.era);
    }
    // Drowned Coast plots are often abandoned/lived-in; Palatine is tidy.
    if (dist == "PA") out.state = BuildingState::Tidy;
    else if (dist == "DC") out.state = BuildingState::Abandoned;
    else out.state = BuildingState::LivedIn;

    int rawW = plotJson.value("w", 14);
    int rawD = plotJson.value("d", 12);
    if (plotJson.contains("footprint") && plotJson["footprint"].is_array() && plotJson["footprint"].size() >= 2) {
        rawW = plotJson["footprint"][0].get<int>();
        rawD = plotJson["footprint"][1].get<int>();
    }
    const Json& btJson = db.rules["buildingTypes"][bType];
    const int minW = btJson.value("minW", 8);
    const int minD = btJson.value("minD", 8);
    out.width = interiorGenClamp(rawW, minW, maxW);
    out.depth = interiorGenClamp(rawD, minD, maxD);

    const int rawStoreys = plotJson.value("walkable", plotJson.value("storeys", 1));
    const int maxStoreys = db.rules["grid"].value("maxWalkableStoreys", 4);
    out.storeys = interiorGenClamp(rawStoreys, 1, maxStoreys);
    return true;
}

std::vector<WingSpec> splitIntoWings(const FootprintSpec& whole, int maxW, int maxD) {
    std::vector<WingSpec> out;
    maxW = std::max(8, maxW);
    maxD = std::max(8, maxD);
    // Neighbouring wings share one wall line, so n wings cover n * size - (n - 1) cells.
    const auto cut = [](int total, int most) {
        const int n = std::max(1, (total - 1 + most - 2) / (most - 1));
        std::vector<int> at(1, 0);
        for (int i = 1; i <= n; ++i) at.push_back((total - 1) * i / n);
        return at;
    };
    const std::vector<int> xs = cut(whole.width, maxW);
    const std::vector<int> ys = cut(whole.depth, maxD);
    const size_t area = static_cast<size_t>(whole.width) * static_cast<size_t>(whole.depth);
    const uint64_t base = interiorGenHashString(whole.seed, whole.plotId);
    for (size_t j = 0; j + 1 < ys.size(); ++j) {
        for (size_t i = 0; i + 1 < xs.size(); ++i) {
            WingSpec wing;
            wing.offsetX = xs[i];
            wing.offsetY = ys[j];
            wing.spec = whole;
            wing.spec.width = xs[i + 1] - xs[i] + 1;
            wing.spec.depth = ys[j + 1] - ys[j] + 1;
            wing.spec.seed = colony::splitMix64(base ^ (0x9E37ULL * (j * 64 + i + 1)));
            wing.spec.plotId = whole.plotId + "#" + std::to_string(i) + "_" + std::to_string(j);
            wing.spec.partyLeft = whole.partyLeft || i > 0;
            wing.spec.partyRight = whole.partyRight || i + 2 < xs.size();
            wing.spec.partyBack = whole.partyBack || j + 2 < ys.size();
            const auto crop = [&](const std::vector<uint8_t>& src, size_t level) {
                std::vector<uint8_t> dst;
                if (src.size() < (level + 1) * area) return dst;
                for (int y = 0; y < wing.spec.depth; ++y) {
                    for (int x = 0; x < wing.spec.width; ++x) {
                        dst.push_back(src[level * area + static_cast<size_t>((y + ys[j]) * whole.width + x + xs[i])]);
                    }
                }
                return dst;
            };
            wing.spec.cellMask = crop(whole.cellMask, 0);
            for (std::vector<uint8_t>& m : wing.spec.levelMasks) m = crop(m, 0);
            wing.spec.wallDamage.clear();
            wing.spec.roofOpen.clear();
            for (int lv = 0; lv < whole.storeys; ++lv) {
                const std::vector<uint8_t> a = crop(whole.wallDamage, static_cast<size_t>(lv));
                const std::vector<uint8_t> b = crop(whole.roofOpen, static_cast<size_t>(lv));
                wing.spec.wallDamage.insert(wing.spec.wallDamage.end(), a.begin(), a.end());
                wing.spec.roofOpen.insert(wing.spec.roofOpen.end(), b.begin(), b.end());
            }
            out.push_back(std::move(wing));
        }
    }
    return out;
}

InteriorPlan generateInterior(const RuleDatabase& db, const FootprintSpec& inputSpec) {
    InteriorPlan plan;
    if (!db.loaded) {
        plan.error = "RuleDatabase is not loaded.";
        return plan;
    }
    if (!db.rules["buildingTypes"].contains(inputSpec.buildingType)) {
        plan.error = "Unknown buildingType: " + inputSpec.buildingType;
        return plan;
    }

    plan.spec = inputSpec;
    const Json& bt = db.rules["buildingTypes"][plan.spec.buildingType];
    const int maxStoreys = db.rules["grid"].value("maxWalkableStoreys", 4);
    if (plan.spec.width <= 0) plan.spec.width = bt.value("defaultW", 14);
    if (plan.spec.depth <= 0) plan.spec.depth = bt.value("defaultD", 12);
    plan.spec.width = interiorGenClamp(plan.spec.width, 6, 48);
    plan.spec.depth = interiorGenClamp(plan.spec.depth, 6, 48);
    plan.spec.storeys = interiorGenClamp(plan.spec.storeys, 1, maxStoreys);

    interiorGenPassPartition(db, plan);
    interiorGenPassOpenings(db, plan);
    interiorGenPassDamage(plan);
    interiorGenPassSurfaces(db, plan);
    interiorGenPassFurniture(db, plan);
    interiorGenPassClutterAndStock(db, plan);
    interiorGenPassStateAndStats(db, plan);
    interiorGenPassWallFit(db, plan);
    interiorGenPassLights(db, plan);

    plan.valid = !plan.rooms.empty();
    return plan;
}

Json toJson(const InteriorPlan& plan, const RuleDatabase& db) {
    Json root;
    root["version"] = 2;
    root["valid"] = plan.valid;
    root["spec"] = {
        {"seed", plan.spec.seed},
        {"plotId", plan.spec.plotId},
        {"buildingType", plan.spec.buildingType},
        {"width", plan.spec.width},
        {"depth", plan.spec.depth},
        {"storeys", plan.spec.storeys},
        {"storeyHeightM", db.loaded ? db.rules["grid"].value("storeyHeightM", 3.0f) : 3.0f},
        {"wealth", wealthName(plan.spec.wealth)},
        {"era", eraName(plan.spec.era)},
        {"state", stateName(plan.spec.state)},
        {"faction", factionName(plan.spec.faction)},
        {"world", {{"x", plan.spec.worldX}, {"y", plan.spec.worldY}, {"z", plan.spec.worldZ}, {"yawDeg", plan.spec.worldYawDeg}}}
    };

    // Level grids (compact char rows for easy inspection & Blender wall reconstruction)
    Json levelsArr = Json::array();
    for (const LevelGrid& lg : plan.levels) {
        Json rows = Json::array();
        for (int y = 0; y < lg.depth; ++y) {
            std::string row;
            row.reserve(static_cast<size_t>(lg.width));
            for (int x = 0; x < lg.width; ++x) {
                switch (lg.cells[static_cast<size_t>(interiorGenIdx(x, y, lg.width))]) {
                    case CellKind::Outside: row.push_back(' '); break;
                    case CellKind::OuterWall: row.push_back('#'); break;
                    case CellKind::InnerWall: row.push_back('|'); break;
                    case CellKind::Door: row.push_back('D'); break;
                    case CellKind::Window: row.push_back('W'); break;
                    case CellKind::Floor: row.push_back('.'); break;
                    case CellKind::Stair: row.push_back('S'); break;
                    case CellKind::Breach: row.push_back('X'); break;
                }
            }
            rows.push_back(row);
        }
        levelsArr.push_back({
            {"level", lg.level},
            {"entry", {lg.entryX, lg.entryY}},
            {"rows", rows}
        });
    }
    root["levels"] = std::move(levelsArr);

    Json roomsArr = Json::array();
    for (const RoomRecord& r : plan.rooms) {
        roomsArr.push_back({
            {"id", r.id},
            {"level", r.level},
            {"roomType", r.roomType},
            {"rimworldRole", r.rimworldRole},
            {"bounds", {r.minX, r.minY, r.maxX, r.maxY}},
            {"cellCount", r.cellCount},
            {"openToSky", r.openToSky},
            {"floorDef", r.floorDef},
            {"floorSurface", {
                {"pool", r.floorSurface.poolId},
                {"group", r.floorSurface.groupId},
                {"primaryLayer", r.floorSurface.primaryLayerId},
                {"secondaryLayer", r.floorSurface.secondaryLayerId},
                {"secondaryWeight", r.floorSurface.secondaryWeight},
                {"tint", {r.floorSurface.tint.x, r.floorSurface.tint.y, r.floorSurface.tint.z}},
                {"grime", r.floorSurface.grime}
            }},
            {"wallSurface", {
                {"pool", r.wallSurface.poolId},
                {"group", r.wallSurface.groupId},
                {"primaryLayer", r.wallSurface.primaryLayerId},
                {"secondaryLayer", r.wallSurface.secondaryLayerId},
                {"secondaryWeight", r.wallSurface.secondaryWeight},
                {"tint", {r.wallSurface.tint.x, r.wallSurface.tint.y, r.wallSurface.tint.z}},
                {"grime", r.wallSurface.grime}
            }},
            {"stats", {
                {"beauty", r.stats.beauty},
                {"space", r.stats.space},
                {"wealth", r.stats.wealth},
                {"cleanliness", r.stats.cleanliness},
                {"impressiveness", r.stats.impressiveness},
                {"stage", r.stats.impressivenessStage}
            }}
        });
    }
    root["rooms"] = std::move(roomsArr);

    Json openArr = Json::array();
    for (const OpeningRecord& op : plan.openings) {
        openArr.push_back({
            {"level", op.level},
            {"cell", {op.x, op.y}},
            {"isWindow", op.isWindow},
            {"isExterior", op.isExterior},
            {"missingLeaf", op.missingLeaf},
            {"isArch", op.isArch},
            {"yawDeg", op.yawDeg},
            {"defName", op.defName},
            {"roomA", op.roomA},
            {"roomB", op.roomB}
        });
    }
    root["openings"] = std::move(openArr);

    Json piecesArr = Json::array();
    for (const PlacedPiece& p : plan.pieces) {
        std::string previewShape = "box";
        bool emitsLight = false;
        float lightRadius = 0.0f;
        int lightKelvin = 3000;
        if (db.loaded && db.props["props"].contains(p.propId)) {
            const Json& pd = db.props["props"][p.propId];
            previewShape = pd["preview"].value("shape", std::string("box"));
            if (pd.contains("light")) {
                emitsLight = true;
                lightRadius = pd["light"].value("radiusM", 5.0f);
                lightKelvin = pd["light"].value("kelvin", 3000);
            }
        }
        Json storedArr = Json::array();
        for (const StoredStack& ss : p.storedItems) {
            storedArr.push_back({
                {"defName", ss.itemDefName},
                {"count", ss.count},
                {"slot", ss.slotIndex},
                {"marketValue", ss.marketValue}
            });
        }
        Json pj = {
            {"id", p.id},
            {"level", p.level},
            {"roomId", p.roomId},
            {"propId", p.propId},
            {"defName", p.defName},
            {"source", p.source},
            {"category", p.category},
            {"mount", mountName(p.mount)},
            {"passability", p.passability},
            {"cell", {p.cellX, p.cellY}},
            {"footprint", {p.footprintW, p.footprintD}},
            {"position", {p.position.x, p.position.y, p.position.z}},
            {"drawOffset", {p.drawOffset.x, p.drawOffset.y, p.drawOffset.z}},
            {"sizeM", {p.sizeM.x, p.sizeM.y, p.sizeM.z}},
            {"yawDeg", p.yawDeg},
            {"shape", previewShape},
            {"hp", p.hp},
            {"maxHp", p.maxHp},
            {"grime", p.grime},
            {"tint", {p.tint.x, p.tint.y, p.tint.z}},
            {"supportPieceId", p.supportPieceId},
            {"toppled", p.toppled},
            {"ransacked", p.ransacked},
            {"tiltDeg", p.tiltDeg},
            {"storedItems", std::move(storedArr)}
        };
        if (p.hasInteract) {
            pj["interactionCell"] = {p.interactX, p.interactY};
        }
        if (emitsLight) {
            pj["light"] = {{"radiusM", lightRadius}, {"kelvin", lightKelvin}};
        }
        piecesArr.push_back(std::move(pj));
    }
    root["pieces"] = std::move(piecesArr);

    Json filthArr = Json::array();
    for (const FilthRecord& f : plan.filth) {
        filthArr.push_back({
            {"level", f.level},
            {"roomId", f.roomId},
            {"cell", {f.x, f.y}},
            {"defName", f.defName},
            {"thickness", f.thickness}
        });
    }
    root["filth"] = std::move(filthArr);

    Json decalArr = Json::array();
    for (const WearDecalRecord& wd : plan.wearDecals) {
        decalArr.push_back({
            {"level", wd.level},
            {"roomId", wd.roomId},
            {"decalId", wd.decalId},
            {"onWall", wd.onWall},
            {"position", {wd.position.x, wd.position.y, wd.position.z}},
            {"yawDeg", wd.yawDeg},
            {"scale", wd.scale},
            {"opacity", wd.opacity}
        });
    }
    root["wearDecals"] = std::move(decalArr);

    Json lightArr = Json::array();
    for (const LightPoint& l : plan.lights) {
        lightArr.push_back({
            {"level", l.level},
            {"roomId", l.roomId},
            {"pieceId", l.pieceId},
            {"position", {l.position.x, l.position.y, l.position.z}},
            {"kelvin", l.kelvin},
            {"lumens", l.lumens},
            {"radiusM", l.radiusM},
            {"lit", l.lit},
            {"flicker", l.flicker}
        });
    }
    root["lights"] = std::move(lightArr);

    return root;
}

std::string toJsonString(const InteriorPlan& plan, const RuleDatabase& db, int indent) {
    return toJson(plan, db).dump(indent);
}

}  // namespace interiors
}  // namespace colony
