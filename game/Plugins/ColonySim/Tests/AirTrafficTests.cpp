// Many aircraft at once (docs/design/air-traffic.md): who gets which place, waiting in the air, keeping apart, people underneath, the
// landing zone, goods from orbit, hangars and roof pads.

#include "ColonySim/AirTraffic.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"

#include <doctest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define TRAF_REQUIRE(...)                                   \
    do {                                                    \
        const bool trafOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(trafOk, #__VA_ARGS__);                \
        if (!trafOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

// The game's defs and a hangar stand like the hangar kit's.
std::shared_ptr<const DefDatabase> trafDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const auto read = [](const fs::path& p) {
            std::ifstream in(p, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            return ss.str();
        };
        const fs::path root = fs::path(COLONY_DATA_DIR) / "defs";
        std::vector<DefSource> sources;
        for (const fs::directory_entry& f : fs::recursive_directory_iterator(root)) {
            const fs::path rel = fs::relative(f.path(), root);
            if (f.is_regular_file() && f.path().extension() == ".json" && std::next(rel.begin()) != rel.end()) {
                DefSource s;
                s.kind = rel.begin()->generic_string();
                s.name = rel.generic_string();
                s.text = read(f.path());
                // The hangar kit's trusses reach further than a wall does; here every wall reaches that far.
                if (const size_t at = s.text.find("\"ceilingSupportCells\": 6"); s.name == "Rules/Rules.json" && at != std::string::npos) {
                    s.text.replace(at, 24, "\"ceilingSupportCells\": 9");
                }
                sources.push_back(std::move(s));
            }
        }
        DefSource stand;
        stand.kind = "Things";
        stand.name = "Things/TestStand.json";
        stand.text = R"([{"defName": "TestAircraftStand", "parent": "BuildingBase", "label": "aircraft stand", "size": [14, 17], "passability": "Standable",
            "aircraftStand": {"length": 17, "width": 14, "height": 4.9}, "building": {"solid": false}, "stats": {"maxHitPoints": 200}}])";
        sources.push_back(std::move(stand));
        std::sort(sources.begin(), sources.end(), [](const DefSource& l, const DefSource& r) { return l.name < r.name; });
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, read(fs::path(COLONY_DATA_DIR) / "tuning.json"), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> trafSim(int size = 256) {
    auto sim = std::make_unique<Sim>(SimSettings{7, size, 0, 0, true}, trafDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            sim->plants().remove(CellPos{x, y, 0});  // open ground everywhere
        }
    }
    return sim;
}

uint32_t trafCraft(Sim& sim, const char* def, float x, float y, float yaw = 0.0f, uint32_t faction = 1) {
    uint32_t id = 0;
    std::string why;
    CHECK_MESSAGE(sim.aircraft().spawn(sim.defs().idOf("Things", def), x, y, yaw, faction, id, why), why);
    return id;
}

// Coming in from outside, as from a trip.
uint32_t trafArrive(Sim& sim, const char* def, float x, float y, float toX, float toY) {
    uint32_t id = 0;
    std::string why;
    CHECK_MESSAGE(sim.aircraft().arrive(sim.defs().idOf("Things", def), x, y, toX, toY, 0.0f, 1, id, why), why);
    sim.aircraft().arrivedNew(id, toX, toY, 0);
    return id;
}

// A pad of 2 x 2 m slabs, `nx` by `ny` of them.
bool trafPad(Sim& sim, int x, int y, int nx, int ny, int level = 0) {
    bool ok = true;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            ok = ok && sim.things().spawn("SP_Pad_Plain_A", CellPos{x + 2 * i, y + 2 * j, level}) != kNoEntity;
        }
    }
    return ok;
}

void trafOrder(Sim& sim, uint32_t id, AircraftOrder order, float x = 0.0f, float y = 0.0f) {
    std::string why;
    CHECK_MESSAGE(sim.aircraft().order(id, order, x, y, why), why);
}

bool trafDown(const Sim& sim, uint32_t id) {
    const Aircraft* a = sim.aircraft().find(id);
    return a != nullptr && (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling);
}

bool trafAllDown(const Sim& sim) {
    for (const Aircraft& a : sim.aircraft().all()) {
        if (!trafDown(sim, a.id)) {
            return false;
        }
    }
    return true;
}

CraftBox trafBox(const Sim& sim, const Aircraft& a) { return AirTraffic::boxOf(*sim.aircraft().spec(a.def), a.x, a.y, a.yaw); }

