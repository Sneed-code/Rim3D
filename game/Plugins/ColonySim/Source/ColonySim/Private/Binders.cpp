// Binders: people with a binder link, and the colony's machines they command (docs/design/binders.md, Binders.h).
#include "ColonySim/Binders.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kBinderDay = static_cast<float>(kSecondsPerDay);

float binderMetres(const Position& a, const Position& b) {
    return a.level != b.level ? 1e6f : std::hypot(a.x - b.x, a.y - b.y);
}

}  // namespace

BinderRules binderRulesFrom(const DefDatabase& defs) {
    BinderRules r;
    const Def* d = defs.find("Rules", "BinderRules");
    if (d == nullptr) {
        r.classes.push_back(BinderRules::Class{});
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(d->number(key, out)); };
    r.linkBandwidth = static_cast<int>(d->integer("linkBandwidth", r.linkBandwidth));
    num("feralAfterDays", r.feralAfterDays);
    num("feralMtbDays", r.feralMtbDays);
    num("raiseSeconds", r.raiseSeconds);
    num("raisedEnergy", r.raisedEnergy);
    num("speedBase", r.speedBase);
    num("speedPerLevel", r.speedPerLevel);
    num("speedMax", r.speedMax);
    num("mendStepsPerPoint", r.mendStepsPerPoint);
    num("mendMinEnergy", r.mendMinEnergy);
    num("missingPartPoints", r.missingPartPoints);
    num("followGuardM", r.followGuardM);
    for (size_t i = 0; i < d->count("classes"); ++i) {
        const std::string at = "classes." + std::to_string(i);
        BinderRules::Class c;
        c.core = d->text((at + ".core").c_str());
        c.steel = static_cast<int>(d->integer((at + ".steel").c_str(), c.steel));
        c.mendEnergy = static_cast<float>(d->number((at + ".mendEnergy").c_str(), c.mendEnergy));
        r.classes.push_back(std::move(c));
    }
    if (r.classes.empty()) {
        r.classes.push_back(BinderRules::Class{});
    }
    r.feralMtbDays = std::max(0.01f, r.feralMtbDays);
    r.mendStepsPerPoint = std::max(0.1f, r.mendStepsPerPoint);
    return r;
}

BinderSystem::BinderSystem(Things& things, HealthSystem& health, FighterSystem& fighters, Facilities& facilities,
                           const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), health_(health), fighters_(fighters), facilities_(facilities), defs_(defs), time_(time), seed_(seed),
      rules_(binderRulesFrom(defs)) {}

// ---- People ---------------------------------------------------------------------------------------

bool BinderSystem::isBinder(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<Binder>(pawn) && facilities_.isColonist(pawn);
}

bool BinderSystem::link(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.exists(pawn) || !facilities_.isColonist(pawn)) {
        error = "only one of your own people can be linked";
        return false;
    }
    if (reg.all_of<Binder>(pawn)) {
        error = "they have a binder link already";
        return false;
    }
    reg.emplace<Binder>(pawn);
    return true;
}

int BinderSystem::bandwidth() const {
    const entt::registry& reg = things_.registry();
    int total = 0;
    for (const Entity pawn : reg.view<const Binder>()) {
        if (!facilities_.isColonist(pawn)) {
            continue;  // dead, or taken: their machines may be lost
        }
        total += rules_.linkBandwidth;
        if (const Gear* gear = reg.try_get<Gear>(pawn)) {
            for (const Entity worn : gear->apparel) {
                if (reg.valid(worn)) {
                    total += static_cast<int>(defs_.get(reg.get<Thing>(worn).def).integer("gear.bandwidth", 0));
                }
            }
        }
    }
    return total;
}

float BinderSystem::workSpeed(int craftingLevel) const {
    return std::min(rules_.speedMax, rules_.speedBase + rules_.speedPerLevel * static_cast<float>(std::max(0, craftingLevel)));
}

// ---- Machines -------------------------------------------------------------------------------------

bool BinderSystem::isMachine(Entity e) const {
    const entt::registry& reg = things_.registry();
    const Health* h = reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
    return h != nullptr && !h->dead && reg.all_of<ColonyMech>(e);
}

bool BinderSystem::controlled(Entity machine) const {
    const MachineMind* mind = things_.registry().valid(machine) ? things_.registry().try_get<MachineMind>(machine) : nullptr;
    return mind == nullptr || mind->lostAt < 0;
}

