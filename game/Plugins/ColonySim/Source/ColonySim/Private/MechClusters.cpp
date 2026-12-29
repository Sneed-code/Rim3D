#include "ColonySim/Binders.h"
#include "ColonySim/MechClusters.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace colony {

struct ClusterMech {
    DefId def;
    float power = 0.0f;
    float radius = 0.4f;
};

namespace {

constexpr float kClusterTurn = 6.2831853f;
constexpr int kClusterLookEvery = 30;  // steps between looks at who is near and what is built there


struct ClusterBuilding {
    DefId def;
    ClusterRole role = ClusterRole::None;
    float cost = 0.0f;
    float weight = 1.0f;
    int most = 1;
    float minPoints = 0.0f;
    int sizeX = 1;
    int sizeY = 1;
};

ClusterRole clusterRoleFrom(const std::string& name) {
    static constexpr const char* kNames[] = {"", "causer", "turret", "mortar", "shield", "assembler", "capsule",
                                             "beacon", "proximity", "countdown", "power", "node", "cover"};
    for (size_t i = 1; i < std::size(kNames); ++i) {
        if (name == kNames[i]) {
            return static_cast<ClusterRole>(i);
        }
    }
    return ClusterRole::None;
}

// The buildings that have to be wrecked before the cluster is beaten (RimWorld's list).
bool clusterMatters(ClusterRole role) {
    return role == ClusterRole::Causer || role == ClusterRole::Turret || role == ClusterRole::Mortar || role == ClusterRole::Assembler;
}

std::vector<ClusterMech> clusterMechs(const DefDatabase& defs) {
    std::vector<ClusterMech> out;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("race.intelligence") == "Mechanoid" && def.number("race.combatPower") > 0.0 && !def.flag("race.neverRaids")) {
            out.push_back(ClusterMech{id, static_cast<float>(def.number("race.combatPower")), static_cast<float>(def.number("race.bodyRadiusM", 0.4))});
        }
    }
    std::sort(out.begin(), out.end(), [&](const ClusterMech& a, const ClusterMech& b) { return defs.get(a.def).defName() < defs.get(b.def).defName(); });
    return out;
}

std::vector<ClusterBuilding> clusterBuildings(const DefDatabase& defs) {
    std::vector<ClusterBuilding> out;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        ClusterBuilding b;
        b.role = def.has("warCluster") ? clusterRoleFrom(def.text("warCluster.role")) : ClusterRole::None;
        if (b.role == ClusterRole::None) {
            continue;
        }
        b.def = id;
        b.cost = static_cast<float>(def.number("warCluster.cost", 0.0));
        b.weight = static_cast<float>(def.number("warCluster.weight", 1.0));
        b.most = static_cast<int>(def.number("warCluster.most", 1.0));
        b.minPoints = static_cast<float>(def.number("warCluster.minPoints", 0.0));
        b.sizeX = static_cast<int>(def.number("size.0", 1.0));
        b.sizeY = static_cast<int>(def.number("size.1", 1.0));
        out.push_back(b);
    }
    std::sort(out.begin(), out.end(), [&](const ClusterBuilding& a, const ClusterBuilding& b) { return defs.get(a.def).defName() < defs.get(b.def).defName(); });
    return out;
}

