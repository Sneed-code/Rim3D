// The dead (docs/design/burials.md): graves and who they are for, funerals, visits, mass graves and pyres.
#include "ColonySim/Burials.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Random.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr int64_t kBurUnburiedDelay = kSecondsPerDay;  // how long a friend's body may lie before it weighs on them
constexpr float kBurReservedBonus = 1.0e7f;
constexpr float kBurManyWorse = 1.0e5f;  // a grave of their own before the mass grave
constexpr int kBurNamesShown = 6;
constexpr int kBurGuestRings = 5;

const char* const kBurOutcomeThoughts[] = {"", "FuneralDisgraceful", "FuneralLackluster", "FuneralGood", "FuneralHeartwarming"};

template <typename F>
void burEach(const entt::registry& reg, const Facilities& facilities, F&& fn) {
    std::vector<Entity> all;
    for (const Entity e : reg.view<const Facility, const Position>()) {
        if (facilities.kindOf(e) == FacilityKind::Burial) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        if (reg.valid(e) && reg.all_of<Facility, Position>(e)) {
            fn(e);
        }
    }
}

std::string burNames(const std::vector<std::string>& names) {
    std::string out;
    const size_t shown = std::min(names.size(), static_cast<size_t>(kBurNamesShown));
    for (size_t i = 0; i < shown; ++i) {
        out += i == 0 ? "" : (i + 1 == names.size() ? " and " : ", ");
        out += names[i];
    }
    if (shown < names.size()) {
        out += " and " + std::to_string(names.size() - shown) + " more";
    }
    return out;
}

}  // namespace

const char* funeralOutcomeName(FuneralOutcome outcome) {
    switch (outcome) {
        case FuneralOutcome::None: return "none";
        case FuneralOutcome::Disgraceful: return "disgraceful";
        case FuneralOutcome::Lackluster: return "lackluster";
        case FuneralOutcome::Good: return "good";
        case FuneralOutcome::Heartwarming: return "heartwarming";
    }
    return "none";
}

std::string graveDate(int64_t seconds) {
    GameTime t;
    t.seconds = std::max<int64_t>(0, seconds);
    return std::string(seasonName(t.season())) + " " + std::to_string(t.dayOfYear() % kDaysPerSeason + 1) + ", year " + std::to_string(t.year() + 1);
}

BurialRules BurialRules::read(const DefDatabase& defs) {
    BurialRules r;
    const Def* d = defs.find("Rules", "BurialRules");
    if (d == nullptr) {
        return r;
    }
    const auto real = [&](const char* name, float fallback) { return static_cast<float>(d->number(name, static_cast<double>(fallback))); };
    r.strangerGoneHours = d->number("strangers.goneHours", r.strangerGoneHours);
    r.strangerSeenM = real("strangers.seenM", r.strangerSeenM);
    r.strangersPerMinute = std::max(1, static_cast<int>(d->integer("strangers.perMinute", r.strangersPerMinute)));
    r.fillSeconds = d->number("fillSeconds", r.fillSeconds);
    r.digUpSeconds = d->number("digUpSeconds", r.digUpSeconds);
    r.lightSeconds = d->number("lightSeconds", r.lightSeconds);
    r.pyreWaitHours = d->number("pyreWaitHours", r.pyreWaitHours);
    r.funeralMinutes = d->number("funeral.minutes", r.funeralMinutes);
    r.funeralFromHour = static_cast<int>(d->integer("funeral.fromHour", r.funeralFromHour));
    r.funeralToHour = static_cast<int>(d->integer("funeral.toHour", r.funeralToHour));
    r.funeralGiveUpDays = d->number("funeral.giveUpDays", r.funeralGiveUpDays);
    r.funeralRadius = real("funeral.radius", r.funeralRadius);
    r.fullAttendance = std::max(1, static_cast<int>(d->integer("funeral.fullAttendance", r.fullAttendance)));
    r.attendanceShare = real("funeral.attendanceShare", r.attendanceShare);
    r.speakerShare = real("funeral.speakerShare", r.speakerShare);
    r.guestOpinion = real("funeral.guestOpinion", r.guestOpinion);
    r.outcomeWeights[0] = real("funeral.weights.disgraceful", r.outcomeWeights[0]);
    r.outcomeWeights[1] = real("funeral.weights.lackluster", r.outcomeWeights[1]);
    r.outcomeWeights[2] = real("funeral.weights.good", r.outcomeWeights[2]);
    r.outcomeWeights[3] = real("funeral.weights.heartwarming", r.outcomeWeights[3]);
    r.speakerReachM = real("speakerReachM", r.speakerReachM);
    r.layReachM = real("layReachM", r.layReachM);
    return r;
}

Burials::Burials(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, Facilities& facilities, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), health_(health), jobs_(jobs), facilities_(facilities), defs_(defs), time_(time), rules_(BurialRules::read(defs)) {}

// ---- Small helpers ------------------------------------------------------------------------------

