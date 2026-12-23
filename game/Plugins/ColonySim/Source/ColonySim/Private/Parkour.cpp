// Parkour: vaults, climbs onto tops, drops and roll landings (docs/design/parkour.md).

#include "ColonySim/Parkour.h"
#include "ColonySim/Solids.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony {

namespace {

constexpr float kParkourStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr int kRunMemorySlowSteps = 3;  // short steps in a row the player's run survives (RunMemory::slow)

int parkourSteps(float seconds) {
    return std::max(1, static_cast<int>(std::lround(seconds * kParkourStepsPerSecond)));
}

float parkourEaseOut(float a) {
    return 1.0f - (1.0f - a) * (1.0f - a);
}

float parkourSmooth(float a) {
    return a * a * (3.0f - 2.0f * a);
}

bool parkourClimbBuilding(const Things& things, Entity building) {
    const entt::registry& reg = things.registry();
    const Thing* t = reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    return t != nullptr && t->def.valid() && things.defs().get(t->def).has("building.climb");
}

}  // namespace

ParkourRules parkourRulesFrom(const DefDatabase& defs) {
    ParkourRules r;
    const Def* def = defs.find("Rules", "ParkourRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->number(key, out)); };
    r.enabled = def->flag("enabled", r.enabled);
    whole("vaultMinDm", r.vaultMinDm);
    whole("vaultMaxDm", r.vaultMaxDm);
    num("vaultMaxDepthM", r.vaultMaxDepthM);
    num("vaultForcedDepthM", r.vaultForcedDepthM);
    num("clamberBelowSpeed", r.clamberBelowSpeed);
    num("vaultReachM", r.vaultReachM);
    num("vaultLandM", r.vaultLandM);
    num("vaultMinSpeed", r.vaultMinSpeed);
    num("vaultMinSeconds", r.vaultMinSeconds);
    num("vaultStamina", r.vaultStamina);
    num("mantleMinM", r.mantleMinM);
    num("climbMinM", r.climbMinM);
    num("climbMaxM", r.climbMaxM);
    num("stepDownM", r.stepDownM);
    num("mantleSeconds", r.mantleSeconds);
    num("catchHeightM", r.catchHeightM);
    num("standReachM", r.standReachM);
    num("climbCycleM", r.climbCycleM);
    num("catchSeconds", r.catchSeconds);
    num("standCatchSeconds", r.standCatchSeconds);
    num("climbSpeed", r.climbSpeed);
    num("topSeconds", r.topSeconds);
    num("faceGapM", r.faceGapM);
    num("hangM", r.hangM);
    num("climbStaminaPerM", r.climbStaminaPerM);
    num("pushAlign", r.pushAlign);
    num("pushMinSpeed", r.pushMinSpeed);
    num("gravity", r.gravity);
    num("rollFromM", r.rollFromM);
    num("hardFromM", r.hardFromM);
    num("rollSeconds", r.rollSeconds);
    num("rollDistanceM", r.rollDistanceM);
    num("rollMinSpeed", r.rollMinSpeed);
    num("crouchLandSeconds", r.crouchLandSeconds);
    num("hardLandSeconds", r.hardLandSeconds);
    num("hardLandDamage", r.hardLandDamage);
    num("hardLandDamagePerM", r.hardLandDamagePerM);
    num("hardLandDownSeconds", r.hardLandDownSeconds);
    num("dropMinCarryM", r.dropMinCarryM);
    num("dropMaxSpeed", r.dropMaxSpeed);
    num("jumpStamina", r.jumpStamina);
    num("rockTopM", r.rockTopM);
    num("wallRunMinSpeed", r.wallRunMinSpeed);
    num("wallRunMinCos", r.wallRunMinCos);
    num("wallRunMaxCos", r.wallRunMaxCos);
    num("wallRunLengthM", r.wallRunLengthM);
    num("wallRunRiseM", r.wallRunRiseM);
    num("wallRunKickM", r.wallRunKickM);
    num("wallRunSeconds", r.wallRunSeconds);
    num("wallRunStamina", r.wallRunStamina);
    num("runUpMaxM", r.runUpMaxM);
    num("runUpSeconds", r.runUpSeconds);
    num("slideMinSpeed", r.slideMinSpeed);
    num("slideDistanceM", r.slideDistanceM);
    num("slideSeconds", r.slideSeconds);
    num("slideStamina", r.slideStamina);
    num("skidMinSpeed", r.skidMinSpeed);
    num("skidRunSeconds", r.skidRunSeconds);
    num("skidCos", r.skidCos);
    num("skidDistanceM", r.skidDistanceM);
    num("skidSeconds", r.skidSeconds);
    num("climbDownMaxSpeed", r.climbDownMaxSpeed);
    num("hangDownSeconds", r.hangDownSeconds);
    num("hangUpSeconds", r.hangUpSeconds);
    num("shimmySpeed", r.shimmySpeed);
    num("downClimbSpeed", r.downClimbSpeed);
    num("hangStaminaPerSecond", r.hangStaminaPerSecond);
    r.slideDistanceM = std::max(0.5f, r.slideDistanceM);
    r.skidDistanceM = std::max(0.2f, r.skidDistanceM);
    r.downClimbSpeed = std::max(0.1f, r.downClimbSpeed);
    r.gravity = std::max(1.0f, r.gravity);
    r.climbSpeed = std::max(0.1f, r.climbSpeed);
    r.catchHeightM = std::max(r.hangM + 0.1f, r.catchHeightM);
    return r;
}

void traversePoint(const Traverse& t, int done, float& x, float& y, float& z) {
    const int steps = std::max(1, t.steps);
    const float s = std::clamp(static_cast<float>(done) / static_cast<float>(steps), 0.0f, 1.0f);
    const float dx = t.x1 - t.x0;
    const float dy = t.y1 - t.y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    const float ux = len > 1.0e-5f ? dx / len : 0.0f;
    const float uy = len > 1.0e-5f ? dy / len : 0.0f;
    switch (t.kind) {
        case TraverseKind::Vault:
            x = t.x0 + dx * s;
            y = t.y0 + dy * s;
            z = t.z0 + (t.z1 - t.z0) * s;
            return;
        case TraverseKind::Mantle:
        case TraverseKind::Climb: {
            // To the face (and up it, the catch), hand over hand, then over the edge onto the top.
            const float face = std::max(0.0f, std::min(t.edge, len));
            const float fx = t.x0 + ux * face;
            const float fy = t.y0 + uy * face;
            const int catchSteps = std::max(1, t.catchSteps);
            const int loopEnd = t.catchSteps + t.loopSteps;
            // Feet heights at the end of the catch and the climb (both under the edge by the hang, or the start).
            float zCatch = t.z0;
            float zLoop = t.z0;
            if (t.kind == TraverseKind::Climb) {
                // The feet hang `hang` under the hands: at the catch the hands are `edgeFar` + hang up, at the end of
                // the hand over hand on the edge itself.
                zLoop = std::max(t.z0, t.topZ - t.hang);
                zCatch = std::min(zLoop, t.z0 + t.edgeFar);
            } else {
                zLoop = zCatch = t.z0 + (t.z1 - t.z0) * 0.55f;
            }
            if (done < t.catchSteps) {
                const float a = static_cast<float>(done) / static_cast<float>(catchSteps);
                x = t.x0 + (fx - t.x0) * parkourEaseOut(a);
                y = t.y0 + (fy - t.y0) * parkourEaseOut(a);
                z = t.z0 + (zCatch - t.z0) * parkourSmooth(a);
            } else if (done < loopEnd) {
                const float a = static_cast<float>(done - t.catchSteps) / static_cast<float>(std::max(1, t.loopSteps));
                x = fx;
                y = fy;
                z = zCatch + (zLoop - zCatch) * a;
            } else {
                const int topSteps = std::max(1, steps - loopEnd);
                const float a = std::clamp(static_cast<float>(done - loopEnd) / static_cast<float>(topSteps), 0.0f, 1.0f);
                x = fx + (t.x1 - fx) * parkourSmooth(a);
                y = fy + (t.y1 - fy) * parkourSmooth(a);
                z = zLoop + (t.z1 - zLoop) * parkourEaseOut(a);
            }
            return;
        }
        case TraverseKind::Drop: {
            const float secs = static_cast<float>(done) / kParkourStepsPerSecond;
            const float total = static_cast<float>(steps) / kParkourStepsPerSecond;
            x = t.x0 + dx * s;
            y = t.y0 + dy * s;
            // Falling from rest up and down: the height left goes with the square of the time left to fall.
            const float fall = total > 0.0f ? (secs / total) * (secs / total) : 1.0f;
            z = t.z0 + (t.z1 - t.z0) * fall;
            return;
        }
        case TraverseKind::Land:
            x = t.x0 + dx * parkourEaseOut(s);
            y = t.y0 + dy * parkourEaseOut(s);
            z = t.z1;
            return;
        case TraverseKind::WallRun: {
            // Along the face (the first 80%), rising and falling `topZ` over z0, then the kick off it to (x1, y1). The
            // run's far end is the kick's start: `edgeFar` back toward the face, which is on the side `side` of (fx, fy).
            const float sideF = static_cast<float>(t.side);
            const float ex = t.x1 - sideF * t.fy * t.edgeFar;
            const float ey = t.y1 + sideF * t.fx * t.edgeFar;
            if (s < 0.8f) {
                const float a = s / 0.8f;
                x = t.x0 + (ex - t.x0) * a;
                y = t.y0 + (ey - t.y0) * a;
            } else {
                const float a = (s - 0.8f) / 0.2f;
                x = ex + (t.x1 - ex) * a;
                y = ey + (t.y1 - ey) * a;
            }
            const float arc = std::sin(3.14159265f * std::min(1.0f, s / 0.9f));
            z = t.z0 + (t.topZ - t.z0) * arc + (t.z1 - t.z0) * s;
            return;
        }
        case TraverseKind::Slide:
        case TraverseKind::Skid: {
            // Slowing down evenly over the whole slide (`loopSteps` long, `edge` metres); stopped short, it ends at (x1, y1).
            const float a = std::clamp(static_cast<float>(done) / static_cast<float>(std::max(1, t.loopSteps)), 0.0f, 1.0f);
            const float gone = std::min(len, t.edge * (1.0f - (1.0f - a) * (1.0f - a)));
            x = t.x0 + ux * gone;
            y = t.y0 + uy * gone;
            z = t.z0 + (t.z1 - t.z0) * (len > 1.0e-4f ? gone / len : 1.0f);
            return;
        }
        case TraverseKind::HangDown:
            // Turned to the face, crouched at the edge, then lowered over it: out first, then down.
            x = t.x0 + dx * parkourSmooth(std::min(1.0f, s * 1.6f));
            y = t.y0 + dy * parkourSmooth(std::min(1.0f, s * 1.6f));
            z = t.z0 + (t.z1 - t.z0) * parkourSmooth(std::clamp((s - 0.25f) / 0.75f, 0.0f, 1.0f));
            return;
        case TraverseKind::HangUp:
            // Up the face first, then in over the edge.
            x = t.x0 + dx * parkourSmooth(std::clamp((s - 0.45f) / 0.55f, 0.0f, 1.0f));
            y = t.y0 + dy * parkourSmooth(std::clamp((s - 0.45f) / 0.55f, 0.0f, 1.0f));
            z = t.z0 + (t.z1 - t.z0) * parkourEaseOut(std::min(1.0f, s / 0.6f));
            return;
        case TraverseKind::DownFace:
            x = t.x0 + dx * s;
            y = t.y0 + dy * s;
            z = t.z0 + (t.z1 - t.z0) * s;
            return;
        case TraverseKind::Jet: {
            // Standing while the pack spools up, then the flight: evenly along, up an arc and down onto the landing.
            if (done < t.catchSteps) {
                x = t.x0;
                y = t.y0;
                z = t.z0;
                return;
            }
            const float a = std::clamp(static_cast<float>(done - t.catchSteps) / static_cast<float>(std::max(1, steps - t.catchSteps)), 0.0f, 1.0f);
            x = t.x0 + dx * a;
            y = t.y0 + dy * a;
            z = t.z0 + (t.z1 - t.z0) * a + t.topZ * 4.0f * a * (1.0f - a);
            return;
        }
        case TraverseKind::None:
            break;
    }
    x = t.x1;
    y = t.y1;
    z = t.z1;
}

ParkourSystem::ParkourSystem(Map& map, Things& things, MeleeSystem& melee, HealthSystem& health)
    : map_(map), things_(things), melee_(melee), health_(health) {}

// ---- The map as a climber sees it ------------------------------------------------------------

bool ParkourSystem::tallBlocker(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    if (c.level == 0 && map_.terrain(c) == Terrain::Rock) {
        return true;
    }
    const Entity building = map_.buildingAt(c);
    return building != kNoEntity && map_.passage(c) == Passage::Blocked && map_.obstacleDm(c) >= kObstacleTallDm &&
           !parkourClimbBuilding(things_, building);
}

bool ParkourSystem::vaultable(CellPos c, float& topZ) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    const Entity building = map_.buildingAt(c);
    if (building == kNoEntity || map_.passage(c) == Passage::Door) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    if (thing == nullptr || !thing->def.valid() || things_.defs().get(thing->def).has("building.climb")) {
        return false;
    }
    // Its real shape (docs/design/solids.md): something to get over (taller than a step), low enough to vault. A taller one
    // is walked round; one with no shape for walkers (a rug, a trap) is walked across.
    const float top = map_.solids().blockingTop(building);
    if (top <= 0.0f || top > kSolidVaultMaxTopM) {
        return false;
    }
    topZ = map_.groundHeight(c) + top;
    return true;
}

