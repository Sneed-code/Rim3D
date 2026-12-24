// Prisoners (task C22, docs/design/prisoners.md): the component, the numbers, capture and what a warden's talk does.
// The jobs that carry, feed and talk are in PrisonerJobs.cpp.
#include "ColonySim/Prisoners.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Trade.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Inspirations.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

const char* prisonerModeName(PrisonerMode mode) {
    switch (mode) {
        case PrisonerMode::NoInteraction: return "NoInteraction";
        case PrisonerMode::ReduceResistance: return "ReduceResistance";
        case PrisonerMode::AttemptRecruit: return "AttemptRecruit";
        case PrisonerMode::Release: return "Release";
        case PrisonerMode::Execute: return "Execute";
        case PrisonerMode::Enslave: return "Enslave";
        case PrisonerMode::ReduceWill: return "ReduceWill";
    }
    return "?";
}

bool prisonerModeFromName(const std::string& name, PrisonerMode& out) {
    for (const PrisonerMode mode : {PrisonerMode::NoInteraction, PrisonerMode::ReduceResistance, PrisonerMode::AttemptRecruit,
                                    PrisonerMode::Release, PrisonerMode::Execute, PrisonerMode::Enslave, PrisonerMode::ReduceWill}) {
        if (name == prisonerModeName(mode)) {
            out = mode;
            return true;
        }
    }
    return false;
}

PrisonerRules PrisonerRules::read(const DefDatabase& defs) {
    PrisonerRules r;
    const Def* rules = defs.find("Rules", "PrisonerRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, out)); };
    num("initialResistance.0", r.initialResistanceMin);
    num("initialResistance.1", r.initialResistanceMax);
    num("resistancePerChat", r.resistancePerChat);
    if (const size_t n = rules->count("moodFactor")) {
        r.moodFactor.clear();
        for (size_t i = 0; i < n; ++i) {
            const std::string at = "moodFactor." + std::to_string(i);
            r.moodFactor.emplace_back(static_cast<float>(rules->number((at + ".0").c_str())),
                                      static_cast<float>(rules->number((at + ".1").c_str())));
        }
        std::sort(r.moodFactor.begin(), r.moodFactor.end());
    }
    num("negotiationBase", r.negotiationBase);
    num("negotiationPerLevel", r.negotiationPerLevel);
    num("arrestSuccessBase", r.arrestSuccessBase);
    num("arrestSuccessPerLevel", r.arrestSuccessPerLevel);
    r.defaultSkillLevel = static_cast<int>(rules->integer("defaultSkillLevel", r.defaultSkillLevel));
    r.chatIntervalSeconds = std::max<int64_t>(1, rules->integer("chatIntervalSeconds", r.chatIntervalSeconds));
    r.executeWorkSeconds = std::max<int64_t>(1, rules->integer("executeWorkSeconds", r.executeWorkSeconds));
    r.guiltyHours = std::max<int64_t>(0, rules->integer("guiltyHours", r.guiltyHours));
    r.chatWorkSeconds = std::max<int64_t>(1, rules->integer("chatWorkSeconds", r.chatWorkSeconds));
    r.feedWorkSeconds = std::max<int64_t>(1, rules->integer("feedWorkSeconds", r.feedWorkSeconds));
    num("chatXp", r.chatXp);
    num("recruitChanceBase", r.recruitChanceBase);
    num("recruitChanceMin", r.recruitChanceMin);
    num("recruitChanceMax", r.recruitChanceMax);
    num("captureSafeRadius", r.captureSafeRadius);
    num("feedBelow", r.feedBelow);
    r.edgeSearch = static_cast<int>(rules->integer("edgeSearch", r.edgeSearch));
    if (r.initialResistanceMax < r.initialResistanceMin) {
        r.initialResistanceMax = r.initialResistanceMin;
    }
    // Slaves.
    const auto curve = [&](const char* key, std::vector<std::pair<float, float>>& out) {
        if (const size_t n = rules->count(key)) {
            out.clear();
            for (size_t i = 0; i < n; ++i) {
                const std::string at = std::string(key) + "." + std::to_string(i);
                out.emplace_back(static_cast<float>(rules->number((at + ".0").c_str())), static_cast<float>(rules->number((at + ".1").c_str())));
            }
            std::sort(out.begin(), out.end());
        }
    };
    num("slaves.initialWill.0", r.initialWillMin);
    num("slaves.initialWill.1", r.initialWillMax);
    if (r.initialWillMax < r.initialWillMin) {
        r.initialWillMax = r.initialWillMin;
    }
    num("slaves.willPerChat", r.willPerChat);
    num("slaves.startSuppression", r.startSuppression);
    curve("slaves.suppressionFall", r.suppressionFall);
    std::reverse(r.suppressionFall.begin(), r.suppressionFall.end());  // highest share first
    num("slaves.suppressBelow", r.suppressBelow);
    r.suppressIntervalSeconds = std::max<int64_t>(1, rules->integer("slaves.suppressIntervalSeconds", r.suppressIntervalSeconds));
    r.suppressWorkSeconds = std::max<int64_t>(1, rules->integer("slaves.suppressWorkSeconds", r.suppressWorkSeconds));
    num("slaves.suppressGain", r.suppressGain);
    num("slaves.suppressOrderBelow", r.suppressOrderBelow);
    num("slaves.suppressXp", r.suppressXp);
    r.slaveMoodBreaks = rules->flag("slaves.moodBreaks", r.slaveMoodBreaks);
    num("slaves.rebellionMtbDays", r.rebellionMtbDays);
    curve("slaves.rebellionSuppression", r.rebellionSuppression);
    curve("slaves.rebellionSlaveCount", r.rebellionSlaveCount);
    curve("slaves.rebellionMood", r.rebellionMood);
    num("slaves.rebellionUnattended", r.rebellionUnattended);
    num("slaves.workSpeed", r.slaveWorkSpeed);
    if (const size_t n = rules->count("slaves.disabledWorkTags")) {
        r.slaveDisabledWorkTags.clear();
        for (size_t i = 0; i < n; ++i) {
            r.slaveDisabledWorkTags.push_back(rules->textAt("slaves.disabledWorkTags", i));
        }
    }
    return r;
}

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float prisonerCurve(const std::vector<std::pair<float, float>>& points, float x) {
    if (points.empty()) {
        return 1.0f;
    }
    if (x <= points.front().first) {
        return points.front().second;
    }
    for (size_t i = 1; i < points.size(); ++i) {
        if (x <= points[i].first) {
            const float span = points[i].first - points[i - 1].first;
            const float t = span > 0.0f ? (x - points[i - 1].first) / span : 1.0f;
            return points[i - 1].second + (points[i].second - points[i - 1].second) * t;
        }
    }
    return points.back().second;
}

}  // namespace

