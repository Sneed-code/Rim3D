#include "ColonySim/Social.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float socFloat(const Def& def, const char* path, float fallback) {
    return static_cast<float>(def.number(path, fallback));
}

// The trait degree's def path ("degreeDatas.N") for a colonist's trait, or empty.
std::string socDegreePath(const Def& trait, int degree) {
    const size_t degrees = trait.count("degreeDatas");
    for (size_t i = 0; i < degrees; ++i) {
        const std::string path = "degreeDatas." + std::to_string(i);
        if (trait.integer((path + ".degree").c_str(), 0) == degree) {
            return path;
        }
    }
    return std::string();
}

// The trigger of a Thoughts def named by an Interactions or Bonds field, or empty.
std::string socTrigger(const DefDatabase& defs, const std::string& thought) {
    if (thought.empty()) {
        return std::string();
    }
    const Def* def = defs.find("Thoughts", thought);
    if (def == nullptr) {
        return std::string();
    }
    const std::string trigger = def->text("trigger");
    return trigger.empty() ? thought : trigger;
}

double socUnit(uint64_t h) {
    return static_cast<double>(splitMix64(h) >> 11) / 9007199254740992.0;
}

uint64_t socId(Entity e) {
    return static_cast<uint64_t>(entt::to_integral(e));
}

}  // namespace

const char* const kSocOrientationNames[4] = {"straight", "gay", "bisexual", "asexual"};

const char* bondKindName(BondKind kind) {
    switch (kind) {
        case BondKind::Lover: return "Lover";
        case BondKind::Spouse: return "Spouse";
        case BondKind::ExLover: return "ExLover";
        case BondKind::ExSpouse: return "ExSpouse";
        case BondKind::Concubine: return "Concubine";
    }
    return "?";
}

// ---- Rules ----------------------------------------------------------------------------------

