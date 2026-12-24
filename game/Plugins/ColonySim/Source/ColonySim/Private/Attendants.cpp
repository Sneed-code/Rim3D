#include "ColonySim/Attendants.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Random.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

float attFloat(const Def& def, const std::string& path, float fallback) {
    return static_cast<float>(def.number(path.c_str(), fallback));
}

int64_t attSeconds(float amount, int64_t unitSeconds) {
    return static_cast<int64_t>(std::llround(static_cast<double>(amount) * static_cast<double>(unitSeconds)));
}

}  // namespace

AttendantRules AttendantRules::read(const DefDatabase& defs) {
    AttendantRules r;
    const Def* def = defs.find("Rules", "AttendantRules");
    if (def == nullptr) {
        return r;
    }
    r.present = true;
    r.workType = def->text("workType", r.workType);
    r.acceptBase = attFloat(*def, "accept.base", r.acceptBase);
    r.acceptMood = attFloat(*def, "accept.mood", r.acceptMood);
    r.acceptOpinion = attFloat(*def, "accept.opinion", r.acceptOpinion);
    r.minMood = attFloat(*def, "accept.minMood", r.minMood);
    for (size_t i = 0; i < def->count("accept.traits"); ++i) {
        const std::string at = "accept.traits." + std::to_string(i);
        r.traits.emplace_back(def->text((at + ".trait").c_str()), attFloat(*def, at + ".add", 0.0f));
    }
    r.askAgainDays = attFloat(*def, "accept.askAgainDays", r.askAgainDays);
    r.quitMood = attFloat(*def, "quit.mood", r.quitMood);
    r.quitDays = std::max(0.01f, attFloat(*def, "quit.days", r.quitDays));
    r.qualityBase = attFloat(*def, "quality.base", r.qualityBase);
    r.qualityPerLevel = attFloat(*def, "quality.perLevel", r.qualityPerLevel);
    r.visitHours = attFloat(*def, "visitHours", r.visitHours);
    r.liftHours = attFloat(*def, "liftHours", r.liftHours);
    r.minOpinion = attFloat(*def, "minOpinion", r.minOpinion);
    r.opinion = attFloat(*def, "opinion.offset", r.opinion);
    r.opinionDays = attFloat(*def, "opinion.days", r.opinionDays);
    r.opinionLabel = def->text("opinion.label", r.opinionLabel);
    r.xp = attFloat(*def, "socialXp", r.xp);
    r.seatRange = attFloat(*def, "seatRange", r.seatRange);
    r.sitRange = attFloat(*def, "sitRange", r.sitRange);
    r.inviteSeconds = attFloat(*def, "inviteSeconds", r.inviteSeconds);
    for (size_t i = 0; i < def->count("thoughts"); ++i) {
        const std::string at = "thoughts." + std::to_string(i);
        r.thoughts.emplace_back(attFloat(*def, at + ".from", 0.0f), def->text((at + ".thought").c_str()));
    }
    const MotionBook motions = MotionBook::read(defs);
    for (size_t i = 0; i < def->count("services"); ++i) {
        const std::string at = "services." + std::to_string(i);
        AttendantService s;
        s.name = def->text((at + ".interaction").c_str());
        s.talk = defs.idOf("Interactions", s.name);
        s.seconds = std::max<int64_t>(1, def->integer((at + ".seconds").c_str(), s.seconds));
        s.moodBelow = attFloat(*def, at + ".moodBelow", s.moodBelow);
        s.restBelow = attFloat(*def, at + ".restBelow", s.restBelow);
        s.atWork = def->flag((at + ".atWork").c_str());
        s.rest = attFloat(*def, at + ".rest", s.rest);
        s.joy = attFloat(*def, at + ".joy", s.joy);
        s.workSpeed = attFloat(*def, at + ".workSpeed", s.workSpeed);
        s.liftHours = attFloat(*def, at + ".liftHours", s.liftHours);
        s.steadyLift = def->flag((at + ".steadyLift").c_str());
        s.everyDays = attFloat(*def, at + ".everyDays", s.everyDays);
        for (size_t k = 0; k < def->count((at + ".seats").c_str()); ++k) {
            const std::string name = def->textAt((at + ".seats").c_str(), k);
            const bool ownBed = name == "ownBed";
            AttendantSeat seat;
            seat.kind = ownBed ? DefId{} : defs.idOf("Things", name);
            if (!ownBed && !seat.kind.valid()) {
                continue;
            }
            // Only where the two have a motion for it: a bed or table counts once its clips are there.
            for (const int side : {0, 1}) {
                const WorkMotion* motion = motions.pair(s.talk, seat.kind, ownBed, side == 1 ? 1 : -1);
                seat.sides[side] = motion != nullptr;
            }
            if (seat.sides[0] || seat.sides[1]) {
                s.seats.push_back(seat);
            }
        }
        s.sits = def->flag((at + ".sits").c_str());
        s.casual = def->flag((at + ".casual").c_str());
        s.quality = attFloat(*def, at + ".quality", s.quality);
        s.minOpinion = attFloat(*def, at + ".minOpinion", s.minOpinion);
        s.seatRange = attFloat(*def, at + ".seatRange", s.seatRange);
        if (s.talk.valid()) {
            r.services.push_back(std::move(s));
        }
    }
    return r;
}

