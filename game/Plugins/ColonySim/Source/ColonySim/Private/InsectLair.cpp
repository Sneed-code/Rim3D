// The great insect lair (docs/design/insect-lair.md): where its hole goes, its chambers and tunnels, and what stands in it.
#include "ColonySim/InsectLair.h"

#include "ColonySim/Defs.h"
#include "ColonySim/LairMesh.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace colony {

namespace {

constexpr float kLairSampleM = 0.5f;
constexpr float kLairStandM = 0.42f;   // a cell's middle this far in from the wall: one can stand in it
constexpr float kLairMouthLow = 2.6f;  // the mouth's ceiling over its floor, and the least anywhere on the main way
constexpr int kLairSeamFrom = 4;       // the seam's first row lies this far past the hole's floor
constexpr int kLairSeamRows = 2;
constexpr int kLairStub = 5;           // the straight way in behind the seam before it turns

uint64_t lairHash(uint64_t seed, int64_t x, int64_t y) {
    return splitMix64(splitMix64(seed ^ static_cast<uint64_t>(x)) ^ static_cast<uint64_t>(y));
}
float lairUnit(uint64_t h) { return static_cast<float>(h >> 40) * (1.0f / 16777216.0f); }
float lairClamp01(float t) { return std::min(1.0f, std::max(0.0f, t)); }
float lairMix(float a, float b, float t) { return a + (b - a) * t; }
float lairSmooth(float t) {
    t = lairClamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
float lairDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

// Value noise in -1..1.
float lairNoise(uint64_t seed, float x, float y, float cell) {
    const float gx = x / cell;
    const float gy = y / cell;
    const float fx = std::floor(gx);
    const float fy = std::floor(gy);
    const int64_t ix = static_cast<int64_t>(fx);
    const int64_t iy = static_cast<int64_t>(fy);
    const float tx = lairSmooth(gx - fx);
    const float ty = lairSmooth(gy - fy);
    const auto at = [&](int64_t dx, int64_t dy) { return lairUnit(lairHash(seed, ix + dx, iy + dy)); };
    return 2.0f * lairMix(lairMix(at(0, 0), at(1, 0), tx), lairMix(at(0, 1), at(1, 1), tx), ty) - 1.0f;
}

// A direction, evenly spread, without trigonometry (the same on every compiler).
std::array<float, 2> lairDirection(Rng& rng) {
    for (;;) {
        const float x = rng.range(-1.0f, 1.0f);
        const float y = rng.range(-1.0f, 1.0f);
        const float d = x * x + y * y;
        if (d > 0.01f && d <= 1.0f) {
            const float s = std::sqrt(d);
            return {x / s, y / s};
        }
    }
}

// Metres in from the edge of an ellipse (negative outside), good enough near the edge.
float lairInEllipse(const LairRoom& r, float x, float y) {
    const float dx = x - r.x;
    const float dy = y - r.y;
    const float a = (dx * r.ux + dy * r.uy) / r.rx;
    const float b = (-dx * r.uy + dy * r.ux) / r.ry;
    return (1.0f - std::sqrt(a * a + b * b)) * std::min(r.rx, r.ry);
}

struct LairNear {
    float in = -1.0e9f;
    float z = 0.0f, half = 1.0f;
};

LairNear lairInTunnel(const LairTunnel& t, float x, float y) {
    LairNear best;
    for (size_t i = 0; i + 1 < t.path.size(); ++i) {
        const std::array<float, 4>& a = t.path[i];
        const std::array<float, 4>& b = t.path[i + 1];
        const float vx = b[0] - a[0];
        const float vy = b[1] - a[1];
        const float len = std::max(1.0e-6f, vx * vx + vy * vy);
        const float k = lairClamp01(((x - a[0]) * vx + (y - a[1]) * vy) / len);
        const float half = lairMix(a[3], b[3], k);
        const float in = half - lairDist(x, y, a[0] + vx * k, a[1] + vy * k);
        if (in > best.in) {
            best = LairNear{in, lairMix(a[2], b[2], k), half};
        }
    }
    return best;
}

// The least distance between a tunnel's middle line and a chamber's rim.
float lairClearOf(const std::vector<std::array<float, 4>>& path, const LairRoom& r) {
    float best = 1.0e9f;
    for (const std::array<float, 4>& p : path) {
        best = std::min(best, -lairInEllipse(r, p[0], p[1]) - p[3]);
    }
    return best;
}

float lairPathGap(const std::vector<std::array<float, 4>>& a, const std::vector<std::array<float, 4>>& b) {
    float best = 1.0e9f;
    for (const std::array<float, 4>& p : a) {
        for (const std::array<float, 4>& q : b) {
            best = std::min(best, lairDist(p[0], p[1], q[0], q[1]) - p[3] - q[3]);
        }
    }
    return best;
}

}  // namespace

const char* lairRoomName(LairRoomKind kind) {
    static constexpr const char* kNames[] = {"gate", "brood", "larder", "den", "midden", "pocket", "nursery", "queen"};
    return kNames[static_cast<size_t>(kind)];
}

const char* lairPropName(LairPropKind kind) {
    static constexpr const char* kNames[] = {"mound", "eggs",   "cocoon", "comb",   "resin", "husks",
                                             "bones", "strand", "glow",   "column", "root",  "loot"};
    return kNames[static_cast<size_t>(kind)];
}

LairRules LairRules::read(const DefDatabase& defs) {
    LairRules r;
    const Def* d = defs.find("Rules", "LairRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* path, float fallback) { return static_cast<float>(d->number(path, static_cast<double>(fallback))); };
    const auto whole = [&](const char* path, int fallback) { return static_cast<int>(d->integer(path, fallback)); };
    r.on = true;
    r.minMap = whole("minMapM", r.minMap);
    r.awayMin = num("hole.awayMinM", r.awayMin);
    r.awayMax = num("hole.awayMaxM", r.awayMax);
    r.edgeM = num("hole.edgeM", r.edgeM);
    r.dryM = num("hole.dryM", r.dryM);
    r.holeRadius = num("hole.radiusM", r.holeRadius);
    r.holeFloor = num("hole.floorRadiusM", r.holeFloor);
    r.holeDepth = num("hole.depthM", r.holeDepth);
    r.rimM = num("hole.rimM", r.rimM);
    r.rimOut = num("hole.rimRadiusM", r.rimOut);
    r.deadM = num("hole.deadRadiusM", r.deadM);
    r.mouthHalf = num("hole.mouthHalfM", r.mouthHalf);
    r.spreadM = num("spread.halfM", r.spreadM);
    r.gapM = num("spread.gapM", r.gapM);
    r.brood = whole("spread.brood", r.brood);
    r.larder = whole("spread.larder", r.larder);
    r.den = whole("spread.den", r.den);
    r.midden = whole("spread.midden", r.midden);
    r.nursery = whole("spread.nursery", r.nursery);
    r.pocket = whole("spread.pocket", r.pocket);
    r.queenRadius = num("spread.queenRadiusM", r.queenRadius);
    r.queenHigh = num("spread.queenHighM", r.queenHigh);
    r.loops = num("spread.loops", r.loops);
    r.tunnelMin = num("tunnels.halfMinM", r.tunnelMin);
    r.tunnelMax = num("tunnels.halfMaxM", r.tunnelMax);
    r.mainMin = num("tunnels.mainHalfMinM", r.mainMin);
    r.mainMax = num("tunnels.mainHalfMaxM", r.mainMax);
    r.shallowM = num("tunnels.shallowM", r.shallowM);
    r.deepM = num("tunnels.deepM", r.deepM);
    r.slopeMost = num("tunnels.slopeMost", r.slopeMost);
    r.queenMounds = whole("mounds.queen", r.queenMounds);
    r.broodMounds = whole("mounds.brood", r.broodMounds);
    r.denMounds = whole("mounds.den", r.denMounds);
    r.gateMounds = whole("mounds.gate", r.gateMounds);
    r.larderMounds = whole("mounds.larder", r.larderMounds);
    r.eggsPer100M2 = num("dress.eggsPer100M2", r.eggsPer100M2);
    r.glowPer100M2 = num("dress.glowPer100M2", r.glowPer100M2);
    r.ribEveryM = std::max(1.0f, num("dress.ribEveryM", r.ribEveryM));
    r.strandPer100M2 = num("dress.strandPer100M2", r.strandPer100M2);
    r.huskPer100M2 = num("dress.huskPer100M2", r.huskPer100M2);
    r.foundM = num("life.foundM", r.foundM);
    r.wakeM = num("life.wakeM", r.wakeM);
    r.points = num("life.points", r.points);
    r.insectsMin = whole("life.insectsMin", r.insectsMin);
    r.insectsMost = whole("life.insectsMost", r.insectsMost);
    r.noticeM = num("life.noticeM", r.noticeM);
    r.feelM = num("life.feelM", r.feelM);
    r.callM = num("life.callM", r.callM);
    r.outsideM = num("life.outsideM", r.outsideM);
    r.hatchSeconds = std::max(1.0, d->number("life.hatchSeconds", r.hatchSeconds));
    r.regrowDays = std::max(0.01, d->number("life.regrowDays", r.regrowDays));
    r.queenLeashM = num("life.queenLeashM", r.queenLeashM);
    r.queenReachM = num("life.queenReachM", r.queenReachM);
    r.queenBodyM = num("life.queenBodyM", r.queenBodyM);
    const auto names = [&](const char* path, std::vector<std::string>& out) {
        for (size_t i = 0; i < d->count(path); ++i) {
            out.push_back(d->textAt(path, i));
        }
    };
    names("life.guards", r.guards);
    names("life.tenders", r.tenders);
    names("life.sleepers", r.sleepers);
    r.queen = d->text("life.queen", r.queen);
    r.loot = d->text("life.loot", r.loot);
    r.deadLoot = d->text("life.deadLoot", r.deadLoot);
    return r;
}

// The hole: dry open ground a walk from where one lands, with room under the map behind its mouth. The mouth looks back
// the way one comes, so the lair spreads away from the colony.
bool InsectLair::holeFits(const LairRules& rules, const Land& land, int x, int y, int dx, int dy, bool strict) const {
    const int need = static_cast<int>(std::ceil(rules.edgeM));
    const int spread = static_cast<int>(std::ceil(rules.spreadM));
    const int middle = kLairSeamFrom + kLairStub + spread;
    const int minX = std::min(x - static_cast<int>(rules.rimOut), x + dx * middle - spread);
    const int maxX = std::max(x + static_cast<int>(rules.rimOut), x + dx * middle + spread);
    const int minY = std::min(y - static_cast<int>(rules.rimOut), y + dy * middle - spread);
    const int maxY = std::max(y + static_cast<int>(rules.rimOut), y + dy * middle + spread);
    if (minX < need || minY < need || maxX >= land.width - need || maxY >= land.height - need) {
        return false;
    }
    if (!strict) {
        return true;
    }
    const int dry = static_cast<int>(std::ceil(rules.dryM));
    float low = 1.0e9f;
    float high = -1.0e9f;
    for (int cy = y - dry; cy <= y + dry; ++cy) {
        for (int cx = x - dry; cx <= x + dry; ++cx) {
            if ((cx - x) * (cx - x) + (cy - y) * (cy - y) > dry * dry) {
                continue;
            }
            if (!land.open(cx, cy)) {
                return false;
            }
            const float g = land.ground(cx, cy);
            low = std::min(low, g);
            high = std::max(high, g);
        }
    }
    return high - low < 3.0f;
}

bool InsectLair::findHole(const LairRules& rules, uint64_t seed, const Land& land) {
    Rng rng(seed ^ 0x484F4C45ULL, 5);
    static constexpr int kWays[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    const float midX = static_cast<float>(land.width) * 0.5f;
    const float midY = static_cast<float>(land.height) * 0.5f;
    // On a small map the ring is as far out as there is room for.
    const float room = std::min(midX, midY) - rules.edgeM - rules.rimOut;
    const float farM = std::min(rules.awayMax, room);
    const float nearM = std::min(rules.awayMin, farM * 0.8f);
    for (int tries = 0; tries < 900; ++tries) {
        const std::array<float, 2> way = lairDirection(rng);
        const float out = rng.range(nearM, farM);
        const int x = static_cast<int>(midX + way[0] * out);
        const int y = static_cast<int>(midY + way[1] * out);
        // The four ways in, the one leading away from the middle of the map first.
        std::array<int, 4> order{0, 1, 2, 3};
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            return way[0] * static_cast<float>(kWays[a][0]) + way[1] * static_cast<float>(kWays[a][1]) >
                   way[0] * static_cast<float>(kWays[b][0]) + way[1] * static_cast<float>(kWays[b][1]);
        });
        for (const int k : order) {
            if (holeFits(rules, land, x, y, kWays[k][0], kWays[k][1], true)) {
                entrance_ = CellPos{x, y, 0};
                mouthX_ = kWays[k][0];
                mouthY_ = kWays[k][1];
                return true;
            }
        }
    }
    return false;
}

bool InsectLair::plan(const LairRules& rules, uint64_t seed, const Land& land, CellPos entrance) {
    rooms_.clear();
    tunnels_.clear();
    props_.clear();
    seam_.clear();
    if (!rules.on || std::min(land.width, land.height) < rules.minMap) {
        return false;
    }
    seed_ = seed;
    width_ = land.width;
    height_ = land.height;
    if (entrance.x >= 0 && entrance.y >= 0 && entrance.x < land.width && entrance.y < land.height) {
        static constexpr int kWays[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        const float ox = static_cast<float>(entrance.x) - static_cast<float>(land.width) * 0.5f;
        const float oy = static_cast<float>(entrance.y) - static_cast<float>(land.height) * 0.5f;
        float best = -1.0e9f;
        for (const auto& way : kWays) {
            // Away from the middle of the map, but above all with open ground on the side one comes from.
            int free = 0;
            for (int along = 16; along <= 46; along += 2) {
                for (int side = -4; side <= 4; side += 2) {
                    free += land.open(entrance.x - way[0] * along - way[1] * side, entrance.y - way[1] * along + way[0] * side) ? 1 : 0;
                }
            }
            const float score = 5.0f * static_cast<float>(free) + ox * static_cast<float>(way[0]) + oy * static_cast<float>(way[1]);
            if (score > best && holeFits(rules, land, entrance.x, entrance.y, way[0], way[1], false)) {
                best = score;
                entrance_ = CellPos{entrance.x, entrance.y, 0};
                mouthX_ = way[0];
                mouthY_ = way[1];
            }
        }
        if (best <= -1.0e9f) {
            return false;
        }
    } else if (!findHole(rules, seed, land)) {
        return false;
    }
    holeRadius_ = rules.holeRadius;
    holeFloor_ = rules.holeFloor;
    holeDepth_ = rules.holeDepth;
    rimM_ = rules.rimM;
    rimOut_ = rules.rimOut;
    deadM_ = rules.deadM;
    mouthHalf_ = rules.mouthHalf;
    groundM_ = land.ground(entrance_.x, entrance_.y);
    // The rows and columns where ground and lair are one place.
    const int side = static_cast<int>(std::floor(mouthHalf_));
    for (int row = 0; row < kLairSeamRows; ++row) {
        const int along = static_cast<int>(holeFloor_) + kLairSeamFrom + row;
        for (int k = -side; k <= side; ++k) {
            seam_.push_back(CellPos{entrance_.x + mouthX_ * along - mouthY_ * k, entrance_.y + mouthY_ * along + mouthX_ * k, 0});
        }
    }
    // A plan that comes out with a chamber cut off, or without its queen, is thrown away for the next.
    for (uint64_t again = 0; again < 24; ++again) {
        const uint64_t s = splitMix64(seed + again * 0x9E3779B97F4A7C15ULL);
        rooms_.clear();
        tunnels_.clear();
        if (spread(rules, s)) {
            joinRooms(rules, s);
            digFields(rules, s);
            if (closeStray()) {
                dress(rules, s);
                fillSolids();
                easeEarth();
                lairPlaceSacs(*this, props_);
                for (LairProp& p : props_) {
                    p.deep = std::max(0.0f, in(p.x, p.y));
                    p.held = (p.nx != 0.0f || p.ny != 0.0f) && behind(p) < 0.0f;
                }
                cut_.clear();
                blocks_.assign(static_cast<size_t>(bounds_.sizeX / kLairBlock + 1) * static_cast<size_t>(bounds_.sizeY / kLairBlock + 1), 1u);
                return true;
            }
        }
    }
    rooms_.clear();
    tunnels_.clear();
    seam_.clear();
    return false;
}

// Where the chambers go: the gate behind the mouth, the queen's hall at the far end, the rest wherever there is room.
bool InsectLair::spread(const LairRules& rules, uint64_t seed) {
    Rng rng(seed ^ 0x524F4F4DULL, 7);
    const float ax = static_cast<float>(mouthX_);
    const float ay = static_cast<float>(mouthY_);
    const float mouthX = static_cast<float>(entrance_.x) + 0.5f + ax * (holeFloor_ + static_cast<float>(kLairSeamFrom + kLairStub));
    const float mouthY = static_cast<float>(entrance_.y) + 0.5f + ay * (holeFloor_ + static_cast<float>(kLairSeamFrom + kLairStub));
    const float r = rules.spreadM;
    const float midX = mouthX + ax * r;
    const float midY = mouthY + ay * r;
    const auto add = [&](LairRoomKind kind, float along, float across, float rx, float ry, float high, const std::array<float, 2>& way) {
        LairRoom room;
        room.id = static_cast<int>(rooms_.size());
        room.kind = kind;
        room.x = midX + ax * along - ay * across;
        room.y = midY + ay * along + ax * across;
        room.rx = rx;
        room.ry = ry;
        room.ux = way[0];
        room.uy = way[1];
        room.highM = high;
        rooms_.push_back(room);
    };
    // Round enough to be judged by circles; the long ones are turned any way.
    const auto fits = [&](float along, float across, float reach) {
        if (along * along + across * across > (r - reach) * (r - reach) || along - reach < -r + 3.0f) {
            return false;
        }
        const float x = midX + ax * along - ay * across;
        const float y = midY + ay * along + ax * across;
        for (const LairRoom& o : rooms_) {
            if (lairDist(x, y, o.x, o.y) < reach + std::max(o.rx, o.ry) + rules.gapM) {
                return false;
            }
        }
        return true;
    };
    // The gate sits off to one side, so nobody sees down the whole way from the mouth.
    const float gateSide = rng.unit() < 0.5f ? -1.0f : 1.0f;
    add(LairRoomKind::Gate, -r + rng.range(11.0f, 14.0f), gateSide * rng.range(9.0f, 13.0f), rng.range(7.0f, 8.5f), rng.range(5.5f, 6.5f), rng.range(4.5f, 5.5f),
        lairDirection(rng));
    const float qx = rules.queenRadius * rng.range(1.0f, 1.18f);
    const float qy = rules.queenRadius * rng.range(0.82f, 0.95f);
    queen_ = static_cast<int>(rooms_.size());
    add(LairRoomKind::Queen, r - qx - rng.range(3.0f, 7.0f), -gateSide * rng.range(2.0f, 16.0f), qx, qy, rules.queenHigh, lairDirection(rng));
    struct Want {
        LairRoomKind kind;
        int count;
        float rMin, rMax, high;
    };
    const Want wants[] = {{LairRoomKind::Nursery, rules.nursery, 5.0f, 6.5f, 4.6f}, {LairRoomKind::Brood, rules.brood, 7.0f, 9.5f, 6.0f},
                          {LairRoomKind::Den, rules.den, 6.0f, 8.0f, 5.4f},         {LairRoomKind::Larder, rules.larder, 5.5f, 7.5f, 5.0f},
                          {LairRoomKind::Midden, rules.midden, 5.0f, 6.5f, 4.4f},   {LairRoomKind::Pocket, rules.pocket, 2.8f, 4.2f, 3.4f}};
    for (const Want& want : wants) {
        for (int i = 0; i < want.count; ++i) {
            const float rx = rng.range(want.rMin, want.rMax);
            const float ry = rx * rng.range(0.7f, 0.95f);
            const std::array<float, 2> way = lairDirection(rng);
            for (int tries = 0; tries < 260; ++tries) {
                float along = 0.0f;
                float across = 0.0f;
                if (want.kind == LairRoomKind::Nursery) {
                    // Beside the queen's hall.
                    const LairRoom& q = rooms_[static_cast<size_t>(queen_)];
                    const std::array<float, 2> out = lairDirection(rng);
                    const float far = std::max(q.rx, q.ry) + rx + rules.gapM + rng.range(0.0f, 5.0f);
                    const float wx = q.x + out[0] * far - midX;
                    const float wy = q.y + out[1] * far - midY;
                    along = wx * ax + wy * ay;
                    across = -wx * ay + wy * ax;
                } else {
                    along = rng.range(-r, r);
                    across = rng.range(-r, r);
                }
                if (fits(along, across, std::max(rx, ry))) {
                    add(want.kind, along, across, rx, ry, want.high * rng.range(0.9f, 1.12f), way);
                    break;
                }
            }
        }
    }
    int brood = 0;
    for (const LairRoom& room : rooms_) {
        brood += room.kind == LairRoomKind::Brood ? 1 : 0;
    }
    return brood > 0 && rooms_.size() >= 10;
}

// The tunnels: the shortest set that joins every chamber, then some more, so there is always another way round.
void InsectLair::joinRooms(const LairRules& rules, uint64_t seed) {
    Rng rng(seed ^ 0x54554E4EULL, 9);
    const size_t n = rooms_.size();
    const auto rim = [&](size_t a, size_t b) {
        const LairRoom& p = rooms_[a];
        const LairRoom& q = rooms_[b];
        return lairDist(p.x, p.y, q.x, q.y) - 0.5f * (p.rx + p.ry + q.rx + q.ry);
    };
    // A winding way between two points: bent by noise, straight where it meets its ends.
    const auto wind = [&](float x0, float y0, float x1, float y1, float bend, uint64_t s, float halfMin, float halfMax) {
        std::vector<std::array<float, 4>> path;
        const float len = std::max(0.1f, lairDist(x0, y0, x1, y1));
        const float ux = (x1 - x0) / len;
        const float uy = (y1 - y0) / len;
        const int count = std::max(3, static_cast<int>(std::ceil(len / 1.25f)));
        for (int i = 0; i <= count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(count);
            const float ends = lairSmooth(std::min(t, 1.0f - t) * 3.2f);
            const float off = ends * bend * (lairNoise(s, t * len, 0.0f, 13.0f) * 1.0f + lairNoise(s, t * len, 40.0f, 5.5f) * 0.32f);
            const float half = lairMix(halfMin, halfMax, 0.5f + 0.5f * lairNoise(s, t * len, 80.0f, 6.0f));
            path.push_back({x0 + ux * t * len - uy * off, y0 + uy * t * len + ux * off, 0.0f, half});
        }
        return path;
    };
    const auto clear = [&](const std::vector<std::array<float, 4>>& path, int a, int b) {
        for (const LairRoom& r : rooms_) {
            if (r.id != a && r.id != b && lairClearOf(path, r) < 1.6f) {
                return false;
            }
        }
        for (const std::array<float, 4>& p : path) {
            if (p[0] < 6.0f || p[1] < 6.0f || p[0] > static_cast<float>(width_) - 6.0f || p[1] > static_cast<float>(height_) - 6.0f) {
                return false;
            }
        }
        return true;
    };
    // Tries bends until one misses every other chamber; false if none does.
    const auto dig = [&](size_t a, size_t b, bool main, bool must) {
        const LairRoom& p = rooms_[a];
        const LairRoom& q = rooms_[b];
        LairTunnel t;
        t.from = p.id;
        t.to = q.id;
        t.main = main;
        for (int tries = 0; tries < 14; ++tries) {
            const float bend = std::min(9.0f, 2.5f + rim(a, b) * 0.28f) * (1.0f - 0.07f * static_cast<float>(tries));
            t.path = wind(p.x, p.y, q.x, q.y, bend, splitMix64(rng.next()), main ? rules.mainMin : rules.tunnelMin, main ? rules.mainMax : rules.tunnelMax);
            if (clear(t.path, p.id, q.id)) {
                tunnels_.push_back(t);
                return true;
            }
        }
        if (must) {
            tunnels_.push_back(t);  // it runs through another chamber: a way through is no harm
        }
        return must;
    };
    // From the mouth: straight in, then round to the gate.
    {
        const float ax = static_cast<float>(mouthX_);
        const float ay = static_cast<float>(mouthY_);
        const float ex = static_cast<float>(entrance_.x) + 0.5f;
        const float ey = static_cast<float>(entrance_.y) + 0.5f;
        const float seamAt = holeFloor_ + static_cast<float>(kLairSeamFrom);
        LairTunnel t;
        t.from = -1;
        t.to = 0;
        t.main = true;
        t.path.push_back({ex + ax * (seamAt - 3.0f), ey + ay * (seamAt - 3.0f), 0.0f, mouthHalf_ + 0.4f});
        t.path.push_back({ex + ax * (seamAt + 2.0f), ey + ay * (seamAt + 2.0f), 0.0f, mouthHalf_ + 0.4f});
        const float inX = ex + ax * (seamAt + static_cast<float>(kLairStub));
        const float inY = ey + ay * (seamAt + static_cast<float>(kLairStub));
        const LairRoom& gate = rooms_[0];
        for (int i = 0; i <= 12; ++i) {
            // A quarter turn: along the way in first, then across to the gate.
            const float k = static_cast<float>(i) / 12.0f;
            const float cx = inX + ax * 5.0f;
            const float cy = inY + ay * 5.0f;
            const float x = lairMix(lairMix(inX, cx, k), lairMix(cx, gate.x, k), k);
            const float y = lairMix(lairMix(inY, cy, k), lairMix(cy, gate.y, k), k);
            t.path.push_back({x, y, 0.0f, rules.mainMin});
        }
        tunnels_.push_back(t);
    }
    // Prim's: from the gate, always the nearest chamber not joined yet. The queen's hall is a dead end of the tree: nobody
    // passes through it on the way somewhere else.
    std::vector<uint8_t> in(n, 0);
    std::vector<std::pair<size_t, size_t>> joined;
    in[0] = 1;
    for (size_t count = 1; count < n; ++count) {
        size_t bestA = 0;
        size_t bestB = 0;
        float best = 1.0e9f;
        for (size_t a = 0; a < n; ++a) {
            if (in[a] == 0 || (rooms_[a].kind == LairRoomKind::Queen && count + 2 < n) || rooms_[a].kind == LairRoomKind::Pocket) {
                continue;
            }
            for (size_t b = 0; b < n; ++b) {
                if (in[b] != 0) {
                    continue;
                }
                const bool queenEarly = rooms_[b].kind == LairRoomKind::Queen && count + 1 < n - static_cast<size_t>(rules.pocket);
                const bool besideMouth = false;
                const float d = rim(a, b) + (queenEarly || besideMouth ? 60.0f : 0.0f) + (rooms_[b].kind == LairRoomKind::Pocket ? 25.0f : 0.0f);
                if (d < best) {
                    best = d;
                    bestA = a;
                    bestB = b;
                }
            }
        }
        in[bestB] = 1;
        joined.emplace_back(bestA, bestB);
    }
    // The way from the gate to the queen is the wide one.
    std::vector<int> parent(n, -1);
    for (const auto& [a, b] : joined) {
        parent[b] = static_cast<int>(a);
        rooms_[b].steps = rooms_[a].steps + 1;
    }
    std::vector<uint8_t> wide(n, 0);
    for (int at = queen_; at >= 0; at = parent[static_cast<size_t>(at)]) {
        wide[static_cast<size_t>(at)] = 1;
    }
    for (const auto& [a, b] : joined) {
        dig(a, b, wide[b] != 0, true);
    }
    // More ways round: the shortest that cross nothing.
    std::vector<std::pair<float, std::pair<size_t, size_t>>> more;
    for (size_t a = 0; a < n; ++a) {
        for (size_t b = a + 1; b < n; ++b) {
            const bool has = std::any_of(joined.begin(), joined.end(), [&](const auto& j) {
                return (j.first == a && j.second == b) || (j.first == b && j.second == a);
            });
            if (!has && rooms_[a].kind != LairRoomKind::Pocket && rooms_[b].kind != LairRoomKind::Pocket && rim(a, b) < 34.0f) {
                more.push_back({rim(a, b), {a, b}});
            }
        }
    }
    std::sort(more.begin(), more.end());
    int left = static_cast<int>(std::lround(rules.loops * static_cast<float>(n)));
    for (const auto& [d, pair] : more) {
        if (left <= 0) {
            break;
        }
        (void)d;
        const size_t before = tunnels_.size();
        if (!dig(pair.first, pair.second, false, false)) {
            continue;
        }
        bool crosses = false;
        const LairTunnel& t = tunnels_.back();
        for (size_t i = 0; i < before && !crosses; ++i) {
            const LairTunnel& o = tunnels_[i];
            const bool shares = o.from == t.from || o.to == t.from || o.from == t.to || o.to == t.to;
            crosses = !shares && lairPathGap(o.path, t.path) < 1.4f;
        }
        if (crosses) {
            tunnels_.pop_back();
        } else {
            --left;
        }
    }
    // How deep: further from the mouth is deeper, the queen's hall deepest of all.
    int most = 1;
    for (const LairRoom& r : rooms_) {
        most = std::max(most, r.steps);
    }
    for (LairRoom& r : rooms_) {
        const float t = static_cast<float>(r.steps) / static_cast<float>(most);
        float deep = lairMix(rules.shallowM + 1.5f, rules.deepM - 3.0f, t) + rng.range(-1.2f, 1.2f);
        if (r.kind == LairRoomKind::Queen) {
            deep = rules.deepM;
        }
        r.z = groundM_ - deep;
    }
    const float mouthZ = groundM_ - holeDepth_;
    for (LairTunnel& t : tunnels_) {
        const float z0 = t.from < 0 ? mouthZ : rooms_[static_cast<size_t>(t.from)].z;
        const float z1 = rooms_[static_cast<size_t>(t.to)].z;
        const size_t last = t.path.size() - 1;
        for (size_t i = 0; i <= last; ++i) {
            // Level across the chambers at its ends, down between them. The first stretch behind the mouth stays level.
            const float x = t.path[i][0];
            const float y = t.path[i][1];
            float k = static_cast<float>(i) / static_cast<float>(last);
            const float inFrom = t.from < 0 ? (i < 2 ? 1.0f : -1.0f) : lairInEllipse(rooms_[static_cast<size_t>(t.from)], x, y);
            const float inTo = lairInEllipse(rooms_[static_cast<size_t>(t.to)], x, y);
            k = inFrom > 0.0f ? 0.0f : inTo > 0.0f ? 1.0f : lairClamp01((k - 0.12f) / 0.76f);
            t.path[i][2] = lairMix(z0, z1, k);
        }
    }
}

// The sampled shape: how far in from the wall, the floor and the ceiling.
void InsectLair::digFields(const LairRules& rules, uint64_t seed) {
    float minX = 1.0e9f, minY = 1.0e9f, maxX = -1.0e9f, maxY = -1.0e9f;
    const auto grow = [&](float x, float y, float r) {
        minX = std::min(minX, x - r);
        minY = std::min(minY, y - r);
        maxX = std::max(maxX, x + r);
        maxY = std::max(maxY, y + r);
    };
    for (const LairRoom& r : rooms_) {
        grow(r.x, r.y, std::max(r.rx, r.ry));
    }
    for (const LairTunnel& t : tunnels_) {
        for (const std::array<float, 4>& p : t.path) {
            grow(p[0], p[1], p[3]);
        }
    }
    constexpr float kMargin = 6.0f;
    bounds_.minX = std::max(0, static_cast<int>(std::floor(minX - kMargin)));
    bounds_.minY = std::max(0, static_cast<int>(std::floor(minY - kMargin)));
    bounds_.sizeX = std::min(width_ - 1, static_cast<int>(std::ceil(maxX + kMargin))) - bounds_.minX;
    bounds_.sizeY = std::min(height_ - 1, static_cast<int>(std::ceil(maxY + kMargin))) - bounds_.minY;
    across_ = static_cast<int>(static_cast<float>(bounds_.sizeX) / kLairSampleM) + 1;
    down_ = static_cast<int>(static_cast<float>(bounds_.sizeY) / kLairSampleM) + 1;
    const size_t count = static_cast<size_t>(across_) * static_cast<size_t>(down_);
    in_.assign(count, -kMargin);
    floor_.assign(count, groundM_ - rules.shallowM);
    high_.assign(count, 3.0f);
    half_.assign(count, 2.0f);
    std::vector<float> weight(count, 0.0f);
    std::vector<float> sumZ(count, 0.0f), sumHigh(count, 0.0f), sumHalf(count, 0.0f);
    const auto lay = [&](float x0, float y0, float x1, float y1, float r, const auto& shape) {
        const int i0 = std::max(0, static_cast<int>((x0 - r - static_cast<float>(bounds_.minX)) / kLairSampleM));
        const int j0 = std::max(0, static_cast<int>((y0 - r - static_cast<float>(bounds_.minY)) / kLairSampleM));
        const int i1 = std::min(across_ - 1, static_cast<int>((x1 + r - static_cast<float>(bounds_.minX)) / kLairSampleM) + 1);
        const int j1 = std::min(down_ - 1, static_cast<int>((y1 + r - static_cast<float>(bounds_.minY)) / kLairSampleM) + 1);
        for (int j = j0; j <= j1; ++j) {
            for (int i = i0; i <= i1; ++i) {
                const float x = static_cast<float>(bounds_.minX) + static_cast<float>(i) * kLairSampleM;
                const float y = static_cast<float>(bounds_.minY) + static_cast<float>(j) * kLairSampleM;
                float in = 0.0f, z = 0.0f, high = 0.0f, half = 0.0f;
                shape(x, y, in, z, high, half);
                const size_t s = static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i);
                in_[s] = std::max(in_[s], in);
                const float reach = in + 3.0f;
                if (reach > 0.0f) {
                    const float w = reach * reach * (in > 0.0f ? 2.0f : 1.0f);
                    weight[s] += w;
                    sumZ[s] += w * z;
                    sumHigh[s] += w * high;
                    sumHalf[s] += w * half;
                }
            }
        }
    };
    // Lumpy walls: the insects follow the soft earth. Chambers more than tunnels, and never enough to shut a tunnel.
    for (const LairRoom& r : rooms_) {
        const float big = std::max(r.rx, r.ry);
        const float rough = std::min(1.7f, std::min(r.rx, r.ry) * 0.2f);
        lay(r.x - big, r.y - big, r.x + big, r.y + big, kMargin, [&](float x, float y, float& in, float& z, float& high, float& half) {
            in = lairInEllipse(r, x, y) + rough * (lairNoise(seed ^ 0xA1ULL, x, y, 6.5f) + 0.4f * lairNoise(seed ^ 0xA2ULL, x, y, 2.6f));
            z = r.z;
            high = r.highM;
            half = std::min(r.rx, r.ry);
        });
    }
    for (const LairTunnel& t : tunnels_) {
        for (size_t i = 0; i + 1 < t.path.size(); ++i) {
            LairTunnel one;
            one.path = {t.path[i], t.path[i + 1]};
            const auto& a = one.path[0];
            const auto& b = one.path[1];
            lay(std::min(a[0], b[0]) - 3.5f, std::min(a[1], b[1]) - 3.5f, std::max(a[0], b[0]) + 3.5f, std::max(a[1], b[1]) + 3.5f, 3.0f,
                [&](float x, float y, float& in, float& z, float& high, float& half) {
                    const LairNear near = lairInTunnel(one, x, y);
                    const bool mouth = t.from < 0 && i < 2;
                    in = near.in + (mouth ? 0.0f : 0.42f * lairNoise(seed ^ 0xA3ULL, x, y, 3.2f) + 0.2f);
                    z = near.z;
                    half = near.half;
                    high = std::max(kLairMouthLow + 0.3f, near.half * 1.35f + 0.5f);
                });
        }
    }
    for (size_t s = 0; s < count; ++s) {
        if (weight[s] > 0.0f) {
            floor_[s] = sumZ[s] / weight[s];
            high_[s] = sumHigh[s] / weight[s];
            half_[s] = sumHalf[s] / weight[s];
        }
    }
    // Floors run into each other: no step between two samples steeper than slopeMost. The mouth's own floor never moves.
    const float mouthZ = groundM_ - holeDepth_;
    const float stepMost = rules.slopeMost * kLairSampleM;
    std::vector<uint8_t> fixed(count, 0);
    for (int j = 0; j < down_; ++j) {
        for (int i = 0; i < across_; ++i) {
            const float x = static_cast<float>(bounds_.minX) + static_cast<float>(i) * kLairSampleM;
            const float y = static_cast<float>(bounds_.minY) + static_cast<float>(j) * kLairSampleM;
            const size_t s = static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i);
            const float past = pastSeam(x, y);
            const float side = std::fabs((x - static_cast<float>(entrance_.x) - 0.5f) * static_cast<float>(mouthY_) -
                                         (y - static_cast<float>(entrance_.y) - 0.5f) * static_cast<float>(mouthX_));
            if (past < 2.6f && past > -8.0f && side < mouthHalf_ + 3.0f) {
                floor_[s] = mouthZ;
                fixed[s] = 1;
            }
        }
    }
    for (int round = 0; round < 900; ++round) {
        float worst = 0.0f;
        for (int pass = 0; pass < 2; ++pass) {
            const int offX = pass == 0 ? 1 : 0;
            const int offY = pass == 0 ? 0 : 1;
            for (int j = 0; j + offY < down_; ++j) {
                for (int i = 0; i + offX < across_; ++i) {
                    const size_t a = static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i);
                    const size_t b = static_cast<size_t>(j + offY) * static_cast<size_t>(across_) + static_cast<size_t>(i + offX);
                    if (in_[a] < -1.5f || in_[b] < -1.5f) {
                        continue;
                    }
                    const float d = floor_[b] - floor_[a];
                    const float over = std::fabs(d) - stepMost;
                    if (over <= 0.0f || (fixed[a] != 0 && fixed[b] != 0)) {
                        continue;
                    }
                    worst = std::max(worst, over);
                    const float move = d > 0.0f ? over : -over;
                    if (fixed[a] != 0) {
                        floor_[b] -= move;
                    } else if (fixed[b] != 0) {
                        floor_[a] += move;
                    } else {
                        floor_[a] += move * 0.5f;
                        floor_[b] -= move * 0.5f;
                    }
                }
            }
        }
        if (worst < 0.01f) {
            break;
        }
    }
    // Trodden earth: small rises and hollows.
    for (int j = 0; j < down_; ++j) {
        for (int i = 0; i < across_; ++i) {
            const size_t s = static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i);
            if (fixed[s] == 0) {
                const float x = static_cast<float>(bounds_.minX) + static_cast<float>(i) * kLairSampleM;
                const float y = static_cast<float>(bounds_.minY) + static_cast<float>(j) * kLairSampleM;
                floor_[s] += 0.16f * lairNoise(seed ^ 0xB1ULL, x, y, 3.0f) + 0.05f * lairNoise(seed ^ 0xB2ULL, x, y, 1.1f);
            }
        }
    }
    // Columns the insects left standing in the big chambers.
    Rng rng(seed ^ 0x434F4C55ULL, 11);
    for (const LairRoom& r : rooms_) {
        const float small = std::min(r.rx, r.ry);
        const int columns = small > 10.0f ? 5 : small > 6.0f ? 1 : 0;
        for (int k = 0; k < columns; ++k) {
            for (int tries = 0; tries < 30; ++tries) {
                const std::array<float, 2> way = lairDirection(rng);
                const float out = columns > 1 ? rng.range(0.66f, 0.76f) : rng.range(0.3f, 0.66f);  // the queen needs the middle of her hall
                const float along = way[0] * out * r.rx;
                const float across = way[1] * out * r.ry;
                const float x = r.x + r.ux * along - r.uy * across;
                const float y = r.y + r.uy * along + r.ux * across;
                const float thick = rng.range(0.7f, 1.15f);
                bool apart = in(x, y) > thick + 2.4f;
                for (const LairProp& p : props_) {
                    apart = apart && (p.kind != LairPropKind::Column || lairDist(p.x, p.y, x, y) > 5.0f);
                }
                for (const LairTunnel& t : tunnels_) {
                    apart = apart && (columns > 1 || lairInTunnel(t, x, y).in < -thick - 0.4f);
                }
                if (!apart) {
                    continue;
                }
                props_.push_back(LairProp{LairPropKind::Column, r.id, x, y, 0.0f, 0.0f, 0.0f, 0.0f, thick, rng.next()});
                const int reach = static_cast<int>((thick + 6.0f) / kLairSampleM);
                const int ci = static_cast<int>((x - static_cast<float>(bounds_.minX)) / kLairSampleM);
                const int cj = static_cast<int>((y - static_cast<float>(bounds_.minY)) / kLairSampleM);
                for (int j = std::max(0, cj - reach); j <= std::min(down_ - 1, cj + reach); ++j) {
                    for (int i = std::max(0, ci - reach); i <= std::min(across_ - 1, ci + reach); ++i) {
                        const float sx = static_cast<float>(bounds_.minX) + static_cast<float>(i) * kLairSampleM;
                        const float sy = static_cast<float>(bounds_.minY) + static_cast<float>(j) * kLairSampleM;
                        float& at = in_[static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i)];
                        at = std::min(at, lairDist(sx, sy, x, y) - thick * (1.0f + 0.18f * lairNoise(seed ^ 0xC1ULL, sx, sy, 0.9f)));
                    }
                }
                break;
            }
        }
    }
    cell_.assign(static_cast<size_t>(bounds_.sizeX) * static_cast<size_t>(bounds_.sizeY), 0);
    for (int y = 0; y < bounds_.sizeY; ++y) {
        for (int x = 0; x < bounds_.sizeX; ++x) {
            const int cx = bounds_.minX + x;
            const int cy = bounds_.minY + y;
            bool stand = in(static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f) > kLairStandM;
            const float past = pastSeam(static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f);
            if (past < static_cast<float>(kLairStub)) {
                stand = stand && past > -1.0f - 0.01f;  // the hole itself belongs to the ground
                if (past < 1.0f) {
                    stand = onSeam(cx, cy);
                }
            }
            cell_[static_cast<size_t>(y) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x)] = stand ? 1 : 0;
        }
    }
}

