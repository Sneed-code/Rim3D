// Monsters (def `race.monster`, `race.hunter`; docs/design/monsters.md "They never go down", "Dying" and "Hunting").

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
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

#define HUNT_REQUIRE(...)                                   \
    do {                                                    \
        const bool huntOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(huntOk, #__VA_ARGS__);                \
        if (!huntOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> huntDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        CHECK(DefDatabase::build(sources, tuning.str(), *db, errors));
        return db;
    }();
    return defs;
}

struct HuntWorld {
    std::unique_ptr<Sim> sim;
    Entity guess = kNoEntity;

    HuntWorld(CellPos at, float hour = 12.0f) {
        SimSettings s;
        s.seed = 5;
        s.mapSize = 128;
        s.flatMap = true;
        s.startSecond = 3 * kSecondsPerDay + static_cast<int64_t>(hour * static_cast<float>(kSecondsPerHour));
        sim = std::make_unique<Sim>(s, huntDefs());
        guess = sim->things().spawn("PartyGuess", at);
        sim->things().registry().emplace_or_replace<Faction>(guess, Faction{sim->raids().factionId("PartyLine")});
        sim->fighters().enlist(guess, "raiding").advances = true;
        // Its people are on the map, asleep on their feet: with none of them left it would go home.
        std::string error;
        CHECK(sim->raids().startRaid("PartyLine", 200.0f, 0, RaidStrategy::Assault, -1.0f, error));
        sim->step();
        for (const auto [e, raider] : reg().view<const Raider>().each()) {
            (void)raider;
            reg().emplace_or_replace<Stunned>(e, Stunned{1000000});
        }
    }
    entt::registry& reg() { return sim->things().registry(); }
    Entity person(CellPos at, const char* gun, bool still = false) {
        const Entity p = sim->things().spawn("Human", at);
        (void)reg().get_or_emplace<Colonist>(p);
        if (gun != nullptr) {
            CHECK(sim->combat().equip(p, sim->things().make(sim->defs().idOf("Things", gun))));
        }
        if (still) {
            reg().emplace_or_replace<Stunned>(p, Stunned{100000});
        } else {
            Fighter& f = sim->fighters().enlist(p, "drafted");
            f.drafted = true;
            f.anchor = at;
            f.leash = 3.0f;
        }
        return p;
    }
    // It knows where everyone is (the raid it came with told it).
    void tell() {
        Fighter& f = reg().get<Fighter>(guess);
        f.known.clear();
        for (const auto [e, colonist, pos] : reg().view<const Colonist, const Position>().each()) {
            (void)colonist;
            KnownEnemy k;
            k.pawn = e;
            k.x = pos.x;
            k.y = pos.y;
            k.level = pos.level;
            k.seenAt = sim->time().steps;
            f.known.push_back(k);
        }
        std::sort(f.known.begin(), f.known.end(), [](const KnownEnemy& a, const KnownEnemy& b) { return a.pawn < b.pawn; });
    }
    const Health& health(Entity e) { return reg().get<Health>(e); }
    int part(Entity e, const std::string& label) {
        const std::vector<std::string> labels = sim->health().partLabels(reg().get<Thing>(e).def);
        for (size_t i = 0; i < labels.size(); ++i) {
            if (labels[i] == label) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
};

}  // namespace

TEST_CASE("Monsters: hurt until it dies, one never goes down and never loses a part") {
    int limbs = 0;
    for (const char* kind : {"PartyGuess", "Megaspider", "Megascarab", "Spelopede"}) {
        for (uint64_t seed = 1; seed <= 12; ++seed) {
            HuntWorld w(CellPos{100, 100, 0});
            const Entity m = w.sim->things().spawn(kind, CellPos{20, 20, 0});
            Rng rng(seed);
            const char* hits[] = {"Cut", "Bullet", "Blunt", "Burn"};
            for (int i = 0; i < 400 && !w.health(m).dead; ++i) {
                (void)w.sim->health().applyDamage(m, w.sim->health().damageTypeId(hits[i % 4]), 9.0f, -1, rng);
                const Health& h = w.health(m);
                CHECK_FALSE((h.downed && !h.dead));
                if (!h.dead) {
                    CHECK(h.missing.empty());
                    CHECK(w.sim->health().severed(m) == 0);
                }
            }
            CHECK(w.health(m).dead);
            limbs += w.sim->health().severed(m) != 0 ? 1 : 0;
        }
    }
    CHECK(limbs > 30);  // nearly every killing blow leaves its mark (fire tears nothing)
}

TEST_CASE("Monsters: the killing blow tears what it struck") {
    const auto kill = [](const char* type, const std::string& where, float amount, uint16_t& severed, int& gibbed) {
        HuntWorld w(CellPos{20, 20, 0});
        HealthSystem& hs = w.sim->health();
        // Nearly dead by its trunk, then one blow.
        const int trunk = 0;
        for (int i = 0; i < 200 && hs.partHitPoints(w.guess, trunk) > 3.0f; ++i) {
            (void)hs.applyHit(w.guess, hs.damageTypeId("Cut"), 2.0f, trunk);
            if (w.health(w.guess).dead) {
                break;
            }
        }
        CHECK_FALSE(w.health(w.guess).dead);
        const size_t from = w.sim->events().size();
        const int part = where.empty() ? 0 : w.part(w.guess, where);
        CHECK(part >= 0);
        (void)hs.applyHit(w.guess, hs.damageTypeId(type), amount, part);
        CHECK(w.health(w.guess).dead);
        severed = hs.severed(w.guess);
        gibbed = 0;
        for (size_t i = from; i < w.sim->events().size(); ++i) {
            gibbed += w.sim->events()[i].type == EventType::PawnGibbed ? 1 : 0;
        }
    };
    uint16_t severed = 0;
    int gibbed = 0;
    kill("Cut", "front left leg", 60.0f, severed, gibbed);
    CHECK((severed & kSeveredLeftArm) != 0);
    CHECK((severed & (kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg | kSeveredHead | kSeveredTrunk)) == 0);
    kill("Cut", "rear right leg", 60.0f, severed, gibbed);
    CHECK((severed & kSeveredRightLeg) != 0);
    kill("Bullet", "head", 60.0f, severed, gibbed);
    CHECK((severed & kSeveredHead) != 0);
    kill("Cut", "", 25.0f, severed, gibbed);
    CHECK((severed & kSeveredTorn) != 0);
    CHECK((severed & (kSeveredLeftArm | kSeveredHead | kSeveredTrunk)) == 0);
    kill("Bomb", "", 900.0f, severed, gibbed);
    CHECK((severed & kSeveredTrunk) != 0);
    kill("Burn", "", 25.0f, severed, gibbed);
    CHECK(severed == 0);  // fire tears nothing off
}

TEST_CASE("Hunting: a lone one with empty hands is worth going past three rifles for") {
    HuntWorld w(CellPos{40, 20, 0});
    std::vector<Entity> group;
    for (int i = 0; i < 3; ++i) {
        group.push_back(w.person(CellPos{40 + i * 2, 45, 0}, "Gun_AssaultRifle", true));
    }
    const Entity lone = w.person(CellPos{80, 30, 0}, nullptr, true);
    w.tell();
    w.sim->stepMany(40);
    CHECK(w.reg().get<Fighter>(w.guess).target == lone);
    Entity first = kNoEntity;
    for (int i = 0; i < 1200 && first == kNoEntity; ++i) {
        w.sim->step();
        for (const Event& e : w.sim->events()) {
            if (e.type == EventType::MeleeHit && e.thing == w.guess && first == kNoEntity) {
                first = e.target;
            }
        }
    }
    CHECK(first == lone);
}

TEST_CASE("Hunting: it comes at its prey from out of the guns' sight, not over the open ground before them") {
    // Its prey stands behind a long wall; two rifles before it watch the open side.
    HuntWorld w(CellPos{64, 15, 0});
    const Entity prey = w.person(CellPos{64, 70, 0}, nullptr, true);
    for (int x = 50; x <= 78; ++x) {
        w.sim->things().spawn("Wall", CellPos{x, 66, 0});
    }
    // To the west a second wall runs up towards where it comes from.
    for (int y = 28; y <= 66; ++y) {
        w.sim->things().spawn("Wall", CellPos{50, y, 0});
    }
    (void)w.person(CellPos{58, 63, 0}, "Gun_AssaultRifle", true);
    (void)w.person(CellPos{70, 63, 0}, "Gun_AssaultRifle", true);
    w.tell();
    bool struck = false;
    int before = 0;
    for (int i = 0; i < 2400 && !struck; ++i) {
        w.sim->step();
        if (i % 30 == 0) {
            w.tell();
        }
        const Position& p = w.reg().get<Position>(w.guess);
        before += p.y > 45.0f && p.y < 66.0f && p.x > 50.0f && p.x < 78.0f ? 1 : 0;
        for (const Event& e : w.sim->events()) {
            struck = struck || (e.type == EventType::MeleeHit && e.thing == w.guess && e.target == prey);
        }
    }
    CHECK(struck);
    CHECK(before == 0);
}

TEST_CASE("Hunting: shot to pieces it breaks off, hides, and comes back; a save in between goes on the same") {
    HuntWorld w(CellPos{64, 40, 0});
    std::vector<Entity> group;
    for (int i = 0; i < 4; ++i) {
        group.push_back(w.person(CellPos{58 + i * 3, 64, 0}, "Gun_AssaultRifle", true));
    }
    // Somewhere to hide.
    for (int x = 48; x <= 78; ++x) {
        w.sim->things().spawn("Wall", CellPos{x, 55, 0});
        w.sim->things().spawn("Wall", CellPos{x, 75, 0});
    }
    w.tell();
    HealthSystem& hs = w.sim->health();
    bool hurt = false;
    bool away = false;
    bool hitWhileAway = false;
    float furthest = 0.0f;
    bool back = false;
    std::unique_ptr<Sim> copy;
    for (int i = 0; i < 3000 && !back; ++i) {
        w.sim->step();
        if (i % 30 == 0) {
            w.tell();
        }
        const Hunter* h = w.reg().try_get<Hunter>(w.guess);
        if (h == nullptr || w.health(w.guess).dead) {
            continue;
        }
        const Position& p = w.reg().get<Position>(w.guess);
        if (!hurt && h->phase == HuntPhase::Strike && std::hypot(p.x - 62.5f, p.y - 64.5f) < 8.0f) {
            hurt = true;
            for (const char* leg : {"front left leg", "front right leg", "rear left leg", "rear right leg"}) {
                const int part = w.part(w.guess, leg);
                (void)hs.applyHit(w.guess, hs.damageTypeId("Cut"), 0.6f * hs.partMaxHitPoints(w.guess, part), part);
            }
            HUNT_REQUIRE(!w.health(w.guess).dead);
        }
        if (h->phase == HuntPhase::Away) {
            if (!away) {
                SaveLoadResult loaded = loadSim(saveSim(*w.sim), huntDefs());
                CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
                copy = std::move(loaded.sim);
                if (copy != nullptr) {
                    CHECK(copy->stateHash() == w.sim->stateHash());
                }
            }
            away = true;
            furthest = std::max(furthest, std::hypot(p.x - 62.5f, p.y - 64.5f));
            for (const Event& e : w.sim->events()) {
                hitWhileAway = hitWhileAway || (e.type == EventType::MeleeHit && e.thing == w.guess);
            }
        }
        back = away && h->phase == HuntPhase::Strike;
    }
    CHECK(away);
    CHECK_FALSE(hitWhileAway);
    CHECK(furthest > 10.0f);
    CHECK(back);
}
