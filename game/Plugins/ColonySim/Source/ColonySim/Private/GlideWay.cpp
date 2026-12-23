// Down from high places by one's own glider (docs/design/gliders.md section 4).
#include "ColonySim/GlideWay.h"

#include "ColonySim/Glide.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

constexpr int kGlideWayR = 30;           // cells an edge is looked for around it
constexpr int kGlideWayTopR = 70;        // and up on a floating top, that can be wide
constexpr float kGlideWayStep = 1.3f;    // a rise or drop between two cells that nobody walks
constexpr int kGlideWayLooks = 60;       // whole glides looked along at most
constexpr float kGlideWayLeastM = 7.0f;  // not worth unpacking it for less height
constexpr float kGlideWayRough = 1.25f;  // a walk is this much longer than the straight line
constexpr float kGlideWayFuss = 2.5f;    // seconds for the leap, the opening and the landing

float glideWayCentre(int c) { return static_cast<float>(c) + 0.5f; }

}  // namespace

bool GlideWay::has(Entity pawn) { return glide_.gliderOf(pawn) != kNoEntity; }

bool GlideWay::reaches(Entity pawn, CellPos from, CellPos to) {
    // Down only, onto real ground; how near to it hardly matters, for the rest is walked.
    return map_.inBounds(from) && map_.inBounds(to) && to.level == 0 && from.level == Map::kSkyLevel && glide_.ratioOf(glide_.gliderOf(pawn)) > 0.0f &&
           map_.groundHeight(from) - map_.groundHeight(to) > kGlideWayLeastM;
}

bool GlideWay::busy(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return glide_.of(pawn) != nullptr && reg.valid(pawn);
}

bool GlideWay::travel(Entity pawn) {
    // Its landing roll, or a tumble if the cloth gave way, is seen out before it walks on.
    return things_.registry().any_of<Gliding, Traverse, Thrown>(pawn);
}

bool GlideWay::drops(float x, float y, float z, float ux, float uy) const {
    const auto under = [&](float far) { return z - glide_.solidUnder(x + ux * far, y + uy * far, z + 1.0f); };
    return under(1.6f) > 0.1f && under(3.4f) > 2.5f && under(5.5f) > 4.0f;
}

