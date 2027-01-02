// Parkour's later moves (docs/design/parkour.md "More moves", sneed 2026-11-29): wall runs, running up a wall,
// slides, skids, hanging from an edge (shimmy, pull up, climb down, let go).

#include "ColonySim/FrostNova.h"
#include "ColonySim/Parkour.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kPkmStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);

int pkmSteps(float seconds) {
    return std::max(1, static_cast<int>(std::lround(seconds * kPkmStepsPerSecond)));
}

bool pkmHumanlike(const Things& things, Entity pawn) {
    const Thing* thing = things.registry().try_get<Thing>(pawn);
    return thing != nullptr && thing->def.valid() && things.defs().get(thing->def).text("race.intelligence") == "Humanlike";
}

}  // namespace

bool parkourLadder(const Things& things, Entity building) {
    const entt::registry& reg = things.registry();
    const Thing* t = reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    return t != nullptr && t->def.valid() && things.defs().get(t->def).flag("building.climb.ladder", false);
}

float ParkourSystem::clearAhead(float x, float y, int level, float ux, float uy, float most, Entity self) const {
    const entt::registry& reg = things_.registry();
    float reached = 0.0f;
    for (float s = 0.05f; s <= most + 1.0e-4f; s += 0.05f) {
        const float px = x + ux * s;
        const float py = y + uy * s;
        const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), level};
        float top = 0.0f;
        if (!map_.inBounds(c) || !map_.walkable(c) || vaultable(c, top) || !pawnFitsAt(map_, px, py, kPawnRadius, level) ||
            !clearOfTrunks(map_, px, py, kTrunkBodyRadius, level)) {
            break;
        }
        bool body = false;
        for (const auto [other, opos, omover] : reg.view<const Position, const Mover>().each()) {
            (void)omover;
            if (other == self || opos.level != level || health_.incapacitated(other)) {
                continue;
            }
            const float ox = opos.x - px;
            const float oy = opos.y - py;
            // Only bodies ahead of where it already is: one it starts beside doesn't stop it.
            if (ox * ox + oy * oy < (kPawnRadius * 1.6f) * (kPawnRadius * 1.6f) && ox * ux + oy * uy > 0.0f) {
                body = true;
                break;
            }
        }
        if (body) {
            break;
        }
        reached = s;
    }
    return reached;
}