float ParkourSystem::topSurface(CellPos c) const {
    const float none = std::numeric_limits<float>::quiet_NaN();
    if (c.level < 1 || !map_.inBounds(c) || map_.walkable(c) || map_.terrain(c) != Terrain::Air) {
        return none;
    }
    const CellPos below{c.x, c.y, c.level - 1};
    const float base = map_.groundHeight(below);
    if (below.level == 0 && map_.terrain(below) == Terrain::Rock) {
        return base + std::max(rules_.rockTopM, map_.rockHeight(below));  // a mountain's rock stands taller
    }
    const Entity building = map_.buildingAt(below);
    if (building != kNoEntity && !parkourClimbBuilding(things_, building) &&
        ((map_.passage(below) == Passage::Blocked && map_.obstacleDm(below) >= kObstacleTallDm) ||
         map_.passage(below) == Passage::Door)) {
        return base + Map::kLevelHeightM;
    }
    const Roof roof = map_.roof(below);
    if (roof == Roof::Thick && below.level == 0) {
        return base + std::max(rules_.rockTopM, map_.rockHeight(below));  // a mountain's rock stands taller
    }
    if (roof == Roof::Thin) {
        return base + Map::kLevelHeightM;
    }
    return none;
}

ParkourColumn ParkourSystem::column(int x, int y, int level) const {
    ParkourColumn out;
    for (int lv = level; lv < Map::kLevels; ++lv) {
        const CellPos c{x, y, lv};
        if (!map_.inBounds(c)) {
            return out;
        }
        float top = 0.0f;
        if (map_.walkable(c)) {
            if (lv == level && vaultable(c, top)) {
                out.kind = ParkourColumn::Kind::Vault;
                return out;
            }
            out.kind = ParkourColumn::Kind::Surface;
            out.level = lv;
            out.z = map_.heightAt(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, lv);
            out.floor = true;
            return out;
        }
        if (tallBlocker(c)) {
            continue;  // up the face to whatever is on top of it
        }
        if (lv == level && vaultable(c, top)) {
            out.kind = ParkourColumn::Kind::Vault;
            return out;
        }
        if (lv >= 1) {
            const float z = topSurface(c);
            if (std::isfinite(z)) {
                out.kind = ParkourColumn::Kind::Surface;
                out.level = lv;
                out.z = z;
                out.floor = false;
                return out;
            }
        }
        if (lv == 0 && map_.terrain(c) == Terrain::Water) {
            out.kind = ParkourColumn::Kind::Surface;  // deep water: swum
            out.level = 0;
            out.z = map_.heightAt(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, 0);
            out.floor = true;
            return out;
        }
        out.kind = lv == level && lv >= 1 && map_.terrain(c) == Terrain::Air ? ParkourColumn::Kind::Drop : ParkourColumn::Kind::Blocked;
        return out;
    }
    return out;
}

bool ParkourSystem::surfaceBelow(float x, float y, float fromZ, int& level, float& z, bool& floor) const {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    for (int lv = Map::kLevels - 1; lv >= 0; --lv) {
        const CellPos c{cx, cy, lv};
        if (!map_.inBounds(c)) {
            return false;
        }
        if (map_.walkable(c) || (lv == 0 && map_.terrain(c) == Terrain::Water)) {
            const float h = map_.heightAt(x, y, lv);
            if (h <= fromZ + 0.2f) {
                level = lv;
                z = h;
                floor = true;
                return true;
            }
            continue;
        }
        if (lv >= 1) {
            const float h = topSurface(c);
            if (std::isfinite(h)) {
                if (h <= fromZ + 0.2f) {
                    level = lv;
                    z = h;
                    floor = false;
                    return true;
                }
                return false;  // inside whatever stands under that top
            }
        }
        if (lv >= 1 && map_.terrain(c) == Terrain::Air) {
            continue;  // open air: look lower
        }
        return false;  // rock or a building in the way
    }
    return false;
}