// Spends `points` on machines: a few kinds a cluster, so it reads as one force. At least one machine.
std::vector<ClusterMech> clusterForce(const DefDatabase& defs, float points, int mostKinds, size_t most, Rng& rng) {
    std::vector<ClusterMech> kinds = clusterMechs(defs);
    std::vector<ClusterMech> out;
    if (kinds.empty()) {
        return out;
    }
    std::vector<ClusterMech> chosen;
    for (int i = 0; i < mostKinds && !kinds.empty(); ++i) {
        std::vector<size_t> ok;
        for (size_t k = 0; k < kinds.size(); ++k) {
            if (kinds[k].power <= points) {
                ok.push_back(k);
            }
        }
        if (ok.empty()) {
            break;
        }
        const size_t pick = ok[rng.below(static_cast<uint32_t>(ok.size()))];
        chosen.push_back(kinds[pick]);
        kinds.erase(kinds.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    if (chosen.empty()) {
        out.push_back(*std::min_element(kinds.begin(), kinds.end(), [](const ClusterMech& a, const ClusterMech& b) { return a.power < b.power; }));
        return out;
    }
    float left = points;
    while (out.size() < most) {
        std::vector<size_t> ok;
        for (size_t k = 0; k < chosen.size(); ++k) {
            if (chosen[k].power <= left) {
                ok.push_back(k);
            }
        }
        if (ok.empty()) {
            break;
        }
        out.push_back(chosen[ok[rng.below(static_cast<uint32_t>(ok.size()))]]);
        left -= out.back().power;
    }
    return out;
}

CellRect clusterRectAt(int cx, int cy, int sizeX, int sizeY, Rot4 rot) {
    const bool turned = rot == Rot4::East || rot == Rot4::West;
    const int w = turned ? sizeY : sizeX;
    const int h = turned ? sizeX : sizeY;
    return CellRect{cx - w / 2, cy - h / 2, w, h, 0};
}

bool clusterApart(const CellRect& a, const CellRect& b, int gap) {
    return a.minX + a.sizeX + gap <= b.minX || b.minX + b.sizeX + gap <= a.minX || a.minY + a.sizeY + gap <= b.minY || b.minY + b.sizeY + gap <= a.minY;
}

float clusterDist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

// The way out from the middle, as a facing (North +y).
Rot4 clusterFacing(float dx, float dy) {
    if (std::fabs(dx) > std::fabs(dy)) {
        return dx > 0.0f ? Rot4::East : Rot4::West;
    }
    return dy >= 0.0f ? Rot4::North : Rot4::South;
}

// Lays things out in rings, each as near its wanted place as there is room.
struct ClusterLayout {
    ClusterPlan plan;
    std::vector<CellRect> taken;
    std::vector<int> gaps;

    bool free(const CellRect& r, int gap) const {
        for (size_t i = 0; i < taken.size(); ++i) {
            if (!clusterApart(r, taken[i], std::min(gap, gaps[i]))) {
                return false;
            }
        }
        return true;
    }

    void put(const ClusterItem& item, const CellRect& r, int gap) {
        plan.items.push_back(item);
        taken.push_back(r);
        gaps.push_back(gap);
        for (const int edge : {-r.minX, -r.minY, r.minX + r.sizeX, r.minY + r.sizeY}) {
            plan.radius = std::max(plan.radius, edge);
        }
    }

    // On a ray from the middle at `angle`, from `dist` cells outwards.
    bool onRay(DefId def, ClusterRole role, int sizeX, int sizeY, float angle, float dist, int gap, bool facesOut, CellRect* where = nullptr) {
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        const Rot4 rot = facesOut ? clusterFacing(dx, dy) : Rot4::North;
        for (float d = dist; d < dist + 12.0f; d += 1.0f) {
            const CellRect r = clusterRectAt(static_cast<int>(std::lround(dx * d)), static_cast<int>(std::lround(dy * d)), sizeX, sizeY, rot);
            if (free(r, gap)) {
                ClusterItem item;
                item.def = def;
                item.role = role;
                item.x = r.minX;
                item.y = r.minY;
                item.rot = rot;
                put(item, r, gap);
                if (where != nullptr) {
                    *where = r;
                }
                return true;
            }
        }
        return false;
    }
};

}  // namespace

const char* clusterPhaseName(ClusterPhase phase) {
    switch (phase) {
        case ClusterPhase::Falling: return "falling";
        case ClusterPhase::Asleep: return "asleep";
        case ClusterPhase::Awake: return "awake";
        case ClusterPhase::Assault: return "attacking";
        case ClusterPhase::Beaten: return "beaten";
    }
    return "";
}

ClusterPlan planCluster(const DefDatabase& defs, float points, Rng& rng) {
    ClusterLayout lay;
    const Def* rules = defs.find("Rules", "ClusterRules");
    const auto num = [&](const char* path, double fallback) { return static_cast<float>(rules != nullptr ? rules->number(path, fallback) : fallback); };
    std::vector<ClusterBuilding> shop = clusterBuildings(defs);
    const auto pickOf = [&](ClusterRole role, float budget) -> int {  // by weight among those of a role it can pay for
        float total = 0.0f;
        for (const ClusterBuilding& b : shop) {
            total += b.role == role && b.most > 0 && b.cost <= budget && points >= b.minPoints ? b.weight : 0.0f;
        }
        float roll = rng.unit() * total;
        int last = -1;
        for (size_t i = 0; i < shop.size(); ++i) {
            const ClusterBuilding& b = shop[i];
            if (b.role == role && b.most > 0 && b.cost <= budget && points >= b.minPoints && b.weight > 0.0f) {
                last = static_cast<int>(i);
                roll -= b.weight;
                if (roll <= 0.0f) {
                    break;
                }
            }
        }
        return last;
    };
    float budget = points * num("buildingShare", 0.45);
    std::vector<int> causers;
    std::vector<int> inner;
    std::vector<int> turrets;
    const auto buy = [&](int i, std::vector<int>& into) {
        into.push_back(i);
        budget -= shop[static_cast<size_t>(i)].cost;
        lay.plan.buildingPoints += shop[static_cast<size_t>(i)].cost;
        --shop[static_cast<size_t>(i)].most;
    };
    // What it does to the map: free, as many as its size allows.
    const int wantedCausers = (rng.unit() < num("causerChance", 0.8) ? 1 : 0) + static_cast<int>(points / std::max(1.0f, num("pointsPerExtraCauser", 3000.0)));
    for (int i = 0; i < wantedCausers; ++i) {
        if (const int c = pickOf(ClusterRole::Causer, 1e9f); c >= 0) {
            buy(c, causers);
        }
    }
    // Always a turret, and something to wake it; then whatever the points still buy, by weight.
    if (const int t = pickOf(ClusterRole::Turret, 1e9f); t >= 0) {
        buy(t, turrets);
    }
    std::vector<int> triggers;
    if (const int t = pickOf(rng.unit() < 0.5f ? ClusterRole::Proximity : ClusterRole::Countdown, 1e9f); t >= 0) {
        buy(t, triggers);
    }
    const int mostBuildings = static_cast<int>(num("mostBuildings", 22.0));
    for (int n = 0; n < mostBuildings; ++n) {
        static constexpr ClusterRole kBuy[] = {ClusterRole::Turret, ClusterRole::Turret, ClusterRole::Mortar, ClusterRole::Shield, ClusterRole::Assembler,
                                               ClusterRole::Capsule, ClusterRole::Beacon, ClusterRole::Power, ClusterRole::Turret};
        const ClusterRole role = kBuy[rng.below(static_cast<uint32_t>(std::size(kBuy)))];
        const int i = pickOf(role, budget);
        if (i < 0) {
            continue;
        }
        buy(i, role == ClusterRole::Turret ? turrets : inner);
    }

    // The middle: one causer dead centre, or all of them round it.
    const float spin = rng.unit() * kClusterTurn;
    const auto ring = [&](const std::vector<int>& list, float dist, float phase, int gap, bool facesOut) {
        for (size_t i = 0; i < list.size(); ++i) {
            const ClusterBuilding& b = shop[static_cast<size_t>(list[i])];
            const float angle = spin + phase + kClusterTurn * static_cast<float>(i) / static_cast<float>(list.size());
            lay.onRay(b.def, b.role, b.sizeX, b.sizeY, angle, dist, gap, facesOut);
        }
    };
    const int gap = std::max(1, static_cast<int>(num("gapCells", 2.0)));
    ring(causers, causers.size() == 1 ? 0.0f : 5.0f, 0.0f, gap, false);
    const float core = static_cast<float>(lay.plan.radius);
    ring(inner, core + 2.0f, 0.6f, gap, false);
    const float mid = static_cast<float>(std::max(lay.plan.radius, 5));

    // The machines sleep in ranks between the core and the turrets, heavy ones nearest the rim.
    std::vector<ClusterMech> force = clusterForce(defs, points * num("mechShare", 0.55), static_cast<int>(num("mostMechKinds", 3.0)),
                                                  static_cast<size_t>(num("mostMechs", 40.0)), rng);
    std::stable_sort(force.begin(), force.end(), [](const ClusterMech& a, const ClusterMech& b) { return a.radius < b.radius; });
    const size_t before = lay.plan.items.size();
    const int spokes = 2 + static_cast<int>(rng.below(3));
    for (size_t i = 0; i < force.size(); ++i) {
        // Files along evenly turned spokes, a few abreast.
        const int spoke = static_cast<int>(i) % spokes;
        const int place = static_cast<int>(i) / spokes;
        const int across = place % 3 - 1;
        const float angle = spin + 0.3f + kClusterTurn * static_cast<float>(spoke) / static_cast<float>(spokes) + static_cast<float>(across) * 0.28f;
        const int room = std::max(1, static_cast<int>(std::ceil(force[i].radius * 2.0f)));
        lay.onRay(force[i].def, ClusterRole::None, room, room, angle, mid + 1.0f + static_cast<float>(place / 3), 1, true);
        lay.plan.mechPoints += force[i].power;
    }
    std::vector<ClusterItem> mechs(lay.plan.items.begin() + static_cast<std::ptrdiff_t>(before), lay.plan.items.end());
    lay.plan.items.resize(before);

    // The rim: turrets at even turns, each behind its own low wall, the triggers and lamps between them.
    const float rim = static_cast<float>(lay.plan.radius) + 1.0f;
    const int cover = pickOf(ClusterRole::Cover, 1e9f);
    const DefId coverDef = cover >= 0 ? shop[static_cast<size_t>(cover)].def : DefId{};
    for (size_t i = 0; i < turrets.size(); ++i) {
        const ClusterBuilding& b = shop[static_cast<size_t>(turrets[i])];
        const float angle = spin + kClusterTurn * static_cast<float>(i) / static_cast<float>(turrets.size());
        CellRect at;
        if (!lay.onRay(b.def, b.role, b.sizeX, b.sizeY, angle, rim, 1, true, &at) || !coverDef.valid()) {
            continue;
        }
        const Rot4 out = lay.plan.items.back().rot;
        const bool upDown = out == Rot4::North || out == Rot4::South;
        const int side = out == Rot4::North || out == Rot4::East ? 1 : -1;
        const int width = upDown ? at.sizeX : at.sizeY;
        for (int k = -1; k <= width; ++k) {
            const int front = side > 0 ? (upDown ? at.minY + at.sizeY : at.minX + at.sizeX) + 1 : (upDown ? at.minY : at.minX) - 2;
            const CellRect r = upDown ? CellRect{at.minX + k, front, 1, 1, 0} : CellRect{front, at.minY + k, 1, 1, 0};
            if (!lay.free(r, 0)) {
                continue;
            }
            ClusterItem wall;
            wall.def = coverDef;
            wall.role = ClusterRole::Cover;
            wall.x = r.minX;
            wall.y = r.minY;
            wall.rot = upDown ? Rot4::North : Rot4::East;
            wall.rides = true;
            lay.put(wall, r, 0);
        }
    }
    for (size_t i = 0; i < triggers.size(); ++i) {
        const ClusterBuilding& b = shop[static_cast<size_t>(triggers[i])];
        lay.onRay(b.def, b.role, b.sizeX, b.sizeY, spin + 0.9f + static_cast<float>(i), rim, 1, true);
    }
    if (const int node = pickOf(ClusterRole::Node, 1e9f); node >= 0) {
        const ClusterBuilding& b = shop[static_cast<size_t>(node)];
        const int lamps = 2 + static_cast<int>(turrets.size()) / 2;
        for (int i = 0; i < lamps; ++i) {
            lay.onRay(b.def, b.role, b.sizeX, b.sizeY, spin + 0.45f + kClusterTurn * static_cast<float>(i) / static_cast<float>(lamps), mid, 1, false);
        }
    }
    lay.plan.items.insert(lay.plan.items.end(), mechs.begin(), mechs.end());  // the machines last, onto cleared ground
    return std::move(lay.plan);
}

// ---- The system ------------------------------------------------------------------------------

struct ClusterSystem::Rules {
    float minPoints = 400.0f;
    float nearM = 40.0f;         // from the colony's middle to the cluster's nearest edge, at least
    float farM = 110.0f;         // ... and to its middle, at most
    float clearM = 14.0f;        // and from any building of the colony
    int fallSteps = 240;
    int firstSteps = 90;
    int stagger[2] = {9, 26};
    float proximityM = 12.9f;
    float proximitySeconds = 20.0f;
    float countdownDays[2] = {0.5f, 14.0f};
    float causerDays[2] = {0.0f, 3.0f};
    float mortarSeconds = 120.0f;
    float assemblerDays = 1.0f;
    int assemblerMost = 4;
    float capsulePoints = 410.0f;
    float beaconPoints[2] = {350.0f, 450.0f};
    float beaconRingM[2] = {10.0f, 30.0f};
    float shieldDays = 10.0f;    // a shield runs this long in all, the last `shieldRestDays` of it down
    float shieldRestDays = 1.0f;
    float guardM = 30.0f;
    float assaultBelow = 0.5f;
    int buildNearCells = 2;
    float defoliateM = 100.0f;
    float defoliateDays = 8.0f;
    float crushDamage = 40.0f;
    float dropNearM[2] = {18.0f, 45.0f};  // a raid out of the sky lands this far from the colony's middle
    int beatenKeepDays = 1;
    int sparkSteps = 120;        // a badly hurt power cell sparks this long before it goes up
};

ClusterSystem::Rules ClusterSystem::rules() const {
    Rules r;
    const Def* d = sim_.defs_->find("Rules", "ClusterRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* path, float& v) { v = static_cast<float>(d->number(path, static_cast<double>(v))); };
    const auto whole = [&](const char* path, int& v) { v = static_cast<int>(d->number(path, static_cast<double>(v))); };
    num("minPoints", r.minPoints);
    num("nearM", r.nearM);
    num("farM", r.farM);
    num("clearM", r.clearM);
    whole("fallSteps", r.fallSteps);
    whole("firstSteps", r.firstSteps);
    whole("staggerSteps.0", r.stagger[0]);
    whole("staggerSteps.1", r.stagger[1]);
    num("proximityM", r.proximityM);
    num("proximitySeconds", r.proximitySeconds);
    num("countdownDays.0", r.countdownDays[0]);
    num("countdownDays.1", r.countdownDays[1]);
    num("causerDays.0", r.causerDays[0]);
    num("causerDays.1", r.causerDays[1]);
    num("mortarSeconds", r.mortarSeconds);
    num("assemblerDays", r.assemblerDays);
    whole("assemblerMost", r.assemblerMost);
    num("capsulePoints", r.capsulePoints);
    num("beaconPoints.0", r.beaconPoints[0]);
    num("beaconPoints.1", r.beaconPoints[1]);
    num("beaconRingM.0", r.beaconRingM[0]);
    num("beaconRingM.1", r.beaconRingM[1]);
    num("shieldDays", r.shieldDays);
    num("shieldRestDays", r.shieldRestDays);
    num("guardM", r.guardM);
    num("assaultBelow", r.assaultBelow);
    whole("buildNearCells", r.buildNearCells);
    num("defoliateM", r.defoliateM);
    num("defoliateDays", r.defoliateDays);
    num("crushDamage", r.crushDamage);
    num("dropNearM.0", r.dropNearM[0]);
    num("dropNearM.1", r.dropNearM[1]);
    whole("beatenKeepDays", r.beatenKeepDays);
    whole("sparkSteps", r.sparkSteps);
    r.stagger[1] = std::max(r.stagger[0], r.stagger[1]);
    r.fallSteps = std::max(30, r.fallSteps);
    return r;
}

ClusterSystem::ClusterSystem(Sim& sim, uint64_t seed) : sim_(sim) {
    giveRng(Rng(seed));
}

Rng ClusterSystem::takeRng() {
    Rng rng(0);
    rng.restore(state_.rngState, state_.rngIncrement);
    return rng;
}

void ClusterSystem::giveRng(const Rng& rng) {
    state_.rngState = rng.state();
    state_.rngIncrement = rng.increment();
}

const MechCluster* ClusterSystem::find(uint32_t id) const {
    for (const MechCluster& c : state_.clusters) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

MechCluster* ClusterSystem::findMutable(uint32_t id) {
    return const_cast<MechCluster*>(find(id));
}

std::vector<Entity> ClusterSystem::parts(uint32_t id) const {
    std::vector<Entity> out;
    const entt::registry& reg = sim_.things_->registry();
    for (const auto [e, part] : reg.view<const ClusterPart>().each()) {
        if (part.cluster == id && sim_.things_->spawned(e)) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool ClusterSystem::colonyMiddle(CellPos& out) const {
    float x = 0.0f;
    float y = 0.0f;
    if (!sim_.raids_->colonyMiddle(x, y)) {
        return false;
    }
    out = CellPos{static_cast<int>(x), static_cast<int>(y), 0};
    return true;
}

void ClusterSystem::letter(const std::string& text, CellPos cell, int kind) const {
    Event e;
    e.type = EventType::Letter;
    e.def = sim_.defs_->idOf("Incidents", "RemnantCluster");
    e.message = text;
    e.count = kind;
    e.cell = cell;
    sim_.events_.push_back(std::move(e));
}

// ---- Where it comes down ----------------------------------------------------------------------

// Dry open ground under the sky with nothing built on it, for every piece; not `strict`, for most of them (the others are
// moved aside as they land, or lost).
bool ClusterSystem::fits(const ClusterPlan& plan, CellPos centre, bool strict) const {
    Map& map = sim_.map_;
    int bad = 0;
    int cells = 0;
    for (const ClusterItem& item : plan.items) {
        const Def& def = sim_.defs_->get(item.def);
        const bool mech = item.role == ClusterRole::None;
        const CellRect r = mech ? CellRect{centre.x + item.x, centre.y + item.y, 1, 1, 0}
                                : footprintRect(CellPos{centre.x + item.x, centre.y + item.y, 0}, static_cast<int>(def.number("size.0", 1.0)),
                                                static_cast<int>(def.number("size.1", 1.0)), item.rot);
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, 0};
                ++cells;
                if (!map.inBounds(c)) {
                    return false;
                }
                bad += !map.walkable(c) || map.roof(c) != Roof::None || map.buildingAt(c) != kNoEntity || !map.openToSky(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) ? 1 : 0;
            }
        }
    }
    return strict ? bad == 0 : bad * 8 <= cells;
}

bool ClusterSystem::findPlace(const ClusterPlan& plan, Rng& rng, CellPos& out) const {
    const Rules r = rules();
    Map& map = sim_.map_;
    CellPos home;
    if (!colonyMiddle(home)) {
        home = CellPos{map.width() / 2, map.height() / 2, 0};
    }
    // The colony's own buildings: it doesn't come down on them.
    std::vector<Position> ours;
    const entt::registry& reg = sim_.things_->registry();
    for (const auto [e, foot, pos] : reg.view<const Footprint, const Position>(entt::exclude<Unowned>).each()) {
        if (pos.level == 0 && !sim_.defs_->get(reg.get<Thing>(e).def).flag("mapFeature")) {
            ours.push_back(pos);
        }
    }
    const float edge = static_cast<float>(plan.radius) + 3.0f;
    bool found = false;
    float bestRise = 1e9f;
    for (int pass = 0; pass < 3 && !found; ++pass) {
        const float lo = pass < 2 ? edge + r.nearM : edge + r.clearM;
        const float hi = std::max(lo + 10.0f, pass == 0 ? r.farM : static_cast<float>(std::max(map.width(), map.height())));
        for (int tries = 0; tries < 160; ++tries) {
            const float angle = rng.unit() * kClusterTurn;
            const float dist = rng.range(lo, hi);
            const CellPos c{home.x + static_cast<int>(std::cos(angle) * dist), home.y + static_cast<int>(std::sin(angle) * dist), 0};
            if (c.x < edge || c.y < edge || static_cast<float>(c.x) > static_cast<float>(map.width()) - edge ||
                static_cast<float>(c.y) > static_cast<float>(map.height()) - edge || !fits(plan, c, pass == 0)) {
                continue;
            }
            const float x = static_cast<float>(c.x);
            const float y = static_cast<float>(c.y);
            const bool crowded = std::any_of(ours.begin(), ours.end(), [&](const Position& p) { return clusterDist(p.x, p.y, x, y) < edge + r.clearM; });
            if (crowded || !map.regions().canReach(c, home)) {
                continue;
            }
            // The flattest of what it finds.
            float low = 1e9f;
            float high = -1e9f;
            for (int k = 0; k < 9; ++k) {
                const float h = map.heightAt(x + static_cast<float>(k % 3 - 1) * edge * 0.7f, y + static_cast<float>(k / 3 - 1) * edge * 0.7f);
                low = std::min(low, h);
                high = std::max(high, h);
            }
            if (high - low < bestRise) {
                bestRise = high - low;
                out = c;
                found = true;
            }
        }
    }
    return found;
}

bool ClusterSystem::drop(float points, std::string& error, const CellPos* at) {
    const Rules r = rules();
    if (points <= 0.0f) {
        points = sim_.raids_->threatPoints();
    }
    points = std::max(points, r.minPoints);
    Rng rng = takeRng();
    const ClusterPlan plan = planCluster(*sim_.defs_, points, rng);
    if (plan.items.empty()) {
        error = "the defs have nothing a cluster is made of";
        return false;
    }
    CellPos centre;
    if (at != nullptr) {
        centre = *at;
        bool room = fits(plan, centre, false);
        for (int turn = 0; !room && sim_.raids_->wish() != nullptr && turn < 240; ++turn) {
            // Asked for from the developer menu: the nearest place it fits.
            const float far = 3.0f + static_cast<float>(turn / 12) * 3.0f;
            const float angle = static_cast<float>(turn % 12) / 12.0f * kClusterTurn;
            centre = CellPos{at->x + static_cast<int>(std::cos(angle) * far), at->y + static_cast<int>(std::sin(angle) * far), 0};
            room = fits(plan, centre, false);
        }
        if (!room) {
            giveRng(rng);
            error = "a cluster doesn't fit there";
            return false;
        }
    } else if (!findPlace(plan, rng, centre)) {
        giveRng(rng);
        error = "no open ground for a cluster to land on";
        return false;
    }
    MechCluster c;
    c.id = state_.nextId++;
    c.centre = centre;
    c.radius = plan.radius;
    c.points = points;
    c.bornAt = sim_.time_.seconds;
    c.female = rng.below(2) == 1;
    int64_t lands = sim_.time_.steps + r.firstSteps + r.fallSteps;
    for (const ClusterItem& item : plan.items) {
        if (!item.rides) {
            lands += r.stagger[0] + static_cast<int>(rng.below(static_cast<uint32_t>(r.stagger[1] - r.stagger[0] + 1)));
        }
        SkyFall f;
        f.id = state_.nextId++;
        f.cluster = c.id;
        f.def = item.def;
        f.stuff = item.stuff;
        f.role = item.role;
        f.cell = CellPos{centre.x + item.x, centre.y + item.y, 0};
        f.rot = item.rot;
        f.rides = item.rides;
        f.startsAt = lands - r.fallSteps;
        f.landsAt = lands;
        state_.falls.push_back(f);
    }
    state_.clusters.push_back(std::move(c));
    giveRng(rng);
    return true;
}

int ClusterSystem::dropMechs(float points, CellPos centre, float loM, float hiM, uint32_t cluster) {
    Rng rng = takeRng();
    const std::vector<ClusterMech> force = clusterForce(*sim_.defs_, points, 3, 40, rng);
    giveRng(rng);
    return dropForce(force, centre, loM, hiM, cluster);
}

int ClusterSystem::dropForce(const std::vector<ClusterMech>& force, CellPos centre, float loM, float hiM, uint32_t cluster) {
    const Rules r = rules();
    Rng rng = takeRng();
    Map& map = sim_.map_;
    std::set<std::pair<int, int>> used;
    CellPos home;
    const bool hasHome = colonyMiddle(home);
    int64_t lands = sim_.time_.steps + r.firstSteps + r.fallSteps;
    int coming = 0;
    for (const ClusterMech& m : force) {
        for (int tries = 0; tries < 60; ++tries) {
            const float angle = rng.unit() * kClusterTurn;
            const float dist = rng.range(loM, hiM);
            const CellPos c{centre.x + static_cast<int>(std::cos(angle) * dist), centre.y + static_cast<int>(std::sin(angle) * dist), 0};
            if (!map.inBounds(c) || !map.walkable(c) || map.buildingAt(c) != kNoEntity || map.roof(c) != Roof::None ||
                !map.openToSky(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) || (hasHome && !map.regions().canReach(c, home))) {
                continue;
            }
            const int apart = std::max(1, static_cast<int>(std::ceil(m.radius * 2.0f)));
            const bool crowded = std::any_of(used.begin(), used.end(), [&](const std::pair<int, int>& u) {
                return std::abs(u.first - c.x) <= apart && std::abs(u.second - c.y) <= apart;
            });
            if (crowded) {
                continue;
            }
            used.insert({c.x, c.y});
            lands += r.stagger[0] / 2 + static_cast<int>(rng.below(static_cast<uint32_t>(r.stagger[1] - r.stagger[0] + 1)));
            SkyFall f;
            f.id = state_.nextId++;
            f.cluster = cluster;
            f.def = m.def;
            f.cell = c;
            f.rot = static_cast<Rot4>(rng.below(4));
            f.startsAt = lands - r.fallSteps;
            f.landsAt = lands;
            state_.falls.push_back(f);
            ++coming;
            break;
        }
    }
    giveRng(rng);
    return coming;
}

bool ClusterSystem::raidFromSky(float points, std::string& error) {
    const Rules r = rules();
    CellPos home;
    if (!colonyMiddle(home)) {
        error = "there is no colony to attack";
        return false;
    }
    if (const SpawnWish* wish = sim_.raids_->wish(); wish != nullptr && wish->hasCell) {
        home = wish->cell;  // asked for right there from the developer menu
    }
    if (points <= 0.0f) {
        points = sim_.raids_->threatPoints();
    }
    if (dropMechs(points, home, r.dropNearM[0], r.dropNearM[1]) == 0) {
        error = "no open ground near the colony to land on";
        return false;
    }
    return true;
}

bool ClusterSystem::canCallBoss(const std::string& name, std::string& why) const {
    const entt::registry& reg = sim_.things_->registry();
    const Def* rules = sim_.defs_->find("Rules", "BossRules");
    const auto fallen = [&](const std::string& def) {
        return std::any_of(state_.bosses.begin(), state_.bosses.end(), [&](const ClusterState::Boss& b) { return b.def == def && b.fallen > 0; });
    };
    bool known = false;
    for (size_t i = 0; rules != nullptr && i < rules->count("bosses"); ++i) {
        const std::string at = "bosses." + std::to_string(i);
        if (rules->text((at + ".boss").c_str()) != name) {
            continue;
        }
        known = true;
        if (const std::string after = rules->text((at + ".after").c_str()); !after.empty() && !fallen(after)) {
            why = "it only answers whoever has beaten a " + sim_.defs_->get(sim_.defs_->idOf("Things", after)).label();
            return false;
        }
    }
    if (!known) {
        why = "nobody answers to that name";
        return false;
    }
    bool binder = false;
    for (const auto [e, colonist] : reg.view<const Colonist>().each()) {
        (void)colonist;
        binder = binder || sim_.binders_->isBinder(e);
    }
    if (!binder) {
        why = "only someone with a binder link can reach the Remnant's commanders";
        return false;
    }
    for (const SkyFall& f : state_.falls) {
        if (sim_.defs_->get(f.def).flag("race.boss")) {
            why = "one is already on its way";
            return false;
        }
    }
    for (const auto [e, thing, health, faction] : reg.view<const Thing, const Health, const Faction>().each()) {
        if (faction.id != kPlayerFaction && !health.dead && sim_.defs_->get(thing.def).flag("race.boss")) {
            why = "one is still here";
            return false;
        }
    }
    return true;
}

bool ClusterSystem::callBoss(const std::string& name, bool asked, std::string& error) {
    if (asked && !canCallBoss(name, error)) {
        return false;
    }
    const Rules r = rules();
    const Def* rules = sim_.defs_->find("Rules", "BossRules");
    CellPos home;
    if (rules == nullptr || !colonyMiddle(home)) {
        error = "there is no colony to attack";
        return false;
    }
    if (const SpawnWish* wish = sim_.raids_->wish(); wish != nullptr && wish->hasCell) {
        home = wish->cell;  // asked for right there from the developer menu
    }
    auto it = std::find_if(state_.bosses.begin(), state_.bosses.end(), [&](const ClusterState::Boss& b) { return b.def == name; });
    const int called = it != state_.bosses.end() ? it->called : 0;
    std::vector<ClusterMech> force;
    for (size_t i = 0; i < rules->count("bosses"); ++i) {
        const std::string at = "bosses." + std::to_string(i);
        const size_t waves = rules->count((at + ".waves").c_str());
        if (rules->text((at + ".boss").c_str()) != name || waves == 0) {
            continue;
        }
        const std::string wave = at + ".waves." + std::to_string(std::min(static_cast<size_t>(called), waves - 1));
        for (const std::string& kind : rules->keys(wave.c_str())) {
            const DefId id = sim_.defs_->idOf("Things", kind);
            if (!id.valid()) {
                continue;
            }
            const Def& def = sim_.defs_->get(id);
            for (int n = static_cast<int>(rules->integer((wave + "." + kind).c_str(), 0)); n > 0; --n) {
                force.push_back(ClusterMech{id, static_cast<float>(def.number("race.combatPower")), static_cast<float>(def.number("race.bodyRadiusM", 0.4))});
            }
        }
    }
    if (force.empty()) {
        error = "nobody answers to that name";
        return false;
    }
    // The biggest find their place first.
    std::stable_sort(force.begin(), force.end(), [](const ClusterMech& a, const ClusterMech& b) { return a.power > b.power; });
    if (dropForce(force, home, r.dropNearM[0], r.dropNearM[1], 0) == 0) {
        error = "no open ground near the colony to land on";
        return false;
    }
    if (it == state_.bosses.end()) {
        state_.bosses.push_back(ClusterState::Boss{name, 1, 0});
    } else {
        ++it->called;
    }
    letter("A Remnant commander answers. A " + sim_.defs_->get(sim_.defs_->idOf("Things", name)).label() + " and its escort are falling towards you.", home, 2);
    return true;
}

// A commander is down: the next one can be called now, and what RimWorld's gives up lies beside it.
void ClusterSystem::bossFell(Entity pawn) {
    const entt::registry& reg = sim_.things_->registry();
    const Def& def = sim_.defs_->get(reg.get<Thing>(pawn).def);
    if (!def.flag("race.boss") || !reg.all_of<Position>(pawn) || !reg.all_of<Faction>(pawn) || reg.get<Faction>(pawn).id == kPlayerFaction) {
        return;
    }
    const auto it = std::find_if(state_.bosses.begin(), state_.bosses.end(), [&](const ClusterState::Boss& b) { return b.def == def.defName(); });
    if (it == state_.bosses.end()) {
        state_.bosses.push_back(ClusterState::Boss{def.defName(), 0, 1});
    } else {
        ++it->fallen;
    }
    if (const std::string chip = def.text("race.drops"); !chip.empty()) {
        sim_.things_->spawn(chip, cellOf(reg.get<Position>(pawn)));
    }
}

// ---- Coming down ------------------------------------------------------------------------------

// A Remnant machine with its weapon, on its feet and with nothing to do yet.
Entity ClusterSystem::makeMachine(DefId def, CellPos cell, uint32_t cluster) {
    entt::registry& reg = sim_.things_->registry();
    const Entity mech = sim_.things_->spawn(def, cell);
    if (mech == kNoEntity) {
        return kNoEntity;
    }
    reg.emplace_or_replace<Faction>(mech, Faction{sim_.raids_->factionId("Remnant")});
    if (const std::string weapon = machineWeapon(sim_.defs_->get(def), mech); !weapon.empty()) {
        const Entity gun = sim_.things_->spawn(weapon, cell);
        if (gun != kNoEntity && !sim_.combat_->equip(mech, gun)) {
            sim_.things_->destroy(gun);
        }
    }
    if (cluster != 0) {
        ClusterPart part;
        part.cluster = cluster;
        part.home = cell;
        reg.emplace_or_replace<ClusterPart>(mech, part);
        reg.emplace_or_replace<SitePost>(mech);  // while it keeps to its post the colony goes on with its day (the alarm, the travel skip)
    }
    return mech;
}

// Puts the piece on the ground, level with whatever is under it; kNoEntity if it can't stand there.
Entity ClusterSystem::stand(const SkyFall& fall, CellPos cell) {
    Map& map = sim_.map_;
    Things& things = *sim_.things_;
    entt::registry& reg = things.registry();
    const Def& def = sim_.defs_->get(fall.def);
    if (fall.role == ClusterRole::None) {
        return map.walkable(cell) ? makeMachine(fall.def, cell, fall.cluster) : kNoEntity;
    }
    const CellRect r = footprintRect(cell, static_cast<int>(def.number("size.0", 1.0)), static_cast<int>(def.number("size.1", 1.0)), fall.rot);
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (!map.walkable(c) || map.buildingAt(c) != kNoEntity) {
                return kNoEntity;
            }
        }
    }
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (sim_.plants_->has(c)) {
                Event e;
                e.type = EventType::PlantRemoved;
                e.cell = c;
                e.def = sim_.plants_->defAt(c);
                e.message = "crushed";
                sim_.plants_->remove(c);
                sim_.events_.push_back(std::move(e));
            }
        }
    }
    if (r.sizeX * r.sizeY > 1) {
        map.levelGround(r);
    }
    const Entity made = things.spawn(fall.def, cell, 1, fall.rot);
    if (made == kNoEntity) {
        return kNoEntity;
    }
    const DefId stuff = fall.stuff.valid() ? fall.stuff : sim_.defs_->idOf("Things", "Steel");
    if (stuff.valid() && sim_.construction_->stuffFits(fall.def, stuff)) {
        reg.emplace_or_replace<BuiltOf>(made, BuiltOf{stuff});
        if (const int hp = sim_.construction_->maxHitPoints(fall.def, stuff); hp > 0) {
            reg.emplace_or_replace<HitPoints>(made, HitPoints{hp, hp});
        }
    }
    reg.emplace_or_replace<Unowned>(made);
    return made;
}

