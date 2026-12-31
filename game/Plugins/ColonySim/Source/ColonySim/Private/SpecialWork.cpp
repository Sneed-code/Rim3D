// Using resonance and binder items, raising and mending machines, meditating: the rules (SpecialWork.h) and the job
// (docs/design/resonance.md, docs/design/binders.md).
#include "ColonySim/SpecialWork.h"

#include "ColonySim/Binders.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Skills.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kSpecialReachM = 2.6f;        // from the middle of an item, or the edge of a wreck
constexpr float kSpecialMeditateFar = 40.0f;  // metres it walks to a place to meditate
constexpr float kSpecialBloodWorth = 0.15f;   // less blood lost than this is no matter for a healer serum
constexpr float kSpecialContent = 0.95f;      // nobody reads with more recreation than this
constexpr float kSpecialToleranceShare = 0.6667f;  // JoyRules' toleranceGainFraction
constexpr float kSpecialMendEnergy = 0.2f;    // nobody mends a machine by itself with less energy than this

float specialMetres(const Position& a, const Position& b) {
    return a.level != b.level ? 1e6f : std::hypot(a.x - b.x, a.y - b.y);
}

}  // namespace

SpecialWork::SpecialWork(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, const DefDatabase& defs,
                         const GameTime& time, ResonanceSystem& resonance, BinderSystem& binders, Facilities& facilities)
    : things_(things), map_(map), health_(health), jobs_(jobs), defs_(defs), time_(time), resonance_(resonance),
      binders_(binders), facilities_(facilities) {}

bool SpecialWork::inBag(Entity pawn, Entity item) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    return gear != nullptr && reg.valid(item) && std::find(gear->inventory.begin(), gear->inventory.end(), item) != gear->inventory.end();
}

bool SpecialWork::beside(Entity pawn, Entity target) const {
    const entt::registry& reg = things_.registry();
    if (target == kNoEntity || inBag(pawn, target)) {
        return true;
    }
    if (!things_.spawned(target) || !reg.all_of<Position>(target)) {
        return false;
    }
    const float radius = static_cast<float>(defs_.get(reg.get<Thing>(target).def).number("race.wreckRadiusM", 0.0));
    return specialMetres(reg.get<Position>(pawn), reg.get<Position>(target)) <= kSpecialReachM + radius;
}

bool SpecialWork::can(SpecialKind kind, Entity pawn, Entity target, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!facilities_.isColonist(pawn)) {
        why = "only one of your own people can do that";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        why = "they can't do that now";
        return false;
    }
    switch (kind) {
        case SpecialKind::Raise: return binders_.canRaise(pawn, target, why);
        case SpecialKind::Mend: return binders_.canMend(pawn, target, why);
        case SpecialKind::Meditate:
            if (!reg.all_of<Attunement>(pawn)) {
                why = "only the attuned gain anything from it";
                return false;
            }
            return true;
        case SpecialKind::UseItem: break;
    }
    if (!reg.valid(target) || !reg.all_of<Thing>(target) || (!things_.spawned(target) && !inBag(pawn, target))) {
        why = "that isn't there";
        return false;
    }
    const Def& def = defs_.get(reg.get<Thing>(target).def);
    const std::string use = def.text("use.kind");
    const Attunement* a = reg.try_get<Attunement>(pawn);
    if (use == "attune") {
        if (resonance_.sensitivity(pawn) <= 0.0f) {
            why = "they are deaf to resonance";
            return false;
        }
        if (a != nullptr && a->level >= resonance_.rules().maxLevel) {
            why = "they are as attuned as anyone can be";
            return false;
        }
        return true;
    }
    if (use == "learnPower") {
        const PowerDef* power = resonance_.power(def.text("use.power"));
        if (power == nullptr) {
            why = "there is no such power";
            return false;
        }
        if (a == nullptr) {
            why = "they aren't attuned: a resonant seed comes first";
            return false;
        }
        if (a->level < power->level) {
            why = "it needs attunement level " + std::to_string(power->level) + ", they have " + std::to_string(a->level);
            return false;
        }
        if (resonance_.knows(pawn, power->def)) {
            why = "they know that power already";
            return false;
        }
        return true;
    }
    if (use == "bindLink") {
        if (binders_.isBinder(pawn)) {
            why = "they have a binder link already";
            return false;
        }
        return true;
    }
    return canUsePlain(use, def, pawn, why);
}

