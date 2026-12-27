// The player's own horse, utahraptor and motorcycle, the Sim's side (docs/design/mount-calls.md): whose they are, on which map
// their body is, calling, sending away, and the wait for another when one dies. MountCalls.cpp has the ways they come and go.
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

const char* ownKindName(int kind) { return kind == static_cast<int>(CallKind::Horse) ? "horse" : kind == static_cast<int>(CallKind::Raptor) ? "utahraptor" : "motorcycle"; }

// "Bess" or "your horse".
std::string ownName(const CallRecord& r, int kind) { return r.name.empty() ? std::string("your ") + ownKindName(kind) : r.name; }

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
void ownTell(std::vector<Event>& events, int kind, int what, Entity caller, Entity animal, std::string message) {
    Event e;
    e.type = EventType::MountCall;
    e.thing = caller;
    e.target = animal;
    e.count = kind;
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

int Sim::riddenKind(const Traveller& t) const {
    const Rider* rider = t.pawn != kNoEntity ? t.from->riding_->of(t.pawn) : nullptr;
    if (rider == nullptr || rider->seat != 0) {
        return -1;
    }
    if (rider->mount != kNoEntity) {
        const Thing* thing = t.from->things_->exists(rider->mount) ? t.from->things_->registry().try_get<Thing>(rider->mount) : nullptr;
        return thing != nullptr ? MountCallSystem::kindOf(defs_->get(thing->def)) : -1;
    }
    const Aircraft* craft = t.from->aircraft_->find(rider->craft);
    return craft != nullptr ? MountCallSystem::kindOf(defs_->get(craft->def)) : -1;
}

Sim::OwnBody Sim::ownBody(int kind) {
    const uint32_t serial = mountCalls_->state().records[static_cast<size_t>(kind)].serial;
    OwnBody body;
    const auto look = [&](Sim& on, int tile) {
        entt::registry& reg = on.things_->registry();
        for (const auto [e, own] : reg.view<const OwnMount>().each()) {
            if (body.on != nullptr || own.kind != kind || own.former || own.serial != serial || !reg.all_of<Animal, Health>(e)) {
                continue;
            }
            body.on = &on;
            body.tile = tile;
            body.animal = e;
            body.dead = reg.get<Health>(e).dead;
            body.offMap = !on.things_->spawned(e);
            body.hp = ownAnimalHealth(on, e);
            const Mount* under = reg.try_get<Mount>(e);
            body.ridden = under != nullptr && !reg.all_of<Called>(e);
        }
        for (const Aircraft& a : on.aircraft_->all()) {
            if (body.on != nullptr || a.own.kind != kind || a.own.former || a.own.serial != serial) {
                continue;
            }
            const AircraftSpec* spec = on.aircraft_->spec(a.def);
            body.on = &on;
            body.tile = tile;
            body.craft = a.id;
            body.dead = a.phase == AircraftPhase::Wreck || a.phase == AircraftPhase::Crashing;
            body.ridden = a.rider != kNoEntity;
            for (const auto [e, rider] : reg.view<const Rider>().each()) {
                body.ridden = body.ridden || rider.craft == a.id;
            }
            body.hp = spec != nullptr && spec->maxHp > 0.0f ? std::clamp(a.hp / spec->maxHp, 0.0f, 1.0f) : 1.0f;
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

void Sim::claimMount(const Traveller& t) {
    const int kind = riddenKind(t);
    CallRecord& r = mountCalls_->state().records[static_cast<size_t>(kind)];
    if (r.owned && r.out) {  // the one before: only a horse again, though nothing is ever got out of it
        if (const OwnBody old = ownBody(kind); old.on != nullptr) {
            old.on->mountCalls_->stop(static_cast<uint8_t>(kind));
            if (old.animal != kNoEntity) {
                old.on->things_->registry().get<OwnMount>(old.animal).former = true;
            } else {
                OwnMount was = old.on->aircraft_->find(old.craft)->own;
                was.former = true;
                old.on->aircraft_->setOwn(old.craft, was, old.on->aircraft_->find(old.craft)->faction);
            }
        }
    }
    const uint32_t serial = r.serial + 1;
    r = CallRecord{};
    r.owned = true;
    r.serial = serial;
    r.out = true;
    r.tile = t.tile;
    OwnMount own;
    own.kind = static_cast<int8_t>(kind);
    own.serial = serial;
    const Rider rider = *t.from->riding_->of(t.pawn);
    if (rider.mount != kNoEntity) {
        entt::registry& reg = t.from->things_->registry();
        r.def = defs_->get(reg.get<Thing>(rider.mount).def).defName();
        const AnimalCare* care = t.from->husbandry_->care(rider.mount);
        r.name = care != nullptr ? care->name : std::string();
        const OwnMount* before = reg.try_get<OwnMount>(rider.mount);
        r.look = before != nullptr && before->look != 0 ? before->look : t.from->animals_->lookSalt(rider.mount);
        r.female = t.from->breeding_->sexOf(rider.mount) == AnimalSex::Female;
        r.bornAt = reg.get<Animal>(rider.mount).bornAt;
        r.hp = ownAnimalHealth(*t.from, rider.mount);
        own.look = r.look;
        own.female = r.female;
        reg.emplace_or_replace<OwnMount>(rider.mount, own);
        std::string ignored;
        t.from->husbandry_->markSlaughter(rider.mount, false, ignored);
    } else {
        r.def = defs_->get(t.from->aircraft_->find(rider.craft)->def).defName();
        t.from->aircraft_->setOwn(rider.craft, own, kPlayerFaction);
    }
    mountCalls_->state().last = static_cast<int8_t>(kind);
    ownTell(events_, kind, 4, t.pawn, rider.mount, std::string("this ") + ownKindName(kind) + " is yours now: it comes when you call");
}

void Sim::mountGone(int kind, const OwnBody& body) {
    CallRecord& r = mountCalls_->state().records[static_cast<size_t>(kind)];
    if (body.on != nullptr) {
        body.on->mountCalls_->stop(static_cast<uint8_t>(kind));
        if (body.animal != kNoEntity) {
            body.on->things_->registry().get<OwnMount>(body.animal).former = true;
        } else {
            const Aircraft* a = body.on->aircraft_->find(body.craft);
            OwnMount own = a->own;
            own.former = true;
            body.on->aircraft_->setOwn(body.craft, own, a->faction);
        }
    }
    const int64_t wait = std::llround(mountCalls_->rules().respawnSeconds * static_cast<float>(kStepsPerRealSecondAt1x));
    const std::string who = ownName(r, kind);
    r.out = false;
    r.lost = true;
    r.tile = -1;
    r.hp = 1.0f;
    r.fuel = -1.0f;
    r.readyAt = time_.steps + wait;
    const bool machine = kind == static_cast<int>(CallKind::Motorcycle);
    ownTell(events_, kind, 5, kNoEntity, body.animal,
            who + (machine ? " is wrecked" : " is dead") + ": you can call another in " + ownWait(wait));
}

void Sim::putMountAway(int kind, const OwnBody& body) {
    CallRecord& r = mountCalls_->state().records[static_cast<size_t>(kind)];
    body.on->mountCalls_->stop(static_cast<uint8_t>(kind));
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
    if (r.hp < mountCalls_->rules().restBelow) {  // it gets well where it is, in its share of what a new one would take
        r.readyAt = time_.steps + std::llround((1.0f - r.hp) * mountCalls_->rules().respawnSeconds * static_cast<float>(kStepsPerRealSecondAt1x));
        r.hp = 1.0f;
    }
}

// Its body at the beginning of the way: the same one from wherever it was, wounds and all, or another.
bool Sim::bringMount(int kind, OwnBody& body, const Traveller& to, const std::vector<std::pair<float, float>>& way) {
    CallRecord& r = mountCalls_->state().records[static_cast<size_t>(kind)];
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
        body.on->mountCalls_->stop(static_cast<uint8_t>(kind));
    }
    if (kind == static_cast<int>(CallKind::Motorcycle)) {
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
            own.kind = static_cast<int8_t>(kind);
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
            own.kind = static_cast<int8_t>(kind);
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
    if (command.kind < -1 || command.kind >= kCallKinds || !std::isfinite(command.viewX) || !std::isfinite(command.viewY)) {
        error = "there is no such mount to call";
        return false;
    }
    const Traveller t = mountCaller();
    if (t.pawn == kNoEntity || !t.from->things_->spawned(t.pawn)) {
        error = "take control of a colonist first: your mount comes to them";
        return false;
    }
    MountCallState& state = mountCalls_->state();
    const entt::registry& reg = t.from->things_->registry();
    const Position at = reg.get<Position>(t.pawn);
    if (t.from->riding_->of(t.pawn) != nullptr || t.from->aircraft_->ridden(t.pawn) != nullptr) {
        const int under = riddenKind(t);
        const OwnBody mine = under >= 0 ? ownBody(under) : OwnBody{};
        const Rider* rider = t.from->riding_->of(t.pawn);
        const bool own = mine.on == t.from && rider != nullptr && (mine.animal != kNoEntity ? mine.animal == rider->mount : mine.craft == rider->craft);
        if (command.action == MountCallAction::Call && under >= 0 && !own && (command.kind < 0 || command.kind == under)) {
            claimMount(t);
            return true;
        }
        error = "you are riding already: get off first";
        return false;
    }
    int kind = command.kind >= 0 ? command.kind : state.last;
    for (int k = 0; command.kind < 0 && k < kCallKinds && (kind < 0 || !state.records[static_cast<size_t>(kind)].owned); ++k) {
        kind = k;
    }
    if (kind < 0 || !state.records[static_cast<size_t>(kind)].owned) {
        error = command.kind < 0 ? "you have no mount to call yet: the first horse, utahraptor or motorcycle you ride is yours"
                                 : std::string("you have no ") + ownKindName(kind) + " yet: the first one you ride is yours";
        return false;
    }
    CallRecord& r = state.records[static_cast<size_t>(kind)];
    const std::string who = ownName(r, kind);
    OwnBody body = ownBody(kind);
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
    const CallRun* run = here ? t.from->mountCalls_->run(static_cast<uint8_t>(kind)) : nullptr;
    const bool machine = kind == static_cast<int>(CallKind::Motorcycle);
    const DefId def = defs_->idOf("Things", r.def);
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
    next.kind = static_cast<uint8_t>(kind);
    next.animal = body.animal;
    next.craft = body.craft;
    next.caller = t.pawn;
    if (command.action == MountCallAction::SendAway || (command.kind < 0 && beside && !lies)) {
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
            putMountAway(kind, body);
            return true;
        }
        t.from->mountCalls_->start(std::move(next));
        ownTell(events_, kind, 3, t.pawn, body.animal, std::string());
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
    if (body.on == nullptr && r.readyAt > time_.steps) {
        error = r.lost ? who + (machine ? " was wrecked: another comes in " : " died: another comes in ") + ownWait(r.readyAt - time_.steps)
                       : who + (machine ? " is being mended: " : " is getting well: ") + ownWait(r.readyAt - time_.steps) + " more";
        return false;
    }
    if (body.dead) {
        mountGone(kind, body);  // it died this moment
        error = who + " is gone: another comes in " + ownWait(r.readyAt - time_.steps);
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
    state.last = static_cast<int8_t>(kind);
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
        if (!bringMount(kind, body, t, next.way)) {
            error = who + " can't come just now";
            return false;
        }
        next.animal = body.animal;
        next.craft = body.craft;
    }
    t.from->mountCalls_->start(std::move(next));
    ownTell(events_, kind, 0, t.pawn, body.animal, std::string());
    return true;
}

// ---- Every step --------------------------------------------------------------------------------

void Sim::stepMountCalls() {
    if (settings_.world.visit) {
        return;  // another map: the colony's sim looks after them
    }
    const auto putAway = [&](Sim& on) {
        for (const uint8_t kind : on.mountsGone_) {
            if (const OwnBody body = ownBody(kind); body.on == &on && !body.ridden && !body.dead) {
                putMountAway(kind, body);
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
    // The first of a kind the player rides is theirs.
    if (const int under = riddenKind(t); under >= 0) {
        if (!state.records[static_cast<size_t>(under)].owned) {
            claimMount(t);
        } else if (const OwnBody mine = ownBody(under); mine.on == t.from) {
            const Rider& rider = *t.from->riding_->of(t.pawn);
            if (mine.animal != kNoEntity ? mine.animal == rider.mount : mine.craft == rider.craft) {
                state.last = static_cast<int8_t>(under);
            }
        }
    }
    for (int kind = 0; kind < kCallKinds; ++kind) {
        CallRecord& r = state.records[static_cast<size_t>(kind)];
        if (!r.owned) {
            continue;
        }
        // One left on a map that slept since, while another came: it goes.
        const auto stale = [&](Sim& on) {
            std::vector<Entity> old;
            for (const auto [e, own] : on.things_->registry().view<const OwnMount>().each()) {
                if (own.kind == kind && !own.former && own.serial != r.serial && on.things_->spawned(e) && !on.things_->registry().all_of<Mount>(e)) {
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
                if (a.own.kind == kind && !a.own.former && a.own.serial != r.serial && a.rider == kNoEntity) {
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
        const OwnBody body = ownBody(kind);
        if (body.on == nullptr) {
            const bool asleep = r.tile >= 0 && world_ != nullptr && r.tile != world_->startTile() && otherMap(r.tile) == nullptr;
            if (!asleep) {
                mountGone(kind, body);
            }
            continue;
        }
        if (body.dead) {
            mountGone(kind, body);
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

std::array<CallView, kCallKinds> Sim::mountCalls() const {
    std::array<CallView, kCallKinds> out;
    Sim& self = const_cast<Sim&>(*this);  // looking changes nothing
    const MountCallState& state = mountCalls_->state();
    const Traveller t = self.mountCaller();
    for (int kind = 0; kind < kCallKinds; ++kind) {
        CallView& v = out[static_cast<size_t>(kind)];
        const CallRecord& r = state.records[static_cast<size_t>(kind)];
        v.label = r.name.empty() ? ownKindName(kind) : r.name;
        if (!r.owned) {
            continue;
        }
        v.last = state.last == kind;
        const OwnBody body = self.ownBody(kind);
        const int64_t wait = std::max<int64_t>(0, r.readyAt - time_.steps);
        if (body.on == nullptr) {
            v.waitSeconds = static_cast<int>((wait + kStepsPerRealSecondAt1x - 1) / kStepsPerRealSecondAt1x);
            v.state = wait == 0 ? CallState::Away : r.lost ? CallState::Dead : CallState::Resting;
            continue;
        }
        const CallRun* run = body.on->mountCalls_->run(static_cast<uint8_t>(kind));
        v.state = run != nullptr                                                                  ? (run->leaving ? CallState::Leaving : CallState::Coming)
                  : body.animal != kNoEntity && body.on->health_->incapacitated(body.animal)      ? CallState::Hurt
                  : body.on == t.from && !body.offMap                                             ? CallState::Here
                                                                                                  : CallState::Away;
    }
    return out;
}

}  // namespace colony
