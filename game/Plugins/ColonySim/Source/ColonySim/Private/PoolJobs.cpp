// Swimming for fun and carrying water to a pool, on the job system (docs/design/pools.md).
#include "ColonySim/Areas.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace colony {

namespace {

constexpr float kPoolJobScoopSeconds = 60.0f;  // game seconds to fill the buckets, and to empty them
constexpr int kPoolJobCarriers = 3;            // at most this many carry to one pool

float poolJobDistSq(const Position& a, CellPos b) {
    const float dx = a.x - (static_cast<float>(b.x) + 0.5f);
    const float dy = a.y - (static_cast<float>(b.y) + 0.5f);
    return dx * dx + dy * dy;
}

int poolJobCarriers(JobSystem& jobs, Entity anchor, Entity except) {
    int n = 0;
    for (const auto [other, worker] : jobs.things().registry().view<const Worker>().each()) {
        n += other != except && worker.job.type == JobType::FillPool && worker.job.site == anchor ? 1 : 0;
    }
    return n;
}

class PoolGiver final : public WorkGiver {
public:
    const char* task() const override { return "FillPools"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const PoolSystem* pools = jobs.pools();
        if (pools == nullptr || pools->all().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const Pool& pool : pools->all()) {
            if (at.level != 0 || pool.edge.empty() || !pools->wantsWater(pool) || poolJobCarriers(jobs, pool.anchor, pawn) >= kPoolJobCarriers) {
                continue;
            }
            out.push_back(WorkCandidate{JobTarget{pool.anchor, CellPos{}}, poolJobDistSq(at, pool.source), 0, 0, true, pool.source, true});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const PoolSystem* pools = jobs.pools();
        const Pool* pool = pools->poolOf(candidate.target.thing);
        if (pool == nullptr || !pools->wantsWater(*pool) || poolJobCarriers(jobs, pool->anchor, pawn) >= kPoolJobCarriers) {
            return false;
        }
        out = Job{};
        out.type = JobType::FillPool;
        out.site = pool->anchor;
        out.cell = pool->source;
        return true;
    }
};

}  // namespace

void addPoolWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) { givers.push_back(std::make_unique<PoolGiver>()); }

// ---- Carrying water -------------------------------------------------------------------------------------------------