double Burials::num(Entity building, const char* field, double fallback) const {
    return defs_.get(things_.registry().get<Thing>(building).def).number((std::string("facility.") + field).c_str(), fallback);
}

Grave& Burials::graveOf(Entity building) {
    entt::registry& reg = things_.registry();
    if (Grave* g = reg.try_get<Grave>(building)) {
        return *g;
    }
    return reg.emplace<Grave>(building);
}

const Grave* Burials::grave(Entity building) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(building) ? reg.try_get<Grave>(building) : nullptr;
}

int Burials::capacity(Entity building) const { return std::max(1, static_cast<int>(num(building, "capacity", 1.0))); }

bool Burials::isPyre(Entity building) const { return num(building, "burns", 0.0) > 0.0; }

BodyOrder Burials::orderOf(Entity body) const {
    const BodyMark* mark = things_.registry().try_get<BodyMark>(body);
    return mark != nullptr ? mark->order : BodyOrder::None;
}

int64_t Burials::diedAt(Entity body) const {
    const entt::registry& reg = things_.registry();
    if (const DeathRecord* record = reg.try_get<DeathRecord>(body)) {
        return record->at;
    }
    const LyingDead* lying = reg.try_get<LyingDead>(body);
    return lying != nullptr ? lying->since : time_.seconds;
}

bool Burials::ownBody(Entity body) const { return !facilities_.strangerBody(body); }

std::string Burials::nameOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return "someone";
    }
    if (const Colonist* c = reg.try_get<Colonist>(pawn); c != nullptr) {
        // A grave gets the whole name.
        std::string full = c->firstName;
        if (!c->nickName.empty() && c->nickName != c->firstName) {
            full += (full.empty() ? "" : " ") + std::string("\"") + c->nickName + "\"";
        }
        if (!c->lastName.empty()) {
            full += (full.empty() ? "" : " ") + c->lastName;
        }
        if (!full.empty()) {
            return full;
        }
    }
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(pawn); looks != nullptr && !looks->name.empty()) {
        return looks->name;
    }
    const Thing* t = reg.try_get<Thing>(pawn);
    return t != nullptr ? "an unknown " + defs_.get(t->def).text("label", "person") : std::string("someone");
}

