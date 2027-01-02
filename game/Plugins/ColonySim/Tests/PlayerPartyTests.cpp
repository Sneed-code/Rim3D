// The player's party (docs/design/party.md): who goes along, what they do by themselves, and how they get from map to map.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Events.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace colony;

#define PARTY_REQUIRE(...)                                   \
    do {                                                     \
        const bool partyOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(partyOk, #__VA_ARGS__);                \
        if (!partyOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> partyDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// With tiles of 256 m, as JoinedWorldTests has them: a small map still meets its neighbours.
std::shared_ptr<const DefDatabase> partyJoinedDefs() {
    const auto textOf = [](const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    const std::filesystem::path root = std::filesystem::path(COLONY_DATA_DIR);
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "defs")) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && entry.path().extension() == ".json" && name != "JoinedWorldRules.json" && name != "WorldTravelRules.json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<DefSource> sources;
    for (const std::filesystem::path& file : files) {
        sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), textOf(file)});
    }
    sources.push_back(DefSource{"Rules", "JoinedWorldRules.json",
                                R"([{"defName": "JoinedWorldRules", "mapSize": 256}])"});
    sources.push_back(DefSource{"Rules", "WorldTravelRules.json", R"([{"defName": "WorldTravelRules", "tileMetres": 256}])"});
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, textOf(root / "tuning.json"), *db, errors);
    for (const std::string& e : errors) {
        MESSAGE(e);
    }
    return db;
}

struct PartyTest {
    std::unique_ptr<Sim> sim;
    Entity hero = kNoEntity;
    std::vector<Entity> friends;

    explicit PartyTest(int people, int size = 128, int x = 30, int y = 30) {
        SimSettings settings{7, size, 0, 0, true};
        sim = std::make_unique<Sim>(settings, partyDefs());
        for (int cy = 0; cy < size; ++cy) {
            for (int cx = 0; cx < size; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        hero = person(x, y);
        reg().get<Colonist>(hero).protagonist = true;
        for (int i = 0; i < people; ++i) {
            friends.push_back(person(x + 4 + i % 10 * 2, y + 4 + i / 10 * 2));
        }
        sim->submit(ControlPawnCommand{hero});
        sim->step();
    }
    entt::registry& reg() { return sim->things().registry(); }
    Entity person(int x, int y) {
        const Entity e = sim->things().spawn("Human", CellPos{x, y, 0});
        std::string why;
        sim->apparel().putOn(e, sim->apparel().make(sim->defs().idOf("Things", "Apparel_Parka"), sim->defs().idOf("Things", "Cloth"), -1, CellPos{x, y, 0}, &why), why);
        reg().emplace<Colonist>(e);
        sim->jobs().addWorker(e, {}, false);
        return e;
    }
    void arm(Entity e, const char* gun = "Gun_AssaultRifle") { sim->combat().equip(e, sim->things().make(sim->defs().idOf("Things", gun))); }
    Entity raider(int x, int y) {
        const Entity e = sim->things().spawn("Human", CellPos{x, y, 0});
        reg().emplace_or_replace<Faction>(e, Faction{2});
        arm(e, "Gun_Revolver");
        sim->fighters().enlist(e, "test");
        return e;
    }
    std::string command(PartyAction action, std::vector<Entity> pawns = {}, int group = 0, bool on = false) {
        PartyCommand c;
        c.action = action;
        c.pawns = std::move(pawns);
        c.group = group;
        c.on = on;
        const uint64_t id = sim->submit(c);
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::CommandFailed && e.command == id) {
                return e.message;
            }
        }
        return std::string();
    }
    void callAll() {
        command(PartyAction::Join, friends);
        command(PartyAction::Call, {}, 0, true);
    }
    const PartyMember& member(Entity e) { return reg().get<PartyMember>(e); }
    const Position& at(Entity e) { return reg().get<Position>(e); }
    float apart(Entity a, Entity b) { return std::hypot(at(a).x - at(b).x, at(a).y - at(b).y); }
    float farthest() {
        float d = 0.0f;
        for (const Entity e : friends) {
            d = std::max(d, apart(e, hero));
        }
        return d;
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim->step();
        }
    }
    // The player walks there, 4 m a second.
    bool walk(float x, float y, int most = 4000) {
        for (int i = 0; i < most; ++i) {
            const Position& p = at(hero);
            const float dx = x - p.x;
            const float dy = y - p.y;
            const float far = std::hypot(dx, dy);
            if (far < 0.3f) {
                return true;
            }
            const float go = std::min(far, 0.13f);
            sim->submit(DirectMoveCommand{hero, p.x + dx / far * go, p.y + dy / far * go});
            sim->step();
        }
        return false;
    }
    template <typename F>
    bool until(int limit, F done) {
        for (int i = 0; i < limit && !done(); ++i) {
            sim->step();
        }
        return done();
    }
    void knockDown(Entity e) {
        Rng rng(3);
        for (int i = 0; i < 400 && !reg().get<Health>(e).downed; ++i) {
            sim->health().applyDamage(e, sim->health().damageTypeId("Blunt"), 3.0f, -1, rng);
        }
    }
};

