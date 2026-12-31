// Buildings with an effect of their own (docs/design/facilities.md): what they hold, run and give.
#include "ColonySim/Facilities.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Pools.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Gas.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Random.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace colony {

namespace {

constexpr double kFacDay = static_cast<double>(kSecondsPerDay);
constexpr double kFacHour = static_cast<double>(kSecondsPerHour);
constexpr float kFacTouchM = 2.5f;        // how near a person the player walks must stand to use a building
constexpr int64_t kFacUnburiedDelay = kSecondsPerDay;  // a stranger lies this long before a burial (time to loot), ours

struct FacilityKindName {
    const char* name;
    FacilityKind kind;
};
constexpr FacilityKindName kFacKinds[] = {
    {"Burial", FacilityKind::Burial},           {"Cage", FacilityKind::Cage},
    {"Spike", FacilityKind::Spike},             {"Instrument", FacilityKind::Instrument},
    {"DanceLight", FacilityKind::DanceLight},   {"Speaker", FacilityKind::Speaker},
    {"SmokePot", FacilityKind::SmokePot},       {"SmokeCloud", FacilityKind::SmokeCloud},
    {"SleepBoost", FacilityKind::SleepBoost},   {"Stasis", FacilityKind::Stasis},
    {"Biosculpter", FacilityKind::Biosculpter}, {"Supercharger", FacilityKind::Supercharger},
    {"Gestator", FacilityKind::Gestator},       {"Recharger", FacilityKind::Recharger},
    {"BandNode", FacilityKind::BandNode},       {"Booster", FacilityKind::Booster},
    {"Subcore", FacilityKind::Subcore},         {"WasteMaker", FacilityKind::WasteMaker},
    {"Focus", FacilityKind::Focus},             {"Lectern", FacilityKind::Lectern},
    {"GeneExtractor", FacilityKind::GeneExtractor}, {"GeneBank", FacilityKind::GeneBank},
    {"GeneAssembler", FacilityKind::GeneAssembler}, {"AirPump", FacilityKind::AirPump},
    {"SiteScanner", FacilityKind::SiteScanner}, {"Beacon", FacilityKind::Beacon},
    {"Vat", FacilityKind::Vat},                 {"Platform", FacilityKind::Platform},
    {"Tools", FacilityKind::Tools},             {"Soother", FacilityKind::Soother},
    {"Passive", FacilityKind::Passive},         {"Oil", FacilityKind::Oil},           {"Pool", FacilityKind::Pool},
};

float facRectGap(const CellRect& a, const CellRect& b) {
    const int dx = std::max({0, a.minX - (b.minX + b.sizeX - 1), b.minX - (a.minX + a.sizeX - 1)});
    const int dy = std::max({0, a.minY - (b.minY + b.sizeY - 1), b.minY - (a.minY + a.sizeY - 1)});
    return a.level == b.level ? static_cast<float>(std::max(dx, dy)) : 1.0e6f;
}

// Which entry of `facility.cycles` a building runs: only a biosculpter pod lets the player choose one.
std::string facCycle(FacilityKind kind, const std::string& mode) {
    switch (kind) {
        case FacilityKind::GeneAssembler:
            return "implant";
        case FacilityKind::GeneExtractor:
            return "extract";
        case FacilityKind::Subcore:
            return "scan";
        default:
            return mode;
    }
}

std::string facDuration(double seconds) {
    const double s = std::max(0.0, seconds);
    if (s >= kFacDay) {
        const int tenths = static_cast<int>(std::lround(s / kFacDay * 10.0));
        return std::to_string(tenths / 10) + (tenths % 10 != 0 ? "." + std::to_string(tenths % 10) : std::string()) +
               (tenths == 10 ? " day" : " days");
    }
    const int hours = std::max(1, static_cast<int>(std::ceil(s / kFacHour)));
    return std::to_string(hours) + (hours == 1 ? " hour" : " hours");
}

std::string facPercent(double share) {
    return std::to_string(static_cast<int>(std::lround(std::clamp(share, 0.0, 1.0) * 100.0))) + "%";
}

template <typename F>
void facEach(const entt::registry& reg, F&& fn) {
    std::vector<Entity> all;
    for (const Entity e : reg.view<const Facility, const Position>()) {
        all.push_back(e);
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        if (reg.valid(e) && reg.all_of<Facility, Position>(e)) {
            fn(e);
        }
    }
}

bool facStartsWith(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

}  // namespace

const char* mechOrderName(MechOrder order) {
    switch (order) {
        case MechOrder::Guard: return "guard";
        case MechOrder::Follow: return "follow";
        case MechOrder::Recharge: return "recharge";
        case MechOrder::Work: return "work";
    }
    return "?";
}

Facilities::Facilities(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), health_(health), jobs_(jobs), defs_(defs), time_(time), specs_(defs.size()) {
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        const std::string kind = def.text("facility.kind");
        if (kind.empty()) {
            continue;
        }
        FacilitySpec& spec = specs_[id.value];
        spec.effect = def.text("facility.effect");
        for (const FacilityKindName& k : kFacKinds) {
            if (kind == k.name) {
                spec.kind = k.kind;
            }
        }
    }
}

const FacilitySpec& Facilities::specOf(DefId def) const {
    static const FacilitySpec none;
    return def.valid() && def.value < specs_.size() ? specs_[def.value] : none;
}

FacilityKind Facilities::kindOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(building) && reg.all_of<Facility, Thing>(building) ? specOf(reg.get<Thing>(building).def).kind : FacilityKind::None;
}

// ---- Small helpers ------------------------------------------------------------------------------

bool Facilities::runs(Entity building) const {
    const entt::registry& reg = things_.registry();
    return things_.spawned(building) && !reg.all_of<Stunned>(building) && (links_.power == nullptr || links_.power->running(building));
}

double Facilities::num(Entity building, const char* field, double fallback) const {
    return defs_.get(things_.registry().get<Thing>(building).def).number((std::string("facility.") + field).c_str(), fallback);
}

std::string Facilities::labelOf(const std::string& kind, const std::string& defName) const {
    const Def* def = defs_.find(kind.c_str(), defName);
    return def != nullptr ? def->text("label", defName) : defName;
}

std::string Facilities::nameOf(Entity thing) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing)) {
        return "someone";
    }
    if (const Colonist* c = reg.try_get<Colonist>(thing); c != nullptr && !(c->nickName.empty() && c->firstName.empty())) {
        return c->nickName.empty() ? c->firstName : c->nickName;
    }
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(thing); looks != nullptr && !looks->name.empty()) {
        return looks->name;
    }
    const Thing* t = reg.try_get<Thing>(thing);
    return t != nullptr ? defs_.get(t->def).text("label", "someone") : std::string("someone");
}

bool Facilities::isPerson(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    return t != nullptr && t->category == ThingCategory::Pawn && !reg.all_of<Animal>(pawn) &&
           defs_.get(t->def).text("race.intelligence", "Humanlike") == "Humanlike";
}

float Facilities::metres(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(a) || !things_.spawned(b)) {
        return std::numeric_limits<float>::max();
    }
    const Position& p = reg.get<Position>(a);
    const Position& q = reg.get<Position>(b);
    if (p.level != q.level) {
        return std::numeric_limits<float>::max();
    }
    return std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y));
}

bool Facilities::holdsPeople(FacilityKind kind) const {
    return kind == FacilityKind::Stasis || kind == FacilityKind::Biosculpter || kind == FacilityKind::Subcore ||
           kind == FacilityKind::GeneExtractor || kind == FacilityKind::GeneAssembler;
}

// A number from 0 to under 1 that depends only on the thing, the second and what it is for.
double Facilities::unit(Entity e, uint64_t salt) const {
    const uint64_t h = splitMix64(splitMix64(static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL ^
                                             static_cast<uint64_t>(time_.seconds)) ^ salt);
    return static_cast<double>(h >> 11) / static_cast<double>(1ULL << 53);
}