SocialRules SocialRules::read(const DefDatabase& defs) {
    SocialRules r;
    const Def* rules = defs.find("Rules", "SocialRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    r.friendOpinion = socFloat(*rules, "friendOpinion", r.friendOpinion);
    r.rivalOpinion = socFloat(*rules, "rivalOpinion", r.rivalOpinion);
    r.meanHours = std::max(0.01f, socFloat(*rules, "interactionMeanHours", r.meanHours));
    r.maxDistance = socFloat(*rules, "maxDistance", r.maxDistance);
    r.opinionMin = socFloat(*rules, "opinionMin", r.opinionMin);
    r.opinionMax = socFloat(*rules, "opinionMax", r.opinionMax);
    r.defaultXp = socFloat(*rules, "socialSkillXpPerInteraction", r.defaultXp);
    r.minGapMinutes = socFloat(*rules, "minGapMinutes", r.minGapMinutes);
    r.talkShowSeconds = std::max(0.0f, socFloat(*rules, "talkShowSeconds", r.talkShowSeconds));
    r.tableChatMeanMinutes = std::max(0.01f, socFloat(*rules, "tableChatMeanMinutes", r.tableChatMeanMinutes));
    r.compatibilityMax = socFloat(*rules, "compatibilityMax", r.compatibilityMax);
    r.stackLimit = std::max(1, static_cast<int>(rules->integer("stackLimit", r.stackLimit)));
    r.kindWordsMoodBelow = socFloat(*rules, "kindWordsMoodBelow", r.kindWordsMoodBelow);
    r.romanceOpinionScale = std::max(1.0f, socFloat(*rules, "romanceOpinionScale", r.romanceOpinionScale));
    r.adultAge = std::max(kAdultAge, static_cast<int>(rules->integer("adultAge", r.adultAge)));
    r.fightChance = socFloat(*rules, "fightChance", r.fightChance);
    r.fightPain = socFloat(*rules, "fightPain", r.fightPain);
    r.fightBloodLoss = socFloat(*rules, "fightBloodLoss", r.fightBloodLoss);
    r.fightMaxMinutes = socFloat(*rules, "fightMaxMinutes", r.fightMaxMinutes);
    r.fightWalkEvery = std::max(1.0f, socFloat(*rules, "fightWalkEvery", r.fightWalkEvery));
    r.skillOpinionPerLevel = socFloat(*rules, "skillOpinionPerLevel", r.skillOpinionPerLevel);
    r.skillRomancePerLevel = socFloat(*rules, "skillRomancePerLevel", r.skillRomancePerLevel);
    r.cheatWeightFactor = socFloat(*rules, "cheatWeightFactor", r.cheatWeightFactor);
    r.cheatPartnerBelow = socFloat(*rules, "cheatPartnerBelow", r.cheatPartnerBelow);
    r.cheatedLabel = rules->text("cheated.label", r.cheatedLabel);
    r.cheatedOffset = socFloat(*rules, "cheated.offset", r.cheatedOffset);
    r.cheatedDays = socFloat(*rules, "cheated.days", r.cheatedDays);
    r.tookPartnerLabel = rules->text("tookPartner.label", r.tookPartnerLabel);
    r.tookPartnerOffset = socFloat(*rules, "tookPartner.offset", r.tookPartnerOffset);
    r.tookPartnerDays = socFloat(*rules, "tookPartner.days", r.tookPartnerDays);
    r.jealousFightChance = socFloat(*rules, "jealousFightChance", r.jealousFightChance);
    r.cheatedThought = socTrigger(defs, rules->text("cheatedThought"));
    r.weddingGuestThought = socTrigger(defs, rules->text("weddingGuestThought"));
    r.weddingPartyThought = socTrigger(defs, rules->text("weddingPartyThought"));
    r.partyMinutes = std::max(1.0f, socFloat(*rules, "partyMinutes", r.partyMinutes));
    r.partyJoyPerHour = socFloat(*rules, "partyJoyPerHour", r.partyJoyPerHour);
    r.partyMaxDistance = socFloat(*rules, "partyMaxDistance", r.partyMaxDistance);
    r.witnessRadius = socFloat(*rules, "witnessRadius", r.witnessRadius);
    r.witnessThought = socTrigger(defs, rules->text("witnessThought"));
    for (int i = 0; i < 4; ++i) {
        const std::string key = std::string("orientation.") + kSocOrientationNames[i];
        r.orientationWeights[i] = std::max(0.0f, socFloat(*rules, key.c_str(), r.orientationWeights[i]));
    }
    r.lovinThought = socTrigger(defs, rules->text("lovin.thought"));
    r.lovinLabel = rules->text("lovin.label", r.lovinLabel);
    r.lovinOpinion = socFloat(*rules, "lovin.opinion", r.lovinOpinion);
    r.lovinOpinionDays = socFloat(*rules, "lovin.opinionDays", r.lovinOpinionDays);
    r.lovinWindowMinutes = std::max(1.0f, socFloat(*rules, "lovin.windowMinutes", r.lovinWindowMinutes));
    r.lovinMinMinutes = std::max(1.0f, socFloat(*rules, "lovin.minMinutes", r.lovinMinMinutes));
    r.lovinMaxMinutes = std::max(r.lovinMinMinutes, socFloat(*rules, "lovin.maxMinutes", r.lovinMaxMinutes));
    if (rules->count("lovin.intervalAges") > 0 && rules->count("lovin.intervalAges") == rules->count("lovin.intervalHours")) {
        r.lovinIntervalHours.clear();
        for (size_t i = 0; i < rules->count("lovin.intervalAges"); ++i) {
            r.lovinIntervalHours.emplace_back(static_cast<float>(rules->numberAt("lovin.intervalAges", i)),
                                              static_cast<float>(rules->numberAt("lovin.intervalHours", i)));
        }
    }
    r.lovinIntervalSpread = std::max(0.0f, socFloat(*rules, "lovin.intervalSpread", r.lovinIntervalSpread));
    r.lovinIntervalMin = std::max(0.01f, socFloat(*rules, "lovin.intervalMin", r.lovinIntervalMin));
    r.harems = rules->flag("harems.on", r.harems);
    r.womanForWomanWeight = std::max(0.0f, socFloat(*rules, "harems.womanForWomanWeight", r.womanForWomanWeight));
    r.haremWeightFactor = std::max(0.0f, socFloat(*rules, "harems.addPartnerWeight", r.haremWeightFactor));
    r.haremShare = std::clamp(socFloat(*rules, "harems.share", r.haremShare), 0.0f, 1.0f);
    r.lovinHaremThought = socTrigger(defs, rules->text("harems.lovinThought"));
    r.marriedHaremThought = socTrigger(defs, rules->text("harems.marriedThought"));
    r.weddingPartyHaremThought = socTrigger(defs, rules->text("harems.weddingPartyThought"));
    r.concubines = rules->flag("concubines.on", r.concubines);
    r.concubineInteraction = rules->text("concubines.interaction", r.concubineInteraction);
    r.concubineMinLibido = socFloat(*rules, "concubines.minLibido", r.concubineMinLibido);
    r.concubinePartneredWeight = std::max(0.0f, socFloat(*rules, "concubines.partneredWeight", r.concubinePartneredWeight));
    r.concubineRetryDays = std::max(0.0f, socFloat(*rules, "concubines.retryDays", r.concubineRetryDays));
    r.concubineWalkMinutes = std::max(1.0f, socFloat(*rules, "concubines.walkMinutes", r.concubineWalkMinutes));
    r.concubineRewalkSeconds = std::max(1.0f, socFloat(*rules, "concubines.rewalkSeconds", r.concubineRewalkSeconds));
    r.concubineRecharge = std::max(0.0f, socFloat(*rules, "concubines.libidoRecharge", r.concubineRecharge));
    r.concubineReserve = std::max(0.01f, socFloat(*rules, "concubines.libidoReserve", r.concubineReserve));
    r.concubineLovinMinLibido = socFloat(*rules, "concubines.lovinMinLibido", r.concubineLovinMinLibido);
    r.concubineLovinMinOpinion = socFloat(*rules, "concubines.lovinMinOpinion", r.concubineLovinMinOpinion);
    r.concubineLovinYes = std::clamp(socFloat(*rules, "concubines.lovinYes", r.concubineLovinYes), 0.0f, 1.0f);
    r.libidoDays = std::max(0.01f, socFloat(*rules, "libido.days", r.libidoDays));
    r.libidoStart = std::clamp(socFloat(*rules, "libido.start", r.libidoStart), 0.0f, 1.0f);
    r.libidoDropWoman = socFloat(*rules, "libido.dropWoman", r.libidoDropWoman);
    r.libidoDropMan = socFloat(*rules, "libido.dropMan", r.libidoDropMan);
    r.libidoDropHarem = socFloat(*rules, "libido.dropHarem", r.libidoDropHarem);
    r.libidoWantsWoman = socFloat(*rules, "libido.wantsWoman", r.libidoWantsWoman);
    r.libidoWantsMan = socFloat(*rules, "libido.wantsMan", r.libidoWantsMan);
    r.libidoWantsHaremMan = socFloat(*rules, "libido.wantsHaremMan", r.libidoWantsHaremMan);
    r.libidoWilling = std::max(0.0f, socFloat(*rules, "libido.willingFrom", r.libidoWilling));
    r.selfLovinAbove = socFloat(*rules, "libido.selfLovinAbove", r.selfLovinAbove);
    r.selfLovinSeconds = std::max(1.0f, socFloat(*rules, "libido.selfLovinSeconds", r.selfLovinSeconds));
    r.selfLovinDrop = socFloat(*rules, "libido.selfLovinDrop", r.selfLovinDrop);
    r.kissInteraction = rules->text("kiss.interaction", r.kissInteraction);
    r.kissWalkSeconds = std::max(1.0f, socFloat(*rules, "kiss.walkSeconds", r.kissWalkSeconds));
    r.kissSeconds = std::max(1.0f, socFloat(*rules, "kiss.seconds", r.kissSeconds));
    r.kissGap = std::max(0.2f, socFloat(*rules, "kiss.gap", r.kissGap));
    r.fightLabel = rules->text("fight.label", r.fightLabel);
    r.fightOffset = socFloat(*rules, "fight.offset", r.fightOffset);
    r.fightDays = socFloat(*rules, "fight.days", r.fightDays);

    for (int i = 0; i < kBondKinds; ++i) {
        if (const Def* bond = defs.find("Bonds", bondKindName(static_cast<BondKind>(i)))) {
            r.bondOpinion[i] = socFloat(*bond, "opinionOffset", r.bondOpinion[i]);
        }
    }
    const auto death = [&](const char* bond) {
        const Def* def = defs.find("Bonds", bond);
        return def != nullptr ? socTrigger(defs, def->text("deathThought")) : std::string();
    };
    r.spouseDeath = death("Spouse");
    r.loverDeath = death("Lover");
    r.concubineDeath = death("Concubine");
    r.friendDeath = death("Friend");
    r.rivalDeath = death("Rival");

    for (const DefId id : defs.idsOfKind("Interactions")) {
        const Def& def = defs.get(id);
        SocialInteraction i;
        i.def = id;
        i.defName = def.defName();
        i.weight = socFloat(def, "selectionWeight", 1.0f);
        i.opinionLabel = def.text("recipientOpinion.label");
        i.opinionOffset = socFloat(def, "recipientOpinion.offset", 0.0f);
        i.opinionDays = socFloat(def, "recipientOpinion.days", 0.0f);
        i.stackLimit = static_cast<int>(def.integer("recipientOpinion.stackLimit", 0));
        i.xp = socFloat(def, "socialXp", 0.0f);
        i.showSeconds = std::max(0.0f, socFloat(def, "showSeconds", 0.0f));
        i.initiatorTrigger = socTrigger(defs, def.text("initiatorThought"));
        i.recipientTrigger = socTrigger(defs, def.text("recipientThought"));
        i.hasMinOpinion = def.has("minOpinion");
        i.minOpinion = socFloat(def, "minOpinion", 0.0f);
        i.hasMaxOpinion = def.has("maxOpinion");
        i.maxOpinion = socFloat(def, "maxOpinion", 0.0f);
        i.bond = def.text("bond");
        i.endsConcubine = def.text("ends") == "Concubine";
        i.massage = def.flag("massage");
        i.successBase = socFloat(def, "successBase", 1.0f);
        for (size_t k = 0; k < def.count("requires"); ++k) {
            const std::string need = def.textAt("requires", k);
            i.requiresAdult = i.requiresAdult || need == "adult";
            i.requiresSingleOrOpen = i.requiresSingleOrOpen || need == "single-or-open";
            i.requiresLover = i.requiresLover || need == "lover";
            i.requiresPartner = i.requiresPartner || need == "partner";
            i.requiresConcubine = i.requiresConcubine || need == "concubine";
        }
        i.rejectedTrigger = socTrigger(defs, def.text("rejectedThought"));
        i.acceptedTrigger = socTrigger(defs, def.text("acceptedThought"));
        r.interactions.push_back(std::move(i));
    }
    return r;
}

const SocialInteraction* SocialRules::find(const std::string& defName) const {
    for (const SocialInteraction& i : interactions) {
        if (i.defName == defName) {
            return &i;
        }
    }
    return nullptr;
}

// ---- Setup and questions --------------------------------------------------------------------

SocialSystem::SocialSystem(Things& things, Rooms& rooms, HealthSystem& health, MeleeSystem& melee, MoodSystem& mood,
                           JobSystem& jobs, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things),
      rooms_(rooms),
      health_(health),
      melee_(melee),
      mood_(mood),
      jobs_(jobs),
      defs_(defs),
      time_(time),
      seed_(seed),
      rules_(SocialRules::read(defs)) {
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.has("drug.high") && def.text("drug.category", "Social") != "Medical") {
            const DefId high = defs.idOf("Hediffs", def.text("drug.high"));
            if (high.valid() && std::find(highs_.begin(), highs_.end(), high) == highs_.end()) {
                highs_.push_back(high);
            }
        }
    }
}

