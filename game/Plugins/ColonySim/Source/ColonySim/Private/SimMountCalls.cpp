// The player's own mounts, the Sim's side (docs/design/mount-calls.md): which they are, on which map their body is, calling,
// sending away, and the wait when one dies. MountCalls.cpp has the ways they come and go.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Riding.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kOwnLookEvery = 10;  // steps between looks at where they are and how

// "Bess" or "your horse".
std::string ownName(const DefDatabase& defs, const CallRecord& r) {
    const Def* def = defs.find("Things", r.def);
    return !r.name.empty() ? r.name : "your " + (def != nullptr ? def->label() : std::string("mount"));
}

int ownSeconds(int64_t steps) { return static_cast<int>((std::max<int64_t>(0, steps) + kStepsPerRealSecondAt1x - 1) / kStepsPerRealSecondAt1x); }

// "9 minutes", "40 seconds".
std::string ownWait(int64_t steps) {
    const int64_t seconds = (steps + kStepsPerRealSecondAt1x - 1) / kStepsPerRealSecondAt1x;
    const int64_t minutes = (seconds + 59) / 60;
    return seconds > 90 ? std::to_string(minutes) + " minutes" : std::to_string(std::max<int64_t>(1, seconds)) + " seconds";
}

// How well an animal is, 1 unhurt: the mean of its body's zones, or its wounds against its size, and its blood.
float ownAnimalHealth(const Sim& sim, Entity animal) {
    const Health& health = sim.things().registry().get<Health>(animal);
    const size_t zones = sim.health().zoneNames(animal).size();
    float share = 1.0f;
    if (zones > 0) {
        float sum = 0.0f;
        for (size_t z = 0; z < zones; ++z) {
            sum += sim.health().zoneHealth(animal, static_cast<int>(z));
        }
        share = sum / static_cast<float>(zones);
    } else {
        float hurt = 0.0f;
        for (const Injury& injury : health.injuries) {
            hurt += injury.severity;
        }
        const double scale = sim.defs().get(sim.things().registry().get<Thing>(animal).def).number("race.baseHealthScale", 1.0);
        share = 1.0f - hurt / static_cast<float>(40.0 * std::max(0.1, scale));
    }
    return std::clamp(std::min(share, 1.0f - health.bloodLoss), 0.0f, 1.0f);
}

// All of it on the colony's own list: the player hears that one whichever map they look at.
void ownTell(std::vector<Event>& events, uint32_t mount, int what, Entity caller, Entity animal, std::string message) {
    Event e;
    e.type = EventType::MountCall;
    e.thing = caller;
    e.target = animal;
    e.count = static_cast<int>(mount);
    e.part = what;
    e.message = std::move(message);
    events.push_back(std::move(e));
}

}  // namespace

// ---- Who and where -----------------------------------------------------------------------------

Sim::Traveller Sim::mountCaller() {
    Traveller t{this, world_ != nullptr ? world_->startTile() : -1, controlledPawn()};
    for (OtherMap& m : otherMaps_) {
        if (t.pawn == kNoEntity) {
            t = Traveller{m.sim.get(), m.tile, m.sim->controlledPawn()};
        }
    }
    return t;
}

Sim::OwnBody Sim::riddenBody(const Traveller& t) {
    OwnBody body;
    const Rider* rider = t.pawn != kNoEntity ? t.from->riding_->of(t.pawn) : nullptr;
    if (rider == nullptr || rider->seat != 0) {
        return body;
    }
    const Aircraft* craft = rider->mount == kNoEntity ? t.from->aircraft_->find(rider->craft) : nullptr;
    const Thing* thing = rider->mount != kNoEntity && t.from->things_->exists(rider->mount) ? t.from->things_->registry().try_get<Thing>(rider->mount) : nullptr;
    const DefId def = craft != nullptr ? craft->def : thing != nullptr ? thing->def : DefId{};
    if (def.valid() && MountCallSystem::callable(defs_->get(def))) {
        body.on = t.from;
        body.tile = t.tile;
        body.animal = rider->mount;
        body.craft = craft != nullptr ? craft->id : 0;
        readBody(body);
    }
    return body;
}