bool ParkourSystem::startWallRun(Entity pawn, const Position& pos, float ux, float uy, float speed, int nx, int ny,
                                 int64_t now) {
    const float cosA = ux * static_cast<float>(nx) + uy * static_cast<float>(ny);
    float tx = ux - static_cast<float>(nx) * cosA;
    float ty = uy - static_cast<float>(ny) * cosA;
    const float tl = std::sqrt(tx * tx + ty * ty);
    if (tl < 1.0e-4f) {
        return false;
    }
    tx /= tl;
    ty /= tl;
    if (melee_.souls().enabled && melee_.stamina(pawn) < rules_.wallRunStamina * 0.5f) {
        return false;
    }
    const int level = pos.level;
    const float z0 = map_.heightAt(pos.x, pos.y, level);
    if (things_.registry().all_of<Perch>(pawn) || (level != 0 && !map_.walkable(cellOf(pos)))) {
        return false;
    }
    // The run's line: just off the face (a sprint can be stopped a long step short of it; the run closes the gap).
    const CellPos here = cellOf(pos);
    const float gap = nx > 0 ? static_cast<float>(here.x + 1) - pos.x
                      : nx < 0 ? pos.x - static_cast<float>(here.x)
                      : ny > 0 ? static_cast<float>(here.y + 1) - pos.y
                               : pos.y - static_cast<float>(here.y);
    const float in = std::max(0.0f, gap - (kPawnRadius + 0.03f));
    const float sx0 = pos.x + static_cast<float>(nx) * in;
    const float sy0 = pos.y + static_cast<float>(ny) * in;
    // Along the face for as long as it stays a tall face beside a clear way, at most wallRunLengthM.
    float length = 0.0f;
    for (float s = 0.1f; s <= rules_.wallRunLengthM + 1.0e-4f; s += 0.1f) {
        const float px = sx0 + tx * s;
        const float py = sy0 + ty * s;
        const CellPos body{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), level};
        const float fpx = px + static_cast<float>(nx) * (kPawnRadius + 0.2f);
        const float fpy = py + static_cast<float>(ny) * (kPawnRadius + 0.2f);
        const CellPos face{static_cast<int>(std::floor(fpx)), static_cast<int>(std::floor(fpy)), level};
        float top = 0.0f;
        if (!map_.inBounds(body) || !map_.walkable(body) || vaultable(body, top) ||
            !pawnFitsAt(map_, px, py, kPawnRadius, level) || !clearOfTrunks(map_, px, py, kTrunkBodyRadius, level) ||
            std::fabs(map_.heightAt(px, py, level) - z0) > rules_.stepDownM) {
            break;
        }
        if (face == body) {
            break;  // the face ended (a corner)
        }
        const ParkourColumn col = column(face.x, face.y, level);
        if (col.kind != ParkourColumn::Kind::Surface || col.z - z0 < rules_.climbMinM) {
            break;
        }
        length = s;
    }
    if (length < rules_.wallRunLengthM * 0.5f) {
        return false;
    }
    // The kick off it: out from the face, onto ground it can stand on (shorter if that is blocked).
    float kick = rules_.wallRunKickM;
    const float ex = sx0 + tx * length;
    const float ey = sy0 + ty * length;
    float x1 = ex;
    float y1 = ey;
    bool landed = false;
    for (; kick >= 0.15f; kick -= 0.15f) {
        x1 = ex - static_cast<float>(nx) * kick;
        y1 = ey - static_cast<float>(ny) * kick;
        const CellPos c{static_cast<int>(std::floor(x1)), static_cast<int>(std::floor(y1)), level};
        float top = 0.0f;
        if (map_.inBounds(c) && map_.walkable(c) && !vaultable(c, top) && pawnFitsAt(map_, x1, y1, kPawnRadius, level) &&
            clearOfTrunks(map_, x1, y1, kTrunkBodyRadius, level) && std::fabs(map_.heightAt(x1, y1, level) - z0) <= rules_.stepDownM) {
            landed = true;
            break;
        }
    }
    if (!landed) {
        return false;
    }
    Traverse t;
    t.kind = TraverseKind::WallRun;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = z0;
    t.x1 = x1;
    t.y1 = y1;
    t.z1 = map_.heightAt(x1, y1, level);
    t.level1 = level;
    t.edge = length;
    t.edgeFar = kick;
    t.topZ = z0 + rules_.wallRunRiseM;
    t.speed = speed;
    t.fx = tx;
    t.fy = ty;
    // The face on its right when (nx, ny) is its right, (-ty, tx).
    t.side = (-ty * static_cast<float>(nx) + tx * static_cast<float>(ny)) > 0.0f ? 1 : -1;
    t.steps = pkmSteps(rules_.wallRunSeconds * std::clamp(length / rules_.wallRunLengthM, 0.6f, 1.0f));
    t.started = now;
    t.zNow = z0;
    things_.registry().emplace_or_replace<Traverse>(pawn, t);
    melee_.spendStamina(pawn, rules_.wallRunStamina);
    ++wallRuns_;
    return true;
}

