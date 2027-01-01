// The player's party on one map (docs/design/party.md): who follows, where everybody belongs round the player, who fights, who
// rides, who carries a downed friend. What they do there is a job (PartyJobs in FollowJobs.cpp); between maps SimParty.cpp.
#include "ColonySim/PlayerParty.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Melee.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Outland.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr size_t kPartyTrailMost = 400;   // cells of his way they remember
constexpr float kPartyTrailJump = 6.0f;   // metres in one step: he didn't walk that, the way starts afresh
constexpr int kPartyTrailLook = 3;        // metres from his way somebody may step onto it
constexpr int kPartySlotTries = 24;       // places further out somebody tries when theirs is a wall
constexpr float kPartyGolden = 2.39996323f;
constexpr int64_t kPartyMountUpSteps = 900;

float partyDist(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
float partyMid(int c) { return static_cast<float>(c) + 0.5f; }
CellPos partyCell(float x, float y, int level) {
    return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
}

bool partyPeaceful(const entt::registry& reg, Entity pawn) {
    const Colonist* c = reg.try_get<Colonist>(pawn);
    return reg.all_of<Slave>(pawn) ||
           (c != nullptr && std::find(c->disabledWorkTags.begin(), c->disabledWorkTags.end(), "Violent") != c->disabledWorkTags.end());
}

}  // namespace

PartyRules PartyRules::read(const DefDatabase& defs) {
    PartyRules r;
    const Def* d = defs.find("Rules", "PartyRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out, float least, float most) {
        out = std::clamp(static_cast<float>(d->number(key, static_cast<double>(out))), least, most);
    };
    r.thinkEvery = std::clamp(static_cast<int>(d->integer("thinkEvery", r.thinkEvery)), 1, 300);
    r.pillarEvery = std::clamp(static_cast<int>(d->integer("pillarEvery", r.pillarEvery)), 2, 100);
    num("spacing", r.spacing, 0.8f, 10.0f);
    num("behindM", r.behindM, 0.0f, 20.0f);
    num("settleM", r.settleM, 1.0f, 100.0f);
    num("settleSeconds", r.settleSeconds, 0.0f, 60.0f);
    num("workRadius", r.workRadius, 2.0f, 200.0f);
    num("markRadius", r.markRadius, 2.0f, 200.0f);
    num("digRadius", r.digRadius, 1.0f, 60.0f);
    num("veinRadius", r.veinRadius, 1.0f, 60.0f);
    num("treeRadius", r.treeRadius, 1.0f, 60.0f);
    num("copySeconds", r.copySeconds, 0.0f, 600.0f);
    num("runBehind", r.runBehind, 1.0f, 200.0f);
    num("sprintBehind", r.sprintBehind, 1.0f, 400.0f);
    num("sightM", r.sightM, 1.0f, 300.0f);
    num("waitSightM", r.waitSightM, 1.0f, 300.0f);
    num("attackSeconds", r.attackSeconds, 0.0f, 120.0f);
    num("attackM", r.attackM, 1.0f, 300.0f);
    num("calmSeconds", r.calmSeconds, 0.0f, 120.0f);
    num("fightLeash", r.fightLeash, 2.0f, 200.0f);
    num("waitLeash", r.waitLeash, 1.0f, 200.0f);
    num("behindFightM", r.behindFightM, 1.0f, 200.0f);
    num("mountM", r.mountM, 0.0f, 200.0f);
    num("carryM", r.carryM, 0.0f, 300.0f);
    num("trapM", r.trapM, 0.0f, 300.0f);
    return r;
}

PlayerParty::PlayerParty(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, FighterSystem& fighters, CombatSystem& combat,
                         RidingSystem& riding, AircraftSystem& aircraft, PawnCarrier& carrier, Rooms& rooms, const DefDatabase& defs,
                         const GameTime& time)
    : things_(things), map_(map), health_(health), jobs_(jobs), fighters_(fighters), combat_(combat), riding_(riding), aircraft_(aircraft),
      carrier_(carrier), rooms_(rooms), defs_(defs), time_(time), rules_(PartyRules::read(defs)) {}

int64_t PlayerParty::steps(float seconds) const { return std::llround(seconds * static_cast<float>(kStepsPerRealSecondAt1x)); }

// ---- Who is in it -----------------------------------------------------------------------------

bool PlayerParty::fits(Entity pawn, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Worker, Mover, Position, Posture>(pawn) || !reg.any_of<Colonist, ColonyMech>(pawn)) {
        why = "only your own people can join";
    } else if (fighters_.factionOf(pawn) != kPlayerFaction || reg.any_of<Visitor, Prisoner>(pawn)) {
        why = "they aren't one of yours";
    } else if (const Colonist* c = reg.try_get<Colonist>(pawn); c != nullptr && c->protagonist) {
        why = "that is you";
    } else if (const Health* h = reg.try_get<Health>(pawn); h != nullptr && h->dead) {
        why = "they are dead";
    } else {
        return true;
    }
    return false;
}

bool PlayerParty::join(Entity pawn, std::string& why) {
    if (!fits(pawn, why)) {
        return false;
    }
    PartyMember& m = things_.registry().get_or_emplace<PartyMember>(pawn);
    m.in = true;
    m.order = PartyOrder::With;
    m.to = CellPos{-1, -1, 0};
    return true;
}

void PlayerParty::letGo(Entity pawn, PartyMember& m) {
    entt::registry& reg = things_.registry();
    if (m.fight) {
        m.fight = false;
        if (const Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr && !f->drafted && !f->defending) {
            fighters_.standDown(pawn);
        }
    }
    if (m.mark.x >= 0) {
        if (const DesignationKind mark = jobs_.designations().at(m.mark);
            mark == DesignationKind::Mine || mark == DesignationKind::CutPlant || mark == DesignationKind::HarvestPlant) {
            jobs_.designations().set(m.mark, DesignationKind::None);
            marksChanged_ = true;
        }
        m.mark = CellPos{-1, -1, 0};
    }
    if (m.ride) {
        m.ride = false;  // RidingSystem sets down who has nothing more to do up there
    }
    if (const Worker* w = reg.try_get<Worker>(pawn); w != nullptr && w->job.type == JobType::FollowPlayer) {
        jobs_.interrupt(pawn, "left the party");
    }
    if (m.low && things_.spawned(pawn) && !health_.incapacitated(pawn)) {
        combat_.setStance(pawn, Stance::Standing);
    }
    if (!reg.all_of<PlayerControl>(pawn) && reg.all_of<HandCarry>(pawn)) {
        carrier_.drop(pawn);
    }
    m.with = m.low = m.behind = false;
    m.hurry = 0;
    m.carry = kNoEntity;
    m.to = CellPos{-1, -1, 0};
}

