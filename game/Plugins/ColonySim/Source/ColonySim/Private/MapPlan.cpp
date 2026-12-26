#include "ColonySim/MapPlan.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// How far each kind leans the hill, mountain and lake fields (the fields run from about 0 to 1).
struct MapPlanLean {
    float hill, mountain, lake;
};
constexpr MapPlanLean kMapPlanLeans[] = {
    {-0.90f, -0.90f, -0.90f},  // Open
    {0.42f, -0.90f, -0.90f},   // Hills
    {-0.10f, 0.80f, -0.90f},   // Range: hills still roll up to its foot
    {-0.90f, -0.90f, 0.45f},   // Lake
    {-0.60f, -0.60f, 0.0f},    // Jungle
    {-0.90f, -0.90f, -0.90f},  // Keep
};

PlanKind mapPlanKind(const std::string& name) {
    static constexpr std::pair<const char*, PlanKind> kNames[] = {{"Open", PlanKind::Open},     {"Hills", PlanKind::Hills},
                                                                  {"Range", PlanKind::Range},   {"Lake", PlanKind::Lake},
                                                                  {"Jungle", PlanKind::Jungle}, {"Keep", PlanKind::Keep}};
    for (const auto& n : kNames) {
        if (name == n.first) {
            return n.second;
        }
    }
    return PlanKind::Open;
}

// A fixed soft noise, 0 to 1, so no planned place has a drawn ellipse's edge.
float mapPlanNoise(float x, float y, uint64_t salt) {
    const float cx = std::floor(x);
    const float cy = std::floor(y);
    const auto at = [salt](int ix, int iy) {
        const uint64_t cell = (static_cast<uint64_t>(static_cast<uint32_t>(ix)) << 32) | static_cast<uint32_t>(iy);
        return static_cast<float>(splitMix64(cell ^ (salt * 0x9E3779B97F4A7C15ULL)) >> 40) / 16777216.0f;
    };
    const int ix = static_cast<int>(cx);
    const int iy = static_cast<int>(cy);
    const float fx = x - cx;
    const float fy = y - cy;
    const float u = fx * fx * (3.0f - 2.0f * fx);
    const float v = fy * fy * (3.0f - 2.0f * fy);
    const float top = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * u;
    const float low = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * u;
    return top + (low - top) * v;
}

// How far each kind's edge strays, as a share of its size.
constexpr float kMapPlanStray[] = {0.30f, 0.45f, 0.22f, 0.45f, 0.45f, 0.10f};

}  // namespace