// Fills in what can't be walked to from the mouth. False if a chamber is among it.
bool InsectLair::closeStray() {
    std::vector<uint8_t> seen(cell_.size(), 0);
    std::vector<std::pair<int, int>> open;
    for (const CellPos& c : seam_) {
        if (floorCell(c.x, c.y)) {
            seen[static_cast<size_t>(c.y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(c.x - bounds_.minX)] = 1;
            open.emplace_back(c.x, c.y);
        }
    }
    static constexpr int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (size_t head = 0; head < open.size(); ++head) {
        const std::pair<int, int> at = open[head];
        for (const auto& s : kStep) {
            const int x = at.first + s[0];
            const int y = at.second + s[1];
            if (!floorCell(x, y)) {
                continue;
            }
            uint8_t& mark = seen[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)];
            if (mark == 0) {
                mark = 1;
                open.emplace_back(x, y);
            }
        }
    }
    for (size_t i = 0; i < cell_.size(); ++i) {
        cell_[i] = cell_[i] != 0 && seen[i] != 0 ? 1 : 0;
    }
    for (const LairRoom& r : rooms_) {
        int reached = 0;
        const int reach = static_cast<int>(std::ceil(std::max(r.rx, r.ry)));
        for (int y = static_cast<int>(r.y) - reach; y <= static_cast<int>(r.y) + reach; ++y) {
            for (int x = static_cast<int>(r.x) - reach; x <= static_cast<int>(r.x) + reach; ++x) {
                reached += floorCell(x, y) && lairInEllipse(r, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > 0.0f ? 1 : 0;
            }
        }
        if (static_cast<float>(reached) < 0.35f * 3.14159f * r.rx * r.ry) {
            return false;
        }
    }
    return !seam_.empty();
}

// What stands in it. Every place is worked out from the finished shape, so nothing hangs in the air or stands in a wall.
void InsectLair::dress(const LairRules& rules, uint64_t seed) {
    Rng rng(seed ^ 0x44524553ULL, 13);
    for (LairProp& p : props_) {
        p.z = floorAt(p.x, p.y);  // the columns
    }
    const auto wayOut = [&](float x, float y) {  // away from the nearest wall
        const float gx = in(x + 0.5f, y) - in(x - 0.5f, y);
        const float gy = in(x, y + 0.5f) - in(x, y - 0.5f);
        const float len = std::sqrt(gx * gx + gy * gy);
        return len < 1.0e-4f ? std::array<float, 2>{1.0f, 0.0f} : std::array<float, 2>{gx / len, gy / len};
    };
    const auto clearOf = [&](float x, float y, float r) {
        for (const LairProp& p : props_) {
            const bool stands = p.kind != LairPropKind::Strand && p.kind != LairPropKind::Root;
            const float own = p.kind == LairPropKind::Mound ? 1.1f : p.kind == LairPropKind::Column ? p.scale : p.kind == LairPropKind::Glow ? 0.2f : 0.55f * p.scale;
            if (stands && lairDist(p.x, p.y, x, y) < r + own) {
                return false;
            }
        }
        return true;
    };
    const auto put = [&](LairPropKind kind, int room, float x, float y, float scale, bool leans) {
        const std::array<float, 2> n = leans ? wayOut(x, y) : std::array<float, 2>{0.0f, 0.0f};
        props_.push_back(LairProp{kind, room, x, y, floorAt(x, y), n[0], n[1], rng.range(0.0f, 360.0f), scale, rng.next()});
    };
    // A place in a chamber `from` to `to` metres in from the wall, `r` clear of the rest; never in a tunnel's way.
    const auto place = [&](const LairRoom& r, float from, float to, float clear, bool keepWay, float& x, float& y) {
        for (int tries = 0; tries < 60; ++tries) {
            const float along = rng.range(-1.0f, 1.0f) * (r.rx + 1.0f);
            const float across = rng.range(-1.0f, 1.0f) * (r.ry + 1.0f);
            x = r.x + r.ux * along - r.uy * across;
            y = r.y + r.uy * along + r.ux * across;
            if (r.kind == LairRoomKind::Queen && lairDist(x, y, r.x, r.y) < rules.queenBodyM + 0.4f) {
                continue;  // she lies there, and turns there
            }
            const float deep = in(x, y);
            if (deep < from || deep > to || !floorCell(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))) || !clearOf(x, y, clear)) {
                continue;
            }
            if (keepWay) {
                bool inWay = false;
                for (const LairTunnel& t : tunnels_) {
                    inWay = inWay || lairInTunnel(t, x, y).in > t.path.front()[3] - 1.3f - clear;
                }
                if (inWay) {
                    continue;
                }
            }
            return true;
        }
        return false;
    };
    const auto area = [](const LairRoom& r) { return 3.14159f * r.rx * r.ry * 0.01f; };
    for (const LairRoom& r : rooms_) {
        const int mounds = r.kind == LairRoomKind::Queen ? rules.queenMounds
                           : r.kind == LairRoomKind::Brood ? rules.broodMounds
                           : r.kind == LairRoomKind::Den ? rules.denMounds
                           : r.kind == LairRoomKind::Gate ? rules.gateMounds
                           : r.kind == LairRoomKind::Larder ? rules.larderMounds
                                                            : 0;
        float x = 0.0f;
        float y = 0.0f;
        for (int k = 0; k < mounds; ++k) {
            if (place(r, 1.3f, 4.5f, 2.2f, true, x, y)) {
                // A mound is a building: it stands in the middle of its cell.
                put(LairPropKind::Mound, r.id, std::floor(x) + 0.5f, std::floor(y) + 0.5f, 1.0f, false);
            }
        }
        struct Lay {
            LairPropKind kind;
            float per100;
            float from, to, clear, scaleMin, scaleMax;
            bool leans;
        };
        const bool eggs = r.kind == LairRoomKind::Brood || r.kind == LairRoomKind::Nursery;
        const float egg = rules.eggsPer100M2 * (r.kind == LairRoomKind::Nursery ? 1.7f : eggs ? 1.0f : r.kind == LairRoomKind::Queen ? 0.55f : r.kind == LairRoomKind::Pocket ? 0.5f : 0.0f);
        const float larder = r.kind == LairRoomKind::Larder ? 1.0f : 0.0f;
        const float midden = r.kind == LairRoomKind::Midden ? 1.0f : 0.0f;
        const Lay lays[] = {
            {LairPropKind::Comb, r.kind == LairRoomKind::Pocket || midden > 0.0f ? 1.2f : 5.0f + 2.5f * larder, 0.3f, 0.9f, 0.9f, 0.8f, 1.3f, true},
            {LairPropKind::Eggs, egg, 0.6f, 3.2f, 0.75f, 0.7f, 1.3f, false},
            {LairPropKind::Cocoon, 0.5f + 7.0f * larder, 0.42f, 0.62f, 0.8f, 0.85f, 1.2f, true},
            {LairPropKind::Bones, 0.6f + 9.0f * midden + 1.5f * larder, 0.6f, 5.0f, 0.6f, 0.7f, 1.3f, false},
            {LairPropKind::Husks, rules.huskPer100M2 * (1.0f + 2.0f * midden), 0.5f, 6.0f, 0.5f, 0.7f, 1.3f, false},
            {LairPropKind::Resin, 4.0f, 0.3f, 0.8f, 0.8f, 0.8f, 1.4f, true},
            {LairPropKind::Glow, rules.glowPer100M2, 0.3f, 1.2f, 0.35f, 0.8f, 1.3f, true},
            {LairPropKind::Strand, rules.strandPer100M2, 1.0f, 9.0f, 0.0f, 0.7f, 1.4f, false},
        };
        for (const Lay& lay : lays) {
            const float want = lay.per100 * area(r);
            int count = static_cast<int>(want);
            count += rng.unit() < want - static_cast<float>(count) ? 1 : 0;
            if (lay.kind == LairPropKind::Glow) {
                count = std::max(1, count);  // no chamber without a light
            }
            for (int k = 0; k < count; ++k) {
                const bool stands = lay.kind == LairPropKind::Eggs || lay.kind == LairPropKind::Cocoon || lay.kind == LairPropKind::Comb || lay.kind == LairPropKind::Resin;
                if (place(r, lay.from, lay.to, lay.clear, stands, x, y)) {
                    put(lay.kind, r.id, x, y, rng.range(lay.scaleMin, lay.scaleMax), lay.leans);
                }
            }
        }
        const int loot = r.kind == LairRoomKind::Midden ? 3 : r.kind == LairRoomKind::Larder ? 1 : r.kind == LairRoomKind::Queen ? 2 : 0;
        for (int k = 0; k < loot; ++k) {
            if (place(r, 0.9f, 5.0f, 0.5f, false, x, y)) {
                put(LairPropKind::Loot, r.id, std::floor(x) + 0.5f, std::floor(y) + 0.5f, 1.0f, false);
            }
        }
    }
    // The tunnels: a rib of resin every few metres on both sides, a glow now and then, roots where it is shallow.
    for (const LairTunnel& t : tunnels_) {
        float since = rng.range(0.0f, rules.ribEveryM);
        float dark = rng.range(2.0f, 7.0f);
        for (size_t i = 1; i + 1 < t.path.size(); ++i) {
            const std::array<float, 4>& p = t.path[i];
            const float step = lairDist(p[0], p[1], t.path[i - 1][0], t.path[i - 1][1]);
            since += step;
            dark -= step;
            bool room = false;
            for (const LairRoom& r : rooms_) {
                room = room || lairInEllipse(r, p[0], p[1]) > -0.8f;
            }
            if (room || pastSeam(p[0], p[1]) < 2.0f) {
                continue;
            }
            const float vx = (t.path[i + 1][0] - t.path[i - 1][0]);
            const float vy = (t.path[i + 1][1] - t.path[i - 1][1]);
            const float len = std::max(1.0e-4f, std::sqrt(vx * vx + vy * vy));
            const auto toWall = [&](float side, float keep, float& x, float& y) {
                for (float out = 0.4f; out < 6.0f; out += 0.1f) {
                    x = p[0] - vy / len * side * out;
                    y = p[1] + vx / len * side * out;
                    if (in(x, y) < keep) {
                        return in(x, y) > 0.05f;
                    }
                }
                return false;
            };
            float x = 0.0f;
            float y = 0.0f;
            if (since >= rules.ribEveryM) {
                since = 0.0f;
                const float scale = rng.range(0.85f, 1.25f);
                for (const float side : {-1.0f, 1.0f}) {
                    if (toWall(side, 0.32f, x, y)) {
                        put(LairPropKind::Resin, -1, x, y, scale, true);
                    }
                }
            }
            if (dark <= 0.0f) {
                dark = rng.range(8.0f, 14.0f);
                if (toWall(rng.unit() < 0.5f ? -1.0f : 1.0f, 0.4f, x, y)) {
                    put(LairPropKind::Glow, -1, x, y, rng.range(0.6f, 1.0f), true);
                }
            }
            if (groundM_ - p[2] < rules.shallowM + 4.0f && rng.unit() < 0.45f) {
                put(LairPropKind::Root, -1, p[0] + rng.range(-1.0f, 1.0f), p[1] + rng.range(-1.0f, 1.0f), rng.range(0.7f, 1.3f), false);
            }
        }
    }
}

