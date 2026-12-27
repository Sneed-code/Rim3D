#include "ColonySim/Animals.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Wildlife.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

// Wild animals that live by themselves (docs/design/wildlife.md, all ours): herds that come from the country beyond the
// map's edge and go back to it, calve, travel to water and grazing, keep away from where people are busy, and come for
// ripening fields and dead animals.

namespace colony {

namespace {

constexpr int kRangeBlock = 16;           // metres of a square of unrest
constexpr int kRangeWalkCheck = 5;        // seconds between looks at one that is walking
constexpr int kRangePerson = 40;          // unrest a person adds to the square they are in, at each look (every 10 minutes)
constexpr int kRangeInUse = 3;            // buildings in a square that keep it uneasy long after people have gone
constexpr float kRangeGather = 60.0f;     // metres from its leader within which a herd sets off with it
constexpr float kRangeCarrionNear = 25.0f;   // metres from a dead animal at which a walk to it ends (as trekStep)
constexpr int kRangeRest = 4 * 3600;        // seconds one that found no way stays put before it sets off again
constexpr int kRangeSpots = 12;           // places looked at for a better one

float rangeDist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

Rng rangeRngFor(uint64_t seed, Entity e, int64_t now) {
    return Rng(splitMix64(seed ^ 0x72616E676531ULL ^ (static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL) ^
                          (static_cast<uint64_t>(now) << 21)),
               17);
}

bool rangeDead(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h != nullptr && h->dead;
}

bool rangeAble(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h == nullptr || (!h->dead && !h->downed);
}

int rangeAcross(int cells) { return (cells + kRangeBlock - 1) / kRangeBlock; }

}  // namespace

void AnimalSystem::setWildlife(WildlifeSystem* wildlife) {
    wildlife_ = wildlife != nullptr && wildlife->active() ? wildlife : nullptr;
    for (Kind& k : kinds_) {
        k.range = wildlife_ != nullptr ? wildlife_->kindIndex(k.def) : -1;
    }
}

// ---- Coming and going -----------------------------------------------------------------------------

double AnimalSystem::stayHours() const {
    // A smaller map is crossed sooner.
    const double across = std::sqrt(static_cast<double>(map_.width()) * static_cast<double>(map_.height())) / 1000.0;
    return static_cast<double>(wildlife_->rules().stayDays) * 24.0 * std::clamp(across, 0.4, 1.5);
}

// Heads of the kind the map should have: its share of the tile's, fewer where it is noisy all over.
double AnimalSystem::rangeShare(const Kind& kind, int season) const {
    double noise = 0.0;
    for (const uint16_t u : saved_.unrest) {
        noise += static_cast<double>(u);
    }
    noise = saved_.unrest.empty() ? 0.0 : noise / static_cast<double>(saved_.unrest.size()) / 1000.0;
    return wildlife_->expected(kind.range, static_cast<double>(map_.width()) * static_cast<double>(map_.height()), season) *
           (1.0 - 0.6 * static_cast<double>(kind.wildness) * noise);
}

void AnimalSystem::rangeHour(int64_t now) {
    const entt::registry& reg = things_.registry();
    fadeUnrest();
    const int64_t today = now / kSecondsPerDay;
    if (saved_.cropDay != today) {
        saved_.cropDay = today;
        saved_.cropsEaten = 0;
    }
    std::vector<int> onMap(wildlife_->kinds().size(), 0);
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        const Kind* kind = a.wild && !reg.all_of<TownOwned>(e) && !rangeDead(reg, e) ? kindOf(e) : nullptr;
        if (kind != nullptr && kind->range >= 0) {
            ++onMap[static_cast<size_t>(kind->range)];
        }
    }
    wildlife_->count(onMap);
    wildlife_->step(today);
    const int season = time_.season();
    rangeGroups(now, season, onMap);
    rangeBirths(now, season);
}