void Sim::readBody(OwnBody& body) const {
    const Sim& on = *body.on;
    const entt::registry& reg = on.things_->registry();
    if (body.animal != kNoEntity) {
        body.dead = reg.get<Health>(body.animal).dead;
        body.offMap = !on.things_->spawned(body.animal);
        body.hp = ownAnimalHealth(on, body.animal);
        body.ridden = reg.all_of<Mount>(body.animal) && !reg.all_of<Called>(body.animal);
        return;
    }
    const Aircraft& a = *on.aircraft_->find(body.craft);
    const AircraftSpec* spec = on.aircraft_->spec(a.def);
    body.dead = a.phase == AircraftPhase::Wreck || a.phase == AircraftPhase::Crashing;
    body.ridden = a.rider != kNoEntity;
    for (const auto [e, rider] : reg.view<const Rider>().each()) {
        (void)e;
        body.ridden = body.ridden || rider.craft == a.id;
    }
    body.hp = spec != nullptr && spec->maxHp > 0.0f ? std::clamp(a.hp / spec->maxHp, 0.0f, 1.0f) : 1.0f;
}

Sim::OwnBody Sim::ownBody(uint32_t mount) {
    OwnBody body;
    const CallRecord* const r = mountCalls_->state().find(mount);
    if (r == nullptr) {
        return body;
    }
    const auto look = [&](Sim& on, int tile) {
        entt::registry& reg = on.things_->registry();
        for (const auto [e, own] : reg.view<const OwnMount>().each()) {
            if (body.on == nullptr && own.mount == mount && !own.former && own.serial == r->serial && reg.all_of<Animal, Health>(e)) {
                body.on = &on;
                body.animal = e;
            }
        }
        for (const Aircraft& a : on.aircraft_->all()) {
            if (body.on == nullptr && a.own.mount == mount && !a.own.former && a.own.serial == r->serial) {
                body.on = &on;
                body.craft = a.id;
            }
        }
        if (body.on == &on) {
            body.tile = tile;
            readBody(body);
        }
    };
    look(*this, world_ != nullptr ? world_->startTile() : -1);
    for (OtherMap& m : otherMaps_) {
        if (body.on == nullptr) {
            look(*m.sim, m.tile);
        }
    }
    return body;
}

// ---- Theirs, gone and kept -----------------------------------------------------------------------

std::string Sim::whyNotMine(const OwnBody& body) const {
    if (body.animal != kNoEntity) {
        const entt::registry& reg = body.on->things_->registry();
        const Animal* a = body.on->things_->exists(body.animal) ? reg.try_get<Animal>(body.animal) : nullptr;
        if (a == nullptr || !reg.all_of<Thing, Health>(body.animal) || body.on->riding_->spec(reg.get<Thing>(body.animal).def) == nullptr) {
            return "nobody can ride that";
        }
        if (reg.all_of<OwnMount>(body.animal) && !reg.get<OwnMount>(body.animal).former) {
            return "that is one of your mounts already";
        }
        if (reg.get<Health>(body.animal).dead) {
            return "it is dead";
        }
        if (a->wild || body.on->fighters_->factionOf(body.animal) != kPlayerFaction) {
            return "it isn't tame: only the colony's own animals come when called";
        }
        if (!body.on->animals_->isAdult(body.animal)) {
            return "it is too young to ride";
        }
        return std::string();
    }
    const Aircraft* a = body.on->aircraft_->find(body.craft);
    if (a == nullptr || !MountCallSystem::callable(defs_->get(a->def))) {
        return "only a motorcycle comes when called";
    }
    if (a->own.mount != 0 && !a->own.former) {
        return "that is one of your mounts already";
    }
    if (a->phase == AircraftPhase::Wreck || a->phase == AircraftPhase::Crashing) {
        return "it is wrecked";
    }
    return a->faction != kPlayerFaction ? "it isn't the colony's" : std::string();
}