void ClusterSystem::land(const SkyFall& fall, Rng& rng) {
    const Rules r = rules();
    Map& map = sim_.map_;
    entt::registry& reg = sim_.things_->registry();
    const Def& def = sim_.defs_->get(fall.def);
    const bool mech = fall.role == ClusterRole::None;
    // Whoever stands under it is crushed (before it stands: they are thrown clear by the way it is put down).
    const float reach = mech ? static_cast<float>(def.number("race.bodyRadiusM", 0.4))
                             : 0.5f * static_cast<float>(std::max(def.number("size.0", 1.0), def.number("size.1", 1.0)));
    const CellRect foot = mech ? CellRect{fall.cell.x, fall.cell.y, 1, 1, 0}
                               : footprintRect(fall.cell, static_cast<int>(def.number("size.0", 1.0)), static_cast<int>(def.number("size.1", 1.0)), fall.rot);
    const float cx = static_cast<float>(foot.minX) + static_cast<float>(foot.sizeX) * 0.5f;
    const float cy = static_cast<float>(foot.minY) + static_cast<float>(foot.sizeY) * 0.5f;
    if (!fall.rides) {
        const DefId crush = sim_.defs_->idOf("DamageTypes", "Crush");
        std::vector<Entity> under;
        for (const auto [e, pos, mover] : reg.view<const Position, const Mover>().each()) {
            (void)mover;
            if (pos.level == 0 && !reg.all_of<ClusterPart>(e) && clusterDist(pos.x, pos.y, cx, cy) <= reach + 0.3f) {
                under.push_back(e);
            }
        }
        std::sort(under.begin(), under.end());
        for (const Entity e : under) {
            if (crush.valid() && sim_.health_->applyDamage(e, crush, r.crushDamage, -1, rng)) {
                sim_.jobs_->interrupt(e, "something fell on it");
            }
        }
    }
    // Where it was meant to stand, else the nearest place it fits.
    Entity made = stand(fall, fall.cell);
    for (int ring = 1; ring <= 5 && made == kNoEntity; ++ring) {
        for (int dy = -ring; dy <= ring && made == kNoEntity; ++dy) {
            for (int dx = -ring; dx <= ring && made == kNoEntity; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) == ring) {
                    made = stand(fall, CellPos{fall.cell.x + dx, fall.cell.y + dy, 0});
                }
            }
        }
    }
    Event e;
    e.type = EventType::SkyFallLanded;
    e.thing = made;
    e.def = fall.def;
    e.cell = CellPos{static_cast<int>(cx), static_cast<int>(cy), 0};
    e.x = cx;
    e.y = cy;
    e.z = map.heightAt(cx, cy, 0);
    e.amount = reach;
    e.count = fall.rides ? 1 : 0;
    sim_.events_.push_back(std::move(e));
    if (made == kNoEntity) {
        return;  // broken up where there was no room
    }
    sim_.devFallLanded(fall.id, made);
    MechCluster* cluster = findMutable(fall.cluster);
    if (mech) {
        if (cluster == nullptr) {
            attack(made);
            return;
        }
    }
    ClusterPart part;
    part.cluster = fall.cluster;
    part.role = fall.role;
    part.home = mech ? cellOf(reg.get<Position>(made)) : fall.cell;
    if (const HitPoints* hp = reg.try_get<HitPoints>(made)) {
        part.lastHp = hp->current;
    }
    const auto days = [&](float lo, float hi) { return static_cast<int64_t>(static_cast<double>(rng.range(lo, hi)) * static_cast<double>(kSecondsPerDay)); };
    const int64_t now = sim_.time_.seconds;
    if (fall.role == ClusterRole::Causer || fall.role == ClusterRole::Mortar) {
        part.dueAt = now + (rng.below(4) == 0 ? 0 : days(r.causerDays[0], r.causerDays[1]));  // some are at work as they land
    }
    if (fall.role == ClusterRole::Shield) {
        part.dueAt = now;
    }
    reg.emplace_or_replace<ClusterPart>(made, part);
    if (reg.all_of<Turret>(made)) {
        reg.emplace_or_replace<Rigged>(made, Rigged{sim_.raids_->factionId("Remnant"), kNoEntity, 1.0f, true});
    }
    if (cluster == nullptr) {
        return;
    }
    if (clusterMatters(fall.role)) {
        ++cluster->landed;
    }
    if (fall.role == ClusterRole::Countdown) {
        // Most go off within days; a few wait far longer (RimWorld: 4.45 days on average, 20 at most).
        const float roll = rng.unit();
        const float wait = r.countdownDays[0] + (r.countdownDays[1] - r.countdownDays[0]) * roll * roll;
        cluster->wakesAt = now + static_cast<int64_t>(static_cast<double>(wait) * static_cast<double>(kSecondsPerDay));
    }
    if (cluster->phase == ClusterPhase::Awake || cluster->phase == ClusterPhase::Assault) {
        rouse(*cluster, made, rng);  // it was roused while the rest was still falling, or this came to help
        if (cluster->phase == ClusterPhase::Assault && mech) {
            attack(made);
        }
    }
}

