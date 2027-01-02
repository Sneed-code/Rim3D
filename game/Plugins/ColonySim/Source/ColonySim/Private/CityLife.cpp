// Who works and lives in the big city's rooms, and its garrison (docs/design/city-rooms.md, garrison.md).
#include "ColonySim/CityLife.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace colony {

namespace {

constexpr int kCityLifeEvery = 15;        // steps between two looks
constexpr int kCityLifeStandInEvery = 300;
constexpr int kCityLifeHireHour = 6;      // somebody new takes over a stall whose keeper is gone
constexpr int64_t kCityLifeLegMost = 4500;  // a patrol that takes longer has lost its way: the next corner
constexpr int64_t kCityLifeFineAgain = 3600;
constexpr float kCityLifeRad = 3.14159265f / 180.0f;

bool cityLifeOpen(const CrowdPlace& p, int hour) {
    if (p.from == p.to) {
        return true;
    }
    return p.from < p.to ? hour >= p.from && hour < p.to : hour >= p.from || hour < p.to;
}

float cityLifeAway(CellPos a, CellPos b) {
    return std::hypot(static_cast<float>(a.x - b.x), static_cast<float>(a.y - b.y));
}

float cityLifeNearest(CellPos c, const std::vector<CellPos>& from) {
    float best = std::numeric_limits<float>::max();
    for (const CellPos& f : from) {
        best = std::min(best, cityLifeAway(c, f));
    }
    return best;
}

}  // namespace

CityLifeRules CityLifeRules::read(const DefDatabase& defs) {
    CityLifeRules r;
    const Def* rules = defs.find("Rules", "CityLifeRules");
    if (rules == nullptr) {
        r.workers = 0;
        r.keepers = 0;
        return r;
    }
    r.present = true;
    const auto whole = [&](const char* key, int& out, int least) { out = std::max(least, static_cast<int>(rules->integer(key, out))); };
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, static_cast<double>(out))); };
    whole("workers", r.workers, 0);
    whole("keepers", r.keepers, 0);
    num("nearM", r.nearM);
    num("farM", r.farM);
    num("hideM", r.hideM);
    whole("watches", r.watches, 2);
    r.watches = std::min(r.watches, 6);
    whole("patrolWait", r.patrolWait, 1);
    num("alarmM", r.alarmM);
    num("streetM", r.streetM);
    num("leashM", r.leashM);
    whole("quietSeconds", r.quietSeconds, 1);
    whole("trespassSeconds", r.trespassSeconds, 1);
    num("trespassGoodwill", r.trespassGoodwill);
    whole("recruitHours", r.recruitHours, 1);
    for (size_t i = 0; i < rules->count("guards"); ++i) {
        const std::string at = "guards." + std::to_string(i);
        r.guards.push_back(Kind{rules->text((at + ".kind").c_str()), std::max(0, static_cast<int>(rules->integer((at + ".count").c_str(), 1)))});
    }
    return r;
}

CityLife::CityLife(Things& things, Map& map, TradeSystem& trade, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), trade_(trade), fighters_(fighters), health_(health), defs_(defs), time_(time), rules_(CityLifeRules::read(defs)) {
    for (size_t k = 0; k < rules_.guards.size(); ++k) {
        roster_.insert(roster_.end(), static_cast<size_t>(rules_.guards[k].count), k);
    }
}