float ParkourSystem::feetZ(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return 0.0f;
    }
    if (const Traverse* t = reg.try_get<Traverse>(pawn)) {
        return t->zNow;
    }
    if (const Perch* p = reg.try_get<Perch>(pawn)) {
        return p->z;
    }
    const Position* pos = reg.try_get<Position>(pawn);
    return pos != nullptr ? map_.heightAt(pos->x, pos->y, pos->level) : 0.0f;
}

float ParkourSystem::distanceToCell(float x, float y, float ux, float uy, int cx, int cy) const {
    // Along the ray from (x, y), where it first enters cell (cx, cy): the slab method on the cell's square.
    float tMin = 0.0f;
    float tMax = 1.0e6f;
    const float lo[2] = {static_cast<float>(cx), static_cast<float>(cy)};
    const float p[2] = {x, y};
    const float d[2] = {ux, uy};
    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(d[axis]) < 1.0e-6f) {
            if (p[axis] < lo[axis] || p[axis] > lo[axis] + 1.0f) {
                return 1.0e6f;
            }
            continue;
        }
        float t0 = (lo[axis] - p[axis]) / d[axis];
        float t1 = (lo[axis] + 1.0f - p[axis]) / d[axis];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
    }
    return tMin <= tMax ? tMin : 1.0e6f;
}

// ---- Starting moves --------------------------------------------------------------------------

namespace {
// A thing RimWorld lets people stand on (a bed, a chair): the player running into one bumps it (and knocks it over at a
// run, ToppleSystem) rather than leaping it; a walker whose path crosses one clambers over.
bool parkourStandable(const Things& things, Entity building) {
    const entt::registry& reg = things.registry();
    const Thing* thing = building != kNoEntity && reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    return thing != nullptr && thing->def.valid() && things.defs().get(thing->def).text("passability") == "Standable";
}
}  // namespace

bool ParkourSystem::startClamber(Entity pawn, const Position& pos, float ux, float uy, float speed, int64_t now) {
    // A walker held at furniture its path crosses (docs/design/solids.md "Crossing furniture"): over it along the way to its
    // next waypoint, measured on the shapes themselves (where the body first touches them, where it fits again past them),
    // up to vaultForcedDepthM deep and only over what is low enough to vault. Never through it.
    const int level = pos.level;
    const SolidLayer& solids = map_.solids();
    const float body = kPawnRadius * kSolidBodyShare;
    // Never over the thing its walk ends at (the bed it is going to lie in): it walks into that one.
    Entity goalThing = kNoEntity;
    if (const Mover* mover = things_.registry().try_get<Mover>(pawn); mover != nullptr && !mover->arrived()) {
        goalThing = map_.buildingAt(mover->path.back());
    }
    float in = -1.0f;
    for (float s = 0.0f; s <= rules_.vaultReachM; s += 0.05f) {
        if (solids.hits(pos.x + ux * s, pos.y + uy * s, body, level, goalThing)) {
            in = s;
            break;
        }
    }
    if (in < 0.0f) {
        return false;
    }
    float out = -1.0f;
    float top = 0.0f;
    for (float s = in; s <= in + rules_.vaultForcedDepthM; s += 0.05f) {
        const float x = pos.x + ux * s;
        const float y = pos.y + uy * s;
        const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
        if (!map_.inBounds(c) || !map_.walkable(c)) {
            return false;  // a wall or water inside it: not a way over
        }
        const Entity under = map_.buildingAt(c);
        if (under != kNoEntity) {
            top = std::max(top, solids.blockingTop(under));
        }
        for (const int index : solids.platesInCell(c)) {
            top = std::max(top, solids.plate(index).blocksWalkers() ? solids.plate(index).zMax : 0.0f);
        }
        if (!solids.hits(x, y, body, level, goalThing)) {
            out = s;
            break;
        }
    }
    if (out < 0.0f || top <= kSolidStepOverM || top > kSolidVaultMaxTopM) {
        return false;
    }
    const float land = out + rules_.vaultLandM;
    const float x1 = pos.x + ux * land;
    const float y1 = pos.y + uy * land;
    if (!pawnFitsAt(map_, x1, y1, kPawnRadius, level) || !clearOfTrunks(map_, x1, y1, kTrunkBodyRadius, level)) {
        return false;
    }
    const float z0 = map_.heightAt(pos.x, pos.y, level);
    const float z1 = map_.heightAt(x1, y1, level);
    if (std::fabs(z1 - z0) > rules_.stepDownM) {
        return false;
    }
    entt::registry& reg = things_.registry();
    Traverse t;
    t.kind = TraverseKind::Vault;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = z0;
    t.x1 = x1;
    t.y1 = y1;
    t.z1 = z1;
    t.level1 = level;
    t.edge = in;
    t.edgeFar = out;
    t.topZ = map_.groundHeight(CellPos{static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y)), level}) + top;
    t.speed = std::max(speed, rules_.vaultMinSpeed);
    t.steps = std::max(parkourSteps(rules_.vaultMinSeconds), static_cast<int>(std::ceil(land / std::max(0.01f, t.speed))));
    t.started = now;
    t.zNow = z0;
    reg.emplace_or_replace<Traverse>(pawn, t);
    melee_.spendStamina(pawn, rules_.vaultStamina);
    ++vaults_;
    ++clambers_;
    return true;
}

bool ParkourSystem::startVault(Entity pawn, const Position& pos, float ux, float uy, float speed, int64_t now, bool player) {
    const int level = pos.level;
    const CellPos here = cellOf(pos);
    const float reach = rules_.vaultReachM + speed * 2.0f;
    float top = 0.0f;
    if (vaultable(here, top)) {
        return false;  // already wading through it (a solar field walked across): no leap out of the middle
    }
    float topZ = -1.0e9f;
    float in = -1.0f;
    CellPos last = here;
    CellPos first = here;
    for (float s = 0.0f; s <= reach; s += 0.05f) {
        const CellPos c{static_cast<int>(std::floor(pos.x + ux * s)), static_cast<int>(std::floor(pos.y + uy * s)), level};
        if (c == last) {
            continue;
        }
        last = c;
        if (vaultable(c, top) && !(player && parkourStandable(things_, map_.buildingAt(c)))) {
            in = distanceToCell(pos.x, pos.y, ux, uy, c.x, c.y);
            first = c;
            break;
        }
        if (!map_.walkable(c)) {
            return false;  // a wall or water comes first
        }
    }
    if (in < 0.0f || in > reach) {
        return false;
    }
    // Across it to where it ends, at most vaultMaxDepthM.
    float out = -1.0f;
    last = CellPos{-1, -1, level};
    for (float s = in + 0.02f; s <= in + rules_.vaultMaxDepthM + 0.05f; s += 0.05f) {
        const CellPos c{static_cast<int>(std::floor(pos.x + ux * s)), static_cast<int>(std::floor(pos.y + uy * s)), level};
        if (vaultable(c, top)) {
            topZ = std::max(topZ, top);
            last = c;
            continue;
        }
        out = s;
        break;
    }
    if (out < 0.0f || topZ < -1.0e8f) {
        return false;  // too deep (a long bench crossed lengthwise)
    }
    if (out - in < 0.25f) {
        return false;  // only a corner clipped in passing: walked round, not leapt
    }
    const float land = out + rules_.vaultLandM;
    const float x1 = pos.x + ux * land;
    const float y1 = pos.y + uy * land;
    const CellPos landCell{static_cast<int>(std::floor(x1)), static_cast<int>(std::floor(y1)), level};
    float landTop = 0.0f;
    if (!map_.walkable(landCell) || vaultable(landCell, landTop) || !pawnFitsAt(map_, x1, y1, kPawnRadius, level) ||
        !clearOfTrunks(map_, x1, y1, kTrunkBodyRadius, level)) {
        return false;
    }
    const float z0 = map_.heightAt(pos.x, pos.y, level);
    const float z1 = map_.heightAt(x1, y1, level);
    if (std::fabs(z1 - z0) > rules_.stepDownM || topZ - std::max(z0, z1) < 0.2f) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (!player) {
        // A walker whose walk ends before the far side is going to the thing, not over it.
        const Mover& mover = reg.get<Mover>(pawn);
        if (mover.arrived()) {
            return false;
        }
        const CellPos goal = mover.path.back();
        const float gx = static_cast<float>(goal.x) + 0.5f - pos.x;
        const float gy = static_cast<float>(goal.y) + 0.5f - pos.y;
        if (goal.level != level || gx * ux + gy * uy < land - 0.2f) {
            return false;
        }
        // ... and only over what its path crosses (not a solar panel it walks beside, its velocity wobbling into it).
        // The path is waypoints (smoothed): walked along, the first few metres of it.
        bool onPath = false;
        float ax = pos.x;
        float ay = pos.y;
        float walked = 0.0f;
        for (size_t k = mover.next; k < mover.path.size() && !onPath && walked < 6.0f; ++k) {
            const float bx = static_cast<float>(mover.path[k].x) + 0.5f;
            const float by = static_cast<float>(mover.path[k].y) + 0.5f;
            const float seg = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
            for (float d = 0.0f; d <= seg && !onPath; d += 0.2f) {
                const float f = seg > 0.0f ? d / seg : 0.0f;
                onPath = static_cast<int>(std::floor(ax + (bx - ax) * f)) == first.x && static_cast<int>(std::floor(ay + (by - ay) * f)) == first.y;
            }
            walked += seg;
            ax = bx;
            ay = by;
        }
        if (!onPath) {
            return false;
        }
    }
    Traverse t;
    t.kind = TraverseKind::Vault;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = z0;
    t.x1 = x1;
    t.y1 = y1;
    t.z1 = z1;
    t.level1 = level;
    t.edge = in;
    t.edgeFar = out;
    t.topZ = topZ;
    t.speed = speed;
    t.steps = std::max(parkourSteps(rules_.vaultMinSeconds), static_cast<int>(std::ceil(land / std::max(0.01f, speed))));
    t.started = now;
    t.zNow = z0;
    reg.emplace_or_replace<Traverse>(pawn, t);
    melee_.spendStamina(pawn, rules_.vaultStamina);
    ++vaults_;
    return true;
}