// What stands fills its cells, so nobody walks through an egg. Whatever would shut a way off is left out of the lair.
void InsectLair::fillSolids() {
    solids_.clear();
    const auto slot = [this](int x, int y) {
        return static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX);
    };
    std::vector<uint8_t> filled(cell_.size(), 0);
    const auto isOpen = [&](int x, int y) { return floorCell(x, y) && filled[slot(x, y)] == 0; };
    // The open cells round a block of cells hang together without it: then nothing behind it is cut off.
    const auto ringHolds = [&](const std::vector<CellPos>& cells) {
        int x0 = cells.front().x, x1 = x0, y0 = cells.front().y, y1 = y0;
        for (const CellPos& c : cells) {
            x0 = std::min(x0, c.x - 2);
            x1 = std::max(x1, c.x + 2);
            y0 = std::min(y0, c.y - 2);
            y1 = std::max(y1, c.y + 2);
        }
        std::vector<CellPos> open;
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (isOpen(x, y)) {
                    open.push_back(CellPos{x, y, 0});
                }
            }
        }
        if (open.empty()) {
            return false;
        }
        std::vector<CellPos> reached{open.front()};
        for (size_t head = 0; head < reached.size(); ++head) {
            const CellPos at = reached[head];
            for (const CellPos& c : open) {
                if (std::abs(c.x - at.x) + std::abs(c.y - at.y) == 1 && std::find(reached.begin(), reached.end(), c) == reached.end()) {
                    reached.push_back(c);
                }
            }
        }
        return reached.size() == open.size();
    };
    std::erase_if(props_, [&](LairProp& p) {
        // Its half width as Unreal draws it (docs/design/insect-lair.md "What stands in it") and its height in decimetres.
        float half = 0.0f;
        uint8_t tall = 0;
        switch (p.kind) {
            case LairPropKind::Eggs: half = 0.55f * p.scale; tall = 7; break;
            case LairPropKind::Cocoon: half = 0.45f * p.scale; tall = 14; break;
            case LairPropKind::Comb: half = 0.5f * p.scale; tall = 14; break;
            case LairPropKind::Resin: half = 0.4f * p.scale; tall = 20; break;
            case LairPropKind::Mound: half = 0.5f; break;  // a building: it blocks its cell itself
            default: return false;
        }
        std::vector<CellPos> cells;
        for (int y = static_cast<int>(std::floor(p.y - half)); y <= static_cast<int>(std::floor(p.y + half)); ++y) {
            for (int x = static_cast<int>(std::floor(p.x - half)); x <= static_cast<int>(std::floor(p.x + half)); ++x) {
                const float gx = std::max({static_cast<float>(x) - p.x, 0.0f, p.x - static_cast<float>(x + 1)});
                const float gy = std::max({static_cast<float>(y) - p.y, 0.0f, p.y - static_cast<float>(y + 1)});
                if (isOpen(x, y) && std::sqrt(gx * gx + gy * gy) < half - 0.12f) {
                    if (pastSeam(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) < 2.5f) {
                        return true;  // not in the mouth
                    }
                    cells.push_back(CellPos{x, y, 0});
                }
            }
        }
        if (cells.empty()) {
            return false;
        }
        for (const CellPos& c : cells) {
            filled[slot(c.x, c.y)] = 1;
        }
        if (!ringHolds(cells)) {
            for (const CellPos& c : cells) {
                filled[slot(c.x, c.y)] = 0;
            }
            return true;
        }
        if (tall > 0) {
            p.firstSolid = static_cast<int>(solids_.size());
            p.solidCount = static_cast<int>(cells.size());
            for (const CellPos& c : cells) {
                solids_.emplace_back(c, tall);
            }
        }
        return false;
    });
    // Nothing the dead carried lies inside an egg.
    std::erase_if(props_, [&](const LairProp& p) {
        return p.kind == LairPropKind::Loot && !isOpen(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)));
    });
}