void PlayerParty::leave(Entity pawn) {
    entt::registry& reg = things_.registry();
    PartyMember* m = reg.valid(pawn) ? reg.try_get<PartyMember>(pawn) : nullptr;
    if (m == nullptr) {
        return;
    }
    letGo(pawn, *m);
    m->in = false;
    m->order = PartyOrder::With;
    if (m->groups == 0) {
        reg.remove<PartyMember>(pawn);
    }
}

void PlayerParty::setOrder(Entity pawn, PartyOrder order) {
    entt::registry& reg = things_.registry();
    PartyMember* m = reg.valid(pawn) ? reg.try_get<PartyMember>(pawn) : nullptr;
    if (m == nullptr || !m->in) {
        return;
    }
    if (order == PartyOrder::Wait && things_.spawned(pawn)) {
        m->post = cellOf(reg.get<Position>(pawn));
    }
    m->order = order;
    m->to = CellPos{-1, -1, 0};
}

void PlayerParty::setGroup(Entity pawn, int group, bool on) {
    entt::registry& reg = things_.registry();
    if (group < 1 || group > 9 || !reg.valid(pawn)) {
        return;
    }
    const auto bit = static_cast<uint16_t>(1u << (group - 1));
    if (on) {
        PartyMember& m = reg.get_or_emplace<PartyMember>(pawn);
        m.groups = static_cast<uint16_t>(m.groups | bit);
    } else if (PartyMember* m = reg.try_get<PartyMember>(pawn)) {
        m->groups = static_cast<uint16_t>(m->groups & ~bit);
        if (m->groups == 0 && !m->in) {
            reg.remove<PartyMember>(pawn);
        }
    }
}

// ---- Where the player is and what he is at -------------------------------------------------------

void PlayerParty::noteLeader(const std::vector<Event>& events, size_t from) {
    const entt::registry& reg = things_.registry();
    careful_ = false;
    traps_ = false;
    if (lead_.pawn == kNoEntity || !things_.spawned(lead_.pawn)) {
        return;
    }
    const Position& at = reg.get<Position>(lead_.pawn);
    const CellPos cell = cellOf(at);
    const bool flies = aircraft_.ridden(lead_.pawn) != nullptr && riding_.of(lead_.pawn) == nullptr;
    if (!flies && map_.inBounds(cell) && map_.walkable(cell) && (state_.trail.empty() || !(state_.trail.back() == cell))) {
        if (!state_.trail.empty() &&
            (state_.trail.back().level != cell.level ? false
                                                     : partyDist(partyMid(state_.trail.back().x), partyMid(state_.trail.back().y), at.x, at.y) > kPartyTrailJump)) {
            state_.trail.clear();
        }
        state_.trail.push_back(cell);
        if (state_.trail.size() > kPartyTrailMost) {
            state_.trail.erase(state_.trail.begin(), state_.trail.begin() + kPartyTrailMost / 4);
        }
    }
    if (!state_.camped || at.level != state_.campLevel || partyDist(at.x, at.y, state_.campX, state_.campY) > rules_.settleM) {
        state_.camped = true;
        state_.campX = at.x;
        state_.campY = at.y;
        state_.campLevel = at.level;
        state_.campAt = time_.steps;
    }
    for (size_t i = from; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.thing == lead_.pawn && (e.type == EventType::ShotFired || e.type == EventType::MeleeSwing || e.type == EventType::GrenadeThrown)) {
            state_.attackAt = time_.steps;
        }
    }
    // What his hands are at. A job of his own (U10) or one he was given: the same to those who copy it.
    if (const Worker* w = reg.try_get<Worker>(lead_.pawn)) {
        const Job& job = w->job;
        const auto note = [&](DefId def, DefId work) {
            state_.copy = job.type;
            state_.copyDef = def.valid() ? defs_.get(def).defName() : std::string();
            state_.copyWork = work.valid() ? defs_.get(work).defName() : std::string();
            state_.copyCell = job.cell;
            state_.copyAt = time_.steps;
        };
        switch (job.type) {
            case JobType::Mine:
                note(jobs_.mineables().defAt(job.cell), defs_.idOf("WorkTypes", "Mining"));
                break;
            case JobType::CutPlant:
            case JobType::HarvestPlant:
                note(jobs_.plants().defAt(job.cell), defs_.idOf("WorkTypes", "PlantCutting"));
                break;
            case JobType::BuildFrame:
            case JobType::DeliverResources:
                note(DefId{}, defs_.idOf("WorkTypes", "Construction"));
                break;
            case JobType::None:
            case JobType::Wait:
            case JobType::Ingest:
            case JobType::LayDown:
            case JobType::Recreate:
                break;
            default:
                if (job.workType.valid()) {
                    note(DefId{}, job.workType);
                }
                break;
        }
    }
    if (reg.all_of<Carrying>(lead_.pawn) && time_.steps - state_.copyAt > steps(1.0f)) {  // he carries something about
        state_.copy = JobType::HaulToCell;
        state_.copyDef.clear();
        state_.copyWork = "Hauling";
        state_.copyCell = cell;
        state_.copyAt = time_.steps;
    }
    // Somebody's traps about (an old place): they step where he stepped. So they do when he creeps.
    careful_ = reg.all_of<PlayerControl>(lead_.pawn) && reg.get<Posture>(lead_.pawn).stance == Stance::Crouching;
    for (const auto [trap, rig, t, pos] : reg.view<const Rigged, const Trap, const Position>().each()) {
        (void)trap;
        if (traps_) {
            break;
        }
        traps_ = !t.sprung && rig.side != kPlayerFaction && pos.level == at.level && partyDist(pos.x, pos.y, at.x, at.y) <= rules_.trapM;
    }
    careful_ = careful_ || traps_;
}

bool PlayerParty::busyHere() const {
    return lead_.pawn != kNoEntity && !careful_ && state_.camped && time_.steps - state_.campAt >= steps(rules_.settleSeconds) && riding_.of(lead_.pawn) == nullptr &&
           aircraft_.ridden(lead_.pawn) == nullptr && things_.registry().get<Posture>(lead_.pawn).stance != Stance::Crouching;
}