bool ParkourSystem::startSlide(Entity pawn, const Position& pos, float ux, float uy, float speed, TraverseKind kind,
                               int64_t now) {
    const bool skid = kind == TraverseKind::Skid;
    const float full = skid ? rules_.skidDistanceM : rules_.slideDistanceM;
    const float seconds = skid ? rules_.skidSeconds : rules_.slideSeconds;
    const float free = clearAhead(pos.x, pos.y, pos.level, ux, uy, full, pawn);
    if (free < (skid ? 0.1f : 0.4f)) {
        return false;  // already against it: nothing to slide through
    }
    Traverse t;
    t.kind = kind;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = map_.heightAt(pos.x, pos.y, pos.level);
    t.x1 = pos.x + ux * free;
    t.y1 = pos.y + uy * free;
    t.z1 = map_.heightAt(t.x1, t.y1, pos.level);
    t.level1 = pos.level;
    t.speed = speed;
    t.edge = full;
    t.bumped = free < full - 0.06f;
    // Slowing down evenly: the way gone after a share `a` of the whole slide is full * (1 - (1 - a)^2). Stopped short,
    // it ends at the share where that reaches `free`, and stumbles (a crouched landing).
    const int fullSteps = pkmSteps(seconds);
    t.loopSteps = fullSteps;
    const float share = t.bumped ? 1.0f - std::sqrt(std::max(0.0f, 1.0f - free / full)) : 1.0f;
    t.steps = std::max(2, static_cast<int>(std::lround(static_cast<float>(fullSteps) * share)));
    if (t.bumped) {
        // Stopped short, it stumbles there (a crouched landing's time) as part of the slide itself: its own clip gets up,
        // where a separate landing's clip popped the body back by the slide's whole travel (PC smoke round 4: 4.8 m).
        t.steps += pkmSteps(rules_.crouchLandSeconds);
    }
    t.landing = t.bumped ? LandingKind::Crouch : LandingKind::Light;
    t.started = now;
    t.zNow = t.z0;
    things_.registry().emplace_or_replace<Traverse>(pawn, t);
    if (skid) {
        ++skids_;
    } else {
        melee_.spendStamina(pawn, rules_.slideStamina);
        ++slides_;
    }
    return true;
}

bool ParkourSystem::slide(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Mover>(pawn)) {
        error = "no such pawn";
        return false;
    }
    if (reg.any_of<Traverse, Hang, Perch, KnockedDown, Stunned, FeetHeld>(pawn) || health_.incapacitated(pawn)) {
        error = "that pawn can't slide now";
        return false;
    }
    // Its run: this step's move, or (no move came yet this step) the sprint it was on.
    const Mover& mover = reg.get<Mover>(pawn);
    float vx = mover.vx;
    float vy = mover.vy;
    if (const RunMemory* memory = reg.try_get<RunMemory>(pawn); memory != nullptr && vx * vx + vy * vy < memory->vx * memory->vx + memory->vy * memory->vy) {
        vx = memory->vx;
        vy = memory->vy;
    }
    const float speed = std::sqrt(vx * vx + vy * vy);
    if (speed * kPkmStepsPerSecond < rules_.slideMinSpeed) {
        error = "too slow to slide (sprint first)";
        return false;
    }
    if (melee_.souls().enabled && melee_.stamina(pawn) <= 0.0f) {
        error = "out of stamina";
        return false;
    }
    if (!startSlide(pawn, reg.get<Position>(pawn), vx / speed, vy / speed, speed, TraverseKind::Slide, now_ + 1)) {
        error = "something solid is right in front";
        return false;
    }
    // A command's move begins at the next step (step() skips moves started this step); mark it so.
    reg.get<Traverse>(pawn).started = now_;
    return true;
}

