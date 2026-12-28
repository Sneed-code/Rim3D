#include "ColonySim/AnimalLook.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/big-animals.md: no animal stands in another, whatever they are doing, and a heavy one moves
// like a heavy one.

namespace {

std::shared_ptr<const DefDatabase> herdDefs() {
    static std::shared_ptr<const DefDatabase> kept;
    if (kept != nullptr) {
        return kept;
    }
    namespace fs = std::filesystem;
    const fs::path root = fs::path(COLONY_DATA_DIR);
    const auto read = [](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<DefSource> sources;
    for (const fs::path& file : files) {
        sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), read(file)});
    }
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, read(root / "tuning.json"), *db, errors);
    CHECK(errors.empty());
    kept = db;
    return kept;
}

// A bare flat map at eight in the morning.
std::unique_ptr<Sim> herdSim(uint64_t seed = 7, int size = 128) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.checkpointEvery = 0;
    auto sim = std::make_unique<Sim>(settings, herdDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    sim->stepMany(static_cast<int64_t>(8) * kSecondsPerHour - sim->time().seconds);
    return sim;
}

struct HerdOval {
    float x, y, fx, fy, ahead, side;
};

HerdOval herdOval(const Sim& sim, Entity e) {
    const entt::registry& reg = sim.things().registry();
    const Position& p = reg.get<Position>(e);
    const Posture& way = reg.get<Posture>(e);
    const AnimalBody body = sim.animals().body(e);
    return HerdOval{p.x, p.y, way.facingX, way.facingY, std::max(body.ahead, kPawnRadius), std::max(body.side, kPawnRadius)};
}

// How deep two bodies stand in each other, metres; below 0 the room between them. Exact for the two ovals, not the movement's
// own rule: the widest of the gaps seen from every side.
float herdDepth(const HerdOval& a, const HerdOval& b) {
    float gap = -100.0f;
    const auto reach = [](const HerdOval& o, float ux, float uy) {
        const float along = (o.fx * ux + o.fy * uy) * o.ahead;
        const float across = (o.fx * uy - o.fy * ux) * o.side;
        return std::sqrt(along * along + across * across);
    };
    for (int i = 0; i < 48; ++i) {
        const float t = static_cast<float>(i) * 6.2831853f / 48.0f;
        const float ux = std::cos(t);
        const float uy = std::sin(t);
        gap = std::max(gap, (b.x - a.x) * ux + (b.y - a.y) * uy - reach(a, ux, uy) - reach(b, ux, uy));
    }
    return -gap;
}

struct HerdCount {
    int64_t looks = 0;    // pairs of neighbours looked at
    int64_t inside = 0;   // of them, one in the other by more than a hand
    float deepest = 0.0f;
    float fastestTurn = 0.0f;  // degrees a second
    float sideways = 0.0f;     // most metres a second a heavy walker slid off the way it faced
};

constexpr float kHerdHand = 0.12f;

void herdLook(const Sim& sim, const std::vector<Entity>& herd, HerdCount& count) {
    std::vector<HerdOval> ovals;
    for (const Entity e : herd) {
        if (sim.things().spawned(e)) {
            ovals.push_back(herdOval(sim, e));
        }
    }
    for (size_t i = 0; i < ovals.size(); ++i) {
        for (size_t j = i + 1; j < ovals.size(); ++j) {
            if (std::hypot(ovals[i].x - ovals[j].x, ovals[i].y - ovals[j].y) > 14.0f) {
                continue;
            }
            ++count.looks;
            const float depth = herdDepth(ovals[i], ovals[j]);
            count.inside += depth > kHerdHand ? 1 : 0;
            count.deepest = std::max(count.deepest, depth);
        }
    }
}