// ---- Asleep and awake --------------------------------------------------------------------------

void ClusterSystem::attack(Entity mech) {
    entt::registry& reg = sim_.things_->registry();
    CellPos goal;
    if (!colonyMiddle(goal)) {
        goal = cellOf(reg.get<Position>(mech));
    }
    if (!sim_.map_.walkable(goal)) {
        // Walls may stand on the very middle: somebody of the colony, then.
        for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)colonist;
            if (sim_.fighters_->factionOf(e) == kPlayerFaction && !sim_.health_->incapacitated(e) && pos.level == 0) {
                goal = cellOf(pos);
                break;
            }
        }
    }
    Fighter& f = sim_.fighters_->enlist(mech, "raiding");
    f.advances = true;
    f.leash = 0.0f;
    f.hasGoal = true;
    f.goal = goal;
    reg.remove<SitePost>(mech);  // no guard any more: the whole colony is called up
    sim_.fighters_->replan(mech);
}

void ClusterSystem::rouse(MechCluster& cluster, Entity e, Rng& rng) {
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    ClusterPart& part = reg.get<ClusterPart>(e);
    part.asleep = false;
    const int64_t now = sim_.time_.seconds;
    switch (part.role) {
        case ClusterRole::None: {
            if (sim_.health_->incapacitated(e)) {
                return;
            }
            Fighter& f = sim_.fighters_->enlist(e, "guarding the cluster");
            f.advances = false;
            f.anchor = part.home;
            f.leash = r.guardM;
            f.hasGoal = true;
            f.goal = part.home;
            break;
        }
        case ClusterRole::Turret:
            reg.get<Rigged>(e).source = e;  // its own power
            break;
        case ClusterRole::Assembler:
            part.dueAt = now + static_cast<int64_t>(static_cast<double>(r.assemblerDays) * static_cast<double>(kSecondsPerDay));
            break;
        case ClusterRole::Capsule:
        case ClusterRole::Beacon:
            if (part.made == 0) {
                part.made = 1;
                const ClusterRole role = part.role;  // `part` may move as machines are made
                release(cluster.id, role, cellOf(reg.get<Position>(e)), rng);
            }
            break;
        default: break;
    }
}