void Facilities::note(Entity building, Entity who, const std::string& text) const {
    if (links_.events == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event ev;
    ev.type = EventType::FacilityNote;
    ev.thing = building;
    ev.target = who;
    ev.message = text;
    if (reg.valid(building)) {
        ev.def = reg.get<Thing>(building).def;
        if (const Position* at = reg.try_get<Position>(building)) {
            ev.cell = cellOf(*at);
        }
    }
    links_.events->push_back(std::move(ev));
}

bool Facilities::standCell(Entity building, CellPos from, CellPos& out) const {
    const Footprint* rect = things_.registry().try_get<Footprint>(building);
    return rect != nullptr && jobs_.construction().workCell(rect->rect(), from, out);
}

bool Facilities::drop(DefId item, int count, CellPos around) const {
    if (!item.valid() || count <= 0) {
        return false;
    }
    jobs_.construction().dropNear(item, count, CellRect{around.x, around.y, 1, 1, around.level});
    return true;
}

// What lies in the colony's stockpiles and on its shelves and nobody has reserved.
int Facilities::stored(DefId item) const {
    const entt::registry& reg = things_.registry();
    int total = 0;
    for (const auto [e, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        if (thing.def == item && jobs_.inStorage(cellOf(pos)) && jobs_.reservedBy(JobTarget{e, CellPos{}}) == kNoEntity) {
            total += stack.count;
        }
    }
    return total;
}

bool Facilities::takeStored(DefId item, int count) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> stacks;
    for (const auto [e, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        if (thing.def == item && jobs_.inStorage(cellOf(pos)) && jobs_.reservedBy(JobTarget{e, CellPos{}}) == kNoEntity) {
            stacks.push_back(e);
        }
    }
    std::sort(stacks.begin(), stacks.end());
    for (const Entity e : stacks) {
        StackCount& stack = reg.get<StackCount>(e);
        const int taken = std::min(count, stack.count);
        stack.count -= taken;
        count -= taken;
        if (stack.count <= 0) {
            things_.destroy(e);
        }
        if (count <= 0) {
            return true;
        }
    }
    return false;
}

// What one cycle takes: `facility.cycles.<mode>.costs`.
std::vector<std::pair<DefId, int>> Facilities::cycleCosts(Entity building, const std::string& mode) const {
    std::vector<std::pair<DefId, int>> out;
    const Def& def = defs_.get(things_.registry().get<Thing>(building).def);
    const std::string path = "facility.cycles." + mode + ".costs";
    for (const std::string& item : def.keys(path.c_str())) {
        out.emplace_back(defs_.idOf("Things", item), static_cast<int>(def.integer((path + "." + item).c_str(), 0)));
    }
    return out;
}

bool Facilities::payNeeds(const std::vector<std::pair<DefId, int>>& needs, std::string* why) const {
    for (const auto& [item, count] : needs) {
        if (!item.valid()) {
            continue;
        }
        if (stored(item) < count) {
            if (why != nullptr) {
                *why = "needs " + std::to_string(count) + " " + defs_.get(item).text("label", defs_.get(item).defName()) + " in storage";
            }
            return false;
        }
    }
    return true;
}

bool Facilities::loaderPays(Entity building, bool take, std::string* why) {
    const Facility& f = things_.registry().get<Facility>(building);
    const std::string cycle = facCycle(kindOf(building), f.mode);
    const auto needs = cycleCosts(building, cycle);
    if (!payNeeds(needs, why)) {
        return false;
    }
    if (take) {
        for (const auto& [item, count] : needs) {
            if (item.valid()) {
                takeStored(item, count);
            }
        }
    }
    return true;
}

void Facilities::setSeverity(Entity pawn, const char* hediff, float severity) {
    const DefId def = defs_.idOf("Hediffs", hediff);
    if (def.valid() && things_.registry().all_of<Health>(pawn)) {
        health_.setEnvironmentSeverity(pawn, def, severity);
    }
}

float Facilities::severity(Entity pawn, const char* hediff) const {
    const DefId def = defs_.idOf("Hediffs", hediff);
    return def.valid() && things_.registry().all_of<Health>(pawn) ? health_.environmentSeverity(pawn, def) : 0.0f;
}

// ---- Bodies, and people who are carried -----------------------------------------------------------

bool Facilities::isBody(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!isPerson(pawn)) {
        return false;
    }
    const Health* h = reg.try_get<Health>(pawn);
    return h != nullptr && h->dead;
}

bool Facilities::isColonist(Entity pawn) const { return isPerson(pawn) && !isBody(pawn) && !strangerBody(pawn); }

bool Facilities::strangerBody(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Faction* side = reg.try_get<Faction>(pawn);
    return reg.any_of<Prisoner, Visitor>(pawn) || (side != nullptr && side->id != kPlayerFaction);
}

bool Facilities::takes(Entity building, Entity who, std::string* why) const {
    const entt::registry& reg = things_.registry();
    const auto no = [&](const char* text) {
        if (why != nullptr) {
            *why = text;
        }
        return false;
    };
    const FacilityKind kind = kindOf(building);
    if (kind == FacilityKind::None || !things_.spawned(building)) {
        return no("the building is gone");
    }
    if (!reg.valid(who)) {
        return no("the body is gone");
    }
    if (reg.get<Facility>(building).held != kNoEntity) {
        return no("it is taken");
    }
    if (kind == FacilityKind::Burial) {
        if (!isBody(who)) {
            return no("only the dead go in there");
        }
        if (links_.burials != nullptr && !links_.burials->takes(building, who, why)) {
            return false;
        }
        return num(building, "ownOnly", 0.0) > 0.0 && strangerBody(who) ? no("it is kept for our own dead") : true;
    }
    if (kind == FacilityKind::Cage) {
        return isBody(who) && strangerBody(who) ? true : no("only an enemy's body goes in there");
    }
    if (kind == FacilityKind::Platform) {
        std::string reason;
        const bool ok = canChain(building, who, reason);
        if (!ok && why != nullptr) {
            *why = reason;
        }
        return ok;
    }
    if (holdsPeople(kind)) {
        if (isBody(who)) {
            return no("the person has died");
        }
        std::string reason;
        if (!canUse(building, who, reason)) {
            if (why != nullptr) {
                *why = reason;
            }
            return false;
        }
        return true;
    }
    return no("nobody goes in there");
}

bool Facilities::cageWaits() const {
    const entt::registry& reg = things_.registry();
    for (const auto [b, f] : reg.view<const Facility>().each()) {
        if (f.held == kNoEntity && kindOf(b) == FacilityKind::Cage && things_.spawned(b)) {
            return true;
        }
    }
    return false;
}

// A stranger who has lain for a day (time to loot them) and about whom the player has given no order.
bool Facilities::forCage(Entity body) const {
    const entt::registry& reg = things_.registry();
    const LyingDead* lying = reg.try_get<LyingDead>(body);
    return lying != nullptr && time_.seconds - lying->since >= kFacUnburiedDelay && strangerBody(body) &&
           !reg.any_of<StripMark, HandCarried, BodyMark>(body);
}

Entity Facilities::placeFor(Entity body, Entity hauler, CellPos& stand) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(body) || !things_.spawned(hauler)) {
        return kNoEntity;
    }
    const CellPos from = cellOf(reg.get<Position>(body));
    const bool dead = isBody(body);
    if (dead && !forCage(body) && (links_.burials == nullptr || !links_.burials->readyToBury(body))) {
        return kNoEntity;
    }
    Entity best = kNoEntity;
    float bestScore = 0.0f;
    facEach(reg, [&](Entity b) {
        const Facility& f = reg.get<Facility>(b);
        const FacilityKind kind = kindOf(b);
        if (dead ? (kind != FacilityKind::Burial && kind != FacilityKind::Cage) : f.wanted != body) {
            return;
        }
        if (!takes(b, body) || jobs_.reservedByOther(JobTarget{b, CellPos{}}, hauler)) {
            return;
        }
        CellPos cell;
        if (!standCell(b, from, cell)) {
            return;
        }
        // Our own go in a sarcophagus before a grave, an enemy in a cage before a grave; then the nearest.
        float score = std::hypot(static_cast<float>(cell.x - from.x), static_cast<float>(cell.y - from.y));
        if (kind == FacilityKind::Cage || (kind == FacilityKind::Burial && num(b, "ownOnly", 0.0) > 0.0)) {
            score -= 1.0e6f;
        }
        if (kind == FacilityKind::Burial && links_.burials != nullptr) {
            score += links_.burials->preference(b, body);
        }
        if (best == kNoEntity || score < bestScore) {
            best = b;
            bestScore = score;
            stand = cell;
        }
    });
    return best;
}

bool Facilities::putIn(Entity building, Entity who, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!takes(building, who, &error)) {
        return false;
    }
    const FacilityKind kind = kindOf(building);
    if (kind == FacilityKind::Platform) {
        chain(building, who);
        return true;
    }
    if (holdsPeople(kind) && kind != FacilityKind::Stasis && !loaderPays(building, true, &error)) {
        return false;
    }
    if (kind == FacilityKind::Burial && links_.burials != nullptr) {
        links_.burials->beforeBuried(building, who);
    }
    Facility& f = reg.get<Facility>(building);
    const CellPos cell = things_.spawned(who) ? cellOf(reg.get<Position>(who)) : cellOf(reg.get<Position>(building));
    if (reg.all_of<PlayerControl>(who)) {
        reg.remove<PlayerControl>(who);  // the player can't walk someone who is shut in
    }
    if (Mover* mover = reg.try_get<Mover>(who)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    reg.remove<LyingDead>(who);
    reg.emplace_or_replace<InsideFacility>(who, InsideFacility{building, cell});
    things_.despawn(who);
    f.held = who;
    f.wanted = kNoEntity;
    f.since = time_.seconds;
    f.progress = 0.0;
    f.unpowered = 0;
    f.needed = 0.0;
    if (kind == FacilityKind::Burial && num(building, "honour", 0.0) > 0.0 && links_.mood != nullptr && links_.social != nullptr) {
        std::vector<Entity> mourners;
        for (const Entity p : reg.view<const Worker, const Position>()) {
            if (p != who && isPerson(p) && !isBody(p) &&
                (links_.burials != nullptr ? links_.burials->misses(p, who) : links_.social->mates(p, who) || links_.social->friends(p, who))) {
                mourners.push_back(p);
            }
        }
        std::sort(mourners.begin(), mourners.end());
        for (const Entity p : mourners) {
            links_.mood->remember(p, "FriendEntombed", time_.seconds);
        }
    } else if (holdsPeople(kind) && kind != FacilityKind::Stasis) {
        const std::string cycle = facCycle(kind, f.mode);
        f.needed = kFacHour * num(building, ("cycles." + cycle + ".hours").c_str(), 24.0);
    }
    if (kind == FacilityKind::Burial) {
        note(building, who, nameOf(who) + " was laid to rest.");
        if (links_.burials != nullptr) {
            links_.burials->buried(building, who);
            if (!reg.valid(who)) {
                f.held = kNoEntity;  // a mass grave or pyre keeps only the name
            }
        }
    }
    return true;
}

bool Facilities::takeOut(Entity building, std::string& error) {
    entt::registry& reg = things_.registry();
    if (kindOf(building) == FacilityKind::None || reg.get<Facility>(building).held == kNoEntity) {
        error = "nobody is in there";
        return false;
    }
    Facility& f = reg.get<Facility>(building);
    const Entity who = f.held;
    if (!reg.valid(who)) {
        f.held = kNoEntity;
        return true;
    }
    if (kindOf(building) == FacilityKind::Platform) {
        unchain(building, f);
        return true;
    }
    const InsideFacility* inside = reg.try_get<InsideFacility>(who);
    CellPos from = inside != nullptr ? inside->cell : cellOf(reg.get<Position>(building));
    CellPos out;
    if (map_.walkable(from) && standCell(building, from, out)) {
        from = out;
    }
    bool placed = things_.spawnAt(who, from, Rot4::North);
    for (int ring = 1; ring <= 12 && !placed; ++ring) {
        for (int dy = -ring; dy <= ring && !placed; ++dy) {
            for (int dx = -ring; dx <= ring && !placed; ++dx) {
                const CellPos c{from.x + dx, from.y + dy, from.level};
                if (std::max(std::abs(dx), std::abs(dy)) == ring && map_.inBounds(c) && map_.walkable(c)) {
                    placed = things_.spawnAt(who, c, Rot4::North);
                }
            }
        }
    }
    if (!placed) {
        error = "there is no room to get out";
        return false;
    }
    reg.remove<InsideFacility>(who);
    f.held = kNoEntity;
    f.progress = 0.0;
    f.needed = 0.0;
    f.unpowered = 0;
    f.since = time_.seconds;
    return true;
}

bool Facilities::friendUnburied(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (links_.burials != nullptr) {
        return isPerson(pawn) && links_.burials->friendUnburied(pawn);  // who cared was written down at the death
    }
    if (links_.social == nullptr || !isPerson(pawn)) {
        return false;
    }
    for (const Entity body : reg.view<const LyingDead, const Position>()) {
        if (body != pawn && time_.seconds - reg.get<LyingDead>(body).since >= kFacUnburiedDelay &&
            (links_.social->mates(pawn, body) || links_.social->friends(pawn, body))) {
            return true;
        }
    }
    return false;
}

float Facilities::terrorFactor(Entity slave) const {
    if (!things_.spawned(slave)) {
        return 1.0f;
    }
    const entt::registry& reg = things_.registry();
    int sources = 0;
    for (const Entity b : reg.view<const Facility, const Position>()) {
        const FacilityKind kind = kindOf(b);
        if (kind != FacilityKind::Spike && (kind != FacilityKind::Cage || reg.get<Facility>(b).held == kNoEntity)) {
            continue;
        }
        sources += metres(b, slave) <= static_cast<float>(num(b, "radius", 5.0)) ? 1 : 0;
    }
    // Terror 25% a source, at most three; the wiki's curve: 15% slower at 25%, 25% at 50%, 45% at 100%.
    switch (std::min(sources, 3)) {
        case 0: return 1.0f;
        case 1: return 0.85f;
        case 2: return 0.75f;
        default: return 0.65f;
    }
}

// ---- Using them ---------------------------------------------------------------------------------