SpecialWork::Ill SpecialWork::worstOf(Entity pawn, size_t& index) const {
    const Health* h = things_.registry().try_get<Health>(pawn);
    if (h == nullptr || h->dead) {
        return Ill::None;
    }
    const auto lost = [&](bool limb) {
        for (size_t i = 0; i < h->missing.size(); ++i) {
            const int part = h->missing[i].part;
            if (health_.partIsLimb(pawn, part) == limb && !health_.addedAt(pawn, part).valid()) {
                index = i;
                return true;
            }
        }
        return false;
    };
    if (lost(true)) {
        return Ill::Limb;
    }
    size_t sick = h->diseases.size();
    for (size_t i = 0; i < h->diseases.size(); ++i) {
        sick = sick == h->diseases.size() || h->diseases[i].severity > h->diseases[sick].severity ? i : sick;
    }
    if (sick < h->diseases.size() && h->diseases[sick].severity >= h->bloodLoss) {
        index = sick;
        return Ill::Sickness;
    }
    if (h->bloodLoss >= kSpecialBloodWorth) {
        return Ill::Blood;
    }
    if (lost(false)) {
        return Ill::Part;
    }
    size_t scar = h->injuries.size();
    size_t wound = h->injuries.size();
    for (size_t i = 0; i < h->injuries.size(); ++i) {
        const std::string& name = defs_.get(h->injuries[i].hediff).defName();
        size_t& worst = name == "Scar" || name == "OldWound" ? scar : wound;
        worst = worst == h->injuries.size() || h->injuries[i].severity > h->injuries[worst].severity ? i : worst;
    }
    index = scar < h->injuries.size() ? scar : wound;
    return scar < h->injuries.size() ? Ill::Scar : wound < h->injuries.size() ? Ill::Wound : Ill::None;
}

std::string SpecialWork::skillToTrain(Entity pawn) const {
    const Colonist* c = things_.registry().try_get<Colonist>(pawn);
    const SkillRecord* best = nullptr;
    if (c != nullptr) {
        for (const SkillRecord& s : c->skills) {
            if (s.disabled || s.level >= jobs_.skillRules().maxLevel()) {
                continue;
            }
            if (best == nullptr || s.passion > best->passion || (s.passion == best->passion && s.level > best->level)) {
                best = &s;
            }
        }
    }
    return best != nullptr ? best->def : std::string();
}

bool SpecialWork::canUsePlain(const std::string& use, const Def& def, Entity pawn, std::string& why) const {
    if (use == "heal") {
        size_t index = 0;
        if (worstOf(pawn, index) == Ill::None) {
            why = "there is nothing wrong with them";
            return false;
        }
        return true;
    }
    if (use == "trainSkill") {
        if (skillToTrain(pawn).empty()) {
            why = "there is no skill it could teach them";
            return false;
        }
        return true;
    }
    if (use == "finishResearch") {
        if (!links_.researching || links_.researching().empty()) {
            why = "nothing is being researched: pick a project first";
            return false;
        }
        return true;
    }
    if (use == "read") {
        const Joy* joy = things_.registry().try_get<Joy>(pawn);
        if (joy == nullptr || joy->level >= kSpecialContent) {
            why = joy == nullptr ? "they don't read for fun" : "they have had all the fun they want for now";
            return false;
        }
        return true;
    }
    if (use == "shock" || use == "insanity") {
        if (!links_.foeInSight || links_.foeInSight(pawn, static_cast<float>(def.number("use.range", 41.9))) == kNoEntity) {
            why = "there is no enemy in sight it would work on";
            return false;
        }
        return true;
    }
    if (use == "rageAnimals") {
        if (!links_.rageAnimals || links_.rageAnimals(false) == 0) {
            why = "there is no wild animal about";
            return false;
        }
        return true;
    }
    why = "that can't be used";
    return false;
}

