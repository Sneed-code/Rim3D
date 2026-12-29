// The developer menu's "Fights and targets" (docs/design/dev-events.md): two sides that fight each other and nobody else, and
// people who only stand there to be shot at. They took the place of the gun range and the battle on the title.
#include "BattleDeal.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kDevSideUsual = 15;
constexpr int kDevSideMost = 100;
constexpr int kDevTargetsUsual = 8;
constexpr int kDevTargetsMost = 40;
constexpr int kDevTargetGap = 3;      // metres between two targets
constexpr int kDevTargetAway = 15;    // metres from the player to the row
constexpr int kDevFightAway = 45;     // to the middle of the fight
constexpr int kDevSideReach = 18;     // how far a side may spread from its middle

struct DevDirection {
    int x;
    int y;
};
constexpr DevDirection kDevDirections[] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};

bool devStandable(const Map& map, CellPos c) {
    return map.inBounds(c) && map.walkable(c) && map.obstacleDm(c) == 0 && map.buildingAt(c) == kNoEntity;
}

// The free cells nearest `middle`, every other one, all joined by land to `from`.
std::vector<CellPos> devPlaces(Map& map, CellPos middle, CellPos from, size_t many) {
    std::vector<CellPos> cells;
    for (int y = middle.y - kDevSideReach; y <= middle.y + kDevSideReach; ++y) {
        for (int x = middle.x - kDevSideReach; x <= middle.x + kDevSideReach; ++x) {
            const CellPos c{x, y, 0};
            if (((x + y) & 1) == 0 && devStandable(map, c)) {
                cells.push_back(c);
            }
        }
    }
    const auto away = [middle](CellPos c) { return (c.x - middle.x) * (c.x - middle.x) + (c.y - middle.y) * (c.y - middle.y); };
    std::sort(cells.begin(), cells.end(), [&](CellPos a, CellPos b) {
        return away(a) != away(b) ? away(a) < away(b) : a.y != b.y ? a.y < b.y : a.x < b.x;
    });
    std::vector<CellPos> out;
    for (const CellPos c : cells) {
        if (out.size() >= many) {
            break;
        }
        const CellPos start = from.x >= 0 ? from : out.empty() ? c : out.front();
        if (start == c || map.regions().canReach(start, c)) {
            out.push_back(c);
        }
    }
    return out;
}

// Where the player is: whoever is controlled, else the main pawn, else the middle of the map.
CellPos devPlayerCell(const Things& things, const Map& map, Entity controlled) {
    const entt::registry& reg = things.registry();
    Entity who = controlled;
    for (const auto [e, person] : reg.view<const Colonist>().each()) {
        if (who == kNoEntity && person.protagonist && things.spawned(e)) {
            who = e;
        }
    }
    CellPos at = who != kNoEntity && things.spawned(who) ? cellOf(reg.get<Position>(who)) : CellPos{map.width() / 2, map.height() / 2, 0};
    at.level = 0;
    return at;
}

}  // namespace

void Sim::addDevFights(std::vector<DevEventInfo>& out) const {
    const Def* rules = defs_->find("Rules", "BattlefieldRules");
    if (rules == nullptr) {
        return;
    }
    DevEventInfo sides;
    sides.key = kDevFightSides;
    sides.label = "two sides that fight each other";
    sides.group = "Fights and targets";
    sides.note = "They fight each other and leave you and the colony alone, but a stray shot still hurts. The winners walk off the map.";
    sides.points = static_cast<float>(kDevSideUsual);
    sides.each = "on each side";
    sides.most = kDevSideMost;
    sides.threat = true;
    sides.spot = true;
    sides.factionAsk = "One side";
    sides.wayAsk = "The other side";
    sides.anyFaction = "Every race, any gear";
    sides.anyWay = "Every race, any gear";
    sides.anyPlace = "45 m from you";
    for (const DefId id : defs_->idsOfKind("Factions")) {
        const Def& faction = defs_->get(id);
        if (faction.flag("canRaid") && faction.count("pawnKinds") > 0) {
            DevEventFaction side;
            side.faction = faction.defName();
            side.label = faction.label();
            side.hostile = true;  // to the other side: nobody here asks what they think of the colony
            sides.factions.push_back(side);
            sides.ways.emplace_back(side.faction, side.label);
        }
    }
    out.push_back(std::move(sides));

    DevEventInfo targets;
    targets.key = kDevFightTargets;
    targets.label = "still targets";
    targets.group = "Fights and targets";
    targets.note = "Unarmed people who stand in a row and do nothing, whatever you do to them.";
    targets.points = static_cast<float>(kDevTargetsUsual);
    targets.each = "targets";
    targets.most = kDevTargetsMost;
    targets.spot = true;
    targets.wayAsk = "What they wear";
    targets.anyWay = "A bit of everything";
    targets.anyPlace = "15 m from you";
    targets.ways = {{"Bare", "Nothing"}, {"Clothes", "Clothes"}, {"Armour", "Armour"}, {"Machines", "Machines of the Remnant"}};
    out.push_back(std::move(targets));
}