// Each group on the map goes back over the edge after some days, and others come in, so that on average the map holds its
// share of the tile's heads. The further it is from that, the quicker they go or come.
void AnimalSystem::rangeGroups(int64_t now, int season, const std::vector<int>& onMap) {
    entt::registry& reg = things_.registry();
    const double stay = stayHours();
    std::vector<double> want(kinds_.size(), 0.0);
    const auto pull = [](double have, double should, double group) {
        const double p = (have + group) / (should + group);
        return std::clamp(p * p, 0.1, 6.0);
    };
    for (size_t i = 0; i < kinds_.size(); ++i) {
        if (kinds_[i].range >= 0) {
            want[i] = rangeShare(kinds_[i], season);
        }
    }
    // The groups, each by its leader.
    std::map<Entity, bool> leaders;  // to whether the group may go
    std::map<uint32_t, Entity> leadOf;
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (a.wild && a.started && a.herd != 0 && rangeAble(reg, e)) {
            const auto [it, first] = leadOf.emplace(a.herd, e);
            if (!first && e < it->second) {
                it->second = e;
            }
        }
    }
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (!a.wild || !a.started || reg.all_of<TownOwned>(e) || !rangeAble(reg, e)) {
            continue;
        }
        const AnimalCare* care = reg.try_get<AnimalCare>(e);
        const bool free = a.temper == AnimalTemper::Calm && now >= a.staysUntil && a.trek != TrekWhy::Leave && a.burrow == BurrowPhase::None &&
                          !reg.all_of<Mount>(e) && (care == nullptr || (!care->markHunt && !care->markTame && care->heldUntil <= now));
        const Entity lead = a.herd != 0 ? leadOf.at(a.herd) : e;
        const auto [it, first] = leaders.emplace(lead, free);
        if (!first) {
            it->second = it->second && free;
        }
    }
    for (const auto& [lead, free] : leaders) {
        const Kind* kind = kindOf(lead);
        if (!free || kind == nullptr || kind->range < 0) {
            continue;
        }
        const double group = wildlife_->kinds()[static_cast<size_t>(kind->range)].herd;
        const double should = want[static_cast<size_t>(kind - kinds_.data())];
        const double chance = pull(static_cast<double>(onMap[static_cast<size_t>(kind->range)]), should, group) / stay;
        if (static_cast<double>(rng_.unit()) >= chance) {
            continue;
        }
        const Position pos = reg.get<Position>(lead);
        CellPos exit;
        float best = std::numeric_limits<float>::max();
        for (int tries = 0; tries < 5; ++tries) {
            CellPos c;
            if (pickEdgeCell(rng_, c)) {
                const float d2 = rangeDist2(pos.x, pos.y, static_cast<float>(c.x), static_cast<float>(c.y));
                if (d2 < best) {
                    best = d2;
                    exit = c;
                }
            }
        }
        if (best < std::numeric_limits<float>::max()) {
            startTrek(lead, exit, TrekWhy::Leave);
        }
    }
    // Newcomers.
    const float most = 1.8f * targetWeight();
    for (size_t i = 0; i < kinds_.size(); ++i) {
        const Kind& kind = kinds_[i];
        if (kind.range < 0 || want[i] <= 0.0) {
            continue;
        }
        const WildKindFacts& facts = wildlife_->kinds()[static_cast<size_t>(kind.range)];
        const int here = onMap[static_cast<size_t>(kind.range)];
        const double chance = want[i] / (facts.herd * stay) / pull(static_cast<double>(here), want[i], facts.herd);
        if (static_cast<double>(rng_.unit()) >= chance || wildWeight() >= most) {
            continue;
        }
        const int beyond = wildlife_->beyond(kind.range);
        const int size = std::min(beyond, kind.herdMin + static_cast<int>(rng_.below(static_cast<uint32_t>(kind.herdMax - kind.herdMin + 1))));
        // They come in where it is quiet.
        CellPos edge;
        int quiet = std::numeric_limits<int>::max();
        for (int tries = 0; tries < 4; ++tries) {
            CellPos c;
            if (pickEdgeCell(rng_, c)) {
                const int u = unrestAt(static_cast<float>(c.x), static_cast<float>(c.y));
                if (u < quiet) {
                    quiet = u;
                    edge = c;
                }
            }
        }
        if (size <= 0 || quiet == std::numeric_limits<int>::max()) {
            continue;
        }
        std::vector<Entity> placed;
        placeGroup(static_cast<int>(i), edge, rng_, true, true, size, &placed, -1);
        saved_.stats.arrived += placed.size();
        wildlife_->moved(kind.range, static_cast<int>(placed.size()));
        CellPos inland;
        if (!placed.empty() && pickGroundCell(rng_, false, inland)) {
            startTrek(placed.front(), inland, TrekWhy::Roam);
        }
    }
}

