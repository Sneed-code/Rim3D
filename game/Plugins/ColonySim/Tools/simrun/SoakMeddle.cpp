// The meddling half of the soak player (SoakSystems.h): every few minutes one order out of the many a player can give,
// on a pawn, animal, item or building picked at random. Most are sensible, some are silly, all must leave the game sound.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "SoakSystems.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

namespace soaksystems {

namespace {

constexpr int kMeddleRestSeconds = 900;  // how long somebody drafted on a whim stays drafted

struct MeddleThings {
    std::vector<Entity> foes;       // hostile and about, or down
    std::vector<Entity> prisoners;
    std::vector<Entity> tame;
    std::vector<Entity> beds;
    std::vector<Entity> buildings;
    std::vector<Entity> items;
    std::vector<Entity> gear;       // weapons and clothes on the ground
    std::vector<Entity> drugs;
};

MeddleThings meddleLook(Sim& sim) {
    MeddleThings out;
    const entt::registry& reg = sim.things().registry();
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        (void)pos;
        const Def& def = sim.defs().get(thing.def);
        if (const Health* health = reg.try_get<Health>(e)) {
            const Animal* animal = reg.try_get<Animal>(e);
            if (health->dead) {
                continue;
            }
            if (reg.all_of<Prisoner>(e)) {
                out.prisoners.push_back(e);
            } else if (reg.all_of<Raider>(e)) {
                out.foes.push_back(e);
            } else if (animal != nullptr && !animal->wild) {
                out.tame.push_back(e);
            }
        } else if (reg.all_of<Bed>(e)) {
            out.beds.push_back(e);
        } else if (reg.all_of<StackCount>(e)) {
            out.items.push_back(e);
            if (def.has("verbs") || def.has("apparel")) {
                out.gear.push_back(e);
            }
            if (def.has("drug")) {
                out.drugs.push_back(e);
            }
        } else if (def.has("building")) {
            out.buildings.push_back(e);
        }
    }
    for (std::vector<Entity>* all : {&out.foes, &out.prisoners, &out.tame, &out.beds, &out.buildings, &out.items, &out.gear, &out.drugs}) {
        std::sort(all->begin(), all->end());
    }
    return out;
}

}  // namespace

