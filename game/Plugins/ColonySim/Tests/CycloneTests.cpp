// Twisters and cyclones (sneed 2026-12-26, docs/design/cyclone.md): the wind, what it breaks and what it leaves standing.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/CycloneDebris.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> cycloneDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct CycloneScene {
    std::unique_ptr<Sim> sim;
    int blown = 0;
    int wrecked = 0;
    int felled = 0;
    float farthest = 0.0f;

    CycloneScene() {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, cycloneDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    entt::registry& reg() const { return sim->things().registry(); }

    Entity build(const char* def, const char* stuffName, int x, int y) const {
        const Entity e = sim->things().spawn(def, CellPos{x, y, 0});
        CHECK(e != kNoEntity);
        const DefId stuff = sim->defs().idOf("Things", stuffName);
        CHECK(stuff.valid());
        if (e == kNoEntity || !stuff.valid()) {
            return e;
        }
        reg().emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg().get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * sim->defs().get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        return e;
    }
    // Four walls, a door in the south one, a roof.
    std::vector<Entity> house(const char* stuff, int x0, int y0, int size) const {
        std::vector<Entity> walls;
        std::vector<CellPos> roof;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                roof.push_back(CellPos{x0 + x, y0 + y, 0});
                if (x == 0 || y == 0 || x == size - 1 || y == size - 1) {
                    walls.push_back(build(y == 0 && x == size / 2 ? "Door" : "Wall", stuff, x0 + x, y0 + y));
                }
            }
        }
        sim->rooms().addThinRoofs(roof);
        sim->step();
        return walls;
    }
    int standing(const std::vector<Entity>& walls) const {
        int n = 0;
        for (const Entity e : walls) {
            n += reg().valid(e) && sim->things().spawned(e) ? 1 : 0;
        }
        return n;
    }
    int roofed(int x0, int y0, int size) const {
        int n = 0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                n += sim->map().roof(CellPos{x0 + x, y0 + y, 0}) != Roof::None ? 1 : 0;
            }
        }
        return n;
    }
    void storm(CycloneKind kind, float x, float y, float dirX, float dirY, float core, float peak, float travel, float seconds) const {
        CycloneCommand c;
        c.kind = static_cast<int>(kind);
        c.x = x;
        c.y = y;
        c.dirX = dirX;
        c.dirY = dirY;
        c.core = core;
        c.peak = peak;
        c.travel = travel;
        c.seconds = seconds;
        sim->submit(c);
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                blown += e.type == EventType::RoofCollapsed && e.message == "blown" ? 1 : 0;
                wrecked += e.type == EventType::BuildingWrecked ? 1 : 0;
                felled += e.type == EventType::PlantRemoved && e.message == "broken" ? 1 : 0;
            }
        }
    }
};

CycloneStorm cycloneTwister() {
    CycloneStorm c;
    c.x = 50.0f;
    c.y = 50.0f;
    c.core = 10.0f;
    c.outer = 60.0f;
    c.peak = 60.0f;
    c.travel = 0.0f;
    c.strength = 1.0f;
    return c;
}

}  // namespace

TEST_CASE("Cyclone: the wind goes round a calm eye, hardest on its wall") {
    const CycloneStorm c = cycloneTwister();
    CHECK(cyclone::windAt(c, 50.0f, 50.0f, 10.0f, false).speed() < 1.0f);
    const CycloneWind wall = cyclone::windAt(c, 60.0f, 50.0f, 10.0f, false);
    CHECK(wall.speed() == doctest::Approx(60.0f).epsilon(0.02));
    CHECK(wall.y > 50.0f);  // east of the middle it blows north: against the clock
    CHECK(wall.up > 15.0f);
    const CycloneWind out = cyclone::windAt(c, 80.0f, 50.0f, 10.0f, false);
    CHECK(out.speed() < 25.0f);
    CHECK(out.x < 0.0f);  // drawn in
    CHECK(cyclone::windAt(c, 111.0f, 50.0f, 10.0f).speed() == 0.0f);
    CycloneStorm wide = c;
    wide.kind = CycloneKind::Cyclone;
    CHECK(cyclone::windAt(wide, 80.0f, 50.0f, 10.0f, false).speed() > out.speed() * 1.4f);  // a cyclone reaches further out
    CHECK(cyclone::reachOf(c, 30.0f) > 15.0f);
    CHECK(cyclone::reachOf(c, 30.0f) < 40.0f);
    CHECK(cyclone::reachOf(c, 200.0f) == 0.0f);
}