struct PartyLane {
    float x = -1.0f;
    float y = -1.0f;
    int dx = 0;
    int dy = 0;
};

bool partyLane(const Sim& sim, PartyLane& out) {
    // A clear lane over one of the lines.
    const float half = static_cast<float>(sim.map().width()) * 0.5f;
    int ox = 0, oy = 0, size = 0;
    int& dx = out.dx;
    int& dy = out.dy;
    float& x = out.x;
    float& y = out.y;
    for (int dir = 0; dir < 8 && x < 0.0f; ++dir) {
        dx = World::kNeighbourDx[dir];
        dy = World::kNeighbourDy[dir];
        for (int k = -100; k <= 100 && x < 0.0f && dx * dy == 0; k += 2) {
            const float side = static_cast<float>(k) + 0.5f;
            const auto at = [&](float along) {
                return std::pair{half + static_cast<float>(dx) * along + (dx == 0 ? side : 0.0f), half + static_cast<float>(dy) * along + (dy == 0 ? side : 0.0f)};
            };
            bool over = false;
            for (int d = 0; d < 8 && !over; ++d) {
                const int tile = sim.world()->neighbour(sim.world()->startTile(), d);
                const auto [px, py] = at(half + 26.0f);
                over = tile >= 0 && sim.world()->canVisit(tile) && sim.tilePlace(tile, ox, oy, size) && px > static_cast<float>(ox) + 2.0f &&
                       py > static_cast<float>(oy) + 2.0f && px < static_cast<float>(ox + size) - 2.0f && py < static_cast<float>(oy + size) - 2.0f;
            }
            for (float a = half - 20.0f; a < half + 26.0f && over; a += 0.5f) {
                const auto [px, py] = at(a);
                over = swimmerFitsAt(sim.map(), px, py, 0.6f, 0);
            }
            if (over) {
                std::tie(x, y) = at(half - 12.0f);
            }
        }
    }
    return x > 0.0f;
}

}  // namespace

TEST_CASE("party: joining, leaving, the toggle and the quick groups") {
    PartyTest t(4);
    const std::vector<Entity>& f = t.friends;
    CHECK(t.command(PartyAction::Toggle, {f[0], f[1], t.hero}).empty());
    CHECK(t.member(f[0]).in);
    CHECK(t.member(f[1]).in);
    CHECK(!t.reg().all_of<PartyMember>(t.hero));
    // Two in and one not: the one joins. All of them in: all leave.
    CHECK(t.command(PartyAction::Toggle, {f[0], f[1], f[2]}).empty());
    CHECK(t.member(f[0]).in);
    CHECK(t.member(f[2]).in);
    CHECK(t.command(PartyAction::Toggle, {f[0], f[1], f[2]}).empty());
    CHECK(!t.reg().all_of<PartyMember>(f[0]));
    // Groups stay when they leave.
    CHECK(t.command(PartyAction::SetGroup, {f[0], f[3]}, 2).empty());
    CHECK(t.sim->party().empty());
    CHECK(t.command(PartyAction::JoinGroup, {}, 2).empty());
    CHECK(t.sim->party().size() == 2);
    CHECK(t.command(PartyAction::SetGroup, {f[1]}, 2, true).empty());  // added
    CHECK(t.command(PartyAction::LeaveGroup, {}, 2).empty());
    CHECK(t.sim->party().empty());
    CHECK(t.command(PartyAction::JoinGroup, {}, 2).empty());
    CHECK(t.sim->party().size() == 3);
    CHECK(t.command(PartyAction::SetGroup, {f[2]}, 2).empty());  // instead of them
    CHECK(!t.command(PartyAction::JoinGroup, {}, 5).empty());
    CHECK(!t.command(PartyAction::SetGroup, {f[2]}, 12).empty());
    CHECK(t.command(PartyAction::Leave).empty());  // everybody
    CHECK(t.sim->party().empty());
    CHECK(t.member(f[2]).groups == 2);
    // Somebody who isn't one of ours can't.
    const Entity stranger = t.raider(100, 100);
    CHECK(!t.command(PartyAction::Join, {stranger}).empty());
    // As text and back (replays and saves).
    PartyCommand c;
    c.action = PartyAction::SetGroup;
    c.pawns = {f[0], f[1]};
    c.map = 12;
    c.group = 3;
    c.on = true;
    Command back;
    std::string error;
    PARTY_REQUIRE(commandFromText(commandToText(c), back, error));
    const PartyCommand* same = std::get_if<PartyCommand>(&back);
    PARTY_REQUIRE(same != nullptr);
    CHECK(same->action == PartyAction::SetGroup);
    CHECK(same->pawns == c.pawns);
    CHECK(same->map == 12);
    CHECK(same->group == 3);
    CHECK(same->on);
}