bool SpecialWork::usePlain(const std::string& use, const Def& def, Entity pawn, std::string& said, std::string& why) {
    if (!canUsePlain(use, def, pawn, why)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const std::string who = facilities_.nameOf(pawn);
    if (use == "heal") {
        Health& h = reg.get<Health>(pawn);
        size_t index = 0;
        const Ill ill = worstOf(pawn, index);
        if (ill == Ill::Limb || ill == Ill::Part) {
            const int part = h.missing[index].part;
            const std::vector<std::string> parts = health_.partLabels(reg.get<Thing>(pawn).def);
            said = who + " has a new " + (static_cast<size_t>(part) < parts.size() ? parts[static_cast<size_t>(part)] : std::string("limb"));
            std::erase_if(h.missing, [&](const MissingPart& m) { return m.part == part || health_.partIsUnder(pawn, m.part, part); });
        } else if (ill == Ill::Sickness) {
            said = who + " is over the " + defs_.get(h.diseases[index].def).label();
            health_.cure(pawn, h.diseases[index].def);
        } else if (ill == Ill::Blood) {
            said = who + " has all their blood back";
            h.bloodLoss = 0.0f;
        } else {
            said = who + (ill == Ill::Scar ? " lost an old scar" : "'s worst wound is gone");
            h.injuries.erase(h.injuries.begin() + static_cast<std::ptrdiff_t>(index));
        }
        h.dirty = true;
        health_.refresh(pawn);
        return true;
    }
    if (use == "trainSkill") {
        const std::string skill = skillToTrain(pawn);
        for (SkillRecord& s : reg.get<Colonist>(pawn).skills) {
            if (s.def == skill) {
                learnSkillXp(jobs_.skillRules(), s, def.number("use.xp", 50000.0), true);
                const Def* named = defs_.find("Skills", skill);
                said = who + " knows far more about " + (named != nullptr ? named->label() : skill) + " now: level " + std::to_string(s.level);
            }
        }
        return true;
    }
    if (use == "finishResearch") {
        said = who + " read the answer out of the core: " + links_.researching() + " is finished";
        links_.finishResearch(pawn);
        return true;
    }
    if (use == "read") {
        Joy& joy = reg.get<Joy>(pawn);
        const std::string kind = def.text("use.joyKind", "Meditative");
        const float gain = std::min(1.0f - joy.level, static_cast<float>(def.number("use.joy", 0.18)) * std::max(0.1f, 1.0f - joy.toleranceOf(kind)));
        joy.level += gain;
        joy.addTolerance(kind, gain * kSpecialToleranceShare, 1.0f);
        said = who + " read a while";
        return true;
    }
    if (use == "shock" || use == "insanity") {
        const Entity foe = links_.foeInSight(pawn, static_cast<float>(def.number("use.range", 41.9)));
        const double hours = def.number("use.hours", 3.0);
        if (use == "insanity") {
            resonance_.frenzy(foe, static_cast<int>(hours * kSecondsPerHour));
            said = who + " broke the mind of " + facilities_.nameOf(foe) + ", who turns on whoever is nearest";
            return true;
        }
        const DefId shock = defs_.idOf("Hediffs", def.text("use.hediff", "PsychicShock"));
        if (!shock.valid() || !health_.setEnvironmentSeverity(foe, shock, 1.0f)) {
            why = "it does nothing to them";
            return false;
        }
        said = who + " shut down the mind of " + facilities_.nameOf(foe);
        return true;
    }
    const int turned = links_.rageAnimals(true);
    said = who + " sent out the pulse: " + std::to_string(turned) + (turned == 1 ? " wild animal turns" : " wild animals turn") + " on everybody it sees";
    return true;
}

float SpecialWork::needed(SpecialKind kind, Entity target) const {
    const entt::registry& reg = things_.registry();
    if (kind == SpecialKind::Raise) {
        return binders_.rules().raiseSeconds;
    }
    if (kind == SpecialKind::UseItem && reg.valid(target) && reg.all_of<Thing>(target)) {
        return static_cast<float>(defs_.get(reg.get<Thing>(target).def).number("use.seconds", 10.0) * kStepsPerRealSecondAt1x);
    }
    return 0.0f;
}

bool SpecialWork::standFor(SpecialKind kind, Entity pawn, Entity target, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    if (kind == SpecialKind::Meditate || inBag(pawn, target)) {
        out = at;
        return true;
    }
    const CellPos there = cellOf(reg.get<Position>(target));
    if (kind == SpecialKind::UseItem) {
        out = there;
        return jobs_.canReach(at, there);
    }
    const int r = static_cast<int>(std::floor(defs_.get(reg.get<Thing>(target).def).number("race.wreckRadiusM", 0.0)));
    return jobs_.construction().workCell(CellRect{there.x - r, there.y - r, 2 * r + 1, 2 * r + 1, there.level}, at, out);
}

void SpecialWork::place(Entity pawn, Job& job) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    job.site = kNoEntity;
    job.cell = cellOf(at);
    float best = 0.0f;
    const DefId spot = defs_.idOf("Things", "MeditationSpot");
    for (const auto [b, thing, pos] : reg.view<const Thing, const Position>().each()) {
        const bool focus = thing.def == spot || (reg.all_of<Facility>(b) && facilities_.kindOf(b) == FacilityKind::Focus);
        if (!focus || reg.all_of<ConstructionSite>(b) || !reg.all_of<Footprint>(b) || !facilities_.recreationAllowed(b, pawn) ||
            jobs_.reservedByOther(JobTarget{b, CellPos{}}, pawn)) {
            continue;
        }
        // The better focus wins, then the nearer, then the older (the view's order is another one after loading).
        const float metres = specialMetres(at, pos);
        const float rate = thing.def == spot ? 0.0f : static_cast<float>(defs_.get(thing.def).number("facility.focusPerDay", 0.5));
        const float score = 1000.0f * rate + kSpecialMeditateFar - metres;
        CellPos cell = cellOf(pos);
        if (metres > kSpecialMeditateFar || (job.site != kNoEntity && (score < best || (score == best && b > job.site))) ||
            (!map_.walkable(cell) && !jobs_.construction().workCell(reg.get<Footprint>(b).rect(), cellOf(at), cell)) ||
            !jobs_.canReach(cellOf(at), cell)) {
            continue;
        }
        best = score;
        job.site = b;
        job.cell = cell;
    }
}

