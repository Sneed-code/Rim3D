#include "DifficultyTable.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace difficultytable {

using namespace colony;

namespace {

constexpr int kFightSteps = 14400;  // four game hours: every fight is long over, or nobody comes

struct Gear {
    const char* name;
    std::vector<const char*> guns;  // dealt round the people
    std::vector<const char*> clothes;
};

const std::vector<Gear>& gears() {
    static const std::vector<Gear> all = {
        {"clothes, a few guns", {"Gun_Revolver", "", "Gun_BoltActionRifle"}, {"Apparel_TShirt", "Apparel_Pants"}},
        {"guns, some flak", {"Gun_Autopistol", "Gun_BoltActionRifle", "Gun_PumpShotgun"}, {"Apparel_TShirt", "Apparel_Pants", "Apparel_SimpleHelmet"}},
        {"rifles and flak", {"Gun_AssaultRifle", "Gun_BoltActionRifle", "Gun_AssaultRifle"},
         {"Apparel_TShirt", "Apparel_Pants", "Apparel_FlakVest", "Apparel_SimpleHelmet"}},
        {"marine armour", {"Gun_ChargeRifle", "Gun_AssaultRifle", "Gun_ChargeRifle"}, {"Apparel_TShirt", "Apparel_Pants", "Apparel_MarineArmor", "Apparel_MarineHelmet"}},
    };
    return all;
}

struct Colony {
    int people;
    int level;
    int day;
    size_t gear;
    float wealthEach;  // stores and buildings a head, on top of the people and what they wear
};

std::vector<Entity> settle(Sim& sim, const Colony& c) {
    const Gear& gear = gears()[c.gear];
    std::vector<Entity> people;
    const int mid = sim.map().width() / 2;
    const int wide = std::max(4, static_cast<int>(c.people / 3 + 1));
    for (int i = 0; i < c.people; ++i) {
        const CellPos at{mid - wide + (i % wide) * 2, mid - 3 * (i / wide), 0};
        const Entity pawn = sim.things().spawn("Human", at);
        if (pawn == kNoEntity) {
            continue;
        }
        if (const char* gun = gear.guns[static_cast<size_t>(i) % gear.guns.size()]; gun[0] != '\0') {
            sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
        }
        for (const char* wear : gear.clothes) {
            if (const DefId def = sim.defs().idOf("Things", wear); def.valid()) {
                sim.combat().equip(pawn, sim.things().make(def));
            }
        }
        sim.things().registry().emplace_or_replace<Colonist>(pawn);
        people.push_back(pawn);
    }
    if (c.wealthEach > 0.0f) {
        const Entity gold = sim.things().spawn("Gold", CellPos{4, 4, 0}, 1);
        if (StackCount* stack = gold == kNoEntity ? nullptr : sim.things().registry().try_get<StackCount>(gold)) {
            stack->count = static_cast<int>(c.wealthEach * static_cast<float>(c.people) / 10.0f);  // one great heap
        }
    }
    // The clock can't be set, so the days gone by come in through the settings: the same factor.
    sim.raids().setLevel([level = c.level] { return level; });
    sim.raids().setThreatTuning([day = c.day](const char* key, float usual) {
        return std::strcmp(key, "events.factor") == 0 ? usual * (1.0f + 0.01f * static_cast<float>(day)) : usual;
    });
    return people;
}

SimSettings field(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 192;
    settings.flatMap = true;
    return settings;
}

struct Outcome {
    int attackers = 0;
    int attackersLost = 0;
    int peopleDown = 0;
    int peopleDead = 0;
    bool held = false;
};

Outcome fight(uint64_t seed, const Colony& c, const std::shared_ptr<const DefDatabase>& defs) {
    Outcome out;
    Sim sim(field(seed), defs);
    const std::vector<Entity> people = settle(sim, c);
    // Sandbags all round, a gap every sixth cell.
    const int mid = sim.map().width() / 2;
    const int reach = 12 + c.people / 6;
    for (int k = -reach; k <= reach; ++k) {
        if ((k + reach) % 6 == 5) {
            continue;
        }
        for (const CellPos at : {CellPos{mid + k, mid - reach, 0}, CellPos{mid + k, mid + reach, 0}, CellPos{mid - reach, mid + k, 0}, CellPos{mid + reach, mid + k, 0}}) {
            sim.things().spawn("Sandbags", at);
        }
    }
    std::string error;
    if (!sim.raids().startRaid("Pirate", 0.0f, -1, error)) {
        return out;
    }
    out.attackers = sim.raids().state().squads.back().started;
    const std::vector<Entity> raiders = sim.raids().state().squads.back().members;
    for (int i = 0; i < kFightSteps && !sim.raids().state().squads.empty(); ++i) {
        sim.step();
        if (i % 60 == 0 && std::all_of(people.begin(), people.end(), [&](Entity p) { return !sim.things().exists(p) || sim.health().incapacitated(p); })) {
            break;
        }
    }
    for (const Entity p : people) {
        const Health* h = sim.things().exists(p) ? sim.things().registry().try_get<Health>(p) : nullptr;
        const bool dead = h == nullptr || h->dead;
        out.peopleDead += dead ? 1 : 0;
        out.peopleDown += !dead && sim.health().incapacitated(p) ? 1 : 0;
    }
    for (const Entity p : raiders) {
        const Health* h = sim.things().exists(p) ? sim.things().registry().try_get<Health>(p) : nullptr;
        out.attackersLost += h != nullptr && (h->dead || sim.health().incapacitated(p)) ? 1 : 0;
    }
    out.held = out.peopleDead + out.peopleDown < static_cast<int>(people.size());
    return out;
}

}  // namespace

