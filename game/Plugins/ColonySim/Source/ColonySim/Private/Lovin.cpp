// Lovin (docs/design/lovin.md): partners who lie down in the same bed now and then have lovin. It is abstract: the two
// stay lying in their bed a while (Unreal shows them under the covers with a hearts icon) and afterwards each is
// happier and thinks a little better of the other. Adults only, always.

#include "ColonySim/Social.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr uint64_t kLovinSaltLength = 0x4C4F56494E4C454EULL;
constexpr uint64_t kLovinSaltGapA = 0x4C4F56494E474150ULL;
constexpr uint64_t kLovinSaltGapB = 0x4C4F56494E474142ULL;
constexpr uint64_t kLovinSaltAttached = 0x4C4F56494E415454ULL;
constexpr int64_t kConcubineEvery = 60;  // a colonist looks for one this often (game seconds)
constexpr uint64_t kLovinSaltPose = 0x4C4F56494E504F53ULL;

}  // namespace

const char* lovinPoseName(LovinPose pose) {
    switch (pose) {
        case LovinPose::SideBySide: return "SideBySide";
        case LovinPose::Spooning: return "Spooning";
        case LovinPose::Embracing: return "Embracing";
        case LovinPose::Alone: return "Alone";
    }
    return "?";
}

bool SocialSystem::inLovin(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<Lovin>(pawn);
}

float SocialSystem::lovinIntervalHours(Entity pawn) const {
    const auto& curve = rules_.lovinIntervalHours;
    if (curve.empty()) {
        return rules_.lovinIntervalMin;
    }
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    const float age = colonist != nullptr ? static_cast<float>(colonist->age) : 30.0f;
    if (age <= curve.front().first) {
        return curve.front().second;
    }
    for (size_t i = 1; i < curve.size(); ++i) {
        if (age <= curve[i].first) {
            const float span = curve[i].first - curve[i - 1].first;
            const float t = span > 0.0f ? (age - curve[i - 1].first) / span : 1.0f;
            return curve[i - 1].second + t * (curve[i].second - curve[i - 1].second);
        }
    }
    return curve.back().second;
}

// The bed the pawn lies in now (asleep or about to be), or none; `layDownAt` the game second it lay down.
Entity SocialSystem::lovinBed(Entity pawn, int64_t& layDownAt) const {
    const Worker* worker = things_.registry().try_get<Worker>(pawn);
    if (worker == nullptr || !jobIsLyingDown(worker->job) || worker->job.thing == kNoEntity || worker->job.until == 0) {
        return kNoEntity;
    }
    layDownAt = worker->job.until - 1;  // the sleep job marks the moment it lay down with until = then + 1
    return worker->job.thing;
}

// Free for lovin: a living adult of the colony on the map, on its feet, not in a break, a fight or under the player's
// hand, not asexual, and past its pause since the last time.
bool SocialSystem::lovinReady(Entity pawn, int64_t now) const {
    const entt::registry& reg = things_.registry();
    if (!takesPart(pawn) || !things_.spawned(pawn) || health_.incapacitated(pawn) || !isAdult(pawn)) {
        return false;
    }
    // A pawn without a Colonist record counts as an adult elsewhere; lovin asks for a real age.
    const Colonist* colonist = reg.try_get<Colonist>(pawn);
    if (colonist == nullptr || colonist->age < rules_.adultAge) {
        return false;
    }
    if (reg.all_of<Lovin>(pawn) || reg.all_of<SocialFight>(pawn) || reg.all_of<PlayerControl>(pawn)) {
        return false;
    }
    if (const MentalBreaker* breaker = reg.try_get<MentalBreaker>(pawn); breaker != nullptr && breaker->active) {
        return false;
    }
    if (!rules_.harems && orientationOf(pawn) == Orientation::Asexual) {
        return false;
    }
    const Social& social = reg.get<Social>(pawn);
    return social.nextLovin <= now && social.libido >= rules_.libidoWilling;  // at 0% never (sneed 2026-12-04)
}