void CityLife::setCity(const CityGround& city) {
    middle_ = CellPos{-1, -1, 0};
    rooms_.assign(city.rooms.size(), Room{});
    for (size_t i = 0; i < city.rooms.size(); ++i) {
        rooms_[i].x = static_cast<float>(city.rooms[i].x);
        rooms_[i].y = static_cast<float>(city.rooms[i].y);
    }
    work_ = city.posts;
    home_ = city.homes;
    for (size_t i = 0; i < work_.size(); ++i) {
        int room = work_[i].room;
        if (room < 0 || room >= static_cast<int>(city.rooms.size())) {  // a pre-made building's: a room of its own
            room = static_cast<int>(rooms_.size());
            rooms_.push_back(Room{work_[i].x, work_[i].y, {}, {}, 0, {}});
        }
        rooms_[static_cast<size_t>(room)].work.push_back(static_cast<int>(i));
    }
    for (const CrowdPlace& p : city.stalls) {  // last: a save counts the places it knows from the front
        rooms_.push_back(Room{p.x, p.y, {static_cast<int>(work_.size())}, {}, 0, p.race});
        work_.push_back(p);
    }
    for (size_t i = 0; i < home_.size(); ++i) {
        if (home_[i].room >= 0 && home_[i].room < static_cast<int>(city.rooms.size())) {
            Room& r = rooms_[static_cast<size_t>(home_[i].room)];
            r.home.push_back(static_cast<int>(i));
            r.beds += home_[i].act == "Sleep" ? 1 : 0;
        }
    }
    guarded_ = city.guarded;
    float x = 0.0f;
    float y = 0.0f;
    for (const CrowdPlace& p : city.garrison) {
        std::vector<CrowdPlace>& list = p.action == "patrol" ? patrol_ : p.action == "mess" ? mess_ : p.action == "drill" ? drill_
                                        : p.action == "rest" ? rest_ : p.action == "bunk" ? bunks_ : posts_;
        list.push_back(p);
        x += p.x;
        y += p.y;
    }
    if (!city.garrison.empty()) {
        const float n = static_cast<float>(city.garrison.size());
        middle_ = CellPos{static_cast<int>(x / n), static_cast<int>(y / n), 0};
    }
}

const Visit* CityLife::visitOf(uint32_t id) const { return id != 0 ? trade_.find(id) : nullptr; }

bool CityLife::usable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return pawn != kNoEntity && reg.valid(pawn) && things_.spawned(pawn) && reg.all_of<Fighter, Health, Position, Visitor>(pawn) && !health_.incapacitated(pawn);
}

std::vector<CellPos> CityLife::playersPeople() const {
    std::vector<CellPos> out;
    for (const auto [pawn, person, pos] : things_.registry().view<const Colonist, const Position>().each()) {
        (void)person;
        if (fighters_.factionOf(pawn) == kPlayerFaction && things_.spawned(pawn)) {
            out.push_back(cellOf(pos));
        }
    }
    return out;
}

void CityLife::letter(const std::string& text, Entity about, int kind) const {
    const DefId id = defs_.idOf("Letters", "CityGarrison");
    if (events_ == nullptr || !id.valid()) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = id;
    e.thing = about;
    e.message = text;
    e.count = kind;
    if (const Position* at = things_.registry().valid(about) ? things_.registry().try_get<Position>(about) : nullptr) {
        e.cell = cellOf(*at);
    }
    events_->push_back(std::move(e));
}

void CityLife::send(Entity pawn, CellPos goal) {
    Fighter& f = things_.registry().get<Fighter>(pawn);
    if (f.hasGoal && f.goal == goal) {
        return;
    }
    f.hasGoal = true;
    f.goal = goal;
    fighters_.replan(pawn);
}

void CityLife::stand(Entity pawn, const CrowdPlace& place) {
    Position& at = things_.registry().get<Position>(pawn);
    at.x = static_cast<float>(place.cell.x) + 0.5f;
    at.y = static_cast<float>(place.cell.y) + 0.5f;
    at.level = place.cell.level;
    Fighter& f = things_.registry().get<Fighter>(pawn);
    f.hasGoal = true;
    f.goal = place.cell;
    fighters_.replan(pawn);
}

// ---- Who is where at what hour ---------------------------------------------------------------------------------------

const CrowdPlace* CityLife::placeOf(const CityPerson& p, int hour) const {
    if (p.work >= 0 && p.work < static_cast<int>(work_.size()) && cityLifeOpen(work_[static_cast<size_t>(p.work)], hour)) {
        return &work_[static_cast<size_t>(p.work)];
    }
    if (p.home >= 0 && p.home < static_cast<int>(rooms_.size())) {
        int left = p.nth;
        for (const int i : rooms_[static_cast<size_t>(p.home)].home) {
            if (cityLifeOpen(home_[static_cast<size_t>(i)], hour) && left-- == 0) {
                return &home_[static_cast<size_t>(i)];
            }
        }
    }
    return nullptr;  // off work and not at home: out in the streets
}

int CityLife::watchOf(Entity pawn) const {
    const auto at = pawn != kNoEntity ? std::find(state_.guards.begin(), state_.guards.end(), pawn) : state_.guards.end();
    return at != state_.guards.end() ? static_cast<int>(at - state_.guards.begin()) % rules_.watches : -1;
}