uint32_t Sim::claimMount(const OwnBody& body) {
    MountCallState& state = mountCalls_->state();
    CallRecord r;
    r.id = state.nextId++;
    r.serial = 1;
    r.out = true;
    r.tile = body.tile;
    r.hp = body.hp;
    OwnMount own;
    own.mount = r.id;
    own.serial = r.serial;
    Sim& on = *body.on;
    if (body.animal != kNoEntity) {
        entt::registry& reg = on.things_->registry();
        r.def = defs_->get(reg.get<Thing>(body.animal).def).defName();
        const AnimalCare* care = on.husbandry_->care(body.animal);
        r.name = care != nullptr ? care->name : std::string();
        const OwnMount* before = reg.try_get<OwnMount>(body.animal);
        r.look = before != nullptr && before->look != 0 ? before->look : on.animals_->lookSalt(body.animal);
        r.female = on.breeding_->sexOf(body.animal) == AnimalSex::Female;
        r.bornAt = reg.get<Animal>(body.animal).bornAt;
        own.look = r.look;
        own.female = r.female;
        reg.emplace_or_replace<OwnMount>(body.animal, own);
        std::string ignored;
        on.husbandry_->markSlaughter(body.animal, false, ignored);
    } else {
        const Aircraft& a = *on.aircraft_->find(body.craft);
        r.def = defs_->get(a.def).defName();
        r.fuel = a.fuel;
        on.aircraft_->setOwn(body.craft, own, kPlayerFaction);
    }
    const uint32_t id = r.id;
    state.records.push_back(std::move(r));
    return id;
}

// Only an animal or a machine again, though nothing is ever got out of it.
void Sim::forgetMount(uint32_t mount, const OwnBody& body) {
    MountCallState& state = mountCalls_->state();
    if (body.on != nullptr) {
        body.on->mountCalls_->stop(mount);
        if (body.animal != kNoEntity) {
            body.on->things_->registry().get<OwnMount>(body.animal).former = true;
        } else {
            const Aircraft& a = *body.on->aircraft_->find(body.craft);
            OwnMount own = a.own;
            own.former = true;
            body.on->aircraft_->setOwn(body.craft, own, a.faction);
        }
    }
    std::erase_if(state.records, [&](const CallRecord& r) { return r.id == mount; });
    if (state.last == mount) {
        state.last = state.records.empty() ? 0 : state.records.front().id;
    }
}

void Sim::mountGone(CallRecord& r, const OwnBody& body) {
    MountCallState& state = mountCalls_->state();
    if (body.on != nullptr) {
        body.on->mountCalls_->stop(r.id);
        if (body.animal != kNoEntity) {
            body.on->things_->registry().get<OwnMount>(body.animal).former = true;
        } else {
            const Aircraft& a = *body.on->aircraft_->find(body.craft);
            OwnMount own = a.own;
            own.former = true;
            body.on->aircraft_->setOwn(body.craft, own, a.faction);
        }
    }
    const int64_t wait = std::llround(mountCalls_->rules().respawnSeconds * static_cast<float>(kStepsPerRealSecondAt1x));
    r.out = false;
    r.lost = true;
    r.tile = -1;
    r.hp = 1.0f;
    r.fuel = -1.0f;
    r.readyAt = 0;
    state.readyAt = time_.steps + wait;
    state.lostName = ownName(*defs_, r);
    ownTell(events_, r.id, 5, kNoEntity, body.animal,
            state.lostName + (body.craft != 0 ? " is wrecked" : " is dead") + ": no mount can be called for " + ownWait(wait));
}

void Sim::putMountAway(CallRecord& r, const OwnBody& body) {
    body.on->mountCalls_->stop(r.id);
    r.hp = body.hp;
    if (body.animal != kNoEntity) {
        const AnimalCare* care = body.on->husbandry_->care(body.animal);
        r.name = care != nullptr ? care->name : r.name;
        body.on->jobs_->forget(body.animal);
        body.on->things_->destroy(body.animal);
    } else {
        r.fuel = body.on->aircraft_->find(body.craft)->fuel;
        body.on->aircraft_->takeAway(body.craft);
    }
    r.out = false;
    r.lost = false;
    r.tile = -1;
    if (r.hp < mountCalls_->rules().restBelow) {  // it gets well where it is, in its share of the wait for a dead one
        r.readyAt = time_.steps + std::llround((1.0f - r.hp) * mountCalls_->rules().respawnSeconds * static_cast<float>(kStepsPerRealSecondAt1x));
        r.hp = 1.0f;
    }
}