MechOrder BinderSystem::orderFor(Entity machine, MechOrder colony, Entity leader) const {
    const entt::registry& reg = things_.registry();
    const MachineMind* mind = reg.try_get<MachineMind>(machine);
    if (mind != nullptr && mind->lostAt >= 0) {
        return MechOrder::Guard;  // it stands where it is
    }
    const MechOrder order = mind != nullptr && mind->own > 0 ? static_cast<MechOrder>(mind->own - 1)
                            : facilities_.worksAt(machine) && colony != MechOrder::Recharge ? MechOrder::Work
                                                                                             : colony;
    if (order != MechOrder::Follow) {
        return order;
    }
    // It finishes the fight it is in before it runs after its leader.
    const Fighter* f = reg.try_get<Fighter>(machine);
    if (f != nullptr && (f->forcedTarget != kNoEntity || f->forcedBuilding != kNoEntity)) {
        return MechOrder::Guard;
    }
    if (f != nullptr && f->target != kNoEntity && things_.spawned(leader) &&
        binderMetres(reg.get<Position>(machine), reg.get<Position>(leader)) <= rules_.followGuardM) {
        return MechOrder::Guard;
    }
    return order;
}

bool BinderSystem::setOrder(Entity machine, const std::string& order, std::string& error) {
    if (!isMachine(machine)) {
        error = "that isn't one of your machines";
        return false;
    }
    if (!controlled(machine)) {
        error = "that machine is out of control: free some bandwidth first";
        return false;
    }
    entt::registry& reg = things_.registry();
    MachineMind& mind = reg.get_or_emplace<MachineMind>(machine);
    if (order == "all") {
        mind.own = 0;
    } else {
        int found = -1;
        for (const MechOrder o : {MechOrder::Guard, MechOrder::Follow, MechOrder::Recharge}) {
            found = order == mechOrderName(o) ? static_cast<int>(o) : found;
        }
        if (found < 0) {
            error = "there is no such order";
            return false;
        }
        mind.own = static_cast<uint8_t>(found + 1);
    }
    mind.hasPost = false;
    // A worker machine shows it at once: off its work, or back to it.
    if (const bool duty = mind.own > 0; facilities_.worksAt(machine) && duty != reg.all_of<Fighter>(machine)) {
        std::string ignored;
        fighters_.draft(machine, duty, ignored);
    }
    if (mind.own == static_cast<uint8_t>(MechOrder::Guard) + 1 && things_.spawned(machine) && reg.all_of<Fighter>(machine)) {
        // Here, not where it was walking to.
        std::string ignored;
        fighters_.orderAttack(machine, kNoEntity, ignored);
        fighters_.orderMove(machine, cellOf(reg.get<Position>(machine)), ignored);
    }
    if (ColonyMech* c = reg.try_get<ColonyMech>(machine); c != nullptr && mind.own != static_cast<uint8_t>(MechOrder::Recharge) + 1) {
        c->charging = false;  // off the charger, unless it is nearly empty
    }
    return true;
}

bool BinderSystem::commanded(Entity machine, bool move, CellPos cell, std::string& error) {
    if (!isMachine(machine)) {
        return true;
    }
    entt::registry& reg = things_.registry();
    if (!controlled(machine)) {
        error = "that machine is out of control: free some bandwidth first";
        return false;
    }
    ColonyMech& c = reg.get<ColonyMech>(machine);
    if (c.dormant) {
        error = "that machine has shut down: it has no energy";
        return false;
    }
    if (move) {
        MachineMind& mind = reg.get_or_emplace<MachineMind>(machine);
        mind.own = static_cast<uint8_t>(MechOrder::Guard) + 1;
        mind.hasPost = true;
        mind.post = cell;
    }
    c.charging = false;
    return true;
}

void BinderSystem::clearOrders() {
    entt::registry& reg = things_.registry();
    for (const auto [e, mind] : reg.view<MachineMind>().each()) {
        (void)e;
        mind.own = 0;
        mind.hasPost = false;
    }
}