// The floor's height deep in the earth, where nothing was dug yet: an even slope from one chamber's floor to the next, so whoever
// digs there has ground to stand on.
void InsectLair::easeEarth() {
    const auto slot = [this](int i, int j) { return static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i); };
    std::vector<uint8_t> known(floor_.size(), 0);
    std::vector<std::pair<int, int>> open;
    for (int j = 0; j < down_; ++j) {
        for (int i = 0; i < across_; ++i) {
            if (in_[slot(i, j)] > -1.5f) {
                known[slot(i, j)] = 1;
                open.emplace_back(i, j);
            }
        }
    }
    static constexpr int kStep[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    std::vector<std::pair<int, int>> earth;
    for (size_t head = 0; head < open.size(); ++head) {
        const std::pair<int, int> at = open[head];
        for (const auto& s : kStep) {
            const int i = at.first + s[0];
            const int j = at.second + s[1];
            if (i >= 0 && j >= 0 && i < across_ && j < down_ && known[slot(i, j)] == 0) {
                known[slot(i, j)] = 1;
                floor_[slot(i, j)] = floor_[slot(at.first, at.second)];
                open.emplace_back(i, j);
                earth.emplace_back(i, j);
            }
        }
    }
    for (int round = 0; round < 60; ++round) {
        for (const auto& [i, j] : earth) {
            float sum = 0.0f;
            float many = 0.0f;
            for (const auto& s : kStep) {
                if (i + s[0] >= 0 && j + s[1] >= 0 && i + s[0] < across_ && j + s[1] < down_) {
                    sum += floor_[slot(i + s[0], j + s[1])];
                    many += 1.0f;
                }
            }
            floor_[slot(i, j)] = sum / many;
        }
    }
}

