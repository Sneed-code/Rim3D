#include "FactionRaids.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

namespace factionraids {

using namespace colony;

namespace {

constexpr int kSize = 176;
constexpr int kMid = kSize / 2;
constexpr int kHalf = 13;             // the base is this many cells to each side of the middle
constexpr int kLookSteps = 14400;     // a scouting party has this long
constexpr int kRaidLimit = 21600;     // and a raid this
constexpr const char* kBases[] = {"open camp", "walled, one gate", "guns on one side", "guns, one bare side"};
constexpr int kBaseCount = static_cast<int>(std::size(kBases));

struct Outcome {
    int raids = 0;
    int stuckOn = 0;    // still there at the end of the time
    int wiped = 0;      // every colonist down
    int came = 0;       // raiders
    int lost = 0;       // of them, down, dead or taken
    int ownDown = 0;    // colonists down or dead
    int ownDead = 0;
    int taken = 0;      // carried off
    int eaten = 0;
    int blown = 0;      // targets blown up
    float stolen = 0.0f;
    int goals = 0;      // raids that got what they came for
    int regrouped = 0;
    int strategies[kRaidStrategyCount] = {};

    void add(const Outcome& o) {
        raids += o.raids;
        stuckOn += o.stuckOn;
        wiped += o.wiped;
        came += o.came;
        lost += o.lost;
        ownDown += o.ownDown;
        ownDead += o.ownDead;
        taken += o.taken;
        eaten += o.eaten;
        blown += o.blown;
        stolen += o.stolen;
        goals += o.goals;
        regrouped += o.regrouped;
        for (int i = 0; i < kRaidStrategyCount; ++i) {
            strategies[i] += o.strategies[i];
        }
    }
};

void wallLine(Sim& sim, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            sim.things().spawn("Wall", CellPos{x, y, 0});
        }
    }
}

// A turret with its own fuelled generator behind it.
void gunAt(Sim& sim, int x, int y, int inX, int inY) {
    const Entity generator = sim.things().spawn("WoodFiredGenerator", CellPos{x + 3 * inX, y + 3 * inY, 0});
    if (generator != kNoEntity) {
        sim.jobs().fuel().add(generator, static_cast<int>(sim.jobs().fuel().specOf(generator).capacity));
    }
    for (int i = 1; i <= 3; ++i) {
        sim.things().spawn("PowerConduit", CellPos{x + i * inX, y + i * inY, 0});
    }
    sim.things().spawn("Turret_Mini", CellPos{x, y, 0});
}

// A colony about as strong as what comes for it.
int peopleFor(float points) {
    return std::clamp(static_cast<int>(points / 112.0f), 4, 40);
}

void build(Sim& sim, int base, float points) {
    const int a = kMid - kHalf;
    const int b = kMid + kHalf;
    Things& things = sim.things();
    // The same everywhere: a workshop, a store and a bedroom with something in each, and goods worth taking.
    things.spawn("FabricationBench", CellPos{kMid - 8, kMid + 6, 0});
    things.spawn("HiTechResearchBench", CellPos{kMid + 5, kMid + 6, 0});
    things.spawn("Battery", CellPos{kMid - 8, kMid - 2, 0});
    for (int i = 0; i < 12; ++i) {
        const CellPos at{kMid - 9 + i % 6, kMid - 9 + i / 6, 0};
        things.spawn(i % 3 == 0 ? "Silver" : i % 3 == 1 ? "Steel" : "ComponentIndustrial", at, i % 3 == 2 ? 10 : 75);
    }
    // A few low walls to fight behind.
    for (const int side : {-1, 1}) {
        wallLine(sim, kMid - 2, kMid + side * 4, kMid + 2, kMid + side * 4);
    }
    if (base == 1) {  // walls all round, the gate to the south
        wallLine(sim, a, a, kMid - 2, a);
        wallLine(sim, kMid + 2, a, b, a);
        wallLine(sim, a, b, b, b);
        wallLine(sim, a, a + 1, a, b - 1);
        wallLine(sim, b, a + 1, b, b - 1);
    }
    if (base == 2) {  // four guns to the south and south-west, nothing to the north
        gunAt(sim, kMid - 9, a, 0, 1);
        gunAt(sim, kMid - 3, a, 0, 1);
        gunAt(sim, kMid + 3, a, 0, 1);
        gunAt(sim, kMid + 9, a, 0, 1);
        if (points >= 1500.0f) {
            gunAt(sim, kMid - 6, a - 4, 0, 1);
            gunAt(sim, kMid + 6, a - 4, 0, 1);
        }
    }
    if (base == 3) {  // a wider place: guns out on three sides that can't reach behind the houses, the north left bare
        for (const int off : {-7, 7}) {
            gunAt(sim, kMid + off, kMid - 30, 0, 1);
            gunAt(sim, kMid - 30, kMid + off, 1, 0);
            gunAt(sim, kMid + 30, kMid + off, -1, 0);
        }
    }
}

