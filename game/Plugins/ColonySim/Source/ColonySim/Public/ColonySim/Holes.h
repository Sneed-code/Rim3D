#pragma once

// Where a building was struck, so Unreal can knock holes and chips out of it where the shots, blows and blasts landed
// (sneed 2026-12-14, docs/design/wall-holes.md). The sim only keeps the log: where each hit landed, how hard, and the
// hit points the building had just before it. Unreal turns the log into missing pieces; nothing in the rules reads it.
//
// Repair undoes it in reverse: a hit shows as much of its damage as the building is still down from the hit points it
// had before that hit, so as repair puts hit points back the newest hole closes first, then the one before it.

#include <algorithm>
#include <cstdint>
#include <vector>

#include <entt/entity/registry.hpp>

#include "ColonySim/Entity.h"

namespace colony {

enum class HoleKind : uint8_t {
    Shot = 0,   // a bullet, arrow or bolt: a chip on the face it hit, through the wall if it hits hard enough
    Blow = 1,   // a melee blow: a wide shallow bite out of the face
    Blast = 2,  // a blast: a crater from the side nearest the blast, through the wall if strong enough
};

struct HoleHit {
    float x = 0.0f;  // where it landed, metres (the map's frame; z the absolute height, as Position)
    float y = 0.0f;
    float z = 0.0f;
    int hpBefore = 0;  // the building's hit points just before the hit
    int damage = 0;    // the hit points the hit took (never more than it had)
    HoleKind kind = HoleKind::Shot;
};

// On a building that has been struck: its hits, oldest first.
struct BuildingHoles {
    std::vector<HoleHit> hits;
};

namespace Holes {

// A building keeps this many hits; past that the two oldest are merged into one (the bigger one's place).
inline constexpr std::size_t kMaxHits = 40;

// How much of a hit still shows with the building at `hpNow`: repair closes the newest holes first.
inline int shown(const HoleHit& hit, int hpNow) {
    return std::clamp(hit.hpBefore - hpNow, 0, hit.damage);
}

// Logs a hit on `building` that took `damage` hit points from `hpBefore`. Nothing for no damage.
inline void note(entt::registry& reg, Entity building, float x, float y, float z, int hpBefore, int damage, HoleKind kind) {
    if (!reg.valid(building)) {
        return;
    }
    const int took = std::min(damage, hpBefore);
    if (took <= 0) {
        return;
    }
    BuildingHoles& holes = reg.get_or_emplace<BuildingHoles>(building);
    holes.hits.push_back(HoleHit{x, y, z, hpBefore, took, kind});
    if (holes.hits.size() > kMaxHits) {
        HoleHit& a = holes.hits[0];
        const HoleHit& b = holes.hits[1];
        if (b.damage > a.damage) {
            a.x = b.x;
            a.y = b.y;
            a.z = b.z;
            a.kind = b.kind;
        }
        a.hpBefore = std::max(a.hpBefore, b.hpBefore);
        a.damage += b.damage;
        holes.hits.erase(holes.hits.begin() + 1);
    }
}

// After repair: drops the hits fully mended (the building is back to the hit points it had before them), and the
// whole log once the building is whole.
inline void trim(entt::registry& reg, Entity building, int hpNow, int hpMax) {
    BuildingHoles* holes = reg.valid(building) ? reg.try_get<BuildingHoles>(building) : nullptr;
    if (holes == nullptr) {
        return;
    }
    while (!holes->hits.empty() && shown(holes->hits.back(), hpNow) <= 0) {
        holes->hits.pop_back();
    }
    if (holes->hits.empty() || hpNow >= hpMax) {
        reg.remove<BuildingHoles>(building);
    }
}

}  // namespace Holes
}  // namespace colony