bool InsectLair::canDig(int x, int y) const {
    constexpr int kEdge = 3;
    if (x < bounds_.minX + kEdge || y < bounds_.minY + kEdge || x >= bounds_.minX + bounds_.sizeX - kEdge || y >= bounds_.minY + bounds_.sizeY - kEdge) {
        return false;
    }
    const float away = lairDist(static_cast<float>(x), static_cast<float>(y), static_cast<float>(entrance_.x), static_cast<float>(entrance_.y));
    return away > holeRadius_ + 3.0f && pastSeam(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > static_cast<float>(kLairStub);
}

bool InsectLair::dug(int x, int y) const {
    return floorCell(x, y) && cell_[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)] == 2;
}

void InsectLair::dig(int x, int y) {
    if (rooms_.empty() || !canDig(x, y) || floorCell(x, y)) {
        return;
    }
    cell_[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)] = 2;
    // A rough-edged hole a little wider than its cell. The deepest of all holes counts, so the order they were dug in doesn't.
    constexpr float kIn = 0.62f;
    const float cx = static_cast<float>(x) + 0.5f;
    const float cy = static_cast<float>(y) + 0.5f;
    const int ci = static_cast<int>((cx - static_cast<float>(bounds_.minX)) / kLairSampleM);
    const int cj = static_cast<int>((cy - static_cast<float>(bounds_.minY)) / kLairSampleM);
    for (int j = std::max(0, cj - 5); j <= std::min(down_ - 1, cj + 5); ++j) {
        for (int i = std::max(0, ci - 5); i <= std::min(across_ - 1, ci + 5); ++i) {
            const float sx = static_cast<float>(bounds_.minX) + static_cast<float>(i) * kLairSampleM;
            const float sy = static_cast<float>(bounds_.minY) + static_cast<float>(j) * kLairSampleM;
            const float ox = std::max(0.0f, std::fabs(sx - cx) - 0.5f);
            const float oy = std::max(0.0f, std::fabs(sy - cy) - 0.5f);
            const float out = std::sqrt(ox * ox + oy * oy);
            const float hole = kIn - out - (out > 0.0f ? 0.12f + 0.12f * lairNoise(seed_ ^ 0xE1ULL, sx, sy, 0.8f) : 0.0f);
            const size_t s = static_cast<size_t>(j) * static_cast<size_t>(across_) + static_cast<size_t>(i);
            if (hole > in_[s]) {
                if (in_[s] <= 0.0f) {  // earth till now: a low rough gallery, not a hall
                    high_[s] = std::min(high_[s], 2.75f);
                    half_[s] = std::min(half_[s], 0.8f);
                }
                in_[s] = hole;
            }
        }
    }
    touch(x, y);
}

