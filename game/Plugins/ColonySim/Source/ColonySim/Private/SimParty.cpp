// The player's party over all maps (docs/design/party.md): who leads and where he went, the commands, how they come along from
// map to map (on foot over a line, through a door, fast travel), and the one list of them all (Sim::party).
#include "ColonySim/Sim.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Outland.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kPartyEdgeM = 3.0f;       // this near the place they go over at they set out over the line
constexpr float kPartyStepOut = 1.6f;     // metres past the line they walk to, on top of JoinedWorldRules::crossM
constexpr int kPartyOutEvery = 15;        // steps between two looks at those out past the edge
constexpr float kPartyGlideM = 4.0f;      // metres a real second a rider goes over the line at, at least

// The player's own, on this map: whoever is in hand, else the main character.
Entity partyLeadOf(const Things& things, bool held) {
    const entt::registry& reg = things.registry();
    Entity best = kNoEntity;
    for (const auto [e, c] : reg.view<const Colonist>().each()) {
        if ((held ? reg.all_of<PlayerControl>(e) : c.protagonist) && things.spawned(e) && (best == kNoEntity || e < best)) {
            const Health* h = reg.try_get<Health>(e);
            if (h == nullptr || !h->dead) {
                best = e;
            }
        }
    }
    return best;
}

}  // namespace

// Before anything else each step, on the colony's sim: every map hears who leads and which way he went.
void Sim::sharePartyLead() {
    if (settings_.world.visit) {
        return;  // another map: the colony's sim told it
    }
    Sim* on = nullptr;
    int tile = -1;  // -1: the colony's own map
    Entity lead = kNoEntity;
    for (const bool held : {true, false}) {
        if (on != nullptr) {
            break;
        }
        if (lead = partyLeadOf(*things_, held); lead != kNoEntity) {
            on = this;
            break;
        }
        for (OtherMap& m : otherMaps_) {
            if (lead = partyLeadOf(*m.sim->things_, held); lead != kNoEntity) {
                on = m.sim.get();
                tile = m.tile;
                break;
            }
        }
    }
    // Through a door, down a ramp, over a street, by fast travel: he stood on another map a step ago. Who goes with him does too.
    const int homeTile = world_ != nullptr ? world_->startTile() : -1;
    const int now = on == nullptr ? -2 : tile;
    if (now != -2 && partyLeadTile_ != -2 && partyLeadTile_ != now && !partyWalkedOver_) {
        bringParty(partyLeadTile_ < 0 ? homeTile : partyLeadTile_, tile < 0 ? homeTile : tile, lead);
    }
    partyLeadTile_ = now;
    partyWalkedOver_ = false;

    const bool called = party_->state().called;
    Position at;
    int lx = 0;
    int ly = 0;
    int size = 0;
    bool placed = false;
    if (on != nullptr) {
        at = on->things_->registry().get<Position>(lead);
        placed = (on == this || on->settings_.world.joined) && tilePlace(tile < 0 ? homeTile : tile, lx, ly, size);
    }
    const auto tell = [&](Sim& map, int mapTile) {
        PartyLead l;
        l.home = &map == this;
        l.called = called;
        if (on == &map) {
            l.pawn = lead;
        } else if (int mx = 0, my = 0, side = 0;
                   placed && (&map == this || map.settings_.world.joined) && tilePlace(mapTile < 0 ? homeTile : mapTile, mx, my, side)) {
            l.over = true;
            l.overX = at.x + static_cast<float>(lx - mx);
            l.overY = at.y + static_cast<float>(ly - my);
            const Rider* rider = on->things_->registry().try_get<Rider>(lead);
            l.rides = rider != nullptr && !rideOnTrain(rider->craft);
        }
        map.party_->setLead(l);
    };
    tell(*this, -1);
    for (OtherMap& m : otherMaps_) {
        tell(*m.sim, m.tile);
    }
}