bool CityLife::onDuty(int watch, int hour) const {
    const int length = 24 / rules_.watches;
    return watch >= 0 && (hour - watch * length + 48) % 24 < length;
}

const CrowdPlace* CityLife::placeOf(size_t guard, int hour) const {
    const size_t slot = guard / static_cast<size_t>(rules_.watches);
    const int length = 24 / rules_.watches;
    const int since = (hour - static_cast<int>(guard % static_cast<size_t>(rules_.watches)) * length + 48) % 24;
    if (since < length) {
        if (slot < posts_.size()) {
            return &posts_[slot];
        }
        return patrol_.empty() ? nullptr : &patrol_[(static_cast<size_t>(state_.leg) + (slot - posts_.size()) * patrol_.size() / 2) % patrol_.size()];
    }
    // Off duty: a meal, drill, time of its own, a meal; then to bed until the next watch.
    const int off = since - length;
    const std::vector<CrowdPlace>& list = off >= length && rules_.watches > 2 ? bunks_ : off == 0 || off == 6 ? mess_ : off < 3 ? drill_ : rest_;
    return slot < list.size() ? &list[slot] : rest_.empty() ? nullptr : &rest_[slot % rest_.size()];
}

const CrowdPlace* CityLife::placeNow(Entity pawn) const {
    const int hour = time_.hourOfDay();
    if (pawn == kNoEntity || pawn == state_.challenger ||
        std::any_of(state_.up.begin(), state_.up.end(), [&](const CityGuardUp& u) { return u.pawn == pawn; })) {
        return nullptr;
    }
    for (const CityPerson& p : state_.people) {
        if (p.pawn == pawn) {
            return placeOf(p, hour);
        }
    }
    const auto at = std::find(state_.guards.begin(), state_.guards.end(), pawn);
    return at != state_.guards.end() ? placeOf(static_cast<size_t>(at - state_.guards.begin()), hour) : nullptr;
}

bool CityLife::kept(Entity pawn) const {
    return placeNow(pawn) != nullptr || watchOf(pawn) >= 0 ||
           std::any_of(state_.up.begin(), state_.up.end(), [&](const CityGuardUp& u) { return u.pawn == pawn; });
}

