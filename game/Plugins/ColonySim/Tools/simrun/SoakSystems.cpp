#include "SoakSystems.h"
#include "SoakWatch.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Binders.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/SpecialWork.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <utility>

namespace soaksystems {

using namespace colony;

namespace {

constexpr int kReach = 60;            // how far from the landing the buildings may stand, in cells
constexpr int kStoreSide = 10;        // the stockpile for the supplies
constexpr int64_t kSetUpHour = 6;     // the buildings come on the first day at this hour

bool openGround(const Sim& sim, CellPos c) {
    if (!sim.map().inBounds(c) || !sim.map().groundWalkable(c) || sim.map().buildingAt(c) != kNoEntity) {
        return false;
    }
    const Terrain t = sim.map().terrain(c);
    return t != Terrain::ShallowWater && t != Terrain::Marsh && t != Terrain::Mud;
}

}  // namespace

SoakSystems::SoakSystems(uint64_t seed, CellPos landing, int people, int raidEvery, std::function<uint64_t(Command)> order)
    : rng_(seed ^ 0x736F616BULL, 77), landing_(landing), people_(people), raidEvery_(raidEvery), order_(std::move(order)), calm_(std::getenv("SOAK_CALM") != nullptr) {}

void SoakSystems::ask(const std::string& what, Command command) {
    ++asked_[what];
    if (const std::string text = commandToText(command); text.find("Incident\"") != std::string::npos || text.find("Raid\"") != std::string::npos ||
                                                         text.find("DevEvent") != std::string::npos || text.find("\"Quest\"") != std::string::npos) {
        ++soakwatch::gAskedEvents;  // the test player's own event: no overlap of the game's making
    }
    if (static const bool said = std::getenv("SOAK_ASK") != nullptr; said) {
        std::fprintf(stderr, "ASK %s: %s\n", what.c_str(), commandToText(command).c_str());
    }
    open_[order_(std::move(command))] = what;
}

std::vector<Entity> SoakSystems::colonists(Sim& sim) const {
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> out;
    for (const auto [pawn, health, pos] : reg.view<const Health, const Position>().each()) {
        (void)pos;
        if (!health.dead && !health.downed && reg.all_of<Colonist>(pawn) && !reg.any_of<Visitor, Prisoner, Raider>(pawn) &&
            sim.fighters().factionOf(pawn) == kPlayerFaction) {
            out.push_back(pawn);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Puts a building (or a stockpile, with an empty def) of w x h cells on the nearest free ground with a cell to spare all round.
bool SoakSystems::put(Sim& sim, const std::string& def, int w, int h, int count) {
    for (int r = 8; r <= kReach; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; dx += std::abs(dy) == r ? 1 : 2 * r) {
                const CellRect with{landing_.x + dx - 1, landing_.y + dy - 1, w + 2, h + 2, 0};
                bool ok = true;
                for (int y = with.minY; y < with.minY + with.sizeY && ok; ++y) {
                    for (int x = with.minX; x < with.minX + with.sizeX && ok; ++x) {
                        const CellPos c{x, y, 0};
                        ok = openGround(sim, c) && sim.zones().stockpileAt(c) == nullptr &&
                             std::none_of(taken_.begin(), taken_.end(), [&](const CellRect& t) { return t.contains(c); });
                    }
                }
                if (!ok) {
                    continue;
                }
                taken_.push_back(with);
                const CellPos at{with.minX + 1, with.minY + 1, 0};
                if (def.empty()) {
                    ask("stockpile", CreateStockpileCommand{CellRect{at.x, at.y, w, h, 0}});
                } else {
                    ask("place " + def, SpawnThingCommand{def, at, count});
                }
                return true;
            }
        }
    }
    ++notPlaced_;
    return false;
}

void SoakSystems::setUp(Sim& sim) {
    const DefDatabase& defs = sim.defs();
    for (const DefId id : defs.idsOfKind("Research")) {
        ask("research", UnlockResearchCommand{defs.get(id).defName()});
    }
    put(sim, "", kStoreSide, kStoreSide);
    // Every building with an effect of its own, each with a power cell and a conduit beside it when it draws power.
    std::vector<const Def*> wanted;
    for (const DefId id : defs.idsOfKind("Things")) {
        if (defs.get(id).has("facility.kind")) {
            wanted.push_back(&defs.get(id));
        }
    }
    std::sort(wanted.begin(), wanted.end(), [](const Def* a, const Def* b) { return a->defName() < b->defName(); });
    for (const Def* def : wanted) {
        const int times = def->defName() == "Grave" ? 6 : def->defName() == "BandNode" || def->defName() == "MechRecharger" ? 3 : 1;
        const int w = static_cast<int>(def->numberAt("size", 0, 1.0));
        const int h = static_cast<int>(def->numberAt("size", 1, 1.0));
        for (int i = 0; i < times; ++i) {
            // One more column: the conduit and the cell stand in it, the cell above the conduit.
            const bool powered = def->has("power");
            if (put(sim, def->defName(), powered ? w + 1 : w, powered ? std::max(h, 3) : h) && powered) {
                const CellRect& at = taken_.back();
                ask("place conduit", SpawnThingCommand{"PowerConduit", CellPos{at.minX + 1 + w, at.minY + 1, 0}});
                ask("place power", SpawnThingCommand{"VanometricPowerCell", CellPos{at.minX + 1 + w, at.minY + 2, 0}});
            }
        }
    }
    supplies(sim);
}

void SoakSystems::supplies(Sim& sim) {
    // What the buildings and the crowd use up; stacks land on the nearest free cells round the landing.
    struct Lot {
        const char* def;
        int count;
        int keep;  // no more while this many are on the map
    };
    const int mouths = people_;
    const Lot lots[] = {{"Steel", 75, 1500}, {"Steel", 75, 1500}, {"Steel", 75, 1500}, {"Plasteel", 75, 300}, {"ComponentIndustrial", 50, 150},
                        {"ComponentSpacer", 10, 20}, {"Chemfuel", 150, 450}, {"WoodLog", 75, 450}, {"Neutroamine", 50, 100}, {"SubcoreBasic", 4, 8},
                        {"SubcoreStandard", 3, 6}, {"SubcoreHigh", 2, 4}, {"BinderLink", 1, 1}, {"ResonantSeed", 1, 2}, {"BroodIchor", 40, 80},
                        {"InsectJelly", 40, 80}, {"SmokeleafLeaves", 75, 150}, {"MedicineIndustrial", 25, 75}, {"JuggernautSerum", 1, 2},
                        {"MetalbloodSerum", 1, 2}, {"MindNumbSerum", 1, 2}, {"Primer_Jump", 1, 1}, {"Primer_Frenzy", 1, 1}};
    std::map<std::string, int> have;
    for (const auto [item, thing, stack] : sim.things().registry().view<const Thing, const StackCount>().each()) {
        (void)item;
        have[sim.defs().get(thing.def).defName()] += stack.count;
    }
    const auto drop = [&](const std::string& def, int count) {
        for (int tries = 0; tries < 60; ++tries) {
            const CellPos c{landing_.x + static_cast<int>(rng_.below(41)) - 20, landing_.y + static_cast<int>(rng_.below(41)) - 20, 0};
            if (openGround(sim, c) && sim.things().itemsAt(c).empty() && sim.regions().canReach(landing_, c)) {
                ask("supply " + def, SpawnThingCommand{def, c, count});
                return;
            }
        }
    };
    for (const Lot& lot : lots) {
        if (have[lot.def] < lot.keep && sim.defs().find("Things", lot.def) != nullptr) {
            drop(lot.def, lot.count);
            have[lot.def] += lot.count;
        }
    }
    for (int meals = have["MealSurvivalPack"]; meals < mouths * 6; meals += 10) {
        drop("MealSurvivalPack", 10);
    }
}

// One button on one building, one body or one machine.
void SoakSystems::pressPanel(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> all;
    for (const auto [e, facility] : reg.view<const Facility>().each()) {
        (void)facility;
        all.push_back(e);
    }
    for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
        (void)pos;
        if (health.dead && sim.facilities().isBody(e)) {
            all.push_back(e);
        }
    }
    if (all.empty()) {
        return;
    }
    std::sort(all.begin(), all.end());
    const Entity at = all[rng_.below(static_cast<uint32_t>(all.size()))];
    std::vector<FacilityAction> can = sim.facilities().actions(at);
    can.erase(std::remove_if(can.begin(), can.end(), [](const FacilityAction& a) { return !a.blocked.empty(); }), can.end());
    if (can.empty()) {
        return;
    }
    const FacilityAction& action = can[rng_.below(static_cast<uint32_t>(can.size()))];
    Entity who = kNoEntity;
    if (action.needsPawn) {
        const std::vector<Entity> who_ = sim.facilities().candidates(at);
        if (who_.empty()) {
            return;
        }
        who = who_[rng_.below(static_cast<uint32_t>(who_.size()))];
    }
    const std::string name = sim.defs().get(reg.get<Thing>(at).def).defName();
    ask("press " + name + " " + action.id, FacilityCommand{at, action.id, who});
}

void SoakSystems::specialOrder(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const std::vector<Entity> people = colonists(sim);
    if (people.empty()) {
        return;
    }
    const Entity who = people[rng_.below(static_cast<uint32_t>(people.size()))];
    std::vector<std::pair<std::string, Entity>> can;
    for (const auto [item, thing, pos] : reg.view<const Thing, const Position>().each()) {
        (void)pos;
        if (SpecialWork::usable(sim.defs().get(thing.def))) {
            can.emplace_back("use", item);
        }
    }
    std::string why;
    std::vector<Entity> binders;
    for (const Entity p : people) {
        if (sim.binders().isBinder(p)) {
            binders.push_back(p);
        }
    }
    const Entity binder = binders.empty() ? kNoEntity : binders[rng_.below(static_cast<uint32_t>(binders.size()))];
    for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
        (void)pos;
        if (binder != kNoEntity && health.dead && sim.binders().canRaise(binder, e, why)) {
            can.emplace_back("raise", e);
        }
    }
    for (const Entity m : sim.facilities().machines()) {
        for (const char* what : {"machine:guard", "machine:follow", "machine:recharge", "machine:all", "machine:all", "machine:all", "mend"}) {
            can.emplace_back(what, m);
        }
    }
    can.emplace_back("meditate", kNoEntity);
    can.emplace_back("machines:guard", kNoEntity);
    can.emplace_back("machines:follow", kNoEntity);
    std::sort(can.begin(), can.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second < b.second : a.first < b.first; });
    const auto& [what, target] = can[rng_.below(static_cast<uint32_t>(can.size()))];
    const Entity by = what == "raise" || what == "mend" ? binder : what.rfind("machine", 0) == 0 ? kNoEntity : who;
    ask("order " + what, SpecialOrderCommand{by, what, target});
}

