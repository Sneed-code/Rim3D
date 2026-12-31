// Entangling roots (sneed 2026-12-28, docs/design/abilities.md): what they do, and the shape they take round a body.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/RootShape.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define ROOTS_REQUIRE(...)                                   \
    do {                                                     \
        const bool rootsOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(rootsOk, #__VA_ARGS__);                \
        if (!rootsOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> rootsTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct RootsScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    RootsScene() {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, rootsTestDefs());
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(caster);
        (void)reg().get_or_emplace<Worker>(caster);
        sim->step();
        sim->submit(ControlPawnCommand{caster});
        order(AbilityAction::Grant);
        sim->step();
        put(caster, 40.5f, 40.5f);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    void put(Entity e, float x, float y) const {
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
    }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            put(e, x, y);
        }
        return e;
    }
    Entity foe(float x, float y, const char* def = "Human") const {
        const Entity e = spawn(def, x, y);
        reg().emplace_or_replace<Faction>(e, Faction{2});
        return e;
    }
    void order(AbilityAction action, Entity lock = kNoEntity, float ax = 1.0f, float ay = 0.0f) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "EntanglingRoots";
        c.target = lock;
        c.aimX = ax;
        c.aimY = ay;
        c.open = true;
        sim->submit(c);
    }
    // Steps until roots say that; -1: they never did.
    int until(const char* what, int most) const {
        for (int i = 0; i < most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Spell && e.message == what) {
                    return i + 1;
                }
            }
        }
        return -1;
    }
    bool bindTo(Entity whom) const {
        order(AbilityAction::Cast, whom);
        return until("roots", 90) > 0 && sim->roots().find(whom) != nullptr;
    }
    float mana() const { return sim->abilities().state(caster)->mana; }
};

// A body of round limbs, as points on its skin with the limb each belongs to.
struct RootsLimb {
    roots::V3 a, b;
    float fat = 0.1f;
};
std::vector<roots::Skin> rootsSkin(const std::vector<RootsLimb>& limbs) {
    std::vector<roots::Skin> out;
    for (size_t l = 0; l < limbs.size(); ++l) {
        const RootsLimb& m = limbs[l];
        const roots::V3 d{m.b.x - m.a.x, m.b.y - m.a.y, m.b.z - m.a.z};
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const roots::V3 w{d.x / len, d.y / len, d.z / len};
        const roots::V3 u = std::abs(w.z) < 0.8f ? roots::V3{-w.y / std::hypot(w.x, w.y), w.x / std::hypot(w.x, w.y), 0.0f} : roots::V3{w.z / std::hypot(w.x, w.z), 0.0f, -w.x / std::hypot(w.x, w.z)};
        const roots::V3 v{w.y * u.z - w.z * u.y, w.z * u.x - w.x * u.z, w.x * u.y - w.y * u.x};
        const float gap = 0.013f;
        // Along the skin, so that the round ends are as closely set as the rest.
        const float cap = 1.5708f * m.fat;
        for (float g = 0.0f; g <= len + 2.0f * cap; g += gap) {
            const float turn = (g < cap ? cap - g : std::max(0.0f, g - cap - len)) / m.fat;
            const float s = g < cap ? -m.fat * std::sin(turn) : std::min(g - cap, len) + m.fat * std::sin(turn);
            const float r = m.fat * std::cos(turn);
            const int round = std::max(1, static_cast<int>(6.2832f * r / gap));
            for (int i = 0; i < round; ++i) {
                const float t = 6.2832f * static_cast<float>(i) / static_cast<float>(round);
                const float c = r * std::cos(t), e = r * std::sin(t);
                out.push_back(roots::Skin{{m.a.x + w.x * s + u.x * c + v.x * e, m.a.y + w.y * s + u.y * c + v.y * e, m.a.z + w.z * s + u.z * c + v.z * e}, static_cast<int>(l)});
            }
        }
    }
    return out;
}
float rootsOff(const std::vector<RootsLimb>& limbs, const roots::V3& p) {
    float best = 1.0e9f;
    for (const RootsLimb& m : limbs) {
        const roots::V3 d{m.b.x - m.a.x, m.b.y - m.a.y, m.b.z - m.a.z}, o{p.x - m.a.x, p.y - m.a.y, p.z - m.a.z};
        const float t = std::clamp((o.x * d.x + o.y * d.y + o.z * d.z) / (d.x * d.x + d.y * d.y + d.z * d.z), 0.0f, 1.0f);
        best = std::min(best, std::sqrt(std::pow(o.x - d.x * t, 2.0f) + std::pow(o.y - d.y * t, 2.0f) + std::pow(o.z - d.z * t, 2.0f)) - m.fat);
    }
    return best;
}
std::vector<RootsLimb> rootsMan(float k) {
    std::vector<RootsLimb> m = {{{-0.12f, 0, 0.10f}, {-0.09f, 0, 0.90f}, 0.08f}, {{0.12f, 0, 0.10f}, {0.09f, 0, 0.90f}, 0.08f}, {{0, 0, 1.0f}, {0, 0, 1.38f}, 0.15f}, {{0, 0, 1.55f}, {0, 0, 1.70f}, 0.10f}, {{-0.22f, 0, 1.40f}, {-0.30f, 0.05f, 0.85f}, 0.05f}, {{0.22f, 0, 1.40f}, {0.30f, 0.05f, 0.85f}, 0.05f}};
    for (RootsLimb& l : m) {
        for (float* f : {&l.a.x, &l.a.y, &l.a.z, &l.b.x, &l.b.y, &l.b.z, &l.fat}) {
            *f *= k;
        }
    }
    return m;
}
std::vector<RootsLimb> rootsBeast(float k) {
    std::vector<RootsLimb> m = {{{-0.8f, 0, 1.2f}, {0.8f, 0, 1.25f}, 0.40f}, {{1.1f, 0, 1.4f}, {1.5f, 0, 1.2f}, 0.20f}};
    for (const float x : {-0.8f, 0.8f}) {
        for (const float y : {-0.25f, 0.25f}) {
            m.push_back({{x, y, 0.09f}, {x, y, 1.0f}, 0.09f});
        }
    }
    for (RootsLimb& l : m) {
        for (float* f : {&l.a.x, &l.a.y, &l.a.z, &l.b.x, &l.b.y, &l.b.z, &l.fat}) {
            *f *= k;
        }
    }
    return m;
}

}  // namespace