void SocialSystem::endLovin(Entity a, Entity b, bool done) {
    entt::registry& reg = things_.registry();
    for (const Entity pawn : {a, b}) {
        if (pawn != kNoEntity && reg.valid(pawn)) {
            reg.remove<Lovin>(pawn);
        }
    }
    const int64_t now = time_.seconds;
    const bool concubine = b != kNoEntity && visiting(a, b);
    if (b == kNoEntity) {
        // Self-lovin: libido drops; no thought.
        if (done && reg.valid(a) && reg.all_of<Social>(a)) {
            Social& social = reg.get<Social>(a);
            social.libido = std::max(0.0f, social.libido - rules_.selfLovinDrop);
            ++stats_.selfLovins;
        }
        push(EventType::Lovin, a, kNoEntity, done ? "self done" : "self interrupted", done ? 1 : 0, 0.0f);
        return;
    }
    if (done) {
        int index = 0;
        for (const auto& [pawn, other] : {std::pair<Entity, Entity>{a, b}, std::pair<Entity, Entity>{b, a}}) {
            if (!reg.valid(pawn) || !reg.all_of<Social>(pawn)) {
                continue;
            }
            // A harem woman's lovin counts for less (sneed 2026-12-04: half the mood and opinion).
            const bool share = rules_.harems && female(pawn) && inHarem(pawn);
            Social& social = reg.get<Social>(pawn);
            Slave* slave = concubine ? reg.try_get<Slave>(pawn) : nullptr;
            if (slave != nullptr) {
                // A concubine: a smaller lift, and it thinks no better of the other, but for the few who grow attached.
                if (slave->attached < 0) {
                    slave->attached = unit(pawn, kLovinSaltAttached) < static_cast<double>(rules_.concubineAttachedShare) ? 1 : 0;
                }
                thought(pawn, rules_.concubineThought);
                if (slave->attached == 1) {
                    addMemory(pawn, other, rules_.lovinLabel, rules_.lovinOpinion, rules_.lovinOpinionDays, 1);
                }
            } else {
                thought(pawn, share && !rules_.lovinHaremThought.empty() ? rules_.lovinHaremThought : rules_.lovinThought);
                addMemory(pawn, other, rules_.lovinLabel, rules_.lovinOpinion * (share ? rules_.haremShare : 1.0f), rules_.lovinOpinionDays, 1);
            }
            if (libido(pawn) >= 0.0f) {  // the protagonist has none to spend
                social.libido = std::max(0.0f, social.libido - lovinDrop(pawn));
            }
            if (!concubine) {  // a harem's turns and jealousy are between partners only
                social.lastLovin = now;
                if (male(other)) {
                    social.lastManLovin = now;
                }
            }
            // The pause before the next: the curve over its age with a spread (Box-Muller on two hash rolls).
            const double u1 = std::max(1.0e-9, unit(pawn, index == 0 ? kLovinSaltGapA : kLovinSaltGapB));
            const double u2 = unit(other, index == 0 ? kLovinSaltGapB : kLovinSaltGapA);
            const double normal = std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
            const double hours = std::max(static_cast<double>(rules_.lovinIntervalMin),
                                          static_cast<double>(lovinIntervalHours(pawn)) + normal * rules_.lovinIntervalSpread);
            social.nextLovin = now + static_cast<int64_t>(std::llround(hours * static_cast<double>(kSecondsPerHour)));
            ++index;
        }
        ++stats_.lovins;
        stats_.concubines += concubine ? 1 : 0;
    }
    if (concubine) {
        endConcubine(a);
    }
    push(EventType::Lovin, a, b, done ? "done" : "interrupted", done ? 1 : 0, 0.0f);
}