void SoakSystems::castPower(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    for (const Entity pawn : colonists(sim)) {
        const Attunement* a = sim.resonance().attunement(pawn);
        if (a == nullptr || rng_.below(3) != 0) {
            continue;
        }
        std::vector<const PowerDef*> known;
        for (const PowerDef& p : sim.resonance().powers()) {
            if (sim.resonance().knows(pawn, sim.defs().idOf("Powers", p.defName))) {
                known.push_back(&p);
            }
        }
        if (known.empty()) {
            continue;
        }
        const PowerDef& p = *known[rng_.below(static_cast<uint32_t>(known.size()))];
        // An enemy near if there is one, else anybody (numb and jump are for friends; the rest is the player being cruel).
        const Position& at = reg.get<Position>(pawn);
        std::vector<Entity> near;
        std::vector<Entity> foes;
        for (const auto [other, health, pos] : reg.view<const Health, const Position>().each()) {
            if (other != pawn && !health.dead && pos.level == at.level && std::abs(pos.x - at.x) < 20.0f && std::abs(pos.y - at.y) < 20.0f) {
                near.push_back(other);
                if (reg.all_of<Raider>(other)) {
                    foes.push_back(other);
                }
            }
        }
        std::vector<Entity>& from = foes.empty() ? near : foes;
        if (from.empty() || (foes.empty() && p.kind == PowerDef::Kind::Frenzy)) {
            continue;
        }
        std::sort(from.begin(), from.end());
        CastPowerCommand cast;
        cast.pawn = pawn;
        cast.power = p.defName;
        cast.target = from[rng_.below(static_cast<uint32_t>(from.size()))];
        const Position& to = reg.get<Position>(cast.target);
        cast.cell = CellPos{static_cast<int>(to.x) + static_cast<int>(rng_.below(9)) - 4, static_cast<int>(to.y) + static_cast<int>(rng_.below(9)) - 4, to.level};
        ask("cast " + p.defName, std::move(cast));
        return;
    }
}