// Pairs of craft whose hulls are in one another now, in the air or on the ground.
int trafTouching(const Sim& sim) {
    int n = 0;
    const std::vector<Aircraft>& all = sim.aircraft().all();
    for (size_t i = 0; i < all.size(); ++i) {
        for (size_t j = i + 1; j < all.size(); ++j) {
            const float tall = 0.5f * (sim.aircraft().spec(all[i].def)->size[2] + sim.aircraft().spec(all[j].def)->size[2]);
            const bool hit = std::fabs(all[i].z - all[j].z) < tall && craftBoxesMeet(trafBox(sim, all[i]), trafBox(sim, all[j]), 0.0f);
            n += hit ? 1 : 0;
            if (hit && std::getenv("TRAF_LOG") != nullptr) {
                for (const Aircraft* a : {&all[i], &all[j]}) {
                    std::printf("%lld %s %u %s o%d c%d (%.1f %.1f %.1f) v(%.1f %.1f %.1f) | ", static_cast<long long>(sim.time().steps), sim.defs().get(a->def).defName().c_str(), a->id,
                                aircraftPhaseName(a->phase), static_cast<int>(a->order), a->cleared ? 1 : 0, a->x, a->y, a->z, a->vx, a->vy, a->vz);
                }
                std::printf("\n");
            }
        }
    }
    return n;
}

// Steps until everything is down; returns the steps, or -1. Counts the pairs that ever touched.
int trafUntilDown(Sim& sim, int most, int& touched) {
    for (int i = 0; i < most; ++i) {
        sim.step();
        touched += trafTouching(sim);
        if (trafAllDown(sim)) {
            return i;
        }
    }
    return -1;
}

const char* const kTrafKinds[] = {"Gunship_Kestrel", "Drone_Skyrider", "Shuttle_Flyer"};

// A hangar like the kit's: 16 wide and 19 deep, open floor, walls, a 14 m motor door on its north side, a stand, a pad in front. The
// stand's middle is at (x + 8, y + 9).
bool trafHangar(Sim& sim, int x, int y) {
    bool ok = true;
    for (int cy = y; cy < y + 20; ++cy) {
        for (int cx = x; cx < x + 16; ++cx) {
            const bool side = cx == x || cx == x + 15 || cy == y;
            const bool front = cy == y + 19;
            if (side || front) {
                const bool door = front && !side;
                ok = ok && sim.things().spawn(door ? "SP_D_Roller" : "Wall", CellPos{cx, cy, 0}) != kNoEntity;
            }
        }
    }
    ok = ok && sim.things().spawn("TestAircraftStand", CellPos{x + 1, y + 1, 0}) != kNoEntity;
    ok = ok && trafPad(sim, x, y + 21, 8, 8);
    for (int cy = y; cy < y + 20; ++cy) {
        for (int cx = x; cx < x + 16; ++cx) {
            const_cast<Map&>(sim.map()).setUpperFloor(CellPos{cx, cy, 1}, true);
        }
    }
    sim.step();
    return ok;
}

}  // namespace

TEST_CASE("Air traffic: the room a craft takes, and whether two of them meet") {
    const CraftBox a{0.0f, 0.0f, 0.0f, 10.0f, 4.0f};
    CHECK(craftBoxesMeet(a, CraftBox{9.0f, 0.0f, 0.0f, 10.0f, 4.0f}, 0.0f));
    CHECK_FALSE(craftBoxesMeet(a, CraftBox{11.0f, 0.0f, 0.0f, 10.0f, 4.0f}, 0.0f));
    CHECK(craftBoxesMeet(a, CraftBox{11.0f, 0.0f, 0.0f, 10.0f, 4.0f}, 1.5f));
    CHECK_FALSE(craftBoxesMeet(a, CraftBox{0.0f, 7.5f, 0.0f, 10.0f, 4.0f}, 0.0f));
    CHECK(craftBoxesMeet(a, CraftBox{0.0f, 6.5f, 1.5707963f, 10.0f, 4.0f}, 0.0f));
    CHECK(craftBoxHolds(a, 4.9f, 1.9f, 0.0f));
    CHECK_FALSE(craftBoxHolds(a, 4.9f, 2.1f, 0.0f));
    auto sim = trafSim(64);
    const AircraftSpec* kestrel = sim->aircraft().spec(sim->defs().idOf("Things", "Gunship_Kestrel"));
    TRAF_REQUIRE(kestrel != nullptr);
    CHECK(kestrel->size[0] == doctest::Approx(13.5f));
    CHECK(kestrel->size[1] == doctest::Approx(11.5f));
}