void SocialSystem::stepLovin(int64_t now, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();

    // Lovin under way: it ends when its time is up, or early if either gets up, leaves the bed, is hurt or is gone.
    for (const Entity pawn : pawns) {
        const Lovin* lovin = reg.try_get<Lovin>(pawn);
        if (lovin == nullptr) {
            continue;
        }
        const Entity other = lovin->partner;
        if (other == kNoEntity) {
            // Self-lovin: alone in its bed until the time is up.
            int64_t down = 0;
            const bool still = lovinBed(pawn, down) != kNoEntity && things_.spawned(pawn) && !health_.incapacitated(pawn) &&
                               !reg.all_of<PlayerControl>(pawn);
            if (now >= lovin->until || !still) {
                endLovin(pawn, kNoEntity, now >= lovin->until && still);
            }
            continue;
        }
        const Lovin* theirs = reg.valid(other) ? reg.try_get<Lovin>(other) : nullptr;
        if (theirs == nullptr || theirs->partner != pawn) {
            endLovin(pawn, other, false);
            continue;
        }
        if (other < pawn) {
            continue;  // the pair is looked at once, from its lower id
        }
        if (now >= lovin->until) {
            endLovin(pawn, other, true);
            continue;
        }
        int64_t downA = 0;
        int64_t downB = 0;
        const Entity bed = lovinBed(pawn, downA);
        const bool still = bed != kNoEntity && bed == lovinBed(other, downB) && things_.spawned(pawn) && things_.spawned(other) &&
                           !health_.incapacitated(pawn) && !health_.incapacitated(other) && !reg.all_of<PlayerControl>(pawn) &&
                           !reg.all_of<PlayerControl>(other);
        if (!still) {
            endLovin(pawn, other, false);
        }
    }

    stepConcubines(now, pawns);

    // Who lies in which bed now.
    struct InBed {
        Entity pawn;
        Entity bed;
        int64_t down;
    };
    std::vector<InBed> lying;
    for (const Entity pawn : pawns) {
        int64_t down = 0;
        const Entity bed = lovinBed(pawn, down);
        if (bed != kNoEntity) {
            lying.push_back(InBed{pawn, bed, down});
        }
    }
    const int64_t window = static_cast<int64_t>(std::llround(static_cast<double>(rules_.lovinWindowMinutes) * 60.0));

    // Two partners newly lying in one bed, both free for it and one of them wanting it: lovin starts.
    for (size_t i = 0; i < lying.size(); ++i) {
        for (size_t j = i + 1; j < lying.size(); ++j) {
            const Entity pawn = lying[i].pawn;
            const Entity other = lying[j].pawn;
            const bool visit = visiting(pawn, other);
            if (lying[i].bed != lying[j].bed || !(visit || mates(pawn, other)) || !reg.all_of<Social>(other)) {
                continue;
            }
            if (!lovinReady(pawn, now) || !lovinReady(other, now)) {
                continue;
            }
            // A visit was agreed on beforehand; partners need to have just lain down, one of them wanting it.
            if (!visit && (now - std::max(lying[i].down, lying[j].down) > window || !(lovinWanted(pawn) || lovinWanted(other)))) {
                continue;
            }
            const Entity first = std::min(pawn, other);
            const Entity second = std::max(pawn, other);
            const double share = unit(first, kLovinSaltLength);
            const double minutes = rules_.lovinMinMinutes + share * (rules_.lovinMaxMinutes - rules_.lovinMinMinutes);
            const int64_t until = now + std::max<int64_t>(60, static_cast<int64_t>(std::llround(minutes * 60.0)));
            const LovinPose pose = static_cast<LovinPose>(std::min(2, static_cast<int>(unit(first, kLovinSaltPose) * 3.0)));
            reg.emplace_or_replace<Lovin>(first, Lovin{second, now, until, pose});
            reg.emplace_or_replace<Lovin>(second, Lovin{first, now, until, pose});
            push(EventType::Lovin, first, second, "started", 1, static_cast<float>(until - now));
        }
    }

    // Self-lovin (sneed 2026-12-04): a pawn with no lover or spouse, just in bed, with libido over the mark that night.
    for (const InBed& in : lying) {
        const Entity pawn = in.pawn;
        if (!single(pawn) || reg.any_of<Lovin, ConcubineVisit>(pawn) || now - in.down > window || !lovinReady(pawn, now) ||
            reg.get<Social>(pawn).libido <= rules_.selfLovinAbove) {
            continue;
        }
        const int64_t until = now + static_cast<int64_t>(std::llround(static_cast<double>(rules_.selfLovinSeconds)));
        reg.emplace_or_replace<Lovin>(pawn, Lovin{kNoEntity, now, until, LovinPose::Alone});
        push(EventType::Lovin, pawn, kNoEntity, "self started", 1, static_cast<float>(until - now));
    }
}

// ---- Concubines (sneed 2026-12-24, docs/design/lovin.md "Concubines") ------------------------------

// A real, known age of 18 or more. Unlike isAdult, a pawn without a record of its age never passes.
bool SocialSystem::ofAge(Entity pawn) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    return colonist != nullptr && colonist->age >= std::max(18, rules_.adultAge);
}

bool SocialSystem::concubineSlave(Entity slave) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(slave) && reg.all_of<Slave, Social, Worker, Position>(slave) && !reg.all_of<Prisoner>(slave) && ofAge(slave) && female(slave);
}