void SoakSystems::meddle(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const int64_t now = sim.time().seconds;
    while (!standDown_.empty() && standDown_.begin()->first <= now) {
        for (const Entity pawn : standDown_.begin()->second) {
            if (reg.valid(pawn)) {
                ask("meddle undraft", DraftCommand{pawn, false});
            }
        }
        standDown_.erase(standDown_.begin());
    }
    const std::vector<Entity> people = colonists(sim);
    if (people.empty()) {
        return;
    }
    const auto below = [&](size_t n) { return static_cast<size_t>(rng_.below(static_cast<uint32_t>(n))); };
    const auto pick = [&](const std::vector<Entity>& from) { return from.empty() ? kNoEntity : from[below(from.size())]; };
    const auto name = [&](const char* kind) {
        const std::vector<DefId>& ids = sim.defs().idsOfKind(kind);
        return ids.empty() ? std::string() : sim.defs().get(ids[below(ids.size())]).defName();
    };
    const auto near = [&](const Entity e, int reach) {
        const CellPos c = cellOf(reg.get<Position>(e));
        const auto off = [&] { return static_cast<int>(rng_.below(static_cast<uint32_t>(2 * reach + 1))) - reach; };
        const int dx = off();
        return CellPos{c.x + dx, c.y + off(), c.level};
    };
    const bool coin = rng_.below(2) == 0;
    const Entity who = pick(people);
    const MeddleThings seen = meddleLook(sim);
    const size_t kind = below(43);
    switch (kind) {
        case 0: {
            ask("meddle draft", DraftCommand{who, true});
            standDown_[now + kMeddleRestSeconds].push_back(who);
            break;
        }
        case 1: ask("meddle hour", SetScheduleCommand{who, static_cast<int>(below(24)), static_cast<ScheduleKind>(below(3))}); break;
        case 2: ask("meddle drugs", SetDrugPolicyCommand{who, name("DrugPolicies")}); break;
        case 3: ask("meddle take drug", TakeDrugCommand{who, pick(seen.drugs)}); break;
        case 4: ask("meddle repair", RepairGearCommand{pick(seen.gear), coin}); break;
        case 5: ask("meddle equip", EquipCommand{who, pick(seen.gear), coin}); break;
        case 6: ask("meddle haul", OrderHaulCommand{who, pick(seen.items)}); break;
        case 7: ask("meddle forbid", ThingMarkCommand{pick(seen.items), ThingMark::Forbid, rng_.below(4) == 0}); break;
        case 8: ask("meddle arrest", ArrestCommand{rng_.below(6) == 0 ? who : pick(seen.foes), true}); break;
        case 9: {
            const char* modes[] = {"NoInteraction", "ReduceResistance", "AttemptRecruit", "AttemptRecruit", "Release", "Execute", "Enslave", "ReduceWill"};
            ask("meddle prisoner", SetPrisonerModeCommand{pick(seen.prisoners), modes[below(8)]});
            break;
        }
        case 10: ask("meddle prison bed", SetPrisonBedCommand{pick(seen.beds), coin}); break;
        case 11: {
            const char* tricks[] = {"Obedience", "Release", "Rescue", "Haul"};
            ask("meddle train", SetTrainingCommand{pick(seen.tame), tricks[below(4)], rng_.below(4) != 0});
            break;
        }
        case 12: ask("meddle sleep", SleepCommand{who, coin ? pick(seen.beds) : kNoEntity, rng_.below(3) == 0}); break;
        case 13: ask("meddle switch weapon", SwitchWeaponCommand{who, static_cast<WeaponSlot>(below(3))}); break;
        case 14: ask("meddle move building", MoveBuildingCommand{pick(seen.buildings), near(who, 12), static_cast<Rot4>(below(4)), false}); break;
        case 15:
            if (rng_.below(3) == 0) {
                ask("meddle deconstruct", DeconstructCommand{pick(seen.buildings)});
            }
            break;
        case 16: ask("meddle refuel", SetRefuelCommand{pick(seen.buildings), coin, rng_.below(2) == 0}); break;
        case 17: ask("meddle thermostat", SetThermostatCommand{pick(seen.buildings), static_cast<float>(below(60)) - 20.0f, coin}); break;
        case 18: {
            // One operation in the book, on a colonist, a prisoner or a tame animal, at the first part it may be done to.
            const Entity body = rng_.below(3) == 0 && !seen.prisoners.empty() ? pick(seen.prisoners) : rng_.below(4) == 0 && !seen.tame.empty() ? pick(seen.tame) : who;
            std::vector<std::string> book;
            for (const DefId id : sim.defs().idsOfKind("Recipes")) {
                if (sim.defs().get(id).has("surgery")) {
                    book.push_back(sim.defs().get(id).defName());
                }
            }
            if (!book.empty()) {
                ask("meddle operation", AddOperationCommand{body, book[below(book.size())], static_cast<int>(below(40))});
            }
            break;
        }
        case 19:
            // Seldom: twelve epidemics, storms and raids a day killed every colony within days, whatever the game did.
            if (rng_.below(24) == 0 && !calm_) {
                ask("meddle incident", FireIncidentCommand{name("Incidents"), static_cast<float>(100 + below(400))});
            }
            break;
        case 20:
            if (rng_.below(4) == 0) {
                ask("meddle break", StartMentalBreakCommand{who, name("MentalBreaks")});
            }
            break;
        case 21: ask("meddle carry", CarryPawnCommand{who, rng_.below(2) == 0 ? pick(seen.foes) : pick(people), coin}); break;
        case 22:
        case 23:
            if (calm_) {
                break;
            }
            ask("meddle quest offer", QuestCommand{"offer", 0, name("Quests")}); break;
        case 24:
        case 25:
        case 26: {
            for (const Quest& quest : sim.quests().state().quests) {
                if (quest.state == QuestState::Offered) {
                    const bool yes = rng_.below(5) != 0;
                    ask(yes ? "meddle quest accept" : "meddle quest decline", QuestCommand{yes ? "accept" : "decline", quest.id, std::string()});
                    break;
                }
            }
            break;
        }
        case 27: {
            AllyCommand ally;
            ally.action = rng_.below(4) == 0 ? "dismiss" : "ask";
            ally.faction = name("Factions");
            ally.pay = coin ? "goodwill" : "silver";
            ally.size = static_cast<int>(below(3));
            ask("meddle allies", std::move(ally));
            break;
        }
        case 28: ask("meddle goodwill", AdjustGoodwillCommand{name("Factions"), static_cast<float>(below(81)) - 30.0f}); break;
        case 29: {
            StartVisitCommand visit;
            visit.faction = name("Factions");
            visit.kind = coin ? "Visitors" : "TraderCaravan";
            ask("meddle visit", std::move(visit));
            break;
        }
        case 30:
            if (rng_.below(3) == 0 && !calm_) {
                ask("meddle disease", ContractDiseaseCommand{who, coin ? "Flu" : "Plague", -1.0f, -1});
            }
            break;
        case 31: ask("meddle attune", AttuneCommand{who, static_cast<int>(1 + below(3))}); break;
        case 32: ask("meddle strip", StripCommand{pick(seen.foes), true}); break;
        case 33: {
            std::vector<std::string> parts;
            for (const DefId id : sim.defs().idsOfKind("Things")) {
                if (sim.defs().get(id).has("upgrade.slot")) {
                    parts.push_back(sim.defs().get(id).defName());
                }
            }
            if (!parts.empty()) {
                const std::string part = parts[below(parts.size())];
                ask("supply upgrade", SpawnThingCommand{part, near(who, 3), 1});
                ask("meddle upgrade", FitUpgradeCommand{pick(seen.gear), part, rng_.below(5) != 0});
            }
            break;
        }
        case 34: ask("meddle stance", SetStanceCommand{who, static_cast<Stance>(below(3))}); break;
        case 35: {
            // Something of any sort off the back of a lorry: weapons, clothes, drugs, parts.
            const std::vector<DefId>& ids = sim.defs().idsOfKind("Things");
            for (int tries = 0; tries < 40; ++tries) {
                const Def& def = sim.defs().get(ids[below(ids.size())]);
                if (def.has("verbs") || def.has("apparel") || def.has("drug") || def.has("stackLimit")) {
                    ask("supply anything", SpawnThingCommand{def.defName(), near(who, 6), 1});
                    break;
                }
            }
            break;
        }
        case 36: ask("meddle interact", InteractCommand{who, pick(people), name("Interactions"), -1}); break;
        case 37: {
            // A riding animal to win over, and now and then one that comes by itself.
            static constexpr const char* kMounts[] = {"Horse", "Horse", "Dromedary", "Elephant"};
            const std::string mount = kMounts[below(4)];
            const CellPos at = near(who, 8);
            if (sim.map().walkable(at)) {  // never inside a machine
                ask("supply mount", SpawnThingCommand{mount, at, 1});
            }
            for (const auto [e, animal, thing] : reg.view<const Animal, const Thing>().each()) {
                if (animal.wild && sim.defs().get(thing.def).has("riding")) {
                    ask("meddle tame", MarkAnimalCommand{e, "Tame", true});
                }
            }
            if (rng_.below(12) == 0) {
                ask("self tame", FireIncidentCommand{"AnimalSelfTame", 0.0f});
            }
            break;
        }
        case 38: {
            const CellPos at = near(who, 6);
            AircraftCommand park;
            park.def = coin ? "Vehicle_Motorcycle" : "Vehicle_Buggy";
            park.x = static_cast<float>(at.x) + 0.5f;
            park.y = static_cast<float>(at.y) + 0.5f;
            park.yaw = static_cast<float>(below(7));
            if (sim.aircraft().all().size() < 12 && sim.map().walkable(at)) {
                ask("supply vehicle", park);
            }
            break;
        }
        case 39:
        case 40: {
            // Two get on something, drafted so that they walk to it, and ride or drive somewhere.
            std::vector<Entity> mounts;
            for (const Entity e : seen.tame) {
                if (sim.defs().get(reg.get<Thing>(e).def).has("riding")) {
                    mounts.push_back(e);
                }
            }
            const std::vector<Aircraft>& craft = sim.aircraft().all();
            for (const Entity rider : {who, pick(people)}) {
                RideCommand ride;
                ride.pawn = rider;
                if (!mounts.empty() && (coin || craft.empty())) {
                    ride.mount = pick(mounts);
                } else if (!craft.empty()) {
                    ride.craft = craft[below(craft.size())].id;
                } else {
                    break;
                }
                ask("meddle draft", DraftCommand{rider, true});
                ask(ride.craft != 0 ? "meddle drive" : "meddle ride", ride);
                standDown_[now + kMeddleRestSeconds].push_back(rider);
                riders_.push_back(rider);
            }
            break;
        }
        case 41: {
            for (const Entity rider : riders_) {
                if (!reg.valid(rider) || !reg.all_of<Position>(rider)) {  // gone, or off the map
                    continue;
                }
                if (rng_.below(3) == 0) {
                    ask("meddle get off", RideCommand{RideAction::Dismount, rider, kNoEntity, 0, 255, true});
                } else {
                    ask("meddle ride to", MoveOrderCommand{rider, near(rider, 60)});
                }
            }
            riders_.clear();
            if (rng_.below(6) == 0) {
                ask("meddle trips", RideCommand{RideAction::AutoTrips, kNoEntity, kNoEntity, 0, 255, rng_.below(3) != 0});
            }
            break;
        }
        default: ask("meddle comms", CommsCommand{"RequestCaravan", name("Factions"), std::string(), who}); break;
    }
}

}  // namespace soaksystems