void PlayerParty::centre(float& x, float& y) const {
    x = state_.campX;
    y = state_.campY;
}

PartyCopy PlayerParty::copying() const {
    PartyCopy c;
    if (state_.copy == JobType::None || time_.steps - state_.copyAt > steps(rules_.copySeconds) ||
        partyDist(partyMid(state_.copyCell.x), partyMid(state_.copyCell.y), state_.campX, state_.campY) > rules_.workRadius) {
        return c;
    }
    c.type = state_.copy;
    c.cell = state_.copyCell;
    c.def = state_.copyDef.empty() ? DefId{} : defs_.idOf("Things", state_.copyDef);
    if (!c.def.valid() && !state_.copyDef.empty()) {
        for (const DefId id : jobs_.mineables().defs()) {
            c.def = defs_.get(id).defName() == state_.copyDef ? id : c.def;
        }
    }
    c.workType = state_.copyWork.empty() ? DefId{} : defs_.idOf("WorkTypes", state_.copyWork);
    return c;
}

// ---- What each of them does ----------------------------------------------------------------------

PartyDo PlayerParty::todo(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const PartyMember& m = reg.get<PartyMember>(pawn);
    if (m.order == PartyOrder::Wait) {
        return PartyDo::Stay;
    }
    if (const Rider* r = reg.try_get<Rider>(pawn); r != nullptr && (r->boarding > 0 || rideOnTrain(r->craft) || (r->craft != 0 && r->seat > 0))) {
        return PartyDo::Sit;
    }
    if (lead_.over || m.behind || m.ride || m.carry != kNoEntity || reg.all_of<HandCarry>(pawn) || reg.any_of<Rider, MountUp>(pawn)) {
        return PartyDo::Follow;
    }
    return busyHere() && !state_.fighting && !m.low ? PartyDo::Near : PartyDo::Follow;
}

bool PlayerParty::following(const PartyMember& m) const {
    if (m.order == PartyOrder::Wait) {
        return m.in && (!lead_.home || lead_.called);
    }
    // At home they live their own lives until he calls; where he goes from there, they go.
    return m.in && (lead_.over || (lead_.pawn != kNoEntity && (!lead_.home || lead_.called)));
}

bool PlayerParty::fightsFor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (health_.incapacitated(pawn) || fighters_.badlyHurt(pawn) || partyPeaceful(reg, pawn) || reg.any_of<HandCarry, HandCarried>(pawn)) {
        return false;
    }
    const FightResponse response = fighters_.responseOf(pawn);
    if (FighterSystem::fleeResponse(response)) {
        return false;
    }
    const Gear* gear = reg.try_get<Gear>(pawn);
    return reg.all_of<ColonyMech>(pawn) || response == FightResponse::Fists || (gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon));
}

void PlayerParty::step(const std::vector<Event>& events, size_t from) {
    noteLeader(events, from);
    if (time_.steps % rules_.thinkEvery == 0) {
        think();
    }
    if (traps_) {
        // In his footsteps, even where two of them meet: nobody steps aside onto a trap.
        for (const auto [e, m, mover] : things_.registry().view<const PartyMember, Mover>().each()) {
            (void)e;
            if (m.with && !m.fight && m.order == PartyOrder::With) {
                mover.ghostSteps = std::max<uint16_t>(mover.ghostSteps, 2);
            }
        }
    }
}

void PlayerParty::think() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> members;
    for (const auto [e, m] : reg.view<PartyMember>().each()) {
        if (m.in || m.with) {
            members.push_back(e);
        }
    }
    std::sort(members.begin(), members.end());
    std::vector<Entity> with;
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        const Fighter* f = reg.try_get<Fighter>(e);
        const MentalBreaker* breaker = reg.try_get<MentalBreaker>(e);
        if (things_.spawned(e) && reg.all_of<Outing>(e) && following(m) && !(f != nullptr && f->drafted)) {
            continue;  // on its way after him over the land past the edge (SimParty.cpp)
        }
        const bool can = things_.spawned(e) && !health_.incapacitated(e) && following(m) && fighters_.factionOf(e) == kPlayerFaction &&
                         !reg.any_of<PlayerControl, Prisoner, CaravanMember, PodPassenger>(e) && !(breaker != nullptr && breaker->active) &&
                         !(lead_.home && reg.get<Worker>(e).job.type == JobType::BedRest);  // ill in bed at home: stays there
        if (f != nullptr && f->drafted) {  // the player has them in hand himself
            m.fight = false;
        }
        if (!can || (f != nullptr && f->drafted)) {
            if (m.with) {
                letGo(e, m);
            }
            continue;
        }
        if (f != nullptr && f->defending) {  // called up by the alarm: with the player now
            Fighter& mine = reg.get<Fighter>(e);
            if (mine.mode == FightMode::Shelter) {
                mine.mode = FightMode::Fight;
                mine.hasGoal = false;
            }
            mine.defending = false;
            m.fight = true;
        }
        m.with = true;
        with.push_back(e);
    }
    if (careful_) {
        // One behind the other in the order they are in now: nobody has to squeeze past somebody, beside his footsteps.
        std::vector<std::pair<std::pair<int, float>, Entity>> line;
        line.reserve(with.size());
        for (const Entity e : with) {
            const Position& pos = reg.get<Position>(e);
            int on = -1;
            float nearest = 1.0e9f;
            for (size_t i = state_.trail.size(); i-- > 0;) {
                const CellPos c = state_.trail[i];
                const float d = partyDist(partyMid(c.x), partyMid(c.y), pos.x, pos.y);
                if (c.level == pos.level && d < nearest - 0.3f) {
                    on = static_cast<int>(i);
                    nearest = d;
                }
            }
            line.push_back({{-on, nearest}, e});
        }
        std::sort(line.begin(), line.end());
        for (size_t i = 0; i < with.size(); ++i) {
            with[i] = line[i].second;
        }
    }
    // A place each, the same one for as long as nobody joins or leaves.
    for (size_t i = 0; i < with.size(); ++i) {
        reg.get<PartyMember>(with[i]).slot = static_cast<uint16_t>(std::min<size_t>(i, 65535));
    }
    if (with.empty()) {
        state_.fighting = false;
        return;
    }
    dropMarks(with);
    fights(with);
    carries(with);
    seats(with);
    places(with);
}

