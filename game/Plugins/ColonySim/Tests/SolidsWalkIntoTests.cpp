// "I never ever want to see clipping issues again" (sneed 2026-12-15, docs/design/solids.md): people sent across every model
// in the game, from all four sides, are never inside its shape. They walk round it, vault it or clamber over it.
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> walkIntoDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct WalkIntoResult {
    int inside = 0;   // steps a walker's body was inside the model's shape (not in the air over it)
    int phased = 0;   // walkers that went through everything after being stuck
    int crossed = 0;  // walkers that got to the far side
    int vaulted = 0;  // steps spent vaulting or clambering
    bool placed = false;  // false: it can't stand on plain dry ground (a watermill), so it isn't walked into here
};

// Four people, one on each side of the thing (5 m off its footprint), each sent straight across to the far side.
WalkIntoResult walkInto(const std::shared_ptr<const DefDatabase>& defs, const std::string& name) {
    WalkIntoResult out;
    Sim sim(SimSettings{5, 40, 0, 0, true}, defs);
    const Entity thing = sim.things().spawn(name, CellPos{20, 20, 0});
    if (thing == kNoEntity) {
        return out;
    }
    out.placed = true;
    entt::registry& reg = sim.things().registry();
    const Footprint* footprint = reg.try_get<Footprint>(thing);
    const CellRect rect = footprint != nullptr ? footprint->rect() : CellRect{20, 20, 1, 1, 0};
    const int midX = rect.minX + rect.sizeX / 2;
    const int midY = rect.minY + rect.sizeY / 2;
    const int west = rect.minX - 5;
    const int east = rect.minX + rect.sizeX + 4;
    const int south = rect.minY - 5;
    const int north = rect.minY + rect.sizeY + 4;
    const CellPos from[4] = {{west, midY, 0}, {east, midY, 0}, {midX, south, 0}, {midX, north, 0}};
    const CellPos to[4] = {{east, midY, 0}, {west, midY, 0}, {midX, north, 0}, {midX, south, 0}};
    std::vector<Entity> walkers;
    for (int i = 0; i < 4; ++i) {
        const Entity pawn = sim.things().spawn("Human", from[i]);
        reg.emplace<Colonist>(pawn);
        sim.jobs().addWorker(pawn);
        walkers.push_back(pawn);
        sim.submit(DraftCommand{pawn, true});
    }
    sim.step();
    for (int i = 0; i < 4; ++i) {
        sim.submit(MoveOrderCommand{walkers[static_cast<size_t>(i)], to[i]});
    }
    // A hair inside the outline counts: the walkers' own test is a hair wider (float rounding).
    const float body = kPawnRadius * kSolidBodyShare * 0.98f;
    bool phasedNow[4] = {false, false, false, false};
    for (int step = 0; step < 500; ++step) {
        sim.step();
        for (size_t w = 0; w < walkers.size(); ++w) {
            const Entity pawn = walkers[w];
            const Position& at = reg.get<Position>(pawn);
            if (const char* dbg = std::getenv("WALKINTO_DEBUG"); dbg != nullptr && name == dbg && step % 10 == 0) {
                const Mover& m = reg.get<Mover>(pawn);
                const CellPos nx = m.next < m.path.size() ? m.path[m.next] : CellPos{-1, -1, 0};
                MESSAGE("step " << step << " w" << w << " at " << at.x << "," << at.y << " v " << m.vx << "," << m.vy << " next " << nx.x << ","
                                << nx.y << " state " << static_cast<int>(sim.map().solids().cellState(nx)) << " path " << m.path.size()
                                << " phase " << m.phaseSteps << " trav " << reg.all_of<Traverse>(pawn));
            }
            phasedNow[w] = phasedNow[w] || reg.get<Mover>(pawn).phaseSteps > 0;
            if (reg.all_of<Traverse>(pawn)) {
                ++out.vaulted;
                continue;
            }
            if (sim.map().solids().hits(at.x, at.y, body, at.level)) {
                ++out.inside;
                if (const char* dbg = std::getenv("WALKINTO_DEBUG"); dbg != nullptr && name == dbg) {
                    const Mover& m = reg.get<Mover>(pawn);
                    MESSAGE("INSIDE step " << step << " w" << w << " at " << at.x << "," << at.y << " v " << m.vx << "," << m.vy << " phase "
                                           << m.phaseSteps << " next " << m.next << "/" << m.path.size());
                }
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        const Entity pawn = walkers[static_cast<size_t>(i)];
        out.phased += phasedNow[i] ? 1 : 0;
        const Position& at = reg.get<Position>(pawn);
        const float dx = at.x - (static_cast<float>(to[i].x) + 0.5f);
        const float dy = at.y - (static_cast<float>(to[i].y) + 0.5f);
        out.crossed += dx * dx + dy * dy < 2.0f * 2.0f ? 1 : 0;
    }
    return out;
}

}  // namespace

TEST_CASE("Solids: people sent across every model in the game are never inside it; they go round, vault or clamber over") {
    const std::shared_ptr<const DefDatabase> defs = walkIntoDefs();
    CHECK(defs->size() > 0);
    if (defs->size() == 0) {
        return;
    }
    int models = 0;
    int vaults = 0;
    std::string inside;
    std::string phased;
    std::string stuck;
    std::string unplaced;
    for (const DefId id : defs->idsOfKind("Things")) {
        const Def& def = defs->get(id);
        const SolidShape shape = solidShapeOf(*defs, def);
        if (shape.hulls.empty() || def.numberAt("size", 0, 1.0) > 6.0 || def.numberAt("size", 1, 1.0) > 6.0) {
            continue;
        }
        if (const char* only = std::getenv("WALKINTO_DEBUG"); only != nullptr && def.defName() != only) {
            continue;
        }
        ++models;
        const WalkIntoResult r = walkInto(defs, def.defName());
        if (!r.placed) {
            --models;
            unplaced += def.defName() + " ";
            continue;
        }
        vaults += r.vaulted > 0 ? 1 : 0;
        if (r.inside > 0) {
            inside += def.defName() + " (" + std::to_string(r.inside) + " steps) ";
        }
        if (r.phased > 0) {
            phased += def.defName() + " ";
        }
        if (r.crossed < 4) {
            stuck += def.defName() + " (" + std::to_string(r.crossed) + "/4) ";
        }
    }
    MESSAGE(models << " models walked into from four sides; " << vaults << " were vaulted or clambered over");
    if (!unplaced.empty()) {
        MESSAGE("not on dry ground, not walked into here: " << unplaced);
    }
    CHECK(models > 150);
    CHECK_MESSAGE(inside.empty(), "inside: " << inside);
    CHECK_MESSAGE(phased.empty(), "went through everything after being stuck: " << phased);
    CHECK_MESSAGE(stuck.empty(), "didn't get across: " << stuck);
}