PrisonerSystem::PrisonerSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, JobSystem& jobs,
                               FighterSystem& fighters, RaidSystem& raids, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things),
      map_(map),
      combat_(combat),
      health_(health),
      jobs_(jobs),
      fighters_(fighters),
      raids_(raids),
      defs_(defs),
      time_(time),
      rng_(rng) {
    rules_ = PrisonerRules::read(defs_);
    for (const DefId id : defs_.idsOfKind("Interactions")) {
        const Def& def = defs_.get(id);
        const float weight = static_cast<float>(def.number("overseeing.weight", 0.0));
        if (weight > 0.0f) {
            OverseerAct act;
            act.def = id;
            act.name = def.defName();
            act.weight = weight;
            act.seconds = std::max<int64_t>(1, static_cast<int64_t>(def.number("showSeconds", static_cast<double>(rules_.suppressWorkSeconds))));
            act.cowerSeconds = std::max<int64_t>(0, def.integer("overseeing.cowerSeconds", 0));
            acts_.push_back(std::move(act));
        }
    }
}

int64_t PrisonerSystem::now() const {
    return time_.seconds;
}

void PrisonerSystem::emit(EventType type, Entity thing, Entity target, float amount, const char* message) const {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event e;
    e.type = type;
    e.thing = thing;
    e.target = target;
    e.amount = amount;
    e.message = message;
    if (reg.valid(thing)) {
        if (const Thing* t = reg.try_get<Thing>(thing)) {
            e.def = t->def;
        }
        if (const Position* p = reg.try_get<Position>(thing)) {
            e.cell = cellOf(*p);
        }
    }
    events_->push_back(std::move(e));
}

bool PrisonerSystem::isPrisoner(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<Prisoner>(pawn);
}

bool PrisonerSystem::isPrisonBed(Entity bed) const {
    return things_.registry().valid(bed) && things_.registry().all_of<PrisonBed>(bed);
}

std::vector<Entity> PrisonerSystem::prisoners() const {
    std::vector<Entity> out;
    for (const Entity e : things_.registry().view<Prisoner>()) {
        out.push_back(e);
    }
    std::sort(out.begin(), out.end());
    return out;
}

int PrisonerSystem::count() const {
    return static_cast<int>(things_.registry().view<Prisoner>().size());
}

bool PrisonerSystem::capturable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Health, Mover>(pawn) || reg.all_of<Prisoner>(pawn) ||
        reg.all_of<Animal>(pawn) || reg.all_of<HandCarried>(pawn)) {
        return false;
    }
    const Health& health = reg.get<Health>(pawn);
    const FactionId side = fighters_.factionOf(pawn);
    return health.downed && !health.dead && !fighters_.alliedWithPlayer(side) && side != kWildFaction && !things_.registry().all_of<Visitor>(pawn);
}

bool PrisonerSystem::cellEnclosed(CellPos cell) const {
    if (rooms_ == nullptr) {
        return true;
    }
    const Room* room = rooms_->roomOf(cell);
    return room != nullptr && !room->outdoors();
}

bool PrisonerSystem::arrestable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Health, Mover>(pawn) || reg.any_of<Prisoner, Animal, Raider, PlayerControl>(pawn)) {
        return false;
    }
    if (const Colonist* colonist = reg.try_get<Colonist>(pawn); colonist != nullptr && colonist->protagonist) {
        return false;  // the protagonist's arrest would lock the game away from the player
    }
    const FactionId side = fighters_.factionOf(pawn);
    // One of the colony's own, or a visitor or trader of a faction (a wild man is no faction's).
    return !reg.get<Health>(pawn).dead && (side == kPlayerFaction || (reg.all_of<Visitor>(pawn) && side != kWildFaction));
}

bool PrisonerSystem::carryable(Entity pawn) const {
    return capturable(pawn) || (things_.registry().all_of<ArrestOrder>(pawn) && arrestable(pawn));
}

bool PrisonerSystem::findPrisonBed(Entity pawn, Entity helper, Entity& bed, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn) || !reg.valid(helper) || !reg.all_of<Position>(helper)) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const CellPos from = cellOf(reg.get<Position>(helper));
    bool found = false;
    float bestDist = 0.0f;
    for (const auto [candidate, thing, owners, footprint, mark] :
         reg.view<const Thing, const Bed, const Footprint, const PrisonBed>().each()) {
        (void)mark;
        if (!things_.spawned(candidate)) {
            continue;
        }
        const int slots = std::max(1, static_cast<int>(defs_.get(thing.def).integer("building.sleepingSlots", 1)));
        const CellRect rect = footprint.rect();
        const auto own = std::find(owners.owners.begin(), owners.owners.end(), pawn);
        int index = -1;
        if (own != owners.owners.end()) {
            index = static_cast<int>(own - owners.owners.begin());
        } else if (static_cast<int>(owners.owners.size()) < slots) {
            index = static_cast<int>(owners.owners.size());
        }
        if (index < 0 || index >= rect.sizeX * rect.sizeY) {
            continue;
        }
        const CellPos c{rect.minX + index % rect.sizeX, rect.minY + index / rect.sizeX, rect.level};
        if (c.level != at.level || !map_.walkable(c) || !cellEnclosed(c) || jobs_.bedOccupied(c, pawn) ||
            jobs_.reservedByOther(JobTarget{kNoEntity, c}, helper) || jobs_.avoiding(helper, JobTarget{candidate, CellPos{}}) ||
            !jobs_.canReach(from, c)) {
            continue;
        }
        const float dx = at.x - (static_cast<float>(c.x) + 0.5f);
        const float dy = at.y - (static_cast<float>(c.y) + 0.5f);
        const float dist = dx * dx + dy * dy;
        if (found && (dist > bestDist || (dist == bestDist && candidate >= bed))) {
            continue;
        }
        found = true;
        bestDist = dist;
        bed = candidate;
        cell = c;
    }
    return found;
}