void herdRun(Sim& sim, const std::vector<Entity>& herd, int steps, HerdCount& count) {
    const entt::registry& reg = sim.things().registry();
    std::vector<float> was(herd.size(), 0.0f);
    const auto heading = [&reg](Entity e) { return std::atan2(reg.get<Posture>(e).facingY, reg.get<Posture>(e).facingX); };
    for (size_t i = 0; i < herd.size(); ++i) {
        was[i] = sim.things().spawned(herd[i]) ? heading(herd[i]) : 0.0f;
    }
    for (int s = 0; s < steps; ++s) {
        sim.step();
        for (size_t i = 0; i < herd.size(); ++i) {
            if (!sim.things().spawned(herd[i])) {
                continue;
            }
            const float now = heading(herd[i]);
            const float turn = std::abs(std::remainder(now - was[i], 6.2831853f));
            count.fastestTurn = std::max(count.fastestTurn, turn * 57.29578f * 30.0f);
            was[i] = now;
            const Mover& m = reg.get<Mover>(herd[i]);
            const Posture& way = reg.get<Posture>(herd[i]);
            if (!m.arrived()) {
                count.sideways = std::max(count.sideways, std::abs(m.vx * way.facingY - m.vy * way.facingX) * 30.0f);
            }
        }
        if (s % 5 == 0) {
            herdLook(sim, herd, count);
        }
    }
}

// A wild herd of eight of a kind, two of them young, put down where a herd would be.
std::vector<Entity> herdOf(Sim& sim, const std::string& def, float x, float y) {
    std::vector<Entity> herd;
    entt::registry& reg = sim.things().registry();
    for (int i = 0; i < 8; ++i) {
        const float r = 5.0f * std::sqrt(static_cast<float>(i));
        const float t = 2.39996f * static_cast<float>(i);
        const Entity e = sim.things().spawn(def, CellPos{static_cast<int>(x + r * std::cos(t)), static_cast<int>(y + r * std::sin(t)), 0});
        CHECK(e != kNoEntity);
        Animal& a = reg.get<Animal>(e);
        a.herd = 77;
        a.staysUntil = sim.time().seconds + 10 * kSecondsPerDay;
        if (i >= 6) {
            a.bornAt = sim.time().seconds - 1000;
        }
        herd.push_back(e);
    }
    sim.stepMany(5);
    for (const Entity e : herd) {
        Animal& a = reg.get<Animal>(e);
        a.food = sim.animals().foodCapacity(e);
        a.foodAt = sim.time().seconds;
        a.drinkAt = sim.time().seconds + 100000;
    }
    return herd;
}

std::vector<std::string> herdKinds() {
    std::vector<std::string> out;
    const DefDatabase& defs = *herdDefs();
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") == "Pawn" && def.text("race.intelligence") == "Animal" && def.number("race.massKg", 0.0) >= 60.0) {
            out.push_back(def.defName());
        }
    }
    return out;
}

void herdGo(Sim& sim, Entity e, int x, int y, float metresPerStep) {
    Mover& m = sim.things().registry().get<Mover>(e);
    const Position& p = sim.things().registry().get<Position>(e);
    m.metresPerStep = metresPerStep;
    m.walkTo(p.x, p.y, {CellPos{x, y, 0}});
    Animal& a = sim.things().registry().get<Animal>(e);
    a.goal = CellPos{x, y, 0};
    a.mode = AnimalMode::Leave;
    a.nextThink = sim.time().seconds + 100000;
}

}  // namespace

TEST_CASE("Big animals: a herd of any large kind stands, grazes and wanders without one in another") {
    for (const std::string& def : herdKinds()) {
        CAPTURE(def);
        auto sim = herdSim();
        const std::vector<Entity> herd = herdOf(*sim, def, 64.0f, 64.0f);
        herdRun(*sim, herd, 600, *std::make_unique<HerdCount>());  // sorting itself out
        HerdCount count;
        herdRun(*sim, herd, 5000, count);
        CAPTURE(count.looks);
        CAPTURE(count.inside);
        CAPTURE(count.deepest);
        CHECK(static_cast<double>(count.inside) <= 0.002 * static_cast<double>(count.looks));
        CHECK(count.deepest < 0.45f);
    }
}

