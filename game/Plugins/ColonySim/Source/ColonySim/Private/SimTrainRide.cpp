// Riding the trains (docs/design/railway.md "Riding"): getting on and off at a stop, sitting in a carriage, and over the line
// to the next tile of the one connected world. A passenger is a Rider whose craft is the train (Riding.h kTrainCraft).
#include "ColonySim/Sim.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kTrainBoardM = 2.6f;      // from the carriage's side: across a platform's edge
constexpr float kTrainFriendsM = 30.0f;   // drafted colonists this near get on with the player's own
constexpr float kTrainPartyM = 60.0f;    // and the player's party from this near
constexpr int kTrainMountUpSteps = 1800;  // somebody on their way to the train forgets it after this long
constexpr float kTrainAheadM = 700.0f;    // the next tile's map is made while its line is this far off: half a minute
constexpr float kTrainHipM = 1.4f;        // beside the carriage, where whoever gets off is put down

}  // namespace

bool Sim::onTrain(Entity pawn) const {
    const Rider* r = riding_->of(pawn);
    return r != nullptr && rideOnTrain(r->craft);
}

// Where this map is smaller than its tile (the city), its line runs on to where the next tile's begins.
void Sim::joinRails() {
    if (!railway_ || !railway_->any() || !world_ || !site_ || settings_.land == nullptr) {
        return;
    }
    WorldSite site = *site_;
    joinedRouteSides(*world_, site_->tile, site);
    const RailRules rules = RailRules::read(*defs_);
    const float pitch = static_cast<float>(settings_.land->settings().tileSpanM);
    const float over = 0.5f * (pitch - static_cast<float>(map_.width()));
    const auto land = [&](float x, float y) {
        const OuterLandPoint p = settings_.land->at(settings_.landX + static_cast<double>(x), settings_.landY + static_cast<double>(y));
        const bool wet = p.hasWater() && p.waterLevel > p.ground;
        return (wet ? p.waterLevel + rules.bridgeLiftM - kRailOverBedM : p.ground) - settings_.landZ;
    };
    std::vector<int> sides;
    for (const std::array<int8_t, 2>& way : site.railWays) {
        for (const int8_t dir : way) {
            if (dir >= 0 && std::find(sides.begin(), sides.end(), static_cast<int>(dir)) == sides.end()) {
                sides.push_back(dir);
            }
        }
    }
    for (const int dir : sides) {
        const float cross = site.railCross[static_cast<size_t>(dir)] * pitch;
        const bool across = dir == 2 || dir == 6;
        const float outX = across ? (dir == 2 ? 1.0f : -1.0f) : 0.0f;
        const float outY = across ? 0.0f : (World::kNeighbourDy[dir] < 0 ? -1.0f : 1.0f);
        const float x = (across ? (dir == 2 ? pitch : 0.0f) : cross) - over;
        const float y = (across ? cross : (outY < 0.0f ? 0.0f : pitch)) - over;
        const RouteGate* const gate = settings_.land->gateAt(settings_.landX + static_cast<double>(x), settings_.landY + static_cast<double>(y), true);
        joinRailway(*railway_, dir, x, y, gate != nullptr ? gate->z - settings_.landZ : land(x, y) + kRailOverBedM, outX, outY, land, rules);
    }
}

