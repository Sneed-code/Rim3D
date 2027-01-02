// Who is held and by what (docs/design/captives.md). Drawing and pace only: who is a prisoner, for sale or taken is decided elsewhere.
#include "ColonySim/Captives.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kHeldBodyM = 1.80f;       // the body the chains' lengths are for
constexpr float kHeldStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr const char* kHeldRope = "StoryBound";  // the story's own "tied up"

int64_t heldSteps(float realSeconds) { return std::max<int64_t>(1, std::lround(realSeconds * kHeldStepsPerSecond)); }

bool heldBefore(const HeldPawn& a, Entity b) { return a.pawn < b; }

}  // namespace

const char* heldAsName(HeldAs as) {
    switch (as) {
        case HeldAs::No: return "No";
        case HeldAs::Prisoner: return "Prisoner";
        case HeldAs::ForSale: return "ForSale";
        case HeldAs::Taken: return "Taken";
        case HeldAs::Carried: return "Carried";
    }
    return "No";
}

CaptiveRules CaptiveRules::read(const DefDatabase& defs) {
    CaptiveRules r;
    const Def* def = defs.find("Rules", "CaptiveRules");
    if (def == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [def](const char* key, float& out, float least) { out = std::max(least, static_cast<float>(def->number(key, static_cast<double>(out)))); };
    num("gapM", r.gapM, 0.8f);
    num("joinM", r.joinM, r.gapM);
    num("catchUp", r.catchUp, 1.0f);
    num("stumbleEvery", r.stumbleEvery, 0.0f);
    num("stumbleSeconds", r.stumbleSeconds, 0.5f);
    num("poseSeconds", r.poseSeconds, 5.0f);
    num("sitShare", r.sitShare, 0.0f);
    num("hogtiedShare", r.hogtiedShare, 0.0f);
    num("pullEvery", r.pullEvery, 5.0f);
    num("freedSeconds", r.freedSeconds, 0.0f);
    r.shackleHours = std::max(1, static_cast<int>(def->integer("shackleHours", r.shackleHours)));
    r.restHours = std::max(0, static_cast<int>(def->integer("restHours", r.restHours)));
    return r;
}

CaptiveSystem::CaptiveSystem(Things& things, Map& map, HealthSystem& health, const DefDatabase& defs)
    : things_(things), map_(map), health_(health), defs_(defs), rules_(CaptiveRules::read(defs)) {}

const HeldPawn* CaptiveSystem::held(Entity pawn) const {
    const auto at = std::lower_bound(held_.begin(), held_.end(), pawn, heldBefore);
    return at != held_.end() && at->pawn == pawn ? &*at : nullptr;
}

HeldPawn* CaptiveSystem::of(Entity pawn) { return const_cast<HeldPawn*>(held(pawn)); }

uint32_t CaptiveSystem::draw(Entity pawn, int64_t round, uint32_t salt) const {
    return static_cast<uint32_t>(splitMix64(splitMix64(static_cast<uint64_t>(entt::to_integral(pawn)) ^ (static_cast<uint64_t>(salt) << 40)) + static_cast<uint64_t>(round)) >> 32);
}

float CaptiveSystem::paceOf(Entity pawn) const {
    const float tall = height_ ? height_(pawn) : kHeldBodyM;
    return static_cast<float>(bound::chainWalkSpeed(static_cast<double>(std::clamp(tall, 0.6f, 6.0f) / kHeldBodyM)));
}

void CaptiveSystem::look(int64_t steps) {
    if (!rules_.present) {
        return;
    }
    steps_ = steps;
    find();
    lines(false);
}

void CaptiveSystem::step(int64_t steps) {
    if (!rules_.present) {
        return;
    }
    steps_ = steps;
    find();
    lines(true);
    mark();
}

// Everybody who is held now, from what they are.
void CaptiveSystem::find() {
    held_.clear();
    const entt::registry& reg = things_.registry();
    const auto add = [this](Entity pawn, HeldAs as, const bound::Holds& holds) -> HeldPawn& {
        HeldPawn h;
        h.pawn = pawn;
        h.as = as;
        h.holds = holds;
        h.pace = paceOf(pawn);
        held_.push_back(h);
        return held_.back();
    };
    bound::Holds cuffed;  // hands before the belly: they can still eat, and lie in a bed
    cuffed.wrists = bound::Wrists::Front;
    cuffed.ankles = true;
    bound::Holds tied;
    tied.wrists = bound::Wrists::Behind;
    tied.ankles = true;
    tied.rope = true;
    for (const auto [pawn, prisoner, at] : reg.view<const Prisoner, const Position>().each()) {
        HeldPawn& h = add(pawn, HeldAs::Prisoner, cuffed);
        const Worker* worker = reg.try_get<Worker>(pawn);
        if (worker != nullptr && worker->job.type == JobType::Shackled && worker->job.step >= 1 && things_.spawned(worker->job.thing)) {
            h.holds.wrists = bound::Wrists::Spread;
            h.shackles = worker->job.thing;
        }
    }
    for (const auto [pawn, visitor, at] : reg.view<const Visitor, const Position>(entt::exclude<Prisoner>).each()) {
        if (visitor.role == VisitorRole::Slave) {
            bound::Holds irons = cuffed;
            irons.collar = true;
            const Visit* visit = trade_ != nullptr ? trade_->find(visitor.visit) : nullptr;
            if (visit != nullptr && visit->kind == VisitKind::Settlement && draw(pawn, 0, 1) % 2 == 0) {
                irons.wrists = bound::Wrists::Behind;  // at a stall, where they walk nowhere
            }
            add(pawn, HeldAs::ForSale, irons);
        } else if (reg.all_of<QuestGuest>(pawn) && visitor.visit == 0) {
            bound::Holds taken = tied;  // in an enemy's base (Sites.h); their Visitor goes the moment somebody comes for them
            taken.hogtied = static_cast<float>(draw(pawn, 0, 2) % 1000u) < rules_.hogtiedShare * 1000.0f;
            add(pawn, HeldAs::Taken, taken);
        }
    }
    bound::Holds slung = tied;  // over a shoulder: the arms hang down the carrier's back, the wrists together
    slung.wrists = bound::Wrists::Front;
    for (const auto [pawn, taken] : reg.view<const Kidnapped>(entt::exclude<Prisoner>).each()) {
        add(pawn, HeldAs::Carried, slung);
    }
    for (const auto [warden, worker] : reg.view<const Worker>().each()) {
        const Job& job = worker.job;
        if (job.type == JobType::CapturePrisoner && job.step >= 1 && reg.valid(job.thing) && !reg.any_of<Prisoner, Kidnapped>(job.thing)) {
            add(job.thing, HeldAs::Carried, slung);
        }
    }
    if (const DefId rope = defs_.idOf("Hediffs", kHeldRope); rope.valid()) {
        for (const auto [pawn, guest] : reg.view<const QuestGuest>(entt::exclude<Prisoner, Visitor, Kidnapped>).each()) {
            if (health_.environmentSeverity(pawn, rope) > 0.0f) {
                add(pawn, HeldAs::Carried, slung);
            }
        }
    }
    // Adults only, whoever holds them and however. No pawn is younger (Colonist.h); this is the second lock on the same door.
    std::erase_if(held_, [&reg](const HeldPawn& h) {
        const Colonist* who = reg.try_get<Colonist>(h.pawn);
        return who != nullptr && who->age < kAdultAge;
    });
    std::sort(held_.begin(), held_.end(), [](const HeldPawn& a, const HeldPawn& b) { return a.pawn < b.pawn; });
    held_.erase(std::unique(held_.begin(), held_.end(), [](const HeldPawn& a, const HeldPawn& b) { return a.pawn == b.pawn; }), held_.end());
}

void CaptiveSystem::lines(bool move) {
    slow_.clear();
    if (trade_ == nullptr) {
        return;
    }
    for (const Visit& visit : trade_->state().visits) {
        if (visit.kind != VisitKind::Settlement && visit.kind != VisitKind::Orbital && visit.phase != VisitPhase::Defending) {
            lead(visit, move);
        }
    }
}

// The people a caravan sells walk chained neck to neck. The first goes where the caravan goes, and each of the others is drawn along at
// the chain's length behind the one before, as a trailer is: over ground that one has just walked.
void CaptiveSystem::lead(const Visit& visit, bool move) {
    entt::registry& reg = things_.registry();
    std::vector<HeldPawn*> line;
    for (const Entity member : visit.members) {
        HeldPawn* h = of(member);
        if (h != nullptr && h->as == HeldAs::ForSale && reg.all_of<Mover>(member) && !health_.incapacitated(member)) {
            line.push_back(h);  // one who is down is left off the chain, and the next takes their place
        }
    }
    if (line.empty()) {
        return;
    }
    float pace = line.front()->pace;
    for (const HeldPawn* h : line) {
        pace = std::min(pace, h->pace);
    }
    // Somebody catches a foot now and then, while they are under way: everybody waits.
    const Mover& first = reg.get<Mover>(line.front()->pawn);
    bool halted = false;
    if (rules_.stumbleEvery > 0.0f && !first.arrived()) {
        const int64_t every = heldSteps(rules_.stumbleEvery);
        const int64_t t = steps_ + static_cast<int64_t>(splitMix64(visit.id) % static_cast<uint64_t>(every));
        if (t % every < heldSteps(rules_.stumbleSeconds)) {
            const size_t who = static_cast<size_t>(splitMix64(splitMix64(visit.id) + static_cast<uint64_t>(t / every)) % line.size());
            line[who]->stumble = static_cast<int>(t % every);
            halted = true;
        }
    }
    const float stepM = pace * rules_.catchUp / kHeldStepsPerSecond;
    for (size_t i = 0; i < line.size(); ++i) {
        line[i]->pace = pace;
        if (i == 0) {
            continue;
        }
        HeldPawn& h = *line[i];
        Position& at = reg.get<Position>(h.pawn);
        const Position& to = reg.get<Position>(line[i - 1]->pawn);
        const float dx = to.x - at.x;
        const float dy = to.y - at.y;
        const float far = std::hypot(dx, dy);
        if (at.level != to.level || far > rules_.joinM) {
            continue;  // walks by themselves until they are near enough again
        }
        h.ahead = line[i - 1]->pawn;
        h.led = true;
        Mover& mover = reg.get<Mover>(h.pawn);
        if (move) {
            mover.vx = 0.0f;
            mover.vy = 0.0f;
        }
        if (halted || far <= rules_.gapM || far < 0.01f) {
            continue;
        }
        const float go = std::min(stepM, far - rules_.gapM);
        const auto open = [&](float x, float y) {
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), at.level};
            return map_.inBounds(c) && map_.walkable(c);
        };
        float mx = dx / far * go;
        float my = dy / far * go;
        if (!open(at.x + mx, at.y + my)) {  // round a corner: along the wall
            if (open(at.x + mx, at.y)) {
                my = 0.0f;
                mx = std::copysign(go, mx);
            } else if (open(at.x, at.y + my)) {
                mx = 0.0f;
                my = std::copysign(go, my);
            } else {
                h.led = false;
                continue;
            }
            if (!open(at.x + mx, at.y + my)) {
                continue;
            }
        }
        if (!move) {
            continue;
        }
        at.x += mx;
        at.y += my;
        mover.vx = mx;
        mover.vy = my;
        mover.pace = pace / kHeldStepsPerSecond;
    }
    slow_.push_back(SlowVisit{visit.id, halted ? 0.0f : pace});
}