bool parkourHandsFull(const entt::registry& reg, Entity pawn) {
    if (reg.all_of<HandCarry>(pawn)) {
        return true;
    }
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    return carrying != nullptr && carrying->thing != kNoEntity;
}

bool ParkourSystem::startClimb(Entity pawn, const Position& pos, float fromZ, float ux, float uy, float speed,
                               const ParkourColumn& top, float edge, int64_t now, bool apply) {
    const float rise = top.z - fromZ;
    if (rise < rules_.mantleMinM || rise > rules_.climbMaxM) {
        return false;
    }
    if (rise >= rules_.climbMinM && parkourHandsFull(things_.registry(), pawn)) {
        return false;  // the hands are full: no climbing (sneed 2026-12-09)
    }
    if (melee_.souls().enabled && melee_.stamina(pawn) <= 0.0f) {
        return false;  // too tired to start
    }
    // Room overhead: open sky over where it stands, up to the top's level.
    const CellPos here = cellOf(pos);
    if (!things_.registry().all_of<Perch>(pawn) && map_.roof(here) != Roof::None) {
        return false;
    }
    for (int lv = here.level + 1; lv <= top.level; ++lv) {
        const CellPos above{here.x, here.y, lv};
        if (!map_.inBounds(above) || map_.terrain(above) != Terrain::Air) {
            return false;
        }
    }
    // Where it ends: half a metre past the edge, inside the top's cell.
    const float ex = pos.x + ux * edge;
    const float ey = pos.y + uy * edge;
    const int tx = static_cast<int>(std::floor(ex + ux * 0.05f));
    const int ty = static_cast<int>(std::floor(ey + uy * 0.05f));
    const float x1 = std::clamp(ex + ux * 0.5f, static_cast<float>(tx) + 0.2f, static_cast<float>(tx) + 0.8f);
    const float y1 = std::clamp(ey + uy * 0.5f, static_cast<float>(ty) + 0.2f, static_cast<float>(ty) + 0.8f);
    float z1 = top.z;
    if (top.floor) {
        z1 = map_.heightAt(x1, y1, top.level);
        if (!pawnFitsAt(map_, x1, y1, kPawnRadius * 0.5f, top.level)) {
            return false;
        }
    }
    if (!apply) {
        return true;
    }
    entt::registry& reg = things_.registry();
    Traverse t;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = fromZ;
    t.x1 = x1;
    t.y1 = y1;
    t.z1 = z1;
    t.level1 = top.level;
    t.perchAtEnd = !top.floor;
    t.topZ = top.z;
    t.speed = speed;
    t.started = now;
    t.zNow = fromZ;
    // The face: where the body stops short of the edge while it climbs. `edge` keeps the distance to the edge itself.
    const float approach = std::max(0.0f, edge - rules_.faceGapM);
    const float mps = speed * kParkourStepsPerSecond;
    if (rise < rules_.climbMinM) {
        t.kind = TraverseKind::Mantle;
        t.edge = approach;
        t.steps = parkourSteps(rules_.mantleSeconds);
        t.catchSteps = t.steps / 2;
        melee_.spendStamina(pawn, rise * rules_.climbStaminaPerM);
    } else {
        t.kind = TraverseKind::Climb;
        t.edge = approach;
        if (mps >= rules_.wallRunMinSpeed && rise <= rules_.runUpMaxM && !reg.all_of<Perch>(pawn)) {
            // Sprinting straight at a low enough face: runs up it and over in one (Mixamo "Wall Run" onto a platform).
            t.runUp = true;
            t.steps = std::max(parkourSteps(rules_.runUpSeconds), parkourSteps(approach / std::max(0.1f, mps) + rules_.runUpSeconds * 0.6f));
            t.catchSteps = t.steps * 6 / 10;
            t.loopSteps = 0;
            t.hang = std::min(rules_.hangM, rise);
            t.edgeFar = std::max(0.0f, rise - t.hang);
            t.staminaPerStep = rise * rules_.climbStaminaPerM / static_cast<float>(std::max(1, t.catchSteps));
            reg.emplace_or_replace<Traverse>(pawn, t);
            ++climbs_;
            return true;
        }
        const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
        const float climbFactor = genes != nullptr ? std::max(0.1f, genes->effects.climbSpeed) : 1.0f;
        float catchSeconds = mps >= 2.0f ? rules_.catchSeconds : rules_.standCatchSeconds;
        if (mps > 0.1f) {
            catchSeconds = std::max(catchSeconds, approach / mps);
        }
        // The catch reaches up from standing; higher than that it is hand over hand, in whole cycles of the clip where the
        // catch can make up the rest (a one-storey wall: one cycle).
        float loopRise = 0.0f;
        const float above = rise - std::max(0.5f, rules_.standReachM);
        if (above > 0.05f) {
            const float cycles = std::max(1.0f, std::round(above / std::max(0.2f, rules_.climbCycleM)));
            loopRise = std::clamp(cycles * rules_.climbCycleM, std::max(0.0f, rise - rules_.catchHeightM), above);
        }
        const float handsAtCatch = rise - loopRise;
        t.catchSteps = parkourSteps(catchSeconds);
        t.loopSteps = loopRise > 0.01f ? parkourSteps(loopRise / (rules_.climbSpeed * climbFactor)) : 0;
        t.steps = t.catchSteps + t.loopSteps + parkourSteps(rules_.topSeconds);
        // The feet at the catch: as high as the hands reached less the hang (edgeFar carries it to traversePoint).
        t.edgeFar = std::max(0.0f, handsAtCatch - rules_.hangM);
        t.hang = std::min(rules_.hangM, rise);
        t.staminaPerStep = rise * rules_.climbStaminaPerM / static_cast<float>(t.catchSteps + t.loopSteps);
    }
    reg.emplace_or_replace<Traverse>(pawn, t);
    ++climbs_;
    return true;
}