bool CityLife::pose(Entity pawn, CityPose& out) const {
    if (state_.visit == 0 || !usable(pawn)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const CrowdPlace* place = placeNow(pawn);
    const Fighter& f = reg.get<Fighter>(pawn);
    if (place == nullptr || place->action == "patrol" || f.walk != 0 || f.mode != FightMode::Flee || !(cellOf(reg.get<Position>(pawn)) == place->cell)) {
        return false;
    }
    out.act = place->act;
    if (place->action == "keeper" && (time_.steps / 900 + static_cast<int64_t>(static_cast<uint32_t>(pawn) % 7u)) % 3 == 0) {
        out.act = "Keep";  // between two customers
    }
    const Position& at = reg.get<Position>(pawn);
    const bool exact = place->seatM > 0.0f || !place->race.empty();
    out.x = exact ? place->x : at.x;
    out.y = exact ? place->y : at.y;
    out.seatM = place->seatM;
    const float yaw = (place->yaw - 90.0f) * kCityLifeRad;  // the rules' people look along their own -Y
    out.faceX = std::cos(yaw);
    out.faceY = std::sin(yaw);
    return true;
}

// ---- The city's rooms ------------------------------------------------------------------------------------------------

// The nearest room to `from` where somebody is missing, no nearer than `least` and no farther than `most`.
bool CityLife::settle(CityPerson& p, int hour, const std::vector<CellPos>& from, float least, float most) {
    const bool now = least > 0.0f;  // for a player who comes by: only where somebody would be at this hour
    int work = -1;
    int home = -1;
    int nth = 0;
    float nearWork = most;
    float nearHome = most;
    const std::string race = raceOf(p);
    for (size_t i = 0; i < rooms_.size(); ++i) {
        const Room& r = rooms_[i];
        if (r.race != race) {
            continue;
        }
        const float d = cityLifeNearest(CellPos{static_cast<int>(r.x), static_cast<int>(r.y), 0}, from);
        if (d < least) {
            continue;
        }
        if (d < nearWork) {
            for (const int w : r.work) {
                if ((!now || cityLifeOpen(work_[static_cast<size_t>(w)], hour)) &&
                    std::none_of(state_.people.begin(), state_.people.end(), [&](const CityPerson& o) { return o.work == w; })) {
                    nearWork = d;
                    work = w;
                    break;
                }
            }
        }
        if (d < nearHome && !r.home.empty()) {
            int n = 0;
            while (std::any_of(state_.people.begin(), state_.people.end(), [&](const CityPerson& o) { return o.home == static_cast<int>(i) && o.nth == n; })) {
                ++n;
            }
            CityPerson would;
            would.home = static_cast<int>(i);
            would.nth = n;
            if (n < std::max(1, r.beds) && (!now || placeOf(would, hour) != nullptr)) {
                nearHome = d;
                home = static_cast<int>(i);
                nth = n;
            }
        }
    }
    if (now && work >= 0 && home >= 0) {
        (nearWork <= nearHome ? home : work) = -1;
    }
    if (work >= 0) {
        p.work = work;
    } else if (now && home >= 0) {
        p.work = -1;
    }
    if (home >= 0) {
        p.home = home;
        p.nth = nth;
    }
    return work >= 0 || home >= 0;
}

const std::string& CityLife::raceOf(const CityPerson& p) const {
    static const std::string none;
    return p.work >= 0 && p.work < static_cast<int>(work_.size()) ? work_[static_cast<size_t>(p.work)].race : none;
}

// The stalls of the other races have keepers of their own, made for them: one of the crowd would seldom be of the right race. `now`: the city
// opens, all of them at once; after that one at a time where nobody looks, for those who died (and in a save from before there were any).
void CityLife::keepers(const Visit& visit, bool now) {
    const auto keeps = [&](size_t w) { return std::any_of(state_.people.begin(), state_.people.end(), [&](const CityPerson& p) { return p.work == static_cast<int>(w); }); };
    int have = 0;
    std::vector<std::pair<float, size_t>> open;
    for (const CityPerson& p : state_.people) {
        have += raceOf(p).empty() ? 0 : 1;
    }
    const std::vector<CellPos> seen = playersPeople();
    for (size_t w = 0; w < work_.size(); ++w) {
        if (!work_[w].race.empty() && !keeps(w) && (now || cityLifeNearest(work_[w].cell, seen) >= rules_.hideM)) {
            open.push_back({cityLifeAway(work_[w].cell, visit.spot), w});
        }
    }
    std::stable_sort(open.begin(), open.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [away, w] : open) {
        if (have >= rules_.keepers) {
            return;
        }
        std::string error;
        CityPerson p;
        p.pawn = trade_.addSettlementMember(visit.id, false, work_[w].cell, error, std::string(), work_[w].race);
        p.work = static_cast<int>(w);
        if (p.pawn == kNoEntity) {
            return;
        }
        state_.people.push_back(p);
        ++have;
        if (!now) {
            return;
        }
    }
}

void CityLife::openCity(const Visit& visit) {
    const entt::registry& reg = things_.registry();
    state_.visit = visit.id;
    std::vector<Entity> who;
    for (const Entity m : visit.members) {
        if (reg.valid(m) && reg.all_of<Visitor, Fighter>(m) && reg.get<Visitor>(m).role == VisitorRole::Visitor) {
            who.push_back(m);
        }
    }
    const int hour = time_.hourOfDay();
    const size_t enough = std::min(who.size(), static_cast<size_t>(rules_.workers));
    for (size_t i = 0; i < enough; ++i) {
        CityPerson p;
        p.pawn = who[i];
        settle(p, hour, {visit.spot}, 0.0f, std::numeric_limits<float>::max());
        state_.people.push_back(p);
        if (const CrowdPlace* place = placeOf(p, hour); place != nullptr && usable(p.pawn)) {
            stand(p.pawn, *place);
        }
    }
    keepers(visit, true);
}

void CityLife::people(const Visit& visit, int hour) {
    state_.people.erase(std::remove_if(state_.people.begin(), state_.people.end(),
                                       [&](const CityPerson& p) { return !std::binary_search(visit.members.begin(), visit.members.end(), p.pawn); }),
                        state_.people.end());
    for (const CityPerson& p : state_.people) {
        const CrowdPlace* place = usable(p.pawn) ? placeOf(p, hour) : nullptr;
        if (place != nullptr) {
            send(p.pawn, place->cell);
        }
    }
    if (time_.steps % kCityLifeStandInEvery != 0) {
        return;
    }
    if (hour == kCityLifeHireHour) {
        keepers(visit, false);
    }
    // A city has more rooms than people: whoever is far from the player and out of sight takes a place in a room nearer by.
    const std::vector<CellPos> from = playersPeople();
    if (from.empty()) {
        return;
    }
    CityPerson* farthest = nullptr;
    float most = rules_.farM;
    for (CityPerson& p : state_.people) {
        if (!usable(p.pawn)) {
            continue;
        }
        float d = cityLifeNearest(cellOf(things_.registry().get<Position>(p.pawn)), from);
        if (const CrowdPlace* place = placeOf(p, hour); place != nullptr) {
            d = std::min(d, cityLifeNearest(place->cell, from));
        }
        if (d > most) {
            most = d;
            farthest = &p;
        }
    }
    if (farthest == nullptr || !settle(*farthest, hour, from, rules_.hideM, rules_.nearM)) {
        return;
    }
    if (const CrowdPlace* place = placeOf(*farthest, hour); place != nullptr && cityLifeNearest(place->cell, from) >= rules_.hideM * 0.7f) {
        stand(farthest->pawn, *place);
    }
}

// ---- The garrison ----------------------------------------------------------------------------------------------------

bool CityLife::openGarrison() {
    if (middle_.x < 0 || roster_.empty() || !error_.empty()) {
        return false;
    }
    const int hour = time_.hourOfDay();
    std::vector<std::string> kinds;
    std::vector<CellPos> cells;
    state_.guards.assign(roster_.size(), kNoEntity);
    for (size_t g = 0; g < roster_.size(); ++g) {
        const CrowdPlace* place = placeOf(g, hour);
        kinds.push_back(rules_.guards[roster_[g]].kind);
        cells.push_back(place != nullptr ? place->cell : middle_);
    }
    std::vector<Entity> made;
    uint32_t id = 0;
    if (!trade_.startArena(middle_, kinds, cells, id, made, error_, VisitorRole::Guard)) {
        state_.guards.clear();
        return false;  // without a reason: shut as long as the city is the player's enemy
    }
    state_.garrison = id;
    state_.guards = std::move(made);
    for (const Entity m : state_.guards) {
        things_.registry().get<Fighter>(m).hasGoal = true;
        things_.registry().get<Fighter>(m).mode = FightMode::Flee;  // looks for no enemies of its own until it is called out
    }
    return true;
}

void CityLife::garrison(int hour) {
    const Visit* visit = visitOf(state_.garrison);
    for (Entity& m : state_.guards) {
        if (m != kNoEntity && (visit == nullptr || !std::binary_search(visit->members.begin(), visit->members.end(), m))) {
            m = kNoEntity;
        }
    }
    patrol(hour);
    trespass(hour);
    recruit(hour);
    for (size_t g = 0; g < state_.guards.size(); ++g) {
        const Entity m = state_.guards[g];
        const CrowdPlace* place = usable(m) ? placeNow(m) : nullptr;
        if (place != nullptr) {
            send(m, place->cell);
        }
    }
}

void CityLife::patrol(int hour) {
    bool there = true;
    bool any = false;
    for (size_t g = posts_.size() * static_cast<size_t>(rules_.watches); g < state_.guards.size(); ++g) {
        const CrowdPlace* place = onDuty(static_cast<int>(g) % rules_.watches, hour) && usable(state_.guards[g]) ? placeNow(state_.guards[g]) : nullptr;
        if (place != nullptr) {
            any = true;
            there = there && cityLifeAway(cellOf(things_.registry().get<Position>(state_.guards[g])), place->cell) < 1.5f;
        }
    }
    if (!any || patrol_.empty()) {
        return;
    }
    if (state_.legAt == 0) {
        state_.legAt = -time_.steps - 1;  // on the way since then
    }
    if (there && state_.legAt < 0) {
        state_.legAt = time_.steps;
    }
    if (state_.legAt > 0 ? time_.steps - state_.legAt >= rules_.patrolWait : time_.steps + state_.legAt + 1 > kCityLifeLegMost) {
        state_.leg = (state_.leg + 1) % static_cast<int>(patrol_.size());
        state_.legAt = 0;
    }
}

void CityLife::trespass(int hour) {
    const Visit* visit = visitOf(state_.garrison);
    const entt::registry& reg = things_.registry();
    int area = -1;
    Entity who = kNoEntity;
    if (visit != nullptr && trade_.relation(visit->faction) != Relation::Ally) {
        for (const auto [pawn, person, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)person;
            if (fighters_.factionOf(pawn) != kPlayerFaction || !things_.spawned(pawn) || pos.level != 0 || health_.incapacitated(pawn)) {
                continue;
            }
            for (size_t i = 0; i < guarded_.size(); ++i) {
                const district::GuardedArea& a = guarded_[i];
                const double c = std::cos(a.yaw * static_cast<double>(kCityLifeRad));
                const double s = std::sin(a.yaw * static_cast<double>(kCityLifeRad));
                const double dx = static_cast<double>(pos.x) - a.x;
                const double dy = static_cast<double>(pos.y) - a.y;
                if (std::fabs(dx * c + dy * s) < a.w * 0.5 && std::fabs(-dx * s + dy * c) < a.d * 0.5 && (who == kNoEntity || pawn < who)) {
                    area = static_cast<int>(i);
                    who = pawn;
                }
            }
        }
    }
    if (area < 0) {
        state_.area = -1;
        state_.challenger = kNoEntity;
        state_.stranger = kNoEntity;
        return;
    }
    const CellPos at = cellOf(reg.get<Position>(who));
    if (!usable(state_.challenger)) {
        state_.challenger = kNoEntity;
        float best = std::numeric_limits<float>::max();
        for (const Entity m : state_.guards) {
            const CrowdPlace* place = usable(m) ? placeNow(m) : nullptr;
            if (place == nullptr || place->action == "bunk") {
                continue;  // asleep
            }
            const float d = cityLifeAway(cellOf(reg.get<Position>(m)), at);
            if (d < best) {
                best = d;
                state_.challenger = m;
            }
        }
    }
    if (state_.area < 0) {
        state_.areaSince = time_.steps;
        const Colonist* guard = state_.challenger != kNoEntity ? reg.try_get<Colonist>(state_.challenger) : nullptr;
        const std::string name = guard == nullptr ? std::string("A guard") : guard->lastName.empty() ? guard->firstName : guard->lastName;
        letter(name + " of the garrison: \"The " + guarded_[static_cast<size_t>(area)].name + " is closed to you. Out, now.\"", who, 1);
    }
    state_.area = area;
    state_.stranger = who;
    if (state_.challenger != kNoEntity) {
        const CellPos mine = cellOf(reg.get<Position>(state_.challenger));
        if (cityLifeAway(mine, at) > 2.2f) {
            CellPos beside = at;
            float best = std::numeric_limits<float>::max();
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos c{at.x + dx, at.y + dy, at.level};
                    if ((dx != 0 || dy != 0) && map_.walkable(c) && cityLifeAway(c, mine) < best) {
                        best = cityLifeAway(c, mine);
                        beside = c;
                    }
                }
            }
            send(state_.challenger, beside);
        } else {
            send(state_.challenger, mine);
            if (Posture* posture = things_.registry().try_get<Posture>(state_.challenger)) {
                const Position& me = reg.get<Position>(state_.challenger);
                const Position& them = reg.get<Position>(who);
                const float d = std::max(0.01f, std::hypot(them.x - me.x, them.y - me.y));
                posture->facingX = (them.x - me.x) / d;
                posture->facingY = (them.y - me.y) / d;
            }
        }
    }
    if (time_.steps - state_.areaSince >= rules_.trespassSeconds && (state_.finedAt == 0 || time_.steps - state_.finedAt >= kCityLifeFineAgain)) {
        state_.finedAt = time_.steps;
        std::string ignored;
        if (trade_.adjustGoodwill(visit->faction, rules_.trespassGoodwill, ignored, "went where the garrison forbids it")) {
            letter("The garrison has written you up for staying in the " + guarded_[static_cast<size_t>(area)].name + ". Its people think less of you.", who, 2);
        }
    }
    (void)hour;
}