// How far in from the wall the place is that a prop leans on: earth, until it is dug.
float InsectLair::behind(const LairProp& p) const {
    const float back = p.deep + 0.45f;
    return in(p.x - p.nx * back, p.y - p.ny * back);
}

bool InsectLair::wallGone(size_t prop) const {
    return prop < props_.size() && props_[prop].held && behind(props_[prop]) > 0.12f;
}

void InsectLair::breakProp(size_t prop) {
    if (prop < props_.size() && !props_[prop].gone) {
        props_[prop].gone = true;
        ++propsVersion_;
    }
}

void InsectLair::touch(int x, int y) {
    // A block draws a little over its edge, and what it draws looks a few cells round: 3 m.
    constexpr int kReach = 3;
    const int across = bounds_.sizeX / kLairBlock + 1;
    for (int j = std::max(0, y - kReach - bounds_.minY) / kLairBlock; j <= std::min(bounds_.sizeY, y + kReach - bounds_.minY) / kLairBlock; ++j) {
        for (int i = std::max(0, x - kReach - bounds_.minX) / kLairBlock; i <= std::min(bounds_.sizeX, x + kReach - bounds_.minX) / kLairBlock; ++i) {
            ++blocks_[static_cast<size_t>(j) * static_cast<size_t>(across) + static_cast<size_t>(i)];
        }
    }
}