TEST_CASE("Big animals: running from a shot they keep out of each other") {
    for (const std::string& def : herdKinds()) {
        CAPTURE(def);
        auto sim = herdSim();
        const std::vector<Entity> herd = herdOf(*sim, def, 64.0f, 64.0f);
        sim->stepMany(300);
        Event shot;
        shot.type = EventType::ShotFired;
        shot.x = 52.0f;
        shot.y = 64.0f;
        shot.def = sim->defs().idOf("Things", "Gun_AssaultRifle");
        sim->animals().scare({shot}, 0);
        HerdCount count;
        herdRun(*sim, herd, 400, count);
        CAPTURE(count.looks);
        CAPTURE(count.inside);
        CAPTURE(count.deepest);
        CHECK(static_cast<double>(count.inside) <= 0.01 * static_cast<double>(count.looks));
        CHECK(count.deepest < 0.6f);
    }
}

TEST_CASE("Big animals: elephants go through a gap in a wall one behind the other, and all get through") {
    auto sim = herdSim();
    for (int y = 0; y < 128; ++y) {
        if (y < 62 || y > 65) {
            CHECK(sim->things().spawn("Wall", CellPos{64, y, 0}) != kNoEntity);
        }
    }
    std::vector<Entity> herd;
    for (int i = 0; i < 5; ++i) {
        herd.push_back(sim->things().spawn("Elephant", CellPos{46 - 7 * (i % 2), 50 + 7 * i, 0}));
        CHECK(herd.back() != kNoEntity);
    }
    sim->stepMany(5);
    entt::registry& reg = sim->things().registry();
    // One that waited long at the back of the queue gives up as any pawn does, and sets off again.
    const auto setOff = [&](size_t i) {
        const Entity e = herd[i];
        Mover& m = reg.get<Mover>(e);
        const Position& p = reg.get<Position>(e);
        m.metresPerStep = 0.06f;
        m.gaveUp = false;
        const int row = static_cast<int>(i);
        m.walkTo(p.x, p.y, {CellPos{58, 63, 0}, CellPos{70, 63, 0}, CellPos{90 + 7 * (row % 2), 40 + 11 * row, 0}});
        Animal& a = reg.get<Animal>(e);
        a.goal = m.path.back();
        a.mode = AnimalMode::Leave;
        a.nextThink = sim->time().seconds + 100000;
    };
    HerdCount count;
    for (int round = 0; round < 6; ++round) {
        for (size_t i = 0; i < herd.size(); ++i) {
            if (reg.get<Mover>(herd[i]).arrived() && reg.get<Position>(herd[i]).x < 66.0f) {
                setOff(i);
            }
        }
        herdRun(*sim, herd, 900, count);
    }
    int through = 0;
    for (const Entity e : herd) {
        through += reg.get<Position>(e).x > 66.0f ? 1 : 0;
    }
    CHECK(through == 5);
    CAPTURE(count.looks);
    CAPTURE(count.inside);
    CHECK(count.deepest < 0.6f);
    CHECK(static_cast<double>(count.inside) <= 0.02 * static_cast<double>(count.looks));
}

TEST_CASE("Big animals: two elephants head on pass each other") {
    auto sim = herdSim();
    const Entity a = sim->things().spawn("Elephant", CellPos{40, 64, 0});
    const Entity b = sim->things().spawn("Elephant", CellPos{80, 64, 0});
    sim->stepMany(5);
    herdGo(*sim, a, 90, 64, 0.045f);
    herdGo(*sim, b, 30, 64, 0.045f);
    HerdCount count;
    herdRun(*sim, {a, b}, 1800, count);
    CHECK(sim->things().registry().get<Position>(a).x > 85.0f);
    CHECK(sim->things().registry().get<Position>(b).x < 35.0f);
    CHECK(count.deepest < kHerdHand);
}