AttendantSystem::AttendantSystem(Things& things, SocialSystem& social, HealthSystem& health, MoodSystem& mood, JobSystem& jobs,
                                 const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things),
      social_(social),
      health_(health),
      mood_(mood),
      jobs_(jobs),
      time_(time),
      seed_(seed),
      rules_(AttendantRules::read(defs)) {}

double AttendantSystem::unit(Entity pawn, uint64_t salt) const {
    const uint64_t h = seed_ ^ (static_cast<uint64_t>(time_.seconds) * 0x9E3779B97F4A7C15ULL) ^
                       (static_cast<uint64_t>(entt::to_integral(pawn)) * 0xC2B2AE3D27D4EB4FULL) ^ (salt * 0x165667B19E3779F9ULL);
    return static_cast<double>(splitMix64(h) >> 11) / 9007199254740992.0;
}

bool AttendantSystem::hasRole(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<ConcubineRole>(pawn);
}

std::string AttendantSystem::offerReason(Entity pawn) const {
    if (!rules_.present) {
        return "there is no such role in this game";
    }
    if (!social_.freeAdult(pawn)) {
        return "only a free adult of the colony can take the role";
    }
    const entt::registry& reg = things_.registry();
    if (!reg.get<Colonist>(pawn).female) {
        return "the role is for women";
    }
    if (hasRole(pawn)) {
        return "she has the role already";
    }
    if (!things_.spawned(pawn) || !social_.soundMind(pawn)) {
        return "she is in no state to answer";
    }
    const RoleAnswer* answer = reg.try_get<RoleAnswer>(pawn);
    if (answer != nullptr && answer->nextOffer > time_.seconds) {
        return "she said no not long ago";
    }
    return std::string();
}

float AttendantSystem::acceptChance(Entity pawn) const {
    if (!offerReason(pawn).empty()) {
        return 0.0f;
    }
    const entt::registry& reg = things_.registry();
    if (mindIsPlayersOwn(reg, pawn)) {
        return 1.0f;  // the player's own character: the player is the one who answers
    }
    const Mood* mood = reg.try_get<Mood>(pawn);
    const float level = mood != nullptr ? mood->level : 50.0f;
    if (level < rules_.minMood) {
        return 0.0f;
    }
    // What she thinks of the colony: of the free people in it, on average.
    float sum = 0.0f;
    int others = 0;
    for (const Entity other : reg.view<const Social>()) {
        if (other != pawn && social_.freePerson(other)) {
            sum += social_.opinion(pawn, other);
            ++others;
        }
    }
    const float liking = others > 0 ? sum / static_cast<float>(others) / 100.0f : 0.0f;
    float chance = rules_.acceptBase + (level / 100.0f - 0.5f) * rules_.acceptMood + liking * rules_.acceptOpinion;
    for (const TraitRecord& record : reg.get<Colonist>(pawn).traits) {
        for (const auto& [trait, add] : rules_.traits) {
            chance += record.def == trait ? add : 0.0f;
        }
    }
    return std::clamp(chance, 0.0f, 0.95f);
}

void AttendantSystem::setRole(Entity pawn, bool on, const char* message) {
    entt::registry& reg = things_.registry();
    if (on) {
        reg.emplace_or_replace<ConcubineRole>(pawn, ConcubineRole{time_.seconds});
        reg.remove<RoleAnswer>(pawn);
    } else {
        reg.remove<ConcubineRole>(pawn);
        reg.emplace_or_replace<RoleAnswer>(pawn, RoleAnswer{time_.seconds + attSeconds(rules_.askAgainDays, kSecondsPerDay)});
        const Worker* worker = reg.try_get<Worker>(pawn);
        if (worker != nullptr && worker->job.type == JobType::Attend) {
            jobs_.interrupt(pawn, "gave up the role");
        }
    }
    jobs_.setWorkAllowed(pawn, rules_.workType, on);
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::Interaction;
        e.thing = pawn;
        e.message = message;
        e.count = on ? 1 : 0;
        events_->push_back(std::move(e));
    }
}

