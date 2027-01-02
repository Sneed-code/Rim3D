// Taking drugs on the job system (Stage 2, docs/design/drugs.md): choosing a dose as the pawn's drug policy
// says, and the player's order. The dose itself is JobSystem::eat, which hands a drug to the DrugSystem.
#include "ColonySim/Jobs.h"

#include "ColonySim/Areas.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float drugJobsDistSq(const Position& a, CellPos b) {
    const float dx = a.x - (static_cast<float>(b.x) + 0.5f);
    const float dy = a.y - (static_cast<float>(b.y) + 0.5f);
    return dx * dx + dy * dy;
}

const std::string kDrugJobsNone;

bool drugJobsLeisure(const std::string& use) { return use == "Smoke" || use == "Drink" || use == "Sip"; }

// 0 to 1, the same for this pawn and cell for an hour: nobody's place is always the best one.
float drugJobsWhim(Entity pawn, CellPos c, int64_t hour) {
    uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(pawn)) * 0x9E3779B97F4A7C15ULL;
    h ^= static_cast<uint64_t>(static_cast<uint32_t>(c.x)) * 0xBF58476D1CE4E5B9ULL + static_cast<uint64_t>(static_cast<uint32_t>(c.y)) * 0x94D049BB133111EBULL;
    h ^= static_cast<uint64_t>(hour) * 0xD6E8FEB86659FD93ULL;
    h ^= h >> 31;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 29;
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

// Having a smoke or a drink, or sitting about with others: good company.
bool drugJobsAtEase(const Job& job, const std::vector<std::string>& uses, const entt::registry& reg) {
    if (job.type == JobType::Ingest) {
        const Thing* thing = reg.valid(job.thing) ? reg.try_get<Thing>(job.thing) : nullptr;
        return thing != nullptr && drugJobsLeisure(uses[thing->def.value]);
    }
    return job.type == JobType::Recreate && job.chair != kNoEntity;
}

}  // namespace

void JobSystem::loadLeisure() {
    drugUse_.assign(defs_.size(), std::string());
    leanM_.assign(defs_.size(), 0.0f);
    for (const DefId id : defs_.idsOfKind("Things")) {
        drugUse_[id.value] = defs_.get(id).text("drug.use");
        leanM_[id.value] = static_cast<float>(defs_.get(id).number("building.leanM", 0.0));
    }
    const Def* def = defs_.find("Rules", "DrugRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [def](const char* key, float other) { return static_cast<float>(def->number((std::string("leisure.") + key).c_str(), static_cast<double>(other))); };
    leisure_.spotRadius = static_cast<int>(num("spotRadius", static_cast<float>(leisure_.spotRadius)));
    leisure_.farAway = num("farAway", leisure_.farAway);
    leisure_.company = num("company", leisure_.company);
    leisure_.companyM = num("companyM", leisure_.companyM);
    leisure_.chair = num("chair", leisure_.chair);
    leisure_.drinkChair = num("drinkChair", leisure_.drinkChair);
    leisure_.wall = num("wall", leisure_.wall);
    leisure_.rail = num("rail", leisure_.rail);
    leisure_.openAir = num("openAir", leisure_.openAir);
    leisure_.rain = num("rain", leisure_.rain);
    leisure_.coldC = num("coldC", leisure_.coldC);
    leisure_.cold = num("cold", leisure_.cold);
    leisure_.whereOthersSleep = num("whereOthersSleep", leisure_.whereOthersSleep);
    leisure_.whim = num("whim", leisure_.whim);
}

const std::string& JobSystem::drugUse(const Job& job) const {
    if (job.type != JobType::Ingest) {
        return kDrugJobsNone;
    }
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(job.thing) ? reg.try_get<Thing>(job.thing) : nullptr;
    return thing != nullptr ? drugUse_[thing->def.value] : kDrugJobsNone;
}

Dir8Step JobSystem::wallBehind(CellPos cell) const {
    for (const Dir8 dir : {Dir8::N, Dir8::E, Dir8::S, Dir8::W}) {
        const Dir8Step st = dir8Step(dir);
        const CellPos wall{cell.x + st.dx, cell.y + st.dy, cell.level};
        const CellPos front{cell.x - st.dx, cell.y - st.dy, cell.level};
        const Entity building = map_.inBounds(wall) && !map_.walkable(wall) ? map_.buildingAt(wall) : kNoEntity;
        // Something that holds a roof up is a wall over its whole height; and there must be room for the feet before it.
        if (building != kNoEntity && defs_.get(things_.registry().get<Thing>(building).def).flag("building.holdsRoof") && map_.inBounds(front) &&
            map_.walkable(front)) {
            return st;
        }
    }
    return Dir8Step{0, 0};
}

Dir8Step JobSystem::railBefore(CellPos cell, float& height) const {
    height = 0.0f;
    for (const Dir8 dir : {Dir8::N, Dir8::E, Dir8::S, Dir8::W}) {
        const Dir8Step st = dir8Step(dir);
        const CellPos rail{cell.x + st.dx, cell.y + st.dy, cell.level};
        const Entity building = map_.inBounds(rail) ? map_.buildingAt(rail) : kNoEntity;
        if (building == kNoEntity || !things_.spawned(building) || things_.registry().all_of<Toppled>(building)) {
            continue;
        }
        if (const float high = leanM_[things_.registry().get<Thing>(building).def.value]; high > 0.0f) {
            // Along it, not at its end: it goes on to one side at least.
            const auto goesOn = [&](int side) {
                const CellPos next{rail.x + st.dy * side, rail.y + st.dx * side, rail.level};
                const Entity more = map_.inBounds(next) ? map_.buildingAt(next) : kNoEntity;
                return more != kNoEntity && leanM_[things_.registry().get<Thing>(more).def.value] > 0.0f;
            };
            if (goesOn(1) || goesOn(-1)) {
                height = high;
                return st;
            }
        }
    }
    return Dir8Step{0, 0};
}

int64_t JobSystem::takingFor(Entity pawn) const {
    const Worker* w = things_.registry().try_get<Worker>(pawn);
    const Thing* thing = w != nullptr && w->job.until > 0 && things_.registry().valid(w->job.thing) ? things_.registry().try_get<Thing>(w->job.thing) : nullptr;
    if (thing == nullptr || w->job.type != JobType::Ingest) {
        return 0;
    }
    const int64_t whole = std::max<int64_t>(1, static_cast<int64_t>(std::lround(ingestSeconds_[thing->def.value])));
    return std::clamp<int64_t>(now() - (w->job.until - whole), 0, whole);
}

Entity JobSystem::smokesWith(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const auto seatOf = [&](Entity who) { return reg.get<Worker>(who).job.chair; };
    const auto smokes = [&](Entity who) { return reg.all_of<Worker>(who) && atItsPlace(who) && drugUse(reg.get<Worker>(who).job) == "Smoke"; };
    // The nearest one to `who` but for `not`, the lower id on a tie.
    const auto nearest = [&](Entity who) {
        const Position& at = reg.get<Position>(who);
        Entity best = kNoEntity;
        float bestSq = 1.6f * 1.6f;
        for (const Entity other : order_) {
            if (other == who || !reg.valid(other) || !reg.all_of<Worker, Position>(other)) {
                continue;
            }
            const Position& theirs = reg.get<Position>(other);
            const float d = (theirs.x - at.x) * (theirs.x - at.x) + (theirs.y - at.y) * (theirs.y - at.y);
            if (theirs.level == at.level && d < bestSq - 0.001f && seatOf(other) == seatOf(who) && smokes(other)) {
                best = other;
                bestSq = d;
            }
        }
        return best;
    };
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position>(pawn) || !smokes(pawn)) {
        return kNoEntity;
    }
    const Entity mate = nearest(pawn);
    return mate != kNoEntity && nearest(mate) == pawn ? mate : kNoEntity;
}

