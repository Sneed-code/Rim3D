// The big city breaking on its own map (docs/design/city-breaking.md): weapons reach it by the same calls as everything else, what comes down lies
// in the way and is run from, a save keeps it, and it mends when nobody is there.
#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Map.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

#define CITYDAMAGE_NEED(...)                                \
    do {                                                    \
        const bool needOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(needOk);                                      \
        if (!needOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> cityDamageDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct CityDamageVisit {
    std::unique_ptr<Sim> colony;
    Sim* map = nullptr;
    int tile = -1;
};

CityDamageVisit cityDamageTravel() {
    CityDamageVisit t;
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    t.colony = std::make_unique<Sim>(s, cityDamageDefs());
    t.tile = t.colony->world() != nullptr ? cityTile(*t.colony->world(), *cityDamageDefs()) : -1;
    for (const auto& [action, text] : std::vector<std::pair<GodModeAction, std::string>>{{GodModeAction::SafeOn, ""}, {GodModeAction::PeaceOn, ""}, {GodModeAction::Travel, std::to_string(t.tile)}}) {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        t.colony->submit(c);
        t.colony->step();
    }
    t.map = t.colony->otherMap(t.tile);
    if (t.map != nullptr) {
        t.colony->stepMany(16);
    }
    return t;
}

// A house of four storeys or more, well inside the map.
int cityDamageHouse(const Sim& map) {
    const CityDamage& d = *map.cityDamage();
    for (std::size_t n = 0; n < d.breaking().houses().size(); ++n) {
        const district::Breaking::House& h = d.breaking().houses()[n];
        const double x = h.x + static_cast<double>(d.originX()), y = h.y + static_cast<double>(d.originY());
        if (h.ns >= 4 && !h.wide && h.whole < 0 && x > 40 && y > 40 && x < map.map().width() - 40 && y < map.map().height() - 40) {
            return static_cast<int>(n);
        }
    }
    return -1;
}

void cityDamageBlast(Sim& map, float x, float y, float z, float damage, uint64_t seed) {
    Explosion ex;
    ex.x = x;
    ex.y = y;
    ex.z = z;
    ex.radius = 5.0f;
    ex.damage = damage;
    ex.damageType = map.defs().idOf("DamageTypes", "Bomb");
    ex.seed = seed;
    map.combat().explode(ex);
}

}  // namespace

TEST_CASE("city damage: a shot meets the front itself and breaks it, a blast brings a house down, a save keeps it, time mends it") {
    CityDamageVisit t = cityDamageTravel();
    CITYDAMAGE_NEED(t.map != nullptr && t.map->cityDamage() != nullptr);
    Sim& map = *t.map;
    CityDamage& damage = *map.cityDamage();
    CHECK(damage.marks().empty());
    const int house = cityDamageHouse(map);
    CITYDAMAGE_NEED(house >= 0);
    const district::Breaking::House h = damage.breaking().houses()[static_cast<std::size_t>(house)];
    const float hx = static_cast<float>(h.x) + damage.originX(), hy = static_cast<float>(h.y) + damage.originY(), z = damage.originZ();
    const float c = static_cast<float>(h.c), s = static_cast<float>(h.s), hd = static_cast<float>(h.d), hw = static_cast<float>(h.w);

    // A line of fire at its front.
    const float out = hd * 0.5f + 5.0f;
    const TraceHit met = map.combat().trace(hx + s * out, hy - c * out, z + 1.5f, hx, hy, z + 1.5f, 0, kNoEntity, CellPos{-1, -1, 0}, false, nullptr, true);
    CHECK(met.kind != ProjectileHitKind::None);

    const CellPos in{static_cast<int>(hx), static_cast<int>(hy), 0};
    CHECK(damage.breakable(in));
    CHECK(map.map().passage(in) == Passage::Blocked);
    bool ran = false;
    int broke = 0;
    for (int n = 0; n < 40 && damage.breaking().standing(house) > 0.0; ++n) {
        const float along = static_cast<float>(n % 5 - 2) * hw * 0.2f, deep = (static_cast<float>(n / 5 % 4) - 1.5f) * hd * 0.25f;
        cityDamageBlast(map, hx + c * along - s * deep, hy + s * along + c * deep, z + 1.5f, 900.0f, static_cast<uint64_t>(n) + 1);
        for (int k = 0; k < 150; ++k) {
            t.colony->step();
            std::vector<GrenadeDanger> run;
            damage.dangers(run);
            ran = ran || !run.empty();
            broke += static_cast<int>(std::count_if(map.events().begin(), map.events().end(), [](const Event& e) { return e.type == EventType::CityBroke; }));
        }
    }
    CHECK(damage.breaking().standing(house) == doctest::Approx(0.0));
    CHECK(ran);
    CHECK(broke > 0);
    CHECK(map.map().passage(in) == Passage::Blocked);  // a heap is climbed by nobody
    CHECK_FALSE(damage.breakable(in));

    // Saved and loaded: the same marks, and the same game.
    const std::vector<district::BreakMark> marks = damage.marks();
    CHECK(!marks.empty());
    const SaveLoadResult loaded = loadSim(saveSim(*t.colony), cityDamageDefs());
    INFO(loaded.error);
    CITYDAMAGE_NEED(loaded.sim != nullptr);
    Sim* const there = loaded.sim->otherMap(t.tile);
    CITYDAMAGE_NEED(there != nullptr && there->cityDamage() != nullptr);
    CHECK(there->cityDamage()->marks().size() == marks.size());
    CHECK(there->cityDamage()->breaking().standing(house) == doctest::Approx(0.0));
    CHECK(there->map().passage(in) == Passage::Blocked);
    CHECK(there->stateHash() == map.stateHash());

    // Months later it stands again, and the ground is as it was.
    damage.mend(map.time().seconds + 86400LL * 400);
    CHECK(damage.marks().empty());
    CHECK(damage.breaking().standing(house) == doctest::Approx(1.0));
    CHECK(damage.breakable(in));
    int differ = 0;
    const CityDamageVisit fresh = cityDamageTravel();
    CITYDAMAGE_NEED(fresh.map != nullptr);
    for (int y = 0; y < map.map().height(); ++y) {
        for (int x = 0; x < map.map().width(); ++x) {
            const CellPos at{x, y, 0};
            differ += map.map().passage(at) != fresh.map->map().passage(at) || map.map().obstacleDm(at) != fresh.map->map().obstacleDm(at) ? 1 : 0;
        }
    }
    CHECK(differ == 0);
}
