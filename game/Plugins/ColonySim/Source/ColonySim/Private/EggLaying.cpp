// People who lay eggs (EggLaying.h, docs/design/egg-laying.md).
#include "ColonySim/EggLaying.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Towns.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr const char* kEggPhaseNames[kEggPhases] = {"none", "undress", "squat", "strain", "drop", "look", "rise", "dress"};

float eggLayDistSq(const Position& a, CellPos b) {
    const float dx = a.x - static_cast<float>(b.x) - 0.5f;
    const float dy = a.y - static_cast<float>(b.y) - 0.5f;
    return dx * dx + dy * dy;
}

}  // namespace

EggLayingRules EggLayingRules::read(const DefDatabase& defs) {
    EggLayingRules r;
    const Def* def = defs.find("Rules", "EggLaying");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const std::string& path, float& out) { out = static_cast<float>(def->number(path.c_str(), static_cast<double>(out))); };
    for (size_t i = 1; i < kEggPhases; ++i) {
        num(std::string("seconds.") + kEggPhaseNames[i], r.seconds[i]);
        r.seconds[i] = std::max(0.1f, r.seconds[i]);
    }
    num("afterWakingHours", r.afterWakingHours);
    num("retryHours", r.retryHours);
    num("lateDays", r.lateDays);
    num("eatFirst", r.eatFirst);
    num("spotApart", r.spotApart);
    r.spotCells = std::max(1, static_cast<int>(def->integer("spotCells", r.spotCells)));
    r.mood = def->text("mood", r.mood);
    return r;
}

EggLaying::EggLaying(Things& things, Map& map, JobSystem& jobs, MoodSystem& mood, Rooms& rooms, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), map_(map), jobs_(jobs), mood_(mood), rooms_(rooms), time_(time), seed_(seed), rules_(EggLayingRules::read(defs)) {
    for (const DefId id : defs.idsOfKind("Genes")) {
        const Def& gene = defs.get(id);
        if (!gene.has("eggs.thing")) {
            continue;
        }
        EggSpec spec;
        spec.thing = defs.idOf("Things", gene.text("eggs.thing"));
        spec.intervalSeconds = std::max<int64_t>(kSecondsPerHour, static_cast<int64_t>(gene.number("eggs.everyDays", 5.0) * static_cast<double>(kSecondsPerDay)));
        spec.count = std::max(1, static_cast<int>(gene.integer("eggs.count", 1)));
        if (spec.thing.valid()) {
            byGene_.emplace(gene.defName(), spec);
        }
    }
}

const EggSpec* EggLaying::specOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (byGene_.empty() || !reg.valid(pawn)) {
        return nullptr;
    }
    const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
    const Colonist* who = reg.try_get<Colonist>(pawn);
    // A town's own people are looked after by the town's numbers (Towns.h).
    if (genes == nullptr || who == nullptr || !who->female || who->age < kAdultAge || reg.all_of<TownWorker>(pawn)) {
        return nullptr;
    }
    for (const std::string& gene : genes->genes) {
        if (const auto it = byGene_.find(gene); it != byGene_.end()) {
            return &it->second;
        }
    }
    return nullptr;
}

EggClock& EggLaying::clockOf(Entity pawn, const EggSpec& spec) {
    entt::registry& reg = things_.registry();
    if (EggClock* clock = reg.try_get<EggClock>(pawn)) {
        return *clock;
    }
    // Somewhere in the first four fifths of the time between two, so a flock doesn't lay on one day.
    const uint64_t h = splitMix64(seed_ ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL));
    EggClock fresh;
    fresh.laidAt = time_.seconds - static_cast<int64_t>(h % static_cast<uint64_t>(std::max<int64_t>(1, spec.intervalSeconds * 4 / 5)));
    return reg.emplace<EggClock>(pawn, fresh);
}

bool EggLaying::due(Entity pawn) const {
    const EggSpec* spec = specOf(pawn);
    const EggClock* clock = spec != nullptr ? things_.registry().try_get<EggClock>(pawn) : nullptr;
    return clock != nullptr && time_.seconds - clock->laidAt >= spec->intervalSeconds;
}

void EggLaying::woke(Entity pawn) {
    if (const EggSpec* spec = specOf(pawn)) {
        clockOf(pawn, *spec).wokeAt = time_.seconds;
    }
}

// Somewhere she can squat with an egg under her: free ground that nobody else is bound for.
bool EggLaying::free(Entity pawn, CellPos cell) const {
    const JobTarget here{kNoEntity, cell};
    return map_.inBounds(cell) && map_.walkable(cell) && map_.buildingAt(cell) == kNoEntity && map_.obstacleDm(cell) == 0 && !map_.isDoor(cell) &&
           things_.itemsAt(cell).empty() && map_.waterDepthAt(static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, cell.level) <= 0.0f &&
           !jobs_.reservedByOther(here, pawn) && !jobs_.avoiding(pawn, here);
}