void Burials::note(Entity building, Entity who, const std::string& text) const {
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

// ---- Who misses whom ----------------------------------------------------------------------------

void Burials::died(Entity dead, std::vector<Mourner> mourners) {
    if (!facilities_.isBody(dead) || !ownBody(dead)) {
        return;
    }
    std::sort(mourners.begin(), mourners.end(), [](const Mourner& a, const Mourner& b) { return a.who < b.who; });
    things_.registry().emplace_or_replace<DeathRecord>(dead, DeathRecord{time_.seconds, std::move(mourners)});
}

bool Burials::misses(Entity pawn, Entity dead) const {
    const entt::registry& reg = things_.registry();
    const DeathRecord* record = reg.valid(dead) ? reg.try_get<DeathRecord>(dead) : nullptr;
    return record != nullptr && std::any_of(record->mourners.begin(), record->mourners.end(), [&](const Mourner& m) { return m.who == pawn; });
}

bool Burials::friendUnburied(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    for (const Entity body : reg.view<const LyingDead, const DeathRecord, const Position>()) {
        if (time_.seconds - reg.get<LyingDead>(body).since >= kBurUnburiedDelay && misses(pawn, body)) {
            return true;
        }
    }
    return false;
}

// ---- Burial places ------------------------------------------------------------------------------

bool Burials::takes(Entity building, Entity body, std::string* why) const {
    const auto no = [&](const char* text) {
        if (why != nullptr) {
            *why = text;
        }
        return false;
    };
    const entt::registry& reg = things_.registry();
    const Grave* g = reg.try_get<Grave>(building);
    const bool pyre = isPyre(building);
    if (g != nullptr) {
        if (g->burning) {
            return no("it is burning");
        }
        if (g->closed) {
            return no("it is filled in");
        }
        if (static_cast<int>(g->dead.size()) >= capacity(building)) {
            return no("it is full");
        }
        if (g->reservedFor != kNoEntity && g->reservedFor != body) {
            return no("it is kept for someone else");
        }
    }
    switch (orderOf(body)) {
        case BodyOrder::Leave: return no("the body is to be left where it is");
        case BodyOrder::Burn: return pyre ? true : no("the body is to be burnt");
        case BodyOrder::BuryNow:
            if (pyre) {
                return no("the body is to be buried");
            }
            break;
        case BodyOrder::None:
            if (pyre) {
                return no("nobody has said to burn that body");
            }
            if (!ownBody(body)) {
                return no("only our own dead are buried, unless you say so");
            }
            break;
    }
    return true;
}

bool Burials::readyToBury(Entity body) const {
    const entt::registry& reg = things_.registry();
    const LyingDead* lying = reg.try_get<LyingDead>(body);
    if (lying == nullptr || reg.any_of<StripMark, HandCarried>(body)) {
        return false;  // not seen yet, or somebody is to take the clothes off first, or the player carries them
    }
    switch (orderOf(body)) {
        case BodyOrder::Leave: return false;
        case BodyOrder::BuryNow:
        case BodyOrder::Burn: return true;
        case BodyOrder::None: break;
    }
    return ownBody(body);
}

float Burials::preference(Entity building, Entity body) const {
    const Grave* g = things_.registry().try_get<Grave>(building);
    if (g != nullptr && g->reservedFor == body) {
        return -kBurReservedBonus;
    }
    return capacity(building) > 1 ? kBurManyWorse : 0.0f;
}

void Burials::beforeBuried(Entity building, Entity body) {
    if (capacity(building) > 1 && links_.strip) {
        links_.strip(body);
    }
}

void Burials::buried(Entity building, Entity body) {
    entt::registry& reg = things_.registry();
    Grave& g = graveOf(building);
    BuriedPerson who;
    who.name = nameOf(body);
    who.own = ownBody(body);
    who.died = diedAt(body);
    who.buried = time_.seconds;
    if (const Colonist* c = reg.try_get<Colonist>(body)) {
        who.age = c->age;
    }
    if (const Health* h = reg.try_get<Health>(body); h != nullptr && h->cause != DeathCause::None) {
        who.cause = deathCauseName(h->cause);
    }
    if (const DeathRecord* record = reg.try_get<DeathRecord>(body)) {
        who.mourners = record->mourners;
        for (const Mourner& m : who.mourners) {
            if (reg.valid(m.who)) {
                who.missedBy.push_back(facilities_.shortName(m.who));
            }
        }
    }
    reg.remove<BodyMark>(body);
    g.reservedFor = kNoEntity;
    g.work = 0.0;
    g.wantOpen = false;
    const bool many = capacity(building) > 1;
    if (!many) {
        g.dead.clear();
        g.closed = false;
        g.outcome = FuneralOutcome::None;
        g.funeral = who.own && !who.missedBy.empty() ? FuneralState::Owed : FuneralState::None;
        g.funeralAt = time_.seconds;
    }
    g.dead.push_back(std::move(who));
    if (many) {
        things_.destroy(body);  // only the name is kept
    }
}

bool Burials::keptFromFire(Entity body) const {
    if (!facilities_.isBody(body)) {
        return false;
    }
    switch (orderOf(body)) {
        case BodyOrder::Burn: return false;
        case BodyOrder::Leave:
        case BodyOrder::BuryNow: return true;
        case BodyOrder::None: break;
    }
    return ownBody(body);
}

bool Burials::worthVisiting(Entity building, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const auto visitable = [&](Entity b) {
        const Grave* g = reg.try_get<Grave>(b);
        return g != nullptr && capacity(b) == 1 && !g->dead.empty() && g->dead.front().own && !g->wantOpen;
    };
    const auto missedThere = [&](Entity b) {
        const std::vector<Mourner>& mourners = reg.get<Grave>(b).dead.front().mourners;
        return std::any_of(mourners.begin(), mourners.end(), [&](const Mourner& m) { return m.who == pawn; });
    };
    if (!visitable(building)) {
        return false;
    }
    if (missedThere(building)) {
        return true;
    }
    // Whoever has a dead friend or partner goes to them, not to a stranger's grave.
    for (const Entity other : reg.view<const Grave, const Position>()) {
        if (other != building && visitable(other) && missedThere(other)) {
            return false;
        }
    }
    return true;
}

void Burials::visited(Entity building, Entity pawn) {
    const Grave* g = grave(building);
    if (links_.mood == nullptr || g == nullptr || g->dead.empty()) {
        return;
    }
    for (const Mourner& m : g->dead.front().mourners) {
        if (m.who == pawn) {
            links_.mood->remember(pawn, "VisitedGrave", time_.seconds);
            return;
        }
    }
}

// ---- Digging ------------------------------------------------------------------------------------

GraveTask Burials::task(Entity building) const {
    const Grave* g = grave(building);
    if (g == nullptr || !things_.spawned(building) || g->dead.empty() || g->burning) {
        return GraveTask::None;
    }
    if (isPyre(building)) {
        return g->wantClose ? GraveTask::Light : GraveTask::None;
    }
    if (g->closed) {
        return g->wantOpen && capacity(building) == 1 ? GraveTask::DigUp : GraveTask::None;
    }
    const int room = capacity(building);
    return room == 1 || g->wantClose || static_cast<int>(g->dead.size()) >= room ? GraveTask::Fill : GraveTask::None;
}

bool Burials::work(Entity building, double seconds, std::string& error) {
    const GraveTask what = task(building);
    if (what == GraveTask::None) {
        error = "there is nothing to do at that grave";
        return false;
    }
    Grave& g = graveOf(building);
    g.work += seconds;
    const double needed = what == GraveTask::Fill ? rules_.fillSeconds * num(building, "digFactor", 1.0)
                          : what == GraveTask::DigUp ? rules_.digUpSeconds : rules_.lightSeconds;
    if (g.work < needed) {
        return false;
    }
    g.work = 0.0;
    if (what == GraveTask::Fill) {
        g.closed = true;
        g.wantClose = false;
    } else if (what == GraveTask::Light) {
        g.wantClose = false;
        g.burning = true;
        if (Fuel* fuel = things_.registry().try_get<Fuel>(building); fuel != nullptr && links_.fuel != nullptr) {
            fuel->amount = links_.fuel->specOf(building).capacity;  // the logs it was built of
        }
        note(building, kNoEntity, "The pyre is lit.");
    } else {
        const Entity body = things_.registry().get<Facility>(building).held;
        g.wantOpen = false;
        g.closed = false;
        if (!facilities_.takeOut(building, error)) {
            return false;
        }
        if (things_.registry().valid(body) && ownBody(body)) {
            things_.registry().emplace_or_replace<BodyMark>(body, BodyMark{BodyOrder::Leave});  // or it would go straight back
        }
    }
    return true;
}

Entity Burials::graveInReach(Entity pawn, Entity body) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !facilities_.isBody(body)) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    const bool asked = !ownBody(body) && orderOf(body) == BodyOrder::None;
    if (asked) {
        reg.emplace_or_replace<BodyMark>(body, BodyMark{BodyOrder::BuryNow});  // the player carried this one here
    }
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    burEach(reg, facilities_, [&](Entity b) {
        const CellRect rect = reg.get<Footprint>(b).rect();
        if (rect.level != at.level || !facilities_.takes(b, body)) {
            return;
        }
        const float dx = std::max({static_cast<float>(rect.minX) - at.x, 0.0f, at.x - static_cast<float>(rect.minX + rect.sizeX)});
        const float dy = std::max({static_cast<float>(rect.minY) - at.y, 0.0f, at.y - static_cast<float>(rect.minY + rect.sizeY)});
        const float dist = std::hypot(dx, dy);
        if (dist <= rules_.layReachM && (best == kNoEntity || dist < bestDist)) {
            best = b;
            bestDist = dist;
        }
    });
    if (asked && best == kNoEntity) {
        reg.remove<BodyMark>(body);
    }
    return best;
}