// Remembers who was held, so that somebody let go can rub their wrists.
void CaptiveSystem::mark() {
    entt::registry& reg = things_.registry();
    for (const HeldPawn& h : held_) {
        if (h.as != HeldAs::Carried) {
            reg.emplace_or_replace<HeldMark>(h.pawn);
        }
    }
    std::vector<Entity> gone;
    for (const auto [pawn, m] : reg.view<HeldMark>().each()) {
        if (m.held && held(pawn) == nullptr) {
            m.held = false;
            m.freedAt = steps_;
        } else if (!m.held && steps_ - m.freedAt > heldSteps(rules_.freedSeconds)) {
            gone.push_back(pawn);
        }
    }
    for (const Entity pawn : gone) {
        reg.remove<HeldMark>(pawn);
    }
}

int64_t CaptiveSystem::freedFor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HeldMark* m = reg.valid(pawn) ? reg.try_get<HeldMark>(pawn) : nullptr;
    return m != nullptr && !m->held ? steps_ - m->freedAt : -1;
}

float CaptiveSystem::paceLimit(Entity pawn) const {
    if (held_.empty()) {
        return -1.0f;
    }
    if (const HeldPawn* h = held(pawn)) {
        if (h->as == HeldAs::Carried) {
            return -1.0f;
        }
        if (h->led || h->shackles != kNoEntity || h->as == HeldAs::Taken) {
            return 0.0f;
        }
        if (h->as != HeldAs::ForSale) {
            return h->pace;
        }
    }
    if (const Visitor* v = slow_.empty() ? nullptr : things_.registry().try_get<Visitor>(pawn)) {
        for (const SlowVisit& s : slow_) {
            if (s.visit == v->visit) {
                return s.pace;  // who travels with a chained line goes at its pace
            }
        }
    }
    const HeldPawn* h = held(pawn);
    return h != nullptr ? h->pace : -1.0f;
}