// Every step on the colony's sim, once all maps have moved: who follows him past a map's edge, and over the line to the next tile.
void Sim::stepParty() {
    if (settings_.world.visit) {
        return;
    }
    const JoinedWorldRules rules = JoinedWorldRules::read(*defs_);
    const auto look = [&](Sim& map) {
        const PartyLead& lead = map.party_->lead();
        entt::registry& reg = map.things_->registry();
        const Position* his = lead.pawn != kNoEntity && map.things_->spawned(lead.pawn) ? reg.try_get<Position>(lead.pawn) : nullptr;
        const bool out = his != nullptr && OutlandSystem::offMap(map.map_, his->x, his->y);
        std::vector<Entity> list;
        for (const auto [e, m, pos] : reg.view<const PartyMember, const Position>().each()) {
            if (m.in && m.with && m.order == PartyOrder::With && !map.health_->incapacitated(e) && !map.onTrain(e)) {
                list.push_back(e);
            }
        }
        std::sort(list.begin(), list.end());
        const float wide = static_cast<float>(map.map_.width());
        const float deep = static_cast<float>(map.map_.height());
        const float beyond = rules.crossM + kPartyStepOut + 0.5f * std::max(0.0f, static_cast<float>(rules.tileMetres) - wide);
        std::string ignored;
        for (const Entity e : list) {
            PartyMember& m = reg.get<PartyMember>(e);
            const Position pos = reg.get<Position>(e);
            const bool off = OutlandSystem::offMap(map.map_, pos.x, pos.y);
            Outing* outing = reg.try_get<Outing>(e);
            if (lead.over) {
                if (!off && (m.to.x < 0 || std::hypot(static_cast<float>(m.to.x) + 0.5f - pos.x, static_cast<float>(m.to.y) + 0.5f - pos.y) > kPartyEdgeM)) {
                    continue;
                }
                const float x = std::clamp(lead.overX, -beyond, wide + beyond);
                const float y = std::clamp(lead.overY, -beyond, deep + beyond);
                // Straight out where it stands, and along the line only as far as it has to.
                const bool wait = outing != nullptr && outing->leg == OutingLeg::Waiting;  // no footing just over there: a little further along
                const float along = wait ? static_cast<float>((time_.steps / 60 + m.slot) % 17 - 8) * 2.0f : 0.0f;
                const float gx = lead.overX >= 0.0f && lead.overX < wide ? (wait ? lead.overX : pos.x) + along : x;
                const float gy = lead.overY >= 0.0f && lead.overY < deep ? (wait ? lead.overY : pos.y) + along : y;
                if (const Rider* r = reg.try_get<Rider>(e)) {
                    if (r->boarding == 0 && (r->craft == 0 || r->seat == 0)) {
                        map.partyGlide(e, gx, gy);
                    }
                } else if (outing == nullptr) {
                    if (reg.all_of<Fighter>(e) && !reg.get<Fighter>(e).drafted) {
                        map.fighters_->standDown(e);
                        m.fight = false;
                    }
                    map.jobs_->interrupt(e, "goes after the player");
                    map.outland_->send(e, gx, gy);
                } else if (outing->leg == OutingLeg::Home || outing->leg == OutingLeg::Waiting || outing->leg == OutingLeg::ToCell) {
                    map.outland_->forget(e);
                    map.outland_->send(e, gx, gy);
                }
                continue;
            }
            if (his == nullptr || time_.steps % kPartyOutEvery != 0 || reg.all_of<Rider>(e)) {
                continue;
            }
            if (out) {
                // He walks out on the land past the edge: they come, each to its place behind him.
                const float a = static_cast<float>(m.slot) * 2.39996323f;
                const float r = map.party_->rules().spacing * std::sqrt(static_cast<float>(m.slot) + 1.6f);
                const float x = his->x + r * std::cos(a);
                const float y = his->y + r * std::sin(a);
                if (!OutlandSystem::offMap(map.map_, x, y)) {
                    continue;
                }
                if (outing != nullptr && (outing->leg == OutingLeg::Out || outing->leg == OutingLeg::Waiting)) {
                    if (std::hypot(outing->tx - x, outing->ty - y) > 2.0f) {
                        outing->tx = x;
                        outing->ty = y;
                        outing->leg = OutingLeg::Out;
                    }
                } else if (outing == nullptr || outing->leg == OutingLeg::Home) {
                    reg.remove<Outing>(e);
                    map.jobs_->interrupt(e, "goes after the player");
                    map.outland_->send(e, x, y);
                }
            } else if (outing != nullptr && !outing->byItself && (outing->leg == OutingLeg::Out || outing->leg == OutingLeg::Waiting || outing->leg == OutingLeg::ToEdge)) {
                const CellPos back = map.map_.walkable(cellOf(*his)) ? cellOf(*his) : m.to;  // he is back on the map: so are they
                map.outland_->forget(e);
                if (off) {
                    map.outland_->order(e, static_cast<float>(back.x) + 0.5f, static_cast<float>(back.y) + 0.5f, ignored);
                }
            }
        }
    };
    look(*this);
    for (OtherMap& m : otherMaps_) {
        look(*m.sim);
    }
}