bool AttendantSystem::offer(Entity pawn, std::string& error) {
    error = offerReason(pawn);
    if (!error.empty()) {
        return false;
    }
    const float chance = acceptChance(pawn);
    const bool yes = chance >= 1.0f || unit(pawn, 0x524F4C45ULL) < static_cast<double>(chance);
    setRole(pawn, yes, yes ? "RoleTaken" : "RoleDeclined");
    return true;
}

bool AttendantSystem::giveUp(Entity pawn, std::string& error) {
    if (!hasRole(pawn)) {
        error = "she doesn't have the role";
        return false;
    }
    setRole(pawn, false, "RoleGivenUp");
    return true;
}

// Somebody who can be looked after: another free adult of the colony, about and unhurt, and neither minds the other.
bool AttendantSystem::clientOk(Entity attendant, Entity client, float minOpinion) const {
    const entt::registry& reg = things_.registry();
    if (client == attendant || !social_.freeAdult(client) || !things_.spawned(client) || health_.incapacitated(client) ||
        !reg.all_of<Worker, Needs>(client) || reg.any_of<Fighter, PlayerControl, SocialFight, KissDate, Lovin>(client)) {
        return false;
    }
    return social_.opinion(client, attendant) >= minOpinion && social_.opinion(attendant, client) >= minOpinion;
}

int AttendantSystem::casualFor(Entity giver, Entity client) const {
    const entt::registry& reg = things_.registry();
    if (hasRole(giver) || !social_.freeAdult(giver) || !reg.all_of<Worker>(giver) || reg.any_of<Fighter, PlayerControl, SocialFight, KissDate, Lovin>(giver)) {
        return -1;
    }
    const auto idle = [&reg](Entity pawn) {
        const JobType doing = reg.get<Worker>(pawn).job.type;
        return doing == JobType::None || doing == JobType::Wait || doing == JobType::Recreate;
    };
    for (size_t i = 0; i < rules_.services.size(); ++i) {
        const AttendantService& s = rules_.services[i];
        if (!s.casual || s.seats.empty() || !clientOk(giver, client, std::max(rules_.minOpinion, s.minOpinion))) {
            continue;
        }
        const Attended* last = reg.try_get<Attended>(client);
        const bool due = last == nullptr || (last->nextMassage <= time_.seconds && last->until <= time_.seconds);
        return due && idle(giver) && idle(client) ? static_cast<int>(i) : -1;
    }
    return -1;
}

int AttendantSystem::serviceFor(Entity attendant, Entity client) const {
    if (!hasRole(attendant) || !clientOk(attendant, client, rules_.minOpinion)) {
        return -1;
    }
    const entt::registry& reg = things_.registry();
    const Attended* last = reg.try_get<Attended>(client);
    if (last != nullptr && last->nextVisit > time_.seconds) {
        return -1;
    }
    const Job& job = reg.get<Worker>(client).job;
    const bool free = job.type == JobType::None || job.type == JobType::Wait || job.type == JobType::Recreate;
    const bool busy = !free && !jobIsLyingDown(job) && job.type != JobType::Party && job.type != JobType::Attend && jobs_.atItsPlace(client);
    if (!free && !busy) {
        return -1;  // on its way somewhere, or in bed
    }
    const Mood* mood = reg.try_get<Mood>(client);
    const float rest = reg.get<Needs>(client).rest;
    std::vector<int> any;
    for (size_t i = 0; i < rules_.services.size(); ++i) {
        const AttendantService& s = rules_.services[i];
        if (s.casual || (busy && !s.atWork)) {
            continue;
        }
        if (s.everyDays > 0.0f) {
            if (last == nullptr || last->nextMassage <= time_.seconds) {
                return static_cast<int>(i);
            }
            continue;
        }
        if (s.moodBelow < 0.0f && s.restBelow < 0.0f) {
            any.push_back(static_cast<int>(i));
        } else if ((s.moodBelow >= 0.0f && mood != nullptr && mood->level < s.moodBelow) || (s.restBelow >= 0.0f && rest < s.restBelow)) {
            return static_cast<int>(i);
        }
    }
    if (any.empty()) {
        return -1;
    }
    // Something different each day and for each person.
    const uint64_t pick = splitMix64(seed_ ^ static_cast<uint64_t>(entt::to_integral(client)) * 0xC2B2AE3D27D4EB4FULL ^
                                     static_cast<uint64_t>(time_.seconds / kSecondsPerDay));
    return any[static_cast<size_t>(pick % any.size())];
}