bool Facilities::canUse(Entity building, Entity pawn, std::string& why) const {
    const entt::registry& reg = things_.registry();
    const FacilityKind kind = kindOf(building);
    if (kind == FacilityKind::None || !things_.spawned(building)) {
        why = "that building does nothing by hand";
        return false;
    }
    if (kind == FacilityKind::Platform) {
        return canChain(building, pawn, why);
    }
    if (!isPerson(pawn) || isBody(pawn)) {
        why = "that isn't a living person";
        return false;
    }
    if (strangerBody(pawn) && !reg.all_of<Prisoner>(pawn)) {
        why = "only our own people and prisoners";
        return false;
    }
    const Facility& f = reg.get<Facility>(building);
    if (holdsPeople(kind) && f.held != kNoEntity) {
        why = "someone is in there";
        return false;
    }
    if (kind != FacilityKind::Stasis && kind != FacilityKind::Lectern && !runs(building)) {
        why = "it has no power";
        return false;
    }
    const Colonist* colonist = reg.try_get<Colonist>(pawn);
    switch (kind) {
        case FacilityKind::Stasis:
            return true;
        case FacilityKind::Biosculpter: {
            if (f.mode.empty()) {
                why = "choose a cycle first";
                return false;
            }
            if (f.mode == "age" && (colonist == nullptr || colonist->age <= std::max(kAdultAge, static_cast<int>(num(building, "youngest", 21.0))))) {
                why = "as young as the pod can make them";
                return false;
            }
            return payNeeds(cycleCosts(building, f.mode), &why);
        }
        case FacilityKind::Subcore:
            if (num(building, "kills", 0.0) > 0.0 && !reg.all_of<Prisoner>(pawn)) {
                why = "the scan kills: prisoners only";
                return false;
            }
            if (severity(pawn, "ScanningSickness") > 0.0f) {
                why = "still sick from the last scan";
                return false;
            }
            return payNeeds(cycleCosts(building, facCycle(FacilityKind::Subcore, f.mode)), &why);
        case FacilityKind::GeneExtractor: {
            if (severity(pawn, "GenesRegrowing") > 0.0f) {
                why = "their genes are still growing back";
                return false;
            }
            if (spareGenes(pawn).empty()) {
                why = "no gene in them that can be used";
                return false;
            }
            for (const Entity bank : banksNear(building)) {
                if (static_cast<double>(reg.get<Facility>(bank).genes.size()) < num(bank, "genes", 4.0)) {
                    return true;
                }
            }
            why = "no powered gene bank with room near it";
            return false;
        }
        case FacilityKind::GeneAssembler: {
            const std::vector<std::string> banked = bankedGenes(building);
            if (f.mode.empty() || std::find(banked.begin(), banked.end(), f.mode) == banked.end()) {
                why = "choose a gene from the banks first";
                return false;
            }
            if (severity(pawn, "GeneShock") > 0.0f) {
                why = "still in gene shock";
                return false;
            }
            const PawnGenes* own = reg.try_get<PawnGenes>(pawn);
            if (own != nullptr && std::find(own->genes.begin(), own->genes.end(), f.mode) != own->genes.end()) {
                why = "they have that gene already";
                return false;
            }
            const ExtraGenes* extra = reg.try_get<ExtraGenes>(pawn);
            if (extra != nullptr && static_cast<double>(extra->genes.size()) >= num(building, "genes", 6.0)) {
                why = "their body can't take another gene";
                return false;
            }
            return true;
        }
        case FacilityKind::Supercharger:
            if (f.progress < kFacHour * num(building, "chargeHours", 24.0)) {
                why = "it is still charging";
                return false;
            }
            if (reg.all_of<Prisoner>(pawn)) {
                why = "not for prisoners";
                return false;
            }
            if (severity(pawn, "NeuralSupercharge") > 0.0f) {
                why = "still charged up";
                return false;
            }
            return true;
        case FacilityKind::Lectern:
            if (reg.any_of<Prisoner, Slave>(pawn)) {
                why = "only a free colonist can speak";
                return false;
            }
            if (time_.seconds < f.readyAt) {
                why = f.needed > 0.0 ? std::string("someone is speaking")
                                                            : "nobody wants another speech for " + facDuration(static_cast<double>(f.readyAt - time_.seconds));
                return false;
            }
            return true;
        default:
            why = "nobody uses it by hand";
            return false;
    }
}

bool Facilities::arrive(Entity building, Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!canUse(building, pawn, error)) {
        return false;
    }
    const FacilityKind kind = kindOf(building);
    if (holdsPeople(kind)) {
        return putIn(building, pawn, error);
    }
    if (kind == FacilityKind::Supercharger) {
        reg.get<Facility>(building).progress = 0.0;
        setSeverity(pawn, "NeuralSupercharge", 1.0f);
        note(building, pawn, nameOf(pawn) + " is supercharged: a clearer mind for a day.");
        return true;
    }
    if (kind == FacilityKind::Lectern) {
        return startSpeech(building, pawn, error);
    }
    error = "nobody uses it by hand";
    return false;
}

Entity Facilities::superchargerFor(Entity pawn, CellPos& stand) const {
    const entt::registry& reg = things_.registry();
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    for (const Entity b : reg.view<const Facility, const Position>()) {
        std::string why;
        if (kindOf(b) != FacilityKind::Supercharger || !reg.get<Facility>(b).autoUse || !canUse(b, pawn, why) ||
            jobs_.reservedByOther(JobTarget{b, CellPos{}}, pawn)) {
            continue;
        }
        const float dist = metres(b, pawn);
        CellPos cell;
        if ((best == kNoEntity || dist < bestDist || (dist == bestDist && b < best)) && standCell(b, cellOf(reg.get<Position>(pawn)), cell)) {
            best = b;
            bestDist = dist;
            stand = cell;
        }
    }
    return best;
}

// ---- Commands -----------------------------------------------------------------------------------

bool Facilities::command(Entity building, const std::string& action, Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    const FacilityKind kind = kindOf(building);
    if (links_.burials != nullptr && things_.spawned(building) && (kind == FacilityKind::Burial || isBody(building))) {
        return links_.burials->command(building, action, pawn, error);
    }
    if (kind == FacilityKind::None || !things_.spawned(building)) {
        error = "that building has nothing to order";
        return false;
    }
    const std::vector<FacilityAction> offered = actions(building);
    const auto at = std::find_if(offered.begin(), offered.end(), [&](const FacilityAction& a) { return a.id == action; });
    if (at == offered.end()) {
        error = "it can't do that";
        return false;
    }
    if (!at->blocked.empty()) {
        error = at->blocked;
        return false;
    }
    if (kind == FacilityKind::Oil) {
        return links_.oil->command(building, action, error);
    }
    if (kind == FacilityKind::Pool) {
        return links_.pools->command(building, action, error);
    }
    Facility& f = reg.get<Facility>(building);
    if (facStartsWith(action, "mode:")) {
        const std::string mode = action.substr(5);
        f.mode = f.mode == mode ? std::string() : mode;
        return true;
    }
    if (facStartsWith(action, "machines:")) {
        return orderMachines(action.substr(9));
    }
    if (facStartsWith(action, "relic:")) {
        const DefId item = defs_.idOf("Things", action.substr(6));
        if (!item.valid() || !takeStored(item, 1)) {
            error = "that relic isn't in storage any more";
            return false;
        }
        f.mode = defs_.get(item).defName();
        return true;
    }
    if (action == "takeRelic") {
        drop(defs_.idOf("Things", f.mode), 1, cellOf(reg.get<Position>(building)));
        f.mode.clear();
        return true;
    }
    if (action == "auto") {
        f.autoUse = !f.autoUse;
        return true;
    }
    if (action == "cancel") {
        f.wanted = kNoEntity;
        return true;
    }
    if (action == "stop") {
        f.needed = 0.0;
        f.progress = 0.0;
        f.mode.clear();
        return true;
    }
    if (action == "open") {
        return takeOut(building, error);
    }
    if (action == "putDown") {
        const Entity who = f.held;
        unchain(building, f);
        health_.kill(who, DeathCause::Wounds);
        return true;
    }
    if (action != "enter" && action != "use") {
        error = "it can't do that";
        return false;
    }
    if (!canUse(building, pawn, error)) {
        return false;
    }
    if (!things_.spawned(pawn)) {
        error = "that person isn't here";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        if (!holdsPeople(kind) && kind != FacilityKind::Platform) {
            error = "they can't walk";
            return false;
        }
        f.wanted = pawn;  // a hauler carries them
        return true;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        // The player walks this one: it uses the building when it stands beside it.
        const CellPos c = cellOf(reg.get<Position>(pawn));
        const CellRect rect = reg.get<Footprint>(building).rect();
        if (facRectGap(CellRect{c.x, c.y, 1, 1, c.level}, rect) > kFacTouchM) {
            error = "walk up to it first";
            return false;
        }
        return arrive(building, pawn, error);
    }
    return jobs_.orderUse(pawn, building, error);
}

// ---- Effects other systems ask for --------------------------------------------------------------

bool Facilities::recreationAllowed(Entity building, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    switch (kindOf(building)) {
        case FacilityKind::Burial:
            return links_.burials != nullptr ? links_.burials->worthVisiting(building, pawn)
                                             : reg.get<Facility>(building).held != kNoEntity;  // an empty grave is nothing to visit
        case FacilityKind::Focus:
            return num(building, "relics", 0.0) <= 0.0 || !reg.get<Facility>(building).mode.empty();
        case FacilityKind::SmokePot: {
            if (links_.drugs == nullptr || !jobs_.fuel().canUse(building, static_cast<float>(num(building, "leaves", 4.0)))) {
                return false;
            }
            const std::string drug = defs_.get(reg.get<Thing>(building).def).text("facility.drug", "SmokeleafJoint");
            return links_.drugs->eligible(pawn) && links_.drugs->entryFor(pawn, drug).forJoy && severity(pawn, "SmokeleafHigh") < 0.1f;
        }
        default:
            return true;
    }
}

float Facilities::recreationFactor(Entity building, Entity) const {
    if (kindOf(building) != FacilityKind::DanceLight) {
        return 1.0f;
    }
    float speakers = 0.0f;
    for (const Entity b : things_.registry().view<const Facility, const Position>()) {
        if (kindOf(b) == FacilityKind::Speaker && metres(b, building) <= static_cast<float>(num(b, "radius", 12.0)) && runs(b)) {
            speakers += 1.0f;
        }
    }
    return 1.0f + 0.2f * std::min(speakers, 3.0f);  // ours
}

void Facilities::recreated(Entity building, Entity pawn, bool starting) {
    entt::registry& reg = things_.registry();
    const FacilityKind kind = kindOf(building);
    if (kind == FacilityKind::SmokePot && starting && links_.drugs != nullptr) {
        const DefId drug = defs_.idOf("Things", defs_.get(reg.get<Thing>(building).def).text("facility.drug", "SmokeleafJoint"));
        jobs_.fuel().use(building, static_cast<float>(num(building, "leaves", 4.0)));
        links_.drugs->takeDose(pawn, drug, time_.seconds);
    } else if (kind == FacilityKind::Burial && starting && links_.burials != nullptr) {
        links_.burials->visited(building, pawn);
    } else if (kind == FacilityKind::Focus) {
        if (Attunement* a = reg.try_get<Attunement>(pawn); a != nullptr && time_.tick) {
            a->focus = std::min(1.0f, a->focus + static_cast<float>(num(building, "focusPerDay", 0.5) / kFacDay));
        }
    }
}

float Facilities::benchFactor(Entity bench) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(bench) || !reg.all_of<Position>(bench)) {
        return 1.0f;
    }
    float best[2] = {0.0f, 0.0f};  // the two that help most count
    for (const Entity b : reg.view<const Facility, const Position>()) {
        if (kindOf(b) != FacilityKind::Tools || reg.any_of<ConstructionSite, MarkedForDeconstruct>(b) || !runs(b) ||
            metres(b, bench) > static_cast<float>(num(b, "radius", 8.0))) {
            continue;
        }
        const float help = static_cast<float>(num(b, "workSpeed", 0.06));
        if (help > best[0]) {
            best[1] = best[0];
            best[0] = help;
        } else {
            best[1] = std::max(best[1], help);
        }
    }
    return 1.0f + best[0] + best[1];
}