bool Sim::boardTrain(Entity pawn, uint32_t craft, std::string& error) {
    entt::registry& reg = things_->registry();
    if (!trains_ || !settings_.world.joined) {
        error = "nobody can ride it here";
        return false;
    }
    if (!things_->spawned(pawn) || !reg.all_of<Colonist, Position, Mover, Posture>(pawn) || fighters_->factionOf(pawn) != kPlayerFaction ||
        health_->incapacitated(pawn) || reg.any_of<KnockedDown, Stunned, Prisoner>(pawn)) {
        error = "that pawn can't ride";
        return false;
    }
    if (reg.all_of<Rider>(pawn) || aircraft_->ridden(pawn) != nullptr) {
        error = "that pawn is riding already";
        return false;
    }
    if (parkour_->busy(pawn) || pawnCarrier_->carrying(pawn) != kNoEntity) {
        error = "that pawn is busy";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    int seat = 0;
    const uint32_t there = pos.level == 0 ? trains_->standingBy(pos.x, pos.y, kTrainBoardM, seat) : 0;
    if (there == 0 || there != craft) {
        // A drafted colonist walks to it, as to a horse, and so does one of the player's party.
        const Fighter* f = reg.try_get<Fighter>(pawn);
        const bool party = partyWith(reg, pawn);
        TrainSeat at;
        if (reg.all_of<PlayerControl>(pawn) || (!party && (f == nullptr || !f->drafted)) || !trains_->seatAt(craft, 1, at) || !at.standing) {
            error = "no train stands here";
            return false;
        }
        // The seat nearest to it along the train, and the spot beside that carriage on its own side.
        float best = 1.0e9f;
        for (int s = 1; s <= trains_->seats(); ++s) {
            TrainSeat one;
            if (trains_->seatAt(craft, s, one) && std::hypot(one.pose.x - pos.x, one.pose.y - pos.y) < best) {
                best = std::hypot(one.pose.x - pos.x, one.pose.y - pos.y);
                at = one;
            }
        }
        const float side = -(pos.x - at.pose.x) * at.pose.dirY + (pos.y - at.pose.y) * at.pose.dirX >= 0.0f ? 1.6f : -1.6f;
        const CellPos beside{static_cast<int>(std::floor(at.pose.x - at.pose.dirY * side)), static_cast<int>(std::floor(at.pose.y + at.pose.dirX * side)), 0};
        if (party) {
            reg.get<PartyMember>(pawn).to = beside;
        }
        if (party && f == nullptr) {
            if (!map_.walkable(beside) || !map_.regions().canReach(cellOf(pos), beside)) {
                error = "the pawn can't get there";
                return false;
            }
        } else if (!fighters_->orderMove(pawn, beside, error)) {
            return false;
        }
        reg.emplace_or_replace<MountUp>(pawn, MountUp{kNoEntity, craft, 255, false, time_.steps + kTrainMountUpSteps});
        return true;
    }
    return takeTrainSeat(pawn, craft, seat, error);
}

// Into the free seat nearest to where it got in.
bool Sim::takeTrainSeat(Entity pawn, uint32_t craft, int seat, std::string& error) {
    entt::registry& reg = things_->registry();
    const Position& pos = reg.get<Position>(pawn);
    std::vector<bool> taken(static_cast<size_t>(trains_->seats()) + 1, false);
    for (const auto [e, other] : reg.view<const Rider>().each()) {
        if (other.craft == craft && other.seat < taken.size()) {
            taken[other.seat] = true;
        }
    }
    int free = 0;
    for (int s = 1; s <= trains_->seats(); ++s) {
        TrainSeat there;
        if (!taken[static_cast<size_t>(s)] && trains_->seatAt(craft, s, there) && (free == 0 || std::abs(s - seat) < std::abs(free - seat))) {
            free = s;
        }
    }
    TrainSeat at;
    if (free == 0 || !trains_->seatAt(craft, free, at)) {
        error = "it is full";
        return false;
    }
    jobs_->interrupt(pawn, "took the train");
    coverTaker_->leave(pawn);
    reg.remove<Perch, MountUp, GotOff>(pawn);
    Rider r;
    r.craft = craft;
    r.seat = static_cast<uint8_t>(free);
    reg.emplace<Rider>(pawn, r);
    combat_->setStance(pawn, Stance::Standing);
    sitInTrain(pawn, at);
    // Whoever is with the player comes along.
    if (reg.all_of<PlayerControl>(pawn)) {
        std::vector<Entity> friends;
        for (const auto [e, f, p] : reg.view<const Fighter, const Position>().each()) {
            if (e != pawn && f.drafted && p.level == 0 && std::hypot(p.x - pos.x, p.y - pos.y) <= kTrainFriendsM && reg.all_of<Colonist>(e) &&
                fighters_->factionOf(e) == kPlayerFaction && !reg.all_of<Rider>(e)) {
                friends.push_back(e);
            }
        }
        for (const auto [e, m, p] : reg.view<const PartyMember, const Position>().each()) {
            if (e != pawn && m.in && m.with && m.order == PartyOrder::With && p.level == 0 && std::hypot(p.x - pos.x, p.y - pos.y) <= kTrainPartyM &&
                reg.all_of<Colonist>(e) && !reg.all_of<Rider>(e) && std::find(friends.begin(), friends.end(), e) == friends.end()) {
                friends.push_back(e);
            }
        }
        std::sort(friends.begin(), friends.end());
        std::string ignored;
        for (const Entity e : friends) {
            boardTrain(e, craft, ignored);
        }
    }
    return true;
}

bool Sim::leaveTrain(Entity pawn, std::string& error, bool moving) {
    entt::registry& reg = things_->registry();
    const Rider* r = riding_->of(pawn);
    if (r == nullptr || !rideOnTrain(r->craft)) {
        error = "that pawn isn't on a train";
        return false;
    }
    const uint32_t craft = r->craft;
    TrainSeat seat;
    const bool there = trains_ && trains_->seatAt(craft, r->seat, seat);
    if (there && !seat.standing && !moving) {
        error = "wait for the next stop";
        return false;
    }
    std::vector<Entity> out{pawn};
    if (reg.all_of<PlayerControl>(pawn)) {  // and whoever came along
        for (const auto [e, other] : reg.view<const Rider>().each()) {
            if (e != pawn && other.craft == craft && !reg.all_of<TrainFolk>(e)) {
                out.push_back(e);
            }
        }
        std::sort(out.begin() + 1, out.end());
    }
    for (const Entity e : out) {
        const Rider was = reg.get<Rider>(e);
        reg.remove<Rider>(e);
        const Position pos = reg.get<Position>(e);
        float x = pos.x;
        float y = pos.y;
        if (trains_ && trains_->seatAt(craft, was.seat, seat)) {
            // Out on the platform's side; where there is none, on the right.
            const float own = seat.side;  // which side of the aisle the seat is on
            const float midX = seat.pose.x + seat.pose.dirY * own;
            const float midY = seat.pose.y - seat.pose.dirX * own;
            float side = 1.0f;
            for (const float way : {1.0f, -1.0f}) {
                const CellPos c{static_cast<int>(std::floor(midX - seat.pose.dirY * way * 3.0f)), static_cast<int>(std::floor(midY + seat.pose.dirX * way * 3.0f)), 0};
                if (map_.inBounds(c) && railway_->groundAt(c) == RailGround::Platform) {
                    side = way;
                    break;
                }
            }
            x = midX - seat.pose.dirY * side * (1.45f + kTrainHipM);
            y = midY + seat.pose.dirX * side * (1.45f + kTrainHipM);
        }
        putRiderDown(e, x, y);
        Mover& mover = reg.get<Mover>(e);
        const Position& now = reg.get<Position>(e);
        mover.path.clear();
        mover.next = 0;
        mover.fromX = now.x;
        mover.fromY = now.y;
        mover.vx = 0.0f;
        mover.vy = 0.0f;
    }
    return true;
}

void Sim::sitInTrain(Entity pawn, const TrainSeat& seat) {
    entt::registry& reg = things_->registry();
    Rider& r = reg.get<Rider>(pawn);
    Position& pos = reg.get<Position>(pawn);
    pos.x = seat.pose.x;
    pos.y = seat.pose.y;
    pos.level = 0;
    const float way = seat.speed < 0.0f ? -1.0f : 1.0f;
    r.headX = seat.pose.dirX * seat.looks;
    r.headY = seat.pose.dirY * seat.looks;
    r.pace = std::fabs(seat.speed) / static_cast<float>(kStepsPerRealSecondAt1x);
    r.lift = seat.pose.z - map_.heightAt(pos.x, pos.y) - riding_->rules().hipHeight * combat_->hitboxScale(pawn);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->fromX = pos.x;
        mover->fromY = pos.y;
        mover->vx = seat.pose.dirX * way * r.pace;
        mover->vy = seat.pose.dirY * way * r.pace;
        mover->pace = r.pace;
    }
    if (Posture* posture = reg.try_get<Posture>(pawn)) {
        posture->facingX = r.headX;
        posture->facingY = r.headY;
    }
}