double SocialSystem::unit(Entity pawn, uint64_t salt) const {
    return socUnit(seed_ ^ (static_cast<uint64_t>(time_.seconds) * 0x9E3779B97F4A7C15ULL) ^
                   (socId(pawn) * 0xC2B2AE3D27D4EB4FULL) ^ (salt * 0x165667B19E3779F9ULL));
}

bool SocialSystem::hasTrait(Entity pawn, const char* trait) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    if (colonist == nullptr) {
        return false;
    }
    for (const TraitRecord& record : colonist->traits) {
        if (record.def == trait) {
            return true;
        }
    }
    return false;
}

bool SocialSystem::isAdult(Entity pawn) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    return colonist == nullptr || colonist->age >= rules_.adultAge;
}

// What everyone thinks of this pawn because of what it is: its traits' `opinionOfMe`.
float SocialSystem::traitOpinion(Entity of) const {
    const Colonist* colonist = things_.registry().valid(of) ? things_.registry().try_get<Colonist>(of) : nullptr;
    float total = 0.0f;
    if (colonist == nullptr) {
        return total;
    }
    for (const TraitRecord& record : colonist->traits) {
        if (const Def* trait = defs_.find("Traits", record.def)) {
            const std::string path = socDegreePath(*trait, record.degree);
            if (!path.empty()) {
                total += socFloat(*trait, (path + ".opinionOfMe").c_str(), 0.0f);
            }
        }
    }
    return total;
}

// How the talker's traits change an interaction's weight (SocialRules.traitWeights.<Trait>.<Interaction>).
float SocialSystem::traitWeight(Entity pawn, const std::string& interaction) const {
    const Colonist* colonist = things_.registry().valid(pawn) ? things_.registry().try_get<Colonist>(pawn) : nullptr;
    const Def* rules = defs_.find("Rules", "SocialRules");
    float factor = 1.0f;
    if (colonist == nullptr || rules == nullptr) {
        return factor;
    }
    for (const TraitRecord& record : colonist->traits) {
        const std::string path = "traitWeights." + record.def + "." + interaction;
        if (rules->has(path.c_str())) {
            factor *= socFloat(*rules, path.c_str(), 1.0f);
        }
    }
    return factor;
}

// Two strangers' liking for each other: the same both ways, from a hash of the pair.
float SocialSystem::compatibility(Entity a, Entity b) const {
    const uint64_t lo = std::min(socId(a), socId(b));
    const uint64_t hi = std::max(socId(a), socId(b));
    const double u = socUnit(seed_ ^ splitMix64(lo * 0x9E3779B97F4A7C15ULL ^ hi * 0xC2B2AE3D27D4EB4FULL));
    return static_cast<float>(u * 2.0 - 1.0) * rules_.compatibilityMax;
}

std::vector<OpinionLine> SocialSystem::opinionLines(Entity pawn, Entity other) const {
    std::vector<OpinionLine> lines;
    const entt::registry& reg = things_.registry();
    const Social* social = reg.valid(pawn) ? reg.try_get<Social>(pawn) : nullptr;
    if (social == nullptr || pawn == other || !reg.valid(other)) {
        return lines;
    }
    lines.push_back(OpinionLine{"compatibility", compatibility(pawn, other)});
    if (const float traits = traitOpinion(other); traits != 0.0f) {
        lines.push_back(OpinionLine{"what they are like", traits});
    }
    for (const Bond& bond : social->bonds) {
        if (bond.other == other) {
            lines.push_back(OpinionLine{bondKindName(bond.kind), rules_.bondOpinion[static_cast<int>(bond.kind)]});
        }
    }
    for (const OpinionMemory& m : social->memories) {
        if (m.other == other && m.expires > time_.seconds) {
            lines.push_back(OpinionLine{m.label, m.offset});
        }
    }
    return lines;
}

float SocialSystem::opinion(Entity pawn, Entity other) const {
    float total = 0.0f;
    for (const OpinionLine& line : opinionLines(pawn, other)) {
        total += line.offset;
    }
    return std::clamp(total, rules_.opinionMin, rules_.opinionMax);
}

bool SocialSystem::friends(Entity a, Entity b) const {
    return a != b && opinion(a, b) >= rules_.friendOpinion && opinion(b, a) >= rules_.friendOpinion;
}

bool SocialSystem::rival(Entity pawn, Entity other) const {
    return pawn != other && things_.registry().valid(pawn) && things_.registry().all_of<Social>(pawn) &&
           opinion(pawn, other) <= rules_.rivalOpinion;
}

const Bond* SocialSystem::bondBetween(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    const Social* social = reg.valid(a) ? reg.try_get<Social>(a) : nullptr;
    if (social == nullptr) {
        return nullptr;
    }
    for (const Bond& bond : social->bonds) {
        if (bond.other == b) {
            return &bond;
        }
    }
    return nullptr;
}

Entity SocialSystem::partner(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Social* social = reg.valid(pawn) ? reg.try_get<Social>(pawn) : nullptr;
    if (social == nullptr) {
        return kNoEntity;
    }
    Entity lover = kNoEntity;
    Entity concubine = kNoEntity;
    for (const Bond& bond : social->bonds) {
        if (bond.kind == BondKind::Spouse && reg.valid(bond.other)) {
            return bond.other;
        }
        if (bond.kind == BondKind::Lover && reg.valid(bond.other)) {
            lover = bond.other;
        }
        if (bond.kind == BondKind::Concubine && reg.valid(bond.other)) {
            concubine = bond.other;
        }
    }
    return lover != kNoEntity ? lover : concubine;
}

float SocialRules::showSeconds(DefId interaction) const {
    for (const SocialInteraction& i : interactions) {
        if (i.def == interaction && i.showSeconds > 0.0f) {
            return i.showSeconds;
        }
    }
    return talkShowSeconds;
}

const Talking* SocialSystem::talking(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Talking* t = reg.valid(pawn) ? reg.try_get<Talking>(pawn) : nullptr;
    return t != nullptr && time_.seconds < t->until ? t : nullptr;
}

bool SocialSystem::fighting(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<SocialFight>(pawn);
}

bool SocialSystem::single(Entity pawn) const {
    const Social* social = things_.registry().try_get<Social>(pawn);
    if (social == nullptr) {
        return false;
    }
    for (const Bond& bond : social->bonds) {
        if (bond.kind == BondKind::Lover || bond.kind == BondKind::Spouse || bond.kind == BondKind::Concubine) {
            return false;
        }
    }
    return true;
}

// A living colonist of the player's side that has a social life.
bool SocialSystem::takesPart(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Social>(pawn)) {
        return false;
    }
    const Health* health = reg.try_get<Health>(pawn);
    return health == nullptr || !health->dead;
}