TEST_CASE("Cyclone: a wooden house loses its roof and walls, a stone one beside it stands") {
    CycloneScene s;
    const std::vector<Entity> wood = s.house("WoodLog", 40, 58, 9);
    const std::vector<Entity> stone = s.house("BlocksGranite", 40, 74, 9);
    CHECK(s.roofed(40, 58, 9) > 60);
    CHECK(s.roofed(40, 74, 9) > 60);
    s.storm(CycloneKind::Twister, 44.0f, 25.0f, 0.0f, 1.0f, 7.0f, 62.0f, 4.0f, 25.0f);
    s.steps(1100);
    MESSAGE("wood: walls " << s.standing(wood) << "/" << wood.size() << " roof " << s.roofed(40, 58, 9) << "; stone: walls " << s.standing(stone) << "/"
                           << stone.size() << " roof " << s.roofed(40, 74, 9) << "; blown " << s.blown << " wrecked " << s.wrecked);
    CHECK(s.roofed(40, 58, 9) < 20);
    CHECK(s.blown > 30);
    CHECK(s.standing(wood) < static_cast<int>(wood.size()) - 4);
    int fell = 0;
    for (size_t i = 0; i < stone.size(); ++i) {
        fell += i != 4 && !s.reg().valid(stone[i]) ? 1 : 0;  // the fifth is the door: thinner
    }
    CHECK(fell == 0);
}

TEST_CASE("Cyclone: a gentle one breaks nothing, a terrible one takes stone too") {
    for (const float peak : {26.0f, 120.0f}) {
        CycloneScene s;
        const std::vector<Entity> stone = s.house("BlocksGranite", 40, 58, 9);
        s.storm(CycloneKind::Cyclone, 44.0f, 20.0f, 0.0f, 1.0f, 22.0f, peak, 3.0f, 45.0f);
        s.steps(1500);
        MESSAGE("peak " << peak << ": walls " << s.standing(stone) << "/" << stone.size() << " roof " << s.roofed(40, 58, 9));
        if (peak < 50.0f) {
            CHECK(s.wrecked == 0);
            CHECK(s.blown == 0);
            CHECK(s.standing(stone) == static_cast<int>(stone.size()));
            for (const Entity e : stone) {
                CHECK(s.reg().get<HitPoints>(e).current == s.reg().get<HitPoints>(e).max);
            }
        } else {
            CHECK(s.roofed(40, 58, 9) < 40);
            CHECK(s.standing(stone) < static_cast<int>(stone.size()));
        }
    }
}