void AnimalSystem::rangeBirths(int64_t now, int season) {
    if (!female_ || wildWeight() > 1.4f * targetWeight()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> mothers;
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (a.wild && a.started && a.temper == AnimalTemper::Calm && a.trek != TrekWhy::Leave && a.burrow == BurrowPhase::None && a.mode != AnimalMode::Flee &&
            a.mode != AnimalMode::Seized && rangeAble(reg, e) && isAdult(e) && !reg.all_of<TownOwned>(e) && female_(e)) {
            mothers.push_back(e);
        }
    }
    std::sort(mothers.begin(), mothers.end());
    for (const Entity e : mothers) {
        const Kind* kind = kindOf(e);
        if (kind == nullptr || kind->range < 0) {
            continue;
        }
        const Def& def = defs_.get(kind->def);
        const int least = std::max(1, static_cast<int>(def.number("race.litterSize.min", 1.0)));
        const int litterMost = std::max(least, static_cast<int>(def.number("race.litterSize.max", static_cast<double>(least))));
        const double chance = wildlife_->birthChance(kind->range, season) * static_cast<double>(rules_.bornOnMap) / 24.0 / (0.5 * (least + litterMost));
        Rng rng = rangeRngFor(seed_, e, now);
        if (static_cast<double>(rng.unit()) >= chance) {
            continue;
        }
        // The young are among the tile's heads already: born where they can be seen.
        const int room = wildlife_->beyond(kind->range);
        const int litter = std::min(room, least + static_cast<int>(rng.below(static_cast<uint32_t>(litterMost - least + 1))));
        const CellPos at = cellOf(reg.get<Position>(e));
        int born = 0;
        for (int tries = 0; tries < 12 && born < litter; ++tries) {
            const CellPos c{at.x + static_cast<int>(rng.below(3)) - 1, at.y + static_cast<int>(rng.below(3)) - 1, at.level};
            if (!map_.walkable(c) || map_.blocksAnimals(c)) {
                continue;
            }
            const Entity baby = things_.spawn(kind->def, c);
            if (baby == kNoEntity) {
                continue;
            }
            Animal& mother = reg.get<Animal>(e);  // (spawning moves components)
            if (mother.herd == 0) {
                mother.herd = saved_.nextHerd++;  // it follows her
            }
            Animal& young = reg.get<Animal>(baby);
            young.bornAt = now;
            young.herd = mother.herd;
            young.staysUntil = now + kSecondsPerDay;
            ++born;
        }
        if (born > 0) {
            saved_.stats.born += static_cast<uint64_t>(born);
            wildlife_->moved(kind->range, born);
        }
    }
}