TEST_CASE("party: at home they live their own lives until called, then come and go along") {
    PartyTest t(6);
    t.command(PartyAction::Join, t.friends);
    t.run(60);
    for (const Entity e : t.friends) {
        CHECK(!t.member(e).with);
        CHECK(t.reg().get<Worker>(e).job.type != JobType::FollowPlayer);
    }
    PARTY_REQUIRE(t.walk(90.0f, 60.0f));
    CHECK(t.farthest() > 40.0f);
    t.command(PartyAction::Call, {}, 0, true);
    CHECK(t.until(1500, [&] { return t.farthest() < 8.0f; }));
    t.run(200);
    for (size_t i = 0; i < t.friends.size(); ++i) {
        CHECK(t.member(t.friends[i]).with);
        CHECK(!t.reg().all_of<Fighter>(t.friends[i]));
        for (size_t k = 0; k < i; ++k) {
            CHECK(t.apart(t.friends[i], t.friends[k]) > 0.5f);  // each has a place of its own
        }
    }
    // On he goes: they keep up all the way.
    float worst = 0.0f;
    for (int i = 0; i < 300; ++i) {
        const Position& p = t.at(t.hero);
        t.sim->submit(DirectMoveCommand{t.hero, p.x - 0.13f, p.y});
        t.sim->step();
        worst = i > 60 ? std::max(worst, t.farthest()) : worst;
    }
    CHECK(worst < 16.0f);
    CHECK(t.until(400, [&] { return t.farthest() < 8.0f; }));
    // Let go again: back to their own lives.
    t.command(PartyAction::Call, {}, 0, false);
    t.run(40);
    for (const Entity e : t.friends) {
        CHECK(t.member(e).in);
        CHECK(!t.member(e).with);
        CHECK(t.reg().get<Worker>(e).job.type != JobType::FollowPlayer);
    }
}

TEST_CASE("party: round a wall they find the way, and told to wait they stay") {
    PartyTest t(5);
    for (int y = 10; y < 90; ++y) {
        t.sim->things().spawn("Wall", CellPos{60, y, 0});
    }
    t.callAll();
    CHECK(t.until(600, [&] { return t.farthest() < 8.0f; }));
    CHECK(t.command(PartyAction::Wait, {t.friends[0]}).empty());
    const Position stays = t.at(t.friends[0]);
    PARTY_REQUIRE(t.walk(58.0f, 95.0f));
    PARTY_REQUIRE(t.walk(64.0f, 95.0f));
    PARTY_REQUIRE(t.walk(66.0f, 40.0f));
    t.run(400);
    for (size_t i = 1; i < t.friends.size(); ++i) {
        CHECK(t.apart(t.friends[i], t.hero) < 9.0f);
    }
    CHECK(std::hypot(t.at(t.friends[0]).x - stays.x, t.at(t.friends[0]).y - stays.y) < 4.0f);
    CHECK(t.command(PartyAction::Come).empty());
    CHECK(t.until(3000, [&] { return t.farthest() < 9.0f; }));
}

TEST_CASE("party: they strip mine with him, and stop when he goes on") {
    PartyTest t(6);
    Sim& sim = *t.sim;
    for (int y = 34; y < 46; ++y) {
        for (int x = 20; x < 40; ++x) {
            sim.mineables().place(CellPos{x, y, 0}, sim.defs().idOf("Things", "Rock_Sandstone"));
        }
    }
    for (Entity& e : t.friends) {  // they were standing in it
        t.reg().get<Position>(e) = Position{10.5f + static_cast<float>(static_cast<uint32_t>(&e - t.friends.data())), 25.5f, 0};
    }
    const size_t before = sim.mineables().count();
    t.callAll();
    t.walk(30.5f, 32.8f);
    int others = 0;
    for (int i = 0; i < 6000 && before - sim.mineables().count() < 10; ++i) {
        if (i % 30 == 0 && t.reg().get<Worker>(t.hero).job.type == JobType::None) {
            for (const CellPos c : {CellPos{30, 34, 0}, CellPos{29, 34, 0}, CellPos{31, 34, 0}}) {
                if (sim.mineables().has(c)) {
                    sim.submit(HandsOnCommand{t.hero, HandsOnMode::Work, kNoEntity, c});
                    break;
                }
            }
        }
        sim.step();
        int digging = 0;
        for (const Entity e : t.friends) {
            digging += t.reg().get<Worker>(e).job.type == JobType::Mine ? 1 : 0;
        }
        others = std::max(others, digging);
    }
    CHECK(others >= 5);
    CHECK(before - sim.mineables().count() >= 10);
    // He goes: nobody digs on, and no mark of theirs is left behind.
    PARTY_REQUIRE(t.walk(60.0f, 20.0f));
    t.run(60);
    CHECK(sim.designations().count() == 0);
    for (const Entity e : t.friends) {
        CHECK(t.reg().get<Worker>(e).job.type != JobType::Mine);
    }
    CHECK(t.until(1200, [&] { return t.farthest() < 9.0f; }));
}