bool ParkourSystem::startHangDown(Entity pawn, const Position& pos, float fromZ, float ux, float uy, int64_t now) {
    // The edge it lowers itself over: the side of its cell the walk crosses first.
    int nx = 0;
    int ny = 0;
    if (std::fabs(ux) >= std::fabs(uy)) {
        nx = ux > 0.0f ? 1 : -1;
    } else {
        ny = uy > 0.0f ? 1 : -1;
    }
    const CellPos here = cellOf(pos);
    const CellPos out{here.x + nx, here.y + ny, pos.level};
    if (!map_.inBounds(out)) {
        return false;
    }
    const ParkourColumn col = column(out.x, out.y, pos.level);
    if (col.kind != ParkourColumn::Kind::Drop) {
        return false;
    }
    // On the edge line, its body just out over it.
    float bx = pos.x;
    float by = pos.y;
    if (nx != 0) {
        bx = static_cast<float>(nx > 0 ? here.x + 1 : here.x) + static_cast<float>(nx) * rules_.faceGapM;
        by = std::clamp(pos.y, static_cast<float>(here.y) + 0.3f, static_cast<float>(here.y) + 0.7f);
    } else {
        by = static_cast<float>(ny > 0 ? here.y + 1 : here.y) + static_cast<float>(ny) * rules_.faceGapM;
        bx = std::clamp(pos.x, static_cast<float>(here.x) + 0.3f, static_cast<float>(here.x) + 0.7f);
    }
    int lv = 0;
    float groundZ = 0.0f;
    bool floor = true;
    if (!surfaceBelow(bx, by, fromZ - 0.3f, lv, groundZ, floor) || fromZ - groundZ < rules_.climbMinM) {
        return false;  // a short drop is just stepped off
    }
    const CellPos under{here.x, here.y, pos.level - 1};
    const bool braced = pos.level >= 1 && (tallBlocker(under) || (under.level == 0 && map_.terrain(under) == Terrain::Rock));
    Traverse t;
    t.kind = TraverseKind::HangDown;
    t.x0 = pos.x;
    t.y0 = pos.y;
    t.z0 = fromZ;
    t.x1 = bx;
    t.y1 = by;
    t.z1 = fromZ - rules_.hangM;
    t.level1 = pos.level;
    t.topZ = fromZ;
    t.fx = static_cast<float>(-nx);
    t.fy = static_cast<float>(-ny);
    t.freeHang = !braced;
    t.steps = pkmSteps(rules_.hangDownSeconds);
    t.started = now;
    t.zNow = fromZ;
    things_.registry().emplace_or_replace<Traverse>(pawn, t);
    ++hangs_;
    return true;
}

bool ParkourSystem::hanging(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return false;
    }
    if (reg.all_of<Hang>(pawn)) {
        return true;
    }
    const Traverse* t = reg.try_get<Traverse>(pawn);
    return t != nullptr && (t->kind == TraverseKind::HangDown || t->kind == TraverseKind::HangUp || t->kind == TraverseKind::DownFace);
}

void ParkourSystem::letGoOfHang(Entity pawn, int64_t now) {
    entt::registry& reg = things_.registry();
    const Hang* hang = reg.try_get<Hang>(pawn);
    if (hang == nullptr) {
        return;
    }
    const Hang h = *hang;
    const Position pos = reg.get<Position>(pawn);
    reg.remove<Hang>(pawn);
    // Straight down off the face (a little out from it), landing by the height.
    if (!startDrop(pawn, pos.x, pos.y, h.edgeZ - rules_.hangM, pos.level, -h.fx, -h.fy, 0.0f, now, true)) {
        // Nowhere to land out from the face: down where it is.
        int lv = 0;
        float z = 0.0f;
        bool floor = true;
        if (surfaceBelow(pos.x, pos.y, h.edgeZ, lv, z, floor)) {
            Position& p = reg.get<Position>(pawn);
            p.level = lv;
            if (!floor) {
                reg.emplace_or_replace<Perch>(pawn, Perch{z});
            }
        }
    }
}