// Awake, on its feet, on the map, and not busy fighting for the colony, under the player's hand or in a fight.
bool SocialSystem::canTalk(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!takesPart(pawn) || !things_.spawned(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    if (reg.all_of<Fighter>(pawn) || reg.all_of<PlayerControl>(pawn) || reg.all_of<SocialFight>(pawn)) {
        return false;
    }
    const Worker* worker = reg.try_get<Worker>(pawn);
    return worker == nullptr || !jobIsLyingDown(worker->job);
}

// The one check of who may have anything romantic with whom (docs/design/lovin.md "Who may"). Nobody who is held can freely
// say yes to somebody who is not, so a slave or prisoner may only be with another of the same kind, by their own choice.
bool SocialSystem::romanceAllowed(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    if (a == b || !reg.valid(a) || !reg.valid(b) || !isAdult(a) || !isAdult(b) || reg.any_of<Kidnapped, ArrestOrder>(a) ||
        reg.any_of<Kidnapped, ArrestOrder>(b) || reg.all_of<Slave>(a) != reg.all_of<Slave>(b) ||
        reg.all_of<Prisoner>(a) != reg.all_of<Prisoner>(b)) {
        return false;
    }
    if (!reg.all_of<Prisoner>(a)) {
        return true;
    }
    if (!things_.spawned(a) || !things_.spawned(b)) {
        return false;
    }
    const Position& pa = reg.get<Position>(a);
    const Position& pb = reg.get<Position>(b);
    const RoomId room = rooms_.roomAtLast(cellOf(pa));
    return pa.level == pb.level && room != kNoRoom && room == rooms_.roomAtLast(cellOf(pb));
}

// Close enough to hear, and in the same room (or both out in the open).
bool SocialSystem::inEarshot(Entity a, Entity b, float radius) {
    if (radius < 0.0f) {
        radius = rules_.maxDistance;
    }
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(a) || !things_.spawned(b)) {
        return false;
    }
    const Position& pa = reg.get<Position>(a);
    const Position& pb = reg.get<Position>(b);
    const float dx = pa.x - pb.x;
    const float dy = pa.y - pb.y;
    if (pa.level != pb.level || dx * dx + dy * dy > radius * radius) {
        return false;
    }
    const RoomId roomA = rooms_.roomAt(cellOf(pa));
    return roomA != kNoRoom && roomA == rooms_.roomAt(cellOf(pb));
}

Orientation SocialSystem::orientationOf(Entity pawn) const {
    float total = 0.0f;
    for (const float w : rules_.orientationWeights) {
        total += w;
    }
    // No game time in the hash: a pawn's orientation never changes.
    float pick = static_cast<float>(socUnit(seed_ ^ (socId(pawn) * 0xC2B2AE3D27D4EB4FULL) ^ (91 * 0x165667B19E3779F9ULL))) * total;
    for (int i = 0; i < 4; ++i) {
        pick -= rules_.orientationWeights[i];
        if (pick < 0.0f) {
            return static_cast<Orientation>(i);
        }
    }
    return Orientation::Straight;
}

bool SocialSystem::attractedTo(Entity pawn, Entity other) const {
    const entt::registry& reg = things_.registry();
    if (rules_.harems) {
        // Crashlanded (sneed 2026-12-04): men love women; women love men, and women too. No orientations.
        const Colonist* a = reg.try_get<Colonist>(pawn);
        const Colonist* b = reg.try_get<Colonist>(other);
        return a == nullptr || b == nullptr || a->female || b->female;
    }
    const Orientation orientation = orientationOf(pawn);
    if (orientation == Orientation::Asexual) {
        return false;
    }
    const Colonist* a = reg.try_get<Colonist>(pawn);
    const Colonist* b = reg.try_get<Colonist>(other);
    if (orientation == Orientation::Bisexual || a == nullptr || b == nullptr) {
        return true;
    }
    return (a->female != b->female) == (orientation == Orientation::Straight);
}

// ---- Interactions ---------------------------------------------------------------------------

bool SocialSystem::eligible(Entity initiator, Entity recipient, const SocialInteraction& interaction,
                            bool checkOpinion) const {
    const bool romantic = interaction.bond == "Lover" || interaction.bond == "Spouse" || interaction.requiresPartner ||
                          interaction.defName == rules_.kissInteraction;
    if (romantic && !romanceAllowed(initiator, recipient)) {
        return false;
    }
    if (checkOpinion) {
        const float o = opinion(initiator, recipient);
        if ((interaction.hasMinOpinion && o < interaction.minOpinion) || (interaction.hasMaxOpinion && o > interaction.maxOpinion)) {
            return false;
        }
        if (interaction.bond == "Lover" || interaction.bond == "Spouse") {
            // The other one has to think as well of the asker as the asker does of them.
            if (interaction.hasMinOpinion && opinion(recipient, initiator) < interaction.minOpinion) {
                return false;
            }
        }
        if (interaction.defName == "KindWords") {
            const Mood* mood = things_.registry().try_get<Mood>(recipient);
            if (mood == nullptr || mood->level >= rules_.kindWordsMoodBelow) {
                return false;
            }
        }
    }
    if (interaction.bond == "Concubine") {
        if (concubineBar(initiator, recipient) != nullptr) {
            return false;
        }
        // On their own accord only who wants to asks, and nobody asks or speaks for the player's own character.
        const entt::registry& reg = things_.registry();
        if (checkOpinion && (!concubineWilling(initiator, recipient) || mindIsPlayersOwn(reg, initiator) || mindIsPlayersOwn(reg, recipient))) {
            return false;
        }
    }
    if (interaction.requiresConcubine && !concubines(initiator, recipient)) {
        return false;
    }
    if (interaction.massage && !jobs_.massageFits(initiator, recipient)) {
        return false;
    }
    if (interaction.bond == "Lover" && !(attractedTo(initiator, recipient) && attractedTo(recipient, initiator))) {
        return false;
    }
    if (interaction.requiresAdult && (!isAdult(initiator) || !isAdult(recipient))) {
        return false;
    }
    // The asker may have a partner (that is cheating, see `jealousy`); the one asked may not (with harems: see
    // `recipientFree`).
    if (interaction.requiresSingleOrOpen && (!recipientFree(initiator, recipient) || (cheats(initiator, recipient) && rules_.cheatWeightFactor <= 0.0f))) {
        return false;
    }
    if (interaction.requiresPartner && !mates(initiator, recipient)) {
        return false;
    }
    if (interaction.requiresLover) {
        const Bond* bond = bondBetween(initiator, recipient);
        if (bond == nullptr || bond->kind != BondKind::Lover) {
            return false;
        }
        if (interaction.bond == "Spouse" && promised_ && promised_(initiator, recipient)) {
            return false;  // it has been asked and answered; the wedding is in the book
        }
    }
    return true;
}

void SocialSystem::push(EventType type, Entity a, Entity b, const std::string& message, int count, float amount) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = type;
    e.thing = a;
    e.target = b;
    e.message = message;
    e.count = count;
    e.amount = amount;
    events_->push_back(std::move(e));
}

void SocialSystem::thought(Entity pawn, const std::string& trigger) {
    if (!trigger.empty()) {
        mood_.remember(pawn, trigger, time_.seconds);
    }
}

void SocialSystem::learn(Entity pawn, double xp) {
    jobs_.addSkillXp(pawn, "Social", xp);
}

