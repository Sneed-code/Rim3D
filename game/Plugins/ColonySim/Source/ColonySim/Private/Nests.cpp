// Nests of a people that lives on the map (docs/design/harpies.md "Nests"): the flock that keeps each one, and the men held there.
#include "ColonySim/Nests.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr int kNestEvery = 15;       // steps between looks round
constexpr float kNestSpread = 10.0f;  // metres round the nest its people stand in

float nestCentre(int cell) { return static_cast<float>(cell) + 0.5f; }

}  // namespace

NestSystem::NestSystem(Sim& sim, uint64_t seed) : sim_(sim), seed_(seed) {
    const DefDatabase& defs = *sim.defs_;
    for (const DefId id : defs.idsOfKind("Factions")) {
        const Def& f = defs.get(id);
        if (!f.has("nests")) {
            continue;
        }
        bool here = f.count("biomes") == 0;
        for (size_t i = 0; i < f.count("biomes"); ++i) {
            here = here || f.textAt("biomes", i) == sim.biome();
        }
        if (!here) {
            continue;
        }
        people_ = &f;
        faction_ = f.defName();
        for (size_t i = 0; i < f.count("guardKinds"); ++i) {
            kinds_.push_back(f.textAt("guardKinds", i));
        }
        flockMin_ = std::max(1, static_cast<int>(f.number("nests.flockMin", flockMin_)));
        flockMax_ = std::max(flockMin_, static_cast<int>(f.number("nests.flockMax", flockMax_)));
        wakeRange_ = static_cast<float>(f.number("nests.wakeRange", static_cast<double>(wakeRange_)));
        quietSeconds_ = static_cast<float>(f.number("nests.quietSeconds", static_cast<double>(quietSeconds_)));
        growDays_ = std::max(0.1f, static_cast<float>(f.number("nests.growDays", static_cast<double>(growDays_))));
        freeReach_ = static_cast<float>(f.number("nests.freeReach", static_cast<double>(freeReach_)));
        break;
    }
}

void NestSystem::place(CellPos cell, float radius) {
    if (people_ == nullptr || kinds_.empty() || !sim_.map_.inBounds(cell)) {
        return;
    }
    Nest nest;
    nest.id = static_cast<uint32_t>(nests_.size()) + 1;
    nest.cell = cell;
    nest.radius = radius;
    nest.z = sim_.map_.heightAt(nestCentre(cell.x), nestCentre(cell.y), cell.level);
    nest.home = flockMin_ + static_cast<int>(splitMix64(seed_ ^ (static_cast<uint64_t>(nest.id) * 0x9E3779B97F4A7C15ULL)) %
                                             static_cast<uint64_t>(flockMax_ - flockMin_ + 1));
    nests_.push_back(std::move(nest));
}

bool NestSystem::threatened(const Nest& nest) const {
    const entt::registry& reg = sim_.things_->registry();
    const float x = nestCentre(nest.cell.x);
    const float y = nestCentre(nest.cell.y);
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || std::hypot(pos.x - x, pos.y - y) > wakeRange_ || sim_.health_->incapacitated(e) ||
            sim_.fighters_->factionOf(e) != kPlayerFaction || holds(e)) {
            continue;
        }
        const Flight* wing = reg.try_get<Flight>(e);
        const float z = sim_.map_.heightAt(pos.x, pos.y, pos.level) + (wing != nullptr && wing->phase != FlightPhase::Ground ? wing->lift : 0.0f);
        if (std::fabs(z - nest.z) <= wakeRange_) {
            return true;
        }
    }
    return false;
}

// Free cells round the nest, those nearest first, no two side by side.
std::vector<CellPos> NestSystem::cellsOf(const Nest& nest, size_t count) const {
    const int reach = static_cast<int>(kNestSpread);
    std::vector<std::pair<int, CellPos>> found;
    const int first = std::max(1, static_cast<int>(nest.radius));
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{nest.cell.x + dx, nest.cell.y + dy, nest.cell.level};
            const int d = dx * dx + dy * dy;
            if (((dx + dy) & 1) == 0 && d <= reach * reach && d >= first * first && sim_.map_.walkable(c) && sim_.map_.obstacleDm(c) == 0) {
                found.emplace_back(d, c);
            }
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<CellPos> out;
    for (size_t i = 0; i < found.size() && out.size() < count; ++i) {
        out.push_back(found[i].second);
    }
    return out;
}