bool ParkourSystem::hangMove(Entity pawn, float dx, float dy) {
    entt::registry& reg = things_.registry();
    Hang* hang = reg.try_get<Hang>(pawn);
    if (hang == nullptr) {
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.2f / kPkmStepsPerSecond) {
        return true;  // hanging still
    }
    const float ux = dx / len;
    const float uy = dy / len;
    const float toward = ux * hang->fx + uy * hang->fy;
    const CellPos faceCell{static_cast<int>(std::floor(pos.x + hang->fx * (rules_.faceGapM + 0.2f))),
                           static_cast<int>(std::floor(pos.y + hang->fy * (rules_.faceGapM + 0.2f))), pos.level};
    if (toward > 0.6f) {
        // Pull up onto the top.
        const ParkourColumn col = column(faceCell.x, faceCell.y, pos.level);
        if (col.kind != ParkourColumn::Kind::Surface || col.level != pos.level || std::fabs(col.z - hang->edgeZ) > 0.3f) {
            return true;
        }
        const float x1 = pos.x + hang->fx * (rules_.faceGapM + 0.5f);
        const float y1 = pos.y + hang->fy * (rules_.faceGapM + 0.5f);
        if (col.floor && !pawnFitsAt(map_, x1, y1, kPawnRadius * 0.5f, pos.level)) {
            return true;
        }
        Traverse t;
        t.kind = TraverseKind::HangUp;
        t.x0 = pos.x;
        t.y0 = pos.y;
        t.z0 = hang->edgeZ - rules_.hangM;
        t.x1 = x1;
        t.y1 = y1;
        t.z1 = col.floor ? map_.heightAt(x1, y1, pos.level) : col.z;
        t.level1 = pos.level;
        t.perchAtEnd = !col.floor;
        t.topZ = hang->edgeZ;
        t.fx = hang->fx;
        t.fy = hang->fy;
        t.freeHang = hang->freeHang;
        t.steps = pkmSteps(rules_.hangUpSeconds);
        t.started = now_;
        t.zNow = t.z0;
        reg.remove<Hang>(pawn);
        reg.emplace_or_replace<Traverse>(pawn, t);
        return true;
    }
    if (toward < -0.6f) {
        // Down: hand over hand down a face to the ground, or let go where nothing is under the edge.
        const float feet = hang->edgeZ - rules_.hangM;
        int lv = 0;
        float groundZ = 0.0f;
        bool floor = true;
        if (hang->freeHang || !surfaceBelow(pos.x, pos.y, feet, lv, groundZ, floor)) {
            letGoOfHang(pawn, now_);
            return true;
        }
        Traverse t;
        t.kind = TraverseKind::DownFace;
        t.x0 = pos.x;
        t.y0 = pos.y;
        t.z0 = feet;
        t.x1 = pos.x - hang->fx * 0.05f;
        t.y1 = pos.y - hang->fy * 0.05f;
        t.z1 = groundZ;
        t.level1 = lv;
        t.perchAtEnd = !floor;
        t.topZ = hang->edgeZ;
        t.fx = hang->fx;
        t.fy = hang->fy;
        t.steps = pkmSteps(std::max(0.2f, feet - groundZ) / rules_.downClimbSpeed);
        t.started = now_;
        t.zNow = feet;
        reg.remove<Hang>(pawn);
        reg.emplace_or_replace<Traverse>(pawn, t);
        return true;
    }
    // Sideways along the edge, while the edge goes on and nothing stands in the way.
    const float rx = -hang->fy;
    const float ry = hang->fx;
    const float most = rules_.shimmySpeed / kPkmStepsPerSecond;
    const float along = std::clamp(dx * rx + dy * ry, -most, most);
    const float nx = pos.x + rx * along;
    const float ny = pos.y + ry * along;
    const float lead = along > 0.0f ? kPawnRadius : -kPawnRadius;  // the hand reaching ahead must find edge too
    const CellPos ahead{static_cast<int>(std::floor(nx + rx * lead + hang->fx * (rules_.faceGapM + 0.2f))),
                        static_cast<int>(std::floor(ny + ry * lead + hang->fy * (rules_.faceGapM + 0.2f))), pos.level};
    const CellPos bodyAhead{static_cast<int>(std::floor(nx + rx * lead)), static_cast<int>(std::floor(ny + ry * lead)), pos.level};
    const ParkourColumn col = column(ahead.x, ahead.y, pos.level);
    const ParkourColumn bodyCol = column(bodyAhead.x, bodyAhead.y, pos.level);
    if (col.kind != ParkourColumn::Kind::Surface || col.level != pos.level || std::fabs(col.z - hang->edgeZ) > 0.25f ||
        bodyCol.kind != ParkourColumn::Kind::Drop) {
        hang->shimmy = 0.0f;
        return true;  // the end of the edge, or something in the way
    }
    pos.x = nx;
    pos.y = ny;
    mover.vx = rx * along;
    mover.vy = ry * along;
    hang->shimmy = along;
    return true;
}