// Somebody in a saddle or at a wheel over the line, which no path leads over: on at its pace, the way it goes.
void Sim::partyGlide(Entity pawn, float x, float y) {
    entt::registry& reg = things_->registry();
    Rider& r = reg.get<Rider>(pawn);
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    const float dx = x - pos.x;
    const float dy = y - pos.y;
    const float far = std::hypot(dx, dy);
    if (far < 0.01f) {
        return;
    }
    r.pace = std::max(r.pace, kPartyGlideM / static_cast<float>(kStepsPerRealSecondAt1x));
    const float go = std::min(far, r.pace);
    const float ux = dx / far;
    const float uy = dy / far;
    mover.path.clear();
    mover.next = 0;
    mover.fromX = pos.x;
    mover.fromY = pos.y;
    pos.x += ux * go;
    pos.y += uy * go;
    mover.vx = ux * go;
    mover.vy = uy * go;
    r.idle = 0;
    if (r.craft != 0) {
        aircraft_->shift(r.craft, ux * go, uy * go);
        return;
    }
    if (r.mount != kNoEntity && reg.valid(r.mount) && reg.all_of<Position>(r.mount)) {
        Position& under = reg.get<Position>(r.mount);
        under.x += ux * go;
        under.y += uy * go;
    }
    r.headX = ux;
    r.headY = uy;
}

// Who comes along when he goes to another map other than on foot: everybody with him there, the hurt and the dead too. Not who
// was told to wait, who has lost its head, or who lies ill at home.
void Sim::partyTravellers(const Sim& map, std::vector<Entity>& with) const {
    const entt::registry& reg = map.things_->registry();
    with.clear();
    for (const auto [e, m] : reg.view<const PartyMember>().each()) {
        if (!m.in || m.order != PartyOrder::With || !map.things_->spawned(e) || !reg.all_of<Position, Colonist>(e) ||
            reg.any_of<PlayerControl, Prisoner>(e)) {
            continue;
        }
        const MentalBreaker* breaker = reg.try_get<MentalBreaker>(e);
        const Worker* worker = reg.try_get<Worker>(e);
        const bool lying = map.health_->incapacitated(e);
        if ((breaker != nullptr && breaker->active) || (&map == this && (lying || (worker != nullptr && worker->job.type == JobType::BedRest))) ||
            map.onTrain(e)) {
            continue;
        }
        with.push_back(e);
    }
    std::sort(with.begin(), with.end());
}

// Off mounts and machines, out of the fight, nobody on anybody's back: ready to be put down somewhere else.
void Sim::partyFree(Sim& map, const std::vector<Entity>& with) {
    entt::registry& reg = map.things_->registry();
    std::string ignored;
    for (const Entity e : with) {
        if (reg.all_of<HandCarry>(e)) {
            map.pawnCarrier_->drop(e);
        }
        if (map.riding_->of(e) != nullptr) {
            map.riding_->dismount(e, ignored);
        }
        reg.remove<MountUp, GotOff>(e);
        map.outland_->forget(e);
        if (PartyMember& m = reg.get<PartyMember>(e); m.fight) {
            m.fight = false;
            if (const Fighter* f = reg.try_get<Fighter>(e); f != nullptr && !f->drafted) {
                map.fighters_->standDown(e);
            }
        }
    }
}