TEST_CASE("Entangling roots: ten mana, five seconds in which they can do nothing, then free") {
    RootsScene s;
    const Entity foe = s.foe(50.5f, 40.5f);
    const float mana = s.mana();
    ROOTS_REQUIRE(s.bindTo(foe));
    CHECK(s.mana() == doctest::Approx(mana - 10.0f).epsilon(0.05));
    const float x = s.reg().get<Position>(foe).x;
    int held = 0;
    while (s.sim->roots().find(foe) != nullptr && held < 400) {
        CHECK(s.reg().all_of<Stunned>(foe));
        s.sim->step();
        ++held;
    }
    CHECK(held >= 148);
    CHECK(held <= 151);
    CHECK(s.reg().get<Position>(foe).x == doctest::Approx(x).epsilon(0.002));
    s.sim->step();
    s.sim->step();
    CHECK(!s.reg().all_of<Stunned>(foe));
    // Ten seconds before the next, by the one rule for all.
    const AbilityDef* a = s.sim->abilities().find("EntanglingRoots");
    ROOTS_REQUIRE(a != nullptr);
    CHECK(a->cooldown == doctest::Approx(10.0f));
}

// (sneed 2026-12-31: "heavier things break free sooner (2 sec) - that's kind of true for entangling roots too")
TEST_CASE("Entangling roots: a big animal and a war machine too, whose roots stand more but hold for less long") {
    float small = 0.0f;
    int shortest = 151;
    for (const char* def : {"Human", "Mech_Centipede", "Elephant"}) {
        if (!rootsTestDefs()->idOf("PawnKinds", def).valid() && rootsTestDefs()->find("Races", def) == nullptr && rootsTestDefs()->find("Things", def) == nullptr) {
            continue;
        }
        RootsScene s;
        const Entity foe = s.foe(52.5f, 40.5f, def);
        CAPTURE(def);
        ROOTS_REQUIRE(s.bindTo(foe));
        const Rooted r = *s.sim->roots().find(foe);
        CHECK(r.holdMost > small);
        if (small == 0.0f) {
            small = r.holdMost;
        }
        const int most = r.stepsLeft + r.age;
        CHECK(most < shortest);
        shortest = most;
        CHECK(most >= 59);
        for (int i = 0; i < r.stepsLeft - 8; ++i) {
            s.sim->step();
        }
        CHECK(s.reg().all_of<Stunned>(foe));
        CHECK(s.until("wither", 14) > 0);
    }
}

