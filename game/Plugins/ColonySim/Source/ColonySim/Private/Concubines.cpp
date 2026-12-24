// Concubines (docs/design/concubines.md): a companionship two free adults both choose. One asks, the other answers for
// itself, each says yes or no anew every night, and either ends it whenever it likes. The player can suggest an ask or an
// end; the answer is never the player's (but for their own character).

#include "ColonySim/Social.h"

#include "ColonySim/Attendants.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

constexpr int kConcubineLeastAge = 18;  // no data file can lower it
constexpr uint64_t kConcubineSaltNight = 0x434F4E4355424E54ULL;

}  // namespace

bool SocialSystem::freePerson(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!takesPart(pawn) || reg.any_of<Slave, Prisoner, ArrestOrder>(pawn)) {
        return false;
    }
    const Faction* faction = reg.try_get<Faction>(pawn);
    return faction == nullptr || faction->id == kPlayerFaction;
}

bool SocialSystem::equalStanding(Entity a, Entity b) const {
    if (freePerson(a) && freePerson(b)) {
        return true;
    }
    const entt::registry& reg = things_.registry();
    return takesPart(a) && takesPart(b) && reg.all_of<Slave>(a) && reg.all_of<Slave>(b) && !reg.any_of<Prisoner, ArrestOrder>(a) &&
           !reg.any_of<Prisoner, ArrestOrder>(b);
}

bool SocialSystem::freeAdult(Entity pawn) const {
    if (!freePerson(pawn)) {
        return false;
    }
    const Colonist* colonist = things_.registry().try_get<Colonist>(pawn);
    return colonist != nullptr && colonist->age >= std::max(kConcubineLeastAge, rules_.adultAge);
}

bool SocialSystem::soundMind(Entity pawn) const {
    if (health_.incapacitated(pawn)) {
        return false;
    }
    if (const MentalBreaker* breaker = things_.registry().try_get<MentalBreaker>(pawn); breaker != nullptr && breaker->active) {
        return false;
    }
    return std::none_of(highs_.begin(), highs_.end(), [&](DefId high) { return health_.environmentSeverity(pawn, high) > 0.0f; });
}

// What stands in the way of the ask whatever the two may want, or null.
const char* SocialSystem::concubineBar(Entity asker, Entity other) const {
    if (!rules_.concubines) {
        return "there are no concubines in this game";
    }
    if (asker == other || !freeAdult(asker) || !freeAdult(other)) {
        return "both must be free adults of the colony";
    }
    if (!female(asker) && !female(other)) {
        return "a concubine is a woman";
    }
    if (mates(asker, other)) {
        return "they are together already";
    }
    if (!attractedTo(asker, other) || !attractedTo(other, asker)) {
        return "they are not attracted to each other";
    }
    // The colony's rule for couples (lovin.md "Harems"): a woman has one man, and any women; a man any number of women.
    for (const auto& [woman, man] : {std::pair<Entity, Entity>{asker, other}, std::pair<Entity, Entity>{other, asker}}) {
        if (female(woman) && male(man) && maleMate(woman) != kNoEntity) {
            return "she has a man already";
        }
    }
    if (!soundMind(asker) || !soundMind(other)) {
        return "one of them is not in a clear state of mind";
    }
    const entt::registry& reg = things_.registry();
    if (reg.get<Social>(asker).nextAsk > time_.seconds || reg.get<Social>(other).nextAsk > time_.seconds) {
        return "one of them had this question answered with no not long ago";
    }
    return nullptr;
}

// Whether the pawn itself would like it. The player speaks for their own character.
bool SocialSystem::concubineWilling(Entity pawn, Entity other) const {
    if (mindIsPlayersOwn(things_.registry(), pawn)) {
        return true;
    }
    const SocialInteraction* ask = rules_.find(rules_.concubineInteraction);
    return ask != nullptr && libido(pawn) >= rules_.concubineMinLibido && (!ask->hasMinOpinion || opinion(pawn, other) >= ask->minOpinion);
}

float SocialSystem::concubineChance(Entity decider, Entity other) const {
    const SocialInteraction* ask = rules_.find(rules_.concubineInteraction);
    if (ask == nullptr || concubineBar(other, decider) != nullptr || !concubineWilling(decider, other)) {
        return 0.0f;
    }
    if (mindIsPlayersOwn(things_.registry(), decider)) {
        return 1.0f;
    }
    // Its opinion of the asker, how good-looking it finds them, and its libido (as likely at half as the base says).
    const float liking = 1.0f + opinion(decider, other) / rules_.romanceOpinionScale;
    const float looks = 1.0f + traitOpinion(other) / rules_.romanceOpinionScale;
    return std::clamp(ask->successBase * liking * looks * (0.5f + libido(decider)), 0.0f, 0.95f);
}

std::string SocialSystem::concubineReason(Entity asker, Entity other) const {
    if (const char* bar = concubineBar(asker, other)) {
        return bar;
    }
    if (!concubineWilling(asker, other)) {
        return "doesn't want to ask";
    }
    if (!canTalk(asker) || !canTalk(other)) {
        return "they can't talk now";
    }
    return std::string();
}

bool SocialSystem::suggestConcubine(Entity asker, Entity other, std::string& error) {
    error = concubineReason(asker, other);
    if (!error.empty()) {
        return false;
    }
    const int64_t until = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.concubineWalkMinutes) * 60.0));
    things_.registry().emplace_or_replace<ConcubineAsk>(asker, ConcubineAsk{other, until, time_.seconds});
    return true;
}