// Half the colony is called up as one army when a big raid is here, and let go when it is over.
void SoakSystems::army(Sim& sim) {
    const entt::registry& reg = sim.things().registry();
    const int64_t now = sim.time().seconds;
    int raiders = 0;
    CellPos where = landing_;
    for (const Squad& s : sim.raids().state().squads) {
        for (const Entity m : s.members) {
            if (reg.valid(m) && reg.all_of<Position, Health>(m) && !sim.health().incapacitated(m)) {
                ++raiders;
                where = cellOf(reg.get<Position>(m));
            }
        }
    }
    if (!armyOut_ && raiders >= 4) {
        const std::vector<Entity> people = colonists(sim);
        called_.clear();
        for (size_t i = 0; i < people.size(); i += 2) {
            if (!sim.mentalBreaks().active(people[i])) {
                called_.push_back(people[i]);
            }
        }
        if (called_.empty()) {
            return;
        }
        armyOut_ = true;
        armySince_ = now;
        for (const Entity p : called_) {
            ask("draft", DraftCommand{p, true});
        }
    } else if (armyOut_ && raiders == 0) {
        armyOut_ = false;
        ask("army stop", CommanderCommand{CommanderAction::Stop, called_, CellPos{}, std::string(), 0});
        SquadCommand done;
        done.action = SquadAction::Disband;
        done.pawns = called_;
        ask("squad disband", std::move(done));
        for (const Entity p : called_) {
            ask("undraft", DraftCommand{p, false});
        }
    } else if (armyOut_ && now >= armySince_ + 60 && (now - armySince_) % 900 == 60) {
        std::vector<Entity> up;
        for (const Entity p : called_) {
            if (reg.valid(p) && reg.all_of<Position>(p) && !sim.health().incapacitated(p)) {
                up.push_back(p);
            }
        }
        if (up.empty()) {
            return;
        }
        const uint32_t pick = rng_.below(5);
        if (pick == 0) {
            ask("army defend", CommanderCommand{CommanderAction::Defend, up, landing_, std::string(), 0});
        } else if (pick == 1) {
            ask("army attack", CommanderCommand{CommanderAction::Attack, up, where, std::string(), 0});
        } else if (pick == 2) {
            ask("army stop", CommanderCommand{CommanderAction::Stop, up, CellPos{}, std::string(), 0});
        } else {
            SquadCommand s;
            s.pawns = up;
            s.goal = static_cast<uint8_t>(1 + rng_.below(3));
            s.cell = s.goal == static_cast<uint8_t>(SquadGoal::Hold) ? landing_ : where;
            s.formation = static_cast<uint8_t>(rng_.below(5));
            ask("squad order", std::move(s));
        }
    }
}