void NestSystem::rouse(Nest& nest) {
    if (nest.home <= 0) {
        return;
    }
    const std::vector<CellPos> cells = cellsOf(nest, static_cast<size_t>(nest.home));
    for (const CellPos cell : cells) {
        const std::string& kind = kinds_[sim_.rng_.below(static_cast<uint32_t>(kinds_.size()))];
        const Entity pawn = sim_.raids_->makeKeeper(faction_, kind, cell);
        if (pawn == kNoEntity) {
            break;
        }
        --nest.home;
        Fighter& f = sim_.fighters_->enlist(pawn, "nest");
        f.mode = FightMode::Fight;
        f.advances = true;
        f.alert = Alert::Alerted;
        f.hasGoal = true;
        f.goal = nest.cell;
        f.anchor = nest.cell;
        f.leash = wakeRange_ * 1.5f;
        sim_.fighters_->replan(pawn);
        nest.out.push_back(pawn);
    }
    if (!nest.out.empty()) {
        say("roused", nest, nest.out.front());
    }
}

// Nobody has been near for a while: whoever can goes back to it.
void NestSystem::settle(Nest& nest) {
    entt::registry& reg = sim_.things_->registry();
    std::vector<Entity> still;
    for (const Entity e : nest.out) {
        if (!reg.valid(e) || !sim_.things_->spawned(e) || sim_.health_->incapacitated(e)) {
            continue;  // dead or down: she lies where she fell, for whoever comes for her
        }
        const Flight* wing = reg.try_get<Flight>(e);
        const Position& pos = reg.get<Position>(e);
        if ((wing != nullptr && wing->prey != kNoEntity) || std::hypot(pos.x - nestCentre(nest.cell.x), pos.y - nestCentre(nest.cell.y)) > wakeRange_) {
            still.push_back(e);
            continue;
        }
        sim_.raids_->removeForGood(e);
        ++nest.home;
    }
    nest.out = std::move(still);
}

void NestSystem::freeCaptives(Nest& nest, bool guarded) {
    entt::registry& reg = sim_.things_->registry();
    for (size_t i = 0; i < nest.captives.size();) {
        const Entity who = nest.captives[i];
        const bool here = reg.valid(who) && sim_.things_->spawned(who);
        const Health* health = here ? reg.try_get<Health>(who) : nullptr;
        if (!here || health == nullptr || health->dead) {
            nest.captives.erase(nest.captives.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        // Somebody has come for him; nobody is left to stop them (or him).
        bool reached = false;
        const Position& at = reg.get<Position>(who);
        for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)colonist;
            if (e != who && pos.level == at.level && std::hypot(pos.x - at.x, pos.y - at.y) <= freeReach_ &&
                sim_.fighters_->factionOf(e) == kPlayerFaction && !sim_.health_->incapacitated(e) && !aloftNow(reg, e)) {
                reached = true;
                break;
            }
        }
        if (guarded || !(reached || (nest.home == 0 && !health->downed))) {
            ++i;
            continue;
        }
        std::string ignored;
        reg.remove<Visitor>(who);
        sim_.fighters_->setFaction(who, kPlayerFaction, ignored);
        nest.captives.erase(nest.captives.begin() + static_cast<std::ptrdiff_t>(i));
        say("freed", nest, who);
    }
}

void NestSystem::step() {
    if (nests_.empty() || sim_.time_.steps % kNestEvery != 0) {
        return;
    }
    entt::registry& reg = sim_.things_->registry();
    const int64_t now = sim_.time_.steps;
    const auto stepsOf = [](float seconds) { return static_cast<int64_t>(std::lround(seconds * static_cast<float>(kStepsPerRealSecondAt1x))); };
    for (Nest& nest : nests_) {
        if (threatened(nest)) {
            nest.nearAt = now;
            rouse(nest);
        } else if (!nest.out.empty() && now - nest.nearAt > stepsOf(quietSeconds_)) {
            settle(nest);
        }
        std::erase_if(nest.out, [&](Entity e) { return !reg.valid(e); });
        bool guarded = false;
        for (const Entity e : nest.out) {
            guarded = guarded || (sim_.things_->spawned(e) && !sim_.health_->incapacitated(e));
        }
        freeCaptives(nest, guarded);
        // The young grow up, others join: a beaten flock comes back in time.
        const int64_t day = sim_.time_.seconds;
        if (nest.home + static_cast<int>(nest.out.size()) >= flockMax_ || nest.growAt == 0) {
            nest.growAt = day + static_cast<int64_t>(growDays_ * static_cast<float>(kSecondsPerDay));
        } else if (day >= nest.growAt && nest.out.empty()) {
            ++nest.home;
            nest.growAt = 0;
        }
    }
}