bool Sim::makeDevSides(const DevEventCommand& command, std::string& error) {
    if (dev_.peace) {
        error = "nobody turns hostile (Developer options), so no fight";
        return false;
    }
    const Def* rules = defs_->find("Rules", "BattlefieldRules");
    if (rules == nullptr) {
        error = "no Rules def 'BattlefieldRules'";
        return false;
    }
    const std::string asked[2] = {command.wish.faction, command.wish.way};
    std::string factions[2] = {asked[0], asked[1]};
    for (int s = 0; s < 2; ++s) {  // not chosen: the battle's own two, whichever the other side isn't
        for (int k = 0; k < 2 && factions[s].empty(); ++k) {
            const std::string usual = rules->text(("sides." + std::to_string((s + k) % 2) + ".faction").c_str());
            if (usual != factions[1 - s]) {
                factions[s] = usual;
            }
        }
        const Def* faction = defs_->find("Factions", factions[s]);
        if (faction == nullptr || faction->count("pawnKinds") == 0) {
            error = "'" + factions[s] + "' has nobody to fight with";
            return false;
        }
    }
    if (factions[0] == factions[1]) {
        error = "pick two different sides: one people doesn't fight itself";
        return false;
    }
    const int count = command.points >= 1.0f ? std::min(static_cast<int>(std::lround(std::min(command.points, 1000.0f))), kDevSideMost) : kDevSideUsual;
    const size_t many = static_cast<size_t>(count);

    // Two places that people can walk between, face to face; in a tight spot nearer to each other.
    const CellPos player = devPlayerCell(*things_, map_, controlledPawn());
    std::vector<CellPos> places[2];
    CellPos middles[2];
    bool found = false;
    for (int way = 0; way < 4 && !found; ++way) {
        const DevDirection out = kDevDirections[way];
        const CellPos middle = command.wish.hasCell ? command.wish.cell : CellPos{player.x + out.x * kDevFightAway, player.y + out.y * kDevFightAway, 0};
        for (const int apart : {40, 30, 20}) {
            for (const DevDirection line : {DevDirection{out.y, out.x}, DevDirection{out.x, out.y}}) {
                middles[0] = CellPos{middle.x - line.x * apart / 2, middle.y - line.y * apart / 2, 0};
                middles[1] = CellPos{middle.x + line.x * apart / 2, middle.y + line.y * apart / 2, 0};
                if (!map_.inBounds(middles[0]) || !map_.inBounds(middles[1])) {
                    continue;
                }
                places[0] = devPlaces(map_, middles[0], CellPos{-1, -1, 0}, many);
                places[1] = places[0].empty() ? std::vector<CellPos>{} : devPlaces(map_, middles[1], places[0].front(), many);
                // Each on its own half, or they would stand among each other.
                const auto wrongHalf = [&](CellPos c, int mine) {
                    const int a = (c.x - middles[mine].x) * (c.x - middles[mine].x) + (c.y - middles[mine].y) * (c.y - middles[mine].y);
                    const int b = (c.x - middles[1 - mine].x) * (c.x - middles[1 - mine].x) + (c.y - middles[1 - mine].y) * (c.y - middles[1 - mine].y);
                    return a >= b;
                };
                found = places[0].size() == many && places[1].size() == many &&
                        std::none_of(places[0].begin(), places[0].end(), [&](CellPos c) { return wrongHalf(c, 0); }) &&
                        std::none_of(places[1].begin(), places[1].end(), [&](CellPos c) { return wrongHalf(c, 1); });
                if (found) {
                    break;
                }
            }
            if (found) {
                break;
            }
        }
    }
    if (!found) {
        error = "there is no open ground there for " + std::to_string(count) + " on each side";
        return false;
    }

    // A side somebody chose is its own people; one nobody chose is a mix of every race, as in the battle.
    const double more = static_cast<double>(count) / std::max(1.0, static_cast<double>(rules->integer("sides.0.count", 30)));
    uint32_t squads[2] = {0, 0};
    for (int s = 0; s < 2; ++s) {
        BattleDealt dealt;
        if (!battleDeal(*defs_, *rules, count, more, asked[s].empty() ? battlePeoples(*rules) : std::vector<std::string>{}, rng_, dealt, error)) {
            break;
        }
        squads[s] = raids_->startSkirmish(factions[s], dealt.fighters, places[s], middles[1 - s], error);
        if (squads[s] == 0) {
            break;
        }
    }
    if (squads[1] == 0) {
        if (squads[0] != 0) {
            devRemoveSquads({squads[0]});
        }
        return false;
    }
    return true;
}