void AnimalSystem::thinToWildlife() {
    if (wildlife_ == nullptr || !saved_.populated) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::map<std::pair<uint32_t, Entity>, std::vector<Entity>> groups;
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        const Kind* kind = a.wild && !a.started && !reg.all_of<TownOwned>(e) ? kindOf(e) : nullptr;
        if (kind != nullptr && kind->range >= 0) {
            groups[{a.herd, a.herd == 0 ? e : kNoEntity}].push_back(e);
        }
    }
    for (auto& [id, members] : groups) {
        (void)id;
        const Kind* kind = kindOf(members.front());
        if (static_cast<double>(rng_.unit()) >= std::max(0.0, wildlife_->share(kind->range))) {
            for (const Entity e : members) {
                things_.destroy(e);
            }
        }
    }
}

// ---- Unrest ---------------------------------------------------------------------------------------

int AnimalSystem::unrestAt(float x, float y) const {
    const int across = rangeAcross(map_.width());
    const int bx = static_cast<int>(std::floor(x)) / kRangeBlock;
    const int by = static_cast<int>(std::floor(y)) / kRangeBlock;
    if (saved_.unrest.empty() || x < 0.0f || y < 0.0f || bx >= across || by >= rangeAcross(map_.height())) {
        return 0;
    }
    return saved_.unrest[static_cast<size_t>(by * across + bx)];
}

void AnimalSystem::addUnrest(float x, float y, int amount) {
    if (wildlife_ == nullptr || !saved_.populated || x < 0.0f || y < 0.0f) {
        return;
    }
    const int across = rangeAcross(map_.width());
    const int down = rangeAcross(map_.height());
    if (saved_.unrest.empty()) {
        saved_.unrest.assign(static_cast<size_t>(across) * static_cast<size_t>(down), 0);
    }
    const int bx = static_cast<int>(x) / kRangeBlock;
    const int by = static_cast<int>(y) / kRangeBlock;
    for (int j = std::max(0, by - 1); j <= std::min(down - 1, by + 1); ++j) {
        for (int i = std::max(0, bx - 1); i <= std::min(across - 1, bx + 1); ++i) {
            uint16_t& u = saved_.unrest[static_cast<size_t>(j * across + i)];
            u = static_cast<uint16_t>(std::min(1000, u + (i == bx && j == by ? amount : amount / 2)));
        }
    }
}

// Where people are about now. Every ten game minutes.
void AnimalSystem::noteUnrest() {
    const entt::registry& reg = things_.registry();
    for (const auto [e, posture, pos] : reg.view<const Posture, const Position>().each()) {
        (void)posture;
        if (!reg.all_of<Animal>(e) && things_.spawned(e) && rangeAble(reg, e)) {
            addUnrest(pos.x, pos.y, kRangePerson);
        }
    }
}

// It dies down by a twelfth an hour, but slowly where there are buildings people use.
void AnimalSystem::fadeUnrest() {
    if (saved_.unrest.empty()) {
        return;
    }
    const int across = rangeAcross(map_.width());
    std::vector<uint8_t> built(saved_.unrest.size(), 0);
    for (const auto [e, thing, pos] : things_.registry().view<const Thing, const Position>().each()) {
        (void)e;
        if (thing.category == ThingCategory::Building && pos.x >= 0.0f && pos.y >= 0.0f) {
            const size_t i = static_cast<size_t>(static_cast<int>(pos.y) / kRangeBlock * across + static_cast<int>(pos.x) / kRangeBlock);
            if (i < built.size() && built[i] < kRangeInUse) {
                ++built[i];
            }
        }
    }
    bool any = false;
    for (size_t i = 0; i < saved_.unrest.size(); ++i) {
        const int u = saved_.unrest[i];
        saved_.unrest[i] = static_cast<uint16_t>(std::max(0, u - std::max(1, built[i] >= kRangeInUse && u > 100 ? u / 60 : u / 12)));
        any = any || saved_.unrest[i] != 0;
    }
    if (!any) {
        saved_.unrest.clear();
    }
}

int AnimalSystem::unrestLimit(const Kind& kind) const {
    const float shy = rules_.unrestTame + (rules_.unrestShy - rules_.unrestTame) * kind.wildness;
    return static_cast<int>(shy * (kind.bodySize >= rules_.bolderAt ? 1.4f : 1.0f));
}