TEST_CASE("party: he fells a tree, they fell the trees round it; who can't use an axe carries") {
    PartyTest t(4);
    Sim& sim = *t.sim;
    for (int i = 0; i < 12; ++i) {
        sim.plants().place(CellPos{26 + i % 4 * 4, 40 + i / 4 * 4, 0}, sim.defs().idOf("Things", "Plant_TreeOak"), 1.0f);
    }
    t.callAll();
    PARTY_REQUIRE(t.walk(30.5f, 38.8f));
    sim.submit(HandsOnCommand{t.hero, HandsOnMode::Work, kNoEntity, CellPos{30, 40, 0}});
    int cutting = 0;
    for (int i = 0; i < 2500; ++i) {
        sim.step();
        int now = 0;
        for (const Entity e : t.friends) {
            now += t.reg().get<Worker>(e).job.type == JobType::CutPlant ? 1 : 0;
        }
        cutting = std::max(cutting, now);
    }
    CHECK(cutting >= 3);
    int left = 0;
    for (int i = 0; i < 12; ++i) {
        left += sim.plants().has(CellPos{26 + i % 4 * 4, 40 + i / 4 * 4, 0}) ? 1 : 0;
    }
    CHECK(left <= 8);
}

TEST_CASE("party: they fight when there is a fight, undrafted, and not before") {
    PartyTest t(5);
    Sim& sim = *t.sim;
    for (size_t i = 0; i < 4; ++i) {
        t.arm(t.friends[i]);
    }
    t.callAll();
    t.run(300);
    const Entity foe = t.raider(62, 30);
    // It knows of nobody: they leave it alone. (Its back is turned, and it is told of nobody.)
    Fighter& asleep = t.reg().get<Fighter>(foe);
    asleep.alert = Alert::Unaware;
    t.run(20);
    if (t.reg().get<Fighter>(foe).alert == Alert::Unaware) {
        for (const Entity e : t.friends) {
            CHECK(!t.reg().all_of<Fighter>(e));
        }
    }
    t.reg().get<Fighter>(foe).alert = Alert::Alerted;
    t.reg().get<Fighter>(foe).target = t.hero;
    CHECK(t.until(900, [&] { return t.reg().all_of<Fighter>(t.friends[0]); }));
    CHECK(!t.reg().get<Fighter>(t.friends[0]).drafted);
    CHECK(t.until(4000, [&] { return !t.reg().valid(foe) || sim.health().incapacitated(foe); }));
    CHECK(!t.reg().all_of<Fighter>(t.friends[4]));  // empty hands: not in the line
    CHECK(t.until(900, [&] {
        return std::none_of(t.friends.begin(), t.friends.end(), [&](Entity e) { return !sim.health().incapacitated(e) && t.reg().all_of<Fighter>(e); });
    }));
}

TEST_CASE("party: a member the player drafts is his to order, and comes back to the party afterwards") {
    PartyTest t(2);
    t.callAll();
    t.run(60);
    t.sim->submit(DraftCommand{t.friends[0], true});
    t.run(40);
    PARTY_REQUIRE(t.reg().all_of<Fighter>(t.friends[0]));
    CHECK(t.reg().get<Fighter>(t.friends[0]).drafted);
    CHECK(!t.member(t.friends[0]).with);
    PARTY_REQUIRE(t.walk(70.0f, 30.0f));
    CHECK(t.apart(t.friends[0], t.hero) > 25.0f);
    t.sim->submit(DraftCommand{t.friends[0], false});
    CHECK(t.until(1500, [&] { return t.farthest() < 8.0f; }));
}

TEST_CASE("party: among traps they step where he stepped, and they creep when he creeps") {
    PartyTest t(6);
    Sim& sim = *t.sim;
    t.callAll();
    t.run(300);
    // A field of somebody's traps with one crooked way through it.
    std::vector<Entity> traps;
    for (int x = 50; x < 62; ++x) {
        for (int y = 24; y < 38; ++y) {
            const bool way = (y == 30 && x < 56) || (x == 55 && y >= 30 && y <= 34) || (y == 34 && x >= 55);
            if (!way) {
                const Entity trap = sim.things().spawn("TrapSpike", CellPos{x, y, 0});
                t.reg().emplace_or_replace<Rigged>(trap, Rigged{2, trap, 1.0f, false});
                traps.push_back(trap);
            }
        }
    }
    PARTY_REQUIRE(t.walk(48.5f, 30.5f));
    PARTY_REQUIRE(t.walk(55.5f, 30.5f));
    PARTY_REQUIRE(t.walk(55.5f, 34.5f));
    PARTY_REQUIRE(t.walk(75.5f, 34.5f));
    t.run(900);
    int sprung = 0;
    for (const Entity trap : traps) {
        sprung += !t.reg().valid(trap) || t.reg().get<Trap>(trap).sprung ? 1 : 0;
    }
    CHECK(sprung == 0);
    CHECK(t.farthest() < 14.0f);
    // Creeping.
    sim.combat().setStance(t.hero, Stance::Crouching);
    t.run(40);
    int low = 0;
    for (const Entity e : t.friends) {
        low += t.reg().get<Posture>(e).stance == Stance::Crouching ? 1 : 0;
    }
    CHECK(low == 6);
    sim.combat().setStance(t.hero, Stance::Standing);
    t.run(40);
    for (const Entity e : t.friends) {
        CHECK(t.reg().get<Posture>(e).stance == Stance::Standing);
    }
}