// ---- Funerals -----------------------------------------------------------------------------------

bool Burials::canCome(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !facilities_.isColonist(pawn) || health_.incapacitated(pawn) ||
        reg.any_of<Fighter, PlayerControl, SocialFight>(pawn)) {
        return false;
    }
    const Worker* worker = reg.try_get<Worker>(pawn);
    return worker != nullptr && !jobIsLyingDown(worker->job) && worker->job.type != JobType::Operate && worker->job.type != JobType::TendPatient &&
           worker->job.type != JobType::BedRest;
}

// Those who missed the dead, then those who liked them, each by id: on the map, near enough and able to walk; `freeOnly`
// leaves out whoever sleeps, fights, tends somebody or is played by hand.
std::vector<Entity> Burials::guests(Entity building, bool freeOnly) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> out;
    const Grave* g = grave(building);
    if (g == nullptr || g->dead.empty() || !things_.spawned(building)) {
        return out;
    }
    const Position& at = reg.get<Position>(building);
    const Entity body = reg.get<Facility>(building).held;
    const auto here = [&](Entity p) {
        if (!things_.spawned(p) || !facilities_.isColonist(p) || health_.incapacitated(p) || !reg.all_of<Worker>(p)) {
            return false;
        }
        const Position& pos = reg.get<Position>(p);
        return std::hypot(pos.x - at.x, pos.y - at.y) <= rules_.funeralRadius && (!freeOnly || canCome(p));
    };
    for (const Mourner& m : g->dead.front().mourners) {
        if (here(m.who)) {
            out.push_back(m.who);
        }
    }
    if (links_.social == nullptr || !reg.valid(body)) {
        return out;
    }
    std::vector<Entity> others;
    for (const Entity p : reg.view<const Social, const Position>()) {
        if (std::find(out.begin(), out.end(), p) == out.end() && here(p) && links_.social->opinion(p, body) >= rules_.guestOpinion) {
            others.push_back(p);
        }
    }
    std::sort(others.begin(), others.end());
    out.insert(out.end(), others.begin(), others.end());
    return out;
}