bool Facilities::soothed(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn) || (sensitivity_ && sensitivity_(pawn) <= 0.0f)) {
        return false;
    }
    for (const Entity b : reg.view<const Facility, const Position>()) {
        if (kindOf(b) == FacilityKind::Soother && runs(b) && metres(b, pawn) <= static_cast<float>(num(b, "radius", 14.9))) {
            return true;
        }
    }
    return false;
}

float Facilities::partyFactor(CellPos cell) const {
    const entt::registry& reg = things_.registry();
    float speakers = 0.0f;
    float lights = 0.0f;
    for (const Entity b : reg.view<const Facility, const Position>()) {
        const FacilityKind kind = kindOf(b);
        if ((kind != FacilityKind::Speaker && kind != FacilityKind::DanceLight) || !runs(b)) {
            continue;
        }
        const Position& at = reg.get<Position>(b);
        const float d = std::hypot(at.x - (static_cast<float>(cell.x) + 0.5f), at.y - (static_cast<float>(cell.y) + 0.5f));
        if (at.level == cell.level && d <= static_cast<float>(num(b, "radius", 12.0))) {
            (kind == FacilityKind::Speaker ? speakers : lights) += 1.0f;
        }
    }
    return 1.0f + 0.2f * std::min(speakers, 3.0f) + 0.2f * std::min(lights, 1.0f);  // ours
}

namespace {

// A running building of one kind right beside another building.
template <typename Test>
Entity facBeside(const entt::registry& reg, Entity building, Test&& test) {
    const Footprint* own = reg.valid(building) ? reg.try_get<Footprint>(building) : nullptr;
    if (own == nullptr) {
        return kNoEntity;
    }
    for (const Entity b : reg.view<const Facility, const Footprint, const Position>()) {
        if (facRectGap(own->rect(), reg.get<Footprint>(b).rect()) <= 1.0f && test(b)) {
            return b;
        }
    }
    return kNoEntity;
}

}  // namespace

float Facilities::sleepFactor(Entity bed) const {
    const Entity b = facBeside(things_.registry(), bed, [&](Entity e) { return kindOf(e) == FacilityKind::SleepBoost && runs(e); });
    return b != kNoEntity ? static_cast<float>(num(b, "rest", 1.35)) : 1.0f;
}

float Facilities::sleepHunger(Entity bed) const {
    const Entity b = facBeside(things_.registry(), bed, [&](Entity e) { return kindOf(e) == FacilityKind::SleepBoost && runs(e); });
    return b != kNoEntity ? static_cast<float>(num(b, "hunger", 1.2)) : 1.0f;
}

float Facilities::learningFactor(Entity pawn) const { return severity(pawn, "NeuralSupercharge") > 0.0f ? 1.25f : 1.0f; }

float Facilities::moveFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<ColonyMech>(pawn)) {
        return 1.0f;
    }
    for (const Entity b : reg.view<const Facility, const Position>()) {
        if (kindOf(b) == FacilityKind::Booster && metres(b, pawn) <= static_cast<float>(num(b, "radius", 9.9)) && runs(b)) {
            return static_cast<float>(num(b, "move", 1.15));
        }
    }
    return 1.0f;
}

bool Facilities::inStasis(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<InsideFacility>(pawn);
}

bool Facilities::slabSleeper(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Entity bed = jobs_.bedOf(pawn);
    return bed != kNoEntity && reg.all_of<Thing>(bed) && defs_.get(reg.get<Thing>(bed).def).flag("building.slab");
}

// Beacons in the corners of a rectangle at least 5 m on a side frame a landing place, as RimWorld's ship landing pads.
std::vector<CellPos> Facilities::beaconCells() const {
    const entt::registry& reg = things_.registry();
    std::vector<CellPos> posts;
    for (const Entity b : reg.view<const Facility, const Position>()) {
        const CellPos c = cellOf(reg.get<Position>(b));
        if (kindOf(b) == FacilityKind::Beacon && c.level == 0 && runs(b)) {
            posts.push_back(c);
        }
    }
    std::sort(posts.begin(), posts.end(), [](const CellPos& a, const CellPos& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    const auto has = [&](int x, int y) {
        return std::any_of(posts.begin(), posts.end(), [&](const CellPos& c) { return c.x == x && c.y == y; });
    };
    std::vector<CellPos> cells;
    for (const CellPos& a : posts) {
        for (const CellPos& b : posts) {
            if (b.x - a.x < 6 || b.y - a.y < 6 || b.x - a.x > 40 || b.y - a.y > 40 || !has(a.x, b.y) || !has(b.x, a.y)) {
                continue;
            }
            for (int y = a.y + 1; y < b.y; ++y) {
                for (int x = a.x + 1; x < b.x; ++x) {
                    cells.push_back(CellPos{x, y, 0});
                }
            }
            return cells;  // the first pad found; one is enough for the landing site search
        }
    }
    return cells;
}

// ---- Speeches -----------------------------------------------------------------------------------

bool Facilities::startSpeech(Entity lectern, Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    const int64_t until = time_.seconds + static_cast<int64_t>(kFacHour * num(lectern, "hours", 1.0));
    const Position at = reg.get<Position>(lectern);
    std::vector<Entity> crowd;
    for (const Entity p : reg.view<const Worker, const Position>()) {
        if (p != pawn && isPerson(p) && !strangerBody(p) && !reg.all_of<Fighter>(p) && !health_.incapacitated(p)) {
            crowd.push_back(p);
        }
    }
    std::sort(crowd.begin(), crowd.end());
    // Places in rings round the lectern, two metres out and more.
    std::vector<CellPos> seats;
    const CellPos centre = cellOf(at);
    for (int ring = 2; ring <= 6; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                const CellPos c{centre.x + dx, centre.y + dy, centre.level};
                if (std::max(std::abs(dx), std::abs(dy)) == ring && map_.inBounds(c) && map_.walkable(c) &&
                    (map_.buildingAt(c) == kNoEntity || map_.passage(c) == Passage::Open)) {
                    seats.push_back(c);
                }
            }
        }
    }
    const float joy = static_cast<float>(num(lectern, "joyPerHour", 0.1));
    size_t seat = 0;
    int listeners = 0;
    for (const Entity p : crowd) {
        std::string ignored;
        while (seat < seats.size() && !jobs_.partyCellOk(p, seats[seat])) {
            ++seat;
        }
        if (seat < seats.size() && jobs_.startParty(p, seats[seat], until, joy, ignored)) {
            ++seat;
            ++listeners;
        }
    }
    if (listeners == 0) {
        error = "nobody is free to listen";
        return false;
    }
    Facility& f = reg.get<Facility>(lectern);
    f.wanted = kNoEntity;
    f.since = time_.seconds;
    f.needed = static_cast<double>(until - time_.seconds);
    f.speaker = pawn;
    f.readyAt = until;
    note(lectern, pawn, nameOf(pawn) + " starts a speech to " + std::to_string(listeners) + (listeners == 1 ? " listener." : " listeners."));
    return true;
}

void Facilities::endSpeech(Entity lectern, Facility& f) {
    entt::registry& reg = things_.registry();
    const Entity speaker = f.speaker;
    f.speaker = kNoEntity;
    f.needed = 0.0;
    f.readyAt = time_.seconds + static_cast<int64_t>(kFacDay * num(lectern, "cooldownDays", 10.0));
    if (!reg.valid(speaker) || health_.incapacitated(speaker) || links_.mood == nullptr) {
        return;
    }
    // A better talker is less likely to make a fool of itself (chances ours; the moods are RimWorld's -8 to +10).
    const double quality = unit(lectern, 0x5BEEC4ULL) * 0.7 + 0.04 * jobs_.skillLevel(speaker, "Social");
    const char* trigger = quality < 0.15 ? "SpeechTerrible" : quality < 0.35 ? "SpeechPoor" : quality < 0.8 ? "SpeechGood" : "SpeechInspiring";
    std::vector<Entity> heard;
    for (const Entity p : reg.view<const Worker, const Position>()) {
        if (p != speaker && isPerson(p) && !strangerBody(p) && !health_.incapacitated(p) &&
            metres(p, lectern) <= static_cast<float>(num(lectern, "radius", 10.0))) {
            heard.push_back(p);
        }
    }
    std::sort(heard.begin(), heard.end());
    for (const Entity p : heard) {
        links_.mood->remember(p, trigger, time_.seconds);
    }
    jobs_.addSkillXp(speaker, "Social", 1000.0);
    const std::string how = quality < 0.15 ? " made a terrible speech." : quality < 0.35 ? " made a poor speech."
                            : quality < 0.8 ? " made a good speech." : " made an inspiring speech.";
    note(lectern, speaker, nameOf(speaker) + how);
}

// ---- Genes --------------------------------------------------------------------------------------

// The genes a machine can copy: any that isn't only looks, in the person's own order.
std::vector<std::string> Facilities::spareGenes(Entity pawn) const {
    std::vector<std::string> out;
    const PawnGenes* genes = things_.registry().try_get<PawnGenes>(pawn);
    if (genes == nullptr) {
        return out;
    }
    for (const std::string& g : genes->genes) {
        const Def* def = defs_.find("Genes", g);
        if (def != nullptr && def->text("category") != "Cosmetic") {
            out.push_back(g);
        }
    }
    return out;
}

std::vector<Entity> Facilities::banksNear(Entity building) const {
    std::vector<Entity> banks;
    const entt::registry& reg = things_.registry();
    for (const Entity b : reg.view<const Facility, const Position>()) {
        if (kindOf(b) == FacilityKind::GeneBank && metres(b, building) <= static_cast<float>(num(b, "radius", 11.0)) && runs(b)) {
            banks.push_back(b);
        }
    }
    std::sort(banks.begin(), banks.end());
    return banks;
}