void people(Sim& sim, uint64_t seed, int count) {
    static constexpr const char* kGuns[] = {"Gun_AssaultRifle", "Gun_BoltActionRifle", "Gun_PumpShotgun", "Gun_Revolver"};
    entt::registry& reg = sim.things().registry();
    for (int i = 0; i < count; ++i) {
        const CellPos at{kMid - 4 + 2 * (i % 5), kMid - 2 + (i / 5), 0};
        const Entity pawn = sim.things().spawn("Human", at);
        if (pawn == kNoEntity) {
            continue;
        }
        Colonist who;
        std::string ignored;
        if (generateColonist(sim.defs(), splitMix64(seed * 131 + static_cast<uint64_t>(i)), false, who, ignored)) {
            reg.emplace_or_replace<Colonist>(pawn, std::move(who));
        }
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", kGuns[i % 4])));
    }
}

float goodsOn(Sim& sim) {
    float worth = 0.0f;
    for (const auto [e, thing, pos, stack] : sim.things().registry().view<const Thing, const Position, const StackCount>().each()) {
        const std::string& name = sim.defs().get(thing.def).defName();
        if (name == "Silver" || name == "Steel" || name == "ComponentIndustrial") {
            worth += static_cast<float>(sim.defs().get(thing.def).number("stats.marketValue", 0.0)) * static_cast<float>(stack.count);
        }
    }
    return worth;
}