bool Burials::startFuneral(Entity building, std::string& error) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(building) || task(building) == GraveTask::Fill) {
        error = "the grave isn't filled in yet";
        return false;
    }
    if (links_.danger && links_.danger()) {
        error = "not while enemies are about";
        return false;
    }
    const std::vector<Entity> coming = guests(building, true);
    if (coming.empty()) {
        error = "nobody who knew them is free to come";
        return false;
    }
    const CellRect rect = reg.get<Footprint>(building).rect();
    const int64_t until = time_.seconds + static_cast<int64_t>(rules_.funeralMinutes * static_cast<double>(kSecondsPerMinute));
    // Places round the grave, nearest first, never on another grave.
    std::vector<CellPos> places;
    for (int ring = 1; ring <= kBurGuestRings; ++ring) {
        for (int y = rect.minY - ring; y < rect.minY + rect.sizeY + ring; ++y) {
            for (int x = rect.minX - ring; x < rect.minX + rect.sizeX + ring; ++x) {
                const bool edge = x == rect.minX - ring || y == rect.minY - ring || x == rect.minX + rect.sizeX + ring - 1 ||
                                  y == rect.minY + rect.sizeY + ring - 1;
                const CellPos c{x, y, rect.level};
                if (edge && map_.inBounds(c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity) {
                    places.push_back(c);
                }
            }
        }
    }
    int came = 0;
    for (const Entity pawn : coming) {
        const auto at = std::find_if(places.begin(), places.end(), [&](CellPos c) { return jobs_.partyCellOk(pawn, c); });
        if (at != places.end() && jobs_.startFuneral(pawn, building, *at)) {
            places.erase(at);
            ++came;
        }
    }
    if (came == 0) {
        error = "nobody who knew them can get there";
        return false;
    }
    Grave& g = graveOf(building);
    g.funeral = FuneralState::Underway;
    g.funeralAt = until;
    note(building, kNoEntity, "The funeral of " + g.dead.front().name + " has begun.");
    return true;
}

std::vector<Entity> Burials::atFuneral(Entity building) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, worker, pos] : reg.view<const Worker, const Position>().each()) {
        if (worker.job.type == JobType::Funeral && worker.job.site == building && cellOf(pos) == worker.job.cell) {
            out.push_back(pawn);
        }
    }
    // The one the player walks stands wherever the player likes.
    if (things_.spawned(building)) {
        const Position& at = reg.get<Position>(building);
        for (const auto [pawn, pos] : reg.view<const PlayerControl, const Position>().each()) {
            if (facilities_.isColonist(pawn) && !health_.incapacitated(pawn) && pos.level == at.level &&
                std::hypot(pos.x - at.x, pos.y - at.y) <= rules_.speakerReachM) {
                out.push_back(pawn);
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

float Burials::funeralQuality(Entity building, const std::vector<Entity>& present) const {
    const entt::registry& reg = things_.registry();
    const int could = std::clamp(static_cast<int>(guests(building, false).size()), 1, rules_.fullAttendance);
    const float came = std::min(1.0f, static_cast<float>(present.size()) / static_cast<float>(could));
    float speaker = 0.0f;
    for (const Entity p : present) {
        const Colonist* c = reg.try_get<Colonist>(p);
        if (c == nullptr) {
            continue;
        }
        const SkillRecord* social = c->skill("Social");
        const float level = social != nullptr ? static_cast<float>(social->level) / 20.0f : 0.0f;
        speaker = std::max(speaker, c->protagonist ? 1.0f : std::min(1.0f, level));  // the one they all follow says a few words
    }
    return std::clamp(rules_.attendanceShare * came + rules_.speakerShare * speaker, 0.0f, 1.0f);
}

void Burials::endFuneral(Entity building, Grave& g) {
    const std::vector<Entity> present = atFuneral(building);
    if (present.empty()) {
        g.funeral = FuneralState::Owed;  // called away: another day
        g.funeralAt = time_.seconds;
        return;
    }
    const float q = funeralQuality(building, present);
    const float weights[4] = {rules_.outcomeWeights[0], rules_.outcomeWeights[1], rules_.outcomeWeights[2] * q, rules_.outcomeWeights[3] * q};
    const uint64_t h = splitMix64(splitMix64(static_cast<uint64_t>(entt::to_integral(building)) * 0x9E3779B97F4A7C15ULL ^
                                             static_cast<uint64_t>(time_.seconds)) ^ 0xF0E1ULL);
    float roll = static_cast<float>(static_cast<double>(h >> 11) / static_cast<double>(1ULL << 53)) * (weights[0] + weights[1] + weights[2] + weights[3]);
    int at = 0;
    while (at < 3 && roll >= weights[at]) {
        roll -= weights[at];
        ++at;
    }
    g.outcome = static_cast<FuneralOutcome>(at + 1);
    g.funeral = FuneralState::Held;
    g.funeralAt = time_.seconds;
    if (links_.mood != nullptr) {
        for (const Mourner& m : g.dead.front().mourners) {  // only those who cared feel it (decision 0011)
            if (std::binary_search(present.begin(), present.end(), m.who)) {
                links_.mood->remember(m.who, kBurOutcomeThoughts[at + 1], time_.seconds);
            }
        }
    }
    note(building, kNoEntity, "It was a " + std::string(funeralOutcomeName(g.outcome)) + " funeral for " + g.dead.front().name + ".");
}

void Burials::stepFunerals() {
    const entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const bool minute = now % kSecondsPerMinute == 0;
    burEach(reg, facilities_, [&](Entity b) {
        const Grave* seen = grave(b);
        if (seen == nullptr || (seen->funeral != FuneralState::Owed && seen->funeral != FuneralState::Underway)) {
            return;
        }
        Grave& g = graveOf(b);
        if (g.funeral == FuneralState::Underway) {
            if (minute && links_.danger && links_.danger()) {
                g.funeral = FuneralState::Owed;  // everybody runs; another day
                g.funeralAt = now;
            } else if (now >= g.funeralAt) {
                endFuneral(b, g);
            }
            return;
        }
        if (!minute || !g.closed) {
            return;
        }
        if (static_cast<double>(now - g.funeralAt) >= rules_.funeralGiveUpDays * static_cast<double>(kSecondsPerDay)) {
            g.funeral = FuneralState::Missed;
            return;
        }
        const int hour = time_.hourOfDay();
        if (hour < rules_.funeralFromHour || hour >= rules_.funeralToHour) {
            return;
        }
        // It waits for at least half of those who cared, for a day; then whoever can come.
        int here = 0;
        int free = 0;
        for (const Mourner& m : g.dead.front().mourners) {
            here += things_.spawned(m.who) ? 1 : 0;
            free += canCome(m.who) ? 1 : 0;
        }
        if (free == 0 || (free * 2 < here && now - g.funeralAt < kSecondsPerDay)) {
            return;
        }
        std::string ignored;
        startFuneral(b, ignored);
    });
}

// ---- Pyres --------------------------------------------------------------------------------------

void Burials::stepPyres() {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> out;
    burEach(reg, facilities_, [&](Entity b) {
        const Grave* seen = grave(b);
        if (seen == nullptr || !isPyre(b) || seen->dead.empty()) {
            return;
        }
        Grave& g = graveOf(b);
        const bool alight = links_.fuel != nullptr && reg.all_of<Fuel>(b) && links_.fuel->lit(b);
        if (g.burning) {
            if (!alight) {
                out.push_back(b);
            }
        } else if (alight) {
            g.burning = true;  // somebody put wood on it by hand
        } else if (static_cast<int>(g.dead.size()) >= capacity(b) ||
                   static_cast<double>(time_.seconds - g.dead.front().buried) >= rules_.pyreWaitHours * static_cast<double>(kSecondsPerHour)) {
            g.wantClose = true;
        }
    });
    for (const Entity b : out) {
        burnOut(b);
    }
}

void Burials::burnOut(Entity building) {
    const int bodies = static_cast<int>(things_.registry().get<Grave>(building).dead.size());
    const CellRect rect = things_.registry().get<Footprint>(building).rect();
    note(building, kNoEntity, bodies == 1 ? std::string("The pyre has burnt down.") : "The pyre has burnt down with " + std::to_string(bodies) + " dead.");
    things_.destroy(building);
    if (links_.ash) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                links_.ash(CellPos{x, y, rect.level}, 2);
            }
        }
    }
}