void Sim::bringParty(int fromTile, int toTile, Entity lead) {
    if (world_ == nullptr) {
        return;
    }
    const int home = world_->startTile();
    Sim* const to = toTile == home ? this : otherMap(toTile);
    if (to == nullptr || fromTile == toTile) {
        return;
    }
    // From the map he left, and whoever was still on the way to him over another one.
    std::vector<int> tiles{fromTile};
    const auto late = [&](const Sim& map, int tile) {
        if (tile != fromTile && tile != toTile && map.party_->lead().over) {
            tiles.push_back(tile);
        }
    };
    late(*this, home);
    for (const OtherMap& m : otherMaps_) {
        late(*m.sim, m.tile);
    }
    const CellPos spot = cellOf(to->things_->registry().get<Position>(lead));
    for (const int tile : tiles) {
        Sim* const from = tile == home ? this : otherMap(tile);
        std::vector<Entity> with;
        if (from != nullptr) {
            partyTravellers(*from, with);
        }
        if (tile != fromTile) {
            std::erase_if(with, [&](Entity e) { return !from->things_->registry().get<PartyMember>(e).with; });
        }
        if (with.empty()) {
            continue;
        }
        partyFree(*from, with);
        CellPos at;
        std::string error;
        const std::vector<Entity> arrived = bringAcross(tile, with, toTile, spot, at, error);
        std::vector<std::pair<Entity, Entity>> moved;
        for (size_t i = 0; i < arrived.size(); ++i) {
            moved.emplace_back(with[i], arrived[i]);
        }
        partyArrived(*to, moved);
    }
}

// Fast travel from one end of the colony's map to the other: whoever is with him stands by him there.
void Sim::gatherParty(Entity lead) {
    std::vector<Entity> with;
    partyTravellers(*this, with);
    entt::registry& reg = things_->registry();
    std::erase_if(with, [&](Entity e) { return !reg.get<PartyMember>(e).with; });
    partyFree(*this, with);
    const CellPos at = cellOf(reg.get<Position>(lead));
    int place = 0;
    for (const Entity e : with) {
        jobs_->interrupt(e, "travelled away");
        jobs_->putDown(e);
        CellPos spot = at;
        for (; place < 4000; ++place) {
            const float r = party_->rules().spacing * std::sqrt(static_cast<float>(place) + 1.6f);
            const float a = static_cast<float>(place) * 2.39996323f;
            const CellPos c{at.x + static_cast<int>(std::lround(r * std::cos(a))), at.y + static_cast<int>(std::lround(r * std::sin(a))), at.level};
            if (map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && map_.regions().canReach(at, c)) {
                spot = c;
                ++place;
                break;
            }
        }
        putAt(e, spot);
        partyForget(reg.get<PartyMember>(e));
    }
}

// They stand on another map now, with other ids: what they had in mind over there is forgotten.
void Sim::partyArrived(Sim& map, const std::vector<std::pair<Entity, Entity>>& moved) {
    entt::registry& reg = map.things_->registry();
    for (const auto& [was, is] : moved) {
        (void)was;
        if (PartyMember* m = reg.valid(is) ? reg.try_get<PartyMember>(is) : nullptr) {
            partyForget(*m);
        }
    }
}

void Sim::partyForget(PartyMember& m) {
    m.to = CellPos{-1, -1, 0};
    m.mark = CellPos{-1, -1, 0};
    m.carry = kNoEntity;
    m.fight = false;
    m.behind = false;
    m.hurry = 0;
}