std::vector<std::string> Facilities::bankedGenes(Entity building) const {
    std::vector<std::string> out;
    for (const Entity b : banksNear(building)) {
        for (const std::string& g : things_.registry().get<Facility>(b).genes) {
            if (std::find(out.begin(), out.end(), g) == out.end()) {
                out.push_back(g);
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// ---- Cycles -------------------------------------------------------------------------------------

void Facilities::sculpt(Entity building, Entity pawn, const std::string& mode) {
    entt::registry& reg = things_.registry();
    Health* h = reg.try_get<Health>(pawn);
    if (h == nullptr) {
        return;
    }
    const auto permanent = [&](const Injury& i) {
        const std::string& name = defs_.get(i.hediff).defName();
        return name == "Scar" || name == "OldWound";
    };
    if (mode == "medic") {
        std::erase_if(h->injuries, [&](const Injury& i) { return !permanent(i); });
        for (MissingPart& m : h->missing) {
            m.tendQuality = std::max(m.tendQuality, 1.0f);
        }
        h->bloodLoss = 0.0f;
        if (!h->diseases.empty()) {
            const auto worst = std::max_element(h->diseases.begin(), h->diseases.end(),
                                                [](const Disease& a, const Disease& b) { return a.severity < b.severity; });
            h->diseases.erase(worst);
        }
    } else if (mode == "regenerate") {
        // A lost part first, else a scar.
        if (!h->missing.empty()) {
            h->missing.erase(h->missing.begin());
        } else if (const auto scar = std::find_if(h->injuries.begin(), h->injuries.end(), permanent); scar != h->injuries.end()) {
            h->injuries.erase(scar);
        }
    } else if (mode == "age") {
        if (Colonist* c = reg.try_get<Colonist>(pawn)) {
            c->age = std::max({kAdultAge, static_cast<int>(num(building, "youngest", 21.0)), c->age - 1});
        }
    } else if (mode == "pleasure" && links_.mood != nullptr) {
        links_.mood->remember(pawn, "BiosculpterPleasure", time_.seconds);
    }
    h->dirty = true;
    health_.refresh(pawn);
}

void Facilities::finishCycle(Entity building, Facility& f) {
    entt::registry& reg = things_.registry();
    const Entity who = f.held;
    const std::string mode = f.mode;
    const FacilityKind kind = kindOf(building);
    const std::string name = nameOf(who);
    std::string error;
    if (!takeOut(building, error)) {
        return;  // no room to get out: tried again next second
    }
    if (kind == FacilityKind::Biosculpter) {
        sculpt(building, who, mode);
        if (Needs* needs = reg.try_get<Needs>(who)) {
            needs->food = 1.0f;
            needs->rest = 1.0f;
        }
        note(building, who, name + " steps out of the biosculpter pod, its cycle done.");
    } else if (kind == FacilityKind::Subcore) {
        const std::string item = defs_.get(reg.get<Thing>(building).def).text("facility.makes");
        drop(defs_.idOf("Things", item), 1, cellOf(reg.get<Position>(building)));
        if (num(building, "kills", 0.0) > 0.0) {
            health_.kill(who, DeathCause::VitalPartLost);
            note(building, who, "The scan is done: a " + labelOf("Things", item) + ". " + name + " did not survive it.");
        } else {
            setSeverity(who, "ScanningSickness", 1.0f);
            note(building, who, "The scan of " + name + " is done: a " + labelOf("Things", item) + ".");
        }
    } else if (kind == FacilityKind::GeneExtractor) {
        const std::vector<std::string> genes = spareGenes(who);
        if (!genes.empty()) {
            const std::string& gene = genes[static_cast<size_t>(unit(building, 0x6E4EULL) * static_cast<double>(genes.size())) % genes.size()];
            for (const Entity bank : banksNear(building)) {
                Facility& b = reg.get<Facility>(bank);
                if (static_cast<double>(b.genes.size()) < num(bank, "genes", 4.0)) {
                    b.genes.push_back(gene);
                    note(bank, who, "The gene bank stored " + labelOf("Genes", gene) + " from " + name + ".");
                    break;
                }
            }
        }
        setSeverity(who, "GeneShock", 1.0f);
        setSeverity(who, "GenesRegrowing", 1.0f);
    } else if (kind == FacilityKind::GeneAssembler) {
        reg.get_or_emplace<ExtraGenes>(who).genes.push_back(mode);
        if (links_.remakeGenes) {
            links_.remakeGenes(who);
        }
        setSeverity(who, "GeneShock", 1.0f);
        note(building, who, name + " now has the gene " + labelOf("Genes", mode) + ".");
    }
}

// ---- Growth vat and holding platform -------------------------------------------------------------

int Facilities::onMap(DefId item) const {
    int total = 0;
    for (const auto [e, thing, stack] : things_.registry().view<const Thing, const StackCount>().each()) {
        total += thing.def == item ? stack.count : 0;
    }
    return total;
}

// Grows the chosen body from what lies in storage. "Keep one ready" waits until the last one has been used.
void Facilities::stepVat(Entity vat, Facility& f, int64_t now) {
    if (f.mode.empty() || !runs(vat)) {
        return;
    }
    const DefId body = defs_.idOf("Things", f.mode);
    if (f.needed <= 0.0) {
        if (now % 60 != 0 || (f.autoUse && onMap(body) > 0)) {
            return;
        }
        const auto costs = cycleCosts(vat, f.mode);
        if (!payNeeds(costs, nullptr)) {
            return;
        }
        for (const auto& [item, count] : costs) {
            takeStored(item, count);
        }
        f.progress = 0.0;
        f.needed = kFacHour * num(vat, ("cycles." + f.mode + ".hours").c_str(), 24.0);
        f.since = now;
        return;
    }
    f.progress += 1.0;
    if (f.progress >= f.needed) {
        drop(body, 1, cellOf(things_.registry().get<Position>(vat)));
        note(vat, kNoEntity, "The growth vat finished a " + labelOf("Things", f.mode) + ".");
        f.needed = 0.0;
        f.progress = 0.0;
        if (!f.autoUse) {
            f.mode.clear();
        }
    }
}

bool Facilities::canChain(Entity building, Entity creature, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(creature) || !reg.all_of<Animal, Health, Thing>(creature) ||
        !defs_.get(reg.get<Thing>(creature).def).flag("race.chitinid")) {
        why = "only insects of the brood";
        return false;
    }
    if (reg.get<Health>(creature).dead) {
        why = "it is dead";
        return false;
    }
    if (reg.get<Facility>(building).held != kNoEntity) {
        why = "it is taken";
        return false;
    }
    if (reg.all_of<InsideFacility>(creature)) {
        why = "it is chained up already";
        return false;
    }
    if (!health_.incapacitated(creature)) {
        why = "it has to be down first";
        return false;
    }
    return true;
}

// The creature stays on the map, on the platform, so it is seen; the Chained condition keeps it down.
void Facilities::chain(Entity platform, Entity creature) {
    entt::registry& reg = things_.registry();
    Facility& f = reg.get<Facility>(platform);
    Position& at = reg.get<Position>(creature);
    const Position& middle = reg.get<Position>(platform);
    reg.emplace_or_replace<InsideFacility>(creature, InsideFacility{platform, cellOf(middle)});
    at.x = middle.x;
    at.y = middle.y;
    at.level = middle.level;
    if (Mover* mover = reg.try_get<Mover>(creature)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    // Its wounds are closed: it is worth more alive.
    Health& h = reg.get<Health>(creature);
    for (Injury& i : h.injuries) {
        i.tendQuality = std::max(i.tendQuality, 1.0f);
    }
    for (MissingPart& m : h.missing) {
        m.tendQuality = std::max(m.tendQuality, 1.0f);
    }
    h.dirty = true;
    setSeverity(creature, "Chained", 1.0f);
    health_.refresh(creature);
    f.held = creature;
    f.wanted = kNoEntity;
    f.since = time_.seconds;
    f.progress = 0.0;
    f.needed = 0.0;
    note(platform, creature, "The " + nameOf(creature) + " is chained to the holding platform.");
}

void Facilities::unchain(Entity platform, Facility& f) {
    entt::registry& reg = things_.registry();
    const Entity who = f.held;
    f.held = kNoEntity;
    f.progress = 0.0;
    f.since = time_.seconds;
    if (reg.valid(who)) {
        reg.remove<InsideFacility>(who);
        setSeverity(who, "Chained", 0.0f);
        health_.refresh(who);
    }
    (void)platform;
}

double Facilities::ichorPerDay(Entity platform, Entity creature) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(creature) ? num(platform, "perDay", 4.0) * defs_.get(reg.get<Thing>(creature).def).number("race.baseBodySize", 1.0) : 0.0;
}

// The average number of days until it breaks loose.
double Facilities::escapeDays(Entity platform) const {
    const Room* room = links_.rooms != nullptr ? links_.rooms->roomOf(cellOf(things_.registry().get<Position>(platform))) : nullptr;
    return room != nullptr && room->enclosed() ? num(platform, "escapeDays", 60.0) : num(platform, "escapeDaysOutside", 15.0);
}

void Facilities::stepPlatform(Entity platform, Facility& f, int64_t now) {
    entt::registry& reg = things_.registry();
    if (f.held == kNoEntity) {
        return;
    }
    const Entity who = f.held;
    if (!things_.spawned(who) || reg.get<Health>(who).dead) {
        unchain(platform, f);
        return;
    }
    f.progress += ichorPerDay(platform, who) / kFacDay;
    if (f.progress >= 1.0) {
        f.progress -= 1.0;
        drop(defs_.idOf("Things", defs_.get(reg.get<Thing>(platform).def).text("facility.makes")), 1, cellOf(reg.get<Position>(platform)));
    }
    if (now % kSecondsPerHour != 0) {
        return;
    }
    if (Animal* animal = reg.try_get<Animal>(who)) {
        animal->food = static_cast<float>(defs_.get(reg.get<Thing>(who).def).number("race.baseBodySize", 1.0));  // fed through a tube
        animal->foodAt = now;
    }
    const HitPoints* hp = reg.try_get<HitPoints>(platform);
    const bool broken = hp != nullptr && hp->current * 2 < hp->max;
    if (broken || unit(platform, 0xC4A1ULL) < 1.0 / (24.0 * std::max(0.1, escapeDays(platform)))) {
        const std::string name = nameOf(who);
        unchain(platform, f);
        note(platform, who, "The " + name + " broke its chains and is loose!");
    }
}

// ---- The machine workshop -----------------------------------------------------------------------

std::vector<Entity> Facilities::machines() const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> out;
    for (const Entity m : reg.view<const ColonyMech, const Health>()) {
        if (!reg.get<Health>(m).dead) {
            out.push_back(m);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

int Facilities::bandwidth() const {
    int total = 0;
    bool any = false;
    for (const Entity b : things_.registry().view<const Facility, const Position>()) {
        const FacilityKind kind = kindOf(b);
        any = any || kind == FacilityKind::Gestator || kind == FacilityKind::BandNode || kind == FacilityKind::Recharger;
        total += kind == FacilityKind::BandNode && runs(b) ? static_cast<int>(num(b, "bandwidth", 1.0)) : 0;
    }
    // A mechanitor's own 6 in RimWorld; ours needs no implant for the first 6, and every binder adds more.
    return (any || total > 0 ? total + 6 : 0) + (links_.binderBandwidth ? links_.binderBandwidth() : 0);
}

int Facilities::bandwidthUsed() const {
    const entt::registry& reg = things_.registry();
    int used = 0;
    const auto cost = [&](const Def& def) { return std::max(1, static_cast<int>(def.integer("race.bandwidth", 1))); };
    for (const Entity m : machines()) {
        used += cost(defs_.get(reg.get<Thing>(m).def));
    }
    for (const Entity b : reg.view<const Facility, const Position>()) {
        const Facility& f = reg.get<Facility>(b);
        if (kindOf(b) == FacilityKind::Gestator && f.needed > 0.0) {
            if (const Def* def = defs_.find("Things", f.mode)) {
                used += cost(*def);
            }
        }
    }
    return used;
}

bool Facilities::canGrow(Entity gestator, const Recipe& recipe, std::string* why) const {
    if (!recipe.mech.valid()) {
        return true;
    }
    const auto no = [&](const char* text) {
        if (why != nullptr) {
            *why = text;
        }
        return false;
    };
    if (kindOf(gestator) != FacilityKind::Gestator) {
        return no("machines grow in a gestator");
    }
    if (things_.registry().get<Facility>(gestator).needed > 0.0) {
        return no("it is growing a machine");
    }
    const int cost = std::max(1, static_cast<int>(defs_.get(recipe.mech).integer("race.bandwidth", 1)));
    return bandwidthUsed() + cost <= bandwidth() ? true : no("not enough bandwidth: build a band node or link a binder");
}

bool Facilities::grow(Entity gestator, const Recipe& recipe, std::string& error) {
    if (!recipe.mech.valid()) {
        return true;
    }
    if (!canGrow(gestator, recipe, &error)) {
        return false;
    }
    Facility& f = things_.registry().get<Facility>(gestator);
    f.mode = defs_.get(recipe.mech).defName();
    f.progress = 0.0;
    f.needed = kFacDay * std::max(0.01, static_cast<double>(recipe.growDays));
    // A body grown in a vat goes in first, and only the rest is left to do.
    const DefId body = bodyFor(recipe.mech);
    if (body.valid() && stored(body) > 0 && takeStored(body, 1)) {
        f.needed *= defs_.get(body).number("machineBody.growTime", 0.5);
        note(gestator, kNoEntity, "The gestator took a " + defs_.get(body).text("label") + " from storage: the " +
                                      labelOf("Things", f.mode) + " grows in half the time.");
    }
    f.since = time_.seconds;
    return true;
}

// Light, medium or heavy, by the bandwidth it takes.
DefId Facilities::bodyFor(DefId machine) const {
    if (!machine.valid()) {
        return DefId{};
    }
    const int64_t band = std::max<int64_t>(1, defs_.get(machine).integer("race.bandwidth", 1));
    return defs_.idOf("Things", band >= 4 ? "MechBodyHeavy" : band >= 2 ? "MechBodyMedium" : "MechBodyLight");
}

Entity Facilities::makeMachine(DefId def, CellPos cell) {
    entt::registry& reg = things_.registry();
    const Entity mech = things_.spawn(def, cell);
    if (mech == kNoEntity) {
        return kNoEntity;
    }
    reg.emplace<ColonyMech>(mech);
    const std::string weapon = defs_.get(def).text("race.weapon");
    if (!weapon.empty() && links_.combat != nullptr) {
        const Entity gun = things_.spawn(weapon, cell);
        if (gun != kNoEntity && !links_.combat->equip(mech, gun)) {
            things_.destroy(gun);
        }
    }
    if (worksAt(mech)) {
        jobs_.setMachineWorker(mech, true);
    } else if (links_.fighters != nullptr) {
        std::string ignored;
        links_.fighters->draft(mech, true, ignored);
    }
    return mech;
}

bool Facilities::worksAt(Entity machine) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(machine) && reg.all_of<ColonyMech, Thing>(machine) && defs_.get(reg.get<Thing>(machine).def).has("race.worker");
}

void Facilities::letGo(Entity machine) {
    jobs_.setMachineWorker(machine, false);
    things_.registry().remove<ColonyMech>(machine);
}

bool Facilities::orderMachines(const std::string& order) {
    const entt::registry& reg = things_.registry();
    bool known = false;
    for (const MechOrder o : {MechOrder::Guard, MechOrder::Follow, MechOrder::Recharge}) {
        if (order == mechOrderName(o)) {
            order_ = o;
            known = true;
        }
    }
    if (!known) {
        return false;
    }
    if (links_.orderedAll) {
        links_.orderedAll();
    }
    if (order_ == MechOrder::Guard && links_.fighters != nullptr) {
        for (const Entity m : machines()) {
            std::string ignored;
            if (things_.spawned(m)) {
                links_.fighters->orderMove(m, cellOf(reg.get<Position>(m)), ignored);  // hold where it stands
            }
        }
    }
    return true;
}

// The colony's machines: their energy, their chargers, and where the standing order sends them.
void Facilities::stepMachines(int64_t now) {
    entt::registry& reg = things_.registry();
    const std::vector<Entity> all = machines();
    if (all.empty()) {
        return;
    }
    std::vector<Entity> chargers;
    for (const Entity b : reg.view<const Facility, const Position>()) {
        if (kindOf(b) == FacilityKind::Recharger && runs(b)) {
            chargers.push_back(b);
        }
    }
    std::sort(chargers.begin(), chargers.end());
    std::vector<Entity> taken;
    const Entity colonyLeader = links_.leader ? links_.leader() : kNoEntity;
    int place = 0;
    for (const Entity m : all) {
        if (!things_.spawned(m)) {
            continue;
        }
        ColonyMech& c = reg.get<ColonyMech>(m);
        const MechOrder order = links_.orderFor ? links_.orderFor(m, order_, colonyLeader) : order_;
        const Entity leader = order == MechOrder::Follow ? colonyLeader : kNoEntity;
        if (c.dormant) {
            // Shut down: a trickle of its own until it can move again.
            c.energy = std::min(1.0f, c.energy + static_cast<float>(0.01 / kFacDay));
            Stunned& s = reg.get_or_emplace<Stunned>(m);
            s.stepsLeft = std::max(s.stepsLeft, 60);
            if (c.energy >= 0.15f) {
                c.dormant = false;
                note(m, m, "A shut-down " + nameOf(m) + " has woken up.");
            }
            continue;
        }
        const Mover* mover = reg.try_get<Mover>(m);
        const Fighter* fighter = reg.try_get<Fighter>(m);
        const bool downed = health_.incapacitated(m);
        bool busy = (mover != nullptr && mover->next < mover->path.size()) || (fighter != nullptr && fighter->target != kNoEntity);
        if (const Worker* worker = reg.try_get<Worker>(m); worker != nullptr && fighter == nullptr) {
            busy = worker->job.type != JobType::None && worker->job.type != JobType::Wait;
        }
        // The charger it is at, or the nearest free one.
        const bool wants = c.charging || c.energy <= 0.05f || order == MechOrder::Recharge;
        Entity charger = kNoEntity;
        float near = 0.0f;
        if (wants && c.energy < 1.0f) {
            for (const Entity b : chargers) {
                const float d = metres(b, m);
                if (std::find(taken.begin(), taken.end(), b) == taken.end() && (charger == kNoEntity || d < near)) {
                    charger = b;
                    near = d;
                }
            }
        }
        // A worker machine is off duty while it works, everything else and it on any other errand is on duty.
        const bool works = order == MechOrder::Work && charger == kNoEntity;
        if (links_.fighters != nullptr && !downed && works == (fighter != nullptr)) {
            std::string ignored;
            links_.fighters->draft(m, !works, ignored);
            fighter = reg.try_get<Fighter>(m);
        }
        if (charger != kNoEntity) {
            taken.push_back(charger);
            c.charging = true;
            if (near <= kFacTouchM) {
                const float gained = std::min(1.0f - c.energy, static_cast<float>(num(charger, "perDay", 0.5) / kFacDay));
                c.energy += gained;
                const Def& def = defs_.get(reg.get<Thing>(m).def);
                c.waste += gained * static_cast<float>(def.number("race.bandwidth", 1.0) * num(charger, "wastePerBandwidth", 5.0));
                if (c.waste >= 1.0f) {
                    c.waste -= 1.0f;
                    drop(defs_.idOf("Things", "Wastepack"), 1, cellOf(reg.get<Position>(charger)));
                }
                if (now % 60 == 0) {
                    // It is mended while it charges (ours: RimWorld's mechanitor does it by hand).
                    Health& h = reg.get<Health>(m);
                    if (!h.injuries.empty()) {
                        Injury& hurt = h.injuries.front();
                        hurt.severity -= static_cast<float>(num(charger, "mendPerDay", 60.0) / 1440.0);
                        if (hurt.severity <= 0.0f) {
                            h.injuries.erase(h.injuries.begin());
                        }
                        h.dirty = true;
                    }
                }
                if (c.energy >= 0.999f) {
                    c.energy = 1.0f;
                    c.charging = false;
                }
                continue;
            }
            if (now % 10 == 0 && links_.fighters != nullptr && !downed) {
                CellPos cell;
                std::string ignored;
                if (standCell(charger, cellOf(reg.get<Position>(m)), cell) && (fighter == nullptr || !(fighter->anchor == cell))) {
                    links_.fighters->orderMove(m, cell, ignored);
                }
            }
        } else {
            c.charging = c.charging && c.energy < 1.0f && !chargers.empty();
            if (leader != kNoEntity && things_.spawned(leader) && !downed && now % 2 == 0 && links_.fighters != nullptr &&
                metres(m, leader) > 7.0f) {
                // Round the leader, each machine in its own spot.
                static constexpr int kRing[8][2] = {{3, 0}, {-3, 0}, {0, 3}, {0, -3}, {3, 3}, {-3, -3}, {3, -3}, {-3, 3}};
                const CellPos at = cellOf(reg.get<Position>(leader));
                const int far = 1 + place / 8;
                const CellPos spot{at.x + kRing[place % 8][0] * far, at.y + kRing[place % 8][1] * far, at.level};
                std::string ignored;
                if (!map_.inBounds(spot) || !links_.fighters->orderMove(m, spot, ignored)) {
                    links_.fighters->orderMove(m, at, ignored);
                }
            }
        }
        ++place;
        c.energy = std::max(0.0f, c.energy - static_cast<float>((busy ? 0.10 : 0.03) / kFacDay));
        if (c.energy <= 0.0f) {
            c.dormant = true;
            c.charging = false;
            jobs_.interrupt(m, "shut down");
            Stunned& s = reg.get_or_emplace<Stunned>(m);  // before it thinks of more work
            s.stepsLeft = std::max(s.stepsLeft, 60);
            note(m, m, nameOf(m) + " ran out of energy and shut down.");
        }
    }
}

// ---- The clock ----------------------------------------------------------------------------------

// Listeners in the player's room, or near it outside, enjoy the music too.
void Facilities::music() {
    entt::registry& reg = things_.registry();
    for (const Entity player : reg.view<const Worker, const Position>()) {
        const Job& job = reg.get<Worker>(player).job;
        if (job.type != JobType::Recreate || job.until == 0 || kindOf(job.thing) != FacilityKind::Instrument) {
            continue;
        }
        const float radius = static_cast<float>(num(job.thing, "radius", 9.0));
        const float perHour = static_cast<float>(num(job.thing, "joyPerHour", 0.12));
        const RoomId room = links_.rooms != nullptr ? links_.rooms->roomAt(cellOf(reg.get<Position>(job.thing))) : kNoRoom;
        for (const auto [p, joy, at] : reg.view<Joy, const Position>().each()) {
            if (p == player || metres(p, job.thing) > radius ||
                (links_.rooms != nullptr && links_.rooms->roomAt(cellOf(at)) != room)) {
                continue;
            }
            const Worker* w = reg.try_get<Worker>(p);
            if (w != nullptr && jobIsLyingDown(w->job)) {
                continue;
            }
            joy.level = std::min(1.0f, joy.level + perHour / static_cast<float>(kSecondsPerHour));
        }
    }
}

// People and bodies whose building was destroyed, taken down or moved come out where they went in.
void Facilities::stepHeld() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> loose;
    for (const auto [who, inside] : reg.view<const InsideFacility>().each()) {
        if (!things_.spawned(inside.building) || !reg.all_of<Facility>(inside.building) || reg.get<Facility>(inside.building).held != who) {
            loose.push_back(who);
        }
    }
    std::sort(loose.begin(), loose.end());
    for (const Entity who : loose) {
        const InsideFacility inside = reg.get<InsideFacility>(who);
        setSeverity(who, "Chained", 0.0f);  // its platform is gone, and the chains with it
        if (reg.valid(inside.building) && reg.all_of<Facility>(inside.building) && reg.get<Facility>(inside.building).held == who) {
            continue;  // the building is being moved: they stay inside
        }
        bool placed = things_.spawned(who);
        for (int ring = 0; ring <= 12 && !placed; ++ring) {
            for (int dy = -ring; dy <= ring && !placed; ++dy) {
                for (int dx = -ring; dx <= ring && !placed; ++dx) {
                    const CellPos c{inside.cell.x + dx, inside.cell.y + dy, inside.cell.level};
                    if (std::max(std::abs(dx), std::abs(dy)) == ring && map_.inBounds(c) && map_.walkable(c)) {
                        placed = things_.spawnAt(who, c, Rot4::North);
                    }
                }
            }
        }
        if (placed) {
            reg.remove<InsideFacility>(who);
        }
    }
}

void Facilities::stepBuildings(int64_t now) {
    entt::registry& reg = things_.registry();
    facEach(reg, [&](Entity b) {
        Facility& f = reg.get<Facility>(b);
        const FacilityKind kind = kindOf(b);
        if (f.held != kNoEntity && !reg.valid(f.held)) {
            f.held = kNoEntity;
            f.needed = 0.0;
        }
        if (kind == FacilityKind::Platform) {
            stepPlatform(b, f, now);
        } else if (kind == FacilityKind::Vat) {
            stepVat(b, f, now);
        }
        if (f.wanted != kNoEntity && (!things_.spawned(f.wanted) || isBody(f.wanted) || !health_.incapacitated(f.wanted))) {
            f.wanted = kNoEntity;
        }
        if (holdsPeople(kind) && f.held != kNoEntity && f.needed > 0.0) {
            if (runs(b)) {
                f.unpowered = 0;
                f.progress += 1.0;
                if (f.progress >= f.needed) {
                    finishCycle(b, f);
                }
            } else if (++f.unpowered >= kSecondsPerDay) {
                const Entity who = f.held;
                std::string ignored;
                if (takeOut(b, ignored)) {
                    setSeverity(who, "ScanningSickness", 1.0f);
                    note(b, who, nameOf(who) + " was put out of the machine: it had no power for a day.");
                }
            }
            return;
        }
        switch (kind) {
            case FacilityKind::Supercharger:
                f.progress = std::min(f.progress + (runs(b) ? 1.0 : 0.0), kFacHour * num(b, "chargeHours", 24.0));
                break;
            case FacilityKind::Gestator:
                if (f.needed > 0.0 && runs(b)) {
                    f.progress += 1.0;
                    if (f.progress >= f.needed) {
                        CellPos cell;
                        const DefId def = defs_.idOf("Things", f.mode);
                        const CellRect rect = reg.get<Footprint>(b).rect();
                        bool found = false;
                        for (int y = rect.minY - 2; y <= rect.minY + rect.sizeY + 1 && !found; ++y) {
                            for (int x = rect.minX - 2; x <= rect.minX + rect.sizeX + 1 && !found; ++x) {
                                cell = CellPos{x, y, rect.level};
                                found = map_.inBounds(cell) && map_.walkable(cell) && map_.buildingAt(cell) == kNoEntity;
                            }
                        }
                        if (found) {
                            const Entity mech = makeMachine(def, cell);
                            f.needed = 0.0;
                            f.progress = 0.0;
                            f.mode.clear();
                            note(b, mech, "A new machine is ready: " + nameOf(mech) + ".");
                        }
                    }
                }
                break;
            case FacilityKind::WasteMaker:
                f.progress += runs(b) ? 1.0 : 0.0;
                if (f.progress >= kFacDay * num(b, "wasteDays", 3.0)) {
                    f.progress = 0.0;
                    drop(defs_.idOf("Things", defs_.get(reg.get<Thing>(b).def).text("facility.makes", "Wastepack")),
                         static_cast<int>(num(b, "makesCount", 1.0)), cellOf(reg.get<Position>(b)));
                }
                break;
            case FacilityKind::SiteScanner:
                if (runs(b) && map_.roof(cellOf(reg.get<Position>(b))) == Roof::None) {
                    f.progress += 1.0;
                    if (f.progress >= kFacDay * num(b, "scanDays", 6.0)) {
                        uint32_t id = 0;
                        std::string error;
                        f.progress = 0.0;
                        if (links_.quests != nullptr && links_.quests->offerRandom(id, error)) {
                            note(b, kNoEntity, "The orbital scanner picked up a signal: a new quest.");
                        } else {
                            f.progress = kFacDay * num(b, "scanDays", 6.0) - kFacHour;  // no quest fits now: it listens on
                        }
                    }
                }
                break;
            case FacilityKind::AirPump:
                if (now % 5 == 0 && links_.gas != nullptr && links_.rooms != nullptr && links_.gas->count() > 0 && runs(b)) {
                    const Room* room = links_.rooms->roomOf(cellOf(reg.get<Position>(b)));
                    if (room != nullptr && room->enclosed()) {
                        const auto cells = links_.rooms->cellsOf(*room);
                        links_.gas->clear(std::vector<CellPos>(cells.begin(), cells.end()), static_cast<int>(num(b, "clears", 8.0)));
                    }
                }
                break;
            case FacilityKind::Lectern:
                if (f.needed > 0.0 && now >= f.readyAt) {
                    endSpeech(b, f);
                }
                break;
            default:
                break;
        }
    });
}

// The dead that lie about, the smoke of the autobongs, and the after-effects that wear off.
void Facilities::stepMinute(int64_t now) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> bodies;
    for (const Entity e : reg.view<const Health, const Position>(entt::exclude<LyingDead>)) {
        if (reg.get<Health>(e).dead) {
            bodies.push_back(e);
        }
    }
    for (const Entity e : bodies) {
        if (isBody(e)) {
            reg.emplace<LyingDead>(e, LyingDead{now});
        }
    }
    for (const char* name : {"NeuralSupercharge", "GeneShock", "GenesRegrowing", "ScanningSickness"}) {
        const Def* def = defs_.find("Hediffs", name);
        if (def == nullptr) {
            continue;
        }
        const DefId id = defs_.idOf("Hediffs", name);
        const float fall = static_cast<float>(def->number("severityFallPerDay", 1.0)) / 1440.0f;
        std::vector<Entity> have;
        for (const auto [e, health] : reg.view<const Health>().each()) {
            if (!health.dead && !inStasis(e) &&
                std::any_of(health.environment.begin(), health.environment.end(), [&](const EnvironmentHediff& x) { return x.def == id; })) {
                have.push_back(e);
            }
        }
        for (const Entity e : have) {
            health_.setEnvironmentSeverity(e, id, std::max(0.0f, health_.environmentSeverity(e, id) - fall));
        }
    }
    if (links_.drugs == nullptr) {
        return;
    }
    facEach(reg, [&](Entity b) {
        if (kindOf(b) != FacilityKind::SmokeCloud || !runs(b) || !jobs_.fuel().lit(b)) {
            return;
        }
        const float radius = static_cast<float>(num(b, "radius", 5.0));
        const RoomId room = links_.rooms != nullptr ? links_.rooms->roomAt(cellOf(reg.get<Position>(b))) : kNoRoom;
        std::vector<Entity> near;
        for (const Entity p : reg.view<const Health, const Position>()) {
            if (isPerson(p) && metres(p, b) <= radius && !health_.incapacitated(p) &&
                (links_.rooms == nullptr || links_.rooms->roomAt(cellOf(reg.get<Position>(p))) == room)) {
                near.push_back(p);
            }
        }
        std::sort(near.begin(), near.end());
        const DefId drug = defs_.idOf("Things", defs_.get(reg.get<Thing>(b).def).text("facility.drug", "SmokeleafJoint"));
        for (const Entity p : near) {
            links_.drugs->breathe(p, drug, static_cast<float>(num(b, "perMinute", 0.2)));
        }
    });
}

// Waste left under the open sky leaks.
void Facilities::stepHour(int64_t now) {
    if (links_.gas == nullptr || (now / kSecondsPerHour) % 6 != 0) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const DefId waste = defs_.idOf("Things", "Wastepack");
    std::vector<Entity> packs;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.def == waste && map_.roof(cellOf(pos)) == Roof::None) {
            packs.push_back(e);
        }
    }
    std::sort(packs.begin(), packs.end());
    for (const Entity e : packs) {
        const Position& at = reg.get<Position>(e);
        if (at.level == 0) {
            links_.gas->release(GasKind::Tox, at.x, at.y, 1.5f, 60);
        }
    }
}