// ---- Commands -----------------------------------------------------------------------------------

bool PrisonerSystem::setMode(Entity pawn, PrisonerMode mode, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(pawn)) {
        error = "that pawn is no prisoner";
        return false;
    }
    if (fighters_.factionOf(pawn) == kPlayerFaction && (mode == PrisonerMode::ReduceResistance || mode == PrisonerMode::AttemptRecruit)) {
        error = "that is one of your own colonists: keep it locked up, set it free or execute it";
        return false;
    }
    if (mode == PrisonerMode::Release && reg.get<Health>(pawn).downed) {
        error = "a prisoner who can't walk can't be released";
        return false;
    }
    reg.get<Prisoner>(pawn).mode = mode;
    return true;
}

bool PrisonerSystem::setPrisonBed(Entity bed, bool on, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(bed) || !reg.all_of<Bed, Thing>(bed)) {
        error = "that isn't a bed";
        return false;
    }
    for (const Entity owner : reg.get<Bed>(bed).owners) {
        if (isPrisoner(owner) != on) {
            error = on ? "a colonist sleeps in that bed" : "a prisoner sleeps in that bed";
            return false;
        }
    }
    if (on) {
        reg.emplace_or_replace<PrisonBed>(bed, PrisonBed{true});
    } else {
        reg.remove<PrisonBed>(bed);
    }
    return true;
}

bool PrisonerSystem::setArrest(Entity pawn, bool on, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!on) {
        if (reg.valid(pawn) && reg.all_of<ArrestOrder>(pawn)) {
            const bool seized = reg.get<ArrestOrder>(pawn).by != kNoEntity;
            reg.remove<ArrestOrder>(pawn);
            if (seized && reg.all_of<Visitor>(pawn)) {
                letGo(pawn);
            }
        }
        return true;
    }
    if (!arrestable(pawn)) {
        error = reg.valid(pawn) && reg.all_of<Raider>(pawn) ? "a raider can't be arrested; down it to capture it" : "that pawn can't be arrested";
        return false;
    }
    if (!reg.all_of<ArrestOrder>(pawn)) {
        reg.emplace<ArrestOrder>(pawn);
    }
    return true;
}

float PrisonerSystem::arrestChance(Entity warden) const {
    const float chance = rules_.arrestSuccessBase + rules_.arrestSuccessPerLevel * static_cast<float>(jobs_.skillLevel(warden, "Social"));
    return std::clamp(chance, rules_.arrestSuccessBase, 1.0f);
}

bool PrisonerSystem::seize(Entity pawn, Entity warden) {
    entt::registry& reg = things_.registry();
    if (!reg.all_of<ArrestOrder>(pawn)) {
        return true;
    }
    if (reg.get<ArrestOrder>(pawn).by == kNoEntity && !health_.incapacitated(pawn) && rng_.unit() >= arrestChance(warden)) {
        // Resisting arrest (RimWorld): the order is off and the pawn won't come quietly.
        reg.remove<ArrestOrder>(pawn);
        std::string ignored;
        const bool visitor = reg.all_of<Visitor>(pawn);
        emit(EventType::ArrestResisted, pawn, warden, 0.0f, visitor ? "broke free" : "berserk");
        if (visitor) {
            if (trade_ != nullptr) {
                trade_->noteArrested(pawn);  // its faction takes the attempt as an arrest
            }
            letGo(pawn);
        } else if (breaks_ == nullptr || !breaks_->start(pawn, "Berserk", rng_, ignored)) {
            jobs_.interrupt(pawn, "resisted arrest");
        }
        return false;
    }
    jobs_.interrupt(pawn, "arrested");
    fighters_.standDown(pawn);
    reg.get<ArrestOrder>(pawn).by = warden;
    if (reg.all_of<Visitor>(pawn) && trade_ != nullptr) {
        // It keeps `Visitor` while carried (so turrets and fighters leave it alone) but is out of its visit.
        trade_->noteArrested(pawn);
    }
    return true;
}

// ---- Capture ------------------------------------------------------------------------------------