bool SpecialWork::order(Entity pawn, const std::string& action, Entity target, std::string& error) {
    if (action.rfind("machines:", 0) == 0) {
        if (!facilities_.orderMachines(action.substr(9))) {
            error = "there is no such order";
            return false;
        }
        return true;
    }
    if (action.rfind("machine:", 0) == 0) {
        return binders_.setOrder(target, action.substr(8), error);
    }
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't someone who works";
        return false;
    }
    if (action == "stop") {
        if (reg.get<Worker>(pawn).job.type == JobType::Special) {
            jobs_.interrupt(pawn, "told to stop");
        }
        return true;
    }
    SpecialKind kind = SpecialKind::UseItem;
    if (action == "raise") {
        kind = SpecialKind::Raise;
    } else if (action == "mend") {
        kind = SpecialKind::Mend;
    } else if (action == "meditate") {
        kind = SpecialKind::Meditate;
        target = kNoEntity;
    } else if (action != "use") {
        error = "there is no such order";
        return false;
    }
    if (!can(kind, pawn, target, error)) {
        return false;
    }
    const bool byHand = reg.all_of<PlayerControl>(pawn);
    if (!byHand && reg.all_of<Fighter>(pawn)) {
        error = "that pawn is drafted";
        return false;
    }
    Job job;
    job.type = JobType::Special;
    job.bill = static_cast<uint32_t>(kind);
    job.thing = target;
    job.forced = true;
    if (byHand) {
        if (!beside(pawn, target)) {
            error = "too far away";
            return false;
        }
        job.handsOn = 1;
        job.step = 1;  // the player walked up: no walk
        job.cell = cellOf(reg.get<Position>(pawn));
        if (kind == SpecialKind::Meditate) {
            place(pawn, job);
            if (job.site != kNoEntity && !beside(pawn, job.site)) {
                job.site = kNoEntity;
            }
            job.cell = cellOf(reg.get<Position>(pawn));
        }
    } else if (kind == SpecialKind::Meditate) {
        place(pawn, job);
    } else if (!standFor(kind, pawn, target, job.cell)) {
        error = "they can't get to it";
        return false;
    }
    return jobs_.startSpecial(pawn, std::move(job), error);
}