// A rock or plant one of them marked for itself and didn't get to: as it was.
void PlayerParty::dropMarks(const std::vector<Entity>& members) {
    entt::registry& reg = things_.registry();
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        if (m.mark.x < 0) {
            continue;
        }
        const Job& job = reg.get<Worker>(e).job;
        if (job.cell == m.mark && (job.type == JobType::Mine || job.type == JobType::CutPlant || job.type == JobType::HarvestPlant)) {
            continue;
        }
        if (jobs_.designations().at(m.mark) != DesignationKind::None && jobs_.reservedBy(JobTarget{kNoEntity, m.mark}) == kNoEntity) {
            jobs_.designations().set(m.mark, DesignationKind::None);
            marksChanged_ = true;
        }
        m.mark = CellPos{-1, -1, 0};
    }
}

// ---- Places round the player -----------------------------------------------------------------------

bool PlayerParty::placeFor(Entity pawn, int slot, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    const Position& lead = reg.get<Position>(lead_.pawn);
    const CellPos from = cellOf(reg.get<Position>(pawn));
    Regions& regions = map_.regions();
    const auto stands = [&](CellPos c) {
        return map_.inBounds(c) && map_.walkable(c) && !map_.isDoor(c) && map_.obstacleDm(c) == 0 && regions.canReach(from, c);
    };
    const bool still = time_.steps - state_.campAt >= steps(1.0f);
    if (careful_) {
        // One behind the other on the way he came, and no step beside it.
        float left = 1.4f + static_cast<float>(slot) * 1.1f;
        for (size_t i = state_.trail.size(); i-- > 0;) {
            const CellPos c = state_.trail[i];
            const float ahead = i + 1 < state_.trail.size()
                                    ? partyDist(partyMid(c.x), partyMid(c.y), partyMid(state_.trail[i + 1].x), partyMid(state_.trail[i + 1].y))
                                    : partyDist(partyMid(c.x), partyMid(c.y), lead.x, lead.y);
            left -= ahead;
            if (left <= 0.0f && stands(c)) {
                out = c;
                return true;
            }
        }
        out = from;  // the way isn't that long: stands where it is
        return true;
    }
    float cx = still ? state_.campX : lead.x;
    float cy = still ? state_.campY : lead.y;
    if (!still) {
        // Behind him while he walks.
        float left = rules_.behindM + rules_.spacing * std::sqrt(static_cast<float>(order_.size()) * 0.5f);
        for (size_t i = state_.trail.size(); i-- > 1;) {
            const CellPos a = state_.trail[i];
            const CellPos b = state_.trail[i - 1];
            if (a.level != lead.level || b.level != lead.level) {
                break;
            }
            left -= partyDist(partyMid(a.x), partyMid(a.y), partyMid(b.x), partyMid(b.y));
            cx = partyMid(b.x);
            cy = partyMid(b.y);
            if (left <= 0.0f) {
                break;
            }
        }
    }
    const int all = std::max<int>(1, static_cast<int>(order_.size()));
    const Rider* rides = reg.try_get<Rider>(pawn);
    const float spacing = rules_.spacing * (rides == nullptr ? 1.0f : rides->craft != 0 ? 4.0f : 2.0f);  // a horse or a car needs its room
    for (int attempt = 0; attempt < kPartySlotTries; ++attempt) {
        const int i = slot + attempt * (attempt % 2 == 0 ? 1 : all / 2 + 1);
        const float r = spacing * std::sqrt(static_cast<float>(i) + 1.6f);
        const float a = static_cast<float>(i) * kPartyGolden;
        const CellPos c = partyCell(cx + r * std::cos(a), cy + r * std::sin(a), lead.level);
        if (stands(c) && partyDist(partyMid(c.x), partyMid(c.y), lead.x, lead.y) >= 1.0f &&
            straightWalkIsClear(map_, cx, cy, partyMid(c.x), partyMid(c.y), kPawnRadius, lead.level)) {
            out = c;
            return true;
        }
    }
    // No room in there for all: along the way he came.
    for (size_t i = state_.trail.size(), back = 2 + static_cast<size_t>(slot) % 60; i > back; --i) {
        if (stands(state_.trail[i - 1 - back])) {
            out = state_.trail[i - 1 - back];
            return true;
        }
    }
    const CellPos at = cellOf(lead);
    if (stands(at)) {
        out = at;
        return true;
    }
    for (size_t i = state_.trail.size(); i-- > 0;) {  // he is up on something, or flying: to the last place they can get to
        if (stands(state_.trail[i])) {
            out = state_.trail[i];
            return true;
        }
    }
    return false;
}