// What a capsule or a beacon brings when the cluster wakes, or as it is wrecked.
void ClusterSystem::release(uint32_t id, ClusterRole role, CellPos at, Rng& rng) {
    const Rules r = rules();
    if (role == ClusterRole::Beacon) {
        const float points = rng.range(r.beaconPoints[0], r.beaconPoints[1]);
        giveRng(rng);
        dropMechs(points, at, r.beaconRingM[0], r.beaconRingM[1], id);
        rng = takeRng();
        letter("A Remnant beacon has called for help. More machines are falling.", at, 0);
        return;
    }
    if (role != ClusterRole::Capsule) {
        return;
    }
    // Its machines step out beside it.
    for (const ClusterMech& m : clusterForce(*sim_.defs_, r.capsulePoints, 2, 9, rng)) {
        for (int tries = 0; tries < 40; ++tries) {
            const float angle = rng.unit() * kClusterTurn;
            const float reach = 2.0f + static_cast<float>(tries) * 0.15f;
            const CellPos c{at.x + static_cast<int>(std::lround(std::cos(angle) * reach)), at.y + static_cast<int>(std::lround(std::sin(angle) * reach)), 0};
            if (!sim_.map_.walkable(c) || sim_.map_.obstacleDm(c) != 0) {
                continue;
            }
            const Entity mech = makeMachine(m.def, c, id);
            MechCluster* cluster = findMutable(id);
            if (mech != kNoEntity && cluster != nullptr) {
                rouse(*cluster, mech, rng);
                if (cluster->phase == ClusterPhase::Assault) {
                    attack(mech);
                }
            }
            break;
        }
    }
}