bool ParkourSystem::startDrop(Entity pawn, float x, float y, float z, int level, float ux, float uy, float speed,
                              int64_t now, bool letGo) {
    (void)level;
    const float mps = std::min(speed * kParkourStepsPerSecond, rules_.dropMaxSpeed);
    // Where it comes down: the run carries it on while it falls (at least clear of the edge).
    float least = rules_.dropMinCarryM;
    int landLevel = 0;
    float landZ = 0.0f;
    bool floor = true;
    if (!surfaceBelow(x + ux * least, y + uy * least, z - rules_.stepDownM * 0.5f, landLevel, landZ, floor)) {
        // Still over the top it runs off: a long step (a slow frame's half metre from the middle of a wall's top) crosses
        // the edge from further back than the shortest carry. Without this the drop was refused and the body stood stuck
        // on the wall while the player's own ran on ahead (parkour smoke, 2026-12-19: a metre, then snapped back).
        float out = 2.0f;
        if (std::fabs(ux) > 1.0e-6f) {
            out = std::min(out, ((ux > 0.0f ? std::floor(x) + 1.0f : std::floor(x)) - x) / ux);
        }
        if (std::fabs(uy) > 1.0e-6f) {
            out = std::min(out, ((uy > 0.0f ? std::floor(y) + 1.0f : std::floor(y)) - y) / uy);
        }
        least += std::max(0.0f, out);
    }
    float carry = least;
    bool found = false;
    for (int round = 0; round < 3; ++round) {
        if (!surfaceBelow(x + ux * carry, y + uy * carry, z - rules_.stepDownM * 0.5f, landLevel, landZ, floor)) {
            break;
        }
        found = true;
        const float fallSeconds = std::sqrt(2.0f * std::max(0.0f, z - landZ) / rules_.gravity);
        const float want = std::max(least, mps * fallSeconds);
        if (std::fabs(want - carry) < 0.05f) {
            break;
        }
        carry = want;
    }
    // Shorter if that spot is no good (inside a wall), down to the shortest carry.
    while (!found || !surfaceBelow(x + ux * carry, y + uy * carry, z - rules_.stepDownM * 0.5f, landLevel, landZ, floor)) {
        found = false;
        carry -= 0.2f;
        if (carry < least - 0.01f) {
            return false;
        }
        found = surfaceBelow(x + ux * carry, y + uy * carry, z - rules_.stepDownM * 0.5f, landLevel, landZ, floor);
        if (found) {
            break;
        }
    }
    const float x1 = x + ux * carry;
    const float y1 = y + uy * carry;
    const float height = z - landZ;
    Traverse t;
    t.kind = TraverseKind::Drop;
    t.x0 = x;
    t.y0 = y;
    t.z0 = z;
    t.x1 = x1;
    t.y1 = y1;
    t.z1 = landZ;
    t.level1 = landLevel;
    t.perchAtEnd = !floor;
    t.topZ = z;
    t.speed = letGo ? 0.0f : speed;
    t.steps = std::max(3, parkourSteps(std::sqrt(2.0f * std::max(0.05f, height) / rules_.gravity)));
    t.started = now;
    t.zNow = z;
    if (height < rules_.rollFromM) {
        t.landing = LandingKind::Light;
    } else if (height >= rules_.hardFromM) {
        t.landing = LandingKind::Hard;
    } else if (!letGo && mps >= rules_.rollMinSpeed) {
        t.landing = LandingKind::Roll;
    } else {
        t.landing = LandingKind::Crouch;
    }
    things_.registry().emplace_or_replace<Traverse>(pawn, t);
    if (letGo) {
        ++fallsOff_;
    }
    ++drops_;
    return true;
}

void ParkourSystem::startLand(Entity pawn, Traverse& t, int64_t now) {
    entt::registry& reg = things_.registry();
    const float dx = t.x1 - t.x0;
    const float dy = t.y1 - t.y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    const float ux = len > 1.0e-4f ? dx / len : 0.0f;
    const float uy = len > 1.0e-4f ? dy / len : 0.0f;
    Traverse land;
    land.kind = TraverseKind::Land;
    land.landing = t.landing;
    land.x0 = t.x1;
    land.y0 = t.y1;
    land.z0 = t.z1;
    land.x1 = t.x1;
    land.y1 = t.y1;
    land.z1 = t.z1;
    land.level1 = t.level1;
    land.perchAtEnd = t.perchAtEnd;
    land.speed = t.speed;
    land.started = now;
    land.zNow = t.z1;
    if (t.landing == LandingKind::Roll) {
        // Rolls on along the way it fell, as far as the same ground goes (a wall, an edge or a step ends it early).
        float rolled = 0.0f;
        for (float s = 0.1f; s <= rules_.rollDistanceM + 0.001f; s += 0.1f) {
            const float px = t.x1 + ux * s;
            const float py = t.y1 + uy * s;
            int lv = 0;
            float z = 0.0f;
            bool floor = true;
            if (!surfaceBelow(px, py, t.z1 + 0.3f, lv, z, floor) || std::fabs(z - t.z1) > 0.3f || lv != t.level1 ||
                floor == t.perchAtEnd || (floor && !pawnFitsAt(map_, px, py, kPawnRadius, lv)) ||
                !clearOfTrunks(map_, px, py, kTrunkBodyRadius, lv)) {
                break;
            }
            rolled = s;
        }
        land.x1 = t.x1 + ux * rolled;
        land.y1 = t.y1 + uy * rolled;
        land.steps = parkourSteps(rules_.rollSeconds);
        ++rolls_;
    } else if (t.landing == LandingKind::Crouch) {
        land.steps = parkourSteps(rules_.crouchLandSeconds);
    } else {
        land.steps = parkourSteps(rules_.hardLandSeconds);
    }
    reg.emplace_or_replace<Traverse>(pawn, land);
}

// ---- The player's colonist -------------------------------------------------------------------

bool ParkourSystem::directMove(Entity pawn, float dx, float dy) {
    if (!rules_.enabled) {
        return false;
    }
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0e-6f) {
        if (reg.all_of<Perch>(pawn)) {
            mover.vx = 0.0f;
            mover.vy = 0.0f;
            return true;
        }
        return false;
    }
    const float ux = dx / len;
    const float uy = dy / len;
    Perch* perch = reg.try_get<Perch>(pawn);
    const CellPos here = cellOf(pos);
    // A hard turn back from a sprint skids on the old way first (More moves).
    if (perch == nullptr) {
        const float minStep = rules_.skidMinSpeed / kParkourStepsPerSecond;
        if (const RunMemory* memory = reg.try_get<RunMemory>(pawn)) {
            const float m = std::sqrt(memory->vx * memory->vx + memory->vy * memory->vy);
            if (m >= minStep && memory->steps >= parkourSteps(rules_.skidRunSeconds) && len > 0.5f / kParkourStepsPerSecond &&
                (dx * memory->vx + dy * memory->vy) / (len * m) < rules_.skidCos) {
                const RunMemory old = *memory;
                reg.remove<RunMemory>(pawn);
                if (startSlide(pawn, pos, old.vx / m, old.vy / m, m, TraverseKind::Skid, now_)) {
                    return true;
                }
            }
        }
        RunMemory* had = reg.try_get<RunMemory>(pawn);
        if (len >= minStep) {
            reg.emplace_or_replace<RunMemory>(pawn, RunMemory{dx, dy, had != nullptr ? had->steps + 1 : 1, 0});
        } else if (had != nullptr && had->slow < kRunMemorySlowSteps) {
            // The player's moves come unevenly (a slow frame sends one step a long move and the next a short one): a
            // short step or two keeps the run, so a slide pressed then still sees the sprint.
            ++had->slow;
        } else {
            reg.remove<RunMemory>(pawn);
        }
    }
    // Walking (not running) off a high edge lowers into a hang instead of dropping.
    const bool walking = len * kParkourStepsPerSecond < rules_.climbDownMaxSpeed;
    if (perch == nullptr) {
        // On an upper floor: walking off its edge drops, onto a wall's top or a roof at the same height perches.
        if (pos.level < 1) {
            return false;
        }
        const CellPos to{static_cast<int>(std::floor(pos.x + dx)), static_cast<int>(std::floor(pos.y + dy)), pos.level};
        if (to == here || map_.walkable(to)) {
            return false;
        }
        const ParkourColumn col = column(to.x, to.y, pos.level);
        const float standZ = map_.heightAt(pos.x, pos.y, pos.level);
        if (col.kind == ParkourColumn::Kind::Drop) {
            if (walking && startHangDown(pawn, pos, standZ, ux, uy, now_)) {
                return true;
            }
            return startDrop(pawn, pos.x, pos.y, standZ, pos.level, ux, uy, len, now_, false);
        }
        if (col.kind == ParkourColumn::Kind::Surface && !col.floor && col.level == pos.level &&
            std::fabs(col.z - standZ) <= rules_.stepDownM) {
            pos.x += dx;
            pos.y += dy;
            mover.vx = dx;
            mover.vy = dy;
            reg.emplace<Perch>(pawn, Perch{col.z});
            return true;
        }
        return false;
    }
    // On a top: along it, up onto a higher one, onto a floor, or off the edge.
    const auto tryMove = [&](float mx, float my) -> int {  // 1 moved, 0 blocked, 2 a move started
        const CellPos to{static_cast<int>(std::floor(pos.x + mx)), static_cast<int>(std::floor(pos.y + my)), pos.level};
        if (to == here) {
            pos.x += mx;
            pos.y += my;
            mover.vx = mx;
            mover.vy = my;
            return 1;
        }
        const ParkourColumn col = column(to.x, to.y, pos.level);
        if (col.kind == ParkourColumn::Kind::Surface) {
            const float z = col.floor ? map_.heightAt(pos.x + mx, pos.y + my, col.level) : col.z;
            const float rise = z - perch->z;
            if (std::fabs(rise) <= rules_.stepDownM && col.level == pos.level) {
                pos.x += mx;
                pos.y += my;
                mover.vx = mx;
                mover.vy = my;
                if (col.floor) {
                    reg.remove<Perch>(pawn);
                    perch = nullptr;
                } else {
                    perch->z = z;
                }
                return 1;
            }
            if (rise > rules_.stepDownM && mx == dx && my == dy) {
                const float edge = distanceToCell(pos.x, pos.y, ux, uy, to.x, to.y);
                return startClimb(pawn, pos, perch->z, ux, uy, len, col, edge, now_) ? 2 : 0;
            }
            if (rise < -rules_.stepDownM && mx == dx && my == dy) {
                return startDrop(pawn, pos.x, pos.y, perch->z, pos.level, ux, uy, len, now_, false) ? 2 : 0;
            }
            return 0;
        }
        if (col.kind == ParkourColumn::Kind::Drop && mx == dx && my == dy) {
            if (walking && startHangDown(pawn, pos, perch->z, ux, uy, now_)) {
                return 2;
            }
            return startDrop(pawn, pos.x, pos.y, perch->z, pos.level, ux, uy, len, now_, false) ? 2 : 0;
        }
        return 0;
    };
    if (tryMove(dx, dy) != 0) {
        return true;
    }
    if (dx != 0.0f && tryMove(dx, 0.0f) != 0) {
        return true;
    }
    if (dy != 0.0f && tryMove(0.0f, dy) != 0) {
        return true;
    }
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    return true;
}