HeldActing CaptiveSystem::acting(const HeldPawn& who, bool walking) const {
    HeldActing out;
    out.since = -1;
    if (who.as == HeldAs::Carried) {
        return out;
    }
    if (who.stumble >= 0) {
        out.when = "captive stumbling";
        out.since = who.stumble;
        return out;
    }
    const bool behind = who.holds.wrists == bound::Wrists::Behind;
    if (walking) {
        out.when = behind ? "captive walking, hands behind" : "captive walking";
        return out;
    }
    // Everybody at another moment of their own.
    const int64_t own = static_cast<int64_t>(draw(who.pawn, 0, 3) % 100000u);
    const int64_t pull = heldSteps(rules_.pullEvery);
    const bool pulls = (steps_ + own) % pull < pull / 5;
    if (who.shackles != kNoEntity) {
        out.when = pulls ? "captive pulling" : "captive hanging";
        return out;
    }
    if (who.holds.hogtied) {
        out.when = pulls ? "captive struggling" : "captive hogtied";
        return out;
    }
    const int64_t pose = heldSteps(rules_.poseSeconds);
    const float chance = static_cast<float>(draw(who.pawn, (steps_ + own) / pose, 4) % 1000u) * 0.001f;
    if (!behind) {
        out.when = chance < rules_.sitShare ? "captive sitting" : "captive standing";
    } else if (who.as == HeldAs::Taken) {
        out.when = chance < 0.5f ? "captive sitting, hands behind" : "captive kneeling";  // never on their feet: somebody saw to that
    } else {
        out.when = chance < rules_.sitShare * 0.5f ? "captive sitting, hands behind" : chance < rules_.sitShare ? "captive kneeling" : "captive standing, hands behind";
    }
    return out;
}

