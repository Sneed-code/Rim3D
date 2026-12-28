#include "ColonySim/WindMeets.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kWindCeiling = 2.9f;

}  // namespace

std::vector<Entity> windNear(const Things& things, float x, float y, float far, Entity caster) {
    std::vector<Entity> near;
    for (const auto [pawn, at, posture] : things.registry().view<const Position, const Posture>().each()) {
        (void)posture;
        if (pawn != caster && std::hypot(at.x - x, at.y - y) < far) {
            near.push_back(pawn);
        }
    }
    std::sort(near.begin(), near.end());
    return near;
}

bool windMeets(const Things& things, const Map& map, const CombatSystem& combat, const WindDome& domes, Entity caster, int level0,
               const std::vector<Entity>& near, const cold::Vec& p, const cold::Vec& q, Entity last, cold::Met& met) {
    const entt::registry& reg = things.registry();
    if (q.x < 0.0f || q.y < 0.0f || q.x >= static_cast<float>(map.width()) || q.y >= static_cast<float>(map.height())) {
        met.at = p;
        met.t = 0.0f;
        met.normal = cold::Vec{0.0f, 0.0f, 1.0f};
        return true;
    }
    const float dx = q.x - p.x, dy = q.y - p.y, dz = q.z - p.z;
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d < 1.0e-5f) {
        return false;
    }
    const int level = map.hasSkyLevel() ? map.levelNear(p.x, p.y, p.z, level0) : level0;
    const TraceHit hit = combat.trace(p.x, p.y, p.z, q.x, q.y, q.z, level, last, CellPos{-1, -1, 0}, true, nullptr, true, &near);
    float t = hit.kind != ProjectileHitKind::None ? hit.t : 2.0f;
    if (hit.kind != ProjectileHitKind::None) {
        met.thing = hit.thing;
        met.pawn = hit.kind == ProjectileHitKind::Pawn;
        met.at = cold::Vec{hit.x, hit.y, hit.z};
        if (met.pawn) {
            // Round, as a body is: off its middle line.
            const Position& stands = reg.get<Position>(hit.thing);
            float nx = hit.x - stands.x, ny = hit.y - stands.y;
            const float l = std::hypot(nx, ny);
            met.normal = l > 0.02f ? cold::Vec{nx / l, ny / l, 0.0f} : cold::Vec{-dx / d, -dy / d, -dz / d};
        } else {
            TraceHit face = hit;
            face.cell.level = level;
            flungFace(map, face, dx / d, dy / d, dz / d, met.normal.x, met.normal.y, met.normal.z);
        }
    }
    const auto flat = [&](float height, bool up) {
        const float s = std::abs(dz) > 1.0e-5f ? (height - p.z) / dz : 2.0f;
        if (s >= 0.0f && s <= 1.0f && s < t && (up ? dz > 0.0f : dz < 0.0f)) {
            t = s;
            met.thing = kNoEntity;
            met.pawn = false;
            met.at = cold::Vec{p.x + dx * s, p.y + dy * s, height};
            met.normal = cold::Vec{0.0f, 0.0f, up ? -1.0f : 1.0f};
        }
    };
    const CellPos cell{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), level};
    if (map.inBounds(cell) && level != Map::kSkyLevel) {
        const float ground = map.heightAt(p.x, p.y, level);
        if (map.roof(cell) != Roof::None && p.z < ground + kWindCeiling) {
            flat(ground + kWindCeiling, true);
        }
        const float water = map.waterDepthAt(p.x, p.y, level);
        if (water > 0.03f && p.z > ground + water) {
            flat(ground + water, false);
        }
    }
    float s = 1.0f;
    if (domes && domes(p.x, p.y, p.z, q.x, q.y, q.z, caster, s) && s < t) {
        t = s;
        met.thing = kNoEntity;
        met.pawn = false;
        met.at = cold::Vec{p.x + dx * s, p.y + dy * s, p.z + dz * s};
        met.normal = cold::Vec{-dx / d, -dy / d, -dz / d};
    }
    met.t = std::min(1.0f, t);
    return t <= 1.0f;
}

}  // namespace colony