void BinderSystem::step() {
    entt::registry& reg = things_.registry();
    if (reg.view<ColonyMech>().empty()) {
        return;
    }
    std::vector<Entity> all = facilities_.machines();
    for (const Entity m : all) {
        if (!reg.all_of<MachineMind>(m)) {
            reg.emplace<MachineMind>(m).since = time_.seconds;
        }
    }
    // The oldest keep their place; what doesn't fit is out of control.
    std::sort(all.begin(), all.end(), [&](Entity a, Entity b) {
        const int64_t sa = reg.get<MachineMind>(a).since;
        const int64_t sb = reg.get<MachineMind>(b).since;
        return sa != sb ? sa < sb : a < b;
    });
    const int limit = facilities_.bandwidth();
    int used = 0;
    std::vector<Entity> wild;
    for (const Entity m : all) {
        MachineMind& mind = reg.get<MachineMind>(m);
        used += bandwidthOf(reg.get<Thing>(m).def);
        if (used <= limit) {
            if (mind.lostAt >= 0) {
                mind.lostAt = -1;
                facilities_.note(m, m, defs_.get(reg.get<Thing>(m).def).label() + " obeys again.");
            }
        } else if (mind.lostAt < 0) {
            mind.lostAt = time_.seconds;
            facilities_.note(m, m, "Not enough bandwidth: " + defs_.get(reg.get<Thing>(m).def).label() +
                                       " is out of control. Build a band node or link another binder, or it may turn on you.");
        } else if (static_cast<float>(time_.seconds - mind.lostAt) > rules_.feralAfterDays * kBinderDay && time_.seconds % 60 == 0) {
            Rng rng(splitMix64(seed_ ^ (uint64_t{entt::to_integral(m)} << 32) ^ static_cast<uint64_t>(time_.seconds)));
            if (rng.unit() < 60.0 / static_cast<double>(rules_.feralMtbDays * kBinderDay)) {
                wild.push_back(m);
            }
        }
        // Charged: back to where it stood.
        const ColonyMech& c = reg.get<ColonyMech>(m);
        const Fighter* f = reg.try_get<Fighter>(m);
        if (!things_.spawned(m) || f == nullptr) {
            continue;
        }
        if (mind.own == 0 && facilities_.worksAt(m)) {
            mind.wasCharging = false;  // back to work, not to a post
            mind.hasPost = false;
            continue;
        }
        if (c.charging && !mind.wasCharging && !mind.hasPost) {
            mind.post = cellOf(reg.get<Position>(m));
            mind.hasPost = true;
        } else if (!c.charging && mind.wasCharging && mind.hasPost &&
                   orderFor(m, facilities_.mechOrder(), kNoEntity) == MechOrder::Guard) {
            std::string ignored;
            fighters_.orderMove(m, mind.post, ignored);
        }
        mind.wasCharging = c.charging;
    }
    for (const Entity m : wild) {
        turnFeral(m);
    }
}

void BinderSystem::turnFeral(Entity machine) {
    entt::registry& reg = things_.registry();
    facilities_.note(machine, machine, defs_.get(reg.get<Thing>(machine).def).label() + " has turned on everyone.");
    facilities_.letGo(machine);
    reg.remove<MachineMind>(machine);
    std::string ignored;
    fighters_.setFaction(machine, feralFaction_ ? feralFaction_() : 2, ignored);
}

// ---- Raising and mending --------------------------------------------------------------------------

const BinderRules::Class& BinderSystem::classOf(DefId machine) const {
    const std::string core = defs_.get(machine).text("race.core");
    for (const BinderRules::Class& c : rules_.classes) {
        if (c.core == core) {
            return c;
        }
    }
    return rules_.classes.front();
}

int BinderSystem::bandwidthOf(DefId machine) const {
    return std::max(1, static_cast<int>(defs_.get(machine).integer("race.bandwidth", 1)));
}

int BinderSystem::raiseSteel(DefId machine) const { return classOf(machine).steel; }

bool BinderSystem::canRaise(Entity pawn, Entity wreck, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!isBinder(pawn)) {
        why = "only someone with a binder link can raise a machine";
        return false;
    }
    const Health* h = things_.spawned(wreck) ? reg.try_get<Health>(wreck) : nullptr;
    const Def* def = h != nullptr ? &defs_.get(reg.get<Thing>(wreck).def) : nullptr;
    if (h == nullptr || !def->flag("race.mechanical") || !h->dead) {
        why = "that isn't a dead machine";
        return false;
    }
    if (!def->has("race.bandwidth")) {
        why = "that machine is too simple to be bound";
        return false;
    }
    if (reg.all_of<CoreTaken>(wreck)) {
        why = "its core has been taken: there is nothing left to raise";
        return false;
    }
    const int cost = bandwidthOf(def->id());
    if (facilities_.bandwidthUsed() + cost > facilities_.bandwidth()) {
        why = "not enough bandwidth: it needs " + std::to_string(cost) + ", and " +
              std::to_string(std::max(0, facilities_.bandwidth() - facilities_.bandwidthUsed())) + " is free";
        return false;
    }
    const int steel = classOf(def->id()).steel;
    if (facilities_.stored(defs_.idOf("Things", "Steel")) < steel) {
        why = "it takes " + std::to_string(steel) + " steel from your storage";
        return false;
    }
    return true;
}