void ClusterSystem::wake(uint32_t id, const char* why) {
    MechCluster* c = findMutable(id);
    if (c == nullptr || (c->phase != ClusterPhase::Asleep && c->phase != ClusterPhase::Falling)) {
        return;
    }
    c->phase = ClusterPhase::Awake;
    c->wakesAt = 0;
    const CellPos centre = c->centre;
    Rng rng = takeRng();
    for (const Entity e : parts(id)) {
        rouse(*findMutable(id), e, rng);
    }
    giveRng(rng);
    Event e;
    e.type = EventType::ClusterWoke;
    e.cell = centre;
    e.x = static_cast<float>(centre.x);
    e.y = static_cast<float>(centre.y);
    e.z = sim_.map_.heightAt(e.x, e.y, 0);
    e.count = static_cast<int>(id);
    e.message = why;
    sim_.events_.push_back(std::move(e));
    letter(std::string("The Remnant cluster is awake: ") + why + ".", centre, 0);
}

void ClusterSystem::hurt(Entity victim) {
    const entt::registry& reg = sim_.things_->registry();
    if (const ClusterPart* part = reg.valid(victim) ? reg.try_get<ClusterPart>(victim) : nullptr; part != nullptr && part->asleep) {
        alarms_.push_back(Alarm{part->cluster, ClusterRole::None, false, CellPos{}});
    }
}

void ClusterSystem::wrecked(Entity building) {
    const entt::registry& reg = sim_.things_->registry();
    const ClusterPart* part = reg.valid(building) ? reg.try_get<ClusterPart>(building) : nullptr;
    if (part != nullptr) {
        const bool holds = part->role == ClusterRole::Capsule || part->role == ClusterRole::Beacon;
        alarms_.push_back(Alarm{part->cluster, part->role, holds && part->made == 0, cellOf(reg.get<Position>(building))});
    }
}

// Too badly hurt to sit still: every machine goes for the colony.
void ClusterSystem::assault(MechCluster& cluster) {
    cluster.phase = ClusterPhase::Assault;
    const entt::registry& reg = sim_.things_->registry();
    bool any = false;
    for (const Entity e : parts(cluster.id)) {
        if (reg.get<ClusterPart>(e).role == ClusterRole::None && !sim_.health_->incapacitated(e)) {
            attack(e);
            any = true;
        }
    }
    if (any) {
        letter("The Remnant cluster has lost too much. Its machines are coming for the colony.", cluster.centre, 0);
    }
}

void ClusterSystem::forgetAll(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& falls) {
    const auto in = [](const std::vector<uint32_t>& list, uint32_t id) { return std::find(list.begin(), list.end(), id) != list.end(); };
    std::erase_if(state_.falls, [&](const SkyFall& f) { return in(falls, f.id) || (f.cluster != 0 && in(ids, f.cluster)); });
    std::erase_if(state_.clusters, [&](const MechCluster& c) { return in(ids, c.id); });
    // With nothing left the step looks no further, so what its machines did to the weather ends here.
    refreshConditions(false);
}

void ClusterSystem::finish(MechCluster& cluster) {
    cluster.phase = ClusterPhase::Beaten;
    entt::registry& reg = sim_.things_->registry();
    for (const Entity e : parts(cluster.id)) {
        // What is left is scrap for the taking: shields down for good, nothing wakes.
        if (reg.all_of<EnergyShield>(e) && reg.get<ClusterPart>(e).role == ClusterRole::Shield) {
            sim_.collapseShield(e);
            reg.remove<EnergyShield>(e);
        }
        reg.get<ClusterPart>(e).on = false;
    }
    std::vector<Entity> people;
    for (const auto [e, colonist] : reg.view<const Colonist>().each()) {
        (void)colonist;
        if (sim_.fighters_->factionOf(e) == kPlayerFaction && sim_.things_->spawned(e)) {
            people.push_back(e);
        }
    }
    std::sort(people.begin(), people.end());
    for (const Entity e : people) {
        sim_.mood_->remember(e, "DefeatedCluster", sim_.time_.seconds);
    }
    Event e;
    e.type = EventType::ClusterBeaten;
    e.cell = cluster.centre;
    e.count = static_cast<int>(cluster.id);
    sim_.events_.push_back(std::move(e));
    letter("The Remnant cluster is beaten. What still stands there can be taken apart.", cluster.centre, 2);
}

// ---- Every step -------------------------------------------------------------------------------

// Who is near, what is built there, how much of it is wrecked.
void ClusterSystem::watch(MechCluster& cluster, Rng& rng) {
    const Rules r = rules();
    Map& map = sim_.map_;
    entt::registry& reg = sim_.things_->registry();
    const std::vector<Entity> mine = parts(cluster.id);
    int standing = 0;
    int machines = 0;
    bool torn = false;
    const char* why = nullptr;
    for (const Entity e : mine) {
        ClusterPart& part = reg.get<ClusterPart>(e);
        const Position& pos = reg.get<Position>(e);
        if (part.role == ClusterRole::None) {
            machines += sim_.health_->incapacitated(e) ? 0 : 1;
        } else if (const HitPoints* hp = reg.try_get<HitPoints>(e)) {
            if (hp->current < part.lastHp && why == nullptr) {
                why = "it has been damaged";
            }
            part.lastHp = hp->current;
            if (clusterMatters(part.role)) {
                ++standing;
                torn = torn || static_cast<float>(hp->current) < static_cast<float>(hp->max) * r.assaultBelow;
            }
        }
        if (cluster.phase != ClusterPhase::Asleep || why != nullptr) {
            continue;
        }
        if (part.role == ClusterRole::Proximity && !cluster.noticed) {
            for (const auto [p, colonist, at] : reg.view<const Colonist, const Position>().each()) {
                (void)colonist;
                if (at.level == pos.level && clusterDist(at.x, at.y, pos.x, pos.y) <= r.proximityM && !sim_.health_->incapacitated(p)) {
                    cluster.noticed = true;
                    const int64_t soon = sim_.time_.seconds + static_cast<int64_t>(sim_.time_.calendarSecondsIn(static_cast<double>(r.proximitySeconds) * kStepsPerRealSecondAt1x));
                    cluster.wakesAt = cluster.wakesAt > 0 ? std::min(cluster.wakesAt, soon) : soon;
                    Event e2;
                    e2.type = EventType::ClusterNoticed;
                    e2.thing = e;
                    e2.target = p;
                    e2.cell = cellOf(pos);
                    e2.count = static_cast<int>(cluster.id);
                    sim_.events_.push_back(std::move(e2));
                    letter("The Remnant cluster has noticed someone close by. It will wake in seconds.", cellOf(pos), 0);
                    break;
                }
            }
        }
        // Something of the colony's built right beside it (its low walls and lamps don't mind).
        if (part.role == ClusterRole::Cover) {
            continue;
        }
        const CellRect rect = reg.all_of<Footprint>(e) ? reg.get<Footprint>(e).rect() : CellRect{cellOf(pos).x, cellOf(pos).y, 1, 1, pos.level};
        for (int y = rect.minY - r.buildNearCells; y < rect.minY + rect.sizeY + r.buildNearCells && why == nullptr; ++y) {
            for (int x = rect.minX - r.buildNearCells; x < rect.minX + rect.sizeX + r.buildNearCells; ++x) {
                const CellPos c{x, y, 0};
                const Entity b = map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
                if (b != kNoEntity && reg.valid(b) && !reg.any_of<Unowned, ConstructionSite>(b)) {
                    why = "something was built beside it";
                    break;
                }
            }
        }
    }
    (void)rng;
    if (cluster.phase == ClusterPhase::Asleep) {
        if (why != nullptr) {
            wake(cluster.id, why);
        } else if (cluster.wakesAt > 0 && sim_.time_.seconds >= cluster.wakesAt) {
            wake(cluster.id, cluster.noticed ? "someone came too close" : "its timer ran out");
        }
        return;
    }
    if (cluster.phase == ClusterPhase::Awake && (torn || standing < cluster.landed)) {
        assault(cluster);
    }
    if ((cluster.phase == ClusterPhase::Awake || cluster.phase == ClusterPhase::Assault) && standing == 0 && machines == 0 &&
        std::none_of(state_.falls.begin(), state_.falls.end(), [&](const SkyFall& f) { return f.cluster == cluster.id; })) {
        finish(cluster);
    }
}