bool JobSystem::leisureSpot(Entity pawn, CellPos item, const std::string& use, Job& out) const {
    if (!drugJobsLeisure(use)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const bool smoke = use == "Smoke";
    std::vector<CellPos> mates;
    for (const Entity other : order_) {
        const Worker* w = other != pawn && reg.valid(other) ? reg.try_get<Worker>(other) : nullptr;
        if (w != nullptr && w->job.cell.level == item.level && drugJobsAtEase(w->job, drugUse_, reg)) {
            mates.push_back(w->job.cell);
        }
    }
    const bool wet = raining_ && raining_();
    const int64_t hour = now() / 3600;
    bool found = false;
    float best = 0.0f;
    for (int dy = -leisure_.spotRadius; dy <= leisure_.spotRadius; ++dy) {
        for (int dx = -leisure_.spotRadius; dx <= leisure_.spotRadius; ++dx) {
            const CellPos c{item.x + dx, item.y + dy, item.level};
            const float away = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            if (away > static_cast<float>(leisure_.spotRadius) || !map_.inBounds(c) || !map_.walkable(c) || map_.isDoor(c)) {
                continue;
            }
            float score = away * leisure_.farAway + drugJobsWhim(pawn, c, hour) * leisure_.whim;
            Entity chair = kNoEntity;
            if (const Entity building = map_.buildingAt(c); building != kNoEntity) {
                const Thing& thing = reg.get<Thing>(building);
                if (isChair_[thing.def.value] == 0 || !things_.spawned(building) || reg.any_of<Toppled, Unowned>(building)) {
                    continue;
                }
                chair = building;
                score -= smoke ? leisure_.chair : leisure_.drinkChair;
            } else if (float high = 0.0f; smoke && (railBefore(c, high).dx != 0 || railBefore(c, high).dy != 0)) {
                score -= leisure_.rail;
            } else if (const Dir8Step back = smoke ? wallBehind(c) : Dir8Step{0, 0}; back.dx != 0 || back.dy != 0) {
                score -= leisure_.wall;
            }
            for (const CellPos m : mates) {
                const float mx = static_cast<float>(m.x - c.x);
                const float my = static_cast<float>(m.y - c.y);
                if (mx * mx + my * my <= leisure_.companyM * leisure_.companyM && (mx != 0.0f || my != 0.0f)) {
                    score -= leisure_.company;
                    break;
                }
            }
            if (isOutdoorsCell(c)) {
                score -= smoke ? leisure_.openAir : 0.0f;
                score += wet ? leisure_.rain : 0.0f;
                score += temperature_ != nullptr && temperature_->temperatureAt(c) < leisure_.coldC ? leisure_.cold : 0.0f;
            } else if (const Room* room = rooms_ != nullptr ? rooms_->roomOf(c) : nullptr; room != nullptr && (room->beds > 0 || room->stoves > 0)) {
                score += leisure_.whereOthersSleep;  // nor in the kitchen
            }
            if ((found && score >= best) || reservedByOther(JobTarget{kNoEntity, c}, pawn) || avoiding(pawn, JobTarget{kNoEntity, c}) ||
                (areas_ != nullptr && !areas_->allowsWork(pawn, c)) || (gale_ && gale_(c)) || (unsafe_ && unsafe_(c)) || !canReach(item, c)) {
                continue;
            }
            found = true;
            best = score;
            out.cell = c;
            out.chair = chair;
        }
    }
    return found;
}

// A smoke or a drink finished with others who have one too: both remember it.
void JobSystem::sharedLeisure(Entity pawn, const std::string& use) {
    if (!shared_ || !drugJobsLeisure(use)) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(pawn);
    std::vector<Entity> with;
    for (const Entity other : order_) {
        const Worker* w = other != pawn && reg.valid(other) && reg.all_of<Position>(other) ? reg.try_get<Worker>(other) : nullptr;
        const Position* theirs = w != nullptr ? &reg.get<Position>(other) : nullptr;
        if (theirs != nullptr && theirs->level == at.level && atItsPlace(other) && drugJobsAtEase(w->job, drugUse_, reg) &&
            (theirs->x - at.x) * (theirs->x - at.x) + (theirs->y - at.y) * (theirs->y - at.y) <= leisure_.companyM * leisure_.companyM) {
            with.push_back(other);
        }
    }
    for (const Entity other : with) {
        shared_(pawn, other, use);
    }
}

// The best drug the pawn wants (an addiction before a schedule before recreation), the nearest item of the first
// kind that has one it can reach. Nothing found: the pawn is left alone for a while.
bool JobSystem::thinkDrugs(Entity pawn, Job& out) {
    if (drugs_ == nullptr) {
        return false;
    }
    const std::vector<DrugWant> wants = drugs_->wants(pawn, now(), scheduleNow(pawn));
    if (wants.empty()) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const CellPos pawnCell = cellOf(at);
    for (const DrugWant& want : wants) {
        Entity best = kNoEntity;
        float bestDist = 0.0f;
        for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
            (void)stack;
            if (thing.def != want.drug) {
                continue;
            }
            const float dist = drugJobsDistSq(at, cellOf(pos));
            if (best != kNoEntity && (dist > bestDist || (dist == bestDist && item >= best))) {
                continue;
            }
            const JobTarget target{item, CellPos{}};
            if (reservedByOther(target, pawn) || avoiding(pawn, target) || !canReach(pawnCell, cellOf(pos))) {
                continue;
            }
            best = item;
            bestDist = dist;
        }
        if (best == kNoEntity) {
            continue;
        }
        out = Job{};
        out.type = JobType::Ingest;
        out.thing = best;
        out.count = 1;
        out.cell = cellOf(reg.get<Position>(best));  // taken where it lies, but for what is enjoyed at leisure
        if (want.priority < 3) {  // an addict in need, or on a binge, can't wait
            leisureSpot(pawn, out.cell, drugUse_[want.drug.value], out);
        }
        return true;
    }
    drugs_->searchFailed(pawn, now());
    return false;
}

bool JobSystem::orderTakeDrug(Entity pawn, Entity thing, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who works";
        return false;
    }
    if (!takesOrders(pawn, error)) {
        return false;
    }
    if (drugs_ == nullptr || !drugs_->eligible(pawn)) {
        error = "that pawn can't take drugs";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't act now (downed or dead)";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        error = "the pawn is under your control";
        return false;
    }
    if (!things_.spawned(thing) || !reg.all_of<Thing, StackCount>(thing) || !drugs_->isDrug(reg.get<Thing>(thing).def)) {
        error = "that isn't a drug on the map";
        return false;
    }
    if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
        error = "another pawn is already using it";
        return false;
    }
    if (!canReach(cellOf(reg.get<Position>(pawn)), cellOf(reg.get<Position>(thing)))) {
        error = "the pawn can't reach it";
        return false;
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to take a drug");
    }
    Job job;
    job.type = JobType::Ingest;
    job.thing = thing;
    job.count = 1;
    job.cell = cellOf(reg.get<Position>(thing));
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

}  // namespace colony