bool GlideWay::plan(CellPos from, CellPos to, float ratio, float sink, float mps, float saveUnder, Launch& out) const {
    Regions& regions = map_.regions();
    const float counted = ratio * glide_.rules().tripSpare;
    const float goalX = glideWayCentre(to.x);
    const float goalY = glideWayCentre(to.y);
    const float goalZ = map_.groundHeight(to);
    const bool far = from.level != 0;  // off a floating top: anywhere on the ground will do
    const int reach = far ? kGlideWayTopR : kGlideWayR;
    const int side = 2 * reach + 1;
    std::vector<int16_t> steps(static_cast<size_t>(side * side), int16_t{-1});
    const auto slot = [&](CellPos c) { return static_cast<size_t>((c.y - from.y + reach) * side + (c.x - from.x + reach)); };
    std::vector<CellPos> open{from};
    steps[slot(from)] = 0;
    float best = saveUnder;
    bool found = false;
    int looks = 0;
    static constexpr float kTurns[] = {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.8f, -1.8f, 3.1f};
    for (size_t head = 0; head < open.size() && looks < kGlideWayLooks; ++head) {
        const CellPos c = open[head];
        const float walkM = static_cast<float>(steps[slot(c)]);
        const float x = glideWayCentre(c.x);
        const float y = glideWayCentre(c.y);
        const float z = map_.groundHeight(c);
        const float h = z - goalZ;
        if (walkM / mps + h / sink * 0.4f >= best) {
            break;  // whatever is further off takes longer still
        }
        if (h > kGlideWayLeastM && map_.obstacleDm(c) == 0 && (far || map_.openToSky(x, y))) {
            const float d = std::hypot(goalX - x, goalY - y);
            const float bearing = d > 0.5f ? std::atan2(goalY - y, goalX - x) : 0.0f;
            const float can = std::min(counted * h, glide_.rules().tripM);
            for (int k = 0; k < (far ? 8 : 5) && looks < kGlideWayLooks; ++k) {
                const float a = bearing + kTurns[k];
                const float ux = std::cos(a);
                const float uy = std::sin(a);
                if (!drops(x, y, z, ux, uy)) {
                    continue;
                }
                // Straight to it when it carries that far, else as far that way as it does, or half as far when that is no good.
                for (const float share : {1.0f, 0.55f}) {
                    const bool whole = k == 0 && d <= can;
                    const float m = whole ? d : share * std::min(can, std::max(18.0f, d));
                    const float lx = x + ux * m;
                    const float ly = y + uy * m;
                    const CellPos land{static_cast<int>(std::floor(lx)), static_cast<int>(std::floor(ly)), 0};
                    if (map_.inBounds(land) && map_.walkable(land) && map_.waterDepthAt(lx, ly) < 0.8f && map_.openToSky(lx, ly)) {
                        const float lost = z - map_.heightAt(lx, ly);
                        const float rest = whole ? 0.0f : kGlideWayRough * std::hypot(goalX - lx, goalY - ly);
                        const float seconds = walkM / mps + std::max(lost / sink, m / std::max(0.5f, ratio * sink)) + rest / mps + kGlideWayFuss;
                        if (lost > kGlideWayLeastM && seconds < best && m < counted * lost + 0.5f) {
                            ++looks;
                            if (glide_.clearTo(x, y, z, lx, ly, map_.heightAt(lx, ly), counted) && regions.canWalk(land, to) && regions.canWalk(from, c)) {
                                best = seconds;
                                out = Launch{c, ux, uy, lx, ly, walkM, m, rest};
                                found = true;
                            }
                        }
                    }
                    if (whole) {
                        break;
                    }
                }
            }
        }
        const CellPos around[4] = {{c.x + 1, c.y, c.level}, {c.x - 1, c.y, c.level}, {c.x, c.y + 1, c.level}, {c.x, c.y - 1, c.level}};
        for (const CellPos& n : around) {
            if (std::abs(n.x - from.x) > reach || std::abs(n.y - from.y) > reach || steps[slot(n)] >= 0 || !map_.walkable(n) ||
                std::fabs(map_.groundHeight(n) - z) > kGlideWayStep) {
                continue;
            }
            steps[slot(n)] = static_cast<int16_t>(steps[slot(c)] + 1);
            open.push_back(n);
        }
    }
    return found;
}

bool GlideWay::leave(Entity pawn, const Launch& at) { return glide_.leap(pawn, at.dirX, at.dirY, at.landX, at.landY); }

bool GlideWay::setOut(Entity pawn, CellPos to, CellPos& walk) {
    const Entity item = glide_.gliderOf(pawn);
    const CellPos at = cellOf(things_.registry().get<Position>(pawn));
    Launch launch;
    if (item == kNoEntity || !plan(at, to, glide_.ratioOf(item), glide_.sinkOf(item), 1.5f, 1.0e9f, launch)) {
        return false;
    }
    walk = launch.edge;
    return walk != at || leave(pawn, launch);
}

bool GlideWay::shortcut(Entity pawn, CellPos to, float walkM, float mps, CellPos& walk) {
    const Entity item = glide_.gliderOf(pawn);
    const CellPos at = cellOf(things_.registry().get<Position>(pawn));
    if (item == kNoEntity || !map_.inBounds(at) || !map_.inBounds(to) || at.level != 0 || to.level != 0 || mps <= 0.05f) {
        return false;
    }
    const float left = walkM / mps - glide_.rules().worthSeconds;
    Launch launch;
    if (map_.groundHeight(at) - map_.groundHeight(to) < kGlideWayLeastM - 2.0f || left <= kGlideWayFuss ||
        !plan(at, to, glide_.ratioOf(item), glide_.sinkOf(item), mps, left, launch)) {
        return false;
    }
    walk = launch.edge;
    return walk != at || leave(pawn, launch);
}

}  // namespace colony