bool NestSystem::homeOf(const std::string& faction, CellPos from, CellPos& home) const {
    if (faction != faction_) {
        return false;
    }
    float best = 1.0e9f;
    for (const Nest& nest : nests_) {
        const float d = std::hypot(static_cast<float>(nest.cell.x - from.x), static_cast<float>(nest.cell.y - from.y));
        if (d < best) {
            best = d;
            const std::vector<CellPos> cells = cellsOf(nest, 1);
            home = cells.empty() ? nest.cell : cells.front();
        }
    }
    return best < 1.0e9f;
}

bool NestSystem::keep(const std::string& faction, CellPos home, Entity captive) {
    CellPos cell;
    entt::registry& reg = sim_.things_->registry();
    if (!homeOf(faction, home, cell) || !reg.valid(captive) || !reg.all_of<Colonist, Position>(captive)) {
        return false;
    }
    Nest* best = nullptr;
    for (Nest& nest : nests_) {
        const CellPos a = nest.cell;
        if (best == nullptr || std::hypot(static_cast<float>(a.x - home.x), static_cast<float>(a.y - home.y)) <
                                   std::hypot(static_cast<float>(best->cell.x - home.x), static_cast<float>(best->cell.y - home.y))) {
            best = &nest;
        }
    }
    const std::vector<CellPos> cells = cellsOf(*best, best->captives.size() + 1);
    const CellPos at = cells.empty() ? best->cell : cells.back();
    reg.remove<Held, Thrown, Kidnapped>(captive);
    Position& pos = reg.get<Position>(captive);
    pos.x = nestCentre(at.x);
    pos.y = nestCentre(at.y);
    pos.level = at.level;
    std::string ignored;
    sim_.fighters_->setFaction(captive, kWildFaction, ignored);
    reg.emplace_or_replace<Visitor>(captive);
    Fighter& f = sim_.fighters_->enlist(captive, "held");
    f.mode = FightMode::Flee;  // he keeps to the spot and fights nobody
    f.advances = false;
    f.hasGoal = true;
    f.goal = at;
    f.anchor = at;
    sim_.fighters_->replan(captive);
    best->captives.push_back(captive);
    best->known = true;
    say("captive", *best, captive);
    return true;
}

bool NestSystem::holds(Entity pawn) const {
    for (const Nest& nest : nests_) {
        if (std::find(nest.captives.begin(), nest.captives.end(), pawn) != nest.captives.end()) {
            return true;
        }
    }
    return false;
}

void NestSystem::say(const char* what, const Nest& nest, Entity who) const {
    Event e;
    e.type = EventType::NestNews;
    e.thing = who;
    e.cell = nest.cell;
    e.count = static_cast<int>(nest.id);
    e.message = what;
    if (const Thing* thing = sim_.things_->registry().try_get<Thing>(who)) {
        e.def = thing->def;
    }
    sim_.events_.push_back(std::move(e));
}

void NestSystem::restore(const std::vector<Nest>& saved) {
    if (!saved.empty()) {  // a save from before there were nests keeps the ones the map has
        nests_ = saved;
    }
}

void NestSystem::hashState(StateHasher& h) const {
    for (const Nest& nest : nests_) {
        h.add(static_cast<uint64_t>(nest.id));
        h.add(nest.home);
        for (const Entity e : nest.out) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
        for (const Entity e : nest.captives) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
        h.add(nest.nearAt);
        h.add(nest.growAt);
        h.add(nest.known);
    }
}

}  // namespace colony