void ParkourSystem::hangStep(Entity pawn, Hang& hang, int64_t now) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    const bool hurt = health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn);
    // The edge must still be there (a wall knocked down under the hands lets go).
    const CellPos faceCell{static_cast<int>(std::floor(pos.x + hang.fx * (rules_.faceGapM + 0.2f))),
                           static_cast<int>(std::floor(pos.y + hang.fy * (rules_.faceGapM + 0.2f))), pos.level};
    const ParkourColumn col = column(faceCell.x, faceCell.y, pos.level);
    const bool edge = col.kind == ParkourColumn::Kind::Surface && std::fabs(col.z - hang.edgeZ) <= 0.3f;
    if (melee_.souls().enabled) {
        melee_.spendStamina(pawn, rules_.hangStaminaPerSecond / kPkmStepsPerSecond);
    }
    const bool spent = melee_.souls().enabled && melee_.stamina(pawn) <= 0.0f;
    if (hurt || !edge || spent) {
        letGoOfHang(pawn, now);
        return;
    }
    // The shimmy shows for the step it was made in.
    if (std::fabs(reg.get<Mover>(pawn).vx) + std::fabs(reg.get<Mover>(pawn).vy) < 1.0e-6f) {
        hang.shimmy = 0.0f;
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

void ParkourSystem::watchSkids(int64_t now) {
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
        (void)pos;
        (void)mover;
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    const float minStep = rules_.skidMinSpeed / kPkmStepsPerSecond;
    for (const Entity pawn : order_) {
        const Mover& mover = reg.get<Mover>(pawn);
        const float v2 = mover.vx * mover.vx + mover.vy * mover.vy;
        RunMemory* memory = reg.try_get<RunMemory>(pawn);
        const bool free = !reg.any_of<Traverse, Hang, Perch, KnockedDown, Stunned, BodyMotion, PlayerControl>(pawn) &&
                          !health_.incapacitated(pawn) && !mover.climbing(reg.get<Position>(pawn).level);
        if (memory != nullptr && free) {
            const float m2 = memory->vx * memory->vx + memory->vy * memory->vy;
            const float m = std::sqrt(m2);
            const float v = std::sqrt(v2);
            // Turned back hard (an AI's way flipping round while it runs).
            if (v > 0.5f / kPkmStepsPerSecond && memory->steps >= pkmSteps(rules_.skidRunSeconds) &&
                (mover.vx * memory->vx + mover.vy * memory->vy) / (v * m) < rules_.skidCos &&
                pkmHumanlike(things_, pawn)) {
                const RunMemory old = *memory;
                reg.remove<RunMemory>(pawn);
                startSlide(pawn, reg.get<Position>(pawn), old.vx / m, old.vy / m, m, TraverseKind::Skid, now);
                continue;
            }
        }
        if (v2 >= minStep * minStep && free) {
            reg.emplace_or_replace<RunMemory>(pawn, RunMemory{mover.vx, mover.vy, memory != nullptr ? memory->steps + 1 : 1});
        } else if (memory != nullptr && !reg.all_of<PlayerControl>(pawn)) {
            reg.remove<RunMemory>(pawn);
        }
    }
}

}  // namespace colony