// Its body at the beginning of the way: the same one from wherever it was, wounds and all, or another.
bool Sim::bringMount(CallRecord& r, OwnBody& body, const Traveller& to, const std::vector<std::pair<float, float>>& way) {
    const auto [x, y] = way.front();
    float hx = way[1].first - x;
    float hy = way[1].second - y;
    const float len = std::sqrt(hx * hx + hy * hy);
    hx = len > 1.0e-3f ? hx / len : 1.0f;
    hy = len > 1.0e-3f ? hy / len : 0.0f;
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    const DefId def = defs_->idOf("Things", r.def);
    entt::registry& reg = to.from->things_->registry();
    if (body.on != nullptr) {
        body.on->mountCalls_->stop(r.id);
    }
    if (def.valid() && to.from->aircraft_->spec(def) != nullptr) {
        const float yaw = std::atan2(hy, hx);
        if (body.on != nullptr && body.on != to.from) {
            const Aircraft craft = *body.on->aircraft_->find(body.craft);
            body.on->aircraft_->takeAway(body.craft);
            body.craft = to.from->aircraft_->bringOver(craft);
        } else if (body.on == nullptr) {
            std::string error;
            if (!def.valid() || !to.from->aircraft_->spawn(def, x, y, yaw, kPlayerFaction, body.craft, error)) {
                return false;
            }
            const float most = to.from->aircraft_->spec(def)->maxHp;
            to.from->aircraft_->setCondition(body.craft, most * std::clamp(r.hp, 0.2f, 1.0f), r.fuel);
            OwnMount own;
            own.mount = r.id;
            own.serial = ++r.serial;
            to.from->aircraft_->setOwn(body.craft, own, kPlayerFaction);
        }
        to.from->aircraft_->place(body.craft, x, y, yaw);
    } else {
        if (body.on != nullptr && body.on != to.from) {
            CellPos at;
            std::string error;
            const std::vector<Entity> came = bringAcross(body.tile, {body.animal}, to.tile, cell, at, error);
            if (came.empty()) {
                return false;
            }
            body.animal = came.front();
        } else if (body.on == nullptr) {
            body.animal = def.valid() ? to.from->things_->spawn(def, cell) : kNoEntity;
            if (body.animal == kNoEntity) {
                return false;
            }
            if (r.lost || r.bornAt == 0) {
                r.bornAt = reg.get<Animal>(body.animal).bornAt + time_.seconds;  // another, just grown up
            }
            reg.get<Animal>(body.animal).bornAt = r.bornAt;
            OwnMount own;
            own.mount = r.id;
            own.serial = ++r.serial;
            own.look = r.look;
            own.female = r.female;
            reg.emplace_or_replace<OwnMount>(body.animal, own);
        }
        to.from->jobs_->forget(body.animal);
        Position& pos = reg.get<Position>(body.animal);
        pos.x = x;
        pos.y = y;
        pos.level = 0;
        if (Posture* posture = reg.try_get<Posture>(body.animal)) {
            posture->facingX = hx;
            posture->facingY = hy;
        }
        reg.emplace_or_replace<Saddled>(body.animal);
        to.from->husbandry_->settleOwn(body.animal, r.name);
    }
    body.on = to.from;
    body.tile = to.tile;
    r.out = true;
    r.lost = false;
    r.tile = to.tile;
    return true;
}

// ---- The command -------------------------------------------------------------------------------