TEST_CASE("party: the hurt are seen to, and carried along when he goes on") {
    PartyTest t(3);
    Sim& sim = *t.sim;
    t.callAll();
    t.run(200);
    t.knockDown(t.friends[2]);
    PARTY_REQUIRE(t.reg().get<Health>(t.friends[2]).downed);
    PARTY_REQUIRE(!t.reg().get<Health>(t.friends[2]).dead);
    PARTY_REQUIRE(t.walk(90.0f, 30.0f));
    CHECK(t.until(1500, [&] { return t.apart(t.friends[2], t.hero) < 12.0f; }));
    CHECK(t.until(900, [&] { return !t.reg().all_of<HandCarried>(t.friends[2]); }));  // laid down where he stays
    CHECK(t.apart(t.friends[2], t.hero) < 12.0f);
    (void)sim;
}

TEST_CASE("party: he gets on a horse, they take the others; he gets off, so do they") {
    PartyTest t(3);
    Sim& sim = *t.sim;
    std::vector<Entity> horses;
    for (int i = 0; i < 4; ++i) {
        const Entity h = sim.things().spawn("Horse", CellPos{26 + i * 3, 36, 0});
        t.reg().get<Animal>(h).wild = false;
        horses.push_back(h);
    }
    t.callAll();
    t.run(200);
    std::string why;
    CHECK_MESSAGE(sim.riding().mount(t.hero, horses[0], false, why), why);
    PARTY_REQUIRE(sim.riding().of(t.hero) != nullptr);
    CHECK(t.until(1500, [&] { return std::all_of(t.friends.begin(), t.friends.end(), [&](Entity e) { return sim.riding().of(e) != nullptr; }); }));
    t.run(300);  // they stay up as long as he does
    for (const Entity e : t.friends) {
        CHECK(sim.riding().of(e) != nullptr);
    }
    CHECK(sim.riding().dismount(t.hero, why));
    CHECK(t.until(600, [&] { return std::none_of(t.friends.begin(), t.friends.end(), [&](Entity e) { return sim.riding().of(e) != nullptr; }); }));
}

TEST_CASE("party: a saved game goes on the same") {
    PartyTest t(5);
    t.callAll();
    t.command(PartyAction::SetGroup, {t.friends[0], t.friends[1]}, 4);
    t.command(PartyAction::Wait, {t.friends[3]});
    for (int i = 0; i < 90; ++i) {
        const Position& p = t.at(t.hero);
        t.sim->submit(DirectMoveCommand{t.hero, p.x + 0.13f, p.y});
        t.sim->step();
    }
    SaveLoadResult loaded = loadSim(saveSim(*t.sim), partyDefs());
    CHECK(loaded.error == "");
    PARTY_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == t.sim->stateHash());
    for (int i = 0; i < 400; ++i) {
        t.sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == t.sim->stateHash());
    CHECK(loaded.sim->party().size() == 5);
    CHECK(loaded.sim->things().registry().get<PartyMember>(t.friends[0]).groups == 8);
}

TEST_CASE("party: fast travel takes them along, and from far away they can be sent home") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 192;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    Sim sim(s, partyDefs());
    sim.stepMany(5);
    Entity hero = kNoEntity;
    PartyCommand join;
    join.action = PartyAction::Join;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        (c.protagonist ? hero : join.pawns.emplace_back(e)) = e;
    }
    PARTY_REQUIRE(hero != kNoEntity);
    PARTY_REQUIRE(join.pawns.size() >= 2);
    const size_t people = join.pawns.size();
    sim.submit(ControlPawnCommand{hero});
    sim.submit(join);
    sim.stepMany(3);
    CHECK(sim.party().size() == people);
    int tile = -1;
    for (int d = 0; d < 8 && tile < 0; ++d) {
        const int next = sim.world()->neighbour(sim.world()->startTile(), d);
        tile = next >= 0 && sim.world()->canVisit(next) && sim.world()->tile(next).settlement == kNoSettlement ? next : -1;
    }
    PARTY_REQUIRE(tile >= 0);
    GodModeCommand go;
    go.action = GodModeAction::Travel;
    go.recipe = std::to_string(tile);
    sim.submit(go);
    sim.stepMany(20);
    PARTY_REQUIRE(sim.otherMap(tile) != nullptr);
    std::vector<PartyPerson> party = sim.party();
    PARTY_REQUIRE(party.size() == people);
    for (const PartyPerson& p : party) {
        CHECK(p.tile == tile);
        CHECK(p.sameMap);
        CHECK(p.with);  // away from home nobody has to call them
        CHECK(std::find(join.pawns.begin(), join.pawns.end(), p.colonist) != join.pawns.end());
    }
    sim.stepMany(300);
    const Sim& there = *sim.otherMap(tile);
    for (const PartyPerson& p : sim.party()) {
        CHECK(there.things().registry().get<Worker>(p.pawn).job.type != JobType::None);
    }
    // One is sent home: out of the party, and on the road.
    PartyCommand home;
    home.action = PartyAction::SendHome;
    home.pawns = {sim.party().front().pawn};
    home.map = tile;
    const uint64_t id = sim.submit(home);
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            CHECK(e.message == "");
        }
    }
    CHECK(sim.party().size() == people - 1);
    // And back with the others.
    go.recipe = std::to_string(sim.world()->startTile());
    sim.submit(go);
    sim.stepMany(20);
    for (const PartyPerson& p : sim.party()) {
        CHECK(p.tile == -1);
        CHECK(!p.with);
    }
    CHECK(sim.party().size() == people - 1);
}