void Facilities::step() {
    const entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    if (now % 60 == 0) {
        stepMinute(now);
    }
    if (reg.view<const Facility>().empty() && reg.view<const InsideFacility>().empty() && reg.view<const ColonyMech>().empty()) {
        if (now % kSecondsPerHour == 0) {
            stepHour(now);
        }
        return;
    }
    stepHeld();
    stepBuildings(now);
    stepMachines(now);
    music();
    if (now % kSecondsPerHour == 0) {
        stepHour(now);
    }
}

void Facilities::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Facility* f = reg.try_get<Facility>(e)) {
        h.add(static_cast<uint32_t>(entt::to_integral(f->held)));
        h.add(static_cast<uint32_t>(entt::to_integral(f->wanted)));
        h.add(static_cast<uint32_t>(entt::to_integral(f->speaker)));
        h.add(f->since);
        h.add(f->readyAt);
        h.add(f->progress);
        h.add(f->needed);
        h.add(f->unpowered);
        h.add(f->mode.data(), f->mode.size());
        h.add(f->autoUse);
        for (const std::string& g : f->genes) {
            h.add(g.data(), g.size());
        }
    }
    if (const LyingDead* lying = reg.try_get<LyingDead>(e)) {
        h.add(lying->since);
    }
    if (const InsideFacility* inside = reg.try_get<InsideFacility>(e)) {
        h.add(static_cast<uint32_t>(entt::to_integral(inside->building)));
    }
    if (const ColonyMech* mech = reg.try_get<ColonyMech>(e)) {
        h.add(mech->energy);
        h.add(mech->charging);
        h.add(mech->dormant);
        h.add(mech->waste);
        h.add(static_cast<uint32_t>(order_));
    }
    if (const ExtraGenes* extra = reg.try_get<ExtraGenes>(e)) {
        for (const std::string& g : extra->genes) {
            h.add(g.data(), g.size());
        }
    }
}