bool Sim::callMount(const MountCallCommand& command, std::string& error) {
    if (settings_.world.visit) {
        error = "only the colony's game knows your mounts";
        return false;
    }
    if (!std::isfinite(command.viewX) || !std::isfinite(command.viewY)) {
        error = "there is no such mount to call";
        return false;
    }
    MountCallState& state = mountCalls_->state();
    const Traveller t = mountCaller();
    const bool named = command.mount != 0 || command.animal != kNoEntity || command.craft != 0;
    // One that isn't theirs yet: it becomes one, if what is asked of it works out.
    uint32_t mount = command.mount;
    bool fresh = false;
    if (mount == 0 && named) {
        OwnBody body;
        body.tile = command.tile;
        body.animal = command.animal;
        body.craft = command.animal != kNoEntity ? 0 : command.craft;
        body.on = world_ == nullptr || command.tile < 0 || command.tile == world_->startTile() ? this : otherMap(command.tile);
        if (body.on == nullptr) {
            error = "that map isn't there any more";
            return false;
        }
        if (error = whyNotMine(body); !error.empty()) {
            return false;
        }
        readBody(body);
        mount = claimMount(body);
        fresh = true;
    } else if (!named && t.pawn != kNoEntity) {
        const OwnBody under = riddenBody(t);  // the key, on something that isn't theirs yet or isn't the last one
        if (under.on != nullptr && command.action != MountCallAction::SendAway) {
            if (whyNotMine(under).empty()) {
                state.last = claimMount(under);
                ownTell(events_, state.last, 4, t.pawn, under.animal, ownName(*defs_, *state.find(state.last)) + " is one of your mounts now: it comes when you call");
                return true;
            }
        }
        mount = state.find(state.last) != nullptr ? state.last : state.records.empty() ? 0 : state.records.front().id;
    } else if (!named) {
        mount = state.last;
    }
    if (state.find(mount) == nullptr) {
        error = named ? "that is none of your mounts" : "you have no mount to call yet: ride a tame animal or a motorcycle, or pick one in the Mounts tab";
        return false;
    }
    bool ok = true;
    if (command.action == MountCallAction::Pick) {
        state.last = mount;
    } else if (command.action == MountCallAction::Forget) {
        const OwnBody body = ownBody(mount);
        if (state.find(mount)->out && body.on == nullptr) {
            error = "it is on a map nobody is on: call it here first";
            return false;
        }
        if (!state.find(mount)->out && !state.find(mount)->lost) {
            error = "it is away: call it here first, so it has somewhere to stay";
            return false;
        }
        forgetMount(mount, body);
        return true;
    } else {
        ok = callOne(mount, command, t, error);
    }
    if (fresh && !ok) {
        // As it was before.
        const OwnBody body = ownBody(mount);
        if (body.on != nullptr && body.animal != kNoEntity) {
            body.on->things_->registry().remove<OwnMount>(body.animal);
        } else if (body.on != nullptr) {
            body.on->aircraft_->setOwn(body.craft, OwnMount{}, kPlayerFaction);
        }
        std::erase_if(state.records, [&](const CallRecord& r) { return r.id == mount; });
    } else if (fresh) {
        ownTell(events_, mount, 4, t.pawn, ownBody(mount).animal, ownName(*defs_, *state.find(mount)) + " is one of your mounts now");
    }
    return ok;
}