bool PrisonerSystem::imprison(Entity pawn, Entity bed, Entity warden, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!carryable(pawn)) {
        error = "that pawn can't be captured";
        return false;
    }
    if (!isPrisonBed(bed) || !reg.all_of<Bed>(bed)) {
        error = "that isn't a prison bed";
        return false;
    }
    jobs_.interrupt(pawn, "captured");
    if (!reg.all_of<Worker>(pawn)) {
        jobs_.addWorker(pawn, {}, true);
    }
    reg.remove<WorkSettings>(pawn);  // a prisoner does no work
    const bool arrested = reg.all_of<ArrestOrder>(pawn);
    const bool ownSide = fighters_.factionOf(pawn) == kPlayerFaction;
    reg.remove<ArrestOrder>(pawn);
    Prisoner prisoner;
    // A colonist put away has nothing to wear down, and nobody talks to it unless the player says so.
    prisoner.resistance = ownSide ? 0.0f : rng_.range(rules_.initialResistanceMin, rules_.initialResistanceMax);
    if (ownSide) {
        prisoner.mode = PrisonerMode::NoInteraction;
    }
    // Its will, from the pawn and the second (not the sim's shared random numbers, so older recordings play as before).
    if (!ownSide) {
        Rng willRoll(splitMix64(static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(entt::to_integral(pawn)) << 20) ^ 0x77696C6CULL));
        prisoner.will = willRoll.range(rules_.initialWillMin, rules_.initialWillMax);
    }
    prisoner.capturedAt = now();
    prisoner.nextChat = now();
    // A raider harmed the colony just now (the wiki's 24 hours); anyone else was only caught.
    prisoner.guiltyUntil = reg.all_of<Raider>(pawn) ? now() + rules_.guiltyHours * kSecondsPerHour : 0;
    reg.emplace<Prisoner>(pawn, prisoner);
    if (!jobs_.assignBed(bed, pawn, error)) {
        reg.remove<Prisoner>(pawn);
        return false;
    }
    // Its weapons go on the floor of the cell; it stops fighting and leaves its raid squad.
    if (const Gear* gear = reg.try_get<Gear>(pawn)) {
        std::vector<Entity> weapons = gear->stowed;
        if (gear->weapon != kNoEntity) {
            weapons.push_back(gear->weapon);
        }
        for (const Entity weapon : weapons) {
            combat_.unequip(pawn, weapon);
        }
    }
    fighters_.standDown(pawn);
    raids_.forget(pawn);
    reg.remove<Raider>(pawn);
    reg.remove<Visitor>(pawn);
    emit(EventType::PrisonerCaptured, pawn, warden, reg.get<Prisoner>(pawn).resistance, arrested ? "arrested" : "");
    return true;
}

// ---- Talking ------------------------------------------------------------------------------------

float PrisonerSystem::moodOf(Entity pawn) const {
    const Mood* mood = things_.registry().try_get<Mood>(pawn);
    return mood != nullptr ? mood->level : 50.0f;
}

float PrisonerSystem::resistanceReduction(Entity warden, Entity prisoner) const {
    const int level = jobs_.skillLevel(warden, "Social");
    const float negotiation = std::max(0.1f, rules_.negotiationBase + rules_.negotiationPerLevel * static_cast<float>(level)) *
                              std::max(0.0f, health_.capacityValue(warden, "Talking"));
    // The warden's opinion (C20) will be a third factor here; until then it is 1.
    return rules_.resistancePerChat * prisonerCurve(rules_.moodFactor, moodOf(prisoner)) * negotiation;
}

float PrisonerSystem::recruitChance(Entity prisoner) const {
    return std::clamp(rules_.recruitChanceBase * prisonerCurve(rules_.moodFactor, moodOf(prisoner)), rules_.recruitChanceMin,
                      rules_.recruitChanceMax);
}

bool PrisonerSystem::chatDue(Entity prisoner) const {
    const entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner) || !reg.all_of<Health, Position>(prisoner)) {
        return false;
    }
    const Prisoner& p = reg.get<Prisoner>(prisoner);
    const Health& health = reg.get<Health>(prisoner);
    if (p.mode == PrisonerMode::Execute) {
        return !health.dead;  // a warden executes at once, a downed prisoner too
    }
    if (p.mode == PrisonerMode::NoInteraction || now() < p.nextChat || health.downed || health.dead) {
        return false;
    }
    if (p.mode == PrisonerMode::ReduceResistance && p.resistance <= 0.0f) {
        return false;  // nothing left to wear down
    }
    if (p.mode == PrisonerMode::ReduceWill && p.will <= 0.0f) {
        return false;
    }
    return true;
}

void PrisonerSystem::interact(Entity warden, Entity prisoner) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner)) {
        return;
    }
    Prisoner& p = reg.get<Prisoner>(prisoner);
    if (p.mode == PrisonerMode::Execute) {
        execute(prisoner, warden);
        return;
    }
    p.nextChat = now() + rules_.chatIntervalSeconds;
    if (p.mode == PrisonerMode::Release) {
        release(prisoner, warden);
        return;
    }
    if (p.mode == PrisonerMode::Enslave || p.mode == PrisonerMode::ReduceWill) {
        if (p.will > 0.0f) {
            // The wiki: will works like resistance, with the same factors.
            const float reduction = resistanceReduction(warden, prisoner) * (rules_.willPerChat / std::max(0.0001f, rules_.resistancePerChat));
            p.will = std::max(0.0f, p.will - reduction);
            emit(EventType::PrisonerChatted, warden, prisoner, p.will, "will reduced");
            return;
        }
        if (p.mode == PrisonerMode::Enslave) {
            enslave(prisoner, warden);
        }
        return;
    }
    if (p.resistance > 0.0f) {
        const float reduction = resistanceReduction(warden, prisoner);
        p.resistance = std::max(0.0f, p.resistance - reduction);
        emit(EventType::PrisonerChatted, warden, prisoner, p.resistance, "reduced");
        return;
    }
    if (p.mode != PrisonerMode::AttemptRecruit) {
        return;
    }
    // The roll comes from the second and the two pawns, so who talks first can't change it.
    Rng roll(splitMix64(static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(entt::to_integral(warden)) << 32) ^
                        static_cast<uint64_t>(entt::to_integral(prisoner)) ^ 0x7265637275ULL));
    float chance = recruitChance(prisoner);
    if (inspirations_ != nullptr) {
        chance = std::min(1.0f, chance * inspirations_->takeRecruitFactor(warden));
    }
    if (roll.unit() < chance) {
        recruit(prisoner, warden);
    } else {
        emit(EventType::PrisonerChatted, warden, prisoner, p.resistance, "recruit failed");
    }
}

namespace {

// A prisoner no longer: its bed slot is let go.
void prisonerLeaveBed(entt::registry& reg, Entity pawn) {
    for (const auto [bed, beds] : reg.view<Bed>().each()) {
        (void)bed;
        beds.owners.erase(std::remove(beds.owners.begin(), beds.owners.end(), pawn), beds.owners.end());
    }
}

}  // namespace