Entity BinderSystem::raise(Entity pawn, Entity wreck, std::string& error) {
    if (!canRaise(pawn, wreck, error)) {
        return kNoEntity;
    }
    entt::registry& reg = things_.registry();
    const DefId def = reg.get<Thing>(wreck).def;
    const Position at = reg.get<Position>(wreck);
    facilities_.takeStored(defs_.idOf("Things", "Steel"), classOf(def).steel);
    things_.destroy(wreck);
    const Entity machine = facilities_.makeMachine(def, cellOf(at));
    if (machine == kNoEntity) {
        error = "there is no room for it to stand up";
        return kNoEntity;
    }
    reg.get<ColonyMech>(machine).energy = rules_.raisedEnergy;
    reg.emplace_or_replace<MachineMind>(machine).since = time_.seconds;
    facilities_.note(machine, pawn, defs_.get(def).label() + " stands up again, and it is yours.");
    return machine;
}

float BinderSystem::damageOf(Entity machine) const {
    const Health* h = things_.registry().valid(machine) ? things_.registry().try_get<Health>(machine) : nullptr;
    if (h == nullptr) {
        return 0.0f;
    }
    float points = rules_.missingPartPoints * static_cast<float>(h->missing.size());
    for (const Injury& i : h->injuries) {
        points += i.severity;
    }
    return points;
}

bool BinderSystem::canMend(Entity pawn, Entity machine, std::string& why) const {
    if (!isBinder(pawn)) {
        why = "only someone with a binder link can mend a machine";
        return false;
    }
    if (!isMachine(machine) || !things_.spawned(machine)) {
        why = "that isn't one of your machines";
        return false;
    }
    if (damageOf(machine) <= 0.0f) {
        why = "it isn't damaged";
        return false;
    }
    if (things_.registry().get<ColonyMech>(machine).energy <= rules_.mendMinEnergy) {
        why = "mending takes the machine's own energy, and it has none left: let it recharge";
        return false;
    }
    return true;
}

bool BinderSystem::mend(Entity machine, float points) {
    entt::registry& reg = things_.registry();
    Health& h = reg.get<Health>(machine);
    ColonyMech& c = reg.get<ColonyMech>(machine);
    c.energy = std::max(0.0f, c.energy - points * classOf(reg.get<Thing>(machine).def).mendEnergy / 100.0f);
    while (points > 0.0f && !h.injuries.empty()) {
        Injury& hurt = h.injuries.front();
        const float done = std::min(points, hurt.severity);
        hurt.severity -= done;
        points -= done;
        if (hurt.severity <= 0.0001f) {
            h.injuries.erase(h.injuries.begin());
        }
        h.dirty = true;
    }
    // Then what it lost, one part at a time: the chance to be done is the work it stands for.
    if (points > 0.0f && !h.missing.empty()) {
        Rng rng(splitMix64(seed_ ^ 0x6D656E64ULL ^ (uint64_t{entt::to_integral(machine)} << 32) ^ static_cast<uint64_t>(time_.steps)));
        if (rng.unit() < static_cast<double>(points / rules_.missingPartPoints)) {
            h.missing.erase(h.missing.begin());
            h.dirty = true;
        }
    }
    return h.injuries.empty() && h.missing.empty();
}

void BinderSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (reg.all_of<Binder>(e)) {
        h.add(static_cast<uint32_t>(0x42494E44));
    }
    if (const MachineMind* mind = reg.try_get<MachineMind>(e)) {
        h.add(static_cast<uint32_t>(mind->own));
        h.add(mind->since);
        h.add(mind->lostAt);
        h.add(mind->wasCharging);
        h.add(mind->hasPost);
        h.add(mind->post.x);
        h.add(mind->post.y);
        h.add(mind->post.level);
    }
}

}  // namespace colony