TEST_CASE("Entangling roots: they stop nothing, but blows, shots, blasts and fire tear them, and then they are free at once") {
    RootsScene s;
    const Entity foe = s.foe(50.5f, 40.5f);
    ROOTS_REQUIRE(s.bindTo(foe));
    const Rooted* r = s.sim->roots().find(foe);
    const float whole = r->hold, z = r->z + 1.0f;
    // A shot past the skin of the one they hold: a share of what it carries.
    s.sim->roots().graze(45.0f, 40.4f, z, 55.0f, 40.4f, z, 20.0f);
    CHECK(s.sim->roots().find(foe)->hold == doctest::Approx(whole - 7.0f));
    // Its next steps, begun inside or past them, count no second time; one over their heads not at all.
    s.sim->roots().graze(50.5f, 40.5f, z, 55.0f, 40.5f, z, 20.0f);
    s.sim->roots().graze(53.0f, 40.5f, z, 55.0f, 40.5f, z, 20.0f);
    s.sim->roots().graze(45.0f, 40.5f, z + 3.0f, 55.0f, 40.5f, z + 3.0f, 20.0f);
    CHECK(s.sim->roots().find(foe)->hold == doctest::Approx(whole - 7.0f));
    // Fire on the spot eats them.
    s.sim->fire().ignite(CellPos{50, 40, 0}, 0.8f, true);
    for (int i = 0; i < 15; ++i) {
        s.sim->step();
    }
    ROOTS_REQUIRE(s.sim->roots().find(foe) != nullptr);
    CHECK(s.sim->roots().find(foe)->hold < whole - 8.0f);
    // A blast beside them ends it.
    Explosion ex;
    ex.x = 50.5f;
    ex.y = 41.5f;
    ex.z = z - 0.5f;
    ex.radius = 3.0f;
    ex.damage = 400.0f;
    s.sim->roots().blast(ex);
    CHECK(s.until("snap", 2) > 0);
    CHECK(s.sim->roots().find(foe) == nullptr);
    s.sim->step();
    s.sim->step();
    CHECK(!s.reg().all_of<Stunned>(foe));
}

TEST_CASE("Entangling roots: whoever is thrown clear tears them") {
    RootsScene s;
    const Entity foe = s.foe(50.5f, 40.5f);
    ROOTS_REQUIRE(s.bindTo(foe));
    s.sim->step();
    s.put(foe, 53.5f, 40.5f);
    CHECK(s.until("snap", 2) > 0);
}

TEST_CASE("Entangling roots: nobody there, a wall between or one of their own costs nothing") {
    RootsScene s;
    const float mana = s.mana();
    s.order(AbilityAction::Cast);
    CHECK(s.until("roots", 40) < 0);
    const Entity friendly = s.spawn("Human", 47.5f, 40.5f);
    (void)s.reg().get_or_emplace<Colonist>(friendly);
    s.order(AbilityAction::Cast, friendly);
    CHECK(s.until("roots", 40) < 0);
    const Entity foe = s.foe(54.5f, 46.5f);
    for (int y = 42; y < 54; ++y) {
        s.sim->things().spawn("Wall", CellPos{50, y, 0}, 1);
    }
    s.sim->step();
    s.order(AbilityAction::Cast, foe, 14.0f, 6.0f);
    CHECK(s.until("roots", 40) < 0);
    CHECK(s.mana() >= mana - 0.01f);
}

TEST_CASE("Entangling roots: saved and loaded in the middle of it") {
    RootsScene s;
    const Entity foe = s.foe(50.5f, 40.5f);
    ROOTS_REQUIRE(s.bindTo(foe));
    for (int i = 0; i < 40; ++i) {
        s.sim->step();
    }
    const SaveLoadResult loaded = loadSim(saveSim(*s.sim), rootsTestDefs());
    ROOTS_REQUIRE(loaded.sim != nullptr);
    Sim* back = loaded.sim.get();
    CHECK(back->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 130; ++i) {
        s.sim->step();
        back->step();
    }
    CHECK(back->stateHash() == s.sim->stateHash());
    CHECK(back->roots().rooted().empty());
}