bool AttendantSystem::stillWanted(Entity attendant, Entity client, int service) const {
    if (service < 0 || static_cast<size_t>(service) >= rules_.services.size() || !things_.registry().valid(client)) {
        return false;
    }
    const AttendantService& s = rules_.services[static_cast<size_t>(service)];
    return (s.casual ? social_.freeAdult(attendant) : hasRole(attendant)) && clientOk(attendant, client, std::max(rules_.minOpinion, s.minOpinion)) &&
           !jobIsLyingDown(things_.registry().get<Worker>(client).job);
}

float AttendantSystem::quality(Entity attendant) const {
    return rules_.qualityBase + rules_.qualityPerLevel * static_cast<float>(std::max(0, jobs_.skillLevel(attendant, "Social")));
}

void AttendantSystem::finish(Entity attendant, Entity client, int service) {
    entt::registry& reg = things_.registry();
    const AttendantService& s = rules_.services[static_cast<size_t>(service)];
    const float q = quality(attendant) * s.quality;
    const int64_t now = time_.seconds;
    Needs& needs = reg.get<Needs>(client);
    needs.rest = std::min(1.0f, needs.rest + s.rest * q);
    if (Joy* joy = reg.try_get<Joy>(client)) {
        joy->level = std::min(1.0f, joy->level + s.joy * q);
    }
    Attended& a = reg.get_or_emplace<Attended>(client);
    a.nextVisit = now + attSeconds(rules_.visitHours, kSecondsPerHour);
    if (s.everyDays > 0.0f) {
        a.nextMassage = now + attSeconds(s.everyDays, kSecondsPerDay);
    }
    const float lift = 1.0f + s.workSpeed * (s.steadyLift ? 1.0f : q);
    if (a.until <= now || lift >= a.workSpeed) {
        a.workSpeed = lift;
        a.until = now + attSeconds(s.liftHours >= 0.0f ? s.liftHours : rules_.liftHours, kSecondsPerHour);
    }
    std::string trigger;
    for (const auto& [from, thought] : rules_.thoughts) {
        if (q >= from) {
            trigger = thought;
        }
    }
    if (!trigger.empty()) {
        mood_.remember(client, trigger, now);
    }
    social_.remember(client, attendant, rules_.opinionLabel, rules_.opinion, rules_.opinionDays);
}

float AttendantSystem::workSpeedFactor(Entity pawn) const {
    const Attended* a = things_.registry().try_get<Attended>(pawn);
    return a != nullptr && a->until > time_.seconds ? a->workSpeed : 1.0f;
}

void AttendantSystem::step(int64_t now) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> holders(reg.view<ConcubineRole>().begin(), reg.view<ConcubineRole>().end());
    std::sort(holders.begin(), holders.end());
    for (const Entity pawn : holders) {
        if (!social_.freeAdult(pawn)) {
            setRole(pawn, false, "RoleEnded");  // dead, enslaved or held: it was never more than her own choice
            continue;
        }
        const Mood* mood = reg.try_get<Mood>(pawn);
        if (mood != nullptr && mood->level < rules_.quitMood && !mindIsPlayersOwn(reg, pawn) &&
            unit(pawn, 0x51554954ULL) < 1.0 / (static_cast<double>(rules_.quitDays) * static_cast<double>(kSecondsPerDay))) {
            setRole(pawn, false, "RoleGivenUp");
        }
    }
    if (now % kSecondsPerHour == 0) {
        std::vector<Entity> over;
        for (const auto [pawn, a] : reg.view<const Attended>().each()) {
            if (a.until <= now && a.nextVisit <= now && a.nextMassage <= now) {
                over.push_back(pawn);
            }
        }
        for (const Entity pawn : over) {
            reg.remove<Attended>(pawn);
        }
    }
}

void AttendantSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const ConcubineRole* role = reg.try_get<ConcubineRole>(e)) {
        h.add(role->since);
    }
    if (const RoleAnswer* answer = reg.try_get<RoleAnswer>(e)) {
        h.add(answer->nextOffer);
    }
    if (const Attended* a = reg.try_get<Attended>(e)) {
        h.add(a->nextVisit);
        h.add(a->until);
        h.add(a->workSpeed);
        h.add(a->nextMassage);
    }
}

}  // namespace colony