bool Sim::callOne(uint32_t mount, const MountCallCommand& command, const Traveller& t, std::string& error) {
    if (t.pawn == kNoEntity || !t.from->things_->spawned(t.pawn)) {
        error = "take control of a colonist first: your mount comes to them";
        return false;
    }
    MountCallState& state = mountCalls_->state();
    const entt::registry& reg = t.from->things_->registry();
    const Position at = reg.get<Position>(t.pawn);
    if (command.action == MountCallAction::Call && (t.from->riding_->of(t.pawn) != nullptr || t.from->aircraft_->ridden(t.pawn) != nullptr)) {
        error = "you are riding already: get off first";
        return false;
    }
    const bool tap = command.mount == 0 && command.animal == kNoEntity && command.craft == 0;
    CallRecord& r = *state.find(mount);
    const std::string who = ownName(*defs_, r);
    OwnBody body = ownBody(mount);
    const bool here = body.on == t.from;
    float x = 0.0f;
    float y = 0.0f;
    if (here && !body.offMap) {
        if (body.animal != kNoEntity) {
            x = reg.get<Position>(body.animal).x;
            y = reg.get<Position>(body.animal).y;
        } else {
            x = body.on->aircraft_->find(body.craft)->x;
            y = body.on->aircraft_->find(body.craft)->y;
        }
    }
    const float away = std::hypot(x - at.x, y - at.y);
    const CallRun* run = here ? t.from->mountCalls_->run(mount) : nullptr;
    const DefId def = defs_->idOf("Things", r.def);
    const bool machine = def.valid() && aircraft_->spec(def) != nullptr;
    const bool lies = body.on != nullptr && (machine ? body.on->aircraft_->find(body.craft)->phase == AircraftPhase::Overturned
                                                     : body.on->health_->incapacitated(body.animal));
    const MountCallRules& rules = mountCalls_->rules();
    if (body.on != nullptr && !body.dead) {
        if (body.ridden) {
            error = "somebody is riding " + who;
            return false;
        }
        if (body.offMap) {
            error = who + " is on the road with a caravan";
            return false;
        }
        if (lies && !machine) {
            error = who + " is lying hurt and can't come: it needs a doctor";
            return false;
        }
    }
    const bool beside = here && !body.dead && run == nullptr && away <= rules.besideM;
    CallRun next;
    next.mount = mount;
    next.animal = body.animal;
    next.craft = body.craft;
    next.caller = t.pawn;
    if (command.action == MountCallAction::SendAway || (tap && beside && !lies)) {
        if (body.on == nullptr || body.dead) {
            error = who + " isn't here";
            return false;
        }
        if (run != nullptr && run->leaving) {
            return true;
        }
        next.leaving = true;
        if (!here || lies || !t.from->mountCalls_->wayOut(machine, def, t.pawn, x, y, next.way)) {
            if (here && t.from->mountCalls_->sees(t.pawn, x, y)) {
                error = lies ? who + " is lying on its side: tip it back first" : "there is nowhere for " + who + " to go from here";
                return false;
            }
            putMountAway(r, body);
            return true;
        }
        t.from->mountCalls_->start(std::move(next));
        ownTell(events_, mount, 3, t.pawn, body.animal, std::string());
        return true;
    }
    // Where it can't come to.
    if (t.from->health_->incapacitated(t.pawn)) {
        error = "you can't call anything lying there";
        return false;
    }
    if (aloftNow(reg, t.pawn)) {
        error = "come down to the ground first";
        return false;
    }
    const CellPos cell = cellOf(at);
    if (t.from->shipDeck() != nullptr) {
        error = who + " can't come aboard a ship";
        return false;
    }
    if (at.level != 0 || !t.from->map_.inBounds(cell) || t.from->map_.roof(cell) != Roof::None) {
        error = at.level != 0 ? who + " can't get to you up or down there: go out onto open ground"
                              : t.from->map_.inBounds(cell) ? who + " can't come under a roof: go outside first" : "you are too near the edge of this map";
        return false;
    }
    if (body.dead) {
        mountGone(r, body);  // it died this moment
    }
    if (state.readyAt > time_.steps) {
        error = state.lostName + " is gone: you can call a mount again in " + ownWait(state.readyAt - time_.steps);
        return false;
    }
    if (body.on == nullptr && r.readyAt > time_.steps) {
        error = who + (machine ? " is being mended: " : " is getting well: ") + ownWait(r.readyAt - time_.steps) + " more";
        return false;
    }
    if (run != nullptr && !run->leaving) {
        error = who + " is on its way already";
        return false;
    }
    if (beside && !lies) {
        error = who + " is right beside you";
        return false;
    }
    state.last = mount;
    // From where it is, when that is near; else from out of sight nearby.
    bool found = here && !lies && away <= rules.nearM && t.from->mountCalls_->wayFrom(machine, def, t.pawn, x, y, next.way);
    if (!found) {
        if (here && away <= rules.nearM && t.from->mountCalls_->sees(t.pawn, x, y)) {
            error = lies ? who + " is lying on its side: tip it back first" : "there is no way from where " + who + " is to you";
            return false;
        }
        if (!t.from->mountCalls_->wayIn(machine, def, t.pawn, command.viewX, command.viewY, next.way)) {
            error = "there is no way for " + who + " to get to you here";
            return false;
        }
        if (!bringMount(r, body, t, next.way)) {
            error = who + " can't come just now";
            return false;
        }
        next.animal = body.animal;
        next.craft = body.craft;
    }
    t.from->mountCalls_->start(std::move(next));
    ownTell(events_, mount, 0, t.pawn, body.animal, std::string());
    return true;
}