bool PrisonerSystem::recruit(Entity prisoner, Entity warden) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner)) {
        return false;
    }
    jobs_.interrupt(prisoner, "recruited");
    reg.remove<Prisoner>(prisoner);
    prisonerLeaveBed(reg, prisoner);
    std::string error;
    fighters_.setFaction(prisoner, kPlayerFaction, error);
    const Colonist* colonist = reg.try_get<Colonist>(prisoner);
    reg.emplace_or_replace<WorkSettings>(prisoner, jobs_.defaultWorkSettings(colonist != nullptr ? colonist->disabledWorkTags
                                                                                                 : std::vector<std::string>{}));
    emit(EventType::PrisonerRecruited, prisoner, warden, 0.0f, "");
    return true;
}

// ---- Slaves ---------------------------------------------------------------------------------------

bool PrisonerSystem::isSlave(Entity pawn) const {
    return things_.registry().valid(pawn) && things_.registry().all_of<Slave>(pawn);
}

int PrisonerSystem::slaveCount() const {
    int n = 0;
    for (const auto [pawn, slave] : things_.registry().view<const Slave>().each()) {
        (void)slave;
        const Health* h = things_.registry().try_get<Health>(pawn);
        if (things_.spawned(pawn) && (h == nullptr || !h->dead)) {
            ++n;
        }
    }
    return n;
}

namespace {

std::vector<std::string> prisonerSlaveTags(const entt::registry& reg, Entity pawn, const std::vector<std::string>& slaveTags) {
    std::vector<std::string> tags = slaveTags;
    if (const Colonist* colonist = reg.try_get<Colonist>(pawn)) {
        tags.insert(tags.end(), colonist->disabledWorkTags.begin(), colonist->disabledWorkTags.end());
    }
    return tags;
}

}  // namespace

bool PrisonerSystem::enslave(Entity prisoner, Entity warden) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner) || !reg.all_of<Health>(prisoner) || reg.get<Health>(prisoner).dead) {
        return false;
    }
    const FactionId home = fighters_.factionOf(prisoner);
    jobs_.interrupt(prisoner, "enslaved");
    reg.remove<Prisoner>(prisoner);
    prisonerLeaveBed(reg, prisoner);
    makeSlave(prisoner, home);
    emit(EventType::PrisonerEnslaved, prisoner, warden, reg.get<Slave>(prisoner).suppression, "");
    return true;
}

void PrisonerSystem::makeSlave(Entity pawn, uint32_t home) {
    entt::registry& reg = things_.registry();
    std::string error;
    fighters_.setFaction(pawn, kPlayerFaction, error);
    reg.emplace_or_replace<WorkSettings>(pawn, jobs_.defaultWorkSettings(prisonerSlaveTags(reg, pawn, rules_.slaveDisabledWorkTags)));
    Slave slave;
    slave.suppression = std::clamp(rules_.startSuppression, 0.0f, 1.0f);
    slave.enslavedAt = now();
    slave.nextSuppress = now();
    slave.homeFaction = home;
    reg.emplace_or_replace<Slave>(pawn, slave);
}

void PrisonerSystem::takeSlave(Entity pawn, uint32_t home) {
    if (!things_.registry().all_of<Worker>(pawn)) {
        jobs_.addWorker(pawn, {}, true);
    }
    makeSlave(pawn, home);
}

void PrisonerSystem::letFrom(Entity pawn) {
    entt::registry& reg = things_.registry();
    jobs_.interrupt(pawn, "sold");
    prisonerLeaveBed(reg, pawn);
    reg.remove<Prisoner, Slave, WorkSettings, ArrestOrder>(pawn);
}

// ---- Overseeing (sneed 2026-12-24, docs/design/overseeing.md) -----------------------------------------

bool PrisonerSystem::isAct(DefId interaction) const {
    return interaction.valid() && std::any_of(acts_.begin(), acts_.end(), [&](const OverseerAct& a) { return a.def == interaction; });
}

bool PrisonerSystem::suppressible(Entity slave) const {
    const entt::registry& reg = things_.registry();
    if (!isSlave(slave) || !things_.spawned(slave) || !reg.all_of<Health, Position>(slave) || health_.incapacitated(slave) ||
        reg.any_of<PlayerControl, Fighter, HandCarried, ConcubineVisit, Lovin>(slave)) {
        return false;
    }
    const Worker* worker = reg.try_get<Worker>(slave);
    return worker == nullptr || !jobIsLyingDown(worker->job);  // nobody is woken for it
}

bool PrisonerSystem::suppressDue(Entity slave) const {
    if (!suppressible(slave)) {
        return false;
    }
    const Slave& s = things_.registry().get<Slave>(slave);
    return s.suppression <= rules_.suppressBelow && now() >= s.nextSuppress;
}

std::string PrisonerSystem::overseeReason(Entity pawn, Entity slave) const {
    const entt::registry& reg = things_.registry();
    if (!isSlave(slave)) {
        return "that pawn is no slave";
    }
    if (pawn == slave || !reg.valid(pawn) || !reg.all_of<Worker, Position, WorkSettings>(pawn) || reg.any_of<Slave, Prisoner, Animal>(pawn) ||
        fighters_.factionOf(pawn) != kPlayerFaction) {
        return "only a free colonist can oversee slaves";
    }
    std::string why;
    if (!jobs_.takesOrders(pawn, why)) {
        return why;
    }
    if (!things_.spawned(pawn) || health_.incapacitated(pawn)) {
        return "they can't walk there";
    }
    if (reg.any_of<Fighter, PlayerControl>(pawn)) {
        return "they are drafted or busy fighting";
    }
    if (const Colonist* colonist = reg.try_get<Colonist>(pawn)) {
        const std::vector<std::string>& off = colonist->disabledWorkTags;
        if (std::find(off.begin(), off.end(), "Social") != off.end()) {
            return "they can't do warden work";
        }
    }
    if (!suppressible(slave)) {
        return "the slave is asleep, down or busy with someone";
    }
    if (reg.get<Slave>(slave).suppression >= rules_.suppressOrderBelow) {
        return "the slave is fully suppressed";
    }
    if (!jobs_.canReach(cellOf(reg.get<Position>(pawn)), cellOf(reg.get<Position>(slave)))) {
        return "they can't reach the slave";
    }
    if (jobs_.reservedByOther(JobTarget{slave, CellPos{}}, pawn)) {
        return "someone is already on the way";
    }
    return std::string();
}