TEST_CASE("Cyclone: the wind picks up loose things and people, and a roof keeps them safe") {
    CycloneScene s;
    s.house("BlocksGranite", 60, 58, 7);
    std::vector<Entity> logs;
    std::vector<Position> was;
    for (int i = 0; i < 12; ++i) {
        logs.push_back(s.sim->things().spawn("Cloth", CellPos{40 + i, 60, 0}, 5));
        was.push_back(s.reg().get<Position>(logs.back()));
    }
    const Entity inside = s.sim->things().spawn("Cloth", CellPos{63, 61, 0}, 5);
    const Entity walker = s.sim->things().spawn("Human", CellPos{45, 62, 0}, 1);
    const Entity safe = s.sim->things().spawn("Human", CellPos{62, 62, 0}, 1);
    // Whoever sees something coming steps out of its way, so there is a row of them across the storm's path.
    std::vector<Entity> row{walker};
    for (int i = 0; i < 6; ++i) {
        row.push_back(s.sim->things().spawn(i % 2 == 0 ? "Human" : "Goat", CellPos{38 + 3 * i, 66, 0}, 1));
    }
    for (const Entity e : {walker, safe}) {
        (void)s.reg().get_or_emplace<Colonist>(e);
        s.sim->submit(DraftCommand{e, true});
    }
    s.storm(CycloneKind::Twister, 46.0f, 45.0f, 0.0f, 1.0f, 6.0f, 62.0f, 3.0f, 20.0f);
    int thrown = 0;
    int goats = 0;
    int flying = 0;
    size_t most = 0;
    float top = 0.0f;
    for (int i = 0; i < 700; ++i) {
        s.steps(1);
        for (size_t k = 0; k < row.size(); ++k) {
            const bool up = s.reg().valid(row[k]) && s.reg().all_of<Thrown>(row[k]);
            thrown += up ? 1 : 0;
            goats += up && k > 0 && k % 2 == 0 ? 1 : 0;
        }
        CHECK(!s.reg().all_of<Thrown>(safe));
        flying += s.sim->flung().bodies().empty() ? 0 : 1;
        most = std::max(most, s.sim->flung().bodies().size());
        for (const FlungBody& b : s.sim->flung().bodies()) {
            top = std::max(top, std::sqrt(b.vx * b.vx + b.vy * b.vy));
            CHECK(std::isfinite(b.x + b.y + b.z));
        }
    }
    MESSAGE("thrown steps " << thrown << " of them goats " << goats << " flying steps " << flying << " at once " << most << " fastest " << top << " walker dead " << s.reg().get<Health>(walker).dead);
    CHECK(thrown > 5);
    CHECK(goats > 0);
    CHECK(flying > 60);
    CHECK(static_cast<int>(most) <= s.sim->cyclones().rules().flying);
    CHECK(top < 80.0f);
    CHECK(s.reg().get<Position>(inside).x == doctest::Approx(63.5f));
    int moved = 0;
    for (size_t i = 0; i < logs.size(); ++i) {
        const Position* now = s.reg().valid(logs[i]) ? s.reg().try_get<Position>(logs[i]) : nullptr;
        moved += now == nullptr || std::fabs(now->x - was[i].x) + std::fabs(now->y - was[i].y) > 2.0f ? 1 : 0;
    }
    CHECK(moved > 4);
}

TEST_CASE("Cyclone: walking against the wind is slow, with it a little faster, and a roof keeps it off, for people and animals") {
    CycloneScene s;
    s.house("BlocksGranite", 60, 58, 7);
    const Entity walker = s.sim->things().spawn("Human", CellPos{45, 62, 0}, 1);
    const Entity cow = s.sim->things().spawn("Cow", CellPos{45, 64, 0}, 1);
    const Entity inside = s.sim->things().spawn("Human", CellPos{62, 62, 0}, 1);
    s.steps(1);
    CycloneStorm c = cycloneTwister();
    c.x = 30.0f;  // north wind on those two, about 25 metres a second
    c.y = 62.0f;
    c.core = 6.0f;
    c.life = 100000;
    CHECK(s.sim->cyclones().start(c) != 0);
    s.steps(70);
    for (const Entity e : {walker, cow, inside}) {
        CHECK(s.reg().valid(e));
        if (!s.reg().valid(e)) {
            return;
        }
        const Position& at = s.reg().get<Position>(e);
        const CycloneWind w = s.sim->cyclones().windOn(at.x, at.y, 0, 1.0f);
        Mover& mover = s.reg().get<Mover>(e);
        mover.vx = -0.05f * w.x;
        mover.vy = -0.05f * w.y;
        const float against = s.sim->cyclones().moveFactor(e);
        mover.vx = 0.05f * w.x;
        mover.vy = 0.05f * w.y;
        const float with = s.sim->cyclones().moveFactor(e);
        MESSAGE("wind " << w.speed() << " against " << against << " with " << with);
        if (e == inside) {
            CHECK(against == 1.0f);
            CHECK(with == 1.0f);
        } else {
            CHECK(against < 0.85f);
            CHECK(against > 0.3f);
            CHECK(with > 1.0f);
        }
    }
}