bool SocialSystem::concubineOwner(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Social, Worker, Position>(pawn) && !reg.any_of<Slave, Prisoner>(pawn) && ofAge(pawn) && takesPart(pawn);
}

bool SocialSystem::visiting(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    const ConcubineVisit* mine = reg.valid(a) ? reg.try_get<ConcubineVisit>(a) : nullptr;
    const ConcubineVisit* theirs = reg.valid(b) ? reg.try_get<ConcubineVisit>(b) : nullptr;
    return mine != nullptr && theirs != nullptr && mine->other == b && theirs->other == a;
}

std::string SocialSystem::concubineReason(Entity pawn, Entity slave, Entity* bed) const {
    const entt::registry& reg = things_.registry();
    if (!concubineSlave(slave) || pawn == slave) {
        return "only an adult woman who is a slave can be a concubine";
    }
    if (!concubineOwner(pawn)) {
        return "only an adult free colonist can take a concubine";
    }
    if (!reg.get<Slave>(slave).concubine) {
        return "you have forbidden it for this slave";
    }
    for (const Entity e : {pawn, slave}) {
        std::string why;
        if (!jobs_.takesOrders(e, why)) {
            return why;
        }
        if (!things_.spawned(e) || health_.incapacitated(e)) {
            return e == slave ? "the slave is not well enough" : "they are not well enough";
        }
        const Job& job = reg.get<Worker>(e).job;
        if (reg.any_of<Fighter, PlayerControl, Lovin, ConcubineVisit, KissDate>(e) || job.type == JobType::Party) {
            return e == slave ? "the slave is busy" : "they are drafted or busy";
        }
        const float level = libido(e);
        if (level >= 0.0f && level < rules_.libidoWilling) {
            return e == slave ? "the slave has no libido left now" : "they have no libido left now";
        }
        if (!lovinReady(e, time_.seconds)) {
            return e == slave ? "the slave needs a rest first" : "they need a rest first";
        }
    }
    const Entity found = jobs_.visitBed(pawn, slave);
    if (found == kNoEntity) {
        return "there is no double bed free that both can reach";
    }
    if (bed != nullptr) {
        *bed = found;
    }
    return std::string();
}

bool SocialSystem::startConcubine(Entity pawn, Entity slave, std::string& error) {
    entt::registry& reg = things_.registry();
    Entity bed = kNoEntity;
    error = concubineReason(pawn, slave, &bed);
    if (!error.empty()) {
        return false;
    }
    bool guests[2] = {false, false};
    if (!jobs_.startBedVisit(pawn, bed, guests[0], error)) {
        return false;
    }
    if (!jobs_.startBedVisit(slave, bed, guests[1], error)) {
        jobs_.endBedVisit(pawn, bed, guests[0]);
        return false;
    }
    const int64_t until = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.concubineWaitHours) * static_cast<double>(kSecondsPerHour)));
    reg.emplace_or_replace<ConcubineVisit>(pawn, ConcubineVisit{slave, bed, until, guests[0], false});
    reg.emplace_or_replace<ConcubineVisit>(slave, ConcubineVisit{pawn, bed, until, guests[1], true});
    return true;
}

// Over, for the pawn and the other: whoever was a guest gets up and gives the bed back.
void SocialSystem::endConcubine(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Entity other = reg.get<ConcubineVisit>(pawn).other;
    for (const Entity e : {pawn, other}) {
        if (const ConcubineVisit* visit = reg.valid(e) ? reg.try_get<ConcubineVisit>(e) : nullptr) {
            const ConcubineVisit was = *visit;
            reg.remove<ConcubineVisit>(e);
            jobs_.endBedVisit(e, was.bed, was.guest);
        }
    }
}