TEST_CASE("party: the smoke test's scene: the start of a game, called, a walk, a rock face") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    Sim sim(s, partyDefs());
    sim.stepMany(1);
    Entity hero = kNoEntity;
    PartyCommand join;
    join.action = PartyAction::Toggle;
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        (c.protagonist ? hero : join.pawns.emplace_back(e)) = e;
    }
    PARTY_REQUIRE(hero != kNoEntity);
    PARTY_REQUIRE(join.pawns.size() >= 2);
    sim.submit(ControlPawnCommand{hero});
    sim.submit(join);
    PartyCommand call;
    call.action = PartyAction::Call;
    call.on = true;
    sim.submit(call);
    sim.step();
    const auto at = [&](Entity e) { return sim.things().registry().get<Position>(e); };
    const auto farthest = [&] {
        float d = 0.0f;
        for (const Entity e : join.pawns) {
            d = std::max(d, std::hypot(at(e).x - at(hero).x, at(e).y - at(hero).y));
        }
        return d;
    };
    for (int i = 0; i < 1500 && farthest() > 9.0f; ++i) {
        sim.step();
    }
    CHECK(farthest() <= 9.0f);
    float worst = 0.0f;
    float gone = 0.0f;
    for (const auto& way : {std::pair{0.13f, 0.0f}, std::pair{0.0f, 0.13f}, std::pair{-0.13f, 0.0f}, std::pair{0.0f, -0.13f}}) {
        for (int i = 0; i < 200 && gone < 20.0f; ++i) {
            const Position p = at(hero);
            sim.submit(DirectMoveCommand{hero, p.x + way.first, p.y + way.second});
            sim.step();
            const float moved = std::abs(at(hero).x - p.x) + std::abs(at(hero).y - p.y);
            if (moved < 0.02f) {
                break;
            }
            gone += moved;
            worst = std::max(worst, farthest());
        }
    }
    CHECK(gone >= 20.0f);
    CHECK(worst <= 18.0f);
    const int cx = static_cast<int>(at(hero).x);
    const int cy = static_cast<int>(at(hero).y);
    CellPos face{-1, -1, 0};
    for (int dy = 2; dy <= 4; ++dy) {
        for (int dx = -5; dx <= 5; ++dx) {
            const CellPos c{cx + dx, cy + dy, 0};
            bool empty = sim.map().inBounds(c) && sim.map().walkable(c) && sim.map().buildingAt(c) == kNoEntity;
            for (const Entity e : join.pawns) {
                empty = empty && !(static_cast<int>(at(e).x) == c.x && static_cast<int>(at(e).y) == c.y);
            }
            if (empty) {
                sim.mineables().place(c, sim.defs().idOf("Things", "Rock_Sandstone"));
                face = dy == 2 && (face.x < 0 || std::abs(dx) < std::abs(face.x - cx)) ? c : face;
            }
        }
    }
    PARTY_REQUIRE(face.x >= 0);
    sim.submit(HandsOnCommand{hero, HandsOnMode::Work, kNoEntity, face});
    int digging = 0;
    for (int i = 0; i < 900 && digging == 0; ++i) {
        sim.step();
        for (const Entity e : join.pawns) {
            digging += sim.things().registry().get<Worker>(e).job.type == JobType::Mine ? 1 : 0;
        }
    }
    CHECK(digging > 0);
}