void CityLife::recruit(int hour) {
    const auto gap = std::find(state_.guards.begin(), state_.guards.end(), kNoEntity);
    if (gap == state_.guards.end() || state_.garrison == 0 || visitOf(state_.garrison) == nullptr) {
        state_.recruitAt = 0;
        return;
    }
    if (state_.recruitAt == 0) {
        state_.recruitAt = time_.steps + static_cast<int64_t>(rules_.recruitHours) * kSecondsPerHour;
        return;
    }
    const size_t g = static_cast<size_t>(gap - state_.guards.begin());
    const CrowdPlace* place = placeOf(g, hour);
    if (time_.steps < state_.recruitAt || g >= roster_.size() || place == nullptr || cityLifeNearest(place->cell, playersPeople()) < rules_.hideM) {
        return;
    }
    std::string error;
    const Entity m = trade_.arenaStandIn(state_.garrison, rules_.guards[roster_[g]].kind, place->cell, error, VisitorRole::Guard);
    if (m != kNoEntity) {
        *gap = m;
        things_.registry().get<Fighter>(m).hasGoal = true;
        things_.registry().get<Fighter>(m).mode = FightMode::Flee;
    }
    state_.recruitAt = 0;
}

// ---- To arms --------------------------------------------------------------------------------------------------------