// ---- Shackles as furniture ------------------------------------------------------------------------

bool CaptiveSystem::isShackles(Entity building) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = reg.valid(building) ? reg.try_get<Thing>(building) : nullptr;
    return t != nullptr && t->category == ThingCategory::Building && !reg.all_of<ConstructionSite>(building) && defs_.get(t->def).flag("building.shackles");
}

bool CaptiveSystem::findShackles(Entity prisoner, Entity& building, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    const Position* at = reg.try_get<Position>(prisoner);
    if (rooms_ == nullptr || at == nullptr) {
        return false;
    }
    const CellPos here = cellOf(*at);
    const RoomId room = map_.inBounds(here) ? rooms_->roomAt(here) : kNoRoom;
    if (room == kNoRoom) {
        return false;
    }
    std::vector<Entity> taken;
    for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
        if (worker.job.type == JobType::Shackled && pawn != prisoner) {
            taken.push_back(worker.job.thing);
        }
    }
    float best = 0.0f;
    building = kNoEntity;
    for (const auto [e, t, f] : reg.view<const Thing, const Footprint>().each()) {
        if (t.category != ThingCategory::Building || !isShackles(e) || std::find(taken.begin(), taken.end(), e) != taken.end()) {
            continue;
        }
        const CellRect rect = f.rect();
        const CellPos c{rect.minX, rect.minY, rect.level};
        if (!map_.walkable(c) || rooms_->roomAt(c) != room) {
            continue;
        }
        const float far = std::hypot(static_cast<float>(c.x - here.x), static_cast<float>(c.y - here.y));
        if (building == kNoEntity || far < best || (far == best && e < building)) {
            best = far;
            building = e;
            cell = c;
        }
    }
    return building != kNoEntity;
}

CaptiveSystem::Place CaptiveSystem::hangAt(Entity building) const {
    Place p;
    const Footprint* f = things_.registry().try_get<Footprint>(building);
    if (f == nullptr) {
        return p;
    }
    const Def& def = defs_.get(things_.registry().get<Thing>(building).def);
    const float midX = static_cast<float>(f->sizeX) * 0.5f;
    const float y = static_cast<float>(f->sizeY) * 0.5f + static_cast<float>(def.number("building.hangM", 0.0));
    float ax = 0.0f;
    float ay = 0.0f;
    footprintPoint(f->rect(), f->sizeX, f->sizeY, f->rotation, midX, y, p.x, p.y);
    footprintPoint(f->rect(), f->sizeX, f->sizeY, f->rotation, midX, y + 1.0f, ax, ay);
    p.faceX = ax - p.x;
    p.faceY = ay - p.y;
    return p;
}

}  // namespace colony