uint32_t InsectLair::blockVersion(const CellRect& block) const {
    const int across = bounds_.sizeX / kLairBlock + 1;
    const size_t at = static_cast<size_t>((block.minY - bounds_.minY) / kLairBlock) * static_cast<size_t>(across) + static_cast<size_t>((block.minX - bounds_.minX) / kLairBlock);
    return at < blocks_.size() ? blocks_[at] : 0u;
}

void InsectLair::setCut(int x, int y, uint8_t cut) {
    if (rooms_.empty() || x < bounds_.minX || y < bounds_.minY || x >= bounds_.minX + bounds_.sizeX || y >= bounds_.minY + bounds_.sizeY) {
        return;
    }
    if (cut_.empty()) {
        cut_.assign(cell_.size(), 0);
    }
    uint8_t& slot = cut_[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)];
    // Drawn in four steps, so that a burst of shots doesn't draw it anew for every bullet.
    const bool seen = slot / 64 != cut / 64;
    slot = cut;
    if (seen) {
        touch(x, y);
    }
}

uint8_t InsectLair::cutOf(int x, int y) const {
    if (cut_.empty() || x < bounds_.minX || y < bounds_.minY || x >= bounds_.minX + bounds_.sizeX || y >= bounds_.minY + bounds_.sizeY) {
        return 0;
    }
    return cut_[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)];
}