std::shared_ptr<const MapPlan> MapPlan::read(const DefDatabase& defs, const std::string& name, int width, int height) {
    const Def* def = defs.find("MapPlans", name);
    if (def == nullptr) {
        return nullptr;
    }
    auto plan = std::make_shared<MapPlan>();
    const float size = static_cast<float>(std::max(1.0, def->number("sizeM", 1000.0)));
    const float sx = static_cast<float>(width) / size;
    const float sy = static_cast<float>(height) / size;
    for (size_t i = 0; i < def->count("areas"); ++i) {
        const std::string at = "areas." + std::to_string(i) + ".";
        const auto num = [&](const char* key, double fallback) { return static_cast<float>(def->number((at + key).c_str(), fallback)); };
        PlanArea a;
        a.name = def->text((at + "name").c_str(), "");
        a.kind = mapPlanKind(def->text((at + "kind").c_str(), "Open"));
        a.x = num("x", 0.0) * sx;
        a.y = num("y", 0.0) * sy;
        a.rx = std::max(1.0f, num("rx", 1.0) * sx);
        a.ry = std::max(1.0f, num("ry", 1.0) * sy);
        a.slope = num("slope", 0.0) * sy / sx;
        a.holds = def->text((at + "holds").c_str(), "");
        a.walled = def->flag((at + "walled").c_str(), false);
        a.soft = std::max(0.01f, num("soft", 0.4));
        plan->areas_.push_back(std::move(a));
    }
    for (size_t i = 0; i + 1 < def->count("river"); i += 2) {
        plan->river_.push_back({static_cast<float>(def->numberAt("river", i)) * sx, static_cast<float>(def->numberAt("river", i + 1)) * sy});
    }
    plan->rollM_ = static_cast<float>(def->number("rollM", 0.0)) * std::sqrt(std::min(sx, sy));  // lower on a small map, not as steep as the scale would make it
    plan->rollWide_ = std::max(20.0f, static_cast<float>(def->number("rollWideM", 150.0)) * std::min(sx, sy));
    plan->size_ = static_cast<float>(std::min(width, height));
    plan->greenTops_ = static_cast<float>(def->number("greenTops", 0.0));
    plan->hillShare = static_cast<float>(def->number("hillShare", -1.0));
    plan->mountainShare = static_cast<float>(def->number("mountainShare", -1.0));
    plan->marsh = static_cast<float>(def->number("marsh", -1.0));
    if (def->count("skyRockAt") == 2) {
        plan->skyRockX = static_cast<float>(def->numberAt("skyRockAt", 0)) * sx;
        plan->skyRockY = static_cast<float>(def->numberAt("skyRockAt", 1)) * sy;
    }
    if (def->flag("shore.on", false)) {
        const auto num = [&](const char* key, double fallback) { return static_cast<float>(def->number(key, fallback)); };
        const float scale = std::min(sx, sy);
        Shore& s = plan->shore;
        s.on = true;
        s.deg = num("shore.deg", -90.0);
        s.away = num("shore.away", 300.0) * scale;
        s.bayM = num("shore.bayM", 60.0) * scale;
        s.baySpanM = std::max(1.0f, num("shore.baySpanM", 420.0) * scale);
        s.coveM = num("shore.coveM", 18.0) * scale;
        s.coveSpanM = std::max(1.0f, num("shore.coveSpanM", 90.0) * scale);
        s.beachMinM = num("shore.beachMinM", 14.0);
        s.beachMaxM = std::max(s.beachMinM, num("shore.beachMaxM", 38.0));
        s.rockyShare = num("shore.rockyShare", 0.25);
    }
    plan->skyRocks = static_cast<float>(def->number("skyRocks", -1.0));
    return plan;
}

const PlanArea* MapPlan::area(const std::string& name) const {
    for (const PlanArea& a : areas_) {
        if (a.name == name) {
            return &a;
        }
    }
    return nullptr;
}