bool ParkourSystem::pushed(Entity pawn, float wantX, float wantY, float gotX, float gotY) {
    if (!rules_.enabled) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (reg.any_of<Traverse, Perch, Hang>(pawn)) {
        return false;
    }
    const float want = std::sqrt(wantX * wantX + wantY * wantY);
    if (want < rules_.pushMinSpeed / kParkourStepsPerSecond) {
        return false;
    }
    const float ux = wantX / want;
    const float uy = wantY / want;
    const Position& pos = reg.get<Position>(pawn);
    const CellPos here = cellOf(pos);
    // Sprinting at a tall face at a glance: a wall run along it (More moves).
    if (want * kParkourStepsPerSecond >= rules_.wallRunMinSpeed) {
        static constexpr int kSideX[4] = {1, -1, 0, 0};
        static constexpr int kSideY[4] = {0, 0, 1, -1};
        const float standZ = map_.heightAt(pos.x, pos.y, pos.level);
        for (int side = 0; side < 4; ++side) {
            const float c = ux * static_cast<float>(kSideX[side]) + uy * static_cast<float>(kSideY[side]);
            if (c < rules_.wallRunMinCos || c >= rules_.wallRunMaxCos) {
                continue;
            }
            const float gap = kSideX[side] > 0   ? static_cast<float>(here.x + 1) - pos.x
                              : kSideX[side] < 0 ? pos.x - static_cast<float>(here.x)
                              : kSideY[side] > 0 ? static_cast<float>(here.y + 1) - pos.y
                                                 : pos.y - static_cast<float>(here.y);
            if (gap > kPawnRadius + 0.12f + want) {
                continue;
            }
            const ParkourColumn col = column(here.x + kSideX[side], here.y + kSideY[side], pos.level);
            if (col.kind == ParkourColumn::Kind::Surface && col.z - standZ >= rules_.climbMinM &&
                startWallRun(pawn, pos, ux, uy, want, kSideX[side], kSideY[side], now_)) {
                return true;
            }
        }
    }
    if (gotX * ux + gotY * uy > 0.5f * want) {
        return false;  // it got where it wanted, near enough
    }
    // Probed a step's length further out: a sprint stops a whole (long) step short of the face.
    const float probe = kPawnRadius + 0.15f + want;
    const CellPos face{static_cast<int>(std::floor(pos.x + ux * probe)), static_cast<int>(std::floor(pos.y + uy * probe)), pos.level};
    if (face == here || !map_.inBounds(face)) {
        return false;
    }
    // Straight at a face: the cell shares a side with this one and the push is within about 45 degrees of it.
    const int nx = face.x - here.x;
    const int ny = face.y - here.y;
    if (std::abs(nx) + std::abs(ny) != 1 || static_cast<float>(nx) * ux + static_cast<float>(ny) * uy < rules_.pushAlign) {
        return false;
    }
    const ParkourColumn col = column(face.x, face.y, pos.level);
    if (col.kind == ParkourColumn::Kind::Vault) {
        return startVault(pawn, pos, ux, uy, want, now_, true);
    }
    if (col.kind != ParkourColumn::Kind::Surface) {
        return false;
    }
    const float standZ = map_.heightAt(pos.x, pos.y, pos.level);
    if (col.level == pos.level && col.z - standZ < rules_.mantleMinM) {
        return false;  // a floor at its own height: something else stopped it (a body)
    }
    // Straight at the face, so the edge is that far along the push.
    const float edge = distanceToCell(pos.x, pos.y, ux, uy, face.x, face.y);
    return startClimb(pawn, pos, standZ, ux, uy, want, col, edge, now_);
}

bool ParkourSystem::climbAhead(Entity pawn, float fx, float fy, bool apply) {
    entt::registry& reg = things_.registry();
    if (!rules_.enabled || !reg.valid(pawn) || !reg.all_of<Position>(pawn) || reg.any_of<Traverse, Hang>(pawn) ||
        health_.incapacitated(pawn)) {
        return false;
    }
    const float len = std::sqrt(fx * fx + fy * fy);
    if (!std::isfinite(len) || len < 1.0e-4f) {
        return false;
    }
    // Straight at the nearest side: the face is the next cell that way.
    int nx = 0;
    int ny = 0;
    if (std::abs(fx) >= std::abs(fy)) {
        nx = fx > 0.0f ? 1 : -1;
    } else {
        ny = fy > 0.0f ? 1 : -1;
    }
    if ((static_cast<float>(nx) * fx + static_cast<float>(ny) * fy) / len < 0.5f) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const CellPos here = cellOf(pos);
    const CellPos face{here.x + nx, here.y + ny, pos.level};
    if (!map_.inBounds(face)) {
        return false;
    }
    const float edge = distanceToCell(pos.x, pos.y, static_cast<float>(nx), static_cast<float>(ny), face.x, face.y);
    if (edge > kPawnRadius + 0.75f) {
        return false;  // too far from the face to reach it
    }
    const ParkourColumn col = column(face.x, face.y, pos.level);
    if (col.kind != ParkourColumn::Kind::Surface) {
        return false;
    }
    const Perch* perch = reg.try_get<Perch>(pawn);
    const float standZ = perch != nullptr ? perch->z : map_.heightAt(pos.x, pos.y, pos.level);
    if (col.z - standZ < rules_.mantleMinM) {
        return false;
    }
    const float speed = rules_.pushMinSpeed / kParkourStepsPerSecond;
    return startClimb(pawn, pos, standZ, static_cast<float>(nx), static_cast<float>(ny), speed, col, edge, now_, apply);
}

bool ParkourSystem::jump(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        error = "no such pawn";
        return false;
    }
    if (reg.all_of<Hang>(pawn)) {
        letGoOfHang(pawn, now_);
        error = "let go of the edge";
        return false;
    }
    if (reg.all_of<Traverse>(pawn)) {
        error = "that pawn is climbing or vaulting";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "that pawn is downed or dead";
        return false;
    }
    if (!melee_.spendStamina(pawn, rules_.jumpStamina)) {
        error = "out of stamina";
        return false;
    }
    return true;
}