void SocialSystem::addMemory(Entity pawn, Entity other, const std::string& label, float offset, float days, int stackLimit) {
    Social* social = things_.registry().try_get<Social>(pawn);
    if (social == nullptr || offset == 0.0f || days <= 0.0f) {
        return;
    }
    const int64_t expires = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(days) * static_cast<double>(kSecondsPerDay)));
    const int limit = stackLimit > 0 ? stackLimit : rules_.stackLimit;
    int same = 0;
    OpinionMemory* oldest = nullptr;
    for (OpinionMemory& m : social->memories) {
        if (m.other == other && m.label == label) {
            ++same;
            if (oldest == nullptr || m.expires < oldest->expires) {
                oldest = &m;
            }
        }
    }
    if (same >= limit && oldest != nullptr) {
        // The new one takes the oldest one's place.
        oldest->offset = offset;
        oldest->expires = expires;
        return;
    }
    social->memories.push_back(OpinionMemory{other, label, offset, expires});
}

void SocialSystem::dropBond(Entity a, Entity b, BondKind kind) {
    entt::registry& reg = things_.registry();
    for (const auto& [x, y] : {std::pair<Entity, Entity>{a, b}, std::pair<Entity, Entity>{b, a}}) {
        if (Social* social = reg.valid(x) ? reg.try_get<Social>(x) : nullptr) {
            social->bonds.erase(std::remove_if(social->bonds.begin(), social->bonds.end(),
                                               [&](const Bond& bond) { return bond.other == y && bond.kind == kind; }),
                                social->bonds.end());
        }
    }
}

// Both pawns come to hold the bond; any bond they held with each other before is replaced.
void SocialSystem::setBond(Entity a, Entity b, BondKind kind) {
    entt::registry& reg = things_.registry();
    for (const auto& [x, y] : {std::pair<Entity, Entity>{a, b}, std::pair<Entity, Entity>{b, a}}) {
        if (Social* social = reg.valid(x) ? reg.try_get<Social>(x) : nullptr) {
            social->bonds.erase(std::remove_if(social->bonds.begin(), social->bonds.end(),
                                               [&](const Bond& bond) { return bond.other == y; }),
                                social->bonds.end());
            social->bonds.push_back(Bond{kind, y, time_.seconds});
        }
    }
    push(EventType::BondChanged, a, b, bondKindName(kind), 1, 0.0f);
}

void SocialSystem::perform(Entity initiator, Entity recipient, const SocialInteraction& interaction, int outcome) {
    ++stats_.talks;
    const std::string& name = interaction.defName;

    // Romance and marriage may be turned down: the base chance, scaled by how the other one thinks of the asker.
    bool ok = true;
    if (interaction.bond == "Lover" || interaction.bond == "Spouse") {
        const float chance = std::clamp(
            interaction.successBase * (1.0f + opinion(recipient, initiator) / rules_.romanceOpinionScale), 0.0f, 0.95f);
        const float skilled = std::clamp(chance * skillFactor(initiator, rules_.skillRomancePerLevel), 0.0f, 0.95f);
        ok = outcome >= 0 ? outcome == 1 : unit(initiator, 7 + socId(recipient)) < static_cast<double>(skilled);
    }

    if (interaction.bond == "Concubine") {
        // Nobody can be made to say yes: `outcome` can only turn it into a no. The player answers for their own character.
        ++stats_.concubineAsks;
        ok = concubineWilling(initiator, recipient) && outcome != 0 &&
             (mindIsPlayersOwn(things_.registry(), recipient) ||
              unit(recipient, 17 + socId(initiator)) < static_cast<double>(concubineChance(recipient, initiator)));
    }

    if (name == "Chitchat") {
        ++stats_.chitchats;
    } else if (name == "DeepTalk") {
        ++stats_.deepTalks;
    } else if (name == "KindWords") {
        ++stats_.kindWords;
    } else if (name == "Slight") {
        ++stats_.slights;
    } else if (name == "Insult") {
        ++stats_.insults;
    } else if (interaction.bond == "Lover") {
        ++stats_.romances;
    } else if (interaction.bond == "Spouse") {
        ++stats_.proposals;
    }

    // What the listener now thinks of the talker. A turned-down romance changes nothing.
    if (ok) {
        // A good chat counts for more from a skilled talker; a bad one is no worse for it.
        const float offset = interaction.opinionOffset > 0.0f
                                 ? interaction.opinionOffset * skillFactor(initiator, rules_.skillOpinionPerLevel)
                                 : interaction.opinionOffset;
        addMemory(recipient, initiator, interaction.opinionLabel, offset, interaction.opinionDays, interaction.stackLimit);
    }

    if (interaction.bond == "Lover" && ok) {
        std::vector<Entity> betrayed;
        if (rules_.harems) {
            // Only a woman who takes a second man betrays the first; harems and women's loves are no cheating.
            if (cheats(initiator, recipient)) {
                betrayed.push_back(promisedMan(initiator));
            }
        } else if (const Social* social = things_.registry().try_get<Social>(initiator)) {
            for (const Bond& bond : social->bonds) {
                if ((bond.kind == BondKind::Lover || bond.kind == BondKind::Spouse) && bond.other != recipient) {
                    betrayed.push_back(bond.other);
                }
            }
        }
        setBond(initiator, recipient, BondKind::Lover);
        // A woman who takes a man as her lover is another man's concubine no more. That was free to end: no jealousy.
        for (const auto& [woman, man] : {std::pair<Entity, Entity>{initiator, recipient}, std::pair<Entity, Entity>{recipient, initiator}}) {
            if (rules_.harems && female(woman) && male(man)) {
                for (const Entity mate : partners(woman)) {
                    if (mate != man && male(mate) && concubines(woman, mate)) {
                        dropConcubine(woman, mate);
                    }
                }
            }
        }
        ++stats_.lovers;
        for (const Entity mate : betrayed) {
            ++stats_.cheats;
            jealousy(mate, initiator, recipient);
        }
    } else if (interaction.bond == "Spouse") {
        if (ok) {
            const bool held = things_.registry().any_of<Slave, Prisoner>(initiator);  // the colony throws no party for those it holds
            if (held || !weddingWaits_ || !weddingWaits_(initiator, recipient)) {
                marry(initiator, recipient);
                if (!held) {
                    weddingParty(initiator, recipient);
                }
            }
        } else {
            thought(initiator, interaction.rejectedTrigger);
        }
    } else if (interaction.bond == "Concubine") {
        if (ok) {
            setBond(initiator, recipient, BondKind::Concubine);
            ++stats_.concubines;
            thought(initiator, interaction.acceptedTrigger);
            thought(recipient, interaction.acceptedTrigger);
        } else {
            // A no costs nobody anything. They are only left in peace about it for a while.
            const int64_t wait = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.concubineRetryDays) * static_cast<double>(kSecondsPerDay)));
            things_.registry().get<Social>(initiator).nextAsk = wait;
            things_.registry().get<Social>(recipient).nextAsk = wait;
        }
    } else if (interaction.endsConcubine) {
        dropConcubine(initiator, recipient);
    } else if (interaction.bond == "ExLover") {
        setBond(initiator, recipient, BondKind::ExLover);
        ++stats_.breakups;
    }
    if (interaction.bond != "Spouse") {
        thought(initiator, interaction.initiatorTrigger);
        thought(recipient, interaction.recipientTrigger);
    }

    learn(initiator, interaction.xp > 0.0f ? static_cast<double>(interaction.xp) : static_cast<double>(rules_.defaultXp));
    push(EventType::Interaction, initiator, recipient, name, ok ? 1 : 0, opinion(recipient, initiator));
    if (name == rules_.kissInteraction) {
        startKiss(initiator, recipient, interaction);  // the kiss shows once they are close (stepKisses)
    } else if (interaction.massage) {
        jobs_.startMassage(initiator, recipient);  // it shows once the two are at the seat or bed (AttendantJobs.cpp)
    } else {
        const int64_t until = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.showSeconds(interaction.def))));
        entt::registry& reg = things_.registry();
        reg.emplace_or_replace<Talking>(initiator, Talking{interaction.def, recipient, until, true, ok});
        reg.emplace_or_replace<Talking>(recipient, Talking{interaction.def, initiator, until, false, ok});
    }

    // An insult can turn into a fight (not with a wimp, nor with a kind soul, nor if one is already in one).
    if (name == "Insult") {
        const bool peaceful = hasTrait(recipient, "Wimp") || hasTrait(initiator, "Wimp") || hasTrait(recipient, "Kind");
        const float chance = rules_.fightChance * (hasTrait(recipient, "Brawler") ? 2.0f : 1.0f);
        const bool fight = !peaceful && (outcome >= 0 ? outcome == 1 : unit(recipient, 11 + socId(initiator)) < static_cast<double>(chance));
        if (fight && canTalk(initiator) && canTalk(recipient)) {
            startFight(initiator, recipient);
        }
    }
}

