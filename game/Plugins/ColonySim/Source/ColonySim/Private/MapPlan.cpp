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
        a.soft = std::max(0.01f, num("soft", 0.4));
        plan->areas_.push_back(std::move(a));
    }
    for (size_t i = 0; i + 1 < def->count("river"); i += 2) {
        plan->river_.push_back({static_cast<float>(def->numberAt("river", i)) * sx, static_cast<float>(def->numberAt("river", i + 1)) * sy});
    }
    plan->hillShare = static_cast<float>(def->number("hillShare", -1.0));
    plan->mountainShare = static_cast<float>(def->number("mountainShare", -1.0));
    plan->marsh = static_cast<float>(def->number("marsh", -1.0));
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

bool MapPlan::keepClear(float x, float y) const {
    for (const PlanArea& a : areas_) {
        if ((a.kind == PlanKind::Keep || a.name == "landing") && shareIn(a, x, y) > 0.5f) {
            return true;
        }
    }
    return false;
}

}  // namespace colony