// ---- Strangers ----------------------------------------------------------------------------------

// Once a minute: the bodies of enemies and strangers that have lain long enough are gone, with what they carried. No job,
// no message. A few at a time, and not under the player's nose until much later.
void Burials::clearStrangers() {
    const entt::registry& reg = things_.registry();
    const int64_t gone = time_.seconds - static_cast<int64_t>(rules_.strangerGoneHours * static_cast<double>(kSecondsPerHour));
    std::vector<Entity> old;
    for (const auto [body, lying, pos] : reg.view<const LyingDead, const Position>().each()) {
        if (lying.since <= gone && !ownBody(body) && !reg.any_of<HandCarried, StripMark, BodyMark>(body)) {
            old.push_back(body);
        }
    }
    if (old.empty()) {
        return;
    }
    std::sort(old.begin(), old.end());
    std::vector<Position> eyes;
    for (const auto [pawn, pos] : reg.view<const PlayerControl, const Position>().each()) {
        eyes.push_back(pos);
    }
    int left = rules_.strangersPerMinute;
    for (const Entity body : old) {
        const Position at = reg.get<Position>(body);
        const bool seen = std::any_of(eyes.begin(), eyes.end(), [&](const Position& eye) {
            return eye.level == at.level && std::hypot(eye.x - at.x, eye.y - at.y) <= rules_.strangerSeenM;
        });
        const bool longGone = reg.get<LyingDead>(body).since <= gone - (time_.seconds - gone);
        if ((seen && !longGone) || jobs_.reservedBy(JobTarget{body, CellPos{}}) != kNoEntity) {
            continue;
        }
        if (links_.clear) {
            links_.clear(body);
        }
        if (--left == 0) {
            break;
        }
    }
}