float MapPlan::shareIn(const PlanArea& a, float x, float y) {
    const float dx = (x - a.x) / a.rx;
    const float dy = (y - a.y - a.slope * (x - a.x)) / a.ry;
    float d = std::sqrt(dx * dx + dy * dy);
    const float stray = kMapPlanStray[static_cast<size_t>(a.kind)];
    if (d > 1.0f + a.soft + stray || d < 0.3f) {
        return d < 0.3f ? 1.0f : 0.0f;
    }
    const uint64_t salt = static_cast<uint64_t>(a.kind) + 1;
    const float own = a.x / a.rx * 7.3f;  // each place its own edge, the same on a map of any size
    const float n = 0.65f * mapPlanNoise(dx * 1.7f + 40.0f, dy * 1.7f + 40.0f + own, salt) +
                    0.35f * mapPlanNoise(dx * 4.3f + 90.0f, dy * 4.3f + 90.0f + own, salt + 10);
    d += (n - 0.5f) * 2.0f * stray;
    const float t = std::clamp(1.0f - (d - 1.0f) / a.soft, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float MapPlan::hillLean(float x, float y) const {
    float lean = 0.0f;
    for (const PlanArea& a : areas_) {
        if ((a.kind == PlanKind::Open || a.kind == PlanKind::Keep) && !a.walled) {
            continue;  // hillShareAt levels the hills there, softly
        }
        lean += kMapPlanLeans[static_cast<size_t>(a.kind)].hill * shareIn(a, x, y);
    }
    return lean;
}

float MapPlan::mountainLean(float x, float y) const {
    float lean = 0.0f;
    for (const PlanArea& a : areas_) {
        lean += kMapPlanLeans[static_cast<size_t>(a.kind)].mountain * shareIn(a, x, y);
    }
    return lean;
}

float MapPlan::lakeLean(float x, float y) const {
    float lean = 0.0f;
    for (const PlanArea& a : areas_) {
        lean += kMapPlanLeans[static_cast<size_t>(a.kind)].lake * shareIn(a, x, y);
    }
    return lean;
}

float MapPlan::openAt(float x, float y) const {
    float open = 0.0f;
    float jungle = 0.0f;
    for (const PlanArea& a : areas_) {
        if (a.kind == PlanKind::Open || a.kind == PlanKind::Keep) {
            open = std::max(open, shareIn(a, x, y));
        } else if (a.kind == PlanKind::Jungle) {
            jungle = std::max(jungle, shareIn(a, x, y));
        }
    }
    return open > 0.0f ? open : -jungle;
}

float MapPlan::rollAt(float x, float y) const {
    if (rollM_ <= 0.0f) {
        return 0.0f;
    }
    const float n = 0.7f * mapPlanNoise(x / rollWide_ + 11.0f, y / rollWide_ + 23.0f, 71) +
                    0.3f * mapPlanNoise(x / rollWide_ * 2.3f + 5.0f, y / rollWide_ * 2.3f + 3.0f, 72);
    const float t = std::clamp((n - 0.38f) / 0.42f, 0.0f, 1.0f);
    float roll = rollM_ * t * t * (3.0f - 2.0f * t);
    if (roll <= 0.0f) {
        return 0.0f;
    }
    // Eased down to nothing toward every flat place and the river.
    const float ease = 0.055f * size_;
    float level = 1.0f;
    const auto keepFlat = [&level, ease](float metresOff) {
        const float k = std::clamp(metresOff / ease, 0.0f, 1.0f);
        level = std::min(level, k * k * (3.0f - 2.0f * k));
    };
    for (const PlanArea& a : areas_) {
        if (a.kind == PlanKind::Open || a.kind == PlanKind::Keep || a.kind == PlanKind::Lake) {
            const float dx = x - a.x;
            const float dy = y - a.y - a.slope * dx;
            const float d = std::sqrt(dx * dx / (a.rx * a.rx) + dy * dy / (a.ry * a.ry));
            keepFlat((d - 1.0f - 0.5f * a.soft) * std::min(a.rx, a.ry));
        }
    }
    for (size_t i = 0; i + 1 < river_.size(); ++i) {
        const float lx = river_[i + 1][0] - river_[i][0];
        const float ly = river_[i + 1][1] - river_[i][1];
        const float on = std::clamp(((x - river_[i][0]) * lx + (y - river_[i][1]) * ly) / std::max(1.0f, lx * lx + ly * ly), 0.0f, 1.0f);
        const float ex = x - river_[i][0] - lx * on;
        const float ey = y - river_[i][1] - ly * on;
        keepFlat(std::sqrt(ex * ex + ey * ey) - 0.028f * size_);
    }
    return roll * level;
}

float MapPlan::greenTopAt(float x, float y) const {
    if (greenTops_ <= 0.0f) {
        return 0.0f;
    }
    const float n = 0.6f * mapPlanNoise(x / 26.0f + 7.0f, y / 26.0f + 13.0f, 81) + 0.4f * mapPlanNoise(x / 7.0f + 3.0f, y / 7.0f + 5.0f, 82);
    const float t = std::clamp((n - 0.28f) / 0.3f, 0.0f, 1.0f);
    return greenTops_ * t * t * (3.0f - 2.0f * t);
}

float MapPlan::hillShareAt(float x, float y) const {
    const float ease = 0.05f * size_;
    float level = 1.0f;
    for (const PlanArea& a : areas_) {
        if ((a.kind != PlanKind::Open && a.kind != PlanKind::Keep) || a.walled) {
            continue;
        }
        const float dx = x - a.x;
        const float dy = y - a.y - a.slope * dx;
        const float d = std::sqrt(dx * dx / (a.rx * a.rx) + dy * dy / (a.ry * a.ry));
        const float k = std::clamp((d - 1.0f) * std::min(a.rx, a.ry) / ease, 0.0f, 1.0f);
        level = std::min(level, k * k * (3.0f - 2.0f * k));
    }
    return level;
}

const PlanArea* MapPlan::holding(const std::string& key) const {
    for (const PlanArea& a : areas_) {
        if (!key.empty() && a.holds == key) {
            return &a;
        }
    }
    return nullptr;
}

bool MapPlan::keepClear(float x, float y, const PlanArea* mine) const {
    for (const PlanArea& a : areas_) {
        if (&a != mine && (a.kind == PlanKind::Keep || a.name == "landing") && shareIn(a, x, y) > 0.5f) {
            return true;
        }
    }
    return false;
}

}  // namespace colony