// One raid (or a look round, `scouts`) on a fresh copy of the base; `known` goes in and comes out.
Outcome fight(uint64_t seed, int base, const std::string& faction, float points, bool planning, bool scouts, CommanderState& known,
              const std::shared_ptr<const DefDatabase>& defs) {
    Outcome out;
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = kSize;
    settings.flatMap = true;
    Sim sim(settings, defs);
    build(sim, base, points);
    const int kin = peopleFor(points);
    people(sim, seed, kin);
    sim.submit(CommanderCommand{planning ? CommanderAction::PlansOn : CommanderAction::PlansOff, {}, CellPos{}, std::string(), 0});
    sim.stepMany(30);
    std::string error;
    if (planning) {
        CommanderState state;
        state.memories = known.memories;
        for (WarMemory& m : state.memories) {
            m.scoutedAt = std::min<int64_t>(m.scoutedAt, sim.time().seconds);
            for (WarSpot& s : m.spots) {
                s.at = std::min<int64_t>(s.at, sim.time().seconds);
            }
        }
        sim.commander().restore(std::move(state), error);
    }
    const RaidStrategy way = scouts ? RaidStrategy::Scouts : sim.raids().pickStrategy(points, faction);
    if (!sim.raids().startRaid(faction, points, -1, way, -1.0f, error) && !sim.raids().startRaid(faction, points, -1, RaidStrategy::Assault, -1.0f, error)) {
        std::fprintf(stderr, "%s on %s: %s\n", faction.c_str(), kBases[base], error.c_str());
        return out;
    }
    const Squad first = sim.raids().state().squads.back();
    out.raids = 1;
    out.came = static_cast<int>(first.members.size());
    ++out.strategies[static_cast<int>(first.strategy)];
    const float before = goodsOn(sim);
    const std::vector<Entity> raiders = first.members;
    std::vector<char> home(raiders.size(), 0);
    bool over = false;
    bool ate = false;
    // The creature some raids bring (a faction's `brings`): how it fared.
    Entity beast = kNoEntity;
    int beastSteps = 0;
    int beastHits = 0;
    int beastFelled = 0;
    std::vector<Entity> bitten;
    const auto watchBeast = [&](int i) {
        if (beast == kNoEntity && i % 30 == 0) {
            for (const auto [e, thing, fighter] : sim.things().registry().view<const Thing, const Fighter>().each()) {
                beast = sim.defs().get(thing.def).text("race.intelligence") == "Horror" ? e : beast;
            }
        }
        beastSteps += beast != kNoEntity && sim.things().spawned(beast) && !sim.health().incapacitated(beast) ? 1 : 0;
        for (size_t b = bitten.size(); b-- > 0;) {
            if (!sim.things().exists(bitten[b]) || sim.health().incapacitated(bitten[b])) {
                ++beastFelled;
                bitten.erase(bitten.begin() + static_cast<std::ptrdiff_t>(b));
            }
        }
        for (const Event& e : sim.events()) {
            if (e.type == EventType::MeleeHit && beast != kNoEntity && e.thing == beast) {
                ++beastHits;
                if (std::find(bitten.begin(), bitten.end(), e.target) == bitten.end() && !sim.health().incapacitated(e.target)) {
                    bitten.push_back(e.target);
                }
            }
        }
    };
    for (int i = 0; i < (scouts ? kLookSteps : kRaidLimit) && !over; ++i) {
        sim.step();
        watchBeast(i);
        for (const Event& e : sim.events()) {
            if (e.type == EventType::RaidDeed) {
                out.blown += e.message == "blown" ? 1 : 0;
                const bool own = sim.fighters().factionOf(e.target) == kPlayerFaction;
                out.eaten += e.message == "ate" && own ? 1 : 0;
                ate = ate || (e.message == "ate" && own);
            } else if (e.type == EventType::PawnKidnapped && e.message == "left the map") {
                ++out.taken;
            } else if (e.type == EventType::PawnLeftMap) {
                const auto at = std::find(raiders.begin(), raiders.end(), e.thing);
                if (at != raiders.end()) {
                    home[static_cast<size_t>(at - raiders.begin())] = 1;
                }
            }
        }
        over = sim.raids().state().squads.empty();
        if (!over && i % 120 == 0) {
            bool anyUp = false;
            for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
                anyUp = anyUp || (sim.fighters().factionOf(pawn) == kPlayerFaction && !sim.health().incapacitated(pawn));
            }
            if (!anyUp && out.wiped == 0) {
                out.wiped = 1;
            }
            const bool carries = way == RaidStrategy::Thieves || way == RaidStrategy::Kidnappers || way == RaidStrategy::Abductors || way == RaidStrategy::Frenzy;
            over = !anyUp && !carries;
        }
    }
    for (int i = 0; beast != kNoEntity && i < 3600 && sim.things().spawned(beast) && !sim.health().incapacitated(beast); ++i) {
        sim.step();  // it may stay on a while by itself
        watchBeast(i);
    }
    if (beast != kNoEntity) {
        const bool lives = sim.things().spawned(beast) && !sim.health().incapacitated(beast);
        const bool gone = !sim.things().exists(beast) || !sim.things().spawned(beast);
        std::fprintf(stderr, "beast: %s seed %llu, %d hits, %d of those it bit went down, %d s up, %s\n", kBases[base], static_cast<unsigned long long>(seed), beastHits,
                     beastFelled, beastSteps / 30, lives ? "alive" : gone ? "left" : "killed");
    }
    sim.stepMany(60);  // the commander writes its lesson
    out.stuckOn = over || out.wiped > 0 || way == RaidStrategy::Siege ? 0 : 1;  // (a siege goes on for days)
    if (out.stuckOn > 0) {
        for (const Squad& s : sim.raids().state().squads) {
            std::fprintf(stderr, "still on: %s %s on %s seed %llu, state %d stage %d hidden %d, %zu members\n", faction.c_str(), raidStrategyName(s.strategy), kBases[base],
                         static_cast<unsigned long long>(seed), static_cast<int>(s.state), static_cast<int>(s.mission.stage), s.mission.hidden ? 1 : 0, s.members.size());
            const auto where = [&](const char* what, Entity e) {
                if (!sim.things().spawned(e) || sim.health().incapacitated(e)) {
                    return;
                }
                const Position& p = sim.things().registry().get<Position>(e);
                const Fighter* f = sim.things().registry().try_get<Fighter>(e);
                std::fprintf(stderr, "    %s at %.1f %.1f", what, p.x, p.y);
                if (f != nullptr) {
                    std::fprintf(stderr, " mode %d walk %d advances %d goal %d %d known %zu target %d anchor %d %d leash %.0f spot %d %d moveOrdered %d retreat %d hasSpot %d nextPlan %lld alert %d weapon %s moving %.2f pain %.2f\n", static_cast<int>(f->mode), static_cast<int>(f->walk), f->advances ? 1 : 0,
                                 f->hasGoal ? f->goal.x : -1, f->hasGoal ? f->goal.y : -1, f->known.size(), f->target != kNoEntity ? 1 : 0, f->anchor.x, f->anchor.y, static_cast<double>(f->leash), f->spot.x, f->spot.y,
                                 f->moveOrdered ? 1 : 0, f->retreat ? 1 : 0, f->hasSpot ? 1 : 0, static_cast<long long>(f->nextPlan), static_cast<int>(f->alert),
                                 sim.things().exists(sim.things().registry().get<Gear>(e).weapon) ? sim.defs().get(sim.things().registry().get<Thing>(sim.things().registry().get<Gear>(e).weapon).def).defName().c_str() : "none",
                                 static_cast<double>(sim.things().registry().get<Health>(e).movingFactor), static_cast<double>(sim.things().registry().get<Health>(e).pain));
                } else {
                    std::fprintf(stderr, "\n");
                }
            };
            for (const Army& a : sim.commander().state().armies) {
                std::fprintf(stderr, "    army style %s phase %s since %lld objective %d %d now %lld\n", a.style.c_str(), armyPhaseName(a.phase), static_cast<long long>(a.phaseSince),
                             a.objective.x, a.objective.y, static_cast<long long>(sim.time().steps));
                for (const ArmyGroup& g : a.groups) {
                    const CommandSquad* led = sim.squads().find(g.squad);
                    std::fprintf(stderr, "      job %d task %d bearing %d cell %d %d since %lld squad goal %d\n", static_cast<int>(g.job), static_cast<int>(g.task), g.bearing, g.cell.x,
                                 g.cell.y, static_cast<long long>(g.taskSince), led != nullptr ? static_cast<int>(led->goal) : -1);
                }
            }
            for (const Entity m : s.members) {
                where("raider", m);
            }
            for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
                if (sim.fighters().factionOf(pawn) == kPlayerFaction) {
                    where("colonist", pawn);
                }
            }
        }
    }
    for (size_t i = 0; i < raiders.size(); ++i) {
        const Entity r = raiders[i];
        out.lost += home[i] == 0 && (!sim.things().exists(r) || sim.health().incapacitated(r)) ? 1 : 0;
    }
    int standing = 0;
    int alive = 0;
    for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
        if (sim.fighters().factionOf(pawn) == kPlayerFaction && sim.things().spawned(pawn)) {
            standing += sim.health().incapacitated(pawn) ? 0 : 1;
            const Health* h = sim.things().registry().try_get<Health>(pawn);
            alive += h != nullptr && !h->dead ? 1 : 0;
        }
    }
    out.ownDown = kin - standing;
    out.ownDead = std::max(0, kin - alive - out.taken);
    out.stolen = std::max(0.0f, before - goodsOn(sim));
    out.regrouped = static_cast<int>(sim.commander().stats().regrouped);
    switch (way) {
        case RaidStrategy::Thieves: out.goals = out.stolen >= 100.0f ? 1 : 0; break;
        case RaidStrategy::Saboteurs: out.goals = out.blown > 0 ? 1 : 0; break;
        case RaidStrategy::Kidnappers:
        case RaidStrategy::Abductors: out.goals = out.taken > 0 ? 1 : 0; break;
        case RaidStrategy::Frenzy: out.goals = ate || out.wiped > 0 ? 1 : 0; break;
        default: out.goals = out.wiped > 0 || 2 * out.ownDown >= kin ? 1 : 0; break;
    }
    known = sim.commander().state();
    return out;
}

}  // namespace