// ---- Long walks -----------------------------------------------------------------------------------

void AnimalSystem::startTrek(Entity leader, CellPos to, TrekWhy why) {
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const uint32_t herd = reg.get<Animal>(leader).herd;
    const Position lp = reg.get<Position>(leader);
    ++saved_.stats.treks;
    const auto send = [&](Entity e, Animal& a) {
        a.trek = why;
        a.trekTo = to;
        a.trekUntil = now + rules_.trekSteps;
        a.raider = false;
        if (a.mode == AnimalMode::Idle || a.mode == AnimalMode::Rest) {
            const int64_t soon = now + 1 + static_cast<int64_t>(rangeRngFor(seed_, e, now).below(40));
            a.nextThink = std::min(a.nextThink, soon);
            a.until = std::min(a.until, soon);
        }
    };
    send(leader, reg.get<Animal>(leader));
    if (herd == 0) {
        return;
    }
    for (const auto [e, a, pos] : reg.view<Animal, const Position>().each()) {
        if (e != leader && a.herd == herd && a.wild && rangeAble(reg, e) &&
            (why == TrekWhy::Leave || rangeDist2(pos.x, pos.y, lp.x, lp.y) <= kRangeGather * kRangeGather)) {
            send(e, a);
        }
    }
}

bool AnimalSystem::sendHerd(Entity animal, CellPos to, TrekWhy why) {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(animal) || !reg.all_of<Animal, Position>(animal) || !reg.get<Animal>(animal).wild || !rangeAble(reg, animal) || !map_.inBounds(to)) {
        return false;
    }
    startTrek(animal, to, why);
    return true;
}

bool AnimalSystem::trekStep(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    const int64_t now = time_.seconds;
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    const float tx = static_cast<float>(a.trekTo.x) + 0.5f;
    const float ty = static_cast<float>(a.trekTo.y) + 0.5f;
    const float d = std::sqrt(rangeDist2(pos.x, pos.y, tx, ty));
    const TrekWhy why = a.trek;
    if (now >= a.trekUntil || pos.level != 0) {
        a.trek = TrekWhy::None;
        a.trekUntil = now + kRangeRest;
        return false;
    }
    if (why == TrekWhy::Leave) {
        const float edge = std::min(std::min(pos.x, static_cast<float>(map_.width()) - pos.x), std::min(pos.y, static_cast<float>(map_.height()) - pos.y));
        if (edge <= rules_.edgeReach && tryLeave(e, a, kind, rng)) {
            a.nextThink = now + kRangeWalkCheck;
            return true;
        }
    }
    if (d <= (why == TrekWhy::Leave || why == TrekWhy::Crops ? 4.0f : (why == TrekWhy::Prey ? 25.0f : 9.0f))) {
        a.trek = TrekWhy::None;
        a.trekUntil = now;
        if (why == TrekWhy::Water) {
            a.drinkAt = now;
            return startDrink(e, a, kind, rng);
        }
        a.raider = why == TrekWhy::Crops;
        return false;
    }
    // One leg: straight there, or as near to that as the ground lets it; round what is in the way if it must.
    const float leg = std::min(d, rules_.trekLeg);
    const float ahead = std::atan2(ty - pos.y, tx - pos.x) + rng.range(-0.15f, 0.15f);
    const float side = rng.unit() < 0.5f ? 1.0f : -1.0f;
    const float pace = walkPace(kind, a, 1.0f, a.food, a.food) * (why == TrekWhy::Prey ? 1.0f : rules_.trekPace);
    for (const float turn : {0.0f, 0.4f, -0.4f, 0.8f, -0.8f}) {
        const float angle = ahead + side * turn;
        if (walkTo(e, a, kind, pos.x + std::cos(angle) * leg, pos.y + std::sin(angle) * leg, AnimalMode::Trek)) {
            reg.get<Mover>(e).metresPerStep = pace;
            a.nextThink = now + kRangeWalkCheck;
            return true;
        }
    }
    const float nearer = std::max(3.0f, d - 14.0f);
    std::vector<CellPos> route;
    if (searchNear(e, 30, [&](CellPos c) {
            return rangeDist2(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, tx, ty) <= nearer * nearer;
        }, route) && route.size() > 1) {
        walkRoute(e, a, kind, std::move(route), pace, AnimalMode::Trek);
        a.nextThink = now + kRangeWalkCheck;
        return true;
    }
    a.trek = TrekWhy::None;  // no way there: it stays where it is for a while
    a.trekUntil = now + kRangeRest;
    return false;
}