// ---- Every step --------------------------------------------------------------------------------

void Sim::stepMountCalls() {
    if (settings_.world.visit) {
        return;  // another map: the colony's sim looks after them
    }
    const auto putAway = [&](Sim& on) {
        for (const uint32_t mount : on.mountsGone_) {
            if (const OwnBody body = ownBody(mount); body.on == &on && !body.ridden && !body.dead) {
                putMountAway(*mountCalls_->state().find(mount), body);
            }
        }
        on.mountsGone_.clear();
    };
    putAway(*this);
    for (OtherMap& m : otherMaps_) {
        putAway(*m.sim);
    }
    MountCallState& state = mountCalls_->state();
    if (time_.steps % kOwnLookEvery != 0) {
        return;
    }
    const Traveller t = mountCaller();
    // The first of its kind the player rides is theirs.
    if (const OwnBody under = riddenBody(t); under.on != nullptr) {
        const OwnMount* own = under.animal != kNoEntity ? under.on->things_->registry().try_get<OwnMount>(under.animal) : &under.on->aircraft_->find(under.craft)->own;
        const DefId def = under.animal != kNoEntity ? under.on->things_->registry().get<Thing>(under.animal).def : under.on->aircraft_->find(under.craft)->def;
        const bool known = std::any_of(state.records.begin(), state.records.end(), [&](const CallRecord& r) { return r.def == defs_->get(def).defName(); });
        if (own != nullptr && own->mount != 0 && !own->former) {
            state.last = own->mount;
        } else if (!known && own == nullptr && whyNotMine(under).empty()) {
            state.last = claimMount(under);
            ownTell(events_, state.last, 4, t.pawn, under.animal, ownName(*defs_, state.records.back()) + " is one of your mounts now: it comes when you call");
        } else if (!known && under.animal == kNoEntity && own->mount == 0 && whyNotMine(under).empty()) {
            state.last = claimMount(under);
            ownTell(events_, state.last, 4, t.pawn, kNoEntity, ownName(*defs_, state.records.back()) + " is one of your mounts now: it comes when you call");
        }
    }
    for (CallRecord& r : state.records) {
        // One left on a map that slept since, while another came: it goes.
        const auto stale = [&](Sim& on) {
            std::vector<Entity> old;
            for (const auto [e, own] : on.things_->registry().view<const OwnMount>().each()) {
                if (own.mount == r.id && !own.former && own.serial != r.serial && on.things_->spawned(e) && !on.things_->registry().all_of<Mount>(e)) {
                    old.push_back(e);
                }
            }
            std::sort(old.begin(), old.end());
            for (const Entity e : old) {
                on.jobs_->forget(e);
                on.things_->destroy(e);
            }
            std::vector<uint32_t> machines;
            for (const Aircraft& a : on.aircraft_->all()) {
                if (a.own.mount == r.id && !a.own.former && a.own.serial != r.serial && a.rider == kNoEntity) {
                    machines.push_back(a.id);
                }
            }
            for (const uint32_t id : machines) {
                on.aircraft_->takeAway(id);
            }
        };
        stale(*this);
        for (OtherMap& m : otherMaps_) {
            stale(*m.sim);
        }
        if (!r.out) {
            continue;
        }
        const OwnBody body = ownBody(r.id);
        if (body.on == nullptr) {
            const bool asleep = r.tile >= 0 && world_ != nullptr && r.tile != world_->startTile() && otherMap(r.tile) == nullptr;
            if (!asleep) {
                mountGone(r, body);
            }
            continue;
        }
        if (body.dead) {
            mountGone(r, body);
            continue;
        }
        r.tile = body.tile;
        r.hp = body.hp;
        if (body.craft != 0) {
            r.fuel = body.on->aircraft_->find(body.craft)->fuel;
        } else if (const AnimalCare* care = body.on->husbandry_->care(body.animal)) {
            r.name = care->name;
        }
    }
}