bool SpecialWork::think(Entity pawn, Job& out) const {
    const entt::registry& reg = things_.registry();
    const Attunement* a = reg.try_get<Attunement>(pawn);
    std::string why;
    if (a != nullptr && a->focus < resonance_.rules().meditateBelow && can(SpecialKind::Meditate, pawn, kNoEntity, why)) {
        out = Job{};
        out.type = JobType::Special;
        out.bill = static_cast<uint32_t>(SpecialKind::Meditate);
        place(pawn, out);
        return true;
    }
    if (!binders_.isBinder(pawn)) {
        return false;
    }
    Entity best = kNoEntity;
    float bestM = 0.0f;
    CellPos stand;
    for (const Entity m : facilities_.machines()) {
        const Fighter* f = things_.spawned(m) ? reg.try_get<Fighter>(m) : nullptr;
        const Mover* mover = reg.try_get<Mover>(m);
        if (!things_.spawned(m) || (f != nullptr && f->target != kNoEntity) || (mover != nullptr && mover->next < mover->path.size()) ||
            reg.get<ColonyMech>(m).energy < kSpecialMendEnergy || !can(SpecialKind::Mend, pawn, m, why) ||
            jobs_.reservedByOther(JobTarget{m, CellPos{}}, pawn) || jobs_.avoiding(pawn, JobTarget{m, CellPos{}})) {
            continue;
        }
        const float metres = specialMetres(reg.get<Position>(pawn), reg.get<Position>(m));
        CellPos cell;
        if ((best != kNoEntity && metres >= bestM) || !standFor(SpecialKind::Mend, pawn, m, cell)) {
            continue;
        }
        best = m;
        bestM = metres;
        stand = cell;
    }
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::Special;
    out.bill = static_cast<uint32_t>(SpecialKind::Mend);
    out.thing = best;
    out.cell = stand;
    return true;
}

bool SpecialWork::useItem(Entity pawn, Entity item, std::string& why) {
    entt::registry& reg = things_.registry();
    const Def& def = defs_.get(reg.get<Thing>(item).def);
    const std::string use = def.text("use.kind");
    bool ok = false;
    std::string said;
    const std::string who = facilities_.nameOf(pawn);
    if (use == "attune") {
        const Attunement* before = reg.try_get<Attunement>(pawn);
        const int level = before != nullptr ? before->level + 1 : 1;
        const std::vector<DefId> knew = before != nullptr ? before->powers : std::vector<DefId>{};
        ok = resonance_.attune(pawn, level, why);
        if (ok) {
            said = who + " is attuned at level " + std::to_string(level);
            for (const DefId power : reg.get<Attunement>(pawn).powers) {
                if (std::find(knew.begin(), knew.end(), power) == knew.end()) {
                    said += " and learned " + defs_.get(power).label();
                }
            }
        }
    } else if (use == "learnPower") {
        const DefId power = defs_.idOf("Powers", def.text("use.power"));
        ok = resonance_.learn(pawn, power, why);
        said = ok ? who + " learned " + defs_.get(power).label() : std::string();
    } else if (use == "bindLink") {
        ok = binders_.link(pawn, why);
        said = who + " is a binder now, and can command " + std::to_string(binders_.rules().linkBandwidth) + " more bandwidth of machines";
    } else {
        ok = usePlain(use, def, pawn, said, why);
    }
    if (!ok) {
        return false;
    }
    facilities_.note(pawn, pawn, said + ".");
    if (def.flag("use.keep")) {
        return true;  // a book can be read again
    }
    // One with charges wears by its share (a lance by half) and is gone at nothing.
    if (HitPoints* hp = reg.try_get<HitPoints>(item); hp != nullptr && def.number("use.charges", 1.0) > 1.0) {
        hp->current -= static_cast<int>(std::ceil(static_cast<double>(hp->max) / def.number("use.charges")));
        if (hp->current > 0) {
            return true;
        }
    }
    // One of the stack is used up.
    StackCount* stack = reg.try_get<StackCount>(item);
    if (stack != nullptr && stack->count > 1) {
        --stack->count;
        return true;
    }
    if (Gear* gear = reg.try_get<Gear>(pawn)) {
        gear->inventory.erase(std::remove(gear->inventory.begin(), gear->inventory.end(), item), gear->inventory.end());
    }
    jobs_.forget(item);
    things_.destroy(item);
    return true;
}