int AnimalSystem::grazingAround(CellPos c) const {
    int found = 0;
    for (int y = -8; y <= 8; y += 4) {
        for (int x = -8; x <= 8; x += 4) {
            const CellPos n{c.x + x, c.y + y, 0};
            found += map_.inBounds(n) && plants_.has(n) && mealOf(n, false) > 0.0f && plants_.growth(n) >= rules_.minPlantGrowth ? 1 : 0;
        }
    }
    return found;
}

float AnimalSystem::mealOf(CellPos c, bool raider) const {
    const DefId plant = plants_.defAt(c);
    if (!plant.valid()) {
        return 0.0f;
    }
    if (raider && cropMeal_[plant.value] > 0.0f) {
        return cropMeal_[plant.value];
    }
    return nutrition_[plant.value];
}

bool AnimalSystem::calmerGround(Entity e, const Kind& kind, Rng& rng, float radius, bool grazing, CellPos& out) const {
    const Position& pos = things_.registry().get<Position>(e);
    const int limit = unrestLimit(kind);
    const int here = unrestAt(pos.x, pos.y);
    float best = std::numeric_limits<float>::lowest();
    for (int i = 0; i < kRangeSpots; ++i) {
        const float angle = 6.2831853f * (static_cast<float>(i) + rng.unit()) / static_cast<float>(kRangeSpots);
        const float r = radius * rng.range(0.35f, 1.0f);
        const CellPos c{static_cast<int>(std::floor(pos.x + std::cos(angle) * r)), static_cast<int>(std::floor(pos.y + std::sin(angle) * r)), 0};
        if (!map_.inBounds(c) || !map_.walkable(c)) {
            continue;
        }
        const int there = unrestAt(static_cast<float>(c.x), static_cast<float>(c.y));
        const int food = kind.grazer ? grazingAround(c) : 0;
        if ((grazing && food < 5) || (there > limit && there >= here * 3 / 4)) {
            continue;
        }
        const float score = -static_cast<float>(there) / 100.0f + 0.3f * static_cast<float>(food) - r / 60.0f;
        if (score > best) {
            best = score;
            out = c;
        }
    }
    return best > std::numeric_limits<float>::lowest();
}

bool AnimalSystem::moveOn(Entity e, Animal& a, const Kind& kind, Rng& rng, float cap) {
    if (a.temper != AnimalTemper::Calm || a.mode == AnimalMode::Sleep || time_.seconds < a.trekUntil) {
        return false;
    }
    const AnimalCare* care = things_.registry().try_get<AnimalCare>(e);
    if (care != nullptr && care->heldUntil > time_.seconds) {
        return false;
    }
    const Position pos = things_.registry().get<Position>(e);
    if (pos.level != 0) {
        return false;
    }
    CellPos to;
    if (kind.grazer && a.feeding && !a.raider && rng.unit() < rules_.cropChance && fieldNear(e, kind, to)) {
        startTrek(e, to, TrekWhy::Crops);
        return trekStep(e, a, kind, rng);
    }
    if (!a.raider && unrestAt(pos.x, pos.y) > unrestLimit(kind) && calmerGround(e, kind, rng, 90.0f, false, to)) {
        startTrek(e, to, TrekWhy::Roam);
        return trekStep(e, a, kind, rng);
    }
    // Hungry, and there is nothing within its reach here (decide has looked).
    if (kind.grazer && a.feeding && a.food < 0.35f * cap && calmerGround(e, kind, rng, rules_.pastureRadius, true, to)) {
        startTrek(e, to, TrekWhy::Pasture);
        return trekStep(e, a, kind, rng);
    }
    return false;
}