TEST_CASE("party: in the connected world they walk over the line after him") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.joined = true;
    Sim sim(s, partyJoinedDefs());
    Entity hero = kNoEntity;
    PartyCommand join;
    join.action = PartyAction::Join;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        (c.protagonist ? hero : join.pawns.emplace_back(e)) = e;
    }
    PARTY_REQUIRE(hero != kNoEntity);
    PartyLane lane;
    PARTY_REQUIRE(partyLane(sim, lane));
    const int dx = lane.dx;
    const int dy = lane.dy;
    const float x = lane.x;
    const float y = lane.y;
    int size = 0;
    entt::registry& reg = sim.things().registry();
    const auto put = [&](Entity e, float back) {
        sim.jobs().interrupt(e, "test");
        Position& p = reg.get<Position>(e);
        p.x = x - static_cast<float>(dx) * back;
        p.y = y - static_cast<float>(dy) * back;
    };
    put(hero, 0.0f);
    for (size_t i = 0; i < join.pawns.size(); ++i) {
        put(join.pawns[i], 2.5f + static_cast<float>(i));
    }
    sim.submit(ControlPawnCommand{hero});
    sim.submit(join);
    sim.stepMany(2);
    Entity now = hero;
    int on = -1;
    for (int i = 0; i < 600 && on < 0; ++i) {
        const Position p = reg.get<Position>(now);
        sim.submit(DirectMoveCommand{now, p.x + 0.13f * static_cast<float>(dx), p.y + 0.13f * static_cast<float>(dy)});
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::TileCrossed && e.target == now) {
                now = e.thing;
                on = static_cast<int>(e.amount);
            }
        }
    }
    PARTY_REQUIRE(on >= 0);
    const Sim& there = *sim.otherMap(on);
    float jump = 0.0f;
    std::vector<std::pair<Entity, std::pair<float, float>>> last;
    bool all = false;
    for (int i = 0; i < 4000 && !all; ++i) {
        sim.step();
        const std::vector<PartyPerson> party = sim.party();
        all = true;
        int tx = 0, ty = 0;
        sim.tilePlace(on, tx, ty, size);
        for (const PartyPerson& p : party) {
            all = all && p.tile == on;
            const Sim& map = p.tile < 0 ? sim : *sim.otherMap(p.tile);
            const Position& pos = map.things().registry().get<Position>(p.pawn);
            const std::pair<float, float> at{pos.x + static_cast<float>(p.tile < 0 ? 0 : tx), pos.y + static_cast<float>(p.tile < 0 ? 0 : ty)};
            const auto was = std::find_if(last.begin(), last.end(), [&](const auto& l) { return l.first == p.colonist; });
            if (was == last.end()) {
                last.emplace_back(p.colonist, at);
            } else {
                jump = std::max(jump, std::hypot(at.first - was->second.first, at.second - was->second.second));
                was->second = at;
            }
        }
    }
    CHECK(all);
    CHECK(jump < 0.8f);  // on their feet all the way
    sim.stepMany(200);
    const Position at = there.things().registry().get<Position>(now);
    for (const PartyPerson& p : sim.party()) {
        const Position& pos = there.things().registry().get<Position>(p.pawn);
        CHECK(p.with);
        CHECK(std::hypot(pos.x - at.x, pos.y - at.y) < 15.0f);
    }
}

TEST_CASE("party: a replay plays back to the same hashes") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 192;
    s.scenario = "Crashlanded";
    s.checkpointEvery = 50;
    Sim sim(s, partyDefs());
    sim.step();
    Entity hero = kNoEntity;
    PartyCommand c;
    c.action = PartyAction::Toggle;
    for (const auto [e, person] : sim.things().registry().view<const Colonist>().each()) {
        (person.protagonist ? hero : c.pawns.emplace_back(e)) = e;
    }
    PARTY_REQUIRE(hero != kNoEntity);
    sim.submit(ControlPawnCommand{hero});
    sim.submit(c);
    c.action = PartyAction::SetGroup;
    c.group = 3;
    sim.submit(c);
    PartyCommand call;
    call.action = PartyAction::Call;
    call.on = true;
    sim.submit(call);
    for (int i = 0; i < 300; ++i) {
        const Position p = sim.things().registry().get<Position>(hero);
        sim.submit(DirectMoveCommand{hero, p.x + 0.1f, p.y + 0.05f});
        sim.step();
    }
    c.action = PartyAction::Wait;
    sim.submit(c);
    sim.stepMany(100);
    Replay reread;
    std::string error;
    PARTY_REQUIRE(readReplay(writeReplay(recordReplay(sim)), reread, error));
    Sim again(s, partyDefs());
    playReplay(reread, again, reread.endStep);
    CHECK(again.stateHash() == sim.stateHash());
    CHECK(again.party().size() == c.pawns.size());
}