bool CityLife::raise(Entity pawn, CellPos at) {
    const auto up = std::find_if(state_.up.begin(), state_.up.end(), [&](const CityGuardUp& u) { return u.pawn == pawn; });
    if (up != state_.up.end()) {
        up->until = time_.steps + rules_.quietSeconds;
        return false;
    }
    entt::registry& reg = things_.registry();
    if (!usable(pawn)) {
        return false;
    }
    state_.up.push_back({pawn, time_.steps + rules_.quietSeconds});
    if (state_.challenger == pawn) {
        state_.challenger = kNoEntity;
    }
    reg.remove<Visitor>(pawn);
    Fighter& f = reg.get<Fighter>(pawn);
    f.mode = FightMode::Fight;
    f.advances = true;
    f.anchor = cellOf(reg.get<Position>(pawn));
    f.leash = rules_.leashM;
    f.hasGoal = true;
    f.goal = at;
    fighters_.replan(pawn);
    return true;
}

bool CityLife::lower(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Fighter, Position>(pawn) || reg.all_of<Visitor>(pawn)) {
        return true;
    }
    const uint32_t id = watchOf(pawn) >= 0 ? state_.garrison : state_.visit;
    const Visit* visit = visitOf(id);
    if (visit == nullptr || !std::binary_search(visit->members.begin(), visit->members.end(), pawn)) {
        return true;
    }
    reg.emplace<Visitor>(pawn, Visitor{id, VisitorRole::Guard});
    Fighter& f = reg.get<Fighter>(pawn);
    f.mode = FightMode::Flee;
    f.advances = false;
    f.retreat = false;
    f.leash = 0.0f;
    f.target = kNoEntity;
    f.hasGoal = true;
    f.goal = cellOf(reg.get<Position>(pawn));
    fighters_.replan(pawn);
    return true;
}