bool AnimalSystem::farWater(Entity e, Rng& rng, CellPos& out) const {
    const Position& pos = things_.registry().get<Position>(e);
    const int cx = static_cast<int>(pos.x);
    const int cy = static_cast<int>(pos.y);
    constexpr int kStep = 4;
    const int rings = static_cast<int>(rules_.waterRadius) / kStep;
    const int shift = static_cast<int>(rng.below(kStep));
    // Rings of a 4 m grid, the nearest first; then the bank beside the water found.
    for (int r = rules_.drinkRadius / kStep / 2; r <= rings; ++r) {
        for (int i = 0; i < 8 * r; ++i) {
            const int along = i % (2 * r);
            const int gx = i < 2 * r ? along - r : (i < 4 * r ? r : (i < 6 * r ? r - along : -r));
            const int gy = i < 2 * r ? -r : (i < 4 * r ? along - r : (i < 6 * r ? r : r - along));
            const CellPos c{cx + gx * kStep + shift, cy + gy * kStep + shift, 0};
            if (!map_.inBounds(c) || (map_.terrain(c) != Terrain::Water && map_.terrain(c) != Terrain::ShallowWater)) {
                continue;
            }
            for (int k = 1; k <= 12; ++k) {  // towards the animal until there is dry land
                const float share = std::min(1.0f, static_cast<float>(k) / std::max(1.0f, std::hypot(pos.x - static_cast<float>(c.x), pos.y - static_cast<float>(c.y))));
                const CellPos b{c.x + static_cast<int>(std::lround((pos.x - static_cast<float>(c.x)) * share)),
                                c.y + static_cast<int>(std::lround((pos.y - static_cast<float>(c.y)) * share)), 0};
                if (map_.inBounds(b) && map_.walkable(b) && map_.terrain(b) != Terrain::ShallowWater && map_.terrain(b) != Terrain::Water) {
                    out = b;
                    return true;
                }
            }
        }
    }
    return false;
}

// ---- Fields ---------------------------------------------------------------------------------------

bool AnimalSystem::mayRaidFields() const {
    return wildlife_ != nullptr && saved_.cropsEaten < rules_.cropsPerDay && time_.seconds >= static_cast<int64_t>(rules_.cropGraceDays) * kSecondsPerDay;
}