void Burials::step() {
    if (!time_.tick) {
        return;
    }
    if (time_.seconds % kSecondsPerMinute == 0) {
        clearStrangers();
    }
    const entt::registry& reg = things_.registry();
    if (reg.view<const Grave>().empty()) {
        return;
    }
    // A body that was taken out (the grave was moved, taken down or opened) leaves an empty grave behind.
    burEach(reg, facilities_, [&](Entity b) {
        const Grave* seen = grave(b);
        if (seen != nullptr && capacity(b) == 1 && !seen->dead.empty() && reg.get<Facility>(b).held == kNoEntity) {
            graveOf(b) = Grave{};
        }
        if (seen != nullptr && seen->reservedFor != kNoEntity && !facilities_.isBody(seen->reservedFor)) {
            graveOf(b).reservedFor = kNoEntity;
        }
    });
    stepFunerals();
    stepPyres();
}

// ---- The panel ----------------------------------------------------------------------------------

std::vector<std::string> Burials::lines(Entity e) const {
    std::vector<std::string> out;
    const entt::registry& reg = things_.registry();
    if (facilities_.isBody(e)) {
        switch (orderOf(e)) {
            case BodyOrder::None: out.push_back(ownBody(e) ? "Haulers will bring them to a grave." : "Nobody buries strangers. The body will be gone in a day or two, with what it carries."); break;
            case BodyOrder::BuryNow: out.push_back("To be buried now."); break;
            case BodyOrder::Burn: out.push_back("To be burnt."); break;
            case BodyOrder::Leave: out.push_back("To be left where it is, for good."); break;
        }
        std::vector<std::string> names;
        if (const DeathRecord* record = reg.try_get<DeathRecord>(e)) {
            for (const Mourner& m : record->mourners) {
                if (reg.valid(m.who)) {
                    names.push_back(facilities_.shortName(m.who));
                }
            }
        }
        if (!names.empty()) {
            out.push_back("Missed by " + burNames(names) + ".");
        }
        return out;
    }
    const Grave* g = grave(e);
    if (g == nullptr || g->dead.empty()) {
        if (g != nullptr && g->reservedFor != kNoEntity) {
            out.push_back("Kept for " + nameOf(g->reservedFor) + ".");
        } else {
            out.push_back(isPyre(e) ? "Empty. For the bodies you say to burn." : "Empty. For our own dead.");
        }
        return out;
    }
    if (capacity(e) == 1) {
        const BuriedPerson& who = g->dead.front();
        out.push_back("Here lies " + who.name + (who.age > 0 ? ", " + std::to_string(who.age) + " years old." : "."));
        out.push_back("Died " + graveDate(who.died) + (who.cause.empty() ? "" : ": " + who.cause) + ". Buried " + graveDate(who.buried) + ".");
        if (!who.missedBy.empty()) {
            out.push_back("Missed by " + burNames(who.missedBy) + ".");
        }
        switch (g->funeral) {
            case FuneralState::None: break;
            case FuneralState::Owed: out.push_back("The funeral will be held by day, once those who cared are free."); break;
            case FuneralState::Underway: out.push_back("The funeral is being held."); break;
            case FuneralState::Held: out.push_back("A " + std::string(funeralOutcomeName(g->outcome)) + " funeral was held on " + graveDate(g->funeralAt) + "."); break;
            case FuneralState::Missed: out.push_back("There was no funeral: nobody could come."); break;
        }
        if (g->wantOpen) {
            out.push_back("To be dug up.");
        } else if (!g->closed) {
            out.push_back("Not filled in yet.");
        }
        return out;
    }
    std::vector<std::string> names;
    for (auto it = g->dead.rbegin(); it != g->dead.rend(); ++it) {
        names.push_back(it->name);
    }
    out.push_back(std::to_string(g->dead.size()) + " of " + std::to_string(capacity(e)) + (isPyre(e) ? " laid on it: " : " buried here: ") + burNames(names) + ".");
    if (g->burning) {
        out.push_back("Burning.");
    } else if (isPyre(e)) {
        out.push_back(g->wantClose ? "Waiting for a hauler to light it." : "Lit when it is full, or some hours after the first body.");
    } else if (g->closed) {
        out.push_back("Filled in on " + graveDate(g->dead.back().buried) + " or soon after.");
    }
    return out;
}