float InsectLair::cutAt(float x, float y) const {
    if (cut_.empty()) {
        return 0.0f;
    }
    const float gx = x - 0.5f;
    const float gy = y - 0.5f;
    const int i = static_cast<int>(std::floor(gx));
    const int j = static_cast<int>(std::floor(gy));
    const float tx = gx - static_cast<float>(i);
    const float ty = gy - static_cast<float>(j);
    const auto at = [this](int a, int b) { return static_cast<float>(cutOf(a, b) / 64 * 64) / 192.0f; };
    return lairMix(lairMix(at(i, j), at(i + 1, j), tx), lairMix(at(i, j + 1), at(i + 1, j + 1), tx), ty);
}

int InsectLair::roomAt(float x, float y) const {
    for (const LairRoom& r : rooms_) {
        if (lairInEllipse(r, x, y) > 0.0f) {
            return r.id;
        }
    }
    return -1;
}

float InsectLair::craterGround(int x, int y, float ground) const {
    if (rooms_.empty()) {
        return ground;
    }
    // Corners: the hole's middle is the middle of its cell.
    const float dx = static_cast<float>(x) - static_cast<float>(entrance_.x) - 0.5f;
    const float dy = static_cast<float>(y) - static_cast<float>(entrance_.y) - 0.5f;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d >= rimOut_ + 1.0f) {
        return ground;
    }
    const float bottom = groundM_ - holeDepth_;
    // The slot to the mouth: level with the hole's floor.
    const float along = dx * static_cast<float>(mouthX_) + dy * static_cast<float>(mouthY_);
    const float side = std::fabs(dx * static_cast<float>(mouthY_) - dy * static_cast<float>(mouthX_));
    const float seamEnd = std::floor(holeFloor_) + static_cast<float>(kLairSeamFrom + kLairSeamRows) - 0.5f;
    if (along > 0.0f && along <= seamEnd + 0.01f && side <= std::floor(mouthHalf_) + 0.51f) {
        return bottom;
    }
    const float wob = 1.0f + 0.12f * lairNoise(seed_ ^ 0xD1ULL, static_cast<float>(x), static_cast<float>(y), 5.0f);
    const float r = d * wob;
    const float lumps = 0.25f * lairNoise(seed_ ^ 0xD2ULL, static_cast<float>(x), static_cast<float>(y), 2.2f);
    if (r <= holeFloor_) {
        return bottom;
    }
    const float rim = ground + rimM_ * (1.0f + 0.35f * lairNoise(seed_ ^ 0xD3ULL, static_cast<float>(x), static_cast<float>(y), 7.0f));
    if (r <= holeRadius_) {
        return lairMix(bottom, rim, lairSmooth((r - holeFloor_) / (holeRadius_ - holeFloor_))) + lumps * lairClamp01((r - holeFloor_) * 0.5f);
    }
    const float out = lairClamp01((r - holeRadius_) / std::max(0.1f, rimOut_ - holeRadius_));
    return lairMix(rim, ground, lairSmooth(out)) + lumps * (1.0f - out);
}

bool InsectLair::mouthRock(int x, int y) const {
    if (rooms_.empty() || onSeam(x, y)) {
        return false;
    }
    const int dx = x - entrance_.x;
    const int dy = y - entrance_.y;
    const int along = dx * mouthX_ + dy * mouthY_;
    const int side = std::abs(dx * mouthY_ - dy * mouthX_);
    const int half = static_cast<int>(std::floor(mouthHalf_));
    const int seamAt = static_cast<int>(holeFloor_) + kLairSeamFrom;
    const int seamEnd = seamAt + kLairSeamRows - 1;
    if (along > seamEnd) {
        return along <= seamEnd + 2 && side <= half + 1;  // over and behind the mouth
    }
    return side == half + 1 && along >= seamAt - 1;
}

bool InsectLair::clearsGround(float x, float y) const {
    return !rooms_.empty() && lairDist(x, y, static_cast<float>(entrance_.x) + 0.5f, static_cast<float>(entrance_.y) + 0.5f) < rimOut_ + 1.0f;
}

bool InsectLair::onSeam(int x, int y) const {
    const int dx = x - entrance_.x;
    const int dy = y - entrance_.y;
    const int along = dx * mouthX_ + dy * mouthY_ - static_cast<int>(holeFloor_) - kLairSeamFrom;
    return along >= 0 && along < kLairSeamRows && std::abs(dx * mouthY_ - dy * mouthX_) <= static_cast<int>(std::floor(mouthHalf_));
}

float InsectLair::pastSeam(float x, float y) const {
    // Between the seam's rows, seen from the middle of the hole's cell.
    const float at = static_cast<float>(static_cast<int>(holeFloor_) + kLairSeamFrom) - 0.5f + static_cast<float>(kLairSeamRows) * 0.5f;
    return (x - static_cast<float>(entrance_.x) - 0.5f) * static_cast<float>(mouthX_) + (y - static_cast<float>(entrance_.y) - 0.5f) * static_cast<float>(mouthY_) - at;
}

float InsectLair::sample(const std::vector<float>& field, float x, float y, float outside) const {
    const float gx = (x - static_cast<float>(bounds_.minX)) / kLairSampleM;
    const float gy = (y - static_cast<float>(bounds_.minY)) / kLairSampleM;
    if (field.empty() || !(gx >= 0.0f) || !(gy >= 0.0f) || gx >= static_cast<float>(across_ - 1) || gy >= static_cast<float>(down_ - 1)) {
        return outside;
    }
    const int i = static_cast<int>(gx);
    const int j = static_cast<int>(gy);
    const float tx = gx - static_cast<float>(i);
    const float ty = gy - static_cast<float>(j);
    const auto at = [&](int a, int b) { return field[static_cast<size_t>(b) * static_cast<size_t>(across_) + static_cast<size_t>(a)]; };
    return lairMix(lairMix(at(i, j), at(i + 1, j), tx), lairMix(at(i, j + 1), at(i + 1, j + 1), tx), ty);
}

float InsectLair::ceilingAt(float x, float y) const {
    const float floor = floorAt(x, y);
    const float deep = in(x, y);
    if (deep <= 0.0f) {
        return floor;
    }
    // Walls that rise steeply and arch over: high at once, highest in the middle.
    const float t = 1.0f - lairClamp01(deep / std::max(0.5f, sample(half_, x, y, 2.0f)));
    const float t2 = t * t;
    return floor + sample(high_, x, y, 3.0f) * std::sqrt(std::max(0.0f, 1.0f - t2 * t2 * 0.98f)) * lairClamp01(0.35f + deep * 1.3f);
}

bool InsectLair::floorCell(int x, int y) const {
    if (x < bounds_.minX || y < bounds_.minY || x >= bounds_.minX + bounds_.sizeX || y >= bounds_.minY + bounds_.sizeY || cell_.empty()) {
        return false;
    }
    return cell_[static_cast<size_t>(y - bounds_.minY) * static_cast<size_t>(bounds_.sizeX) + static_cast<size_t>(x - bounds_.minX)] != 0;
}

uint64_t InsectLair::contentHash() const {
    uint64_t h = splitMix64(static_cast<uint64_t>(rooms_.size()));
    const auto mix = [&](int64_t v) { h = splitMix64(h ^ static_cast<uint64_t>(v)); };
    mix(entrance_.x);
    mix(entrance_.y);
    mix(mouthX_ * 2 + mouthY_);
    for (size_t i = 0; i < cell_.size(); ++i) {
        if (cell_[i] != 0) {
            mix(static_cast<int64_t>(i));
        }
    }
    return h;
}

}  // namespace colony