void SocialSystem::stepConcubines(int64_t now, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();

    // Visits under way: called off when either is gone, up again or freed, or it takes too long.
    for (const Entity pawn : pawns) {
        const ConcubineVisit* visit = reg.try_get<ConcubineVisit>(pawn);
        if (visit == nullptr || reg.all_of<Lovin>(pawn)) {
            continue;
        }
        const Entity other = visit->other;
        const Entity bed = visit->bed;
        const auto coming = [&](Entity e) {
            const Worker* worker = reg.try_get<Worker>(e);
            return things_.spawned(e) && worker != nullptr && worker->job.type == JobType::LayDown && worker->job.thing == bed &&
                   !health_.incapacitated(e) && !reg.any_of<PlayerControl, Fighter>(e);
        };
        const Entity slave = visit->slave ? pawn : other;
        if (now >= visit->until || !visiting(pawn, other) || !coming(pawn) || !coming(other) || !concubineSlave(slave) || jobs_.emergencyNow()) {
            endConcubine(pawn);
        }
    }

    // Seeking: a colonist with libido over its mark, just in bed or with time on its hands. Those with no partner first.
    if (jobs_.emergencyNow()) {
        return;
    }
    std::vector<Entity> slaves;
    for (const Entity pawn : pawns) {
        if (concubineSlave(pawn)) {
            slaves.push_back(pawn);
        }
    }
    if (slaves.empty()) {
        return;
    }
    const int64_t window = static_cast<int64_t>(std::llround(static_cast<double>(rules_.lovinWindowMinutes) * 60.0));
    const auto atLeisure = [&](Entity e) {
        const Job& job = reg.get<Worker>(e).job;
        int64_t down = 0;
        if (jobIsLyingDown(job)) {
            return lovinBed(e, down) != kNoEntity && now - down <= window;  // still awake
        }
        return !job.forced && (job.type == JobType::None || job.type == JobType::Wait || job.type == JobType::Recreate) &&
               jobs_.scheduledNow(e) != ScheduleKind::Work;
    };
    for (const bool alone : {true, false}) {
        const float mark = alone ? rules_.concubineSeekSingle : rules_.concubineSeekPartnered;
        for (const Entity pawn : pawns) {
            if ((now + static_cast<int64_t>(entt::to_integral(pawn))) % kConcubineEvery != 0 || libido(pawn) <= mark || single(pawn) != alone ||
                !concubineOwner(pawn) || !lovinReady(pawn, now) || !atLeisure(pawn)) {
                continue;
            }
            Entity best = kNoEntity;
            float bestOpinion = 0.0f;
            for (const Entity slave : slaves) {
                const Job& job = reg.get<Worker>(slave).job;
                int64_t down = 0;
                const bool asleep = lovinBed(slave, down) != kNoEntity && now - down > window;  // nobody is woken for it
                if (asleep || job.forced || (!rules_.harems && !attractedTo(pawn, slave))) {
                    continue;
                }
                const float likes = opinion(pawn, slave);
                if ((best == kNoEntity || likes > bestOpinion) && concubineReason(pawn, slave).empty()) {
                    best = slave;
                    bestOpinion = likes;
                }
            }
            std::string ignored;
            if (best != kNoEntity) {
                startConcubine(pawn, best, ignored);
            }
        }
    }
}

// ---- Libido and harems (sneed 2026-12-04) ---------------------------------------------------------

bool SocialSystem::female(Entity pawn) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    return colonist != nullptr && colonist->female;
}

bool SocialSystem::male(Entity pawn) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    return colonist != nullptr && !colonist->female;
}