bool ParkourSystem::jetJump(Entity pawn, float tx, float ty, const JetJumpSpec& spec, int64_t now, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        error = "no such pawn";
        return false;
    }
    if (reg.any_of<Traverse, Hang>(pawn)) {
        error = "that pawn is climbing or vaulting";
        return false;
    }
    if (health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn)) {
        error = "that pawn can't jump now";
        return false;
    }
    if (!std::isfinite(tx) || !std::isfinite(ty)) {
        error = "bad target";
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    const float fromZ = feetZ(pawn);
    float dx = tx - pos.x;
    float dy = ty - pos.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0f) {
        error = "too near to jump to";
        return false;
    }
    const float ux = dx / len;
    const float uy = dy / len;
    len = std::min(len, spec.range);
    const float ceiling = fromZ + spec.maxRise;
    // From the furthest spot back toward the pawn: the first one it can land on with a way there it can clear. A long leap
    // (a heroic leap across the map) tries at most ~80 spots, each checked along the whole way.
    const float back = std::max(0.5f, len / 80.0f);
    for (float d = len; d >= 1.0f; d -= back) {
        const float px = pos.x + ux * d;
        const float py = pos.y + uy * d;
        int lv = 0;
        float z1 = 0.0f;
        bool floor = true;
        if (!map_.inBounds(CellPos{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), 0}) ||
            !surfaceBelow(px, py, ceiling, lv, z1, floor)) {
            continue;
        }
        if (floor && (!pawnFitsAt(map_, px, py, kPawnRadius, lv) || !clearOfTrunks(map_, px, py, kTrunkBodyRadius, lv))) {
            continue;
        }
        if (!floor && !std::isfinite(topSurface(CellPos{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), lv}))) {
            continue;
        }
        // The arc over everything under the way: what stands there (its top) must stay `clearance` under the feet.
        float arc = std::max(spec.minArc, std::min(spec.maxRise, d * spec.arcPerMetre));
        bool blocked = false;
        const int samples = std::max(2, static_cast<int>(d / 0.5f));
        for (int i = 1; i < samples; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(samples);
            const float sx = pos.x + ux * d * a;
            const float sy = pos.y + uy * d * a;
            int slv = 0;
            float top = 0.0f;
            bool sfloor = true;
            if (!surfaceBelow(sx, sy, ceiling, slv, top, sfloor)) {
                blocked = true;  // something higher than it can rise
                break;
            }
            const float base = fromZ + (z1 - fromZ) * a;
            const float k = 4.0f * std::max(0.08f, a) * std::max(0.08f, 1.0f - a);
            arc = std::max(arc, (top + spec.clearance - base) / k);
        }
        if (blocked || fromZ + arc > ceiling + 2.0f) {
            continue;
        }
        const float flightSeconds = std::max(0.6f, std::max(d / std::max(1.0f, spec.speed), 2.0f * std::sqrt(2.0f * arc / rules_.gravity) * 0.6f));
        if (flightSeconds > spec.maxSeconds) {
            continue;  // not enough fuel to fly that far: a nearer spot
        }
        Traverse t;
        t.kind = TraverseKind::Jet;
        t.landing = LandingKind::Crouch;
        t.x0 = pos.x;
        t.y0 = pos.y;
        t.z0 = fromZ;
        t.x1 = px;
        t.y1 = py;
        t.z1 = z1;
        t.level1 = lv;
        t.perchAtEnd = !floor;
        t.topZ = arc;
        t.catchSteps = parkourSteps(spec.warmupSeconds);
        t.steps = t.catchSteps + std::max(3, parkourSteps(flightSeconds));
        t.speed = d / std::max(1.0f, static_cast<float>(t.steps - t.catchSteps));
        t.started = now;
        t.zNow = fromZ;
        t.edge = d;
        reg.remove<Perch>(pawn);
        reg.emplace_or_replace<Traverse>(pawn, t);
        ++jets_;
        return true;
    }
    error = "nowhere to land that way";
    return false;
}

// ---- Every pawn ------------------------------------------------------------------------------

bool ParkourSystem::busy(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.any_of<Traverse, Hang>(pawn);
}

void ParkourSystem::release(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Perch, Position>(pawn) || reg.all_of<Traverse>(pawn)) {
        return;
    }
    const Position pos = reg.get<Position>(pawn);
    const float z = reg.get<Perch>(pawn).z;
    // Off the nearest edge to a floor below (a body on a top would be stuck: walkers need floors).
    static constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    for (int d = 0; d < 8; ++d) {
        const float len = d < 4 ? 1.0f : 1.4142135f;
        const float ux = static_cast<float>(kDx[d]) / len;
        const float uy = static_cast<float>(kDy[d]) / len;
        int lv = 0;
        float landZ = 0.0f;
        bool floor = true;
        if (surfaceBelow(pos.x + ux * 0.8f, pos.y + uy * 0.8f, z, lv, landZ, floor) && floor && landZ < z - rules_.stepDownM) {
            reg.remove<Perch>(pawn);
            startDrop(pawn, pos.x, pos.y, z, pos.level, ux, uy, 0.0f, now_, true);
            return;
        }
    }
}

void ParkourSystem::finish(Entity pawn, const Traverse& t) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    pos.x = t.x1;
    pos.y = t.y1;
    pos.level = t.level1;
    if (t.perchAtEnd) {
        reg.emplace_or_replace<Perch>(pawn, Perch{t.z1});
    } else {
        reg.remove<Perch>(pawn);
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->climbed = 0.0f;
        mover->blockedSteps = 0;
        if (!reg.all_of<PlayerControl>(pawn)) {
            // A walker goes on from where it landed; a path that went through the top it now stands on is no use.
            mover->fromX = t.x1;
            mover->fromY = t.y1;
            if (!mover->arrived() && mover->path[mover->next].level != t.level1 && t.kind != TraverseKind::Vault) {
                mover->path.clear();
                mover->next = 0;
                mover->gaveUp = true;
            }
            // Waypoints the vault went over (one in the furniture's own cell) are behind it now: going back for them it
            // vaulted back and forth (parkour test, sandbags wall to wall).
            if (t.kind == TraverseKind::Vault && !mover->arrived()) {
                const float vdx = t.x1 - t.x0;
                const float vdy = t.y1 - t.y0;
                const float vlen = std::sqrt(vdx * vdx + vdy * vdy);
                while (vlen > 1.0e-5f && mover->next + 1 < mover->path.size() && mover->path[mover->next].level == t.level1) {
                    // Only those along the vault itself (between its start and where it landed): the path may turn back
                    // after it, and those waypoints are still to walk.
                    const CellPos w = mover->path[mover->next];
                    const float rx = static_cast<float>(w.x) + 0.5f - t.x0;
                    const float ry = static_cast<float>(w.y) + 0.5f - t.y0;
                    const float along = (rx * vdx + ry * vdy) / vlen;
                    const float aside = std::fabs(rx * vdy - ry * vdx) / vlen;
                    if (along < -0.5f || along > vlen + 0.1f || aside > 0.8f) {
                        break;
                    }
                    ++mover->next;
                }
            }
        }
        if (t.kind == TraverseKind::Vault) {
            // It keeps its pace: the run goes on.
            const float dx = t.x1 - t.x0;
            const float dy = t.y1 - t.y0;
            const float len = std::sqrt(dx * dx + dy * dy);
            mover->vx = len > 1.0e-5f ? dx / len * t.speed : 0.0f;
            mover->vy = len > 1.0e-5f ? dy / len * t.speed : 0.0f;
        } else {
            mover->vx = 0.0f;
            mover->vy = 0.0f;
        }
    }
}

void ParkourSystem::advance(Entity pawn, Traverse& t, int64_t now) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    // Knocked down, stunned or downed on the way: off the face, down to whatever is below.
    const bool hurt = health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn);
    if (hurt && (t.kind == TraverseKind::Climb || t.kind == TraverseKind::Mantle || t.kind == TraverseKind::Vault ||
                 t.kind == TraverseKind::WallRun || t.kind == TraverseKind::HangDown || t.kind == TraverseKind::HangUp ||
                 t.kind == TraverseKind::DownFace || t.kind == TraverseKind::Jet)) {
        const float dx = t.x1 - t.x0;
        const float dy = t.y1 - t.y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        const float ux = len > 1.0e-5f ? -dx / len : 0.0f;
        const float uy = len > 1.0e-5f ? -dy / len : 0.0f;
        const float x = pos.x;
        const float y = pos.y;
        const float z = t.zNow;
        reg.remove<Traverse>(pawn);
        if (!startDrop(pawn, x, y, z, pos.level, ux, uy, 0.0f, now, true)) {
            Traverse end = t;
            end.x1 = t.x0;
            end.y1 = t.y0;
            end.z1 = t.z0;
            end.level1 = pos.level;
            end.perchAtEnd = reg.all_of<Perch>(pawn);
            finish(pawn, end);
        }
        return;
    }
    // Climbing eats stamina while it rises; out of it, the climber lets go (sneed: "runs out, you fall").
    if (t.kind == TraverseKind::Climb && t.done < t.catchSteps + t.loopSteps && t.staminaPerStep > 0.0f && melee_.souls().enabled) {
        if (melee_.stamina(pawn) <= 0.0f && t.done > 0) {
            const float dx = t.x1 - t.x0;
            const float dy = t.y1 - t.y0;
            const float len = std::sqrt(dx * dx + dy * dy);
            const float ux = len > 1.0e-5f ? -dx / len : 0.0f;
            const float uy = len > 1.0e-5f ? -dy / len : 0.0f;
            const float x = pos.x;
            const float y = pos.y;
            const float z = t.zNow;
            const int level = pos.level;
            reg.remove<Traverse>(pawn);
            startDrop(pawn, x, y, z, level, ux, uy, 0.0f, now, true);
            return;
        }
        melee_.spendStamina(pawn, t.staminaPerStep);
    }
    ++t.done;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    traversePoint(t, t.done, x, y, z);
    if (t.kind == TraverseKind::Vault || t.kind == TraverseKind::Slide || t.kind == TraverseKind::Skid) {
        z = map_.heightAt(x, y, pos.level);
    }
    pos.x = x;
    pos.y = y;
    t.zNow = z;
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        float px = 0.0f;
        float py = 0.0f;
        float pz = 0.0f;
        traversePoint(t, t.done - 1, px, py, pz);
        mover->vx = x - px;
        mover->vy = y - py;
    }
    if (t.done < t.steps) {
        return;
    }
    const Traverse ended = t;
    if (ended.kind == TraverseKind::Drop) {
        if (Perch* perch = reg.try_get<Perch>(pawn)) {
            (void)perch;
            reg.remove<Perch>(pawn);
        }
        finish(pawn, ended);
        if (ended.landing == LandingKind::Hard && hardLanding_) {
            // Too far to roll it off: flat on the ground, hurt, then the slow get-up (the Sim's knock-down).
            reg.remove<Traverse>(pawn);
            const float hx = ended.x1 - ended.x0;
            const float hy = ended.y1 - ended.y0;
            const float hl = std::sqrt(hx * hx + hy * hy);
            ++hardLandings_;
            hardLanding_(pawn, std::max(0.0f, ended.topZ - ended.z1), hl > 1.0e-4f ? hx / hl : 0.0f, hl > 1.0e-4f ? hy / hl : 0.0f);
            return;
        }
        if (ended.landing != LandingKind::Light) {
            Traverse copy = ended;
            startLand(pawn, copy, now);  // replaces the Drop
            return;
        }
    } else if (ended.kind == TraverseKind::Jet) {
        finish(pawn, ended);
        Traverse copy = ended;
        copy.landing = LandingKind::Crouch;
        startLand(pawn, copy, now);  // replaces the Jet
        return;
    } else if (ended.kind == TraverseKind::HangDown) {
        finish(pawn, ended);
        reg.remove<Traverse>(pawn);
        reg.emplace_or_replace<Hang>(pawn, Hang{ended.topZ, ended.fx, ended.fy, ended.freeHang, 0.0f, now});
        return;
    } else {
        finish(pawn, ended);
    }
    reg.remove<Traverse>(pawn);
}