// What one building does on its own clock.
void ClusterSystem::work(MechCluster& cluster, Entity e, Rng& rng) {
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    ClusterPart& part = reg.get<ClusterPart>(e);
    const int64_t now = sim_.time_.seconds;
    const Def& def = sim_.defs_->get(reg.get<Thing>(e).def);
    switch (part.role) {
        case ClusterRole::Causer:
            if (!part.on && now >= part.dueAt) {
                part.on = true;
                if (def.text("warCluster.condition") == "weather") {
                    const size_t kinds = def.count("warCluster.weathers");
                    cluster.weather = kinds > 0 ? def.textAt("warCluster.weathers", rng.below(static_cast<uint32_t>(kinds))) : std::string("FoggyRain");
                }
                letter("The Remnant cluster's " + def.label() + " has started: " + def.text("warCluster.effect") + ".", cluster.centre, 1);
            }
            break;
        case ClusterRole::Mortar:
            if (now >= part.dueAt) {
                part.dueAt = now + std::max<int64_t>(1, static_cast<int64_t>(sim_.time_.calendarSecondsIn(static_cast<double>(r.mortarSeconds) * kStepsPerRealSecondAt1x)));
                // At somebody or something of the colony's, picked by chance.
                std::vector<Entity> targets;
                for (const auto [t, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
                    (void)colonist;
                    if (pos.level == 0 && sim_.fighters_->factionOf(t) == kPlayerFaction) {
                        targets.push_back(t);
                    }
                }
                const bool people = rng.below(2) == 0 && !targets.empty();
                if (!people) {
                    std::vector<Entity> buildings;
                    for (const auto [t, foot, pos] : reg.view<const Footprint, const Position>(entt::exclude<Unowned>).each()) {
                        (void)foot;
                        if (pos.level == 0 && !reg.all_of<ConstructionSite>(t) && !sim_.defs_->get(reg.get<Thing>(t).def).flag("mapFeature")) {
                            buildings.push_back(t);
                        }
                    }
                    if (!buildings.empty()) {
                        targets = std::move(buildings);
                    }
                }
                std::sort(targets.begin(), targets.end());
                if (!targets.empty()) {
                    const Position aim = reg.get<Position>(targets[rng.below(static_cast<uint32_t>(targets.size()))]);
                    sim_.artillery_->fireMachine(e, aim.x, aim.y, rng);
                }
            }
            break;
        case ClusterRole::Assembler:
            if (!part.asleep && part.made < r.assemblerMost && now >= part.dueAt) {
                part.dueAt = now + static_cast<int64_t>(static_cast<double>(r.assemblerDays) * static_cast<double>(kSecondsPerDay));
                const std::vector<ClusterMech> force = clusterForce(*sim_.defs_, static_cast<float>(def.number("warCluster.machinePoints", 200.0)), 1, 1, rng);
                const CellRect rect = reg.get<Footprint>(e).rect();
                for (int tries = 0; tries < 24 && !force.empty(); ++tries) {
                    const CellPos c{rect.minX - 1 + static_cast<int>(rng.below(static_cast<uint32_t>(rect.sizeX + 2))),
                                    rect.minY - 1 + static_cast<int>(rng.below(static_cast<uint32_t>(rect.sizeY + 2))), 0};
                    if (!sim_.map_.walkable(c) || sim_.map_.obstacleDm(c) != 0) {
                        continue;
                    }
                    ++part.made;
                    if (const Entity mech = makeMachine(force.front().def, c, cluster.id); mech != kNoEntity) {
                        rouse(cluster, mech, rng);
                        if (cluster.phase == ClusterPhase::Assault) {
                            attack(mech);
                        }
                    }
                    break;
                }
            }
            break;
        case ClusterRole::Shield: {
            // Down for the last day of every ten to charge (RimWorld's).
            const int64_t whole = static_cast<int64_t>(static_cast<double>(r.shieldDays) * static_cast<double>(kSecondsPerDay));
            const int64_t rest = static_cast<int64_t>(static_cast<double>(r.shieldRestDays) * static_cast<double>(kSecondsPerDay));
            const bool charging = whole > rest && (now - part.dueAt) % whole >= whole - rest;
            part.on = !charging;
            if (EnergyShield* dome = reg.try_get<EnergyShield>(e)) {
                if (charging) {
                    sim_.collapseShield(e);
                    dome->downLeft = std::max(dome->downLeft, 2 * kClusterLookEvery);
                }
            } else {
                reg.emplace<EnergyShield>(e, EnergyShield{static_cast<float>(def.number("energyShield.hp", 300.0)), 0});
            }
            break;
        }
        default: break;
    }
}

// What the causers at work do to the map.
void ClusterSystem::refreshConditions(bool effects) {
    skyFactor_ = 1.0f;
    temperature_ = 0.0;
    blackout_ = false;
    toxic_ = false;
    drone_[0] = drone_[1] = -1;
    if (state_.clusters.empty()) {
        return;
    }
    const Rules r = rules();
    entt::registry& reg = sim_.things_->registry();
    std::vector<Entity> order;
    for (const auto [e, part] : reg.view<const ClusterPart>().each()) {
        if (part.role == ClusterRole::Causer && part.on && sim_.things_->spawned(e) && !reg.all_of<Stunned>(e)) {
            order.push_back(e);
        }
    }
    std::sort(order.begin(), order.end());
    const bool hour = effects && sim_.time_.tick && sim_.time_.seconds % kSecondsPerHour == 0;
    const DefId numb = sim_.defs_->idOf("Hediffs", "ResonanceSuppression");
    for (const Entity e : order) {
        const ClusterPart part = reg.get<ClusterPart>(e);
        MechCluster* cluster = findMutable(part.cluster);
        if (cluster == nullptr) {
            continue;
        }
        const Def& def = sim_.defs_->get(reg.get<Thing>(e).def);
        const std::string condition = def.text("warCluster.condition");
        const double strength = def.number("warCluster.strength", 1.0);
        if (condition == "sky") {
            skyFactor_ *= static_cast<float>(strength);
        } else if (condition == "climate") {
            // Whichever way hurts more: hotter where it is warm, colder where it is cold.
            temperature_ += sim_.weather_->yearMeanTemperature() >= 14.0 ? strength : -strength;
        } else if (condition == "blackout") {
            blackout_ = true;
        } else if (condition == "toxic") {
            toxic_ = true;
        } else if (condition == "drone") {
            int& level = drone_[cluster->female ? 1 : 0];
            level = std::max(level, static_cast<int>(strength));
        } else if (condition == "suppress") {
            if (hour && numb.valid()) {
                for (const auto [p, colonist] : reg.view<const Colonist>().each()) {
                    if (colonist.female == cluster->female && sim_.things_->spawned(p)) {
                        sim_.health_->setEnvironmentSeverity(p, numb, 1.0f);  // it wears off by itself in hours once the machine is gone
                    }
                }
            }
        } else if (condition == "weather") {
            if (effects && !cluster->weather.empty() &&
                (sim_.defs_->get(sim_.weather_->current()).defName() != cluster->weather || sim_.weather_->weatherEndsAt() - sim_.time_.seconds < kSecondsPerHour)) {
                sim_.weather_->force(cluster->weather, 24.0);
            }
        } else if (condition == "defoliate" && hour) {
            // The dead ring round it widens hour by hour; everything green in it wilts.
            const Position& at = reg.get<Position>(e);
            cluster->killed = std::min(r.defoliateM, cluster->killed + r.defoliateM / std::max(0.1f, r.defoliateDays * 24.0f));
            const int reach = static_cast<int>(std::ceil(cluster->killed));
            const CellPos middle = cellOf(at);
            for (int dy = -reach; dy <= reach; ++dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    const CellPos c{middle.x + dx, middle.y + dy, 0};
                    if (static_cast<float>(dx * dx + dy * dy) > cluster->killed * cluster->killed || !sim_.map_.inBounds(c) || !sim_.plants_->has(c)) {
                        continue;
                    }
                    Event ev;
                    ev.type = EventType::PlantRemoved;
                    ev.cell = c;
                    ev.def = sim_.plants_->defAt(c);
                    ev.message = "wilted";
                    sim_.plants_->remove(c);
                    sim_.events_.push_back(std::move(ev));
                }
            }
        }
    }
}