bool PrisonerSystem::orderOversee(Entity pawn, Entity slave, std::string& error) {
    error = overseeReason(pawn, slave);
    return error.empty() && jobs_.startOversee(pawn, slave, error);
}

float PrisonerSystem::suppressAmount(Entity slave) const {
    return isSlave(slave) ? std::min(rules_.suppressGain, 1.0f - things_.registry().get<Slave>(slave).suppression) : 0.0f;
}

int64_t PrisonerSystem::beginSession(Entity warden, Entity slave) {
    entt::registry& reg = things_.registry();
    Slave& s = reg.get<Slave>(slave);
    // Another act than last time, by weight. From the second and the two pawns, not the sim's shared random numbers.
    const bool varied = std::any_of(acts_.begin(), acts_.end(), [&](const OverseerAct& a) { return a.name != s.lastAct; });
    float total = 0.0f;
    for (const OverseerAct& a : acts_) {
        total += varied && a.name == s.lastAct ? 0.0f : a.weight;
    }
    Rng roll(splitMix64(static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(entt::to_integral(warden)) << 32) ^
                        static_cast<uint64_t>(entt::to_integral(slave)) ^ 0x6F766572736565ULL));
    float pick = roll.unit() * total;
    const OverseerAct* act = nullptr;
    for (const OverseerAct& a : acts_) {
        if (varied && a.name == s.lastAct) {
            continue;
        }
        act = &a;
        pick -= a.weight;
        if (pick < 0.0f) {
            break;
        }
    }
    const int64_t seconds = act != nullptr ? act->seconds : rules_.suppressWorkSeconds;
    s.cowerUntil = 0;
    // The slave drops what it does and stays where it is until it is over (and it has cowered).
    std::string ignored;
    jobs_.startParty(slave, cellOf(reg.get<Position>(slave)), now() + seconds + 2 + (act != nullptr ? act->cowerSeconds : 0), 0.0f, ignored);
    if (act != nullptr) {
        s.lastAct = act->name;
        reg.emplace_or_replace<Talking>(warden, Talking{act->def, slave, now() + seconds, true, true});
        reg.emplace_or_replace<Talking>(slave, Talking{act->def, warden, now() + seconds, false, true});
    }
    return seconds;
}

void PrisonerSystem::suppress(Entity warden, Entity slave) {
    entt::registry& reg = things_.registry();
    if (!isSlave(slave)) {
        return;
    }
    Slave& s = reg.get<Slave>(slave);
    s.nextSuppress = now() + rules_.suppressIntervalSeconds;
    s.suppression = std::min(1.0f, s.suppression + suppressAmount(slave));
    for (const OverseerAct& a : acts_) {
        if (a.name == s.lastAct && a.cowerSeconds > 0) {
            s.cowerUntil = now() + a.cowerSeconds;
        }
    }
    emit(EventType::SlaveSuppressed, warden, slave, s.suppression, s.lastAct.c_str());
}

bool PrisonerSystem::cowering(Entity pawn) const {
    if (!isSlave(pawn) || now() >= things_.registry().get<Slave>(pawn).cowerUntil) {
        return false;
    }
    const Worker* worker = things_.registry().try_get<Worker>(pawn);
    return worker != nullptr && worker->job.type == JobType::Party;  // interrupted (an alarm, hurt): it is over
}

void PrisonerSystem::runOff(Entity pawn, uint32_t side, const char* why) {
    entt::registry& reg = things_.registry();
    jobs_.interrupt(pawn, why);
    reg.remove<WorkSettings>(pawn);
    std::string error;
    if (side != kPlayerFaction && side != 0) {
        fighters_.setFaction(pawn, side, error);
    }
    if (!things_.spawned(pawn) || health_.incapacitated(pawn)) {
        return;
    }
    Fighter& f = fighters_.enlist(pawn, why);
    f.mode = FightMode::Flee;
    f.advances = false;
    f.hasGoal = true;
    f.goal = edgeGoal(pawn);
    fighters_.replan(pawn);
}

bool PrisonerSystem::slaveOrder(Entity slave, const std::string& order, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!isSlave(slave)) {
        error = "that pawn is no slave";
        return false;
    }
    if (order == "Emancipate") {
        reg.remove<Slave>(slave);
        const Colonist* colonist = reg.try_get<Colonist>(slave);
        reg.emplace_or_replace<WorkSettings>(slave, jobs_.defaultWorkSettings(colonist != nullptr ? colonist->disabledWorkTags
                                                                                                 : std::vector<std::string>{}));
        emit(EventType::SlaveEmancipated, slave, kNoEntity, 0.0f, "");
        return true;
    }
    if (order == "AllowConcubine" || order == "ForbidConcubine") {
        reg.get<Slave>(slave).concubine = order == "AllowConcubine";
        return true;
    }
    if (order == "Release") {
        if (!things_.spawned(slave) || health_.incapacitated(slave)) {
            error = "a slave who can't walk can't be released";
            return false;
        }
        const FactionId home = reg.get<Slave>(slave).homeFaction;
        reg.remove<Slave>(slave);
        runOff(slave, home == kPlayerFaction ? kWildFaction : home, "freed");
        emit(EventType::PrisonerReleased, slave, kNoEntity, 0.0f, "slave");
        return true;
    }
    error = "no slave order '" + order + "' (Emancipate, Release, AllowConcubine or ForbidConcubine)";
    return false;
}