std::vector<Entity> SocialSystem::partners(Entity pawn) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    const Social* social = reg.valid(pawn) ? reg.try_get<Social>(pawn) : nullptr;
    if (social == nullptr) {
        return out;
    }
    for (const Bond& bond : social->bonds) {
        if ((bond.kind == BondKind::Lover || bond.kind == BondKind::Spouse) && reg.valid(bond.other)) {
            out.push_back(bond.other);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool SocialSystem::mates(Entity a, Entity b) const {
    const Bond* bond = bondBetween(a, b);
    return bond != nullptr && (bond->kind == BondKind::Lover || bond->kind == BondKind::Spouse);
}

Entity SocialSystem::maleMate(Entity woman) const {
    for (const Entity other : partners(woman)) {
        if (male(other)) {
            return other;
        }
    }
    return kNoEntity;
}

int SocialSystem::femaleMates(Entity man) const {
    int count = 0;
    for (const Entity other : partners(man)) {
        count += female(other) ? 1 : 0;
    }
    return count;
}

Entity SocialSystem::haremMan(Entity pawn) const {
    if (!rules_.harems) {
        return kNoEntity;
    }
    const Entity man = male(pawn) ? pawn : (female(pawn) ? maleMate(pawn) : kNoEntity);
    return man != kNoEntity && femaleMates(man) >= 2 ? man : kNoEntity;
}

bool SocialSystem::inHarem(Entity pawn) const {
    return haremMan(pawn) != kNoEntity;
}

// Harems: a woman who takes a second man cheats on the first; nothing else is cheating. Otherwise any partner is.
bool SocialSystem::cheats(Entity initiator, Entity recipient) const {
    if (!rules_.harems) {
        return !single(initiator);
    }
    if (!female(initiator) || !male(recipient)) {
        return false;
    }
    const Entity man = maleMate(initiator);
    return man != kNoEntity && man != recipient;
}

// Whether the one asked may say yes: single; with harems, a man always may and a woman unless a man asks her and she
// has a man already.
bool SocialSystem::recipientFree(Entity initiator, Entity recipient) const {
    if (!rules_.harems) {
        return single(recipient);
    }
    if (female(recipient) && male(initiator)) {
        const Entity man = maleMate(recipient);
        return man == kNoEntity || man == initiator;
    }
    return true;
}

float SocialSystem::libido(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Social* social = reg.valid(pawn) ? reg.try_get<Social>(pawn) : nullptr;
    const Colonist* colonist = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    // The protagonist has no libido need (sneed 2026-12-07): no bar, never frustrated, never wants lovin.
    if (social == nullptr || colonist == nullptr || colonist->age < rules_.adultAge || colonist->protagonist) {
        return -1.0f;
    }
    return social->libido;
}

bool SocialSystem::sexuallyFrustrated(Entity pawn) const {
    return libido(pawn) >= 0.9999f;
}

// It wants lovin: libido over its mark (women 40%, a harem's man 20%, other men anything over 0).
bool SocialSystem::lovinWanted(Entity pawn) const {
    const float level = libido(pawn);
    const float mark = female(pawn) ? rules_.libidoWantsWoman : (inHarem(pawn) ? rules_.libidoWantsHaremMan : rules_.libidoWantsMan);
    return level >= rules_.libidoWilling && level > mark;
}

float SocialSystem::lovinDrop(Entity pawn) const {
    if (rules_.harems && inHarem(pawn)) {
        return rules_.libidoDropHarem;
    }
    return female(pawn) ? rules_.libidoDropWoman : rules_.libidoDropMan;
}

void SocialSystem::countGenders(const std::vector<Entity>& pawns) {
    adultWomen_ = 0;
    adultMen_ = 0;
    for (const Entity pawn : pawns) {
        if (!takesPart(pawn) || libido(pawn) < 0.0f) {
            continue;
        }
        (female(pawn) ? adultWomen_ : adultMen_) += 1;
    }
}

// Libido fills in `libidoDays` (not while it is being spent).
void SocialSystem::stepLibido(const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    const float rate = 1.0f / (rules_.libidoDays * static_cast<float>(kSecondsPerDay));
    for (const Entity pawn : pawns) {
        if (!takesPart(pawn) || libido(pawn) < 0.0f || reg.all_of<Lovin>(pawn)) {
            continue;
        }
        Social& social = reg.get<Social>(pawn);
        social.libido = std::min(1.0f, social.libido + rate);
    }
}

bool SocialSystem::haremJealous(Entity pawn) const {
    if (!female(pawn)) {
        return false;
    }
    const Entity man = haremMan(pawn);
    if (man == kNoEntity || !things_.spawned(man)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Social& his = reg.get<Social>(man);
    const Social& hers = reg.get<Social>(pawn);
    return his.lastLovin >= 0 && his.lastLovin > hers.lastManLovin;
}

// Whom the pawn beds with tonight. A night runs noon to noon, so a pawn who goes to bed after midnight counts the same
// night as one who went at ten.
Entity SocialSystem::bedmateTonight(Entity pawn) const {
    if (!rules_.harems) {
        return partner(pawn);
    }
    const auto onMap = [&](Entity e) { return takesPart(e) && things_.spawned(e); };
    const int64_t since = time_.seconds - 12 * kSecondsPerHour;
    const int64_t night = since >= 0 ? since / kSecondsPerDay : -((-since + kSecondsPerDay - 1) / kSecondsPerDay);
    const auto tonightOf = [&](Entity man) {
        std::vector<Entity> women;
        for (const Entity other : partners(man)) {
            if (female(other)) {
                women.push_back(other);
            }
        }
        const size_t n = women.size();
        const size_t start = static_cast<size_t>(((night % static_cast<int64_t>(n)) + static_cast<int64_t>(n)) % static_cast<int64_t>(n));
        for (size_t k = 0; k < n; ++k) {
            const Entity woman = women[(start + k) % n];
            if (onMap(woman)) {
                return woman;  // skips anyone away, down or gone
            }
        }
        return kNoEntity;
    };
    if (male(pawn)) {
        return inHarem(pawn) ? tonightOf(pawn) : partner(pawn);
    }
    const Entity man = maleMate(pawn);
    if (man == kNoEntity) {
        return partner(pawn);
    }
    if (!inHarem(man) || tonightOf(man) == pawn) {
        return man;
    }
    // Not her night: a woman partner who is not with her man tonight either, if she has one.
    for (const Entity other : partners(pawn)) {
        if (!female(other)) {
            continue;
        }
        const Entity hers = maleMate(other);
        if (hers == kNoEntity || !inHarem(hers) || tonightOf(hers) != other) {
            return other;
        }
    }
    return kNoEntity;
}

// Tonight's woman takes the place in the man's bed of whoever had it; that one takes tonight's woman's own bed (or none:
// she finds one, the man's room first). Nothing moves while either of them is lying down.
void SocialSystem::rotateHaremBeds(Entity pawn) {
    if (!rules_.harems) {
        return;
    }
    entt::registry& reg = things_.registry();
    const Entity man = haremMan(pawn);
    if (man == kNoEntity) {
        return;
    }
    const Entity tonight = bedmateTonight(man);
    const Entity his = jobs_.bedOf(man);
    if (tonight == kNoEntity || his == kNoEntity || !reg.all_of<Bed>(his)) {
        return;
    }
    std::vector<Entity>& owners = reg.get<Bed>(his).owners;
    if (std::find(owners.begin(), owners.end(), tonight) != owners.end()) {
        return;
    }
    const auto lying = [&](Entity e) {
        const Worker* worker = reg.try_get<Worker>(e);
        return worker != nullptr && jobIsLyingDown(worker->job);
    };
    Entity last = kNoEntity;
    for (const Entity owner : owners) {
        if (owner != man && mates(man, owner)) {
            last = owner;
            break;
        }
    }
    if (last == kNoEntity || lying(last) || lying(tonight)) {
        return;  // a free place: tonight's woman moves in as any partner does (JobSystem::findBed)
    }
    const Entity hers = jobs_.bedOf(tonight);
    if (hers != kNoEntity && reg.all_of<Bed>(hers)) {
        std::vector<Entity>& other = reg.get<Bed>(hers).owners;
        std::replace(other.begin(), other.end(), tonight, last);
    }
    std::replace(owners.begin(), owners.end(), last, tonight);
}

// ---- Kisses -----------------------------------------------------------------------------------------

bool SocialSystem::kissing(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<KissDate>(pawn);
}

// The asker walks to the free cell beside the other (nearest first, straight sides before corners); the other waits.
void SocialSystem::startKiss(Entity initiator, Entity recipient, const SocialInteraction&) {
    entt::registry& reg = things_.registry();
    if (reg.all_of<KissDate>(initiator) || reg.all_of<KissDate>(recipient)) {
        return;
    }
    const Position& pa = reg.get<Position>(initiator);
    const Position& pb = reg.get<Position>(recipient);
    const CellPos at = cellOf(pb);
    CellPos stand = cellOf(pa);
    float best = -1.0f;
    for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
        const CellPos c{at.x + dx, at.y + dy, at.level};
        if (!jobs_.partyCellOk(initiator, c)) {
            continue;
        }
        const float ex = static_cast<float>(c.x) + 0.5f - pa.x;
        const float ey = static_cast<float>(c.y) + 0.5f - pa.y;
        const float d = ex * ex + ey * ey;
        if (best < 0.0f || d < best) {
            best = d;
            stand = c;
        }
    }
    if (best < 0.0f) {
        return;  // nowhere to stand beside them
    }
    const int64_t until = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.kissWalkSeconds)));
    std::string error;
    const int64_t partyUntil = until + static_cast<int64_t>(std::llround(static_cast<double>(rules_.kissSeconds))) + 1;
    if (!jobs_.startParty(initiator, stand, partyUntil, 0.0f, error) || !jobs_.startParty(recipient, at, partyUntil, 0.0f, error)) {
        jobs_.interrupt(initiator, "no kiss");
        return;
    }
    reg.emplace_or_replace<KissDate>(initiator, KissDate{recipient, until, false, true});
    reg.emplace_or_replace<KissDate>(recipient, KissDate{initiator, until, false, false});
}