bool Sim::makeDevTargets(const DevEventCommand& command, std::string& error) {
    const Def* rules = defs_->find("Rules", "BattlefieldRules");
    if (rules == nullptr) {
        error = "no Rules def 'BattlefieldRules'";
        return false;
    }
    const std::string& way = command.wish.way;
    if (!way.empty() && way != "Bare" && way != "Clothes" && way != "Armour" && way != "Machines") {
        error = "no such targets: '" + way + "'";
        return false;
    }
    const int count = command.points >= 1.0f ? std::min(static_cast<int>(std::lround(std::min(command.points, 1000.0f))), kDevTargetsMost) : kDevTargetsUsual;
    // Rows of ten, facing the player: ahead of them in the first direction with room for all.
    const CellPos player = devPlayerCell(*things_, map_, controlledPawn());
    std::vector<CellPos> cells;
    for (int d = 0; d < 4 && static_cast<int>(cells.size()) < count; ++d) {
        const DevDirection out = kDevDirections[d];
        const CellPos middle = command.wish.hasCell ? command.wish.cell : CellPos{player.x + out.x * kDevTargetAway, player.y + out.y * kDevTargetAway, 0};
        std::vector<CellPos> row;
        for (int back = 0; back < 12 && static_cast<int>(row.size()) < count; ++back) {
            for (int i = 0; i < 10 && static_cast<int>(row.size()) < count; ++i) {
                const int aside = ((i + 1) / 2) * (i % 2 == 0 ? 1 : -1) * kDevTargetGap;  // from the middle out
                const CellPos c{middle.x + out.y * aside + out.x * back * kDevTargetGap, middle.y + out.x * aside + out.y * back * kDevTargetGap, 0};
                if (devStandable(map_, c) && c != player) {
                    row.push_back(c);
                }
            }
        }
        if (row.size() > cells.size()) {
            cells = std::move(row);
        }
    }
    if (cells.empty()) {
        error = "there is no open ground there for targets";
        return false;
    }
    std::vector<RaidSystem::SkirmishFighter> clothes;
    std::vector<RaidSystem::SkirmishFighter> armour;
    for (size_t g = 0; g < rules->count("gearSets"); ++g) {
        bool heavy = false;
        RaidSystem::SkirmishFighter look = battleGearSet(*rules, g, heavy);
        (heavy ? armour : clothes).push_back(std::move(look));
    }
    const std::string faction = rules->text("sides.0.faction");
    std::vector<DefId> machines;
    for (const char* name : {"Mech_Militor", "Mech_Lancer", "Mech_Scyther", "Mech_Centipede"}) {
        if (const DefId id = defs_->idOf("Things", name); id.valid()) {
            machines.push_back(id);
        }
    }
    int made = 0;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (way == "Machines") {
            const Entity machine = machines.empty() ? kNoEntity : things_->spawn(machines[i % machines.size()], cells[i]);
            if (machine != kNoEntity) {
                things_->registry().emplace_or_replace<Faction>(machine, Faction{raids_->factionId("Remnant")});
                fighters_->enlist(machine, "standing");
                ++made;
            }
            continue;
        }
        const std::string& kind = !way.empty() ? way : i % 3 == 0 ? std::string("Clothes") : i % 3 == 1 ? std::string("Armour") : std::string("Bare");
        const std::vector<RaidSystem::SkirmishFighter>& looks = kind == "Armour" ? armour : clothes;
        const RaidSystem::SkirmishFighter look = kind == "Bare" || looks.empty() ? RaidSystem::SkirmishFighter{} : looks[(i / 3) % looks.size()];
        const Entity person = raids_->makeTarget(faction, look, cells[i]);
        if (person != kNoEntity) {
            fighters_->enlist(person, "standing");
            ++made;
        }
    }
    if (made == 0) {
        error = "the targets couldn't be made";
        return false;
    }
    return true;
}

void Sim::markDevPeople() {
    entt::registry& reg = things_->registry();
    std::vector<uint32_t> still;
    std::vector<uint32_t> apart;
    for (const DevEventRecord& r : devEvents_.records) {
        if (r.key == kDevFightTargets) {
            still.push_back(r.id);
        } else if (r.key == kDevFightSides) {
            apart.push_back(r.id);
        }
    }
    if (still.empty() && apart.empty() && reg.view<const DevStill>().empty() && reg.view<const DevApart>().empty()) {
        return;
    }
    const auto of = [&](Entity e, const std::vector<uint32_t>& events) {
        const DevSpawned* spawned = reg.try_get<DevSpawned>(e);
        return spawned != nullptr && std::find(events.begin(), events.end(), spawned->event) != events.end() && reg.all_of<Mover>(e) &&
               fighters_->factionOf(e) != kPlayerFaction && !reg.all_of<Prisoner>(e);
    };
    std::vector<Entity> pawns;
    for (const Entity e : reg.view<const Mover>()) {
        if (reg.any_of<DevSpawned, DevStill, DevApart>(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        const bool stands = of(e, still);
        const bool fights = of(e, apart);
        if (stands != reg.all_of<DevStill>(e)) {
            stands ? static_cast<void>(reg.emplace<DevStill>(e)) : static_cast<void>(reg.remove<DevStill>(e));
        }
        if (fights != reg.all_of<DevApart>(e)) {
            fights ? static_cast<void>(reg.emplace<DevApart>(e)) : static_cast<void>(reg.remove<DevApart>(e));
        }
    }
}

}  // namespace colony