// After the trains have moved: everybody aboard on their seat, and who was on their way gets on.
void Sim::stepPassengers() {
    entt::registry& reg = things_->registry();
    std::vector<Entity> aboard;
    for (const auto [e, r] : reg.view<const Rider>().each()) {
        if (rideOnTrain(r.craft)) {
            aboard.push_back(e);
        }
    }
    std::sort(aboard.begin(), aboard.end());
    std::string ignored;
    for (const Entity e : aboard) {
        if (!things_->spawned(e) || !reg.all_of<Position, Mover>(e)) {
            reg.remove<Rider>(e);
            continue;
        }
        TrainSeat seat;
        const Rider& r = reg.get<Rider>(e);
        if (trains_->seatAt(r.craft, r.seat, seat)) {
            sitInTrain(e, seat);
        } else {
            leaveTrain(e, ignored);  // the line is broken here: out where it stopped
        }
    }
    std::vector<Entity> coming;
    for (const auto [e, up] : reg.view<const MountUp>().each()) {
        if (rideOnTrain(up.craft)) {
            coming.push_back(e);
        }
    }
    std::sort(coming.begin(), coming.end());
    for (const Entity e : coming) {
        const MountUp up = reg.get<MountUp>(e);
        TrainSeat seat;
        if (time_.steps > up.until || !things_->spawned(e) || health_->incapacitated(e) || reg.all_of<Rider>(e) || !trains_->seatAt(up.craft, 1, seat)) {
            reg.remove<MountUp>(e);
            continue;
        }
        const Position& pos = reg.get<Position>(e);
        if (!seat.standing) {
            // It leaves: whoever is nearly there jumps on, so that nobody is left behind for a few steps.
            reg.remove<MountUp>(e);
            int nearest = 0;
            float best = kTrainFriendsM;
            for (int k = 1; k <= trains_->seats(); ++k) {
                TrainSeat one;
                if (trains_->seatAt(up.craft, k, one) && std::hypot(one.pose.x - pos.x, one.pose.y - pos.y) < best) {
                    best = std::hypot(one.pose.x - pos.x, one.pose.y - pos.y);
                    nearest = k;
                }
            }
            if (nearest > 0 && pos.level == 0 && !reg.any_of<KnockedDown, Stunned>(e) && !parkour_->busy(e) && pawnCarrier_->carrying(e) == kNoEntity) {
                takeTrainSeat(e, up.craft, nearest, ignored);
            }
            continue;
        }
        int near = 0;
        if (pos.level == 0 && trains_->standingBy(pos.x, pos.y, kTrainBoardM, near) == up.craft) {
            reg.remove<MountUp>(e);
            boardTrain(e, up.craft, ignored);
        }
    }
}