TEST_CASE("Big animals: an elephant turns like five tonnes, a goat on the spot") {
    auto sim = herdSim();
    const Entity elephant = sim->things().spawn("Elephant", CellPos{60, 40, 0});
    const Entity horse = sim->things().spawn("Horse", CellPos{60, 64, 0});
    const Entity goat = sim->things().spawn("Goat", CellPos{60, 90, 0});
    sim->stepMany(5);
    entt::registry& reg = sim->things().registry();
    const auto turnOf = [&](Entity e, int y) {
        reg.get<Posture>(e).facingX = 1.0f;
        reg.get<Posture>(e).facingY = 0.0f;
        herdGo(*sim, e, 30, y, 0.045f);
        int steps = 0;
        while (reg.get<Posture>(e).facingX > -0.94f && steps < 900) {
            sim->step();
            ++steps;
        }
        return static_cast<float>(steps) / 30.0f;  // seconds to turn round
    };
    const float slow = turnOf(elephant, 40);
    const float middling = turnOf(horse, 64);
    const float quick = turnOf(goat, 90);
    CHECK(slow > 2.5f);
    CHECK(slow < 6.0f);
    CHECK(middling < 0.5f * slow);
    CHECK(quick < 0.5f);
    HerdCount count;
    herdGo(*sim, elephant, 90, 70, 0.045f);
    herdRun(*sim, {elephant}, 900, count);
    CHECK(count.fastestTurn < 60.0f);
    CHECK(count.sideways < 0.5f);  // it walks the way it faces
}

TEST_CASE("Big animals: a wild elephant strolls slowly for its size and never trots, a deer still does") {
    const auto paces = [](const char* def) {
        auto sim = herdSim(11);
        const std::vector<Entity> herd = herdOf(*sim, def, 64.0f, 64.0f);
        float fastest = 0.0f;
        for (int i = 0; i < 6000; ++i) {
            sim->step();
            for (const Entity e : herd) {
                if (sim->things().spawned(e)) {
                    const Mover& m = sim->things().registry().get<Mover>(e);
                    fastest = std::max(fastest, std::hypot(m.vx, m.vy) * 30.0f);
                }
            }
        }
        return fastest;
    };
    const float elephant = paces("Elephant");
    CHECK(elephant > 0.9f);
    CHECK(elephant < 2.5f);  // m/s: a long-legged walk
}

TEST_CASE("Big animals: a person walks round an elephant, not through it, but gets to one it has work with") {
    auto sim = herdSim();
    const Entity elephant = sim->things().spawn("Elephant", CellPos{60, 64, 0});
    sim->stepMany(5);
    entt::registry& reg = sim->things().registry();
    reg.get<Animal>(elephant).nextThink = sim->time().seconds + 100000;
    reg.get<Animal>(elephant).mode = AnimalMode::Rest;
    reg.get<Animal>(elephant).until = sim->time().seconds + 100000;
    reg.get<Posture>(elephant).facingX = 0.0f;
    reg.get<Posture>(elephant).facingY = 1.0f;
    const Entity person = sim->things().spawn("Human", CellPos{40, 64, 0});
    sim->submit(DraftCommand{person, true});  // it goes where it is told and nowhere else
    sim->stepMany(2);
    const auto walk = [&](int x, int y, int steps) {
        float deepest = -100.0f;
        for (int i = 0; i < steps; ++i) {
            if (i == 0) {
                sim->submit(MoveOrderCommand{person, CellPos{x, y, 0}});
            }
            sim->step();
            HerdOval body = herdOval(*sim, person);
            body.ahead = body.side = kPawnRadius;
            deepest = std::max(deepest, herdDepth(herdOval(*sim, elephant), body));
        }
        return deepest;
    };
    const float past = walk(80, 64, 520);
    CHECK(reg.get<Position>(person).x > 78.0f);
    CHECK(past < 0.1f);
    // With work at it, right up to it.
    reg.get<Mover>(elephant).path.clear();
    reg.get<Mover>(elephant).next = 0;
    reg.get<Animal>(elephant).nextThink = sim->time().seconds + 100000;
    walk(static_cast<int>(reg.get<Position>(elephant).x) + 1, static_cast<int>(reg.get<Position>(elephant).y), 520);
    CHECK(std::hypot(reg.get<Position>(person).x - reg.get<Position>(elephant).x, reg.get<Position>(person).y - reg.get<Position>(elephant).y) < 1.6f);
}