// ---- The panel ----------------------------------------------------------------------------------

std::vector<std::string> Facilities::lines(Entity building) const {
    std::vector<std::string> out;
    const entt::registry& reg = things_.registry();
    const FacilityKind kind = kindOf(building);
    if (kind == FacilityKind::None) {
        return links_.burials != nullptr && isBody(building) ? links_.burials->lines(building) : out;
    }
    const Facility& f = reg.get<Facility>(building);
    const FacilitySpec& spec = specOf(reg.get<Thing>(building).def);
    if (!spec.effect.empty()) {
        out.push_back(spec.effect);
    }
    if (kind == FacilityKind::Pool) {
        if (links_.pools != nullptr) {
            const std::vector<std::string> more = links_.pools->lines(building);
            out.insert(out.end(), more.begin(), more.end());
        }
        return out;
    }
    if (kind == FacilityKind::Oil) {
        if (links_.oil != nullptr) {
            const std::vector<std::string> more = links_.oil->lines(building);
            out.insert(out.end(), more.begin(), more.end());
        }
        return out;
    }
    const bool on = runs(building);
    const auto left = [&](double total) { return facDuration(total - f.progress); };
    if (kind == FacilityKind::Vat) {
        if (f.needed > 0.0) {
            out.push_back("Growing: " + labelOf("Things", f.mode) + ", " + left(f.needed) + " left.");
        } else if (f.mode.empty()) {
            out.push_back("Empty. Choose a body to grow.");
        } else if (f.autoUse && onMap(defs_.idOf("Things", f.mode)) > 0) {
            out.push_back("Waiting: a " + labelOf("Things", f.mode) + " is ready for a gestator.");
        } else {
            std::string why;
            payNeeds(cycleCosts(building, f.mode), &why);
            out.push_back(why.empty() ? std::string("About to start.") : "Waiting: it " + why + ".");
        }
    } else if (kind == FacilityKind::Platform) {
        if (f.held != kNoEntity) {
            const int tenths = static_cast<int>(std::lround(ichorPerDay(building, f.held) * 10.0));
            out.push_back("Chained: " + nameOf(f.held) + ", " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " brood ichor a day.");
            out.push_back(escapeDays(building) >= num(building, "escapeDays", 60.0)
                              ? "It could break loose one day. Keep armed people near."
                              : "Out in the open it breaks loose far sooner: build a closed room round it.");
        } else if (f.wanted != kNoEntity) {
            out.push_back("Waiting for a hauler to carry the " + nameOf(f.wanted) + " here.");
        } else {
            out.push_back("Empty. Down a brood insect without killing it, then chain it here.");
        }
    }
    if (kind != FacilityKind::Lectern && kind != FacilityKind::Beacon && kind != FacilityKind::Platform && !on) {
        out.push_back("Stopped: no power.");
    }
    switch (kind) {
        case FacilityKind::Burial:
            if (links_.burials != nullptr) {
                const std::vector<std::string> more = links_.burials->lines(building);
                out.insert(out.end(), more.begin(), more.end());
                break;
            }
            out.push_back(f.held != kNoEntity ? "Here lies " + nameOf(f.held) + "."
                          : num(building, "ownOnly", 0.0) > 0.0 ? "Empty. Kept for our own dead."
                                                                : "Empty. Haulers bring the dead by themselves.");
            break;
        case FacilityKind::Cage:
            out.push_back(f.held != kNoEntity ? "On show: " + nameOf(f.held) + "." : "Empty: no fear without a body. Haulers bring enemy dead.");
            break;
        case FacilityKind::SmokePot:
        case FacilityKind::SmokeCloud:
            if (!jobs_.fuel().lit(building)) {
                out.push_back("Out of smokeleaf leaves.");
            }
            break;
        case FacilityKind::Stasis:
            out.push_back(f.held != kNoEntity ? nameOf(f.held) + " sleeps here: no hunger, no ageing, no bleeding." : "Empty.");
            break;
        case FacilityKind::Biosculpter:
        case FacilityKind::Subcore:
        case FacilityKind::GeneExtractor:
        case FacilityKind::GeneAssembler:
            if (f.held != kNoEntity) {
                out.push_back(nameOf(f.held) + " inside: " + facPercent(f.progress / std::max(1.0, f.needed)) + " done, " + left(f.needed) + " left.");
            } else if (f.wanted != kNoEntity) {
                out.push_back("Waiting for a hauler to carry " + nameOf(f.wanted) + " here.");
            } else {
                out.push_back("Empty.");
            }
            break;
        case FacilityKind::Supercharger: {
            const double full = kFacHour * num(building, "chargeHours", 24.0);
            out.push_back(f.progress >= full ? std::string("Charged and ready.") : "Charging: " + left(full) + " left.");
            break;
        }
        case FacilityKind::Gestator:
            if (f.needed > 0.0) {
                out.push_back("Growing: " + labelOf("Things", f.mode) + ", " + left(f.needed) + " left.");
            } else {
                std::string bodies;
                for (const char* name : {"MechBodyLight", "MechBodyMedium", "MechBodyHeavy"}) {
                    const int have = stored(defs_.idOf("Things", name));
                    if (have > 0) {
                        bodies += (bodies.empty() ? "" : ", ") + std::to_string(have) + " " + labelOf("Things", name);
                    }
                }
                out.push_back(bodies.empty() ? std::string("A body grown in a growth vat halves the time.") : "Vat bodies ready: " + bodies + ".");
            }
            out.push_back("Bandwidth: " + std::to_string(bandwidthUsed()) + " of " + std::to_string(bandwidth()) + " used.");
            break;
        case FacilityKind::BandNode:
            out.push_back("Bandwidth: " + std::to_string(bandwidthUsed()) + " of " + std::to_string(bandwidth()) + " used.");
            break;
        case FacilityKind::Recharger: {
            int low = 0;
            const std::vector<Entity> all = machines();
            for (const Entity m : all) {
                low += reg.get<ColonyMech>(m).energy < 0.25f ? 1 : 0;
            }
            out.push_back(all.empty() ? std::string("The colony has no machines yet.")
                                      : std::to_string(all.size()) + (all.size() == 1 ? " machine, " : " machines, ") + std::to_string(low) + " low on energy.");
            break;
        }
        case FacilityKind::WasteMaker:
            out.push_back("Next " + labelOf("Things", defs_.get(things_.registry().get<Thing>(building).def).text("facility.makes", "Wastepack")) + " in " + left(kFacDay * num(building, "wasteDays", 3.0)) + ".");
            break;
        case FacilityKind::Focus:
            if (num(building, "relics", 0.0) > 0.0) {
                out.push_back(f.mode.empty() ? std::string("No relic in it yet.") : "On show: " + labelOf("Things", f.mode) + ".");
            }
            break;
        case FacilityKind::Lectern:
            out.push_back(f.needed > 0.0 ? std::string("A speech is going on.")
                          : time_.seconds < f.readyAt ? "Next speech in " + facDuration(static_cast<double>(f.readyAt - time_.seconds)) + "."
                                                      : std::string("Ready for a speech."));
            break;
        case FacilityKind::GeneBank: {
            std::string text = std::to_string(f.genes.size()) + " of " + std::to_string(static_cast<int>(num(building, "genes", 4.0))) + " genes";
            for (size_t i = 0; i < f.genes.size(); ++i) {
                text += (i == 0 ? ": " : ", ") + labelOf("Genes", f.genes[i]);
            }
            out.push_back(text + ".");
            break;
        }
        case FacilityKind::SiteScanner:
            out.push_back(map_.roof(cellOf(reg.get<Position>(building))) != Roof::None ? std::string("Blocked: it needs open sky.")
                                                                                     : "Next signal in " + left(kFacDay * num(building, "scanDays", 6.0)) + ".");
            break;
        case FacilityKind::Beacon:
            out.push_back(beaconCells().empty() ? "No landing place yet: put four in the corners of a square, 6 to 40 m apart, all powered."
                                                : "A landing place is marked.");
            break;
        default:
            break;
    }
    return out;
}