// Beside her bed, where there is most room; without one a quiet spot near by, under a roof if there is one.
bool EggLaying::spot(Entity pawn, CellPos& cell, Entity& bed) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const CellPos from = cellOf(at);
    const auto room = [&](CellPos c) {
        int open = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                open += map_.inBounds(n) && map_.walkable(n) && map_.buildingAt(n) == kNoEntity ? 1 : 0;
            }
        }
        return static_cast<float>(open);
    };
    bool found = false;
    float best = 0.0f;
    const auto look = [&](CellPos c, float cost) {
        if ((!found || cost < best) && jobs_.canReach(from, c)) {
            found = true;
            best = cost;
            cell = c;
        }
    };
    bed = jobs_.bedOf(pawn);
    CellPos slot;
    if (bed != kNoEntity && jobs_.bedSlotCell(bed, pawn, slot) && reg.all_of<Footprint>(bed)) {
        const CellRect rect = reg.get<Footprint>(bed).rect();
        for (int out = 1; out <= 2 && !found; ++out) {
            for (int y = rect.minY - out; y < rect.minY + rect.sizeY + out; ++y) {
                for (int x = rect.minX - out; x < rect.minX + rect.sizeX + out; ++x) {
                    const CellPos c{x, y, rect.level};
                    if (!rect.contains(c) && free(pawn, c)) {
                        const float dx = static_cast<float>(x - slot.x);
                        const float dy = static_cast<float>(y - slot.y);
                        look(c, std::sqrt(dx * dx + dy * dy) - 0.4f * room(c));
                    }
                }
            }
        }
    }
    if (found) {
        return true;
    }
    bed = kNoEntity;
    std::vector<Position> others;
    const float wide = static_cast<float>(rules_.spotCells) + rules_.spotApart + 1.0f;
    for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        if (e != pawn && pos.level == at.level && std::fabs(pos.x - at.x) < wide && std::fabs(pos.y - at.y) < wide) {
            others.push_back(pos);
        }
    }
    for (int dy = -rules_.spotCells; dy <= rules_.spotCells; ++dy) {
        for (int dx = -rules_.spotCells; dx <= rules_.spotCells; ++dx) {
            const CellPos c{from.x + dx, from.y + dy, from.level};
            const float far = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            if (far > static_cast<float>(rules_.spotCells) || !free(pawn, c)) {
                continue;
            }
            const bool watched = std::any_of(others.begin(), others.end(), [&](const Position& o) { return eggLayDistSq(o, c) < rules_.spotApart * rules_.spotApart; });
            look(c, far + (rooms_.indoors(c) ? 0.0f : 8.0f) + (watched ? 30.0f : 0.0f) - 0.2f * room(c));
        }
    }
    return found;
}

bool EggLaying::think(Entity pawn, Job& out, bool toBed) {
    entt::registry& reg = things_.registry();
    const EggSpec* spec = specOf(pawn);
    if (spec == nullptr) {
        return false;
    }
    EggClock& clock = clockOf(pawn, *spec);
    if (clock.egg != kNoEntity) {
        // Hers to put away, once; if there is no room, or something comes between, it lies there for whoever hauls next.
        const Entity egg = std::exchange(clock.egg, kNoEntity);
        if (reg.valid(egg) && reg.all_of<Thing, StackCount, Position>(egg) && things_.spawned(egg) && !reg.all_of<Prisoner>(pawn) &&
            !jobs_.reservedByOther(JobTarget{egg, CellPos{}}, pawn) && jobs_.canReach(cellOf(reg.get<Position>(pawn)), cellOf(reg.get<Position>(egg))) &&
            makeHaulJob(jobs_, pawn, egg, out)) {
            return true;
        }
    }
    const int64_t now = time_.seconds;
    const int64_t over = now - clock.laidAt - spec->intervalSeconds;
    if (over < 0 || now < clock.tryAt) {
        return false;
    }
    const bool justUp = clock.wokeAt >= 0 && static_cast<float>(now - clock.wokeAt) <= rules_.afterWakingHours * static_cast<float>(kSecondsPerHour);
    const bool late = static_cast<float>(over) > rules_.lateDays * static_cast<float>(kSecondsPerDay);
    if (!toBed && !justUp && !late) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const Needs* needs = reg.try_get<Needs>(pawn);
    if ((needs != nullptr && needs->food < rules_.eatFirst) || jobs_.dangerAt(at.x, at.y)) {
        return false;
    }
    clock.tryAt = now + static_cast<int64_t>(rules_.retryHours * static_cast<float>(kSecondsPerHour));
    out = Job{};
    Entity bed = kNoEntity;
    if (!spot(pawn, out.cell, bed)) {
        return false;
    }
    out.type = JobType::LayEgg;
    out.site = bed;
    return true;
}