int run(uint64_t firstSeed, int seeds, float points, int raids, const std::string& faction, bool verbose, std::shared_ptr<const DefDatabase> defs) {
    std::vector<std::string> who;
    for (const DefId id : defs->idsOfKind("Factions")) {
        const Def& def = defs->get(id);
        if (faction.empty() ? def.flag("canRaid") && def.has("goals") : def.defName() == faction) {
            who.push_back(def.defName());
        }
    }
    if (who.empty() || seeds < 1) {
        std::fprintf(stderr, "--faction-raids needs the game's defs, a faction that raids and at least one seed\n");
        return 2;
    }
    std::printf("%-12s %-20s %-6s raids  got-it  came lost%%  colonists down/dead  stolen taken eaten blown wiped regroup stuck\n", "faction", "base", "plans");
    int stuck = 0;
    for (const std::string& name : who) {
        Outcome all[2];
        for (int base = 0; base < kBaseCount; ++base) {
            for (const bool planning : {false, true}) {
                Outcome sum;
                for (int k = 0; k < seeds; ++k) {
                    CommanderState known;
                    const uint64_t seed = (firstSeed + static_cast<uint64_t>(k)) * 100 + static_cast<uint64_t>(base);
                    const Def* def = defs->find("Factions", name);
                    if (planning && def->integer("tactics", 0) >= 2 && !def->has("goals.Frenzy")) {
                        (void)fight(seed + 50, base, name, points, true, true, known, defs);
                    }
                    for (int r = 0; r < raids; ++r) {
                        sum.add(fight(seed + static_cast<uint64_t>(r) * 7, base, name, points, planning, false, known, defs));
                    }
                }
                const auto line = [&](const char* where, const Outcome& o) {
                    std::printf("%-12s %-20s %-6s %5d %6.0f%% %5d %4.0f%% %11.1f/%.1f %12.0f %5d %5d %5d %5d %7d %5d ", name.c_str(), where, planning ? "on" : "off", o.raids,
                                100.0 * o.goals / std::max(1, o.raids), o.came, 100.0 * o.lost / std::max(1, o.came), static_cast<double>(o.ownDown) / std::max(1, o.raids),
                                static_cast<double>(o.ownDead) / std::max(1, o.raids), static_cast<double>(o.stolen) / std::max(1, o.raids), o.taken, o.eaten, o.blown, o.wiped,
                                o.regrouped, o.stuckOn);
                    for (int i = 0; i < kRaidStrategyCount; ++i) {
                        if (o.strategies[i] > 0) {
                            std::printf(" %s:%d", raidStrategyName(static_cast<RaidStrategy>(i)), o.strategies[i]);
                        }
                    }
                    std::printf("\n");
                };
                if (verbose) {
                    line(kBases[base], sum);
                    std::fflush(stdout);
                }
                all[planning ? 1 : 0].add(sum);
                stuck += sum.stuckOn;
                if (base == kBaseCount - 1) {
                    line("ALL", all[planning ? 1 : 0]);
                }
            }
        }
        std::fflush(stdout);
    }
    return stuck > 0 ? 1 : 0;
}

}  // namespace factionraids