bool CityLife::alarms() {
    const Visit* city = visitOf(state_.visit);
    if (city == nullptr) {
        return false;
    }
    if (trade_.hostile(city->faction)) {  // everybody fights the player already, or will be told to (TradeSystem::defend, calm)
        const bool had = !state_.up.empty();
        state_.up.clear();
        state_.alarmUntil = 0;
        return had;
    }
    const entt::registry& reg = things_.registry();
    const Visit* fort = visitOf(state_.garrison);
    std::vector<Entity> guards;
    for (const Visit* v : {city, fort}) {
        for (const Entity m : v != nullptr ? v->members : std::vector<Entity>{}) {
            const Visitor* role = reg.valid(m) ? reg.try_get<Visitor>(m) : nullptr;
            const bool up = std::any_of(state_.up.begin(), state_.up.end(), [&](const CityGuardUp& u) { return u.pawn == m; });
            if ((up || (role != nullptr && role->role == VisitorRole::Guard)) && things_.spawned(m) && !health_.incapacitated(m)) {
                guards.push_back(m);
            }
        }
    }
    if (guards.empty()) {
        return false;
    }
    // Enemies are whoever fights the city, not the player, who is the trade system's business.
    std::vector<CellPos> enemies;
    const FactionId ours = fighters_.factionOf(guards.front());
    for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
        (void)f;
        const FactionId side = fighters_.factionOf(e);
        if (side != kPlayerFaction && side != ours && !fighters_.alliedWithPlayer(side) && things_.spawned(e) && !health_.incapacitated(e) &&
            fighters_.foes(guards.front(), e)) {
            enemies.push_back(cellOf(pos));
        }
    }
    for (const auto [e, a, pos] : reg.view<const Animal, const Position>(entt::exclude<Fighter>).each()) {
        (void)a;
        if (fighters_.factionOf(e) != kPlayerFaction && things_.spawned(e) && !health_.incapacitated(e) && fighters_.foes(guards.front(), e)) {
            enemies.push_back(cellOf(pos));
        }
    }
    bool changed = false;
    const auto nearest = [&](CellPos c) {
        return *std::min_element(enemies.begin(), enemies.end(), [&](CellPos a, CellPos b) { return cityLifeAway(a, c) < cityLifeAway(b, c); });
    };
    const bool called = fort != nullptr && !enemies.empty() && cityLifeAway(nearest(middle_), middle_) < rules_.alarmM;
    if (called) {
        if (time_.steps >= state_.alarmUntil) {
            letter("The garrison is called to arms: something hostile is close to its walls.", kNoEntity, 2);
        }
        state_.alarmUntil = time_.steps + rules_.quietSeconds;
    }
    for (const Entity m : guards) {
        if (enemies.empty()) {
            break;
        }
        const CellPos at = cellOf(reg.get<Position>(m));
        const CellPos foe = nearest(at);
        if ((called && watchOf(m) >= 0) || cityLifeAway(foe, at) < rules_.streetM) {
            changed = raise(m, foe) || changed;
        }
    }
    for (size_t i = 0; i < state_.up.size();) {
        const Entity m = state_.up[i].pawn;
        if (time_.steps >= state_.up[i].until || std::find(guards.begin(), guards.end(), m) == guards.end()) {
            state_.up.erase(state_.up.begin() + static_cast<std::ptrdiff_t>(i));
            lower(m);
            changed = true;
        } else {
            ++i;
        }
    }
    return changed;
}