std::vector<PartyPerson> Sim::party() const {
    std::vector<PartyPerson> out;
    if (settings_.world.visit) {
        return out;  // the colony's sim has the list
    }
    const entt::registry& home = things_->registry();
    const int homeTile = world_ != nullptr ? world_->startTile() : -1;
    const auto add = [&](const Sim& map, int tile) {
        const entt::registry& reg = map.things_->registry();
        const size_t first = out.size();
        for (const auto [e, m] : reg.view<const PartyMember>().each()) {
            if (!m.in) {
                continue;
            }
            PartyPerson p;
            p.tile = tile;
            p.pawn = e;
            p.colonist = tile < 0 ? e : kNoEntity;
            p.waits = m.order == PartyOrder::Wait;
            p.with = m.with;
            p.sameMap = map.party_->lead().pawn != kNoEntity;
            if (const Health* h = reg.try_get<Health>(e)) {
                p.downed = h->downed && !h->dead;
                p.dead = h->dead;
            }
            out.push_back(p);
        }
        std::sort(out.begin() + static_cast<std::ptrdiff_t>(first), out.end(), [](const PartyPerson& l, const PartyPerson& r) { return l.pawn < r.pawn; });
    };
    add(*this, -1);
    for (const OtherMap& m : otherMaps_) {
        if (m.tile != homeTile) {
            add(*m.sim, m.tile);
        }
    }
    for (const auto [e, away] : home.view<const AwayPawn>().each()) {
        for (PartyPerson& p : out) {
            if (p.tile == away.tile && p.pawn == away.there) {
                p.colonist = e;
            }
        }
    }
    return out;
}

bool Sim::partyCommand(const PartyCommand& c, std::string& error) {
    if (settings_.world.visit) {
        error = "only the colony has a party";
        return false;
    }
    Sim* const map = c.map < 0 ? this : otherMap(c.map);
    if (map == nullptr) {
        error = "there is no map on that tile";
        return false;
    }
    entt::registry& reg = map->things_->registry();
    const auto member = [&](Entity e) {
        const PartyMember* m = reg.valid(e) ? reg.try_get<PartyMember>(e) : nullptr;
        return m != nullptr && m->in;
    };
    const auto everywhere = [&](const auto& act) {
        const auto on = [&](Sim& one, int tile) {
            std::vector<Entity> list;
            for (const auto [e, m] : one.things_->registry().view<const PartyMember>().each()) {
                (void)m;
                list.push_back(e);
            }
            std::sort(list.begin(), list.end());
            for (const Entity e : list) {
                act(one, tile, e);
            }
        };
        on(*this, -1);
        for (OtherMap& m : otherMaps_) {
            on(*m.sim, m.tile);
        }
    };
    const auto join = [&](const std::vector<Entity>& pawns) {
        int joined = 0;
        for (const Entity e : pawns) {
            std::string why;
            if (map->party_->join(e, why)) {
                ++joined;
            } else if (pawns.size() == 1 || why != "that is you") {
                error = why;
            }
        }
        return joined > 0;
    };
    switch (c.action) {
        case PartyAction::Join: return join(c.pawns);
        case PartyAction::Leave:
            if (c.pawns.empty()) {
                everywhere([](Sim& one, int, Entity e) { one.party_->leave(e); });
            }
            for (const Entity e : c.pawns) {
                map->party_->leave(e);
            }
            return true;
        case PartyAction::Toggle: {  // P: all of them in, or, when they all are, out again
            std::vector<Entity> others;
            bool any = false;
            for (const Entity e : c.pawns) {
                any = any || member(e);
                std::string why;
                if (!member(e) && map->party_->fits(e, why)) {
                    others.push_back(e);
                } else if (!member(e)) {
                    error = why;
                }
            }
            if (!others.empty()) {
                return join(others);
            }
            for (const Entity e : c.pawns) {
                map->party_->leave(e);
            }
            return any;
        }
        case PartyAction::Call: party_->state().called = c.on; return true;
        case PartyAction::Wait:
        case PartyAction::Come: {
            const PartyOrder order = c.action == PartyAction::Wait ? PartyOrder::Wait : PartyOrder::With;
            if (c.pawns.empty()) {
                everywhere([&](Sim& one, int, Entity e) { one.party_->setOrder(e, order); });
            }
            for (const Entity e : c.pawns) {
                map->party_->setOrder(e, order);
            }
            return true;
        }
        case PartyAction::SetGroup: {
            if (c.group < 1 || c.group > 9) {
                error = "there are groups 1 to 9";
                return false;
            }
            if (!c.on) {  // these instead of whoever was in it; with `on` they are added
                everywhere([&](Sim& one, int, Entity e) { one.party_->setGroup(e, c.group, false); });
            }
            for (const Entity e : c.pawns) {
                std::string why;
                if (map->party_->fits(e, why)) {
                    map->party_->setGroup(e, c.group, true);
                } else {
                    error = why;
                }
            }
            return true;
        }
        case PartyAction::JoinGroup:
        case PartyAction::LeaveGroup: {
            if (c.group < 1 || c.group > 9) {
                error = "there are groups 1 to 9";
                return false;
            }
            const auto bit = static_cast<uint16_t>(1u << (c.group - 1));
            int found = 0;
            everywhere([&](Sim& one, int, Entity e) {
                if ((one.things_->registry().get<PartyMember>(e).groups & bit) == 0) {
                    return;
                }
                ++found;
                if (c.action == PartyAction::LeaveGroup) {
                    one.party_->leave(e);
                } else {
                    one.party_->join(e, error);
                }
            });
            if (found == 0) {
                error = "nobody is in that group";
            }
            return found > 0;
        }
        case PartyAction::SendHome: {
            std::vector<std::pair<int, Entity>> go;
            for (const Entity e : c.pawns) {
                go.emplace_back(c.map, e);
            }
            if (c.pawns.empty()) {
                everywhere([&](Sim& one, int tile, Entity e) {
                    if (one.things_->registry().get<PartyMember>(e).in) {
                        go.emplace_back(tile, e);
                    }
                });
            }
            return partyHome(go, error);
        }
    }
    return false;
}