void PlayerParty::places(const std::vector<Entity>& members) {
    entt::registry& reg = things_.registry();
    order_ = members;
    const bool here = lead_.pawn != kNoEntity && things_.spawned(lead_.pawn);
    // Away from whoever they fight, for those who don't.
    float awayX = 0.0f;
    float awayY = 0.0f;
    if (here && state_.fighting) {
        const Position& at = reg.get<Position>(lead_.pawn);
        for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
            if (pos.level == at.level && partyDist(pos.x, pos.y, at.x, at.y) <= rules_.attackM && !health_.incapacitated(e) && fighters_.foes(lead_.pawn, e)) {
                awayX += at.x - pos.x;
                awayY += at.y - pos.y;
            }
        }
        const float len = std::hypot(awayX, awayY);
        awayX = len > 0.1f ? awayX / len : 0.0f;
        awayY = len > 0.1f ? awayY / len : 0.0f;
    }
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        const Position& pos = reg.get<Position>(e);
        const bool low = here && m.order == PartyOrder::With && !m.fight && !state_.fighting && reg.all_of<PlayerControl>(lead_.pawn) &&
                         reg.get<Posture>(lead_.pawn).stance == Stance::Crouching && !reg.all_of<Rider>(e);
        if (low != m.low) {
            m.low = low;
            combat_.setStance(e, low ? Stance::Crouching : Stance::Standing);
        }
        m.hurry = 0;
        if (m.order == PartyOrder::Wait) {
            m.to = m.post;
            continue;
        }
        if (const MountUp* up = reg.try_get<MountUp>(e); up != nullptr && (m.to.x >= 0 || !rideOnTrain(up->craft))) {
            if (up->mount != kNoEntity && reg.valid(up->mount) && reg.all_of<Position>(up->mount)) {
                m.to = cellOf(reg.get<Position>(up->mount));
            } else if (const Aircraft* a = aircraft_.find(up->craft)) {
                m.to = partyCell(a->x, a->y, 0);
            }
            m.hurry = rideOnTrain(up->craft) ? 2 : 1;  // (where the train's door is, boardTrain said)
            continue;
        }
        if (m.carry != kNoEntity) {
            m.to = cellOf(reg.get<Position>(m.carry));
            m.hurry = 2;
            continue;
        }
        if (!here) {  // after him over the line
            const float wide = static_cast<float>(map_.width());
            const float deep = static_cast<float>(map_.height());
            const float beside = (static_cast<float>(m.slot % 21) - 10.0f) * 1.2f;  // side by side, not all through one gap
            CellPos edge = partyCell(std::clamp(lead_.overX + (lead_.overX >= 0.0f && lead_.overX < wide ? beside : 0.0f), 1.0f, wide - 1.5f),
                                     std::clamp(lead_.overY + (lead_.overY >= 0.0f && lead_.overY < deep ? beside : 0.0f), 1.0f, deep - 1.5f), 0);
            const CellPos from = cellOf(pos);
            bool found = false;
            for (int ring = 0; ring <= 40 && !found; ++ring) {
                for (int dy = -ring; dy <= ring && !found; ++dy) {
                    for (int dx = -ring; dx <= ring && !found; dx += std::abs(dy) == ring ? 1 : std::max(1, 2 * ring)) {
                        const CellPos c{edge.x + dx, edge.y + dy, 0};
                        if (map_.inBounds(c) && map_.walkable(c) && map_.regions().canReach(from, c)) {
                            edge = c;
                            found = true;
                        }
                    }
                }
            }
            m.to = found ? edge : from;
            m.hurry = 2;
            continue;
        }
        CellPos want;
        if (m.behind && (awayX != 0.0f || awayY != 0.0f)) {
            const Position& at = reg.get<Position>(lead_.pawn);
            bool found = false;
            for (float back = rules_.behindFightM; back >= 4.0f && !found; back -= 3.0f) {
                const float side = (static_cast<float>(m.slot % 7) - 3.0f) * 1.3f;
                const CellPos c = partyCell(at.x + awayX * back - awayY * side, at.y + awayY * back + awayX * side, at.level);
                if (map_.inBounds(c) && map_.walkable(c) && map_.regions().canReach(cellOf(pos), c)) {
                    want = c;
                    found = true;
                }
            }
            if (found) {
                m.to = want;
                m.hurry = 2;
                continue;
            }
        }
        if (placeFor(e, m.slot, want)) {
            m.to = want;
        } else if (m.to.x < 0) {
            m.to = cellOf(pos);
        }
        if (!m.low) {
            const float far = partyDist(pos.x, pos.y, partyMid(m.to.x), partyMid(m.to.y));
            // He is on the move, or they string out behind him in his footsteps: sooner.
            const float soon = careful_ ? 0.35f : time_.steps - state_.campAt < steps(1.0f) ? 0.6f : 1.0f;
            m.hurry = far > rules_.sprintBehind * soon ? 2 : far > rules_.runBehind * soon ? 1 : 0;
        }
    }
    // Who has a place of their own in a fight is told where it is; the fighter AI does the rest (as Squads does).
    const float more = 0.7f * std::sqrt(static_cast<float>(members.size()));
    const bool attacking = here && time_.steps - state_.attackAt <= steps(rules_.attackSeconds);
    for (const Entity e : members) {
        const PartyMember& m = reg.get<PartyMember>(e);
        Fighter* f = m.fight ? reg.try_get<Fighter>(e) : nullptr;
        if (f == nullptr || f->mode == FightMode::Rescue || f->onJob || m.to.x < 0) {
            continue;
        }
        if (!f->moveOrdered || f->anchor.level != m.to.level ||
            partyDist(partyMid(f->anchor.x), partyMid(f->anchor.y), partyMid(m.to.x), partyMid(m.to.y)) >= 3.0f) {
            f->anchor = m.to;
        }
        f->moveOrdered = true;
        f->onGuard = true;  // it knows there is a fight on
        f->leash = m.order == PartyOrder::Wait ? rules_.waitLeash : rules_.fightLeash + more;
        f->advances = m.order == PartyOrder::With && attacking;
    }
}

// ---- Fights ------------------------------------------------------------------------------------------

void PlayerParty::fights(const std::vector<Entity>& members) {
    entt::registry& reg = things_.registry();
    const bool here = lead_.pawn != kNoEntity && things_.spawned(lead_.pawn);
    const bool attacking = here && time_.steps - state_.attackAt <= steps(rules_.attackSeconds);
    struct Foe {
        float x, y;
        int level;
    };
    std::vector<Foe> awake;   // who knows of somebody of theirs
    std::vector<Foe> others;  // and who doesn't yet
    const Entity asker = here ? lead_.pawn : members.front();
    for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
        if (health.dead || health.downed || !things_.spawned(e) || !reg.all_of<Mover>(e) || !fighters_.foes(asker, e)) {
            continue;
        }
        const Fighter* f = reg.try_get<Fighter>(e);
        const Foe foe{pos.x, pos.y, pos.level};
        if (f == nullptr) {
            (reg.all_of<Animal>(e) ? awake : others).push_back(foe);  // a beast that means it (foes: not a calm one)
        } else if (f->alert == Alert::Alerted && f->mode != FightMode::Flee && (!f->known.empty() || f->target != kNoEntity || f->squad != 0)) {
            awake.push_back(foe);
        } else if (f->mode != FightMode::Flee) {
            others.push_back(foe);
        }
    }
    const auto near = [](const std::vector<Foe>& list, const Position& at, float within) {
        return std::any_of(list.begin(), list.end(), [&](const Foe& f) { return f.level == at.level && partyDist(f.x, f.y, at.x, at.y) <= within; });
    };
    bool fight = false;
    if (here) {
        const Position& at = reg.get<Position>(lead_.pawn);
        fight = near(awake, at, rules_.sightM) || (attacking && (near(awake, at, rules_.attackM) || near(others, at, rules_.attackM)));
    }
    if (fight) {
        state_.fightAt = time_.steps;
    }
    state_.fighting = here && time_.steps - state_.fightAt <= steps(rules_.calmSeconds);
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        const Position& pos = reg.get<Position>(e);
        // Attacked on its own (fallen behind, waiting, gone to eat), or in the player's fight.
        const bool own = near(awake, pos, m.order == PartyOrder::Wait || !here ? rules_.waitSightM : rules_.waitSightM * 0.6f);
        const bool his = state_.fighting && m.order == PartyOrder::With;
        const Rider* rider = reg.try_get<Rider>(e);
        const bool seated = rider != nullptr && rideOnTrain(rider->craft);
        const bool wants = (own || his) && !seated;
        const bool able = wants && fightsFor(e);
        m.behind = wants && !able && m.order == PartyOrder::With;
        if (able && !m.fight && !reg.all_of<Fighter>(e)) {
            m.carry = kNoEntity;
            Fighter& f = fighters_.enlist(e, "the party fights");
            f.onGuard = true;
            f.moveOrdered = true;
            f.anchor = m.to.x >= 0 ? m.to : cellOf(pos);
            f.leash = rules_.fightLeash;
            m.fight = true;
        } else if (m.fight && !able) {
            const Fighter* f = reg.try_get<Fighter>(e);
            if (f == nullptr) {
                m.fight = false;
            } else if (f->mode != FightMode::Rescue && !f->onJob && !reg.all_of<MountUp>(e)) {
                m.fight = false;
                fighters_.standDown(e);
            }
        }
    }
}