void SoakSystems::play(Sim& sim) {
    const int64_t now = sim.time().seconds;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            const auto it = open_.find(e.command);
            if (it != open_.end()) {
                ++refused_[it->second + ": " + e.message];
            }
        } else if (e.type == EventType::ArmyOrder) {
            ++events_["army: " + e.message];
        } else if (e.type == EventType::FacilityNote) {
            ++events_["building: " + (sim.things().exists(e.thing) ? sim.defs().get(sim.things().registry().get<Thing>(e.thing).def).defName() : std::string("gone"))];
        }
    }
    if (now % 60 == 0) {
        open_.clear();
    }
    if (now < kSetUpHour * kSecondsPerHour) {
        return;
    }
    if (now == kSetUpHour * kSecondsPerHour) {
        setUp(sim);
        buildSky(sim);
        if (std::getenv("SOAK_SAFE") != nullptr) {  // the main character can't be hurt, so it lives to see the late game
            ask("safe", GodModeCommand{GodModeAction::SafeOn, kNoEntity, kNoEntity, std::string()});
        }
        return;
    }
    const int64_t hourPart = now % kSecondsPerHour;
    if (hourPart == 30 && now / kSecondsPerHour % 6 == 0) {
        supplies(sim);
    }
    if (hourPart == 90 && now / kSecondsPerHour % 2 == 0) {
        // The crowd comes in groups of ten at first, then one at a time in place of the dead.
        const int short_ = people_ - static_cast<int>(colonists(sim).size());
        const int come = sim.time().day() < 3 ? std::min(short_, 10) : now / kSecondsPerHour % 24 == 12 ? std::min(short_, 1) : 0;
        for (int i = 0; i < come; ++i) {
            ask("newcomer", FireIncidentCommand{"WandererJoin", 0.0f});  // a whole person, who walks in from the edge
            for (int tries = 0; tries < 60; ++tries) {
                const CellPos c{landing_.x + static_cast<int>(rng_.below(25)) - 12, landing_.y + static_cast<int>(rng_.below(25)) - 12, 0};
                if (openGround(sim, c) && sim.regions().canReach(landing_, c)) {
                    ask("bedroll", SpawnThingCommand{"Bedroll", c});
                    break;
                }
            }
        }
    }
    if (hourPart == 600 || hourPart == 1800) {
        pressPanel(sim);
    }
    if (hourPart == 1200) {
        specialOrder(sim);
    }
    if (now % 180 == 45) {
        meddle(sim);
    }
    if (now % 180 == 135) {
        meddleSky(sim);
    }
    drive(sim);
    if (now % 600 == 300) {
        castPower(sim);
    }
    // Bills for the workshop's own things, once a day.
    if (now % kSecondsPerDay == 9 * kSecondsPerHour) {
        const entt::registry& reg = sim.things().registry();
        std::vector<Entity> benches;
        for (const auto [e, thing, bills] : reg.view<const Thing, const BillList>().each()) {
            const std::string& name = sim.defs().get(thing.def).defName();
            if (bills.bills.size() < 3 && (name == "SubcoreEncoder" || name == "SerumCentrifuge" || name == "MechGestator")) {
                benches.push_back(e);
            }
        }
        std::sort(benches.begin(), benches.end());
        for (const Entity bench : benches) {
            const std::string& name = sim.defs().get(reg.get<Thing>(bench).def).defName();
            std::vector<std::string> fit;
            for (const DefId id : sim.defs().idsOfKind("Recipes")) {
                const Def& recipe = sim.defs().get(id);
                for (size_t i = 0; i < recipe.count("recipeUsers"); ++i) {
                    if (recipe.textAt("recipeUsers", i) == name) {
                        fit.push_back(recipe.defName());
                    }
                }
            }
            if (!fit.empty()) {
                ask("bill at " + name, AddBillCommand{bench, fit[rng_.below(static_cast<uint32_t>(fit.size()))], BillMode::Count, 1});
            }
        }
    }
    if (raidEvery_ > 0 && !calm_ && now % (raidEvery_ * kSecondsPerDay) == 10 * kSecondsPerHour && now > kSecondsPerDay) {
        const float points = 60.0f * static_cast<float>(std::max<size_t>(colonists(sim).size(), 5)) * (0.5f + rng_.unit());
        const char* sides[] = {"Pirate", "ClanSavage", "ClanFierce"};
        ask("raid", StartRaidCommand{sides[rng_.below(3)], points, -1});
    }
    if (now % 60 == 30) {
        army(sim);
    }
}

void SoakSystems::report() const {
    const auto print = [](const char* what, const std::map<std::string, int>& all) {
        for (const auto& [name, n] : all) {
            std::string text = name;
            std::replace(text.begin(), text.end(), '"', '\'');
            std::printf("{\"%s\":{\"what\":\"%s\",\"count\":%d}}\n", what, text.c_str(), n);
        }
    };
    print("soakAsked", asked_);
    print("soakRefused", refused_);
    print("soakNote", events_);
    std::printf("{\"soakNotPlaced\":%d}\n", notPlaced_);
}

}  // namespace soaksystems