bool CityLife::standsTo(const std::string& faction) const {
    const Visit* city = state_.up.empty() ? nullptr : visitOf(state_.visit);
    return city != nullptr && city->faction == faction;
}

// ---- The step -------------------------------------------------------------------------------------------------------

bool CityLife::step() {
    if (!rules_.present || (work_.empty() && home_.empty() && middle_.x < 0) || time_.steps % kCityLifeEvery != 0) {
        return false;
    }
    if (state_.visit == 0) {
        for (const Visit& v : trade_.state().visits) {
            if (v.kind == VisitKind::Settlement && v.range > 0 && v.phase == VisitPhase::Staying) {
                openCity(v);
                break;
            }
        }
        if (state_.visit == 0) {
            return false;
        }
    }
    if (state_.garrison == 0) {
        openGarrison();
    }
    const bool changed = alarms();
    const int hour = time_.hourOfDay();
    if (const Visit* city = visitOf(state_.visit); city != nullptr && city->phase == VisitPhase::Staying) {
        people(*city, hour);
    }
    if (const Visit* fort = visitOf(state_.garrison); fort != nullptr && fort->phase == VisitPhase::Staying) {
        garrison(hour);
    }
    return changed;
}

bool CityLife::restore(CityLifeState state, std::string& error) {
    if (state.leg < 0 || state.people.size() > 4096 || state.guards.size() > 4096 ||
        std::any_of(state.people.begin(), state.people.end(), [](const CityPerson& p) { return p.nth < 0; })) {
        error = "the save has people of the city who don't fit the data files";
        return false;
    }
    state_ = std::move(state);
    if (state_.garrison != 0) {
        state_.guards.resize(roster_.size(), kNoEntity);  // the data files may keep more of them now, or fewer
    }
    return true;
}

void CityLife::hashState(StateHasher& h) const {
    if (state_.visit == 0) {
        return;  // a map without the city hashes as before
    }
    h.add(state_.visit);
    h.add(state_.garrison);
    for (const CityPerson& p : state_.people) {
        h.add(static_cast<uint32_t>(p.pawn));
        h.add(p.work);
        h.add(p.home);
        h.add(p.nth);
    }
    for (const Entity m : state_.guards) {
        h.add(static_cast<uint32_t>(m));
    }
    for (const CityGuardUp& u : state_.up) {
        h.add(static_cast<uint32_t>(u.pawn));
        h.add(u.until);
    }
    h.add(state_.alarmUntil);
    h.add(state_.recruitAt);
    h.add(state_.leg);
    h.add(state_.legAt);
    h.add(state_.area);
    h.add(state_.areaSince);
    h.add(state_.finedAt);
}

}  // namespace colony