std::vector<FacilityAction> Facilities::actions(Entity building) const {
    std::vector<FacilityAction> out;
    const entt::registry& reg = things_.registry();
    const FacilityKind kind = kindOf(building);
    if (links_.burials != nullptr && things_.spawned(building) && (kind == FacilityKind::Burial || isBody(building))) {
        return links_.burials->actions(building);
    }
    if (kind == FacilityKind::None) {
        return out;
    }
    if (kind == FacilityKind::Pool) {
        return links_.pools != nullptr ? links_.pools->actions(building) : out;
    }
    if (kind == FacilityKind::Oil) {
        return links_.oil != nullptr ? links_.oil->actions(building) : out;
    }
    const Facility& f = reg.get<Facility>(building);
    const Def& def = defs_.get(reg.get<Thing>(building).def);
    const auto add = [&](std::string id, std::string label, bool needsPawn = false, bool chosen = false, std::string blocked = std::string()) {
        out.push_back(FacilityAction{std::move(id), std::move(label), needsPawn, chosen, std::move(blocked)});
    };
    const std::string noPower = kind != FacilityKind::Stasis && !runs(building) ? "it has no power" : "";
    if (holdsPeople(kind)) {
        if (f.held != kNoEntity) {
            add("open", kind == FacilityKind::Stasis ? "Wake and let out" : "Stop and let out");
            return out;
        }
        if (kind == FacilityKind::Biosculpter) {
            for (const std::string& cycle : def.keys("facility.cycles")) {
                const std::string path = "facility.cycles." + cycle;
                add("mode:" + cycle, def.text((path + ".label").c_str(), cycle) + " (" + facDuration(kFacHour * def.number((path + ".hours").c_str(), 24.0)) + ")",
                    false, f.mode == cycle);
            }
        } else if (kind == FacilityKind::GeneAssembler) {
            for (const std::string& gene : bankedGenes(building)) {
                add("mode:" + gene, "Gene: " + labelOf("Genes", gene), false, f.mode == gene);
            }
        }
        if (f.wanted != kNoEntity) {
            add("cancel", "Don't carry them here");
        }
        const bool needsMode = (kind == FacilityKind::Biosculpter || kind == FacilityKind::GeneAssembler) && f.mode.empty();
        std::string blocked = needsMode ? (kind == FacilityKind::Biosculpter ? "choose a cycle first" : "choose a gene from the banks first") : noPower;
        if (blocked.empty() && kind != FacilityKind::Stasis) {
            payNeeds(cycleCosts(building, facCycle(kind, f.mode)), &blocked);
        }
        add("enter", "Send someone in", true, false, blocked);
        return out;
    }
    switch (kind) {
        case FacilityKind::Vat:
            if (f.needed > 0.0) {
                add("stop", "Stop growing (materials are lost)");
            } else {
                for (const std::string& body : def.keys("facility.cycles")) {
                    const std::string path = "facility.cycles." + body;
                    add("mode:" + body, "Grow: " + labelOf("Things", body) + " (" + facDuration(kFacHour * def.number((path + ".hours").c_str(), 24.0)) + ")",
                        false, f.mode == body);
                }
            }
            add("auto", "Keep one ready", false, f.autoUse);
            break;
        case FacilityKind::Platform:
            if (f.held != kNoEntity) {
                add("putDown", "Kill it");
                add("open", "Let it loose");
                break;
            }
            if (f.wanted != kNoEntity) {
                add("cancel", "Don't bring it here");
            }
            add("enter", "Chain up a creature", true);
            break;
        case FacilityKind::Burial:
        case FacilityKind::Cage:
            if (f.held != kNoEntity) {
                add("open", "Take the body out");
            }
            break;
        case FacilityKind::Supercharger:
            add("auto", "Colonists use it by themselves", false, f.autoUse);
            add("use", "Send someone", true, false, noPower);
            break;
        case FacilityKind::Lectern:
            add("use", "Give a speech", true, false,
                f.needed > 0.0 ? "someone is speaking" : time_.seconds < f.readyAt ? "nobody wants another speech yet" : "");
            break;
        case FacilityKind::Gestator:
        case FacilityKind::Recharger:
        case FacilityKind::BandNode:
            if (kind == FacilityKind::Gestator && f.needed > 0.0) {
                add("stop", "Stop growing (materials are lost)");
            }
            if (!machines().empty()) {
                add("machines:guard", "Machines: guard here", false, order_ == MechOrder::Guard);
                add("machines:follow", "Machines: follow me", false, order_ == MechOrder::Follow);
                add("machines:recharge", "Machines: recharge", false, order_ == MechOrder::Recharge);
            }
            break;
        case FacilityKind::Focus:
            if (num(building, "relics", 0.0) <= 0.0) {
                break;
            }
            if (!f.mode.empty()) {
                add("takeRelic", "Take the relic out");
                break;
            }
            for (size_t i = 0; i < def.count("facility.relicItems"); ++i) {
                const std::string item = def.textAt("facility.relicItems", i);
                const DefId id = defs_.idOf("Things", item);
                if (id.valid() && stored(id) > 0) {
                    add("relic:" + item, "Show the " + labelOf("Things", item));
                }
            }
            break;
        default:
            break;
    }
    return out;
}

std::vector<Entity> Facilities::candidates(Entity building) const {
    if (kindOf(building) == FacilityKind::Burial && links_.burials != nullptr) {
        return links_.burials->candidates(building);
    }
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    if (kindOf(building) == FacilityKind::Platform) {
        for (const Entity a : reg.view<const Animal, const Health, const Position>()) {
            std::string why;
            if (canChain(building, a, why)) {
                out.push_back(a);
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }
    for (const Entity p : reg.view<const Health, const Worker, const Position>()) {
        std::string why;
        if (canUse(building, p, why)) {
            out.push_back(p);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace colony