bool SocialSystem::interact(Entity initiator, Entity recipient, const std::string& interaction, int outcome,
                            std::string& error) {
    const SocialInteraction* def = rules_.find(interaction);
    if (def == nullptr) {
        error = "there is no interaction called " + interaction;
        return false;
    }
    if (initiator == recipient || !takesPart(initiator) || !takesPart(recipient)) {
        error = "both must be two different colonists";
        return false;
    }
    if (!canTalk(initiator) || !canTalk(recipient)) {
        error = "they can't talk now (down, asleep, fighting, drafted or not on the map)";
        return false;
    }
    if (!inEarshot(initiator, recipient)) {
        error = "they are too far apart to talk";
        return false;
    }
    if (!eligible(initiator, recipient, *def, false)) {
        error = "that doesn't fit the two of them (they need to be adults, single or lovers, and neither held by the other's side)";
        return false;
    }
    perform(initiator, recipient, *def, outcome);
    const int64_t gap = static_cast<int64_t>(std::llround(static_cast<double>(rules_.minGapMinutes) * 60.0));
    Social& a = things_.registry().get<Social>(initiator);
    Social& b = things_.registry().get<Social>(recipient);
    a.nextTalk = std::max(a.nextTalk, time_.seconds + gap);
    b.nextTalk = std::max(b.nextTalk, time_.seconds + gap);
    return true;
}

// ---- Fights ---------------------------------------------------------------------------------

float SocialSystem::skillFactor(Entity pawn, float perLevel) const {
    return 1.0f + perLevel * static_cast<float>(std::max(0, jobs_.skillLevel(pawn, "Social")));
}

// `cheater` (who still has `betrayed` as a lover or spouse) took up with `newLover`: the betrayed one thinks
// badly of both, is upset, and may fight the new lover. The bond with the betrayed one stays.
void SocialSystem::jealousy(Entity betrayed, Entity cheater, Entity newLover) {
    addMemory(betrayed, cheater, rules_.cheatedLabel, rules_.cheatedOffset, rules_.cheatedDays, 0);
    addMemory(betrayed, newLover, rules_.tookPartnerLabel, rules_.tookPartnerOffset, rules_.tookPartnerDays, 0);
    thought(betrayed, rules_.cheatedThought);
    push(EventType::Interaction, cheater, betrayed, "Cheated", 1, opinion(betrayed, cheater));
    const bool peaceful = hasTrait(betrayed, "Wimp") || hasTrait(betrayed, "Kind");
    if (!peaceful && unit(betrayed, 13 + socId(newLover)) < static_cast<double>(rules_.jealousFightChance) &&
        canTalk(betrayed) && canTalk(newLover)) {
        startFight(betrayed, newLover);
    }
}

// The colony celebrates: every colonist who is awake and free to talk gets the guest thought, the couple the
// party thought, and everyone within reach walks to a spot beside the couple and stays for the party (Party job).
// Guests stand on the free cells nearest the spot, one each where there is room.
void SocialSystem::marry(Entity a, Entity b) {
    setBond(a, b, BondKind::Spouse);
    ++stats_.weddings;
    std::string married = "GotMarried";
    for (const SocialInteraction& interaction : rules_.interactions) {
        married = interaction.bond == "Spouse" && !interaction.acceptedTrigger.empty() ? interaction.acceptedTrigger : married;
    }
    for (const Entity pawn : {a, b}) {
        // A harem woman's wedding counts for half (her own thought, SocialRules harems).
        const bool share = rules_.harems && female(pawn) && inHarem(pawn) && !rules_.marriedHaremThought.empty();
        thought(pawn, share ? rules_.marriedHaremThought : married);
    }
}

void SocialSystem::part(Entity a, Entity b) {
    setBond(a, b, BondKind::ExLover);
    ++stats_.breakups;
}

void SocialSystem::weddingParty(Entity a, Entity b) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns(reg.view<Social>().begin(), reg.view<Social>().end());
    std::sort(pawns.begin(), pawns.end());
    int guests = 0;
    for (const Entity pawn : pawns) {
        if (pawn == a || pawn == b) {
            const bool share = rules_.harems && female(pawn) && inHarem(pawn) && !rules_.weddingPartyHaremThought.empty();
            thought(pawn, share ? rules_.weddingPartyHaremThought : rules_.weddingPartyThought);
        } else if (canTalk(pawn)) {
            thought(pawn, rules_.weddingGuestThought);
            ++guests;
        }
    }
    stats_.weddingGuests += static_cast<uint64_t>(guests);
    gatherParty(a, b, pawns);
    push(EventType::Interaction, a, b, "WeddingParty", guests, 0.0f);
}

void SocialSystem::gatherParty(Entity a, Entity b, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(a)) {
        return;
    }
    const Position& pa = reg.get<Position>(a);
    const CellPos spot = cellOf(pa);
    const int64_t until = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.partyMinutes) * 60.0));
    std::vector<CellPos> taken;
    const float maxSq = rules_.partyMaxDistance * rules_.partyMaxDistance;
    std::string error;
    for (const Entity pawn : pawns) {
        if (!(pawn == a || pawn == b || canTalk(pawn)) || !things_.spawned(pawn)) {
            continue;
        }
        const Position& pp = reg.get<Position>(pawn);
        const float dx = pp.x - pa.x;
        const float dy = pp.y - pa.y;
        if (pp.level != pa.level || dx * dx + dy * dy > maxSq) {
            continue;
        }
        // The nearest cell to the spot nobody else was given: rings of growing size.
        CellPos stand = cellOf(pp);
        bool found = false;
        for (int radius = 0; radius <= 6 && !found; ++radius) {
            for (int oy = -radius; oy <= radius && !found; ++oy) {
                for (int ox = -radius; ox <= radius && !found; ++ox) {
                    if (std::max(std::abs(ox), std::abs(oy)) != radius) {
                        continue;
                    }
                    const CellPos c{spot.x + ox, spot.y + oy, spot.level};
                    if (std::find(taken.begin(), taken.end(), c) == taken.end() && jobs_.partyCellOk(pawn, c)) {
                        stand = c;
                        found = true;
                    }
                }
            }
        }
        if (found && jobs_.startParty(pawn, stand, until, rules_.partyJoyPerHour, error)) {
            taken.push_back(stand);
            ++stats_.partyGuests;
        }
    }
}