void ParkourSystem::step(int64_t now) {
    now_ = now;
    if (!rules_.enabled) {
        return;
    }
    entt::registry& reg = things_.registry();
    // Moves under way.
    order_.clear();
    for (const Entity pawn : reg.view<Traverse, Position>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (Traverse* t = reg.try_get<Traverse>(pawn)) {
            if (t->started < now) {  // a move started this step (by a command) waits for the next
                advance(pawn, *t, now);
            }
        }
    }
    // Hanging from edges.
    order_.clear();
    for (const Entity pawn : reg.view<Hang, Position>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (Hang* hang = reg.try_get<Hang>(pawn)) {
            hangStep(pawn, *hang, now);
        }
    }
    // Runners turning back hard skid (AI pawns; the player's in directMove).
    watchSkids(now);
    // Wall climbs on links (MovementSystem climbs them): stamina while rising; out of it, they let go.
    if (melee_.souls().enabled) {
        order_.clear();
        for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
            if (mover.climbing(pos.level) && mover.path[mover.next].level > pos.level) {
                order_.push_back(pawn);
            }
        }
        std::sort(order_.begin(), order_.end());
        for (const Entity pawn : order_) {
            Mover& mover = reg.get<Mover>(pawn);
            const Position pos = reg.get<Position>(pawn);
            const LevelLink* link = map_.levelLinkBetween(cellOf(pos), mover.path[mover.next]);
            if (link == nullptr || !link->wall || link->length <= 0.0f) {
                continue;
            }
            const float along = std::clamp(mover.climbed / link->length, 0.0f, 1.0f);
            if (along >= 0.8f) {
                continue;  // over the top: the pull up is free
            }
            if (melee_.stamina(pawn) <= 0.0f && mover.climbed > 0.0f) {
                const float z = map_.heightAt(pos.x, pos.y, pos.level) + Map::kLevelHeightM * along / 0.8f;
                const CellPos to = mover.path[mover.next];
                const float ox = pos.x - (static_cast<float>(to.x) + 0.5f);
                const float oy = pos.y - (static_cast<float>(to.y) + 0.5f);
                const float ol = std::sqrt(ox * ox + oy * oy);
                mover.path.clear();
                mover.next = 0;
                mover.gaveUp = true;
                mover.climbed = 0.0f;
                startDrop(pawn, pos.x, pos.y, z, pos.level, ol > 1.0e-4f ? ox / ol : 0.0f, ol > 1.0e-4f ? oy / ol : 0.0f, 0.0f, now,
                          true);
                continue;
            }
            const float rate = mover.pace * link->speedFactor * mover.climbFactor;  // metres along the link a step
            melee_.spendStamina(pawn, rate / link->length * Map::kLevelHeightM * rules_.climbStaminaPerM);
        }
    }
    // Walkers about to cross something low vault it; one held at furniture its path crosses clambers over it (people only:
    // animals and mechs path round furniture, Pathfinder::request's vaults).
    order_.clear();
    for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
        const float v2 = mover.vx * mover.vx + mover.vy * mover.vy;
        if (v2 >= (rules_.vaultMinSpeed / kParkourStepsPerSecond) * (rules_.vaultMinSpeed / kParkourStepsPerSecond) ||
            (!mover.arrived() && map_.solids().any(pos.level))) {
            order_.push_back(pawn);
        }
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (reg.any_of<Traverse, Perch, Hang, KnockedDown, Stunned, BodyMotion>(pawn) || health_.incapacitated(pawn)) {
            continue;
        }
        const Thing* thing = reg.try_get<Thing>(pawn);
        if (thing == nullptr || !thing->def.valid() || things_.defs().get(thing->def).text("race.intelligence") != "Humanlike") {
            continue;
        }
        const Position pos = reg.get<Position>(pawn);
        const Mover& mover = reg.get<Mover>(pawn);
        if (mover.climbing(pos.level)) {
            continue;
        }
        const float speed = std::sqrt(mover.vx * mover.vx + mover.vy * mover.vy);
        if (speed >= rules_.vaultMinSpeed / kParkourStepsPerSecond) {
            if (startVault(pawn, pos, mover.vx / speed, mover.vy / speed, speed, now, reg.all_of<PlayerControl>(pawn))) {
                continue;
            }
        }
        // Held (slowed to a crawl) with its next waypoint across furniture: over it.
        if (reg.all_of<PlayerControl>(pawn) || mover.arrived() || mover.next >= mover.path.size() ||
            speed > rules_.clamberBelowSpeed / kParkourStepsPerSecond) {
            continue;
        }
        // Aimed at the first waypoint past the furniture (the path goes straight over it), not at the furniture's own
        // cell: aiming at the table's middle from beside it landed on the stool past its corner, so it never went over.
        size_t past = mover.next;
        while (past + 1 < mover.path.size() && mover.path[past].level == pos.level && map_.solids().cellState(mover.path[past]) == SolidCell::Full) {
            ++past;
        }
        const CellPos way = mover.path[past];
        const float wx = static_cast<float>(way.x) + 0.5f - pos.x;
        const float wy = static_cast<float>(way.y) + 0.5f - pos.y;
        const float wl = std::sqrt(wx * wx + wy * wy);
        if (way.level == pos.level && wl > 1.0e-3f) {
            startClamber(pawn, pos, wx / wl, wy / wl, mover.pace, now);
        }
    }
    // A body left standing on a top that nobody controls gets down.
    order_.clear();
    for (const Entity pawn : reg.view<Perch>()) {
        if (!reg.all_of<PlayerControl>(pawn) && !reg.all_of<Traverse>(pawn)) {
            order_.push_back(pawn);
        }
    }
    for (const Entity pawn : reg.view<Hang>()) {
        if (!reg.all_of<PlayerControl>(pawn)) {
            order_.push_back(pawn);
        }
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (reg.all_of<Hang>(pawn)) {
            letGoOfHang(pawn, now);
        } else {
            release(pawn);
        }
    }
}

void ParkourSystem::hash(StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const Entity pawn : reg.view<Traverse>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const Traverse& t = reg.get<Traverse>(pawn);
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(static_cast<int>(t.kind));
        h.add(t.x1);
        h.add(t.y1);
        h.add(t.z1);
        h.add(t.steps);
        h.add(t.done);
        if (static_cast<int>(t.kind) > static_cast<int>(TraverseKind::Land) || t.runUp) {
            h.add(t.side);
            h.add(t.fx);
            h.add(t.fy);
        }
    }
    pawns.clear();
    for (const Entity pawn : reg.view<Perch>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(reg.get<Perch>(pawn).z);
    }
    pawns.clear();
    for (const Entity pawn : reg.view<Hang>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const Hang& hang = reg.get<Hang>(pawn);
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(hang.edgeZ);
        h.add(hang.fx);
        h.add(hang.fy);
    }
    pawns.clear();
    for (const Entity pawn : reg.view<RunMemory>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const RunMemory& m = reg.get<RunMemory>(pawn);
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(m.vx);
        h.add(m.vy);
        h.add(static_cast<uint32_t>(m.steps));
        h.add(static_cast<uint32_t>(m.slow));
    }
}

}  // namespace colony