void ClusterSystem::step() {
    if (state_.empty()) {
        alarms_.clear();
        return;
    }
    const std::vector<Alarm> alarms = std::move(alarms_);
    alarms_.clear();
    for (const Alarm& a : alarms) {
        wake(a.cluster, a.role == ClusterRole::None ? "something hit one of its machines" : "one of its buildings was destroyed");
        if (const MechCluster* c = find(a.cluster); a.unspent && c != nullptr && c->phase != ClusterPhase::Beaten) {
            Rng own = takeRng();
            release(a.cluster, a.role, a.cell, own);
            giveRng(own);
        }
    }
    Rng rng = takeRng();
    const int64_t steps = sim_.time_.steps;
    // Pieces that strike the ground now, in the order they were sent.
    for (size_t i = 0; i < state_.falls.size();) {
        if (steps < state_.falls[i].landsAt) {
            ++i;
            continue;
        }
        const SkyFall fall = state_.falls[i];
        state_.falls.erase(state_.falls.begin() + static_cast<std::ptrdiff_t>(i));
        land(fall, rng);
    }
    giveRng(rng);
    const Rules r = rules();
    const int64_t now = sim_.time_.seconds;
    const bool look = steps % kClusterLookEvery == 0;
    std::vector<uint32_t> ids;
    for (const MechCluster& c : state_.clusters) {
        ids.push_back(c.id);
    }
    for (const uint32_t id : ids) {
        MechCluster& c = *findMutable(id);
        if (c.phase == ClusterPhase::Falling &&
            std::none_of(state_.falls.begin(), state_.falls.end(), [&](const SkyFall& f) { return f.cluster == id; })) {
            c.phase = ClusterPhase::Asleep;
        }
        if (look) {
            // A cell hurt badly enough sparks for a while and goes up, whoever still minds the cluster.
            for (const Entity e : parts(id)) {
                entt::registry& all = sim_.things_->registry();
                const HitPoints* hp = all.try_get<HitPoints>(e);
                ClusterPart& part = all.get<ClusterPart>(e);
                if (part.role == ClusterRole::Power && hp != nullptr && hp->current * 2 < hp->max && ++part.made > r.sparkSteps / kClusterLookEvery) {
                    sim_.combat_->damageBuilding(e, hp->current);
                }
            }
        }
        if (c.phase == ClusterPhase::Beaten) {
            continue;
        }
        if (look) {
            Rng own = takeRng();
            watch(c, own);
            if (c.phase != ClusterPhase::Beaten && c.phase != ClusterPhase::Falling && sim_.time_.tick) {
                own = takeRng();
                for (const Entity e : parts(id)) {
                    if (sim_.things_->registry().valid(e) && sim_.things_->registry().get<ClusterPart>(e).role != ClusterRole::None) {
                        work(c, e, own);
                    }
                }
                giveRng(own);
            }
        }
    }
    refreshConditions(true);
    // A beaten cluster is forgotten once its last piece has been taken away, or after a while.
    entt::registry& reg = sim_.things_->registry();
    if (look) {
        for (size_t i = 0; i < state_.clusters.size();) {
            const MechCluster& c = state_.clusters[i];
            if (c.phase != ClusterPhase::Beaten || now - c.bornAt < static_cast<int64_t>(r.beatenKeepDays) * kSecondsPerDay) {
                ++i;
                continue;
            }
            for (const Entity e : parts(c.id)) {
                reg.remove<ClusterPart>(e);
            }
            state_.clusters.erase(state_.clusters.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
}

// ---- What others ask --------------------------------------------------------------------------

bool ClusterSystem::causes(DisasterKind kind) const {
    return kind == DisasterKind::SolarFlare ? blackout_ : kind == DisasterKind::ToxicFallout && toxic_;
}

bool ClusterSystem::unsafe(CellPos cell) const {
    if (cell.level != 0) {
        return false;
    }
    for (const MechCluster& c : state_.clusters) {
        const int keep = c.radius + 14;
        const int dx = cell.x - c.centre.x;
        const int dy = cell.y - c.centre.y;
        if (c.phase != ClusterPhase::Beaten && dx * dx + dy * dy <= keep * keep) {
            return true;
        }
    }
    return false;
}

std::string ClusterSystem::statusOf(Entity e) const {
    const entt::registry& reg = sim_.things_->registry();
    const ClusterPart* part = reg.valid(e) ? reg.try_get<ClusterPart>(e) : nullptr;
    const MechCluster* c = part != nullptr ? find(part->cluster) : nullptr;
    if (c == nullptr) {
        return std::string();
    }
    const Def& def = sim_.defs_->get(reg.get<Thing>(e).def);
    if (c->phase == ClusterPhase::Beaten) {
        return "Dead. It can be taken apart.";
    }
    switch (part->role) {
        case ClusterRole::Causer: {
            const std::string effect = def.text("warCluster.effect");
            return part->on ? "Working: " + effect + "." : "Warming up. Soon: " + effect + ".";
        }
        case ClusterRole::Mortar: return "Shells the colony every two minutes, asleep or not.";
        case ClusterRole::Shield: return reg.all_of<EnergyShield>(e) && reg.get<EnergyShield>(e).downLeft == 0 ? def.text("warCluster.effect") + "." : "Its field is down for now.";
        case ClusterRole::Assembler:
            return part->asleep ? "Asleep. Awake, it makes a machine a day." : "Has made " + std::to_string(part->made) + " machines.";
        case ClusterRole::Capsule: return part->made > 0 ? "Empty." : "Machines sleep inside. It opens when the cluster wakes.";
        case ClusterRole::Beacon: return part->made > 0 ? "It has called for help." : "Calls more machines down when the cluster wakes.";
        case ClusterRole::Proximity: return c->noticed ? "It has seen someone." : "Wakes the cluster if anyone comes within 13 metres.";
        case ClusterRole::Countdown: {
            if (!part->asleep || c->wakesAt <= 0) {
                return "Its timer has run out.";
            }
            const int64_t hours = std::max<int64_t>(0, (c->wakesAt - sim_.time_.seconds) / kSecondsPerHour);
            return "Wakes the cluster in " + (hours >= 48 ? std::to_string(hours / 24) + " days." : std::to_string(hours) + " hours.");
        }
        case ClusterRole::Power: return part->made > 0 ? "It is sparking. Get away from it!" : "Unstable. Damage makes it explode.";
        default: return part->asleep ? "Asleep. Touch anything here and all of it wakes." : c->phase == ClusterPhase::Assault ? "Attacking the colony." : "Awake, guarding the cluster.";
    }
}

bool clusterAsleep(const entt::registry& reg, Entity e) {
    if (reg.any_of<DevStill, DevApart>(e)) {
        return true;  // the developer menu's targets and its two sides: no danger to the colony either (Fighters.h)
    }
    const ClusterPart* part = reg.try_get<ClusterPart>(e);
    return part != nullptr && part->asleep;
}

// ---- Saves ------------------------------------------------------------------------------------

ClusterState ClusterSystem::state() const {
    return state_;
}

void ClusterSystem::restore(const ClusterState& state) {
    state_ = state;
    refreshConditions(false);
}

void ClusterSystem::hashState(StateHasher& h) const {
    if (state_.empty() && state_.nextId == 1) {
        return;
    }
    h.add(state_.rngState);
    h.add(state_.rngIncrement);
    h.add(state_.nextId);
    for (const ClusterState::Boss& b : state_.bosses) {
        h.add(b.def.data(), b.def.size());
        h.add(b.called);
        h.add(b.fallen);
    }
    for (const MechCluster& c : state_.clusters) {
        h.add(c.id);
        h.add(static_cast<uint8_t>(c.phase));
        h.add(c.centre.x);
        h.add(c.centre.y);
        h.add(c.wakesAt);
        h.add(c.noticed);
        h.add(c.landed);
        h.add(c.killed);
    }
    for (const SkyFall& f : state_.falls) {
        h.add(f.id);
        h.add(f.cell.x);
        h.add(f.cell.y);
        h.add(f.landsAt);
    }
}

void ClusterSystem::hashPart(Entity e, StateHasher& h) const {
    if (const ClusterPart* p = sim_.things_->registry().try_get<ClusterPart>(e)) {
        h.add(p->cluster);
        h.add(p->asleep);
        h.add(p->dueAt);
        h.add(p->made);
        h.add(p->lastHp);
        h.add(p->on);
    }
}

}  // namespace colony