bool JobSystem::failCheckFillPool(Entity pawn, Job& job, std::string& why) {
    const Pool* pool = pools_ != nullptr ? pools_->poolOf(job.site) : nullptr;
    if (pool == nullptr) {
        why = "the pool is gone";
        return false;
    }
    if (pool->emptying) {
        why = "the pool is being emptied";
        return false;
    }
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::poolBuckets(Job& job, bool pour) {
    if (time_.tick) {
        job.progress += 1.0f;
    }
    if (job.progress < kPoolJobScoopSeconds) {
        return StepResult::Running;
    }
    job.progress = 0.0f;
    if (pour) {
        if (const Pool* pool = pools_->poolOf(job.site)) {
            pools_->pourIn(*pool);
        }
    }
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::poolCarry(Entity pawn, Job& job, std::string& why) {
    if (job.walk == 0) {
        const Pool* pool = pools_->poolOf(job.site);
        const Position& at = things_.registry().get<Position>(pawn);
        bool found = false;
        float best = 0.0f;
        for (const CellPos c : pool->edge) {
            const float d = poolJobDistSq(at, c);
            if ((!found || d < best) && canReach(cellOf(at), c)) {
                found = true;
                best = d;
                job.cell = c;
            }
        }
        if (!found) {
            why = "there is no way to the pool's edge";
            return StepResult::Failed;
        }
    }
    return walkTo(pawn, job, job.cell, why);
}

// ---- Swimming for fun -----------------------------------------------------------------------------------------------

// The nearest pool with room and water, else the nearest bank of calm water. Warm enough, and not with an open wound.
bool JobSystem::swimSpot(Entity pawn, const RecreationActivity& activity, Job& out) {
    const entt::registry& reg = things_.registry();
    if (pools_ == nullptr || health_.needsTending(pawn) || health_.needsRest(pawn)) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const CellPos from = cellOf(at);
    if (from.level != 0) {
        return false;
    }
    const PoolRules& rules = pools_->rules();
    const float radiusSq = recreation_.spotRadius * recreation_.spotRadius;
    const auto warm = [&](CellPos c) { return temperature_ == nullptr || temperature_->temperatureAt(c) >= rules.leastAirC; };
    const auto free = [&](CellPos c) {
        return map_.walkable(c) && !reservedByOther(JobTarget{kNoEntity, c}, pawn) && !avoiding(pawn, JobTarget{kNoEntity, c}) &&
               (areas_ == nullptr || areas_->allowsWork(pawn, c)) && canReach(from, c);
    };
    bool found = false;
    float best = radiusSq;
    for (const Pool& pool : pools_->all()) {
        if (reg.all_of<Unowned>(pool.anchor) || avoiding(pawn, JobTarget{pool.anchor, CellPos{}}) || !pools_->swimmable(pool) ||
            !warm(pool.cells.front()) || recreationUsers(pool.anchor, pawn) >= std::min(activity.usersMax, pools_->places(pool))) {
            continue;
        }
        for (const CellPos c : pool.edge) {
            // Straight in from there, not round a corner; by the steps or the ladder if they aren't much further.
            float d = poolJobDistSq(at, c);
            if (d >= radiusSq) {
                continue;
            }
            const bool steps = std::any_of(pool.fits.begin(), pool.fits.end(), [&](const PoolFit& f) {
                return f.cell.x - f.intoX == c.x && f.cell.y - f.intoY == c.y;
            });
            d = steps ? d * 0.6f : d;
            if (d < best && free(c)) {
                found = true;
                best = d;
                out.thing = pool.anchor;
                out.cell = c;
            }
        }
    }
    if (found) {
        return true;
    }
    const int hour = time_.hourOfDay();
    if (hour < recreation_.dayFromHour || hour >= recreation_.dayToHour || !warm(from)) {
        return false;  // wild water only by day
    }
    const int reach = static_cast<int>(recreation_.spotRadius);
    for (int ring = 0; ring <= reach; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            const int stride = std::abs(dy) == ring || ring == 0 ? 1 : 2 * ring;
            for (int dx = -ring; dx <= ring; dx += stride) {
                const CellPos c{from.x + dx, from.y + dy, 0};
                int wx = 0;
                int wy = 0;
                if (map_.inBounds(c) && pools_->shoreWay(c, wx, wy) && isOutdoorsCell(c) && free(c)) {
                    out.thing = kNoEntity;
                    out.cell = c;
                    return true;
                }
            }
        }
    }
    return false;
}

// One step of a swim. Running until it is out of the water again.
JobSystem::StepResult JobSystem::playSwim(Entity pawn, Job& job, bool done, std::string& why) {
    entt::registry& reg = things_.registry();
    const Pool* pool = job.thing != kNoEntity && pools_ != nullptr ? pools_->poolOf(job.thing) : nullptr;
    if (pools_ == nullptr || (job.thing != kNoEntity && pool == nullptr)) {
        why = "the pool is gone";
        return StepResult::Failed;
    }
    if (!reg.all_of<Swim>(pawn)) {
        if (done || !pools_->begin(pawn, pool, time_.steps)) {
            why = "there is no water to swim in";
            return done ? StepResult::Next : StepResult::Failed;
        }
        return StepResult::Running;
    }
    if (pools_->swim(pawn, pool, time_.steps, done || (pool != nullptr && !pools_->swimmable(*pool)))) {
        return StepResult::Running;
    }
    if (reg.get<Swim>(pawn).swum >= pools_->rules().leastSwimSteps && swam_) {
        swam_(pawn);
    }
    reg.remove<Swim>(pawn);
    return StepResult::Next;
}

}  // namespace colony