TEST_CASE("party: on horses over the line to the next tile") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.joined = true;
    Sim sim(s, partyJoinedDefs());
    Entity hero = kNoEntity;
    PartyCommand join;
    join.action = PartyAction::Join;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        (c.protagonist ? hero : join.pawns.emplace_back(e)) = e;
    }
    PARTY_REQUIRE(hero != kNoEntity);
    PartyLane lane;
    PARTY_REQUIRE(partyLane(sim, lane));
    entt::registry& reg = sim.things().registry();
    std::vector<Entity> all{hero};
    all.insert(all.end(), join.pawns.begin(), join.pawns.end());
    std::string why;
    for (size_t i = 0; i < all.size(); ++i) {
        const float back = static_cast<float>(i) * 3.0f;
        const CellPos at{static_cast<int>(lane.x - static_cast<float>(lane.dx) * back), static_cast<int>(lane.y - static_cast<float>(lane.dy) * back), 0};
        sim.jobs().interrupt(all[i], "test");
        Position& p = reg.get<Position>(all[i]);
        p.x = static_cast<float>(at.x) + 0.5f;
        p.y = static_cast<float>(at.y) + 0.5f;
        const Entity horse = sim.things().spawn("Horse", at);
        reg.get<Animal>(horse).wild = false;
        CHECK_MESSAGE(sim.riding().mount(all[i], horse, false, why), why);
    }
    sim.submit(ControlPawnCommand{hero});
    sim.submit(join);
    PartyCommand call;
    call.action = PartyAction::Call;
    call.on = true;
    sim.submit(call);
    sim.stepMany(2);
    Entity now = hero;
    int on = -1;
    for (int i = 0; i < 900 && on < 0; ++i) {
        PilotCommand drive;
        drive.pawn = now;
        drive.fx = static_cast<float>(lane.dx) * 0.6f;
        drive.fy = static_cast<float>(lane.dy) * 0.6f;
        sim.submit(drive);
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::TileCrossed && e.target == now) {
                now = e.thing;
                on = static_cast<int>(e.amount);
            }
        }
    }
    PARTY_REQUIRE(on >= 0);
    const auto there = [&] {
        const std::vector<PartyPerson> party = sim.party();
        return std::all_of(party.begin(), party.end(), [&](const PartyPerson& p) { return p.tile == on; });
    };
    for (int i = 0; i < 2500 && !there(); ++i) {
        sim.step();
    }
    CHECK(there());
    for (const PartyPerson& p : sim.party()) {
        CHECK(sim.otherMap(on)->riding().of(p.pawn) != nullptr);  // on their horses still
    }
}

TEST_CASE("party: a big raid, a hundred and fifty against fifty") {
    PartyTest t(150, 192, 60, 60);
    for (size_t i = 0; i < t.friends.size(); ++i) {
        if (i % 10 != 0) {
            t.arm(t.friends[i]);
        }
    }
    t.callAll();
    t.run(200);
    std::vector<Entity> foes;
    for (int i = 0; i < 50; ++i) {
        const Entity foe = t.raider(130 + i % 5 * 2, 50 + i / 5 * 2);
        t.reg().get<Fighter>(foe).alert = Alert::Alerted;
        t.reg().get<Fighter>(foe).target = t.hero;
        foes.push_back(foe);
    }
    const auto from = std::chrono::steady_clock::now();
    int steps = 0;
    int fighting = 0;
    int drafted = 0;
    const auto left = [&] { return std::count_if(foes.begin(), foes.end(), [&](Entity e) { return t.reg().valid(e) && !t.sim->health().incapacitated(e) && t.reg().all_of<Fighter>(e) && t.reg().get<Fighter>(e).mode != FightMode::Flee; }); };
    for (; steps < 4000 && left() > 0; ++steps) {
        const Position& p = t.at(t.hero);
        if (p.x < 100.0f && !t.sim->health().incapacitated(t.hero)) {
            t.sim->submit(DirectMoveCommand{t.hero, p.x + 0.1f, p.y});
        }
        t.sim->step();
        if (steps % 60 == 0) {
            int now = 0;
            for (const Entity e : t.friends) {
                const Fighter* f = t.reg().try_get<Fighter>(e);
                now += f != nullptr ? 1 : 0;
                drafted += f != nullptr && f->drafted ? 1 : 0;
            }
            fighting = std::max(fighting, now);
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / std::max(1, steps);
    int down = 0;
    for (const Entity e : t.friends) {
        down += t.sim->health().incapacitated(e) ? 1 : 0;
    }
    MESSAGE("the raid: " << steps << " steps, " << ms << " ms each, " << fighting << " fought, " << down << " of ours down");
    CHECK(left() == 0);
    CHECK(fighting > 100);
    CHECK(drafted == 0);
    CHECK(down < 60);
}

TEST_CASE("party: two hundred of them keep up, cheaply") {
    PartyTest t(200, 192, 40, 40);
    for (size_t i = 0; i < t.friends.size(); i += 2) {
        t.arm(t.friends[i]);
    }
    t.callAll();
    t.run(300);
    const auto ms = [&](int steps, bool walking) {
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < steps; ++i) {
            if (walking) {
                const Position& p = t.at(t.hero);
                t.sim->submit(DirectMoveCommand{t.hero, p.x + 0.13f, p.y + 0.04f});
            }
            t.sim->step();
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / steps;
    };
    const double standing = ms(200, false);
    const double walking = ms(500, true);
    t.command(PartyAction::Leave);
    const double without = ms(200, false);
    MESSAGE("ms a step: standing by him " << standing << ", walking with him " << walking << ", without a party " << without);
    CHECK(walking < 20.0);
}

TEST_CASE("party: two hundred come after him and stand round him") {
    PartyTest t(200, 192, 40, 40);
    t.callAll();
    PARTY_REQUIRE(t.walk(140.0f, 60.0f));
    CHECK(t.until(2400, [&] { return t.farthest() < 32.0f; }));
}