void SocialSystem::startFight(Entity a, Entity b) {
    entt::registry& reg = things_.registry();
    if (mindIsPlayersOwn(reg, a) || mindIsPlayersOwn(reg, b)) {
        return;  // the protagonist never gets into a fight they didn't pick
    }
    if (reg.all_of<SocialFight>(a) || reg.all_of<SocialFight>(b)) {
        return;
    }
    const int64_t endsBy = time_.seconds + static_cast<int64_t>(std::llround(static_cast<double>(rules_.fightMaxMinutes) * 60.0));
    for (const auto& [x, y] : {std::pair<Entity, Entity>{a, b}, std::pair<Entity, Entity>{b, a}}) {
        jobs_.interrupt(x, "fighting");
        if (Mover* mover = reg.try_get<Mover>(x)) {
            mover->path.clear();
            mover->next = 0;
            mover->gaveUp = false;
        }
        reg.emplace<SocialFight>(x, SocialFight{y, time_.seconds, endsBy, time_.seconds});
    }
    ++stats_.fights;
    push(EventType::SocialFight, a, b, "started", 0, 0.0f);
}

void SocialSystem::endFight(Entity a, Entity b, const char* why) {
    entt::registry& reg = things_.registry();
    const int64_t gap = static_cast<int64_t>(std::llround(static_cast<double>(rules_.minGapMinutes) * 60.0));
    for (const Entity x : {a, b}) {
        if (x != kNoEntity && reg.valid(x) && reg.all_of<SocialFight>(x)) {
            reg.remove<SocialFight>(x);
            if (Mover* mover = reg.try_get<Mover>(x)) {
                mover->path.clear();
                mover->next = 0;
            }
            if (Social* social = reg.try_get<Social>(x)) {
                social->nextTalk = std::max(social->nextTalk, time_.seconds + gap);
            }
        }
    }
    // Each thinks worse of the other for a while.
    if (b != kNoEntity && reg.valid(a) && reg.valid(b)) {
        addMemory(a, b, rules_.fightLabel, rules_.fightOffset, rules_.fightDays, 1);
        addMemory(b, a, rules_.fightLabel, rules_.fightOffset, rules_.fightDays, 1);
    }
    push(EventType::SocialFight, a, b, std::string("ended: ") + why, 0, 0.0f);
}

void SocialSystem::stepFights() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> fighters(reg.view<SocialFight>().begin(), reg.view<SocialFight>().end());
    if (fighters.empty()) {
        return;
    }
    std::sort(fighters.begin(), fighters.end());
    const int64_t now = time_.seconds;
    for (const Entity pawn : fighters) {
        if (!reg.valid(pawn) || !reg.all_of<SocialFight>(pawn)) {
            continue;  // its fight ended a moment ago, with the other one's
        }
        const SocialFight f = reg.get<SocialFight>(pawn);
        const Entity opp = f.opponent;
        const char* why = nullptr;
        if (!reg.valid(opp) || !reg.all_of<SocialFight>(opp) || reg.get<SocialFight>(opp).opponent != pawn) {
            why = "the other one is gone";
        } else if (!things_.spawned(pawn) || !things_.spawned(opp)) {
            why = "one left the map";
        } else if (health_.incapacitated(pawn) || health_.incapacitated(opp)) {
            why = "someone went down";
        } else if (reg.all_of<Fighter>(pawn) || reg.all_of<Fighter>(opp) || reg.all_of<PlayerControl>(pawn) ||
                   reg.all_of<PlayerControl>(opp)) {
            why = "called away";
        } else if (now >= f.endsBy) {
            why = "they tired of it";
        } else {
            for (const Entity x : {pawn, opp}) {
                const Health* health = reg.try_get<Health>(x);
                if (health != nullptr && (health->pain >= rules_.fightPain || health->bloodLoss >= rules_.fightBloodLoss)) {
                    why = "someone was hurt";
                }
            }
        }
        if (why != nullptr) {
            endFight(pawn, opp, why);
            continue;
        }
        if (melee_.inReach(pawn, opp, true)) {
            if (Mover* mover = reg.try_get<Mover>(pawn)) {
                mover->path.clear();
                mover->next = 0;
            }
            if (melee_.ready(pawn)) {
                melee_.attack(pawn, opp, false, nullptr, true);
            }
        } else if (now >= f.nextMove) {
            const Position& from = reg.get<Position>(pawn);
            const Position& to = reg.get<Position>(opp);
            reg.get<Mover>(pawn).walkTo(from.x, from.y, std::vector<CellPos>{cellOf(to)});
            reg.get<SocialFight>(pawn).nextMove = now + static_cast<int64_t>(rules_.fightWalkEvery);
        }
    }
}

// ---- Deaths ---------------------------------------------------------------------------------

// Those who cared about a pawn that died think about it: the strongest tie decides which thought.
void SocialSystem::mourn(Entity dead) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> others(reg.view<Social>().begin(), reg.view<Social>().end());
    std::sort(others.begin(), others.end());
    std::vector<Mourner> mourners;
    for (const Entity pawn : others) {
        if (pawn == dead || !takesPart(pawn)) {
            continue;
        }
        std::string trigger;
        if (const Bond* bond = bondBetween(pawn, dead)) {
            if (bond->kind == BondKind::Spouse) {
                trigger = rules_.spouseDeath;
                mourners.push_back(Mourner{pawn, MournTie::Spouse});
            } else if (bond->kind == BondKind::Lover || bond->kind == BondKind::Concubine) {
                trigger = bond->kind == BondKind::Lover ? rules_.loverDeath : rules_.concubineDeath;
                mourners.push_back(Mourner{pawn, MournTie::Lover});
            }
        }
        if (trigger.empty() && friends(pawn, dead)) {
            trigger = rules_.friendDeath;
            if (mourners.empty() || mourners.back().who != pawn) {
                mourners.push_back(Mourner{pawn, MournTie::Friend});
            }
        }
        if (trigger.empty() && rival(pawn, dead)) {
            trigger = rules_.rivalDeath;
        }
        thought(pawn, trigger);
        // Seeing it happen is worse (a rival's death is not).
        if (!trigger.empty() && trigger != rules_.rivalDeath && inEarshot(pawn, dead, rules_.witnessRadius)) {
            thought(pawn, rules_.witnessThought);
        }
        // A widow or a bereaved lover is free to love again.
        dropBond(pawn, dead, BondKind::Lover);
        dropBond(pawn, dead, BondKind::Spouse);
        dropBond(pawn, dead, BondKind::Concubine);
    }
    if (burials_ != nullptr) {
        burials_->died(dead, std::move(mourners));
    }
}

// ---- The step -------------------------------------------------------------------------------