void SocialSystem::endKiss(Entity a, Entity b) {
    entt::registry& reg = things_.registry();
    for (const Entity pawn : {a, b}) {
        if (reg.valid(pawn) && reg.all_of<KissDate>(pawn)) {
            reg.remove<KissDate>(pawn);
            const Worker* worker = reg.try_get<Worker>(pawn);
            if (worker != nullptr && worker->job.type == JobType::Party) {
                jobs_.interrupt(pawn, "kissed");
            }
        }
    }
}

// Once the two stand side by side they step to `kissGap` apart, face each other and kiss (Talking shows Kiss).
void SocialSystem::stepKisses(int64_t now, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    for (const Entity pawn : pawns) {
        const KissDate* date = reg.try_get<KissDate>(pawn);
        if (date == nullptr || !date->walker) {
            continue;
        }
        const Entity other = date->other;
        const KissDate* theirs = reg.valid(other) ? reg.try_get<KissDate>(other) : nullptr;
        const Worker* mine = reg.try_get<Worker>(pawn);
        const Worker* yours = reg.valid(other) ? reg.try_get<Worker>(other) : nullptr;
        const bool still = theirs != nullptr && theirs->other == pawn && things_.spawned(pawn) && things_.spawned(other) &&
                           !health_.incapacitated(pawn) && !health_.incapacitated(other) && mine != nullptr &&
                           yours != nullptr && mine->job.type == JobType::Party && yours->job.type == JobType::Party &&
                           !reg.all_of<PlayerControl>(pawn) && !reg.all_of<PlayerControl>(other);
        if (!still || now >= date->until) {
            endKiss(pawn, other);
            continue;
        }
        Position& pa = reg.get<Position>(pawn);
        Position& pb = reg.get<Position>(other);
        const float dx = pb.x - pa.x;
        const float dy = pb.y - pa.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (date->kissing) {
            // Held still and facing each other while it lasts (a walk's leftover speed would turn them away).
            if (d > 1.0e-3f) {
                for (const auto& [who, sign] : {std::pair<Entity, float>{pawn, 1.0f}, std::pair<Entity, float>{other, -1.0f}}) {
                    if (Mover* mover = reg.try_get<Mover>(who)) {
                        mover->vx = 0.0f;
                        mover->vy = 0.0f;
                    }
                    if (Posture* posture = reg.try_get<Posture>(who)) {
                        posture->facingX = sign * dx / d;
                        posture->facingY = sign * dy / d;
                    }
                }
            }
            continue;
        }
        if (pa.level != pb.level || d > 1.8f || d < 1.0e-3f) {  // side by side (bodies keep about a metre at cell centres)
            continue;
        }
        // Each steps half the way in, to `kissGap` apart, and turns to the other.
        const float ux = dx / d;
        const float uy = dy / d;
        const float step = std::max(0.0f, (d - rules_.kissGap) * 0.5f);
        pa.x += ux * step;
        pa.y += uy * step;
        pb.x -= ux * step;
        pb.y -= uy * step;
        for (const Entity who : {pawn, other}) {
            if (Mover* mover = reg.try_get<Mover>(who)) {
                mover->vx = 0.0f;
                mover->vy = 0.0f;
            }
        }
        if (Posture* posture = reg.try_get<Posture>(pawn)) {
            posture->facingX = ux;
            posture->facingY = uy;
        }
        if (Posture* posture = reg.try_get<Posture>(other)) {
            posture->facingX = -ux;
            posture->facingY = -uy;
        }
        const int64_t until = now + static_cast<int64_t>(std::llround(static_cast<double>(rules_.kissSeconds)));
        reg.get<KissDate>(pawn).kissing = true;
        reg.get<KissDate>(pawn).until = until;
        reg.get<KissDate>(other).kissing = true;
        reg.get<KissDate>(other).until = until;
        const SocialInteraction* kiss = rules_.find(rules_.kissInteraction);
        if (kiss != nullptr) {
            reg.emplace_or_replace<Talking>(pawn, Talking{kiss->def, other, until, true, true});
            reg.emplace_or_replace<Talking>(other, Talking{kiss->def, pawn, until, false, true});
        }
        ++stats_.kisses;
        push(EventType::Interaction, pawn, other, "Kissing", 1, 0.0f);
    }
}

}  // namespace colony