// The next tile's map is made while the train is on its way there, and passengers go over as their seat passes the line.
void Sim::crossTrains() {
    struct Over {
        int from;
        int to;
        Entity pawn;
        float x, y;
    };
    std::vector<Over> over;
    std::vector<int>& ahead = trainAhead_;
    ahead.clear();
    const auto look = [&](const Sim& sim, int tile) {
        if (!sim.trains_) {
            return;
        }
        const entt::registry& reg = sim.things_->registry();
        for (const auto [e, r] : reg.view<const Rider>().each()) {
            TrainSeat seat;
            if (!rideOnTrain(r.craft) || reg.all_of<TrainFolk>(e) || !sim.trains_->seatAt(r.craft, r.seat, seat)) {
                continue;
            }
            const RailRoute& route = sim.railway_->routes[static_cast<size_t>(seat.route)];
            const float left = seat.speed < 0.0f ? seat.s : route.length() - seat.s;
            const int dir = seat.speed < 0.0f ? route.from : route.to;
            const int next = dir >= 0 ? world_->neighbour(tile, dir) : -1;
            if (seat.standing || next < 0 || !world_->canVisit(next)) {
                continue;
            }
            if (left < 0.0f) {
                int fx = 0, fy = 0, tx = 0, ty = 0, size = 0;
                tilePlace(tile, fx, fy, size);
                tilePlace(next, tx, ty, size);
                over.push_back({tile, next, e, seat.pose.x + static_cast<float>(fx - tx), seat.pose.y + static_cast<float>(fy - ty)});
            } else if (left < kTrainAheadM) {
                ahead.push_back(next);
            }
        }
    };
    const int home = world_->startTile();
    look(*this, home);
    for (const OtherMap& m : otherMaps_) {
        if (m.sim->settings_.world.joined) {
            look(*m.sim, m.tile);
        }
    }
    std::sort(ahead.begin(), ahead.end());
    ahead.erase(std::unique(ahead.begin(), ahead.end()), ahead.end());
    for (const int tile : ahead) {
        if (tile != home && otherMap(tile) == nullptr) {
            prepareMap(tile);
        }
    }
    std::sort(over.begin(), over.end(), [](const Over& a, const Over& b) { return std::pair(a.from, a.pawn) < std::pair(b.from, b.pawn); });
    for (const Over& o : over) {
        Sim* const there = o.to == home ? this : letInMap(o.to);
        if (there == nullptr || !there->trains_) {
            continue;
        }
        const Rider seat = joinedMap(o.from)->things_->registry().get<Rider>(o.pawn);
        TrainSeat at;
        if (!there->trains_->seatAt(seat.craft, seat.seat, at)) {
            there->trains_->step(*there->thrown_, there->rng_);  // let in just now: its trains haven't been looked for yet
            if (!there->trains_->seatAt(seat.craft, seat.seat, at)) {
                std::string ignored;  // the line is broken over there: they get out here
                joinedMap(o.from)->leaveTrain(o.pawn, ignored, true);
                continue;
            }
        }
        if (crossTo(o.from, o.pawn, o.to, o.x, o.y)) {
            ++joinedStats_.crossings;
        }
    }
}

}  // namespace colony