// The nearest cell of a ripening food crop it smells, where it is quiet enough for it now (at night, mostly).
bool AnimalSystem::fieldNear(Entity e, const Kind& kind, CellPos& out) const {
    if (fields_ == nullptr || !mayRaidFields()) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    float best = rules_.cropRadius * rules_.cropRadius;
    bool found = false;
    for (const GrowingZone& zone : fields_->zones()) {
        for (const CellPos& c : zone.cells) {
            const float d2 = rangeDist2(pos.x, pos.y, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
            if (c.level != 0 || d2 >= best || !plants_.has(c) || cropMeal_[plants_.defAt(c).value] <= 0.0f || plants_.growth(c) < 0.4f || !map_.walkable(c) ||
                map_.roof(c) != Roof::None) {
                continue;
            }
            best = d2;
            out = c;
            found = true;
        }
    }
    if (!found) {
        return false;
    }
    // Not while anyone is up and about there.
    const float shy = rules_.noticePerson * (kind.bodySize >= rules_.bolderAt ? 1.0f : 2.5f);
    for (const auto [p, posture, at] : reg.view<const Posture, const Position>().each()) {
        (void)posture;
        if (!reg.all_of<Animal>(p) && things_.spawned(p) && rangeAble(reg, p) && rangeDist2(at.x, at.y, static_cast<float>(out.x), static_cast<float>(out.y)) < shy * shy) {
            return false;
        }
    }
    return true;
}

// ---- Dead animals and trails ----------------------------------------------------------------------

float AnimalSystem::meatLeft(Entity corpse) const {
    const Animal* a = things_.registry().valid(corpse) ? things_.registry().try_get<Animal>(corpse) : nullptr;
    return a != nullptr ? std::clamp(1.0f - a->eaten, 0.0f, 1.0f) : 1.0f;
}

bool AnimalSystem::startCarrion(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    Entity best = kNoEntity;
    float bestD = rules_.carrionRadius * rules_.carrionRadius;
    for (const auto [other, oa, op] : reg.view<const Animal, const Position>().each()) {
        if (!oa.wild || op.level != pos.level || oa.eaten >= 0.9f || !rangeDead(reg, other) || !things_.spawned(other) ||
            (oa.diedAt >= 0 && now - oa.diedAt > static_cast<int64_t>(rules_.carrionDays) * kSecondsPerDay)) {
            continue;
        }
        const AnimalCare* care = reg.try_get<AnimalCare>(other);
        if (care != nullptr && (care->markHunt || care->collect)) {
            continue;  // a hunter's
        }
        const float d2 = rangeDist2(pos.x, pos.y, op.x, op.y);
        if (d2 < bestD || (d2 == bestD && other < best)) {
            bestD = d2;
            best = other;
        }
    }
    if (best == kNoEntity) {
        return false;
    }
    const Position& at = reg.get<Position>(best);
    if (unrestAt(at.x, at.y) > unrestLimit(kind)) {
        return false;
    }
    a.enemy = best;
    if (!walkAt(e, a, kind, at.x, at.y, rules_.wanderSpeed, AnimalMode::Feast)) {
        a.enemy = kNoEntity;
        if (a.trek != TrekWhy::None || now < a.trekUntil || bestD <= kRangeCarrionNear * kRangeCarrionNear) {
            return false;
        }
        startTrek(e, cellOf(at), TrekWhy::Prey);  // round what is in the way
        Rng rng = rangeRngFor(seed_, e, now);
        return trekStep(e, a, kind, rng);
    }
    a.trek = TrekWhy::None;
    a.trekUntil = now;
    a.nextThink = now + kRangeWalkCheck;
    ++saved_.stats.scavenged;
    return true;
}

bool AnimalSystem::startTrail(Entity e, Animal& a, const Kind& kind, int64_t now) {
    if (now < a.trekUntil) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    const float most = capacity(kind, now - a.bornAt) * rules_.preyMaxRatio;
    Entity best = kNoEntity;
    float bestD = rules_.trailRadius * rules_.trailRadius;
    for (const auto [other, oa, op] : reg.view<const Animal, const Position>().each()) {
        const Kind* ok = oa.wild ? kindOf(other) : nullptr;
        const float d2 = rangeDist2(pos.x, pos.y, op.x, op.y);
        if (ok == nullptr || ok->predator || !oa.started || op.level != 0 || d2 > bestD || (d2 == bestD && best != kNoEntity && best < other) ||
            !rangeAble(reg, other) || !things_.spawned(other) || capacity(*ok, now - oa.bornAt) > most || unrestAt(op.x, op.y) > unrestLimit(kind)) {
            continue;
        }
        best = other;
        bestD = d2;
    }
    if (best == kNoEntity || bestD <= rules_.huntRadius * rules_.huntRadius) {
        return false;
    }
    startTrek(e, cellOf(reg.get<Position>(best)), TrekWhy::Prey);
    Rng rng = rangeRngFor(seed_, e, now);
    return trekStep(e, a, kind, rng);
}

}  // namespace colony