TEST_CASE("Root shape: round any body, never into it, whatever its size") {
    struct Case {
        const char* name;
        std::vector<RootsLimb> body;
    };
    const Case cases[] = {{"man", rootsMan(1.0f)}, {"child-sized machine", rootsMan(0.45f)}, {"giant", rootsMan(1.9f)}, {"bull", rootsBeast(1.0f)}, {"hen-sized", rootsBeast(0.22f)}, {"elephant", rootsBeast(1.9f)}};
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const std::vector<roots::Skin> skin = rootsSkin(c.body);
        for (const uint32_t seed : {1u, 2u}) {
            roots::Numbers n;
            n.seed = seed;
            const roots::Bundle b = roots::Bundle::wrap(n, skin, roots::Ground{});
            ROOTS_REQUIRE(!b.empty());
            CHECK(b.bursts().size() >= 6);
            CHECK(b.bound() < 1.0f);
            int all = 0, deep = 0, held = 0;
            float worst = 0.0f, high = 0.0f, top = 0.0f;
            for (const roots::Skin& k : skin) {
                top = std::max(top, k.at.z);
            }
            for (const roots::Strand& s : b.strands()) {
                for (const roots::Knot& k : s.knots) {
                    const float into = k.fat - rootsOff(c.body, k.at);
                    worst = std::max(worst, into);
                    ++all;
                    deep += into > 0.006f * std::max(1.0f, b.size()) ? 1 : 0;
                    held += k.hold > 0.5f ? 1 : 0;
                    high = std::max(high, k.at.z);
                }
            }
            CHECK(worst < 0.014f * std::max(1.0f, b.size()));
            CHECK(deep * 50 < all);
            CHECK(held * 2 > all);
            CHECK(high > 0.6f * top);  // up over most of it
        }
    }
}

TEST_CASE("Root shape: none of them grows off into the air, whatever the seed") {
    for (const std::vector<RootsLimb>& body : {rootsMan(1.0f), rootsBeast(1.0f), rootsBeast(0.22f)}) {
        const std::vector<roots::Skin> skin = rootsSkin(body);
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            roots::Numbers n;
            n.seed = seed;
            const roots::Bundle b = roots::Bundle::wrap(n, skin, roots::Ground{});
            float far = 0.0f;
            for (const roots::Strand& strand : b.strands()) {
                for (const roots::Knot& knot : strand.knots) {
                    far = std::max(far, rootsOff(body, knot.at));
                }
            }
            CAPTURE(seed);
            CHECK(b.bursts().size() >= 5);
            CHECK(far < 0.9f * std::max(0.5f, b.size()));
        }
    }
}

TEST_CASE("Root shape: two seeds are two shapes, one seed is one") {
    const std::vector<roots::Skin> skin = rootsSkin(rootsMan(1.0f));
    roots::Numbers n;
    n.seed = 5;
    roots::Mesh a, b, c;
    roots::Bundle::wrap(n, skin, {}).mesh({2.0f, 0.0f, 0.0f}, {}, a);
    roots::Bundle::wrap(n, skin, {}).mesh({2.0f, 0.0f, 0.0f}, {}, b);
    n.seed = 6;
    roots::Bundle::wrap(n, skin, {}).mesh({2.0f, 0.0f, 0.0f}, {}, c);
    ROOTS_REQUIRE(a.vertices.size() == b.vertices.size());
    float same = 0.0f;
    for (size_t i = 0; i < a.vertices.size(); ++i) {
        same = std::max(same, std::abs(a.vertices[i].at.x - b.vertices[i].at.x) + std::abs(a.vertices[i].at.z - b.vertices[i].at.z));
    }
    CHECK(same == 0.0f);
    CHECK(a.vertices.size() != c.vertices.size());
}