// ---- Friends who can't walk ------------------------------------------------------------------------

void PlayerParty::carries(const std::vector<Entity>& members) {
    entt::registry& reg = things_.registry();
    const bool here = lead_.pawn != kNoEntity && things_.spawned(lead_.pawn);
    const bool onward = lead_.over || (here && !busyHere());
    // Near enough to him for the others to see to them there.
    const auto nearHim = [&](const Position& pos, float within) {
        if (!here) {
            return false;
        }
        const Position& at = reg.get<Position>(lead_.pawn);
        return pos.level == at.level && partyDist(pos.x, pos.y, at.x, at.y) <= within;
    };
    std::string ignored;
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        if (reg.all_of<HandCarry>(e)) {
            m.carry = kNoEntity;
            // Where he stays a while they are laid down, and the doctors see to them.
            if (!onward && !m.ride && nearHim(reg.get<Position>(e), rules_.workRadius * 0.4f) && reg.get<HandCarry>(e).phase == CarryPhase::Carry && !state_.fighting) {
                carrier_.putDown(e, ignored);
            }
            continue;
        }
        if (m.carry == kNoEntity) {
            continue;
        }
        const Health* h = things_.spawned(m.carry) ? reg.try_get<Health>(m.carry) : nullptr;
        if (!(onward || !nearHim(reg.get<Position>(m.carry), rules_.workRadius)) || state_.fighting || h == nullptr || !h->downed || h->dead || reg.all_of<HandCarried>(m.carry) || m.order != PartyOrder::With ||
            reg.all_of<Rider>(e)) {
            m.carry = kNoEntity;
            continue;
        }
        const Position& a = reg.get<Position>(e);
        const Position& b = reg.get<Position>(m.carry);
        if (a.level == b.level && partyDist(a.x, a.y, b.x, b.y) <= carrier_.rules().reachM) {
            jobs_.interrupt(e, "takes up a friend");
            carrier_.pickUp(e, m.carry, ignored);
            m.carry = kNoEntity;
        }
    }
    if (state_.fighting || (!here && !lead_.over)) {
        return;
    }
    // At home the downed go to bed, and a doctor at work on one is let finish.
    std::vector<Entity> down;
    for (const auto [e, h, pos, c] : reg.view<const Health, const Position, const Colonist>().each()) {
        (void)c;
        if (h.downed && !h.dead && things_.spawned(e) && fighters_.factionOf(e) == kPlayerFaction && !reg.any_of<HandCarried, Prisoner, Visitor>(e) &&
            (onward || !nearHim(pos, rules_.workRadius)) && jobs_.bedUnder(e) == kNoEntity && !(lead_.home && reg.try_get<PartyMember>(e) == nullptr)) {
            down.push_back(e);
        }
    }
    std::sort(down.begin(), down.end());
    for (const Entity hurt : down) {
        if (std::any_of(members.begin(), members.end(), [&](Entity e) { return reg.get<PartyMember>(e).carry == hurt; }) ||
            jobs_.reservedBy(JobTarget{hurt, CellPos{}}) != kNoEntity) {
            continue;
        }
        const Position& at = reg.get<Position>(hurt);
        Entity best = kNoEntity;
        float bestD = rules_.carryM;
        for (const Entity e : members) {
            const PartyMember& m = reg.get<PartyMember>(e);
            const Position& pos = reg.get<Position>(e);
            const float d = partyDist(pos.x, pos.y, at.x, at.y);
            if (m.order != PartyOrder::With || m.fight || m.carry != kNoEntity || reg.any_of<HandCarry, Rider, MountUp, ColonyMech>(e) || pos.level != at.level ||
                d >= bestD || !jobs_.canUseHands(e) || fighters_.badlyHurt(e) || !map_.regions().canReach(cellOf(pos), cellOf(at))) {
                continue;
            }
            best = e;
            bestD = d;
        }
        if (best != kNoEntity) {
            reg.get<PartyMember>(best).carry = hurt;
        }
    }
}

// ---- Saddles and seats -----------------------------------------------------------------------------