void SpecialWork::sat(Entity pawn) { resonance_.meditate(pawn, resonance_.rules().meditationPerDay); }

bool SpecialWork::work(Entity pawn, Job& job, bool& failed, std::string& why) {
    const SpecialKind kind = static_cast<SpecialKind>(job.bill);
    failed = false;
    if (kind == SpecialKind::Meditate) {
        if (job.until == 0) {
            // The player sits as long as they like.
            job.until = time_.steps + (job.handsOn != 0 ? kSecondsPerDay
                                                        : std::max<int64_t>(1, static_cast<int64_t>(resonance_.rules().meditateHours *
                                                                                                    static_cast<float>(kSecondsPerHour))));
        }
        float perDay = resonance_.rules().meditationPerDay;
        const entt::registry& reg = things_.registry();
        if (job.site != kNoEntity && things_.spawned(job.site) && facilities_.kindOf(job.site) == FacilityKind::Focus) {
            perDay = std::max(perDay, static_cast<float>(defs_.get(reg.get<Thing>(job.site).def).number("facility.focusPerDay", 0.5)));
        }
        resonance_.meditate(pawn, perDay);
        return time_.steps >= job.until || reg.get<Attunement>(pawn).focus >= 1.0f;
    }
    if (!beside(pawn, job.thing)) {
        failed = true;
        why = "it moved away";
        return false;
    }
    const float speed = binders_.workSpeed(jobs_.skillLevel(pawn, "Crafting")) *
                        std::max(0.1f, static_cast<float>(health_.capacityValue(pawn, "Manipulation"))) * jobs_.workFactor(pawn);
    if (kind == SpecialKind::Mend) {
        // Every second, so the numbers stay readable.
        job.progress += speed;
        const float every = static_cast<float>(kStepsPerRealSecondAt1x);
        if (job.progress < every) {
            return false;
        }
        job.progress -= every;
        return binders_.mend(job.thing, every / binders_.rules().mendStepsPerPoint);
    }
    job.progress += kind == SpecialKind::Raise ? speed : 1.0f;
    if (job.progress < needed(kind, job.thing)) {
        return false;
    }
    if (kind == SpecialKind::Raise) {
        const Entity wreck = job.thing;
        failed = binders_.raise(pawn, wreck, why) == kNoEntity;
    } else {
        failed = !useItem(pawn, job.thing, why);
    }
    return !failed;
}

// ---- The job ------------------------------------------------------------------------------------

bool JobSystem::startSpecial(Entity pawn, Job job, std::string& error) {
    if (job.thing != kNoEntity) {
        if (const Entity other = reservedBy(JobTarget{job.thing, CellPos{}}); other != kNoEntity && other != pawn) {
            interrupt(other, "someone else sees to it");
        }
    }
    if (health_.incapacitated(pawn)) {
        error = "they can't do that now";
        return false;
    }
    if (things_.registry().get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "told to do something else");
    }
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::thinkSpecial(Entity pawn, Job& out) { return special_ != nullptr && special_->think(pawn, out); }

bool JobSystem::failCheckSpecial(Entity pawn, Job& job, std::string& why) {
    if (special_ == nullptr) {
        why = "nobody knows how";
        return false;
    }
    if (static_cast<SpecialKind>(job.bill) == SpecialKind::Raise && (now() + static_cast<int64_t>(entt::to_integral(pawn))) % 30 != 0) {
        why = "it is gone";
        return things_.spawned(job.thing);  // the steel in storage is counted once a second
    }
    return special_->can(static_cast<SpecialKind>(job.bill), pawn, job.thing, why);
}

JobSystem::StepResult JobSystem::specialWork(Entity pawn, Job& job, std::string& why) {
    bool failed = false;
    const bool done = special_->work(pawn, job, failed, why);
    return failed ? StepResult::Failed : done ? StepResult::Next : StepResult::Running;
}

}  // namespace colony