float PrisonerSystem::rebellionChance(Entity slave, int64_t seconds) const {
    const entt::registry& reg = things_.registry();
    if (!isSlave(slave)) {
        return 0.0f;
    }
    // A free colonist able to stand on the map watches them; with none the slaves rise far sooner.
    bool watched = false;
    for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
        (void)worker;
        if (fighters_.factionOf(pawn) == kPlayerFaction && !reg.any_of<Slave, Prisoner, Animal, ColonyMech>(pawn) && things_.spawned(pawn) && !health_.incapacitated(pawn)) {
            watched = true;
            break;
        }
    }
    const float factors = prisonerCurve(rules_.rebellionSuppression, reg.get<Slave>(slave).suppression) *
                          prisonerCurve(rules_.rebellionSlaveCount, static_cast<float>(std::max(1, slaveCount()))) *
                          prisonerCurve(rules_.rebellionMood, moodOf(slave)) * (watched ? 1.0f : rules_.rebellionUnattended);
    const double mtb = static_cast<double>(rules_.rebellionMtbDays) * static_cast<double>(kSecondsPerDay) / std::max(0.0001, static_cast<double>(factors));
    return static_cast<float>(1.0 - std::exp(-static_cast<double>(seconds) / std::max(1.0, mtb)));
}

int PrisonerSystem::rebel(Entity leader) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> rising;
    for (const auto [pawn, slave] : reg.view<const Slave>().each()) {
        (void)slave;
        if (things_.spawned(pawn) && !health_.incapacitated(pawn)) {
            rising.push_back(pawn);
        }
    }
    std::sort(rising.begin(), rising.end());
    for (const Entity pawn : rising) {
        const FactionId home = reg.get<Slave>(pawn).homeFaction;
        reg.remove<Slave>(pawn);
        runOff(pawn, home == kPlayerFaction || home == 0 ? kWildFaction : home, "rebelled");
    }
    if (!rising.empty() && events_ != nullptr) {
        Event e;
        e.type = EventType::SlaveRebellion;
        e.thing = leader;
        e.count = static_cast<int>(rising.size());
        e.message = "slave rebellion";
        events_->push_back(std::move(e));
    }
    return static_cast<int>(rising.size());
}

float PrisonerSystem::workSpeedFactor(Entity pawn) const {
    return isSlave(pawn) ? rules_.slaveWorkSpeed : 1.0f;
}

int64_t PrisonerSystem::talkSeconds() const {
    return rules_.chatWorkSeconds;
}

void PrisonerSystem::stepSlaves(int64_t seconds) {
    entt::registry& reg = things_.registry();
    if (reg.view<const Slave>().empty()) {
        return;
    }
    std::vector<Entity> slaves;
    for (const auto [pawn, slave] : reg.view<Slave>().each()) {
        const Health* h = reg.try_get<Health>(pawn);
        if (h != nullptr && h->dead) {
            continue;
        }
        // Suppression falls all the time, asleep too (the wiki), faster the higher it is.
        float perDay = 0.0f;
        for (const auto& [from, rate] : rules_.suppressionFall) {
            if (slave.suppression >= from) {
                perDay = rate;
                break;
            }
        }
        if (terror_) {
            perDay *= terror_(pawn);
        }
        slave.suppression = std::max(0.0f, slave.suppression - perDay * static_cast<float>(seconds) / static_cast<float>(kSecondsPerDay));
        slaves.push_back(pawn);
    }
    std::sort(slaves.begin(), slaves.end());
    for (const Entity pawn : slaves) {
        if (!things_.spawned(pawn) || health_.incapacitated(pawn)) {
            continue;
        }
        const Worker* worker = reg.try_get<Worker>(pawn);
        if (worker != nullptr && jobIsLyingDown(worker->job)) {
            continue;  // only awake slaves start a rebellion
        }
        Rng roll(splitMix64(static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(entt::to_integral(pawn)) << 24) ^ 0x726562656CULL));
        if (roll.unit() < rebellionChance(pawn, seconds)) {
            rebel(pawn);
            return;
        }
    }
}

CellPos PrisonerSystem::edgeGoal(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const CellPos here = cellOf(reg.get<Position>(pawn));
    const int w = map_.width();
    const int h = map_.height();
    struct Side {
        int d;
        int edge;
    };
    Side sides[4] = {{h - 1 - here.y, 0}, {w - 1 - here.x, 1}, {here.y, 2}, {here.x, 3}};
    std::sort(std::begin(sides), std::end(sides), [](const Side& a, const Side& b) { return a.d != b.d ? a.d < b.d : a.edge < b.edge; });
    Regions& regions = map_.regions();
    for (const Side& s : sides) {
        for (int off = 0; off <= rules_.edgeSearch; ++off) {
            for (const int sign : {1, -1}) {
                const int along = (s.edge % 2 == 0 ? here.x : here.y) + sign * off;
                const CellPos c = s.edge == 0 ? CellPos{along, h - 1, 0}
                                : s.edge == 1 ? CellPos{w - 1, along, 0}
                                : s.edge == 2 ? CellPos{along, 0, 0}
                                              : CellPos{0, along, 0};
                if (map_.inBounds(c) && map_.walkable(c) && regions.canReach(here, c)) {
                    return c;
                }
            }
        }
    }
    return here;
}

bool PrisonerSystem::guilty(Entity prisoner) const {
    return isPrisoner(prisoner) && now() < things_.registry().get<Prisoner>(prisoner).guiltyUntil;
}

bool PrisonerSystem::execute(Entity prisoner, Entity warden) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner) || !reg.all_of<Health>(prisoner) || reg.get<Health>(prisoner).dead) {
        return false;
    }
    const bool wasGuilty = guilty(prisoner);
    if (trade_ != nullptr) {
        trade_->noteExecuted(prisoner);  // while its faction is still known
    }
    // The event comes first: the colony's moods read it, and the pawn's own death follows.
    emit(EventType::PrisonerExecuted, prisoner, warden, 0.0f, wasGuilty ? "guilty" : "innocent");
    if (!health_.kill(prisoner, DeathCause::Executed)) {
        return false;
    }
    // The dead are no prisoners: the bed is free again.
    reg.remove<Prisoner>(prisoner);
    prisonerLeaveBed(reg, prisoner);
    return true;
}