TEST_CASE("Air traffic: craft come in together, take the free pads, and the rest wait in the air until one is free") {
    auto sim = trafSim();
    TRAF_REQUIRE(trafPad(*sim, 100, 120, 8, 8));
    TRAF_REQUIRE(trafPad(*sim, 124, 120, 8, 8));
    std::vector<uint32_t> ids;
    for (int i = 0; i < 4; ++i) {
        ids.push_back(trafArrive(*sim, "Shuttle_Flyer", 40.0f, 60.0f + 25.0f * static_cast<float>(i), 128.0f, 128.0f));
    }
    int touched = 0;
    int waited = 0;
    int most = 0;
    for (int i = 0; i < 540; ++i) {
        sim->step();
        touched += trafTouching(*sim);
        int now = 0;
        for (const uint32_t id : ids) {
            now += sim->aircraft().waiting(*sim->aircraft().find(id)) ? 1 : 0;
        }
        most = std::max(most, now);
        waited += now > 0 ? 1 : 0;
    }
    CHECK(most == 2);  // two pads, four craft
    CHECK(waited > 300);
    // Those that waited long enough take open ground, beside the pads and never on one another.
    CHECK(trafUntilDown(*sim, 9000, touched) >= 0);
    CHECK(touched == 0);
    std::set<int> pads;
    int onPads = 0;
    for (const StarPad& pad : sim->starPorts().pads()) {
        onPads += sim->starPorts().onPad(pad) != nullptr ? 1 : 0;
    }
    CHECK(onPads == 2);
}