TEST_CASE("Cyclone: boards off a house strike people and animals who stand downwind, not those under a roof") {
    CycloneScene s;
    s.house("BlocksGranite", 90, 58, 6);
    s.house("WoodLog", 40, 58, 9);
    std::vector<Entity> out;
    for (int x = 36; x <= 56; x += 4) {  // north of the house and round it
        out.push_back(s.sim->things().spawn("Human", CellPos{x, 70, 0}, 1));
        out.push_back(s.sim->things().spawn("Cow", CellPos{x, 73, 0}, 1));
    }
    const Entity inside = s.sim->things().spawn("Human", CellPos{92, 60, 0}, 1);
    s.steps(1);
    s.storm(CycloneKind::Twister, 44.0f, 40.0f, 0.0f, 1.0f, 7.0f, 64.0f, 2.0f, 9.0f);
    // Nobody has been thrown yet when the first is struck: the wind there is still too weak for that.
    int struck = 0;
    int thrown = 0;
    std::vector<Entity> flew;
    for (int i = 0; i < 420; ++i) {
        s.steps(1);
        for (const Entity e : out) {
            if (!s.reg().valid(e)) {
                continue;
            }
            if (s.reg().all_of<Thrown>(e)) {
                if (std::find(flew.begin(), flew.end(), e) == flew.end()) {
                    flew.push_back(e);
                }
                ++thrown;
            } else if (std::find(flew.begin(), flew.end(), e) == flew.end() && !s.reg().get<Health>(e).injuries.empty()) {
                ++struck;
            }
        }
    }
    MESSAGE("steps hurt without having flown " << struck << ", thrown " << thrown);
    CHECK(struck > 0);
    CHECK(s.reg().get<Health>(inside).injuries.empty());
}

TEST_CASE("Cyclone: trees in its path fall with the wind, those out of it stand") {
    CycloneScene s;
    const DefId oak = s.sim->defs().idOf("Things", "Plant_TreeOak");
    CHECK(oak.valid());
    if (!(oak.valid())) {
        return;
    }
    for (int y = 40; y < 80; y += 4) {
        for (int x = 20; x < 110; x += 4) {
            s.sim->plants().place(CellPos{x, y, 0}, oak, 1.0f);
        }
    }
    s.storm(CycloneKind::Twister, 30.0f, 30.0f, 0.0f, 1.0f, 7.0f, 75.0f, 4.0f, 14.0f);
    s.steps(700);
    MESSAGE("felled " << s.felled);
    CHECK(s.felled > 8);
    for (int y = 40; y < 80; y += 4) {
        CHECK(s.sim->plants().has(CellPos{100, y, 0}));
    }
}

TEST_CASE("Cyclone: a storm can be changed, ends, and goes on the same after a save") {
    CycloneScene s;
    s.house("WoodLog", 40, 50, 8);
    for (int i = 0; i < 8; ++i) {
        s.sim->things().spawn("Cloth", CellPos{38 + i, 48, 0}, 4);
    }
    s.storm(CycloneKind::Twister, 44.0f, 40.0f, 0.0f, 1.0f, 7.0f, 70.0f, 2.0f, 60.0f);
    s.steps(200);
    CHECK(s.sim->cyclones().storms().size() == 1);
    if (!(s.sim->cyclones().storms().size() == 1)) {
        return;
    }
    CycloneCommand change;
    change.action = CycloneAction::Change;
    change.id = s.sim->cyclones().storms()[0].id;
    change.core = 9.0f;
    change.peak = 80.0f;
    s.sim->submit(change);
    s.steps(1);
    CHECK(s.sim->cyclones().storms()[0].core == doctest::Approx(9.0f));
    CHECK(s.sim->cyclones().storms()[0].peak == doctest::Approx(80.0f));
    CHECK(s.sim->cyclones().storms()[0].travel == doctest::Approx(2.0f));
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), cycloneDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    if (!loaded.sim) {
        return;
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 240; ++i) {
        s.sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    CycloneCommand end;
    end.action = CycloneAction::End;
    s.sim->submit(end);
    s.steps(140);
    CHECK(s.sim->cyclones().storms().empty());
}