// Out of the party and home: on the colony's map they are at once about their own business, from anywhere else they walk, as a
// caravan does. The hurt who can't walk stay in the party: somebody has to bring them.
bool Sim::partyHome(const std::vector<std::pair<int, Entity>>& who, std::string& error) {
    const int homeTile = world_ != nullptr ? world_->startTile() : -1;
    int sent = 0;
    int left = 0;
    for (size_t i = 0; i < who.size();) {
        const int tile = who[i].first;
        Sim* const map = tile < 0 ? this : otherMap(tile);
        std::vector<Entity> walk;
        for (; i < who.size() && who[i].first == tile; ++i) {
            const Entity e = who[i].second;
            if (map == nullptr || !map->things_->registry().valid(e)) {
                continue;
            }
            if (tile >= 0 && map->health_->incapacitated(e)) {
                ++left;
                continue;
            }
            walk.push_back(e);
        }
        if (map == nullptr || walk.empty()) {
            continue;
        }
        if (tile >= 0) {
            std::vector<Entity> riders;
            for (const Entity e : walk) {
                if (map->things_->registry().all_of<PartyMember>(e)) {
                    riders.push_back(e);
                }
            }
            partyFree(*map, riders);
            for (const Entity e : walk) {
                if (const Fighter* f = map->things_->registry().try_get<Fighter>(e); f != nullptr && f->drafted) {
                    std::string ignored;
                    map->fighters_->draft(e, false, ignored);
                }
            }
            int formed = 0;
            if (!formOnMap(tile, walk, {}, homeTile, formed, error)) {
                continue;
            }
        }
        for (const Entity e : walk) {
            map->party_->leave(e);
            ++sent;
        }
    }
    if (sent == 0 && error.empty()) {
        error = left > 0 ? "they can't walk: carry them, or take them along by fast travel" : "there is nobody to send home";
    }
    return sent > 0;
}

}  // namespace colony