bool SocialSystem::endConcubine(Entity a, Entity b, std::string& error) {
    if (!concubines(a, b)) {
        error = "they are not concubine and partner";
        return false;
    }
    dropConcubine(a, b);
    return true;
}

// Over, with nothing held against anyone. The one who moved into the other's bed looks for its own again.
void SocialSystem::dropConcubine(Entity a, Entity b) {
    entt::registry& reg = things_.registry();
    if (reg.valid(a) && reg.valid(b) && reg.all_of<Lovin>(a) && reg.get<Lovin>(a).partner == b) {
        endLovin(a, b, false);
    }
    dropBond(a, b, BondKind::Concubine);
    ++stats_.concubineEnds;
    const Entity bed = reg.valid(a) && reg.valid(b) ? jobs_.bedOf(a) : kNoEntity;
    if (bed != kNoEntity && bed == jobs_.bedOf(b)) {
        std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
        const auto last = std::find_if(owners.rbegin(), owners.rend(), [&](Entity e) { return e == a || e == b; });
        const Entity leaver = *last;
        owners.erase(std::next(last).base());
        const Worker* worker = reg.try_get<Worker>(leaver);
        if (worker != nullptr && jobIsLyingDown(worker->job)) {
            jobs_.interrupt(leaver, "moving out");
        }
    }
    push(EventType::BondChanged, a, b, "ConcubineEnded", 0, 0.0f);
}

bool SocialSystem::isConcubine(Entity pawn) const {
    if (!female(pawn) || !freeAdult(pawn)) {
        return false;
    }
    if (things_.registry().all_of<ConcubineRole>(pawn)) {
        return true;
    }
    const std::vector<Entity> others = partners(pawn);
    return std::any_of(others.begin(), others.end(), [&](Entity other) { return concubines(pawn, other); });
}

// Whether the pawn says yes to `other` tonight: its own libido, opinion and mind, then one roll that holds all night.
bool SocialSystem::concubineTonight(Entity pawn, Entity other) const {
    if (!freeAdult(pawn) || !soundMind(pawn)) {
        return false;
    }
    if (mindIsPlayersOwn(things_.registry(), pawn)) {
        return true;
    }
    if (libido(pawn) < rules_.concubineLovinMinLibido || opinion(pawn, other) < rules_.concubineLovinMinOpinion) {
        return false;
    }
    const uint64_t h = seed_ ^ kConcubineSaltNight ^ (static_cast<uint64_t>(nightNow()) * 0x9E3779B97F4A7C15ULL) ^
                       (static_cast<uint64_t>(entt::to_integral(pawn)) * 0xC2B2AE3D27D4EB4FULL) ^
                       (static_cast<uint64_t>(entt::to_integral(other)) * 0x165667B19E3779F9ULL);
    return static_cast<double>(splitMix64(h) >> 11) / 9007199254740992.0 < static_cast<double>(rules_.concubineLovinYes);
}

void SocialSystem::stepConcubines(int64_t now, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    // It holds only between free people: one who is enslaved, held or leaves the colony is bound by nothing.
    for (const Entity pawn : pawns) {
        for (const Entity other : partners(pawn)) {
            if (concubines(pawn, other) && !(freePerson(pawn) && freePerson(other))) {
                dropConcubine(pawn, other);
            }
        }
    }
    // Suggested asks: over to the other, then the question.
    for (const Entity pawn : pawns) {
        const ConcubineAsk* found = reg.try_get<ConcubineAsk>(pawn);
        if (found == nullptr) {
            continue;
        }
        const ConcubineAsk ask = *found;
        const auto stop = [&] {
            reg.remove<ConcubineAsk>(pawn);
            const Worker* worker = reg.try_get<Worker>(pawn);
            if (worker != nullptr && worker->job.type == JobType::Party) {
                jobs_.interrupt(pawn, "asked");
            }
        };
        if (now >= ask.until || !reg.valid(ask.other) || !concubineReason(pawn, ask.other).empty()) {
            stop();
            continue;
        }
        const Position& from = reg.get<Position>(pawn);
        const Position& to = reg.get<Position>(ask.other);
        if (inEarshot(pawn, ask.other)) {
            stop();
            const Entity other = ask.other;
            std::string error;
            if (interact(pawn, other, rules_.concubineInteraction, -1, error) && !concubines(pawn, other)) {
                push(EventType::Interaction, pawn, other, "ConcubineDeclined", 0, 0.0f);  // the player hears the answer
            }
            continue;
        }
        if (now < ask.nextMove) {
            continue;
        }
        // To the nearest free cell beside the other.
        const CellPos at = cellOf(to);
        CellPos stand = at;
        float best = -1.0f;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos c{at.x + dx, at.y + dy, at.level};
                if ((dx == 0 && dy == 0) || !jobs_.partyCellOk(pawn, c)) {
                    continue;
                }
                const float ex = static_cast<float>(c.x) + 0.5f - from.x;
                const float ey = static_cast<float>(c.y) + 0.5f - from.y;
                if (best < 0.0f || ex * ex + ey * ey < best) {
                    best = ex * ex + ey * ey;
                    stand = c;
                }
            }
        }
        std::string error;
        if (best < 0.0f || !jobs_.startParty(pawn, stand, ask.until, 0.0f, error)) {
            stop();
            continue;
        }
        reg.get<ConcubineAsk>(pawn).nextMove = now + static_cast<int64_t>(std::llround(static_cast<double>(rules_.concubineRewalkSeconds)));
    }
}

}  // namespace colony