std::vector<CallView> Sim::mountCalls() const {
    std::vector<CallView> out;
    Sim& self = const_cast<Sim&>(*this);  // looking changes nothing
    const MountCallState& state = mountCalls_->state();
    const Traveller t = self.mountCaller();
    const Position* const at = t.pawn != kNoEntity && t.from->things_->spawned(t.pawn) ? t.from->things_->registry().try_get<Position>(t.pawn) : nullptr;
    const int cooling = ownSeconds(state.readyAt - time_.steps);
    const auto place = [&](CallView& v, const OwnBody& body) {
        v.tile = body.tile;
        v.animal = body.animal;
        v.craft = body.craft;
        v.hp = body.hp;
        const bool lies = body.animal != kNoEntity && body.on->health_->incapacitated(body.animal);
        const CallRun* run = body.on->mountCalls_->runOf(body.animal, body.craft);
        v.state = body.ridden                              ? CallState::Ridden
                  : run != nullptr && run->mount != 0      ? (run->leaving ? CallState::Leaving : CallState::Coming)
                  : lies                                   ? CallState::Hurt
                  : body.on == t.from && !body.offMap      ? CallState::Here
                                                           : CallState::Away;
        if (at != nullptr && body.on == t.from && !body.offMap) {
            const Position* its = body.animal != kNoEntity ? &body.on->things_->registry().get<Position>(body.animal) : nullptr;
            const Aircraft* craft = body.animal == kNoEntity ? body.on->aircraft_->find(body.craft) : nullptr;
            v.metres = std::hypot((its != nullptr ? its->x : craft->x) - at->x, (its != nullptr ? its->y : craft->y) - at->y);
        }
    };
    for (const CallRecord& r : state.records) {
        CallView v;
        v.id = r.id;
        v.def = defs_->idOf("Things", r.def);
        v.kind = v.def.valid() ? defs_->get(v.def).label() : r.def;
        v.label = r.name.empty() ? v.kind : r.name;
        v.female = r.female;
        v.hp = r.hp;
        v.last = state.last == r.id;
        v.waitSeconds = cooling;
        if (const OwnBody body = self.ownBody(r.id); body.on != nullptr) {
            place(v, body);
        } else {
            const int rest = ownSeconds(r.readyAt - time_.steps);
            v.waitSeconds = std::max(cooling, rest);
            v.state = r.lost && cooling > 0 ? CallState::Dead : rest > 0 ? CallState::Resting : CallState::Away;
        }
        out.push_back(std::move(v));
    }
    const auto others = [&](Sim& on, int tile) {
        const auto add = [&](Entity animal, uint32_t craft, DefId def) {
            OwnBody body;
            body.on = &on;
            body.tile = tile;
            body.animal = animal;
            body.craft = craft;
            if (!whyNotMine(body).empty()) {
                return;
            }
            readBody(body);
            CallView v;
            v.def = def;
            v.kind = defs_->get(def).label();
            const AnimalCare* care = animal != kNoEntity ? on.husbandry_->care(animal) : nullptr;
            v.label = care != nullptr && !care->name.empty() ? care->name : v.kind;
            v.female = animal != kNoEntity && on.breeding_->sexOf(animal) == AnimalSex::Female;
            v.waitSeconds = cooling;
            place(v, body);
            out.push_back(std::move(v));
        };
        std::vector<Entity> tame;
        for (const auto [e, a, thing] : on.things_->registry().view<const Animal, const Thing>().each()) {
            if (!a.wild && on.riding_->spec(thing.def) != nullptr) {
                tame.push_back(e);
            }
        }
        std::sort(tame.begin(), tame.end());
        for (const Entity e : tame) {
            add(e, 0, on.things_->registry().get<Thing>(e).def);
        }
        for (const Aircraft& a : on.aircraft_->all()) {
            if (a.faction == kPlayerFaction && MountCallSystem::callable(defs_->get(a.def))) {
                add(kNoEntity, a.id, a.def);
            }
        }
    };
    others(self, world_ != nullptr ? world_->startTile() : -1);
    for (OtherMap& m : self.otherMaps_) {
        others(*m.sim, m.tile);
    }
    return out;
}

}  // namespace colony