TEST_CASE("Root shape: they grow, hold and go back without a jump, and follow the bones") {
    const std::vector<roots::Skin> skin = rootsSkin(rootsMan(1.0f));
    const roots::Bundle b = roots::Bundle::wrap({}, skin, {});
    roots::Mesh was, now;
    float most = 0.0f;
    size_t faces = 0;
    for (int i = 0; i < 480; ++i) {
        const float t = static_cast<float>(i) / 60.0f;
        roots::Moment m;
        m.age = t;
        m.wither = std::clamp((t - 5.0f) / roots::Bundle::kWitherSeconds, 0.0f, 1.0f);
        m.strain = t > 0.7f && t < 5.0f ? 1.0f : 0.0f;
        b.mesh(m, {}, now);
        if (i > 0) {
            ROOTS_REQUIRE(now.vertices.size() == was.vertices.size());
            for (size_t v = 0; v < now.vertices.size(); ++v) {
                const roots::V3 &p = now.vertices[v].at, &q = was.vertices[v].at;
                ROOTS_REQUIRE(std::isfinite(p.x + p.y + p.z + now.vertices[v].normal.x));
                most = std::max(most, std::hypot(p.x - q.x, std::hypot(p.y - q.y, p.z - q.z)));
            }
        }
        faces = now.triangles.size();
        was = now;
    }
    CHECK(most < 0.30f);  // a tip that shoots up: 18 metres a second at the very most
    CHECK(faces > 3000);
    // All of it back in the ground: what is left over it has no size any more.
    float left = 0.0f;
    for (size_t t = 0; t + 2 < now.triangles.size(); t += 3) {
        const roots::V3 &p = now.vertices[now.triangles[t]].at, &q = now.vertices[now.triangles[t + 1]].at;
        if (std::max(p.z, q.z) > 0.02f) {
            left = std::max(left, std::hypot(p.x - q.x, std::hypot(p.y - q.y, p.z - q.z)));
        }
    }
    CHECK(left < 0.001f);
    // The whole body moves a hand's breadth: what holds it goes with it, what stands in the ground stays.
    std::vector<roots::Move> moves(6);
    for (roots::Move& m : moves) {
        m.by = {0.1f, 0.0f, 0.0f};
    }
    b.mesh({3.0f, 0.0f, 0.0f}, {}, was);
    b.mesh({3.0f, 0.0f, 0.0f}, moves, now);
    int with = 0, stays = 0;
    for (size_t v = 0; v < now.vertices.size(); ++v) {
        const float by = now.vertices[v].at.x - was.vertices[v].at.x;
        with += by > 0.09f ? 1 : 0;
        stays += by < 0.01f && was.vertices[v].at.z < 0.05f ? 1 : 0;
    }
    CHECK(with > static_cast<int>(now.vertices.size()) / 2);
    CHECK(stays > 0);
}

TEST_CASE("Root shape: torn, it is closed pieces that weigh what they should") {
    const roots::Bundle b = roots::Bundle::wrap({}, rootsSkin(rootsMan(1.0f)), {});
    const std::vector<roots::Piece> pieces = b.tear({3.0f, 0.0f, 0.0f}, {});
    CHECK(pieces.size() > 30);
    for (const roots::Piece& p : pieces) {
        // Closed: every edge, by where its ends are, is walked once each way.
        std::map<std::pair<std::vector<int>, std::vector<int>>, int> edges;
        const auto key = [&](uint32_t i) {
            const roots::V3& v = p.mesh.vertices[i].at;
            return std::vector<int>{static_cast<int>(std::lround(v.x * 1.0e5f)), static_cast<int>(std::lround(v.y * 1.0e5f)), static_cast<int>(std::lround(v.z * 1.0e5f))};
        };
        double room = 0.0;
        for (size_t t = 0; t + 2 < p.mesh.triangles.size(); t += 3) {
            const uint32_t i[3] = {p.mesh.triangles[t], p.mesh.triangles[t + 1], p.mesh.triangles[t + 2]};
            const roots::V3 &u = p.mesh.vertices[i[0]].at, &v = p.mesh.vertices[i[1]].at, &w = p.mesh.vertices[i[2]].at;
            room += static_cast<double>(u.x * (v.y * w.z - v.z * w.y) + u.y * (v.z * w.x - v.x * w.z) + u.z * (v.x * w.y - v.y * w.x)) / 6.0;
            for (int e = 0; e < 3; ++e) {
                const auto from = key(i[e]), to = key(i[(e + 1) % 3]);
                if (from != to) {
                    ++edges[{from, to}];
                    --edges[{to, from}];
                }
            }
        }
        CHECK(std::all_of(edges.begin(), edges.end(), [](const auto& e) { return e.second == 0; }));
        CHECK(room * 1000.0 > 0.4 * static_cast<double>(p.litres));
        CHECK(room * 1000.0 < 1.7 * static_cast<double>(p.litres) + 0.002);
        CHECK(p.litres < 6.0f);
    }
}