TEST_CASE("Air traffic: the one that waits gets the pad as soon as it is free") {
    auto sim = trafSim();
    TRAF_REQUIRE(trafPad(*sim, 120, 120, 8, 8));
    const uint32_t first = trafCraft(*sim, "Shuttle_Flyer", 128.0f, 128.0f);
    const uint32_t second = trafArrive(*sim, "Gunship_Kestrel", 60.0f, 128.0f, 128.0f, 128.0f);
    for (int i = 0; i < 240; ++i) {
        sim->step();
    }
    CHECK(sim->aircraft().waiting(*sim->aircraft().find(second)));
    CHECK(sim->aircraft().remove(first));
    for (int i = 0; i < 3000 && !trafDown(*sim, second); ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(second);
    CHECK(trafDown(*sim, second));
    CHECK(std::hypot(a->x - 128.0f, a->y - 128.0f) < 0.5f);
}

TEST_CASE("Air traffic: thirty craft of every kind go up, patrol and come home at once, and none ever touches another") {
    auto sim = trafSim();
    std::vector<uint32_t> ids;
    std::vector<std::pair<float, float>> homes;
    for (int i = 0; i < 30; ++i) {
        const float x = 60.0f + 20.0f * static_cast<float>(i % 6);
        const float y = 60.0f + 20.0f * static_cast<float>(i / 6);
        ids.push_back(trafCraft(*sim, kTrafKinds[i % 3], x, y));
        homes.emplace_back(x, y);
    }
    for (const uint32_t id : ids) {
        trafOrder(*sim, id, AircraftOrder::Patrol, 120.0f, 120.0f);  // all round one spot
    }
    int touched = 0;
    int up = 0;
    for (int i = 0; i < 1800; ++i) {
        sim->step();
        touched += trafTouching(*sim);
    }
    for (const uint32_t id : ids) {
        up += sim->aircraft().find(id)->phase == AircraftPhase::Flying ? 1 : 0;
    }
    CHECK(up == 30);
    CHECK(touched == 0);
    for (const uint32_t id : ids) {
        trafOrder(*sim, id, AircraftOrder::Return);
    }
    touched = 0;
    CHECK(trafUntilDown(*sim, 9000, touched) >= 0);
    CHECK(touched == 0);
    for (size_t i = 0; i < ids.size(); ++i) {
        const Aircraft* a = sim->aircraft().find(ids[i]);
        CHECK(std::hypot(a->x - homes[i].first, a->y - homes[i].second) < 3.0f);
    }
}

TEST_CASE("Air traffic: a painted landing zone takes the colony's own craft side by side, and a visitors' shuttle beside them") {
    auto sim = trafSim();
    const CellRect zone{100, 100, 50, 40, 0};
    TRAF_REQUIRE(sim->landing().paintZone(zone, true) > 0);
    for (int i = 0; i < 9; ++i) {
        trafArrive(*sim, kTrafKinds[i % 3], 30.0f, 20.0f + 24.0f * static_cast<float>(i), 128.0f, 128.0f);
    }
    int touched = 0;
    CHECK(trafUntilDown(*sim, 9000, touched) >= 0);
    CHECK(touched == 0);
    int inside = 0;
    for (const Aircraft& a : sim->aircraft().all()) {
        inside += zone.contains(CellPos{static_cast<int>(a.x), static_cast<int>(a.y), 0}) ? 1 : 0;
    }
    CHECK(inside == 9);
    uint32_t shuttle = 0;
    std::string why;
    ShuttleOrder order;
    order.nearX = 128.0f;
    order.nearY = 128.0f;
    TRAF_REQUIRE(sim->landing().land(order, shuttle, why));
    const CellRect at = sim->landing().footprint(*sim->landing().find(shuttle));
    const CraftBox box{static_cast<float>(at.minX) + static_cast<float>(at.sizeX) * 0.5f, static_cast<float>(at.minY) + static_cast<float>(at.sizeY) * 0.5f, 0.0f,
                       static_cast<float>(at.sizeX), static_cast<float>(at.sizeY)};
    for (const Aircraft& a : sim->aircraft().all()) {
        CHECK_FALSE(craftBoxesMeet(box, trafBox(*sim, a), 0.0f));
    }
    // And the other way round: a craft that comes now keeps off the shuttle.
    const uint32_t late = trafArrive(*sim, "Gunship_Kestrel", 30.0f, 128.0f, box.x, box.y);
    for (int i = 0; i < 6000 && !trafDown(*sim, late); ++i) {
        sim->step();
    }
    CHECK(trafDown(*sim, late));
    CHECK_FALSE(craftBoxesMeet(box, trafBox(*sim, *sim->aircraft().find(late)), 0.0f));
}

TEST_CASE("Air traffic: its place built over or blown away while it is out, it finds another; one coming down goes round again") {
    auto sim = trafSim();
    TRAF_REQUIRE(trafPad(*sim, 120, 120, 8, 8));
    TRAF_REQUIRE(trafPad(*sim, 150, 120, 8, 8));
    const uint32_t id = trafCraft(*sim, "Gunship_Kestrel", 128.0f, 128.0f);
    trafOrder(*sim, id, AircraftOrder::Patrol, 128.0f, 128.0f);
    for (int i = 0; i < 900; ++i) {
        sim->step();
    }
    trafOrder(*sim, id, AircraftOrder::Return);
    for (int i = 0; i < 3000 && !(sim->aircraft().find(id)->phase == AircraftPhase::Landing && sim->aircraft().find(id)->z - sim->map().heightAt(128.0f, 128.0f) < 8.0f); ++i) {
        sim->step();
    }
    TRAF_REQUIRE(sim->aircraft().find(id)->phase == AircraftPhase::Landing);
    // Somebody puts a wall up in the middle of it.
    std::vector<Entity> slabs;
    for (const auto [e, foot] : sim->things().registry().view<const Footprint>().each()) {
        if (foot.rect().contains(CellPos{128, 128, 0})) {
            slabs.push_back(e);
        }
    }
    for (const Entity e : slabs) {
        sim->things().destroy(e);
    }
    TRAF_REQUIRE(sim->things().spawn("Wall", CellPos{128, 128, 0}) != kNoEntity);
    for (int i = 0; i < 40; ++i) {
        sim->step();
    }
    CHECK(sim->aircraft().find(id)->phase == AircraftPhase::Flying);
    for (int i = 0; i < 4000 && !trafDown(*sim, id); ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(trafDown(*sim, id));
    CHECK(std::hypot(a->x - 158.0f, a->y - 128.0f) < 0.5f);  // the other pad
}

TEST_CASE("Air traffic: people and animals on the spot are blown aside step by step, never moved in one go") {
    auto sim = trafSim();
    const uint32_t id = trafCraft(*sim, "Shuttle_Flyer", 128.0f, 128.0f);
    trafOrder(*sim, id, AircraftOrder::Patrol, 128.0f, 128.0f);
    for (int i = 0; i < 900; ++i) {
        sim->step();
    }
    std::vector<Entity> under;
    for (int i = 0; i < 8; ++i) {
        under.push_back(sim->things().spawn("Human", CellPos{123 + i, 127 + i % 3, 0}));
        sim->jobs().addWorker(under.back());
        sim->things().registry().emplace<Colonist>(under.back());
        sim->submit(DraftCommand{under.back(), true});
    }
    trafOrder(*sim, id, AircraftOrder::Return);
    float jump = 0.0f;
    for (int i = 0; i < 6000 && !trafDown(*sim, id); ++i) {
        std::vector<Position> before;
        for (const Entity e : under) {
            before.push_back(sim->things().registry().get<Position>(e));
        }
        sim->step();
        for (size_t k = 0; k < under.size(); ++k) {
            const Position& now = sim->things().registry().get<Position>(under[k]);
            jump = std::max(jump, std::hypot(now.x - before[k].x, now.y - before[k].y));
        }
    }
    CHECK(trafDown(*sim, id));
    CHECK(jump < 0.4f);
    const CraftBox box = trafBox(*sim, *sim->aircraft().find(id));
    for (const Entity e : under) {
        const Position& p = sim->things().registry().get<Position>(e);
        CHECK_FALSE(craftBoxHolds(box, p.x, p.y, 0.0f));
    }
}

TEST_CASE("Air traffic: on patrol a craft turns home by itself, low on fuel or badly hit; dry over another it comes down beside it") {
    auto sim = trafSim();
    const uint32_t thirsty = trafCraft(*sim, "Gunship_Kestrel", 100.0f, 100.0f);
    const uint32_t hurt = trafCraft(*sim, "Gunship_Kestrel", 130.0f, 100.0f);
    const AircraftSpec& s = *sim->aircraft().spec(sim->aircraft().find(hurt)->def);
    sim->aircraft().setCondition(thirsty, s.maxHp, 0.12f * s.fuelTank);
    trafOrder(*sim, thirsty, AircraftOrder::Patrol, 115.0f, 110.0f);
    trafOrder(*sim, hurt, AircraftOrder::Patrol, 115.0f, 110.0f);
    for (int i = 0; i < 600; ++i) {
        sim->step();
    }
    sim->aircraft().damage(hurt, 1.6f * s.maxHp, kNoEntity);  // most of it stopped by its armour
    CHECK(sim->aircraft().find(hurt)->hp > 0.0f);
    for (int i = 0; i < 6000 && !trafAllDown(*sim); ++i) {
        sim->step();
    }
    CHECK(trafAllDown(*sim));
    CHECK(std::hypot(sim->aircraft().find(hurt)->x - 130.0f, sim->aircraft().find(hurt)->y - 100.0f) < 3.0f);
    CHECK(sim->aircraft().find(thirsty)->fuel > 0.0f);

    // Another, dry over a parked craft.
    const uint32_t dry = trafCraft(*sim, "Shuttle_Flyer", 160.0f, 160.0f);
    trafOrder(*sim, dry, AircraftOrder::Patrol, 160.0f, 160.0f);
    for (int i = 0; i < 900; ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(dry);
    const uint32_t below = trafCraft(*sim, "Gunship_Kestrel", a->x, a->y);
    sim->aircraft().setCondition(dry, 1400.0f, 0.0f);
    int touched = 0;
    CHECK(trafUntilDown(*sim, 4000, touched) >= 0);
    CHECK(touched == 0);
    CHECK_FALSE(craftBoxesMeet(trafBox(*sim, *sim->aircraft().find(dry)), trafBox(*sim, *sim->aircraft().find(below)), 0.0f));
}

TEST_CASE("Air traffic: a crowded sky is saved and loaded, and plays on the same") {
    auto sim = trafSim();
    TRAF_REQUIRE(trafPad(*sim, 120, 120, 8, 8));
    sim->landing().paintZone(CellRect{150, 100, 20, 20, 0}, true);
    for (int i = 0; i < 9; ++i) {
        trafArrive(*sim, kTrafKinds[i % 3], 30.0f, 20.0f + 24.0f * static_cast<float>(i), 128.0f, 128.0f);
    }
    for (int i = 0; i < 500; ++i) {
        sim->step();
    }
    int waits = 0;
    for (const Aircraft& a : sim->aircraft().all()) {
        waits += sim->aircraft().waiting(a) ? 1 : 0;
    }
    CHECK(waits > 0);
    SaveLoadResult loaded = loadSim(saveSim(*sim), trafDefs());
    TRAF_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 1500; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Air traffic: before a hangar a craft is rolled in through its door, and out again before it takes off") {
    auto sim = trafSim();
    TRAF_REQUIRE(trafHangar(*sim, 100, 100));
    // Stand (108, 109.5), pad (108, 129), nose north.
    const uint32_t id = trafArrive(*sim, "Gunship_Kestrel", 40.0f, 129.0f, 108.0f, 129.0f);
    float jump = 0.0f;
    const auto run = [&](int steps, const std::function<bool(const Aircraft&)>& until) {
        for (int i = 0; i < steps; ++i) {
            const Aircraft was = *sim->aircraft().find(id);
            sim->step();
            const Aircraft& a = *sim->aircraft().find(id);
            jump = std::max(jump, std::hypot(a.x - was.x, a.y - was.y) / 1.0f);
            if (was.phase == AircraftPhase::Taxiing || was.phase == AircraftPhase::Parked) {
                CHECK(std::fabs(a.z - was.z) < 0.2f);
            }
            if (until(a)) {
                return true;
            }
        }
        return false;
    };
    TRAF_REQUIRE(run(6000, [](const Aircraft& a) { return a.phase == AircraftPhase::Taxiing; }));
    CHECK(std::hypot(sim->aircraft().find(id)->x - 108.0f, sim->aircraft().find(id)->y - 129.0f) < 0.5f);
    TRAF_REQUIRE(run(3000, [](const Aircraft& a) { return a.phase == AircraftPhase::Parked; }));
    CHECK(std::hypot(sim->aircraft().find(id)->x - 108.0f, sim->aircraft().find(id)->y - 109.5f) < 0.1f);
    CHECK(std::fabs(sim->aircraft().find(id)->z - sim->map().heightAt(108.0f, 109.5f)) < 0.3f);  // on the floor, not on the roof
    // With one in the hangar its pad is kept clear.
    const uint32_t other = trafArrive(*sim, "Shuttle_Flyer", 200.0f, 129.0f, 108.0f, 129.0f);
    for (int i = 0; i < 6000 && !trafDown(*sim, other); ++i) {
        sim->step();
    }
    CHECK(trafDown(*sim, other));
    CHECK_FALSE(craftBoxHolds(CraftBox{108.0f, 129.0f, 0.0f, 16.0f, 16.0f}, sim->aircraft().find(other)->x, sim->aircraft().find(other)->y, 0.0f));
    // Out: rolled to the pad, then up; and home again into the hangar.
    trafOrder(*sim, id, AircraftOrder::Patrol, 128.0f, 128.0f);
    CHECK(sim->aircraft().find(id)->phase == AircraftPhase::Taxiing);
    TRAF_REQUIRE(run(3000, [](const Aircraft& a) { return a.phase == AircraftPhase::Spooling; }));
    CHECK(std::hypot(sim->aircraft().find(id)->x - 108.0f, sim->aircraft().find(id)->y - 129.0f) < 0.5f);
    TRAF_REQUIRE(run(2000, [](const Aircraft& a) { return a.phase == AircraftPhase::Flying; }));
    trafOrder(*sim, id, AircraftOrder::Return);
    TRAF_REQUIRE(run(6000, [](const Aircraft& a) { return a.phase == AircraftPhase::Taxiing; }));
    TRAF_REQUIRE(run(3000, [](const Aircraft& a) { return a.phase == AircraftPhase::Parked; }));
    CHECK(std::hypot(sim->aircraft().find(id)->x - 108.0f, sim->aircraft().find(id)->y - 109.5f) < 0.1f);
    CHECK(jump < 1.2f);
    // Something parked before the door: it says so and stays in.
    trafCraft(*sim, "Shuttle_Flyer", 108.0f, 129.0f);
    std::string why;
    CHECK_FALSE(sim->aircraft().order(id, AircraftOrder::Patrol, 128.0f, 128.0f, why));
    CHECK_FALSE(why.empty());
    CHECK(sim->aircraft().find(id)->phase == AircraftPhase::Parked);
}

TEST_CASE("Air traffic: a pad on a flat roof is landed on like any other") {
    auto sim = trafSim(128);
    for (int x = 40; x < 60; ++x) {
        for (int y = 40; y < 60; ++y) {
            if (x == 40 || x == 59 || y == 40 || y == 59 || (x % 5 == 0 && y % 5 == 0)) {
                sim->things().spawn("Wall", CellPos{x, y, 0});
                const_cast<Map&>(sim->map()).setUpperFloor(CellPos{x, y, 1}, true);
                sim->things().spawn("Wall", CellPos{x, y, 1});
            }
            const_cast<Map&>(sim->map()).setUpperFloor(CellPos{x, y, 1}, true);
            const_cast<Map&>(sim->map()).setUpperFloor(CellPos{x, y, 2}, true);
        }
    }
    TRAF_REQUIRE(trafPad(*sim, 42, 42, 8, 8, 2));
    TRAF_REQUIRE(sim->starPorts().pads().size() == 1);
    CHECK(sim->starPorts().pads().front().level == 2);
    const uint32_t id = trafArrive(*sim, "Shuttle_Flyer", 100.0f, 50.0f, 64.0f, 64.0f);
    for (int i = 0; i < 4000 && !trafDown(*sim, id); ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(trafDown(*sim, id));
    CHECK(std::hypot(a->x - 50.0f, a->y - 50.0f) < 0.5f);
    CHECK(sim->airTraffic().levelAt(a->x, a->y, a->z) == 2);
    CHECK(sim->starPorts().onPad(sim->starPorts().pads().front()) == a);
    // Somebody up there gets in; from the ground below nobody can.
    const Entity low = sim->things().spawn("Human", CellPos{61, 50, 0});
    const Entity up = sim->things().spawn("Human", CellPos{53, 52, 2});
    std::string why;
    for (const Entity e : {low, up}) {
        sim->things().registry().emplace<Colonist>(e);
        sim->jobs().addWorker(e);
    }
    sim->things().registry().get<Position>(low).x = a->x + 2.0f;
    CHECK_FALSE(sim->aircraft().mount(id, low, why));
    CHECK_MESSAGE(sim->aircraft().mount(id, up, why), why);
}

TEST_CASE("Air traffic: goods from orbit and pods without an aim come down in the landing zone, clear of the craft in it") {
    auto sim = trafSim();
    const CellRect zone{160, 60, 20, 20, 0};
    TRAF_REQUIRE(sim->landing().paintZone(zone, true) > 0);
    const uint32_t parked = trafCraft(*sim, "Gunship_Kestrel", 170.0f, 70.0f);
    CellPos at;
    TRAF_REQUIRE(sim->landing().goodsSpot(at));
    CHECK(zone.contains(at));
    CHECK_FALSE(craftBoxHolds(trafBox(*sim, *sim->aircraft().find(parked)), static_cast<float>(at.x) + 0.5f, static_cast<float>(at.y) + 0.5f, 0.3f));
    const Entity pawn = sim->things().spawn("Human", CellPos{20, 20, 0});
    CHECK(zone.contains(sim->pods().landHere({pawn}, {}, CellPos{-1, -1, 0})));
}

TEST_CASE("Air traffic: a hundred craft in the air at once cost little and all get down") {
    auto sim = trafSim();
    for (int i = 0; i < 6; ++i) {
        TRAF_REQUIRE(trafPad(*sim, 90 + 20 * (i % 3), 90 + 20 * (i / 3), 8, 8));
    }
    TRAF_REQUIRE(sim->landing().paintZone(CellRect{30, 150, 180, 70, 0}, true) > 0);
    for (int i = 0; i < 100; ++i) {
        const float turn = 6.2831853f * static_cast<float>(i) / 25.0f;
        const float far = 150.0f + 40.0f * static_cast<float>(i / 25);
        trafArrive(*sim, kTrafKinds[i % 3], 128.0f + far * std::cos(turn), 128.0f + far * std::sin(turn), 128.0f, 128.0f);
    }
    int touched = 0;
    double worst = 0.0;
    double total = 0.0;
    int steps = 0;
    for (; steps < 12000 && !trafAllDown(*sim); ++steps) {
        const auto before = std::chrono::steady_clock::now();
        sim->aircraft().step(sim->time().steps);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        worst = std::max(worst, ms);
        total += ms;
        sim->step();
        touched += trafTouching(*sim);
    }
    MESSAGE("100 craft: ", total / steps, " ms a step, worst ", worst, " ms, down after ", steps, " steps");
    CHECK(trafAllDown(*sim));
    CHECK(touched == 0);
}