void PlayerParty::seats(const std::vector<Entity>& members) {
    entt::registry& reg = things_.registry();
    const Rider* lead = lead_.pawn != kNoEntity ? riding_.of(lead_.pawn) : nullptr;
    const bool train = lead != nullptr && rideOnTrain(lead->craft);
    const bool rides = (lead_.over && lead_.rides) || (lead != nullptr && !train) || (lead_.pawn != kNoEntity && aircraft_.ridden(lead_.pawn) != nullptr);
    std::string ignored;
    if (!rides || train) {
        for (const Entity e : members) {
            PartyMember& m = reg.get<PartyMember>(e);
            const Rider* r = reg.try_get<Rider>(e);
            if (!m.ride || lead_.over) {
                continue;
            }
            // He got off: so do they, the riders once they have caught up.
            if (r == nullptr) {
                m.ride = false;
                reg.remove<MountUp>(e);
            } else if (r->boarding == 0 && !rideOnTrain(r->craft)) {
                const Position& pos = reg.get<Position>(e);
                const Position* at = lead_.pawn != kNoEntity ? reg.try_get<Position>(lead_.pawn) : nullptr;
                if ((r->craft != 0 && r->seat > 0) || at == nullptr || partyDist(pos.x, pos.y, at->x, at->y) < rules_.workRadius) {
                    if (riding_.dismount(e, ignored)) {
                        m.ride = false;
                    }
                }
            }
        }
        return;
    }
    // First the free seats beside him, then whatever else of theirs carries somebody, each to the nearest.
    struct Offer {
        Entity animal = kNoEntity;
        uint32_t craft = 0;
        uint8_t seat = 0;
        float x = 0.0f, y = 0.0f;
        float cost = 0.0f;  // metres it counts further off than it is
    };
    std::vector<Offer> offers;
    const auto spoken = [&](const Offer& o) {
        for (const auto [e, r] : reg.view<const Rider>().each()) {
            (void)e;
            if (o.animal != kNoEntity ? r.mount == o.animal : r.craft == o.craft && r.seat == o.seat) {
                return true;
            }
        }
        for (const auto [e, up] : reg.view<const MountUp>().each()) {
            (void)e;
            if (o.animal != kNoEntity ? up.mount == o.animal : up.craft == o.craft && up.seat == o.seat) {
                return true;
            }
        }
        return false;
    };
    std::vector<Entity> walkers;
    for (const Entity e : members) {
        PartyMember& m = reg.get<PartyMember>(e);
        if (m.order != PartyOrder::With) {
            continue;
        }
        if (reg.all_of<Rider>(e)) {
            m.ride = true;
        } else if (!reg.any_of<MountUp, GotOff, HandCarry, ColonyMech>(e) && m.carry == kNoEntity && !m.fight && reg.get<Position>(e).level == 0) {
            walkers.push_back(e);
        }
    }
    if (walkers.empty()) {
        return;
    }
    // Near him; once he is over the line, near each of them.
    const Position* const at = lead_.over ? nullptr : &reg.get<Position>(lead_.pawn);
    const auto tooFar = [&](float x, float y) { return at != nullptr && partyDist(x, y, at->x, at->y) > rules_.mountM; };
    const uint32_t his = lead != nullptr ? lead->craft : 0;
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s == nullptr || !s->ground || !s->rideable || s->boat != (his != 0 && a.id == his && s->boat) || a.faction != static_cast<uint32_t>(kPlayerFaction) ||
            tooFar(a.x, a.y) || a.phase == AircraftPhase::Wreck || a.phase == AircraftPhase::Crashing ||
            a.phase == AircraftPhase::Overturned) {
            continue;
        }
        const size_t all = 1 + s->seats.size() / 3;
        for (size_t seat = a.id == his ? 1 : 0; seat < all; ++seat) {
            Offer o{kNoEntity, a.id, static_cast<uint8_t>(seat), a.x, a.y, a.id == his ? 0.0f : 20.0f + static_cast<float>(seat)};
            if (!spoken(o)) {
                offers.push_back(o);
            }
        }
    }
    for (const auto [e, animal, pos] : reg.view<const Animal, const Position>().each()) {
        if (animal.wild || pos.level != 0 || tooFar(pos.x, pos.y) || !riding_.canRide(walkers.front(), e, false, ignored)) {
            continue;
        }
        Offer o{e, 0, 0, pos.x, pos.y, 10.0f};
        if (!spoken(o)) {
            offers.push_back(o);
        }
    }
    std::sort(offers.begin(), offers.end(), [](const Offer& l, const Offer& r) {
        return l.animal != r.animal ? l.animal < r.animal : l.craft != r.craft ? l.craft < r.craft : l.seat < r.seat;
    });
    for (const Entity e : walkers) {
        const Position& pos = reg.get<Position>(e);
        size_t best = offers.size();
        float bestD = 1.0e9f;
        for (size_t i = 0; i < offers.size(); ++i) {
            const float d = partyDist(pos.x, pos.y, offers[i].x, offers[i].y);
            if (d <= 1.5f * rules_.mountM && d + offers[i].cost < bestD) {
                best = i;
                bestD = d + offers[i].cost;
            }
        }
        if (best == offers.size()) {
            continue;
        }
        const Offer o = offers[best];
        offers.erase(offers.begin() + static_cast<std::ptrdiff_t>(best));
        reg.get<PartyMember>(e).ride = true;
        reg.emplace_or_replace<MountUp>(e, MountUp{o.animal, o.craft, o.seat, false, time_.steps + kPartyMountUpSteps});
    }
}

// ---- Ways and things to take --------------------------------------------------------------------------

bool PlayerParty::route(Entity pawn, CellPos to, std::vector<CellPos>& path) const {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    path.clear();
    if (to.level != pos.level) {
        return false;
    }
    const float tx = partyMid(to.x);
    const float ty = partyMid(to.y);
    if (!careful_ && partyDist(pos.x, pos.y, tx, ty) <= 12.0f && straightWalkIsClear(map_, pos.x, pos.y, tx, ty, kPawnRadius, pos.level) &&
        trunksClearOfLine(map_, pos.x, pos.y, tx, ty, kTrunkBodyRadius, pos.level)) {
        path.push_back(to);
        return true;
    }
    const std::vector<CellPos>& trail = state_.trail;
    // The latest part of his way within reach; among traps the nearest, since a short cut is a step beside it.
    size_t on = trail.size();
    float nearest = 1.0e9f;
    for (size_t i = trail.size(); i-- > 0;) {
        const CellPos c = trail[i];
        const float d = partyDist(partyMid(c.x), partyMid(c.y), pos.x, pos.y);
        if (c.level == pos.level && std::abs(partyMid(c.x) - pos.x) <= kPartyTrailLook && std::abs(partyMid(c.y) - pos.y) <= kPartyTrailLook &&
            d < nearest - 0.3f && map_.walkable(c) && straightWalkIsClear(map_, pos.x, pos.y, partyMid(c.x), partyMid(c.y), kPawnRadius, pos.level)) {
            on = i;
            nearest = d;
            if (!careful_) {
                break;
            }
        }
    }
    if (on == trail.size()) {
        return false;
    }
    // ...to where it comes nearest to the place.
    size_t off = on;
    float best = partyDist(partyMid(trail[on].x), partyMid(trail[on].y), tx, ty);
    for (size_t i = 0; i < trail.size(); ++i) {
        const float d = partyDist(partyMid(trail[i].x), partyMid(trail[i].y), tx, ty);
        if (trail[i].level == pos.level && (d < best || (d == best && i > off))) {
            best = d;
            off = i;
        }
    }
    const int way = off >= on ? 1 : -1;
    for (size_t i = on;; i = static_cast<size_t>(static_cast<std::ptrdiff_t>(i) + way)) {
        const CellPos c = trail[i];
        if (c.level != pos.level || !map_.walkable(c) ||
            (!path.empty() && (std::abs(c.x - path.back().x) > 1 || std::abs(c.y - path.back().y) > 1) &&
             !straightWalkIsClear(map_, partyMid(path.back().x), partyMid(path.back().y), partyMid(c.x), partyMid(c.y), kPawnRadius, c.level))) {
            path.clear();
            return false;
        }
        // (the first is where it stands already: on from there, not back to its middle)
        if (i != on || i == off || partyDist(partyMid(c.x), partyMid(c.y), pos.x, pos.y) > 0.75f) {
            path.push_back(c);
        }
        if (i == off) {
            break;
        }
    }
    const CellPos last = path.back();
    if (!(last == to)) {
        if (best > 20.0f || !straightWalkIsClear(map_, partyMid(last.x), partyMid(last.y), tx, ty, kPawnRadius, to.level)) {
            path.clear();
            return false;
        }
        path.push_back(to);
    }
    return true;
}