int run(uint64_t firstSeed, int seeds, int fights, std::shared_ptr<const DefDatabase> defs) {
    const std::vector<Colony> colonies = {
        {1, 1, 3, 0, 500.0f},      {3, 1, 5, 0, 800.0f},      {6, 1, 8, 0, 1000.0f},     {6, 3, 15, 1, 3000.0f},   {10, 5, 30, 1, 6000.0f},
        {10, 5, 30, 2, 8000.0f},   {10, 11, 60, 2, 9000.0f},  {10, 20, 60, 3, 20000.0f}, {20, 10, 60, 2, 9000.0f},  {40, 20, 120, 2, 12000.0f},
        {80, 30, 200, 3, 20000.0f}, {3, 40, 100, 3, 30000.0f},
    };
    const char* factions[] = {"Pirate", "ClanSavage"};
    bool ok = true;
    std::printf("people level  day  gear                  wealth  gear each  fighter  event diff (level colony day)  quest diff  pirates  clans  per 10");
    std::printf("%s\n", fights > 0 ? "  | fights: held  attackers lost  people down/dead" : "");
    for (const Colony& c : colonies) {
        RaidSystem::Threat event;
        RaidSystem::Threat quest;
        double count[2] = {0.0, 0.0};
        for (int k = 0; k < seeds; ++k) {
            for (int f = 0; f < 2; ++f) {
                Sim sim(field(firstSeed + static_cast<uint64_t>(k)), defs);
                settle(sim, c);
                event = sim.raids().threat(false);
                quest = sim.raids().threat(true);
                std::string error;
                if (sim.raids().startRaid(factions[f], 0.0f, -1, error)) {
                    count[f] += sim.raids().state().squads.back().started;
                } else if (k == 0) {
                    std::fprintf(stderr, "no raid: %s\n", error.c_str());
                }
            }
        }
        const float days = 1.0f + 0.01f * static_cast<float>(c.day);
        const double pirates = count[0] / seeds;
        const double clans = count[1] / seeds;
        std::printf("%6d %5d %4d  %-20s %7.0f %10.0f %8.0f %6.1f (%5.1f %5.1f x%.2f) %18.1f %8.1f %6.1f %7.1f", c.people, c.level, c.day, gears()[c.gear].name,
                    static_cast<double>(event.wealth), static_cast<double>(event.gearEach), static_cast<double>(event.enemyCost),
                    static_cast<double>(event.difficulty * days), static_cast<double>(event.levelPart), static_cast<double>(event.colonyPart),
                    static_cast<double>(days), static_cast<double>(quest.difficulty * days), pirates, clans, 10.0 * pirates / c.people);
        if (c.people == 10 && c.day == 30 && c.gear == 2 && (pirates < 5.0 || pirates > 8.5)) {
            ok = false;
        }
        Outcome sum;
        int held = 0;
        for (int k = 0; k < fights; ++k) {
            const Outcome o = fight(firstSeed + 100 + static_cast<uint64_t>(k), c, defs);
            held += o.held ? 1 : 0;
            sum.attackers += o.attackers;
            sum.attackersLost += o.attackersLost;
            sum.peopleDown += o.peopleDown;
            sum.peopleDead += o.peopleDead;
        }
        if (fights > 0) {
            std::printf("  | %d/%d  %d of %d  %.1f/%.1f", held, fights, sum.attackersLost, sum.attackers, static_cast<double>(sum.peopleDown) / fights,
                        static_cast<double>(sum.peopleDead) / fights);
        }
        std::printf("\n");
        std::fflush(stdout);
    }
    // What the steps of effort come to for a player of level 5, with a colony of ten.
    Sim sim(field(firstSeed), defs);
    settle(sim, Colony{10, 5, 0, 2, 8000.0f});
    std::printf("quests at level 5, ten people, day 0:");
    for (int e = 1; e <= static_cast<int>(sim.quests().rules().efforts.size()); ++e) {
        std::printf("  %s %.0f points", sim.quests().rules().efforts[static_cast<size_t>(e) - 1].label.c_str(), static_cast<double>(sim.quests().questPointsFor(e)));
    }
    std::printf("\n");
    return ok ? 0 : 1;
}

}  // namespace difficultytable