void PrisonerSystem::noteOrganHarvested(Entity victim, Entity surgeon, int part) {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(victim)) {
        return;
    }
    const Faction* faction = reg.try_get<Faction>(victim);
    const bool ours = !isPrisoner(victim) && (faction == nullptr || faction->id == kPlayerFaction);
    emit(EventType::OrganHarvested, victim, surgeon, 0.0f, ours ? "colonist" : "prisoner");
    if (events_ != nullptr && !events_->empty()) {
        events_->back().part = part;
    }
}

bool PrisonerSystem::release(Entity prisoner, Entity warden) {
    entt::registry& reg = things_.registry();
    if (!isPrisoner(prisoner) || !things_.spawned(prisoner) || reg.get<Health>(prisoner).downed) {
        return false;
    }
    jobs_.interrupt(prisoner, "freed");
    reg.remove<Prisoner>(prisoner);
    prisonerLeaveBed(reg, prisoner);
    if (fighters_.factionOf(prisoner) == kPlayerFaction) {
        // One of the colony's own, arrested and let out: back to work.
        const Colonist* colonist = reg.try_get<Colonist>(prisoner);
        reg.emplace_or_replace<WorkSettings>(prisoner, jobs_.defaultWorkSettings(colonist != nullptr ? colonist->disabledWorkTags
                                                                                                     : std::vector<std::string>{}));
        emit(EventType::PrisonerReleased, prisoner, warden, 0.0f, "");
        return true;
    }
    Fighter& f = fighters_.enlist(prisoner, "freed");
    f.mode = FightMode::Flee;
    f.advances = false;
    f.hasGoal = true;
    f.goal = edgeGoal(prisoner);
    fighters_.replan(prisoner);
    emit(EventType::PrisonerReleased, prisoner, warden, 0.0f, "");
    return true;
}

void PrisonerSystem::letGo(Entity pawn) {
    // A visitor seized for an arrest and then let go has no visit left and its faction is angry: it walks off the map.
    entt::registry& reg = things_.registry();
    reg.remove<Visitor>(pawn);
    if (!things_.spawned(pawn) || health_.incapacitated(pawn)) {
        return;
    }
    Fighter& f = fighters_.enlist(pawn, "let go");
    f.mode = FightMode::Flee;
    f.advances = false;
    f.hasGoal = true;
    f.goal = edgeGoal(pawn);
    fighters_.replan(pawn);
}

int PrisonerSystem::breakOut(const char* why) {
    int broke = 0;
    for (const Entity pawn : prisoners()) {
        if (!things_.spawned(pawn) || health_.incapacitated(pawn)) {
            continue;
        }
        if (release(pawn, kNoEntity)) {
            ++broke;
        }
    }
    if (broke > 0 && events_ != nullptr) {
        Event e;
        e.type = EventType::PrisonBreak;
        e.count = broke;
        e.message = why;
        events_->push_back(std::move(e));
    }
    return broke;
}

// ---- Each step ----------------------------------------------------------------------------------

void PrisonerSystem::step() {
    if (now() % 15 != 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    // An arrest whose warden is gone or has dropped the job puts the pawn down: it is free again.
    std::vector<Entity> dropped;
    for (const auto [pawn, order] : reg.view<const ArrestOrder>().each()) {
        if (order.by == kNoEntity) {
            continue;
        }
        const Worker* worker = reg.valid(order.by) ? reg.try_get<Worker>(order.by) : nullptr;
        if (worker == nullptr || worker->job.type != JobType::CapturePrisoner || worker->job.thing != pawn) {
            dropped.push_back(pawn);
        }
    }
    std::sort(dropped.begin(), dropped.end());
    for (const Entity pawn : dropped) {
        reg.get<ArrestOrder>(pawn).by = kNoEntity;
    }
    std::vector<Entity> leaving;
    const int w = map_.width();
    const int h = map_.height();
    for (const auto [pawn, fighter, faction, pos] : reg.view<const Fighter, const Faction, const Position>().each()) {
        if (fighter.mode != FightMode::Flee || faction.id == kPlayerFaction || reg.all_of<Raider>(pawn) || reg.all_of<Animal>(pawn) ||
            reg.all_of<Visitor>(pawn)) {
            continue;
        }
        const CellPos c = cellOf(pos);
        if (atMapEdge(c, w, h)) {
            leaving.push_back(pawn);
        }
    }
    std::sort(leaving.begin(), leaving.end());
    for (const Entity pawn : leaving) {
        raids_.leaveMap(pawn);
    }
    stepSlaves(15);
}

void PrisonerSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Prisoner* p = reg.try_get<Prisoner>(e)) {
        h.add(static_cast<int>(p->mode));
        h.add(p->resistance);
        h.add(p->capturedAt);
        h.add(p->nextChat);
        h.add(p->guiltyUntil);
        if (p->will > 0.0f) {  // only with a will, so older recordings hash as before
            h.add(p->will);
        }
    }
    if (const Slave* s = reg.try_get<Slave>(e)) {
        h.add(s->suppression);
        h.add(s->enslavedAt);
        h.add(s->nextSuppress);
        h.add(s->homeFaction);
        h.add(s->lastAct.data(), s->lastAct.size());
        h.add(s->cowerUntil);
        h.add(s->attached);
        h.add(s->concubine);
    }
    if (const ArrestOrder* order = reg.try_get<ArrestOrder>(e)) {
        h.add(static_cast<uint32_t>(entt::to_integral(order->by)));
    }
    if (const PrisonBed* bed = reg.try_get<PrisonBed>(e)) {
        h.add(bed->marked);
    }
}

}  // namespace colony