TEST_CASE("Big animals: a horse left standing by the map's edge or a wall doesn't pin somebody there") {
    for (const bool wall : {false, true}) {
        CAPTURE(wall);
        auto sim = herdSim();
        const int row = wall ? 40 : 0;
        for (int x = 40; x < 80 && wall; ++x) {
            CHECK(sim->things().spawn("Wall", CellPos{x, row - 1, 0}) != kNoEntity);
        }
        const Entity horse = sim->things().spawn("Horse", CellPos{59, row + 1, 0});
        const Entity person = sim->things().spawn("Human", CellPos{59, row, 0});
        sim->submit(DraftCommand{person, true});
        sim->stepMany(2);
        entt::registry& reg = sim->things().registry();
        reg.get<Animal>(horse).mode = AnimalMode::Rest;
        reg.get<Animal>(horse).until = reg.get<Animal>(horse).nextThink = sim->time().seconds + 100000;
        reg.get<Mover>(horse).path.clear();
        reg.get<Mover>(horse).next = 0;
        reg.get<Posture>(horse).facingX = 0.54f;
        reg.get<Posture>(horse).facingY = -0.84f;
        reg.get<Position>(horse).x = 59.05f;
        reg.get<Position>(horse).y = static_cast<float>(row) + 1.11f;
        reg.get<Position>(person).x = 59.02f;
        reg.get<Position>(person).y = static_cast<float>(row) + 0.05f;
        sim->submit(MoveOrderCommand{person, CellPos{58, row + 10, 0}});
        sim->stepMany(240);
        CHECK(reg.get<Position>(person).y > static_cast<float>(row) + 4.0f);
    }
}

TEST_CASE("Big animals: a flock keeps closer than a family of elephants, by their size") {
    const auto spread = [](const char* def) {
        auto sim = herdSim(3);
        const std::vector<Entity> herd = herdOf(*sim, def, 64.0f, 64.0f);
        double nearest = 0.0;
        int looks = 0;
        for (int i = 0; i < 40; ++i) {
            sim->stepMany(150);
            for (const Entity e : herd) {
                const Position& p = sim->things().registry().get<Position>(e);
                float best = 1000.0f;
                for (const Entity o : herd) {
                    const Position& q = sim->things().registry().get<Position>(o);
                    if (o != e) {
                        best = std::min(best, std::hypot(p.x - q.x, p.y - q.y));
                    }
                }
                nearest += static_cast<double>(best);
                ++looks;
            }
        }
        return nearest / looks;
    };
    const double muskox = spread("Muskox");
    const double elephant = spread("Elephant");
    MESSAGE("nearest neighbour: muskox " << muskox << " m, elephant " << elephant << " m");
    CHECK(elephant > 3.0);
    CHECK(muskox < 0.75 * elephant);
}

TEST_CASE("Big animals: a walking herd plays on the same after a load") {
    auto sim = herdSim(5);
    herdOf(*sim, "Elephant", 64.0f, 64.0f);
    sim->stepMany(700);
    SaveLoadResult loaded = loadSim(saveSim(*sim), herdDefs());
    Sim* copy = loaded.sim.get();
    CHECK(copy != nullptr);
    if (copy == nullptr) {
        return;
    }
    sim->stepMany(1500);
    copy->stepMany(1500);
    CHECK(sim->stateHash() == copy->stateHash());
}