TEST_CASE("Cyclone: the event warns, people keep in, and it passes") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 192;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    Sim sim(settings, cycloneDefs());
    sim.step();
    DevEventCommand fire;
    fire.key = "incident:Cyclone";
    fire.wish.way = "SmallStorm";
    fire.wish.edge = 3;
    sim.submit(fire);
    sim.step();
    for (const Event& e : sim.events()) {
        CHECK_MESSAGE(e.type != EventType::CommandFailed, e.message);
    }
    CHECK(sim.cyclones().storms().size() == 1);
    if (!(sim.cyclones().storms().size() == 1)) {
        return;
    }
    CHECK(sim.disasters().isActive(DisasterKind::Cyclone));
    const CycloneStorm c = sim.cyclones().storms()[0];
    CHECK(c.weather);
    CHECK(c.wait > 5000);
    CHECK(c.dirX > 0.8f);  // from the west
    CHECK(c.x < -c.outer + 6.0f);
    CHECK(!sim.cyclones().gale(CellPos{180, 96, 0}));
    bool passed = false;
    bool stormy = false;
    int out = 0;
    int in = 0;
    for (int i = 0; i < 60000 && !passed; ++i) {
        sim.step();
        passed = sim.cyclones().storms().empty();
        if (i % 30 == 0 && !passed && sim.cyclones().storms()[0].wait == 0) {
            stormy = stormy || sim.defs().get(sim.weather().current()).defName() == "RainyThunderstorm";
            for (const auto [e, colonist, at] : sim.things().registry().view<const Colonist, const Position>().each()) {
                (void)colonist;
                (void)e;
                ++(sim.cyclones().gale(cellOf(at)) ? out : in);
            }
        }
    }
    MESSAGE("in the open " << out << " elsewhere " << in);
    CHECK(passed);
    CHECK(stormy);
    sim.step();
    for (int i = 0; i < 90; ++i) {
        sim.step();
    }
    CHECK(!sim.disasters().isActive(DisasterKind::Cyclone));
}

TEST_CASE("Cyclone: outdoors in the open under it, a colonist goes under the nearest roof") {
    CycloneScene s;
    s.house("BlocksGranite", 60, 58, 7);
    const Entity walker = s.sim->things().spawn("Human", CellPos{45, 62, 0}, 1);
    (void)s.reg().get_or_emplace<Colonist>(walker);
    s.sim->jobs().addWorker(walker, {}, false);
    CycloneStorm c;
    c.kind = CycloneKind::Cyclone;
    c.x = -20.0f;
    c.y = 62.0f;
    c.core = 20.0f;
    c.outer = 80.0f;
    c.peak = 60.0f;
    c.travel = 0.0f;
    c.life = 100000;
    c.weather = true;
    CHECK(s.sim->cyclones().start(c) != 0);
    if (!(s.sim->cyclones().start(c) != 0)) {
        return;
    }
    s.sim->disasters().begin(DisasterKind::Cyclone, 100.0);
    s.steps(1500);
    const Position& at = s.reg().get<Position>(walker);
    CHECK(s.sim->map().roof(cellOf(at)) != Roof::None);
}