float EggLaying::startOf(EggPhase phase) const {
    float at = 0.0f;
    for (size_t i = 1; i < static_cast<size_t>(phase); ++i) {
        at += rules_.seconds[i];
    }
    return at * static_cast<float>(kStepsPerRealSecondAt1x);
}

EggPhase EggLaying::phase(const Job& job, float& share) const {
    share = 0.0f;
    if (job.type != JobType::LayEgg || job.step == 0) {
        return EggPhase::None;
    }
    float left = job.progress / static_cast<float>(kStepsPerRealSecondAt1x);
    for (size_t i = 1; i < kEggPhases; ++i) {
        if (left < rules_.seconds[i]) {
            share = left / rules_.seconds[i];
            return static_cast<EggPhase>(i);
        }
        left -= rules_.seconds[i];
    }
    share = 1.0f;
    return EggPhase::Dress;
}

bool EggLaying::work(Entity pawn, Job& job) {
    const EggSpec* spec = specOf(pawn);
    if (spec == nullptr) {
        return true;
    }
    job.progress += 1.0f;
    float share = 0.0f;
    const EggPhase now = phase(job, share);
    if (events_ != nullptr && now == EggPhase::Strain) {
        // Each push once, as it begins (EggPose.h moves her to the same beat).
        const float whole = rules_.seconds[static_cast<size_t>(EggPhase::Strain)] * static_cast<float>(kStepsPerRealSecondAt1x);
        const auto pushAt = [&](float progress) { return static_cast<int>(std::floor((progress - startOf(EggPhase::Strain)) * static_cast<float>(kEggPushes) / whole)); };
        if (const int push = pushAt(job.progress); push < kEggPushes && push != pushAt(job.progress - 1.0f)) {
            Event event;
            event.type = EventType::EggStrain;
            event.thing = pawn;
            event.cell = job.cell;
            event.amount = static_cast<float>(push + 1);
            events_->push_back(std::move(event));
        }
    }
    if (job.thing == kNoEntity && job.bill == 0 && now >= EggPhase::Drop) {
        // Out. From here on it is a thing like any other, whatever happens to her.
        job.bill = 1;
        const Entity egg = things_.spawn(spec->thing, job.cell, spec->count);
        EggClock& clock = clockOf(pawn, *spec);
        clock.laidAt = time_.seconds;
        clock.egg = egg;
        job.thing = egg;
        mood_.remember(pawn, rules_.mood, time_.seconds);
        if (egg != kNoEntity && events_ != nullptr) {
            Event event;
            event.type = EventType::EggLaid;
            event.thing = egg;
            event.target = pawn;
            event.def = spec->thing;
            event.cell = job.cell;
            event.amount = static_cast<float>(spec->count);
            events_->push_back(std::move(event));
        }
    }
    float whole = 0.0f;
    for (const float s : rules_.seconds) {
        whole += s;
    }
    return job.progress >= whole * static_cast<float>(kStepsPerRealSecondAt1x);
}

void EggLaying::hashThing(Entity thing, StateHasher& hasher) const {
    if (const EggClock* clock = things_.registry().try_get<EggClock>(thing)) {
        hasher.add(clock->laidAt);
        hasher.add(clock->wokeAt);
        hasher.add(clock->tryAt);
        hasher.add(static_cast<uint32_t>(entt::to_integral(clock->egg)));
    }
}

// ---- On the job system ----------------------------------------------------------------------------------------------

bool JobSystem::thinkEggs(Entity pawn, Job& out) { return eggs_ != nullptr && eggs_->think(pawn, out, false); }

bool JobSystem::goToBed(Entity pawn, Job& out) { return (eggs_ != nullptr && eggs_->think(pawn, out, true)) || makeSleepJob(pawn, out); }

JobSystem::StepResult JobSystem::eggWork(Entity pawn, Job& job) {
    const bool had = job.thing != kNoEntity;
    const bool over = eggs_ == nullptr || eggs_->work(pawn, job);
    if (!had && job.thing != kNoEntity) {
        reserve(pawn, job);  // the egg is hers to pick up
    }
    return over ? StepResult::Next : StepResult::Running;
}

}  // namespace colony