void SocialSystem::roll(Entity pawn, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    // Playing or chatting beside others: they talk to each other more.
    Entity group = kNoEntity;
    if (const Worker* worker = reg.try_get<Worker>(pawn)) {
        if (worker->job.type == JobType::Recreate && worker->job.step > 0 && worker->job.thing != kNoEntity) {
            group = worker->job.thing;
        }
    }
    const double meanSeconds = group != kNoEntity ? static_cast<double>(rules_.tableChatMeanMinutes) * 60.0
                                                  : static_cast<double>(rules_.meanHours) * static_cast<double>(kSecondsPerHour);
    if (unit(pawn, 1) >= 1.0 / meanSeconds) {
        return;
    }

    candidates_.clear();
    for (const Entity other : pawns) {
        if (other == pawn || !inEarshot(pawn, other)) {
            continue;
        }
        if (group != kNoEntity) {
            const Worker* worker = reg.try_get<Worker>(other);
            if (worker == nullptr || worker->job.type != JobType::Recreate || worker->job.thing != group) {
                continue;
            }
        }
        for (size_t i = 0; i < rules_.interactions.size(); ++i) {
            const SocialInteraction& interaction = rules_.interactions[i];
            if (!eligible(pawn, other, interaction, true)) {
                continue;
            }
            float weight = interaction.weight * traitWeight(pawn, interaction.defName);
            if (interaction.requiresSingleOrOpen && cheats(pawn, other)) {
                // Cheating: only when it thinks little enough of its partner.
                const Entity mate = rules_.harems ? promisedMan(pawn) : partner(pawn);
                if (mate == kNoEntity || opinion(pawn, mate) >= rules_.cheatPartnerBelow) {
                    continue;
                }
                weight *= rules_.cheatWeightFactor;
            } else if (interaction.requiresSingleOrOpen && !single(pawn)) {
                // Harems: a man adding a woman, a woman adding a woman. Not cheating, but less often.
                weight *= rules_.haremWeightFactor;
            }
            if (rules_.harems && interaction.bond == "Lover" && female(pawn) && female(other)) {
                // Women prefer men; a woman turns to a woman more when women outnumber men.
                const float ratio = std::clamp(static_cast<float>(adultWomen_) / static_cast<float>(std::max(1, adultMen_)), 1.0f, 4.0f);
                weight *= rules_.womanForWomanWeight * ratio;
            }
            if (seeker_ && interaction.bond == "Lover" && !female(other)) {
                weight *= seeker_(pawn);
            }
            if (interaction.bond == "Concubine") {
                // Single pawns look first, and are looked at first.
                weight *= (single(pawn) ? 1.0f : rules_.concubinePartneredWeight) * (single(other) ? 1.0f : rules_.concubinePartneredWeight);
            }
            if (weight > 0.0f) {
                candidates_.push_back(Candidate{other, i, weight});
            }
        }
    }
    if (candidates_.empty()) {
        return;
    }
    float total = 0.0f;
    for (const Candidate& c : candidates_) {
        total += c.weight;
    }
    float pick = static_cast<float>(unit(pawn, 2)) * total;
    const Candidate* chosen = &candidates_.back();
    for (const Candidate& c : candidates_) {
        pick -= c.weight;
        if (pick < 0.0f) {
            chosen = &c;
            break;
        }
    }
    const Entity recipient = chosen->other;
    perform(pawn, recipient, rules_.interactions[chosen->interaction], -1);
    const int64_t gap = static_cast<int64_t>(std::llround(static_cast<double>(rules_.minGapMinutes) * 60.0));
    reg.get<Social>(pawn).nextTalk = time_.seconds + gap;
    if (reg.valid(recipient) && reg.all_of<Social>(recipient)) {
        reg.get<Social>(recipient).nextTalk = time_.seconds + gap;
    }
}

void SocialSystem::step(int64_t now) {
    if (!rules_.present) {
        return;
    }
    entt::registry& reg = things_.registry();

    // Interactions that have stopped showing come off (AN1).
    {
        std::vector<Entity> done;
        for (const auto [pawn, talk] : reg.view<const Talking>().each()) {
            if (now >= talk.until) {
                done.push_back(pawn);
            }
        }
        for (const Entity pawn : done) {
            reg.remove<Talking>(pawn);
        }
    }

    // New colonists get a social life.
    std::vector<Entity> made;
    for (const Entity pawn : reg.view<Needs>()) {
        const Faction* faction = reg.try_get<Faction>(pawn);
        if (!reg.all_of<Social>(pawn) && !reg.all_of<Animal>(pawn) && (faction == nullptr || faction->id == kPlayerFaction)) {
            made.push_back(pawn);
        }
    }
    for (const Entity pawn : made) {
        Social& social = reg.emplace<Social>(pawn);
        social.libido = rules_.libidoStart;
    }

    std::vector<Entity> pawns(reg.view<Social>().begin(), reg.view<Social>().end());
    std::sort(pawns.begin(), pawns.end());

    // A death is mourned once.
    for (const Entity pawn : pawns) {
        Social& social = reg.get<Social>(pawn);
        const Health* health = reg.try_get<Health>(pawn);
        if (!social.mourned && health != nullptr && health->dead) {
            social.mourned = true;
            mourn(pawn);
        }
    }

    // Opinions fade; memories and bonds about pawns that no longer exist go.
    for (const Entity pawn : pawns) {
        Social& social = reg.get<Social>(pawn);
        social.memories.erase(std::remove_if(social.memories.begin(), social.memories.end(),
                                             [&](const OpinionMemory& m) { return m.expires <= now || !reg.valid(m.other); }),
                              social.memories.end());
        social.bonds.erase(std::remove_if(social.bonds.begin(), social.bonds.end(),
                                          [&](const Bond& b) { return !reg.valid(b.other); }),
                           social.bonds.end());
    }

    stepFights();
    countGenders(pawns);
    stepLibido(pawns);
    stepLovin(now, pawns);
    stepKisses(now, pawns);
    stepConcubines(now, pawns);

    std::vector<Entity> talkers;
    for (const Entity pawn : pawns) {
        // A slave held for a session, or cowering after one, has no time for small talk; nor has its overseer.
        const Talking* talk = reg.try_get<Talking>(pawn);
        const Slave* held = reg.try_get<Slave>(pawn);
        const bool session = (talk != nullptr && reg.valid(talk->with) && (held != nullptr || reg.all_of<Slave>(talk->with)) &&
                              defs_.get(talk->def).has("overseeing.weight")) ||
                             (held != nullptr && now < held->cowerUntil);
        if (canTalk(pawn) && !session && !reg.all_of<KissDate>(pawn)) {
            talkers.push_back(pawn);
        }
    }
    if (talkers.size() < 2) {
        return;
    }
    for (const Entity pawn : talkers) {
        if (reg.get<Social>(pawn).nextTalk <= now && canTalk(pawn)) {
            roll(pawn, talkers);
        }
    }
}

// ---- Hash -----------------------------------------------------------------------------------

void SocialSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Social* social = reg.try_get<Social>(e)) {
        h.add(social->nextTalk);
        h.add(social->nextLovin);
        h.add(social->mourned);
        h.add(social->libido);
        h.add(social->lastLovin);
        h.add(social->lastManLovin);
        h.add(social->nextAsk);
        h.add(static_cast<uint64_t>(social->memories.size()));
        for (const OpinionMemory& m : social->memories) {
            h.add(socId(m.other));
            h.add(m.label.data(), m.label.size());
            h.add(m.offset);
            h.add(m.expires);
        }
        h.add(static_cast<uint64_t>(social->bonds.size()));
        for (const Bond& b : social->bonds) {
            h.add(static_cast<int>(b.kind));
            h.add(socId(b.other));
            h.add(b.since);
        }
    }
    if (const Talking* talk = reg.try_get<Talking>(e)) {
        h.add(talk->def.value);
        h.add(socId(talk->with));
        h.add(talk->until);
        h.add(talk->started);
        h.add(talk->ok);
    }
    if (const SocialFight* fight = reg.try_get<SocialFight>(e)) {
        h.add(socId(fight->opponent));
        h.add(fight->startedAt);
        h.add(fight->endsBy);
        h.add(fight->nextMove);
    }
    if (const KissDate* kiss = reg.try_get<KissDate>(e)) {
        h.add(socId(kiss->other));
        h.add(kiss->until);
        h.add(kiss->kissing);
        h.add(kiss->walker);
    }
    if (const ConcubineAsk* ask = reg.try_get<ConcubineAsk>(e)) {
        h.add(socId(ask->other));
        h.add(ask->until);
        h.add(ask->nextMove);
    }
    if (const Lovin* lovin = reg.try_get<Lovin>(e)) {
        h.add(socId(lovin->partner));
        h.add(lovin->startedAt);
        h.add(lovin->until);
        h.add(static_cast<int>(lovin->pose));
    }
}

}  // namespace colony