TEST_CASE("Cyclone: a twister cast as a spell goes the way it was looked at and lets its caster be") {
    CycloneScene s;
    const Entity caster = s.sim->things().spawn("Human", CellPos{40, 40, 0}, 1);
    (void)s.reg().get_or_emplace<Colonist>(caster);
    s.sim->step();
    s.sim->submit(DraftCommand{caster, true});
    const auto order = [&](AbilityAction action, float x, float y) {
        AbilityCommand a;
        a.action = action;
        a.pawn = caster;
        a.key = "Twister";
        a.aimX = x;
        a.aimY = y;
        a.aimZ = action == AbilityAction::Grant ? 0.0f : s.sim->map().heightAt(x, y);
        s.sim->submit(a);
    };
    order(AbilityAction::Grant, 0.0f, 0.0f);
    s.steps(1);
    order(AbilityAction::Cast, 42.0f, 40.5f);  // too close
    s.steps(2);
    CHECK(s.sim->spells().castOf(caster) == nullptr);
    const Entity foe = s.sim->things().spawn("Human", CellPos{62, 40, 0}, 1);
    order(AbilityAction::Cast, 54.0f, 40.5f);
    bool thrown = false;
    float x = 0.0f;
    for (int i = 0; i < 800; ++i) {
        s.steps(1);
        CHECK(!s.reg().all_of<Thrown>(caster));
        thrown = thrown || s.reg().all_of<Thrown>(foe);
        if (!s.sim->cyclones().storms().empty()) {
            x = s.sim->cyclones().storms()[0].x;
        }
    }
    CHECK(x > 80.0f);
    CHECK(thrown);
    CHECK(s.sim->cyclones().storms().empty());
}

TEST_CASE("Cyclone: the storm command goes through a replay") {
    CycloneCommand c;
    c.action = CycloneAction::Change;
    c.id = 3;
    c.core = 12.5f;
    c.crosses = true;
    std::string error;
    Command back;
    CHECK(commandFromText(commandToText(c), back, error));
    const CycloneCommand* read = std::get_if<CycloneCommand>(&back);
    CHECK(read != nullptr);
    if (!(read != nullptr)) {
        return;
    }
    CHECK(read->action == CycloneAction::Change);
    CHECK(read->id == 3);
    CHECK(read->core == doctest::Approx(12.5f));
    CHECK(read->peak == doctest::Approx(-1.0f));
    CHECK(read->crosses);
}

TEST_CASE("Cyclone: what flies goes round and up, comes down, lies still and is taken away, at any frame rate") {
    const auto flat = [](float, float) { return 0.0f; };
    const auto open = [](float, float, float) { return false; };
    float highest[2] = {0.0f, 0.0f};
    for (int slow = 0; slow < 2; ++slow) {
        const float frame = slow == 0 ? 1.0f / 60.0f : 0.1f;
        CycloneDebris debris(40);
        CycloneStorm c = cycloneTwister();
        for (int i = 0; i < 60; ++i) {
            DebrisPiece p;  // a board
            p.x = 58.0f + 0.05f * static_cast<float>(i);
            p.y = 50.0f;
            p.z = 1.0f + 0.05f * static_cast<float>(i);
            p.hx = 0.5f;
            p.hy = 0.1f;
            p.hz = 0.018f;
            p.kg = 480.0f * 8.0f * p.hx * p.hy * p.hz;
            debris.add(p);
        }
        CHECK(debris.pieces().size() == 40);  // no more than it was told
        for (float t = 0.0f; t < 12.0f; t += frame) {
            debris.step({c}, frame, flat, open, 5.0f);
            for (const DebrisPiece& p : debris.pieces()) {
                CHECK(p.z > -0.01f);
                CHECK(std::sqrt(p.vx * p.vx + p.vy * p.vy) < 75.0f);
                highest[slow] = std::max(highest[slow], p.z);
            }
        }
        c.strength = 0.0f;  // the wind is gone
        for (float t = 0.0f; t < 40.0f; t += frame) {
            debris.step({c}, frame, flat, open, 5.0f);
        }
        CHECK(debris.pieces().empty());
    }
    MESSAGE("highest " << highest[0] << " at 60 frames a second, " << highest[1] << " at 10");
    CHECK(highest[0] > 8.0f);
    CHECK(highest[1] > 0.6f * highest[0]);
    CHECK(highest[1] < 1.6f * highest[0]);
}