std::vector<FacilityAction> Burials::actions(Entity e) const {
    std::vector<FacilityAction> out;
    const auto add = [&](const char* id, const char* label, bool chosen, std::string blocked = {}, bool needsPawn = false) {
        out.push_back(FacilityAction{id, label, needsPawn, chosen, std::move(blocked)});
    };
    if (facilities_.isBody(e)) {
        const BodyOrder order = orderOf(e);
        add("body:bury", "Bury now", order == BodyOrder::BuryNow);
        add("body:burn", "Burn", order == BodyOrder::Burn);
        add("body:leave", "Leave here", order == BodyOrder::Leave);
        return out;
    }
    const Grave* g = grave(e);
    const bool empty = g == nullptr || g->dead.empty();
    const bool single = capacity(e) == 1;
    if (empty && single) {
        if (g != nullptr && g->reservedFor != kNoEntity) {
            add("unreserve", "Stop keeping it for them", false);
        } else {
            add("reserve", "Keep it for...", false, candidates(e).empty() ? "nobody is waiting to be buried" : "", true);
        }
    }
    if (empty) {
        return out;
    }
    if (single) {
        if (g->dead.front().own && g->funeral != FuneralState::Held && g->funeral != FuneralState::Underway) {
            add("funeral", "Hold the funeral now", false,
                !g->closed ? "the grave isn't filled in yet" : guests(e, true).empty() ? "nobody who knew them is free to come" : "");
        }
        if (!g->closed) {
            add("open", "Take the body out", false);
        } else {
            add("dig", g->wantOpen ? "Don't dig it up" : "Dig it up", g->wantOpen, g->funeral == FuneralState::Underway ? "the funeral is being held" : "");
        }
    } else if (!g->closed && !g->burning) {
        add("close", isPyre(e) ? "Light it" : "Fill it in", g->wantClose);
    }
    return out;
}

std::vector<Entity> Burials::candidates(Entity building) const {
    std::vector<Entity> out;
    if (facilities_.kindOf(building) != FacilityKind::Burial || capacity(building) > 1) {
        return out;
    }
    const bool ownOnly = num(building, "ownOnly", 0.0) > 0.0;
    for (const Entity body : things_.registry().view<const LyingDead, const Position>()) {
        if (!ownOnly || ownBody(body)) {
            out.push_back(body);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool Burials::command(Entity e, const std::string& action, Entity pawn, std::string& error) {
    const std::vector<FacilityAction> offered = actions(e);
    const auto at = std::find_if(offered.begin(), offered.end(), [&](const FacilityAction& a) { return a.id == action; });
    if (at == offered.end()) {
        error = "it can't do that";
        return false;
    }
    if (!at->blocked.empty()) {
        error = at->blocked;
        return false;
    }
    entt::registry& reg = things_.registry();
    if (action.rfind("body:", 0) == 0) {
        const BodyOrder order = action == "body:bury" ? BodyOrder::BuryNow : action == "body:burn" ? BodyOrder::Burn : BodyOrder::Leave;
        if (at->chosen) {
            reg.remove<BodyMark>(e);  // the same button again takes it back
        } else {
            reg.emplace_or_replace<BodyMark>(e, BodyMark{order});
        }
        return true;
    }
    if (action == "funeral") {
        return startFuneral(e, error);
    }
    if (action == "open") {
        const Entity body = reg.get<Facility>(e).held;
        if (!facilities_.takeOut(e, error)) {
            return false;
        }
        if (reg.valid(body) && ownBody(body)) {
            reg.emplace_or_replace<BodyMark>(body, BodyMark{BodyOrder::Leave});
        }
        return true;
    }
    Grave& g = graveOf(e);
    if (action == "unreserve") {
        g.reservedFor = kNoEntity;
    } else if (action == "reserve") {
        const std::vector<Entity> bodies = candidates(e);
        if (std::find(bodies.begin(), bodies.end(), pawn) == bodies.end()) {
            error = "choose one of the dead who is waiting to be buried";
            return false;
        }
        for (const Entity other : reg.view<Grave>()) {
            Grave& theirs = reg.get<Grave>(other);
            theirs.reservedFor = theirs.reservedFor == pawn ? kNoEntity : theirs.reservedFor;  // one grave each
        }
        g.reservedFor = pawn;
        if (!ownBody(pawn)) {
            reg.emplace_or_replace<BodyMark>(pawn, BodyMark{BodyOrder::BuryNow});
        }
    } else if (action == "dig") {
        g.wantOpen = !g.wantOpen;
        g.work = 0.0;
    } else if (action == "close") {
        g.wantClose = !g.wantClose;
        g.work = 0.0;
    }
    return true;
}

void Burials::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Grave* g = reg.try_get<Grave>(e)) {
        h.add(static_cast<uint32_t>(entt::to_integral(g->reservedFor)));
        h.add(g->closed);
        h.add(g->wantClose);
        h.add(g->wantOpen);
        h.add(g->burning);
        h.add(g->work);
        h.add(static_cast<int>(g->funeral));
        h.add(static_cast<int>(g->outcome));
        h.add(g->funeralAt);
        for (const BuriedPerson& who : g->dead) {
            h.add(who.name.data(), who.name.size());
            h.add(who.died);
            h.add(who.buried);
        }
    }
    if (const BodyMark* mark = reg.try_get<BodyMark>(e)) {
        h.add(static_cast<int>(mark->order));
    }
    if (const DeathRecord* record = reg.try_get<DeathRecord>(e)) {
        h.add(record->at);
        for (const Mourner& m : record->mourners) {
            h.add(static_cast<uint32_t>(entt::to_integral(m.who)));
            h.add(static_cast<int>(m.tie));
        }
    }
}

}  // namespace colony