bool PlayerParty::pickLike(Entity pawn, const PartyCopy& copy, CellPos& out) {
    entt::registry& reg = things_.registry();
    Mineables& rock = jobs_.mineables();
    const Plants& plants = jobs_.plants();
    const bool dig = copy.type == JobType::Mine;
    const bool ore = dig && copy.def.valid() && rock.isOre(copy.def);
    const bool tree = !dig && copy.def.valid() && defs_.get(copy.def).flag("plant.isTree");
    const float radius = dig ? (ore ? rules_.veinRadius : rules_.digRadius) : rules_.treeRadius;
    const DesignationKind mark = dig ? DesignationKind::Mine : copy.type == JobType::HarvestPlant ? DesignationKind::HarvestPlant : DesignationKind::CutPlant;
    const Position& pos = reg.get<Position>(pawn);
    const Position& lead = reg.get<Position>(lead_.pawn);
    const CellPos from = cellOf(pos);
    const RoomId his = rooms_.roomAt(cellOf(lead));
    const int reach = static_cast<int>(std::ceil(radius));
    std::vector<std::pair<float, CellPos>> found;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{copy.cell.x + dx, copy.cell.y + dy, copy.cell.level};
            const float away = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
            if (away > radius || !map_.inBounds(c) || c.level != pos.level || jobs_.designations().at(c) != DesignationKind::None) {
                continue;
            }
            if (dig) {
                if (!rock.has(c) || (ore && rock.defAt(c) != copy.def)) {
                    continue;
                }
                if (!ore && map_.roof(c) == Roof::Thick && c.x % rules_.pillarEvery == 0 && c.y % rules_.pillarEvery == 0) {
                    continue;  // a pillar
                }
                // Not through the side of somebody's room.
                bool wall = false;
                bool open = false;
                for (const CellPos& n : {CellPos{c.x + 1, c.y, c.level}, CellPos{c.x - 1, c.y, c.level}, CellPos{c.x, c.y + 1, c.level}, CellPos{c.x, c.y - 1, c.level}}) {
                    if (!map_.inBounds(n) || !map_.walkable(n)) {
                        continue;
                    }
                    open = true;
                    const RoomId room = rooms_.roomAt(n);
                    wall = wall || (room != his && room != kNoRoom && rooms_.indoors(n));
                }
                if (wall || !open) {
                    continue;
                }
            } else {
                if (!plants.has(c) || (tree ? !plants.isTree(c) : plants.defAt(c) != copy.def) ||
                    (mark == DesignationKind::HarvestPlant && !jobs_.harvestableNow(c))) {
                    continue;
                }
                if (tree && plants.defAt(c) != copy.def && !plants.mature(c)) {
                    continue;  // other trees only when they are grown
                }
            }
            const float d = partyDist(pos.x, pos.y, partyMid(c.x), partyMid(c.y));
            found.emplace_back(d + 0.5f * away, c);
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& l, const auto& r) {
        return l.first != r.first ? l.first < r.first : l.second.y != r.second.y ? l.second.y < r.second.y : l.second.x < r.second.x;
    });
    int looks = 0;
    for (const auto& [score, c] : found) {
        (void)score;
        CellPos stand;
        if (jobs_.reservedBy(JobTarget{kNoEntity, c}) != kNoEntity || ++looks > 40 || !jobs_.touchCell(from, c, stand)) {
            continue;
        }
        PartyMember& m = reg.get<PartyMember>(pawn);
        if (m.mark.x >= 0 && !(m.mark == c) && jobs_.reservedBy(JobTarget{kNoEntity, m.mark}) == kNoEntity) {
            jobs_.designations().set(m.mark, DesignationKind::None);
            marksChanged_ = true;
        }
        jobs_.designations().set(c, mark);
        marksChanged_ = true;
        m.mark = c;
        out = c;
        return true;
    }
    return false;
}

// ---- Hashes ---------------------------------------------------------------------------------------------

void PlayerParty::hashThing(Entity e, StateHasher& h) const {
    const PartyMember* m = things_.registry().try_get<PartyMember>(e);
    if (m == nullptr) {
        return;
    }
    h.add(static_cast<int>(m->in) | static_cast<int>(m->with) << 1 | static_cast<int>(m->low) << 2 | static_cast<int>(m->ride) << 3 |
          static_cast<int>(m->fight) << 4 | static_cast<int>(m->behind) << 5 | static_cast<int>(m->hurry) << 6 | static_cast<int>(m->order) << 8);
    h.add(static_cast<int>(m->groups));
    h.add(static_cast<int>(m->slot));
    for (const CellPos& c : {m->post, m->to, m->mark}) {
        h.add(c.x);
        h.add(c.y);
        h.add(static_cast<int>(c.level));
    }
    h.add(static_cast<uint32_t>(entt::to_integral(m->carry)));
}

void PlayerParty::hashState(StateHasher& h) const {
    if (things_.registry().view<const PartyMember>().empty() && !state_.called) {
        return;  // never used: the hashes of older games stay as they were
    }
    h.add(static_cast<int>(state_.called) | static_cast<int>(state_.fighting) << 1 | static_cast<int>(state_.camped) << 2);
    h.add(static_cast<uint64_t>(state_.trail.size()));
    h.add(state_.campX);
    h.add(state_.campY);
    h.add(state_.campAt);
    h.add(state_.attackAt);
    h.add(state_.fightAt);
    h.add(static_cast<int>(state_.copy));
    h.add(state_.copyAt);
}

}  // namespace colony
