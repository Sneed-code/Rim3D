#include "ColonySim/Health.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Random.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Traits.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr const char* kHealthThingsKind = "Things";
constexpr float kPulledShare = 0.9f;  // the most of a zone's life a pulled blow takes
constexpr const char* kHealthBodiesKind = "Bodies";
constexpr const char* kHealthBodyPartsKind = "BodyParts";
constexpr const char* kHealthCapacitiesKind = "Capacities";
constexpr const char* kHealthHediffsKind = "Hediffs";
constexpr const char* kHealthDamageTypesKind = "DamageTypes";
constexpr const char* kHealthRulesKind = "Rules";

std::string healthPath(const std::string& base, const char* field) {
    return base.empty() ? std::string(field) : base + "." + field;
}

float healthMean(const std::vector<float>& values) {
    float sum = 0.0f;
    for (const float v : values) {
        sum += v;
    }
    return values.empty() ? 1.0f : sum / static_cast<float>(values.size());
}

}  // namespace

const char* deathCauseName(DeathCause cause) {
    switch (cause) {
        case DeathCause::None: return "";
        case DeathCause::BloodLoss: return "blood loss";
        case DeathCause::VitalPartLost: return "a vital part destroyed";
        case DeathCause::VitalCapacity: return "organ failure";
        case DeathCause::Starvation: return "starvation";
        case DeathCause::Hypothermia: return "hypothermia";
        case DeathCause::Heatstroke: return "heatstroke";
        case DeathCause::Environment: return "exposure";
        case DeathCause::Overdose: return "overdose";
        case DeathCause::Withdrawal: return "withdrawal";
        case DeathCause::Slaughtered: return "slaughtered";
        case DeathCause::Disease: return "illness";
        case DeathCause::Surgery: return "a failed operation";
        case DeathCause::Executed: return "executed";
        case DeathCause::Wounds: return "wounds";
        case DeathCause::PutToDeath: return "put to death";
    }
    return "";
}

// ---- The data, read once from the defs --------------------------------------------------------

class HealthModel {
public:
    struct Part {
        std::string def;
        std::string label;
        std::vector<std::string> groups;  // BodyPartGroups defs, which apparel covers
        int parent = -1;
        int end = 0;  // parts are in depth-first order: this part's children and theirs are (index, end)
        float coverage = 1.0f;     // share of the parent
        float coverageAbs = 1.0f;  // share of the whole body
        float ownOutside = 0.0f;   // its share of hits from outside: its area minus its outside children's
        bool inside = false;
        float hitPoints = 1.0f;
        float bleedRate = 1.0f;
        bool solid = false;
        bool destroyable = true;
        bool lethal = false;
        std::vector<int> children;
    };
    // Body zones (docs/design/body-health.md): sneed's head, torso, arms and legs with their own hit points.
    enum class ZoneKind : uint8_t { Head, Torso, Arm, Leg, Other };
    struct Zone {
        std::string name;
        int root = 0;
        float hp = 100.0f;
        ZoneKind kind = ZoneKind::Other;
    };
    struct Body {
        std::vector<Part> parts;
        std::unordered_map<std::string, std::vector<int>> byDef;
        std::vector<Zone> zones;   // empty: RimWorld's rules
        std::vector<int> zoneOf;   // by part: its zone
        int headZone = -1;
    };
    struct ZoneRule {
        std::string name;
        std::string root;
        float hp = 100.0f;
    };
    enum class Combine : uint8_t { Average, Importance, BestWeighted };
    struct Entry {
        std::string part;
        Combine combine = Combine::Average;
        float weight = 1.0f;
        float bestWeight = 0.75f;
    };
    struct Factor {
        int capacity = -1;
        float weight = 1.0f;
        bool hasMax = false;
        float max = 1.0f;
    };
    struct Limbs {
        bool present = false;
        std::string core;
        std::vector<std::string> segments;
        std::string digit;
        float digitWeight = 0.0f;
    };
    struct Capacity {
        std::string name;
        std::vector<Entry> entries;
        std::vector<Factor> factors;
        Limbs limbs;
        bool hasPain = false;
        float painSlope = 0.0f;
        float painIntercept = 1.0f;
        float painMax = 1.0f;
        bool lethalAtZero = false;
        bool hasDownedBelow = false;
        float downedBelow = 0.0f;
        bool hasDownedAtOrBelow = false;
        float downedAtOrBelow = 0.0f;
    };
    struct Stage {
        float minSeverity = 0.0f;
        float painOffset = 0.0f;  // added to the pawn's pain (a disease's stage)
        bool visible = true;      // false while a disease is too early to notice
        std::vector<std::pair<int, float>> offsets;  // capacity, amount
        std::vector<std::pair<int, float>> maxima;
        float painFactor = 1.0f;  // multiplies the pawn's pain (drugs)
        float workSpeed = 1.0f;   // multiplies its global work speed
        float hunger = 1.0f;      // multiplies how fast its food falls
        float meleeDamage = 1.0f;  // the rest: serums (Health::meleeFactor and on)
        float moveSpeed = 1.0f;
        float incomingDamage = 1.0f;
        float fireDamage = 1.0f;
        float healing = 1.0f;
        bool calm = false;
        bool chained = false;     // a holding platform's chains: it stays down
    };
    struct Hediff {
        float painPerSeverity = 0.0f;
        float bleedRate = 0.0f;
        bool canMerge = false;
        bool permanent = false;   // a scar or old wound: never heals
        bool tendable = true;     // a doctor can tend it (a bruise can't be)
        bool neverScars = false;
        float infectionChance = 0.0f;  // chance a fresh wound of this kind turns infected (H2)
    };
    // A disease def (class Disease) by DefId value (H2).
    struct DiseaseDef {
        bool valid = false;
        float lethal = 1.0f;  // 0: it never kills
        float initialSeverity = 0.001f;
        float gainPerDaySick = 0.0f;
        float notImmunePerDay = 0.0f;
        float immunePerDay = 0.0f;
        float tendPerDayAtQuality1 = 0.0f;
        float tendDurationDays = 1.0f;
        float cureAtTotalQuality = 0.0f;  // above 0: tends add up and cure it at this total
        bool tendable = true;
        bool keepsImmunity = true;
        bool wound = false;  // caused by a wound (infection)
        float restFallFactor = 1.0f;
        float hungerRateFactor = 1.0f;
        bool makesSickThought = true;
        std::vector<Stage> stages;  // by minSeverity
        std::vector<uint8_t> lifeThreatening;
    };
    struct DamageType {
        bool valid = false;
        DefId hediff;
        DefId hediffSolid;
        bool reachesInside = false;
        bool sharp = false;  // any of its mix cuts
        bool bursts = false; // it crushes or blows apart rather than cuts or pierces (a club, a blast)
        bool tears = true;   // false: it only burns or poisons, nothing comes off
    };
    struct Kind {  // a pawn def's body
        int body = -1;
        float healthScale = 1.0f;
        bool mechanical = false;  // `race.mechanical`: no blood, no pain (mechanoids)
        bool monster = false;     // `race.monster`: never downed, loses no part while it lives (monsters.md)
        bool captive = false;     // `race.chitinid`: a free holding platform means it is wanted alive (healthWantedAlive)
    };

    explicit HealthModel(const DefDatabase& defs);
    std::vector<DefId> platforms;  // the buildings that hold a living brood insect

    const DefDatabase& defs;
    std::vector<Body> bodies;
    std::unordered_map<std::string, int> bodyIndex;
    std::vector<Capacity> capacities;
    int movingCapacity = -1;
    int consciousnessCapacity = -1;
    std::vector<Stage> bloodStages;
    float bloodLethal = 1.0f;
    // Environment hediffs (hypothermia...), by DefId value: empty `stages` for any other def.
    struct EnvironmentDef {
        bool valid = false;
        float lethal = 1.0f;  // 0: it never kills
        DeathCause cause = DeathCause::Environment;
        std::vector<Stage> stages;  // by minSeverity
        std::vector<uint8_t> lifeThreatening;
    };
    std::vector<EnvironmentDef> environmentDefs;
    std::vector<DiseaseDef> diseaseDefs;
    std::vector<std::pair<DefId, float>> onsetMtbDays;  // MedicineRules.diseaseOnsetMtbDays
    int bloodFiltrationCapacity = -1;
    DefId missingHediff;
    struct AddedDef {  // a Hediffs def of class AddedPart (H3)
        bool valid = false;
        std::string part;  // the Bodies part def it goes on
        DefId item;
        float efficiency = 1.0f;
        // Artificial limbs (sneed 2026-12-04, docs/design/artificial-limbs.md).
        LimbTier tier = LimbTier::None;  // addedPart.limbTier
        bool wholeLimb = false;          // a whole arm or leg: broken at 0, never lost while the pawn lives
        float staminaFactor = 1.0f;      // what the limb does costs this much stamina
        float damageFactor = 1.0f;       // hits on it do this much damage
        bool freeFit = false;            // a doctor fits it for free, planned on its own for a missing limb
    };
    std::vector<AddedDef> addedDefs;      // by DefId value
    std::vector<DefId> freeFit;           // the free-fit AddedPart defs, by DefId value
    std::vector<Hediff> hediffs;          // by DefId value
    std::vector<DamageType> damageTypes;  // by DefId value
    std::vector<Kind> kinds;              // by DefId value of a Things def

    // Rules (Rules/HealthRules).
    float painShock = 0.8f;
    float naturalHealPerDay = 8.0f;
    float restBonus[3] = {4.0f, 8.0f, 14.0f};  // by RestKind
    float tendBonusLow = 4.0f;
    float tendBonusHigh = 12.0f;
    int64_t healInterval = 864;
    float healFactor = 0.01f;
    float lostPartHpFactor = 2.0f;
    float bloodPerDayPerBleed = 1.0f;
    float bloodRecoveryPerDay = 0.333f;
    float bleedMinForBloodLoss = 0.1f;
    float protagonistFactor = 2.0f;
    // Memories that speed healing while they last (a Thoughts def's `healFactor`: fine and lavish meals, sneed 2026-12-15).
    std::vector<std::pair<std::string, float>> healMemories;
    bool innerHurtsOuter = true;
    // Body zones (HealthRules `zones`, docs/design/body-health.md; sneed's numbers).
    std::vector<std::string> zoneBodies = {"Human"};
    std::vector<ZoneRule> zoneRules = {{"Head", "Neck", 50.0f}, {"Torso", "Torso", 100.0f}, {"Arm", "Shoulder", 50.0f}, {"Leg", "Leg", 75.0f}};
    float zoneDownBelow = 0.25f;      // torso, head or a leg under this: downed
    float zoneManyBelow = 0.5f;       // ...or this many zones under this
    int zoneManyCount = 3;
    float zoneHeadUnconscious = 0.25f;
    float bloodMax = 3000.0f;
    float bloodUnconscious = 1000.0f;
    float zoneBleedAt[3] = {0.75f, 0.5f, 0.25f};
    float zoneBleedPerSecond[3] = {1.0f, 2.0f, 3.0f};  // blood a real second, by those thresholds
    float bloodRegenDelaySeconds = 30.0f;
    float bloodRegenPerSecond = 10.0f;
    float stepsPerRealSecond = 30.0f;
    float protagonistZoneHp = 100.0f;  // the protagonist: never downed, dies when this much damage is on its zones
    bool protagonistDownedDies = false;  // the protagonist who would be knocked out (head or blood) dies instead (docs/design/protagonist.md "Death")
    float patchSeconds[3] = {1.0f, 2.0f, 3.0f};  // patching a zone that bleeds lightly, moderately, heavily (real seconds)
    float patchQuality = 0.3f;                   // the tend quality of a patch
    float coverBlood = 1500.0f;                  // under this a bleeding fighter falls back to cover to patch
    float minMoving = 0.4f;                      // a person on their feet (body zones) limps, never slower than this share
    float crawlMoving = 0.05f;                   // a torso-downed person crawls at this share of its walk (part D)
    // sneed's rules of 2026-11-17 (HealthRules `zones`, body-health.md part F).
    int deadLimbs = 2;                 // this many arms and legs at 0 ...
    float deadLimbsCore = 0.5f;        // ...with the head or the torso at this or less: dead
    float limbSlowBelow = 0.5f;        // an arm or a leg under this slows attacks or the walk ...
    float limbSlowPerShare = 0.5f;     // ...by this for every share of its health under it (both limbs added)
    float healDelaySeconds = 10.0f;    // a zone not hurt for this long (real seconds) and not bleeding ...
    float healPerSecond = 0.001f;      // ...heals this share of its missing hit points a real second
    float healAsleepFactor = 2.0f;     // ...times this asleep
    float healGoneBelow = 0.25f;       // a wound healed down to under this many hit points is gone
    // Dismemberment: the hit that kills takes the struck piece off when it went over what the zone had left by this
    // share of the zone's hit points (0: never).
    float dismemberOverkill = 0.25f;
    float dismemberTorsoSingleHit = 1.0f;  // 1: the torso comes apart only from one hit that alone went far enough past 0
    float wingHitPoints = 30.0f;           // one wing's
    float wingBodyShare = 0.4f;            // of a blow that meets a wing the body under it still gets
    float wingLossWound = 12.0f;           // the wound in the back where one came off
    float dismemberLivingLimbs = 1.0f;     // 1: an arm or a leg comes off a living body too once its pile is big enough (sneed, 2026-11-20)
    float dismemberOutright = 1.0f;        // 1: a pawn killed outright (not downed first) loses the part struck; a torso blow takes the head and every limb (sneed, 2026-11-30)
    float dismemberBlastTear = 0.3f;       // a blast's piece on a living arm or leg doing this share of the zone's hit points tears it off (0: never)
    float pieceDecayDays = 2.0f;       // a severed piece lies this many game days
    std::string dismemberArmWhole = "Arm";
    std::string dismemberArmLower = "Hand";
    std::vector<std::string> dismemberArmLowerAlso = {"Radius"};
    std::string dismemberLegWhole = "Leg";
    std::string dismemberLegLower = "Foot";
    std::vector<std::string> dismemberLegLowerAlso = {"Tibia"};
    std::string dismemberHead = "Head";
    void buildZones();
    // Scars (H1): the chance a healed injury leaves one grows from 0 at scarMinHp hit points lost to scarMax at scarFullHp.
    float scarMax = 0.02f;
    float scarMinHp = 4.0f;
    float scarFullHp = 14.0f;
    float scarSeverity = 1.0f;
    float oldWoundFromHp = 14.0f;
    DefId scarHediff;
    DefId artificialHediff;  // ArtificialDamage: what any hit on an artificial part leaves (artificial-limbs.md)
    DefId oldWoundHediff;
    // Diseases (H2): the infection of a wound and the rest of MedicineRules that applies.
    DefId infectionHediff;
    int64_t diseaseUpdate = 60;
    int64_t infectDelayMin = 12 * kSecondsPerHour;
    int64_t infectDelayMax = 24 * kSecondsPerHour;
    float tendedInfectionFactor0 = 0.85f;  // a tended wound's chance is this at tend quality 0 ...
    float tendedInfectionFactor1 = 0.05f;  // ... falling to this at quality 1
    float infectionCleanlinessSlope = -0.25f;
    float infectionFactorMin = 0.5f;
    float infectionFactorMax = 2.0f;
    float immunityGainByRest[3] = {1.0f, 1.0f, 1.07f};  // by RestKind
    float immunityGainWhenTended = 1.0f;

    const Kind* kindOf(DefId thingDef) const {
        if (!thingDef.valid() || thingDef.value >= kinds.size() || kinds[thingDef.value].body < 0) {
            return nullptr;
        }
        return &kinds[thingDef.value];
    }
    const EnvironmentDef* environmentOf(DefId hediff) const {
        return hediff.valid() && hediff.value < environmentDefs.size() && environmentDefs[hediff.value].valid
                   ? &environmentDefs[hediff.value]
                   : nullptr;
    }
    const DiseaseDef* diseaseOf(DefId hediff) const {
        return hediff.valid() && hediff.value < diseaseDefs.size() && diseaseDefs[hediff.value].valid ? &diseaseDefs[hediff.value]
                                                                                                        : nullptr;
    }
    static int stageIn(const std::vector<Stage>& stages, float severity) {
        int stage = -1;
        for (size_t i = 0; i < stages.size(); ++i) {
            if (severity >= stages[i].minSeverity) {
                stage = static_cast<int>(i);
            }
        }
        return stage;
    }
    int stageOf(float bloodLoss) const {
        int stage = -1;
        for (size_t i = 0; i < bloodStages.size(); ++i) {
            if (bloodLoss >= bloodStages[i].minSeverity) {
                stage = static_cast<int>(i);
            }
        }
        return stage;
    }

private:
    int buildPart(const Def& bodyDef, const std::string& path, int parent, float absCoverage, Body& out);
    // The `stages` of a hediff def, sorted by minSeverity; `lifeThreatening` (optional) gets each
    // stage's flag in the same order.
    static std::vector<Stage> readStages(const Def& def, const std::unordered_map<std::string, int>& capacityOf,
                                         std::vector<uint8_t>* lifeThreatening);
};

std::vector<HealthModel::Stage> HealthModel::readStages(const Def& def, const std::unordered_map<std::string, int>& capacityOf,
                                                         std::vector<uint8_t>* lifeThreatening) {
    struct Flagged {
        Stage stage;
        uint8_t life = 0;
    };
    std::vector<Flagged> flagged;
    for (size_t i = 0, n = def.count("stages"); i < n; ++i) {
        const std::string at = "stages." + std::to_string(i);
        Flagged f;
        Stage& s = f.stage;
        s.minSeverity = static_cast<float>(def.number((at + ".minSeverity").c_str()));
        s.painOffset = static_cast<float>(def.number((at + ".painOffset").c_str()));
        s.visible = def.flag((at + ".visible").c_str(), true);
        f.life = def.flag((at + ".lifeThreatening").c_str()) ? 1 : 0;
        for (const std::string& key : def.keys((at + ".capacityOffsets").c_str())) {
            const auto found = capacityOf.find(key);
            if (found != capacityOf.end()) {
                s.offsets.emplace_back(found->second, static_cast<float>(def.number((at + ".capacityOffsets." + key).c_str())));
            }
        }
        for (const std::string& key : def.keys((at + ".capacityMax").c_str())) {
            const auto found = capacityOf.find(key);
            if (found != capacityOf.end()) {
                s.maxima.emplace_back(found->second, static_cast<float>(def.number((at + ".capacityMax." + key).c_str())));
            }
        }
        s.painFactor = static_cast<float>(def.number((at + ".painFactor").c_str(), 1.0));
        s.workSpeed = static_cast<float>(def.number((at + ".workSpeed").c_str(), 1.0));
        s.hunger = static_cast<float>(def.number((at + ".hunger").c_str(), 1.0));
        s.meleeDamage = static_cast<float>(def.number((at + ".meleeDamage").c_str(), 1.0));
        s.moveSpeed = static_cast<float>(def.number((at + ".moveSpeed").c_str(), 1.0));
        s.incomingDamage = static_cast<float>(def.number((at + ".incomingDamage").c_str(), 1.0));
        s.fireDamage = static_cast<float>(def.number((at + ".fireDamage").c_str(), 1.0));
        s.healing = static_cast<float>(def.number((at + ".healing").c_str(), 1.0));
        s.calm = def.flag((at + ".calm").c_str());
        s.chained = def.flag((at + ".chained").c_str());
        flagged.push_back(std::move(f));
    }
    std::stable_sort(flagged.begin(), flagged.end(),
                     [](const Flagged& a, const Flagged& b) { return a.stage.minSeverity < b.stage.minSeverity; });
    std::vector<Stage> out;
    for (Flagged& f : flagged) {
        out.push_back(std::move(f.stage));
        if (lifeThreatening != nullptr) {
            lifeThreatening->push_back(f.life);
        }
    }
    return out;
}

int HealthModel::buildPart(const Def& bodyDef, const std::string& path, int parent, float absCoverage, Body& out) {
    const int index = static_cast<int>(out.parts.size());
    out.parts.emplace_back();
    {
        Part& p = out.parts.back();
        p.def = bodyDef.text(healthPath(path, "def").c_str());
        p.parent = parent;
        p.coverage = static_cast<float>(bodyDef.number(healthPath(path, "coverage").c_str(), 1.0));
        p.coverageAbs = absCoverage * p.coverage;
        p.inside = bodyDef.text(healthPath(path, "depth").c_str()) == "Inside";
        const Def* partDef = defs.find(kHealthBodyPartsKind, p.def);
        p.label = bodyDef.text(healthPath(path, "label").c_str(), partDef != nullptr ? partDef->label() : p.def);
        if (partDef != nullptr) {
            p.hitPoints = static_cast<float>(partDef->number("hitPoints", 1.0));
            p.bleedRate = static_cast<float>(partDef->number("bleedRate", 1.0));
            p.solid = partDef->flag("solid");
            p.destroyable = partDef->flag("destroyableByDamage", true);
            p.lethal = partDef->flag("lethalIfDestroyed");
        }
        const std::string groupsPath = healthPath(path, "groups");
        for (size_t g = 0; g < bodyDef.count(groupsPath.c_str()); ++g) {
            p.groups.push_back(bodyDef.textAt(groupsPath.c_str(), g));
        }
        out.byDef[p.def].push_back(index);
    }
    const size_t childCount = bodyDef.count(healthPath(path, "parts").c_str());
    for (size_t i = 0; i < childCount; ++i) {
        const float childBase = out.parts[static_cast<size_t>(index)].coverageAbs;
        const int child = buildPart(bodyDef, healthPath(path, "parts") + "." + std::to_string(i), index, childBase, out);
        out.parts[static_cast<size_t>(index)].children.push_back(child);
    }
    Part& p = out.parts[static_cast<size_t>(index)];
    p.end = static_cast<int>(out.parts.size());
    float own = p.coverageAbs;
    for (const int child : p.children) {
        const Part& c = out.parts[static_cast<size_t>(child)];
        if (!c.inside) {
            own -= c.coverageAbs;
        }
    }
    p.ownOutside = std::max(0.0f, own);
    return index;
}

HealthModel::HealthModel(const DefDatabase& database) : defs(database) {
    // Bodies.
    for (const DefId id : defs.idsOfKind(kHealthBodiesKind)) {
        const Def& body = defs.get(id);
        Body built;
        buildPart(body, "corePart", -1, 1.0f, built);
        bodyIndex[body.defName()] = static_cast<int>(bodies.size());
        bodies.push_back(std::move(built));
    }

    // Capacities, in id order.
    const std::vector<DefId> capacityIds = defs.idsOfKind(kHealthCapacitiesKind);
    std::unordered_map<std::string, int> capacityOf;
    for (size_t i = 0; i < capacityIds.size(); ++i) {
        capacityOf[defs.get(capacityIds[i]).defName()] = static_cast<int>(i);
    }
    for (const DefId id : capacityIds) {
        const Def& def = defs.get(id);
        Capacity c;
        c.name = def.defName();
        c.lethalAtZero = def.flag("lethalAtZero");
        c.hasDownedBelow = def.has("downedBelow");
        c.downedBelow = static_cast<float>(def.number("downedBelow"));
        c.hasDownedAtOrBelow = def.has("downedAtOrBelow");
        c.downedAtOrBelow = static_cast<float>(def.number("downedAtOrBelow"));
        for (size_t i = 0, n = def.count("parts"); i < n; ++i) {
            const std::string at = "parts." + std::to_string(i);
            Entry e;
            e.part = def.text((at + ".part").c_str());
            const std::string combine = def.text((at + ".combine").c_str());
            e.combine = combine == "importance"      ? Combine::Importance
                        : combine == "bestWeighted" ? Combine::BestWeighted
                                                     : Combine::Average;
            e.weight = static_cast<float>(def.number((at + ".weight").c_str(), 1.0));
            e.bestWeight = static_cast<float>(def.number((at + ".bestWeight").c_str(), 0.75));
            c.entries.push_back(std::move(e));
        }
        for (size_t i = 0, n = def.count("capacityFactors"); i < n; ++i) {
            const std::string at = "capacityFactors." + std::to_string(i);
            Factor f;
            const auto found = capacityOf.find(def.text((at + ".capacity").c_str()));
            f.capacity = found != capacityOf.end() ? found->second : -1;
            f.weight = static_cast<float>(def.number((at + ".weight").c_str(), 1.0));
            f.hasMax = def.has((at + ".max").c_str());
            f.max = static_cast<float>(def.number((at + ".max").c_str(), 1.0));
            c.factors.push_back(f);
        }
        if (def.has("limbs")) {
            c.limbs.present = true;
            c.limbs.core = def.text("limbs.core");
            for (size_t i = 0, n = def.count("limbs.segments"); i < n; ++i) {
                c.limbs.segments.push_back(def.textAt("limbs.segments", i));
            }
            c.limbs.digit = def.text("limbs.digit");
            c.limbs.digitWeight = static_cast<float>(def.number("limbs.digitWeight"));
        }
        if (def.has("painFactor")) {
            c.hasPain = true;
            c.painSlope = static_cast<float>(def.number("painFactor.slope"));
            c.painIntercept = static_cast<float>(def.number("painFactor.intercept", 1.0));
            c.painMax = static_cast<float>(def.number("painFactor.max", 1.0));
        }
        if (c.name == "Moving") {
            movingCapacity = static_cast<int>(capacities.size());
        } else if (c.name == "Consciousness") {
            consciousnessCapacity = static_cast<int>(capacities.size());
        }
        capacities.push_back(std::move(c));
    }

    // Hediffs and damage types, by def id.
    hediffs.assign(defs.size(), Hediff{});
    damageTypes.assign(defs.size(), DamageType{});
    environmentDefs.assign(defs.size(), EnvironmentDef{});
    diseaseDefs.assign(defs.size(), DiseaseDef{});
    if (const auto found = capacityOf.find("BloodFiltration"); found != capacityOf.end()) {
        bloodFiltrationCapacity = found->second;
    }
    addedDefs.assign(defs.size(), AddedDef{});
    for (const DefId id : defs.idsOfKind(kHealthHediffsKind)) {
        const Def& def = defs.get(id);
        Hediff& h = hediffs[id.value];
        h.painPerSeverity = static_cast<float>(def.number("injuryProps.painPerSeverity"));
        h.bleedRate = static_cast<float>(def.number("injuryProps.bleedRate"));
        h.canMerge = def.flag("injuryProps.canMerge");
        h.permanent = def.flag("permanent");
        h.tendable = def.flag("tendable", true);
        h.neverScars = def.flag("neverScars");
        h.infectionChance = static_cast<float>(def.number("infectionChance"));
        if (def.defName() == "Scar") {
            scarHediff = id;
        } else if (def.defName() == "ArtificialDamage") {
            artificialHediff = id;
        } else if (def.defName() == "OldWound") {
            oldWoundHediff = id;
        }
        if (def.text("hediffClass") == "AddedPart") {
            AddedDef& a = addedDefs[id.value];
            a.valid = true;
            a.part = def.text("addedPart.part");
            a.item = defs.idOf(kHealthThingsKind, def.text("addedPart.item"));
            a.efficiency = static_cast<float>(def.number("addedPart.efficiency", 1.0));
            const std::string tier = def.text("addedPart.limbTier");
            a.tier = tier == "Wooden"       ? LimbTier::Wooden
                     : tier == "Prosthetic" ? LimbTier::Prosthetic
                     : tier == "Mechanical" ? LimbTier::Mechanical
                     : tier == "Bionic"     ? LimbTier::Bionic
                     : tier == "Archotech"  ? LimbTier::Archotech
                                            : LimbTier::None;
            a.wholeLimb = def.flag("addedPart.wholeLimb");
            a.staminaFactor = static_cast<float>(def.number("addedPart.staminaFactor", 1.0));
            a.damageFactor = static_cast<float>(def.number("addedPart.damageFactor", 1.0));
            a.freeFit = def.flag("addedPart.freeFit");
            if (a.freeFit) {
                freeFit.push_back(id);
            }
        }
        if (def.defName() == "MissingBodyPart") {
            missingHediff = id;
        } else if (def.defName() == "BloodLoss") {
            bloodLethal = static_cast<float>(def.number("lethalSeverity", 1.0));
            bloodStages = readStages(def, capacityOf, nullptr);
        } else if (def.text("hediffClass") == "Environment") {
            EnvironmentDef& e = environmentDefs[id.value];
            e.valid = true;
            e.lethal = static_cast<float>(def.number("lethalSeverity", 1.0));
            e.cause = def.defName() == "Hypothermia"  ? DeathCause::Hypothermia
                      : def.defName() == "Heatstroke" ? DeathCause::Heatstroke
                                                      : def.text("deathCause") == "Overdose"     ? DeathCause::Overdose
                                                      : def.text("deathCause") == "Withdrawal"   ? DeathCause::Withdrawal
                                                                                                 : DeathCause::Environment;
            e.stages = readStages(def, capacityOf, &e.lifeThreatening);
        } else if (def.text("hediffClass") == "Disease") {
            DiseaseDef& d = diseaseDefs[id.value];
            d.valid = true;
            d.lethal = static_cast<float>(def.number("lethalSeverity", 1.0));
            d.initialSeverity = static_cast<float>(def.number("initialSeverity", d.initialSeverity));
            d.gainPerDaySick = static_cast<float>(def.number("immunity.gainPerDaySick"));
            d.notImmunePerDay = static_cast<float>(def.number("immunity.severityPerDayNotImmune"));
            d.immunePerDay = static_cast<float>(def.number("immunity.severityPerDayImmune"));
            d.tendPerDayAtQuality1 = static_cast<float>(def.number("tend.severityPerDayAtQuality1"));
            d.tendDurationDays = std::max(0.01f, static_cast<float>(def.number("tend.durationDays", 1.0)));
            d.cureAtTotalQuality = static_cast<float>(def.number("tend.cureAtTotalQuality"));
            d.tendable = def.flag("tendable", true);
            d.keepsImmunity = def.flag("keepsImmunity", true);
            d.wound = def.text("caused") == "wound";
            d.restFallFactor = static_cast<float>(def.number("restFallFactor", 1.0));
            d.hungerRateFactor = static_cast<float>(def.number("hungerRateFactor", 1.0));
            d.makesSickThought = def.flag("makesSickThought", true);
            d.stages = readStages(def, capacityOf, &d.lifeThreatening);
            if (def.defName() == "Infection") {
                infectionHediff = id;
            }
        }
    }
    for (const DefId id : defs.idsOfKind(kHealthDamageTypesKind)) {
        const Def& def = defs.get(id);
        DamageType& d = damageTypes[id.value];
        d.valid = true;
        d.hediff = defs.idOf(kHealthHediffsKind, def.text("hediff"));
        d.hediffSolid = defs.idOf(kHealthHediffsKind, def.text("hediffSolid"));
        d.reachesInside = def.flag("reachesInside");
        d.sharp = def.number("mix.sharp") > 0.0;
        d.bursts = def.number("mix.blunt") >= 0.5 && def.defName() != "Bullet";
        d.tears = def.number("mix.elemental") < 1.0;
    }

    // Which pawn defs have a body.
    kinds.assign(defs.size(), Kind{});
    for (const DefId id : defs.idsOfKind(kHealthThingsKind)) {
        const Def& def = defs.get(id);
        if (def.text("facility.kind") == "Platform") {
            platforms.push_back(id);
        }
        const auto found = bodyIndex.find(def.text("race.body"));
        if (found != bodyIndex.end()) {
            kinds[id.value].body = found->second;
            kinds[id.value].healthScale = std::max(0.01f, static_cast<float>(def.number("race.baseHealthScale", 1.0)));
            kinds[id.value].monster = def.flag("race.monster");
            kinds[id.value].captive = def.flag("race.chitinid");
            kinds[id.value].mechanical = def.flag("race.mechanical") || def.flag("race.unfeeling");  // unfeeling: the Guess (party-line.md)
        }
    }

    for (const DefId id : defs.idsOfKind("Thoughts")) {
        const Def& def = defs.get(id);
        if (const double factor = def.number("healFactor", 0.0); factor > 0.0) {
            healMemories.emplace_back(def.defName(), static_cast<float>(factor));
        }
    }

    // Rules.
    if (const Def* rules = defs.find(kHealthRulesKind, "HealthRules")) {
        painShock = static_cast<float>(rules->number("painShockThreshold", painShock));
        naturalHealPerDay = static_cast<float>(rules->number("naturalHealPerDay", naturalHealPerDay));
        restBonus[0] = static_cast<float>(rules->number("restHealBonusPerDay.Ground", restBonus[0]));
        restBonus[1] = static_cast<float>(rules->number("restHealBonusPerDay.Bed", restBonus[1]));
        restBonus[2] = static_cast<float>(rules->number("restHealBonusPerDay.HospitalBed", restBonus[2]));
        tendBonusLow = static_cast<float>(rules->number("tendedHealBonusPerDay.atQuality0", tendBonusLow));
        tendBonusHigh = static_cast<float>(rules->number("tendedHealBonusPerDay.atQuality1", tendBonusHigh));
        healInterval = std::max<int64_t>(
            1, static_cast<int64_t>(std::llround(rules->number("healIntervalHours", 0.24) * static_cast<double>(kSecondsPerHour))));
        healFactor = static_cast<float>(rules->number("healPerIntervalFactor", healFactor));
        lostPartHpFactor = static_cast<float>(rules->number("lostPartBleedHpFactor", lostPartHpFactor));
        bloodPerDayPerBleed = static_cast<float>(rules->number("bloodLossPerDayPerBleedRate", bloodPerDayPerBleed));
        bloodRecoveryPerDay = static_cast<float>(rules->number("bloodLossRecoveryPerDay", bloodRecoveryPerDay));
        bleedMinForBloodLoss = static_cast<float>(rules->number("bleedRateMinForBloodLoss", bleedMinForBloodLoss));
        protagonistFactor = static_cast<float>(rules->number("protagonistPartHitPointsFactor", protagonistFactor));
        innerHurtsOuter = rules->flag("innerInjuryAlsoHurtsOuter", innerHurtsOuter);
        scarMax = static_cast<float>(rules->number("scarChance.max", scarMax));
        scarMinHp = static_cast<float>(rules->number("scarChance.minHpLost", scarMinHp));
        scarFullHp = static_cast<float>(rules->number("scarChance.fullAtHpLost", scarFullHp));
        scarSeverity = static_cast<float>(rules->number("scarSeverity", scarSeverity));
        oldWoundFromHp = static_cast<float>(rules->number("oldWoundFromHpLost", oldWoundFromHp));
        if (rules->has("zones")) {
            zoneBodies.clear();
            for (size_t i = 0; i < rules->count("zones.bodies"); ++i) {
                zoneBodies.push_back(rules->textAt("zones.bodies", i));
            }
            if (rules->has("zones.list")) {
                zoneRules.clear();
                for (size_t i = 0; i < rules->count("zones.list"); ++i) {
                    const std::string at = "zones.list." + std::to_string(i);
                    zoneRules.push_back(ZoneRule{rules->text((at + ".name").c_str()), rules->text((at + ".root").c_str()),
                                                 static_cast<float>(rules->number((at + ".hp").c_str(), 100.0))});
                }
            }
            const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, out)); };
            num("zones.downBelow", zoneDownBelow);
            num("zones.manyBelow", zoneManyBelow);
            zoneManyCount = static_cast<int>(rules->integer("zones.manyCount", zoneManyCount));
            num("zones.headUnconsciousBelow", zoneHeadUnconscious);
            num("zones.bloodMax", bloodMax);
            num("zones.bloodUnconscious", bloodUnconscious);
            for (size_t i = 0; i < 3; ++i) {
                zoneBleedAt[i] = static_cast<float>(rules->numberAt("zones.bleedAt", i, zoneBleedAt[i]));
                zoneBleedPerSecond[i] = static_cast<float>(rules->numberAt("zones.bleedPerSecond", i, zoneBleedPerSecond[i]));
            }
            num("zones.bloodRegenDelaySeconds", bloodRegenDelaySeconds);
            num("zones.bloodRegenPerSecond", bloodRegenPerSecond);
            num("zones.stepsPerRealSecond", stepsPerRealSecond);
            num("zones.protagonistHp", protagonistZoneHp);
            protagonistDownedDies = rules->flag("zones.protagonistDownedDies", protagonistDownedDies);
            for (size_t i = 0; i < 3; ++i) {
                patchSeconds[i] = static_cast<float>(rules->numberAt("zones.patchSeconds", i, patchSeconds[i]));
            }
            num("zones.patchQuality", patchQuality);
            num("zones.coverBlood", coverBlood);
            num("zones.minMoving", minMoving);
            num("zones.crawlMoving", crawlMoving);
            deadLimbs = static_cast<int>(rules->integer("zones.deadLimbs", deadLimbs));
            num("zones.deadLimbsCoreAtOrBelow", deadLimbsCore);
            num("zones.limbSlowBelow", limbSlowBelow);
            num("zones.limbSlowPerShare", limbSlowPerShare);
            num("zones.healDelaySeconds", healDelaySeconds);
            num("zones.healPerSecond", healPerSecond);
            num("zones.healAsleepFactor", healAsleepFactor);
            num("zones.healGoneBelow", healGoneBelow);
            num("zones.dismember.overkillShare", dismemberOverkill);
            num("zones.dismember.pieceDecayDays", pieceDecayDays);
            num("zones.dismember.torsoSingleHit", dismemberTorsoSingleHit);
            num("zones.dismember.livingLimbs", dismemberLivingLimbs);
            num("zones.dismember.outrightKill", dismemberOutright);
            num("zones.dismember.blastTear", dismemberBlastTear);
            num("zones.wing.hitPoints", wingHitPoints);
            num("zones.wing.bodyShare", wingBodyShare);
            num("zones.wing.lossWound", wingLossWound);
            const auto word = [&](const char* key, std::string& out) {
                if (rules->has(key)) {
                    out = rules->text(key);
                }
            };
            const auto words = [&](const char* key, std::vector<std::string>& out) {
                if (rules->has(key)) {
                    out.clear();
                    for (size_t i = 0; i < rules->count(key); ++i) {
                        out.push_back(rules->textAt(key, i));
                    }
                }
            };
            word("zones.dismember.arm.whole", dismemberArmWhole);
            word("zones.dismember.arm.lower", dismemberArmLower);
            words("zones.dismember.arm.lowerAlso", dismemberArmLowerAlso);
            word("zones.dismember.leg.whole", dismemberLegWhole);
            word("zones.dismember.leg.lower", dismemberLegLower);
            words("zones.dismember.leg.lowerAlso", dismemberLegLowerAlso);
            word("zones.dismember.head", dismemberHead);
            bloodMax = std::max(1.0f, bloodMax);
            stepsPerRealSecond = std::max(1.0f, stepsPerRealSecond);
        }
    }
    buildZones();
    if (const Def* rules = defs.find(kHealthRulesKind, "MedicineRules")) {
        diseaseUpdate = std::max<int64_t>(1, rules->integer("diseaseUpdateSeconds", diseaseUpdate));
        infectDelayMin = static_cast<int64_t>(std::llround(rules->number("infection.delayHoursMin", 12.0) * static_cast<double>(kSecondsPerHour)));
        infectDelayMax = std::max(infectDelayMin, static_cast<int64_t>(std::llround(rules->number("infection.delayHoursMax", 24.0) * static_cast<double>(kSecondsPerHour))));
        tendedInfectionFactor0 = static_cast<float>(rules->number("infection.tendedChanceFactorAtQuality0", tendedInfectionFactor0));
        tendedInfectionFactor1 = static_cast<float>(rules->number("infection.tendedChanceFactorAtQuality1", tendedInfectionFactor1));
        infectionCleanlinessSlope = static_cast<float>(rules->number("infection.cleanlinessSlope", infectionCleanlinessSlope));
        infectionFactorMin = static_cast<float>(rules->number("infection.chanceFactorMin", infectionFactorMin));
        infectionFactorMax = static_cast<float>(rules->number("infection.chanceFactorMax", infectionFactorMax));
        immunityGainByRest[0] = static_cast<float>(rules->number("immunityGainSpeedByRest.Ground", immunityGainByRest[0]));
        immunityGainByRest[1] = static_cast<float>(rules->number("immunityGainSpeedByRest.Bed", immunityGainByRest[1]));
        immunityGainByRest[2] = static_cast<float>(rules->number("immunityGainSpeedByRest.HospitalBed", immunityGainByRest[2]));
        immunityGainWhenTended = static_cast<float>(rules->number("immunityGainPerDayMultiplierWhenTended", immunityGainWhenTended));
        for (const std::string& key : rules->keys("diseaseOnsetMtbDays")) {
            const DefId disease = defs.idOf(kHealthHediffsKind, key);
            if (disease.valid()) {
                onsetMtbDays.emplace_back(disease, static_cast<float>(rules->number(("diseaseOnsetMtbDays." + key).c_str())));
            }
        }
    }
}

// Body zones (docs/design/body-health.md): each zone rule's root part def starts a zone (every part of that def does:
// two shoulders, two arms); the rule whose root is the body's core part takes everything left over. Every part in a zone
// has its hit points scaled so the zone's root has the zone's hit points.
void HealthModel::buildZones() {
    for (const std::string& name : zoneBodies) {
        const auto found = bodyIndex.find(name);
        if (found == bodyIndex.end()) {
            continue;
        }
        if (bodies[static_cast<size_t>(found->second)].parts.empty()) {
            continue;
        }
        // Zones are for people: a mechanoid on the same body (a lancer) keeps RimWorld's rules on an unzoned copy.
        int copy = -1;
        for (Kind& kind : kinds) {
            if (kind.body == found->second && kind.mechanical) {
                if (copy < 0) {
                    copy = static_cast<int>(bodies.size());
                    bodies.push_back(bodies[static_cast<size_t>(found->second)]);
                }
                kind.body = copy;
            }
        }
        Body& body = bodies[static_cast<size_t>(found->second)];
        body.zoneOf.assign(body.parts.size(), -1);
        const auto kindOf = [](const std::string& n) {
            return n == "Head" ? ZoneKind::Head : n == "Torso" ? ZoneKind::Torso : n == "Arm" ? ZoneKind::Arm : n == "Leg" ? ZoneKind::Leg : ZoneKind::Other;
        };
        const ZoneRule* core = nullptr;
        for (const ZoneRule& rule : zoneRules) {
            if (rule.root == body.parts[0].def) {
                core = &rule;
                continue;
            }
            const auto parts = body.byDef.find(rule.root);
            if (parts == body.byDef.end()) {
                continue;
            }
            for (const int root : parts->second) {
                if (body.zoneOf[static_cast<size_t>(root)] >= 0) {
                    continue;  // inside a zone already
                }
                const int z = static_cast<int>(body.zones.size());
                body.zones.push_back(Zone{rule.name, root, rule.hp, kindOf(rule.name)});
                for (int i = root; i < body.parts[static_cast<size_t>(root)].end; ++i) {
                    body.zoneOf[static_cast<size_t>(i)] = z;
                }
            }
        }
        if (core != nullptr) {
            const int z = static_cast<int>(body.zones.size());
            body.zones.push_back(Zone{core->name, 0, core->hp, kindOf(core->name)});
            for (int& zone : body.zoneOf) {
                if (zone < 0) {
                    zone = z;
                }
            }
        }
        if (body.zones.empty()) {
            body.zoneOf.clear();
            continue;
        }
        for (size_t z = 0; z < body.zones.size(); ++z) {
            const Zone& zone = body.zones[z];
            const float rootHp = body.parts[static_cast<size_t>(zone.root)].hitPoints;
            const float factor = rootHp > 0.0f ? zone.hp / rootHp : 1.0f;
            for (size_t i = 0; i < body.parts.size(); ++i) {
                if (body.zoneOf[i] == static_cast<int>(z)) {
                    body.parts[i].hitPoints *= factor;
                }
            }
            if (zone.kind == ZoneKind::Head && body.headZone < 0) {
                body.headZone = static_cast<int>(z);
            }
        }
    }
}

// ---- Working out a pawn's state from its injuries ----------------------------------------------

namespace {

// Per-recompute scratch: which parts are gone, how well each works, and the capacities.
struct HealthEval {
    const HealthModel& model;
    const HealthModel::Body& body;
    const Health& health;
    float hpFactor;
    std::vector<float> damage;   // hit points lost per part
    std::vector<uint8_t> gone;   // missing, or under a missing part, or under a fitted artificial part
    std::vector<uint8_t> covered;  // under a fitted artificial part: it stands for them, so they work at full
    std::vector<float> added;    // efficiency of the artificial part fitted on each part, 0 for none
    std::vector<uint8_t> fitted;  // an artificial part is fitted on it (even at 0 efficiency): its wounds neither hurt nor bleed
    std::vector<float> value;    // capacity values, as they are worked out
    std::vector<uint8_t> state;  // 0 not yet, 1 in progress, 2 done
    float pain = 0.0f;
    float bleedPerDay = 0.0f;
    std::vector<float> zoneDamage;  // body zones: hit points lost on each zone's outside parts
    std::vector<float> zoneHealth;  // ...and its health, 0 to 1
    float zoneBleed = 0.0f;         // blood lost a real second, over the zones
    std::vector<uint8_t> zoneLevel;  // ...and each zone's bleeding: 0 none, 1 light, 2 moderate, 3 heavy

    HealthEval(const HealthModel& m, const HealthModel::Body& b, const Health& h, float factor)
        : model(m), body(b), health(h), hpFactor(factor), damage(b.parts.size(), 0.0f), gone(b.parts.size(), 0),
          covered(b.parts.size(), 0), added(b.parts.size(), 0.0f), fitted(b.parts.size(), 0), value(m.capacities.size(), 1.0f), state(m.capacities.size(), 0) {
        for (const MissingPart& missing : h.missing) {
            if (missing.part < body.parts.size()) {
                const int end = body.parts[missing.part].end;
                for (int i = missing.part; i < end; ++i) {
                    gone[static_cast<size_t>(i)] = 1;
                }
            }
        }
        // A fitted artificial part works whether or not the natural one is there, and stands for everything under it.
        for (const AddedPart& a : h.added) {
            if (a.part >= body.parts.size() || !a.hediff.valid() || a.hediff.value >= model.addedDefs.size()) {
                continue;
            }
            added[a.part] = std::max(0.0f, model.addedDefs[a.hediff.value].efficiency);
            fitted[a.part] = 1;
            const int end = body.parts[a.part].end;
            for (int i = a.part + 1; i < end; ++i) {
                gone[static_cast<size_t>(i)] = 1;
                covered[static_cast<size_t>(i)] = 1;
            }
        }
        for (const AddedPart& a : h.added) {
            if (a.part < body.parts.size() && added[a.part] > 0.0f) {
                gone[a.part] = 0;
            }
        }
        for (const Injury& injury : h.injuries) {
            if (injury.part < damage.size()) {
                damage[injury.part] += injury.severity;
            }
        }
    }

    float maxHp(int part) const { return body.parts[static_cast<size_t>(part)].hitPoints * hpFactor; }
    // The share of its hit points a part has left, 0 if it is gone.
    float hpFraction(int part) const {
        if (gone[static_cast<size_t>(part)] != 0) {
            return 0.0f;
        }
        const float max = maxHp(part);
        return std::clamp((max - damage[static_cast<size_t>(part)]) / max, 0.0f, 1.0f);
    }
    // How well a part works. An artificial part has its own number, which a bionic one puts above 1.
    float efficiency(int part) const {
        const size_t i = static_cast<size_t>(part);
        if (covered[i] != 0) {
            return 1.0f;
        }
        const float fraction = hpFraction(part);
        return added[i] > 0.0f ? added[i] * fraction : fraction;
    }

    // Efficiencies of every part of a def in the body, or of those under `core` (exclusive).
    std::vector<float> efficiencies(const std::string& def, int core = -1) const {
        std::vector<float> out;
        const auto found = body.byDef.find(def);
        if (found == body.byDef.end()) {
            return out;
        }
        for (const int part : found->second) {
            if (core < 0 || (part > core && part < body.parts[static_cast<size_t>(core)].end)) {
                out.push_back(efficiency(part));
            }
        }
        return out;
    }

    void workOutPainAndBleeding() {
        for (const Injury& injury : health.injuries) {
            if (injury.part >= body.parts.size() || !injury.hediff.valid() || injury.hediff.value >= model.hediffs.size()) {
                continue;
            }
            if (fitted[injury.part] != 0) {
                continue;  // an artificial part feels nothing and does not bleed (artificial-limbs.md)
            }
            const HealthModel::Hediff& h = model.hediffs[injury.hediff.value];
            pain += injury.severity * h.painPerSeverity;
            if (!injury.tended()) {
                bleedPerDay += injury.severity * h.bleedRate * body.parts[injury.part].bleedRate;
            }
        }
        if (model.missingHediff.valid()) {
            const HealthModel::Hediff& h = model.hediffs[model.missingHediff.value];
            for (const MissingPart& missing : health.missing) {
                if (missing.part >= body.parts.size() || missing.tended() || fitted[missing.part] != 0) {
                    continue;
                }
                const float lost = maxHp(missing.part);
                pain += lost * h.painPerSeverity;
                bleedPerDay += lost * model.lostPartHpFactor * h.bleedRate * body.parts[missing.part].bleedRate;
            }
        }
    }

    // Body zones (docs/design/body-health.md): a zone's damage is what its outside parts lost (an inside hit hurts the
    // outside part over it too, so each blow counts once), a lost part its full hit points. A zone at 75% or less with an
    // untended bleeding wound (or lost part) in it bleeds 1, 2 or 3 blood a real second.
    void workOutZones() {
        const size_t count = body.zones.size();
        zoneDamage.assign(count, 0.0f);
        zoneHealth.assign(count, 1.0f);
        std::vector<uint8_t> open(count, 0);
        for (size_t p = 0; p < body.parts.size(); ++p) {
            const int z = body.zoneOf[p];
            if (z < 0 || gone[p] != 0 || covered[p] != 0 || (body.parts[p].inside && model.innerHurtsOuter)) {
                continue;
            }
            zoneDamage[static_cast<size_t>(z)] += std::min(damage[p], maxHp(static_cast<int>(p)));
        }
        for (const MissingPart& missing : health.missing) {
            if (missing.part >= body.parts.size()) {
                continue;
            }
            const int parent = body.parts[missing.part].parent;
            const int z = body.zoneOf[missing.part];
            if (z < 0 || (parent >= 0 && gone[static_cast<size_t>(parent)] != 0)) {
                continue;  // under a lost part: that one counts
            }
            if (fitted[missing.part] != 0) {
                continue;  // an artificial part stands for it: its own damage counted above
            }
            zoneDamage[static_cast<size_t>(z)] += maxHp(static_cast<int>(missing.part));
            open[static_cast<size_t>(z)] = open[static_cast<size_t>(z)] != 0 || !missing.tended() ? 1 : 0;
        }
        for (const Injury& injury : health.injuries) {
            // Only wounds that bleed (cuts, stabs, gunshots: not bruises or burns) keep a zone bleeding.
            const bool bleeds = injury.hediff.valid() && injury.hediff.value < model.hediffs.size() &&
                                model.hediffs[injury.hediff.value].bleedRate > 0.0f;
            if (bleeds && injury.part < body.parts.size() && body.zoneOf[injury.part] >= 0 && gone[injury.part] == 0 &&
                fitted[injury.part] == 0 && !injury.tended()) {
                open[static_cast<size_t>(body.zoneOf[injury.part])] = 1;
            }
        }
        zoneBleed = 0.0f;
        zoneLevel.assign(count, 0);
        for (size_t z = 0; z < count; ++z) {
            const float hp = body.zones[z].hp * hpFactor;
            zoneHealth[z] = hp > 0.0f ? std::clamp(1.0f - zoneDamage[z] / hp, 0.0f, 1.0f) : 1.0f;
            if (open[z] == 0) {
                continue;
            }
            for (int level = 2; level >= 0; --level) {
                if (zoneHealth[z] <= model.zoneBleedAt[level]) {
                    zoneBleed += model.zoneBleedPerSecond[level];
                    zoneLevel[z] = static_cast<uint8_t>(level + 1);
                    break;
                }
            }
        }
    }

    float capacity(int index) {
        const size_t i = static_cast<size_t>(index);
        if (state[i] == 2) {
            return value[i];
        }
        if (state[i] == 1) {
            return 1.0f;  // a cycle in the defs: ignore the edge
        }
        state[i] = 1;
        const HealthModel::Capacity& c = model.capacities[i];
        float v = 1.0f;
        if (c.limbs.present) {
            v *= limbs(c.limbs);
        }
        for (const HealthModel::Entry& entry : c.entries) {
            const std::vector<float> eff = efficiencies(entry.part);
            if (eff.empty()) {
                continue;
            }
            switch (entry.combine) {
                case HealthModel::Combine::Average:
                    v *= healthMean(eff);
                    break;
                case HealthModel::Combine::Importance:
                    v *= 1.0f + (healthMean(eff) - 1.0f) * entry.weight;
                    break;
                case HealthModel::Combine::BestWeighted: {
                    if (eff.size() == 1) {
                        v *= eff[0];
                        break;
                    }
                    const size_t best = static_cast<size_t>(std::max_element(eff.begin(), eff.end()) - eff.begin());
                    float rest = 0.0f;
                    for (size_t k = 0; k < eff.size(); ++k) {
                        rest += k == best ? 0.0f : eff[k];
                    }
                    rest /= static_cast<float>(eff.size() - 1);
                    v *= eff[best] * entry.bestWeight + rest * (1.0f - entry.bestWeight);
                    break;
                }
            }
        }
        for (const HealthModel::Factor& f : c.factors) {
            if (f.capacity < 0) {
                continue;
            }
            float other = capacity(f.capacity);
            if (f.hasMax) {
                other = std::min(other, f.max);
            }
            v *= 1.0f + (other - 1.0f) * f.weight;
        }
        if (c.hasPain) {
            v *= std::min(c.painMax, c.painIntercept + c.painSlope * pain);
        }
        // RimWorld's order (PawnCapacityUtility): the offsets of every stage that touches the capacity (blood loss, cold,
        // illness) are added up first, and the lowest of their caps comes last. Capping stage by stage let one stage's
        // offset push a capped value under the cap: an extreme infection (at most 0.1) and food poisoning (-0.1) made
        // consciousness 0 and killed the pawn (year run, seed 1).
        float offsets = 0.0f;
        float cap = std::numeric_limits<float>::max();
        const auto add = [&](const HealthModel::Stage& s) {
            for (const auto& [which, offset] : s.offsets) {
                offsets += which == index ? offset : 0.0f;
            }
            for (const auto& [which, maximum] : s.maxima) {
                cap = which == index ? std::min(cap, maximum) : cap;
            }
        };
        // With body zones blood loss works by sneed's thresholds (unconscious at 1000), not RimWorld's stages.
        const int stage = body.zones.empty() ? model.stageOf(health.bloodLoss) : -1;
        if (stage >= 0) {
            add(model.bloodStages[static_cast<size_t>(stage)]);
        }
        for (const EnvironmentHediff& env : health.environment) {
            const HealthModel::EnvironmentDef* def = model.environmentOf(env.def);
            const int envStage = def != nullptr ? HealthModel::stageIn(def->stages, env.severity) : -1;
            if (envStage >= 0) {
                add(def->stages[static_cast<size_t>(envStage)]);
            }
        }
        for (const Disease& disease : health.diseases) {
            const HealthModel::DiseaseDef* def = model.diseaseOf(disease.def);
            const int diseaseStage = def != nullptr ? HealthModel::stageIn(def->stages, disease.severity) : -1;
            if (diseaseStage >= 0) {
                add(def->stages[static_cast<size_t>(diseaseStage)]);
            }
        }
        v = std::min(v + offsets, cap);
        value[i] = std::max(0.0f, v);
        state[i] = 2;
        return value[i];
    }

    // Each limb (a leg, an arm): its core part's efficiency times each segment's, times a share
    // for its digits (toes, fingers); the capacity is the mean over the limbs.
    float limbs(const HealthModel::Limbs& limb) const {
        const auto cores = body.byDef.find(limb.core);
        if (cores == body.byDef.end() || cores->second.empty()) {
            return 1.0f;
        }
        float sum = 0.0f;
        for (const int core : cores->second) {
            float e = efficiency(core);
            for (const std::string& segment : limb.segments) {
                const std::vector<float> eff = efficiencies(segment, core);
                if (!eff.empty()) {
                    e *= healthMean(eff);
                }
            }
            const std::vector<float> digits = efficiencies(limb.digit, core);
            if (!digits.empty()) {
                e *= (1.0f - limb.digitWeight) + limb.digitWeight * healthMean(digits);
            }
            sum += e;
        }
        return sum / static_cast<float>(cores->second.size());
    }
};

}  // namespace

// ---- HealthSystem ---------------------------------------------------------------------------------

HealthSystem::HealthSystem(Things& things) : things_(things), model_(std::make_unique<HealthModel>(things.defs())) {}

HealthSystem::~HealthSystem() = default;

namespace {

const HealthModel::Kind* healthKindOf(const HealthModel& model, const entt::registry& reg, Entity pawn) {
    if (!reg.valid(pawn) || !reg.all_of<Thing, Health>(pawn)) {
        return nullptr;
    }
    return model.kindOf(reg.get<Thing>(pawn).def);
}

// Brood insects are monsters that can be kept. While a holding platform stands free they go down as other animals do, so there is
// something to carry to it; one that lies there, or hangs in chains, stays an animal until it is on its feet again.
bool healthWantedAlive(const HealthModel& model, const HealthModel::Kind& kind, const entt::registry& reg, const Health& health) {
    if (!kind.captive) {
        return false;
    }
    if (health.downed) {
        return true;
    }
    for (const auto [e, facility, thing] : reg.view<const Facility, const Thing>().each()) {
        if (facility.held == kNoEntity && std::find(model.platforms.begin(), model.platforms.end(), thing.def) != model.platforms.end()) {
            return true;
        }
    }
    return false;
}

float healthHpFactor(const HealthModel& model, const HealthModel::Body& body, const Health& health) {
    // With body zones the protagonist has its own rule (protagonistZoneHp) instead of doubled parts.
    return (health.protagonist && body.zones.empty() ? model.protagonistFactor : 1.0f) * health.stageHp * health.lineageHp * health.levelHp;
}

// Whether a disease has reached a stage the pawn would notice.
bool healthDiseaseVisible(const HealthModel& model, const Disease& disease) {
    const HealthModel::DiseaseDef* def = model.diseaseOf(disease.def);
    const int stage = def != nullptr ? HealthModel::stageIn(def->stages, disease.severity) : -1;
    return stage >= 0 && def->stages[static_cast<size_t>(stage)].visible;
}

// A doctor can tend it now: it can be tended, shows, and no tend is still working.
bool healthDiseaseNeedsTending(const HealthModel& model, const Disease& disease, int64_t now) {
    const HealthModel::DiseaseDef* def = model.diseaseOf(disease.def);
    return def != nullptr && def->tendable && healthDiseaseVisible(model, disease) && disease.tendedUntil <= now;
}

}  // namespace

bool HealthSystem::tracks(Entity pawn) const { return healthKindOf(*model_, things_.registry(), pawn) != nullptr; }

int HealthSystem::partCount(DefId pawnDef) const {
    const HealthModel::Kind* kind = model_->kindOf(pawnDef);
    return kind != nullptr ? static_cast<int>(model_->bodies[static_cast<size_t>(kind->body)].parts.size()) : 0;
}

std::vector<std::string> HealthSystem::partLabels(DefId pawnDef) const {
    std::vector<std::string> labels;
    if (const HealthModel::Kind* kind = model_->kindOf(pawnDef)) {
        for (const HealthModel::Part& p : model_->bodies[static_cast<size_t>(kind->body)].parts) {
            labels.push_back(p.label);
        }
    }
    return labels;
}

DefId HealthSystem::damageTypeId(const std::string& name) const {
    return things_.defs().idOf(kHealthDamageTypesKind, name);
}

bool HealthSystem::incapacitated(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Health>(pawn) && reg.get<Health>(pawn).incapacitated();
}

std::vector<std::string> HealthSystem::zoneNames(Entity pawn) const {
    std::vector<std::string> out;
    if (const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn)) {
        for (const HealthModel::Zone& zone : model_->bodies[static_cast<size_t>(kind->body)].zones) {
            out.push_back(zone.name);
        }
    }
    return out;
}

float HealthSystem::zoneHealth(Entity pawn, int zone) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn) || zone < 0) {
        return 1.0f;
    }
    const std::vector<float>& zones = reg.get<Health>(pawn).zones;
    return static_cast<size_t>(zone) < zones.size() ? zones[static_cast<size_t>(zone)] : 1.0f;
}

float HealthSystem::partZoneHp(Entity pawn, int part) const {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    if (kind == nullptr || part < 0) {
        return 0.0f;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (static_cast<size_t>(part) >= body.zoneOf.size() || body.zoneOf[static_cast<size_t>(part)] < 0) {
        return 0.0f;
    }
    const Health* health = things_.registry().try_get<Health>(pawn);
    return body.zones[static_cast<size_t>(body.zoneOf[static_cast<size_t>(part)])].hp * (health != nullptr ? health->levelHp : 1.0f);  // the main character's level
}

int HealthSystem::partZone(Entity pawn, int part) const {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    if (kind == nullptr || part < 0) {
        return -1;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    return static_cast<size_t>(part) < body.zoneOf.size() ? body.zoneOf[static_cast<size_t>(part)] : -1;
}

float HealthSystem::blood(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn)) {
        return model_->bloodMax;
    }
    return model_->bloodMax * std::clamp(1.0f - reg.get<Health>(pawn).bloodLoss, 0.0f, 1.0f);
}

int HealthSystem::zoneBleedLevel(Entity pawn, int zone) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn) || zone < 0) {
        return 0;
    }
    const Health& health = reg.get<Health>(pawn);
    return !health.dead && static_cast<size_t>(zone) < health.zoneBleeds.size() ? health.zoneBleeds[static_cast<size_t>(zone)] : 0;
}

int HealthSystem::worstBleedingZone(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn) || reg.get<Health>(pawn).dead) {
        return -1;
    }
    const std::vector<uint8_t>& levels = reg.get<Health>(pawn).zoneBleeds;
    int best = -1;
    for (size_t z = 0; z < levels.size(); ++z) {
        if (levels[z] > 0 && (best < 0 || levels[z] > levels[static_cast<size_t>(best)])) {
            best = static_cast<int>(z);
        }
    }
    return best;
}

int HealthSystem::patchZone(Entity pawn, int zone, float quality) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || reg.get<Health>(pawn).dead || zone < 0) {
        return 0;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (static_cast<size_t>(zone) >= body.zones.size()) {
        return 0;
    }
    Health& health = reg.get<Health>(pawn);
    quality = std::max(0.0f, quality);
    int patched = 0;
    for (Injury& injury : health.injuries) {
        const HealthModel::Hediff& h = model_->hediffs[injury.hediff.value];
        if (!injury.tended() && !h.permanent && h.bleedRate > 0.0f && injury.part < body.zoneOf.size() &&
            body.zoneOf[injury.part] == zone) {
            injury.tendQuality = quality;
            ++patched;
        }
    }
    for (MissingPart& missing : health.missing) {
        if (!missing.tended() && missing.part < body.zoneOf.size() && body.zoneOf[missing.part] == zone) {
            missing.tendQuality = quality;
            ++patched;
        }
    }
    if (patched > 0) {
        recompute(pawn, health, true);
    }
    return patched;
}

int HealthSystem::patchSteps(int level) const {
    const int i = std::clamp(level, 1, 3) - 1;
    return std::max(1, static_cast<int>(std::lround(model_->patchSeconds[i] * model_->stepsPerRealSecond)));
}

float HealthSystem::patchQuality() const { return model_->patchQuality; }

float HealthSystem::coverBlood() const { return model_->coverBlood; }

bool HealthSystem::unconscious(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Health>(pawn) && !reg.get<Health>(pawn).dead && reg.get<Health>(pawn).unconscious;
}

bool HealthSystem::downedAwake(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Health>(pawn) && downedAwake(reg.get<Health>(pawn));
}

bool HealthSystem::barelyConscious(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    const int c = model_->consciousnessCapacity;
    if (health == nullptr || c < 0 || static_cast<size_t>(c) >= health->capacities.size()) {
        return false;
    }
    const HealthModel::Capacity& cap = model_->capacities[static_cast<size_t>(c)];
    return cap.hasDownedBelow && health->capacities[static_cast<size_t>(c)] < cap.downedBelow;
}

bool HealthSystem::kill(Entity pawn, DeathCause cause) {
    entt::registry& reg = things_.registry();
    if (!tracks(pawn) || !reg.all_of<Health>(pawn) || reg.get<Health>(pawn).dead || (safe_ && safe_(pawn))) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    die(pawn, health, cause, true, downedAwake(health));
    return true;
}

bool HealthSystem::downedAwake(const Health& health) const {
    // Downed, and its consciousness still above the line where it would go down for that alone (0.3): down from pain
    // or legs, not knocked out.
    if (!health.downed || health.dead) {
        return false;
    }
    if (!health.zones.empty()) {
        return !health.unconscious;  // body zones say it themselves (head under 25% or blood too low: out)
    }
    const int c = model_->consciousnessCapacity;
    if (c < 0 || static_cast<size_t>(c) >= health.capacities.size()) {
        return true;
    }
    const HealthModel::Capacity& cap = model_->capacities[static_cast<size_t>(c)];
    return !cap.hasDownedBelow || health.capacities[static_cast<size_t>(c)] >= cap.downedBelow;
}

void HealthSystem::emit(EventType type, Entity pawn, DefId def, int part, float amount, const char* message) {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event event;
    event.type = type;
    event.thing = pawn;
    event.def = def;
    event.part = part;
    event.amount = amount;
    if (const Position* pos = reg.try_get<Position>(pawn)) {
        event.cell = cellOf(*pos);
    }
    if (message != nullptr) {
        event.message = message;
    }
    events_->push_back(std::move(event));
}

void HealthSystem::stopWalking(Entity pawn) {
    if (Mover* mover = things_.registry().try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

void HealthSystem::die(Entity pawn, Health& health, DeathCause cause, bool announce, bool downedAwake) {
    if (health.dead) {
        return;
    }
    const bool wasDowned = health.downed;
    health.dead = true;
    health.cause = cause;
    health.downed = false;
    health.movingFactor = 0.0f;
    stopWalking(pawn);
    if (announce) {
        emit(EventType::PawnDied, pawn, DefId{}, -1, wasDowned ? (downedAwake ? 1.0f : 2.0f) : 0.0f, deathCauseName(cause));
    }
}

void HealthSystem::derive(int bodyIndex, float healthScale, bool mechanical, bool monster, const HealthMods& mods, Health& health, DeathCause& cause,
                          bool& shouldBeDown, float painShockOffset) const {
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(bodyIndex)];
    HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    eval.workOutPainAndBleeding();
    // The stages of the pawn's environment hediffs (a drug high) scale pain, work speed and hunger.
    float painFactor = 1.0f;
    health.workSpeedFactor = 1.0f;
    health.hungerFactor = 1.0f;
    health.meleeFactor = 1.0f;
    health.moveBoost = 1.0f;
    health.damageTaken = 1.0f;
    health.fireTaken = 1.0f;
    health.healBoost = 1.0f;
    health.calmed = false;
    health.chained = false;
    for (const EnvironmentHediff& env : health.environment) {
        const HealthModel::EnvironmentDef* def = model_->environmentOf(env.def);
        const int stage = def != nullptr ? HealthModel::stageIn(def->stages, env.severity) : -1;
        if (stage >= 0) {
            const HealthModel::Stage& st = def->stages[static_cast<size_t>(stage)];
            painFactor *= st.painFactor;
            health.workSpeedFactor *= st.workSpeed;
            health.hungerFactor *= st.hunger;
            health.meleeFactor *= st.meleeDamage;
            health.moveBoost *= st.moveSpeed;
            health.damageTaken *= st.incomingDamage;
            health.fireTaken *= st.fireDamage;
            health.healBoost *= st.healing;
            health.calmed = health.calmed || st.calm;
            health.chained = health.chained || st.chained;
        }
    }
    health.pain = mechanical ? 0.0f : eval.pain / healthScale * painFactor * mods.painFactor * mods.debuffFactor;
    for (const Disease& disease : health.diseases) {
        const HealthModel::DiseaseDef* def = model_->diseaseOf(disease.def);
        const int stage = def != nullptr ? HealthModel::stageIn(def->stages, disease.severity) : -1;
        if (stage >= 0) {
            health.pain += def->stages[static_cast<size_t>(stage)].painOffset;
        }
    }
    // An Environment hediff's stage pain (tox gas burns the eyes and throat, docs/design/gas.md).
    if (!mechanical) {
        for (const EnvironmentHediff& env : health.environment) {
            const HealthModel::EnvironmentDef* def = model_->environmentOf(env.def);
            const int stage = def != nullptr ? HealthModel::stageIn(def->stages, env.severity) : -1;
            if (stage >= 0) {
                health.pain += def->stages[static_cast<size_t>(stage)].painOffset;
            }
        }
    }
    const bool zoned = !body.zones.empty();
    if (zoned) {
        eval.workOutZones();
        health.zones = eval.zoneHealth;
        health.zoneBleeds = mechanical ? std::vector<uint8_t>(eval.zoneLevel.size(), 0) : eval.zoneLevel;
        // Blood a real second over the 3000 store, as blood loss a day.
        eval.bleedPerDay = eval.zoneBleed * static_cast<float>(kSecondsPerDay) /
                           (model_->stepsPerRealSecond * model_->bloodMax * std::max(model_->bloodPerDayPerBleed, 1e-6f));
    } else {
        health.zones.clear();
        health.zoneBleeds.clear();
        health.unconscious = false;
    }
    // A bigger blood pool (Orcoid +10%) loses the same blood as a smaller share, so every blood-loss stage comes later.
    health.bleedPerDay = mechanical ? 0.0f : eval.bleedPerDay / std::max(0.1f, health.lineageHp);
    health.bloodStage = model_->stageOf(health.bloodLoss);
    // Pain feeds the capacities, so they get the divided value.
    eval.pain = health.pain;
    health.capacities.resize(model_->capacities.size());
    for (size_t i = 0; i < model_->capacities.size(); ++i) {
        health.capacities[i] = geneWorsen(eval.capacity(static_cast<int>(i)), mods.debuffFactor);  // cat-strain: losses a third worse
    }
    if (model_->movingCapacity >= 0 && mods.movingMax < 1.0f) {
        float& moving = health.capacities[static_cast<size_t>(model_->movingCapacity)];
        moving = std::min(moving, mods.movingMax);  // a cap, not a factor: a pawn already slower is unaffected
    }

    cause = DeathCause::None;
    for (size_t p = 0; p < body.parts.size() && cause == DeathCause::None; ++p) {
        if (body.parts[p].lethal && eval.gone[p] != 0) {
            cause = DeathCause::VitalPartLost;
        }
    }
    for (size_t c = 0; c < model_->capacities.size() && cause == DeathCause::None; ++c) {
        if (model_->capacities[c].lethalAtZero && health.capacities[c] <= 0.0f) {
            cause = DeathCause::VitalCapacity;
        }
    }
    if (cause == DeathCause::None && health.bloodLoss >= model_->bloodLethal) {
        cause = DeathCause::BloodLoss;
    }
    for (const EnvironmentHediff& env : health.environment) {
        const HealthModel::EnvironmentDef* def = model_->environmentOf(env.def);
        if (cause == DeathCause::None && def != nullptr && def->lethal > 0.0f && env.severity >= def->lethal) {
            cause = def->cause;
        }
    }
    for (const Disease& disease : health.diseases) {
        const HealthModel::DiseaseDef* def = model_->diseaseOf(disease.def);
        if (cause == DeathCause::None && def != nullptr && def->lethal > 0.0f && disease.severity >= def->lethal) {
            cause = DeathCause::Disease;
        }
    }
    if (zoned) {
        // sneed's rules: torso, head or a leg under 25%, or 3 zones under 50%; unconscious with the head under 25% or
        // 1000 blood or less. The protagonist is never downed and dies when its zones have lost 100 hit points.
        // Dead (sneed, 2026-11-17) with the head or the torso at 0, or with two limbs at 0 and the head or torso at half
        // or less. An arm under half slows attacks, a leg under half the walk: half a percent for every percent under.
        bool down = false;
        bool torsoDown = false;
        bool legDown = false;
        bool headOut = false;
        int low = 0;
        float lost = 0.0f;
        bool coreGone = false;
        bool coreLow = false;
        int limbsGone = 0;
        float armSlow = 0.0f;
        float legSlow = 0.0f;
        for (size_t z = 0; z < body.zones.size(); ++z) {
            const HealthModel::ZoneKind kind = body.zones[z].kind;
            const float f = eval.zoneHealth[z];
            lost += eval.zoneDamage[z];
            if (kind == HealthModel::ZoneKind::Head || kind == HealthModel::ZoneKind::Torso) {
                coreGone = coreGone || f <= 0.0f;
                coreLow = coreLow || f <= model_->deadLimbsCore;
            } else if (kind == HealthModel::ZoneKind::Arm || kind == HealthModel::ZoneKind::Leg) {
                // A broken artificial limb is not a lost one: it does not count towards death (artificial-limbs.md).
                bool artificial = false;
                for (const AddedPart& a : health.added) {
                    artificial = artificial || (a.part < body.zoneOf.size() && body.zoneOf[a.part] == static_cast<int>(z) &&
                                                a.hediff.value < model_->addedDefs.size() && model_->addedDefs[a.hediff.value].wholeLimb);
                }
                limbsGone += f <= 0.0f && !artificial ? 1 : 0;
                (kind == HealthModel::ZoneKind::Arm ? armSlow : legSlow) +=
                    model_->limbSlowPerShare * std::max(0.0f, model_->limbSlowBelow - f) * mods.debuffFactor;
            }
            low += f < model_->zoneManyBelow ? 1 : 0;
            if (f < model_->zoneDownBelow &&
                (kind == HealthModel::ZoneKind::Head || kind == HealthModel::ZoneKind::Torso || kind == HealthModel::ZoneKind::Leg)) {
                down = true;
                torsoDown = torsoDown || kind == HealthModel::ZoneKind::Torso;
                legDown = legDown || kind == HealthModel::ZoneKind::Leg;
            }
            headOut = headOut || (kind == HealthModel::ZoneKind::Head && f < model_->zoneHeadUnconscious);
        }
        health.crawls = false;
        health.limbAttack = std::clamp(1.0f - armSlow, 0.0f, 1.0f);
        health.limbMove = std::clamp(1.0f - legSlow, 0.0f, 1.0f);
        if (health.protagonist) {
            health.unconscious = false;
            shouldBeDown = false;
            if (cause == DeathCause::None && lost >= model_->protagonistZoneHp * eval.hpFactor) {
                cause = DeathCause::Wounds;
            }
            // Knocked out by the head or by blood loss: for now that is death (the rule's flag; a later quest may lift it).
            // Legs and torso never down the protagonist, as before.
            const bool bloodOut = health.bloodLoss >= 1.0f - model_->bloodUnconscious / model_->bloodMax;
            if (cause == DeathCause::None && model_->protagonistDownedDies && (headOut || bloodOut)) {
                cause = bloodOut ? DeathCause::BloodLoss : DeathCause::Wounds;
            }
        } else {
            if (cause == DeathCause::None && (coreGone || (limbsGone >= model_->deadLimbs && coreLow))) {
                cause = DeathCause::Wounds;
            }
            health.unconscious = headOut || health.bloodLoss >= 1.0f - model_->bloodUnconscious / model_->bloodMax;
            shouldBeDown = down || low >= model_->zoneManyCount || health.unconscious;
            // Downed by the torso or by a leg (lost, or under a quarter: sneed 2026-11-24 "if they lose a leg they crawl
            // and cannot fight"), and awake: it drags itself along; downed, it fights no more.
            health.crawls = (torsoDown || legDown) && !health.unconscious;
            if (health.chained) {
                shouldBeDown = true;  // and it can't drag itself off
                health.crawls = false;
            }
        }
        if ((mechanical || monster) && !health.protagonist) {
            // sneed 2026-11-30: "machines never get downed. they just reach a point where they are eventually
            // destroyed": no downing, crawling or knock-out; they fight on until the death rules above destroy them.
            health.unconscious = false;
            health.crawls = false;
            shouldBeDown = false;
        }
        return;
    }
    // Pain never stops a monster (sneed 2026-12-24: "monsters dont get downed they fight to the death").
    shouldBeDown = !monster && (health.chained || health.pain > model_->painShock + painShockOffset);
    for (size_t c = 0; c < model_->capacities.size(); ++c) {
        const HealthModel::Capacity& cap = model_->capacities[c];
        shouldBeDown = shouldBeDown || (cap.hasDownedBelow && health.capacities[c] < cap.downedBelow) ||
                       (cap.hasDownedAtOrBelow && health.capacities[c] <= cap.downedAtOrBelow);
    }
    // A machine on a body without zones is never downed: where it would be, it is destroyed (sneed 2026-11-30).
    // So is a monster: broken as far as this it dies on its feet.
    if ((mechanical || monster) && shouldBeDown && cause == DeathCause::None) {
        cause = DeathCause::Wounds;
    }
    shouldBeDown = shouldBeDown && !monster;
    // A protagonist on a body without zones who would be downed dies instead (the same rule flag).
    if (health.protagonist && model_->protagonistDownedDies && shouldBeDown && cause == DeathCause::None) {
        cause = DeathCause::Wounds;
    }
}

void HealthSystem::recompute(Entity pawn, Health& health, bool announce) {
    health.dirty = false;
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    if (kind == nullptr) {
        return;
    }
    DeathCause cause = DeathCause::None;
    bool shouldBeDown = false;
    HealthMods mods;
    if (mods_) {
        mods_(pawn, mods);
    }
    const bool wasDownedAwake = downedAwake(health);  // before this step's wounds count
    const bool fightsToDeath = kind->monster && !healthWantedAlive(*model_, *kind, things_.registry(), health);
    derive(kind->body, kind->healthScale, kind->mechanical, fightsToDeath, mods, health, cause, shouldBeDown,
           traits_ != nullptr ? traits_->of(pawn).painShockOffset : 0.0f);
    // A zone back above 0 (healed) starts its pile past 0 again. Not while a save loads: the pile is as saved, and the
    // played game clears it at its own next refresh, which the loaded one then repeats (found by the gait PR's faster
    // fighters: a loaded game differed at once).
    for (size_t z = 0; !restoring_ && z < health.zoneOverkill.size() && z < health.zones.size(); ++z) {
        if (health.zones[z] > 0.0f) {
            health.zoneOverkill[z] = 0.0f;
        }
    }

    // Not while a save loads: whoever was about to die dies in the next step, as in the game that was saved, with its message,
    // its body and its mourners.
    if (!health.dead && cause != DeathCause::None && !restoring_) {
        die(pawn, health, cause, announce, wasDownedAwake);
    }
    if (!health.dead) {
        const bool wasDowned = health.downed;
        health.downed = shouldBeDown;
        if (shouldBeDown && !wasDowned && !restoring_) {
            stopWalking(pawn);
        }
        if (announce && shouldBeDown != wasDowned) {
            emit(shouldBeDown ? EventType::PawnDowned : EventType::PawnGotUp, pawn);
        }
        // Up from lying downed (sneed 2026-12-10: "no matter what happens a pawn's animation never resets ... sitting,
        // upside down, getting up, knocked over"): never stood up in a frame. It lies a moment and then gets up with the
        // get-up clip as a knocked-down pawn does (CombatSystem's KnockedDown, side unknown here: Unreal picks the get-up
        // that matches the way the body really lies, docs/design/body-motion.md "Settling").
        entt::registry& reg = things_.registry();
        if (wasDowned && !shouldBeDown && !restoring_ && !kind->mechanical && things_.spawned(pawn) && !reg.all_of<KnockedDown>(pawn)) {
            Posture* posture = reg.try_get<Posture>(pawn);
            if (posture != nullptr) {
                reg.emplace<KnockedDown>(pawn, KnockedDown{1, Stance::Standing, false, -1});
                posture->stance = Stance::Prone;
            }
        }
    }
    health.movingFactor = 0.0f;
    if (!health.incapacitated()) {
        health.movingFactor = model_->movingCapacity >= 0
                                  ? std::clamp(health.capacities[static_cast<size_t>(model_->movingCapacity)], 0.0f, 1.0f)
                                  : 1.0f;
        // Body zones: pain no longer downs a person, so it doesn't leave one crawling on its feet either; a bad leg is a
        // limp (sneed), and a leg under a quarter downs.
        if (!health.zones.empty()) {
            health.movingFactor = std::max(health.movingFactor, model_->minMoving) * health.limbMove;
        }
    } else if (health.crawls && !health.dead) {
        health.movingFactor = model_->crawlMoving;  // part D: downed by the torso, it can still drag itself along
    }
}

void HealthSystem::refresh(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (reg.valid(pawn) && reg.all_of<Health>(pawn)) {
        recompute(pawn, reg.get<Health>(pawn), false);
    }
}

void HealthSystem::refreshAll() {
    entt::registry& reg = things_.registry();
    // Saves before health section 6 do not hold `downed`, so every downed pawn looks newly downed here. It was
    // downed before the save, and whatever path it holds now it held then. A wound still waiting to be worked
    // out (`dirty`, saved) keeps its saved downed flag and stays pending, so the next step downs and announces it.
    restoring_ = true;
    for (const auto [entity, health] : reg.view<Health>().each()) {
        const bool pending = health.dirty;
        const bool downed = health.downed;
        recompute(entity, health, false);
        if (pending) {
            health.downed = downed;
            health.dirty = true;
        }
    }
    restoring_ = false;
}

void HealthSystem::settlePending() {
    restoring_ = true;
    for (const auto [entity, health] : things_.registry().view<Health>().each()) {
        if (health.dirty) {
            const bool downed = health.downed;
            recompute(entity, health, false);
            health.downed = downed;
            health.dirty = true;
        }
    }
    restoring_ = false;
}

// ---- Damage ---------------------------------------------------------------------------------------

namespace {

// Whether the body's trunk burst into gibs: its core part (the torso, part 0) is gone, and everything with it.
bool healthTrunkGone(const Health& health) {
    for (const MissingPart& lost : health.missing) {
        if (lost.part == 0) {
            return true;
        }
    }
    return false;
}

// Whether a body can't live without this part, or something in it.
bool healthVital(const HealthModel::Body& body, int part) {
    for (int i = part; i < body.parts[static_cast<size_t>(part)].end; ++i) {
        if (body.parts[static_cast<size_t>(i)].lethal) {
            return true;
        }
    }
    return false;
}

// A lost part of a dead monster that was crushed or blown to bits: `tendQuality` holds this (nobody tends the dead).
constexpr float kHealthBurstPart = -2.0f;

// Whether zone `z` still has a piece that can come off (dismember's whole arm or leg, or the head).
bool healthZoneCanLose(const HealthModel& model, const HealthModel::Body& body, const Health& health, int z) {
    const HealthModel::Zone& zone = body.zones[static_cast<size_t>(z)];
    const std::string* def = zone.kind == HealthModel::ZoneKind::Arm   ? &model.dismemberArmWhole
                             : zone.kind == HealthModel::ZoneKind::Leg ? &model.dismemberLegWhole
                             : zone.kind == HealthModel::ZoneKind::Head ? &model.dismemberHead
                                                                         : nullptr;
    if (def == nullptr) {
        return zone.kind == HealthModel::ZoneKind::Torso && !healthTrunkGone(health);
    }
    const HealthEval eval(model, body, health, healthHpFactor(model, body, health));
    for (int i = zone.root; i < body.parts[static_cast<size_t>(zone.root)].end; ++i) {
        if (body.parts[static_cast<size_t>(i)].def == *def && eval.gone[static_cast<size_t>(i)] == 0 && body.parts[static_cast<size_t>(i)].destroyable) {
            return true;
        }
    }
    return false;
}

// Picks the part a hit from outside lands on: by how much of the body each outside part
// covers, parts that are gone left out (their share goes to the rest).
int healthPickOutside(const HealthModel::Body& body, const std::vector<uint8_t>& gone, Rng& rng) {
    float total = 0.0f;
    for (size_t i = 0; i < body.parts.size(); ++i) {
        total += (!body.parts[i].inside && gone[i] == 0) ? body.parts[i].ownOutside : 0.0f;
    }
    if (total <= 0.0f) {
        return 0;
    }
    const float roll = rng.unit() * total;
    float acc = 0.0f;
    int last = 0;
    for (size_t i = 0; i < body.parts.size(); ++i) {
        if (body.parts[i].inside || gone[i] != 0 || body.parts[i].ownOutside <= 0.0f) {
            continue;
        }
        acc += body.parts[i].ownOutside;
        last = static_cast<int>(i);
        if (roll < acc) {
            return last;
        }
    }
    return last;
}

// From a part hit, goes in to an organ or bone under it: each step in has the chance of the
// inside children's coverage added up.
int healthGoInside(const HealthModel::Body& body, const std::vector<uint8_t>& gone, int part, Rng& rng) {
    for (;;) {
        float sum = 0.0f;
        for (const int child : body.parts[static_cast<size_t>(part)].children) {
            const HealthModel::Part& c = body.parts[static_cast<size_t>(child)];
            sum += (c.inside && gone[static_cast<size_t>(child)] == 0) ? c.coverage : 0.0f;
        }
        if (sum <= 0.0f) {
            return part;
        }
        const float roll = rng.unit();
        if (roll >= sum) {
            return part;
        }
        float acc = 0.0f;
        int next = part;
        for (const int child : body.parts[static_cast<size_t>(part)].children) {
            const HealthModel::Part& c = body.parts[static_cast<size_t>(child)];
            if (!c.inside || gone[static_cast<size_t>(child)] != 0) {
                continue;
            }
            acc += c.coverage;
            next = child;
            if (roll < acc) {
                break;
            }
        }
        part = next;
    }
}

}  // namespace

bool HealthSystem::applyDamage(Entity pawn, DefId damageType, float amount, int part, Rng& rng) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || (safe_ && safe_(pawn)) || reg.get<Health>(pawn).dead || !(amount > 0.0f) || !damageType.valid() ||
        damageType.value >= model_->damageTypes.size() || !model_->damageTypes[damageType.value].valid) {
        return false;
    }
    const HealthModel::DamageType& type = model_->damageTypes[damageType.value];
    Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));

    int target = part;
    if (part >= 0) {
        if (static_cast<size_t>(part) >= body.parts.size() || eval.gone[static_cast<size_t>(part)] != 0) {
            return false;
        }
    } else {
        target = healthPickOutside(body, eval.gone, rng);
        if (type.reachesInside) {
            target = healthGoInside(body, eval.gone, target, rng);
        }
    }

    return hitPart(pawn, damageType, amount, target, part < 0);
}

bool HealthSystem::applyHit(Entity pawn, DefId damageType, float amount, int part, bool tear) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || (safe_ && safe_(pawn)) || (reg.get<Health>(pawn).dead && !takesCorpseHits(pawn)) || !(amount > 0.0f) || !damageType.valid() ||
        damageType.value >= model_->damageTypes.size() || !model_->damageTypes[damageType.value].valid || part < 0) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const Health& health = reg.get<Health>(pawn);
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    // (A hand under an artificial arm is gone, but the arm stands for it: hitPart sends the hit there.)
    if (static_cast<size_t>(part) >= body.parts.size() || (eval.gone[static_cast<size_t>(part)] != 0 && eval.covered[static_cast<size_t>(part)] == 0)) {
        return false;
    }
    return hitPart(pawn, damageType, amount, part, true, tear);
}

int HealthSystem::goInside(Entity pawn, DefId damageType, int part, Rng& rng) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || part < 0 || !damageType.valid() || damageType.value >= model_->damageTypes.size() ||
        !model_->damageTypes[damageType.value].reachesInside) {
        return part;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const Health& health = reg.get<Health>(pawn);
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    if (static_cast<size_t>(part) >= body.parts.size() || eval.gone[static_cast<size_t>(part)] != 0) {
        return part;
    }
    return healthGoInside(body, eval.gone, part, rng);
}

std::vector<BodyPartInfo> HealthSystem::bodyParts(DefId pawnDef) const {
    std::vector<BodyPartInfo> out;
    if (const HealthModel::Kind* kind = model_->kindOf(pawnDef)) {
        for (const HealthModel::Part& p : model_->bodies[static_cast<size_t>(kind->body)].parts) {
            out.push_back(BodyPartInfo{p.label, p.parent, p.inside, p.ownOutside, p.groups, p.def});
        }
    }
    return out;
}

bool HealthSystem::hitPart(Entity pawn, DefId damageType, float amount, int target, bool hurtOuter, bool tear) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    const HealthModel::DamageType& type = model_->damageTypes[damageType.value];
    Health& health = reg.get<Health>(pawn);
    if (const PawnGenes* genes = reg.try_get<PawnGenes>(pawn)) {
        amount *= genes->effects.damageTaken;  // docs/design/genes.md
    }
    if (traits_ != nullptr) {
        amount *= traits_->of(pawn).damageFactor;  // Tough
    }
    amount *= health.damageTaken;  // metalblood serum
    if (health.fireTaken != 1.0f && model_->defs.get(damageType).text("mix.sub") == "Fire") {
        amount *= health.fireTaken;
    }
    if (talents_ != nullptr) {
        amount *= static_cast<float>(talents_->statFactor(pawn, "damageTaken"));
        amount = talents_->absorb(pawn, amount);
        if (amount <= 0.0f) {
            return false;  // the barrier swallowed it whole
        }
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const bool wingHit = hitWing(pawn, health, target, damageType, amount);
    // Artificial limbs (artificial-limbs.md): a hit on a part an artificial one stands for (the hand of a mechanical arm)
    // lands on the artificial part, which a sturdy one shrugs part of off (addedPart.damageFactor).
    for (const AddedPart& a : health.added) {
        if (a.part < body.parts.size() && target > static_cast<int>(a.part) && target < body.parts[a.part].end) {
            target = a.part;
        }
    }
    bool onArtificial = false;
    for (const AddedPart& a : health.added) {
        if (static_cast<int>(a.part) == target && a.hediff.value < model_->addedDefs.size()) {
            amount *= model_->addedDefs[a.hediff.value].damageFactor;
            onArtificial = true;
        }
    }
    const auto hediffFor = [&](int p) {
        if (onArtificial && p == target && model_->artificialHediff.valid()) {
            return model_->artificialHediff;
        }
        const DefId solid = type.hediffSolid;
        return body.parts[static_cast<size_t>(p)].solid && solid.valid() ? solid : type.hediff;
    };
    // Dismemberment: what the struck zone had left before this hit.
    const int zone = body.zoneOf.empty() ? -1 : body.zoneOf[static_cast<size_t>(target)];
    const bool cuts = !body.zones.empty() && !health.protagonist && model_->dismemberOverkill > 0.0f;
    float zoneLeft = -1.0f;
    if (zone >= 0) {
        if (health.dirty) {
            recompute(pawn, health, true);
            if (health.dead && !cuts) {
                return false;
            }
        }
        if (static_cast<size_t>(zone) < health.zones.size()) {
            zoneLeft = health.zones[static_cast<size_t>(zone)] * body.zones[static_cast<size_t>(zone)].hp * healthHpFactor(*model_, body, health);
            if (tear && health.dead) {
                zoneLeft = 0.0f;
            }
            if (pulledBlow_ && !health.dead) {
                // Something inside hurts what covers it as well, so it may take only half as much.
                const bool twice = hurtOuter && model_->innerHurtsOuter && body.parts[static_cast<size_t>(target)].inside;
                amount = std::min(amount, zoneLeft * (twice ? kPulledShare * 0.5f : kPulledShare));
                if (!(amount > 0.0f)) {
                    return false;
                }
            }
        }
        // Healing waits 10 real seconds from the last hurt (sneed).
        health.zoneHurtAt.resize(body.zones.size(), -1);
        health.zoneHurtAt[static_cast<size_t>(zone)] = clock_ != nullptr ? *clock_ : 0;
    }
    const bool wasDead = health.dead;
    const bool wasDowned = health.downed;
    // A monster loses no part while it lives: a limb with nothing left to give passes the rest of the blow on to the trunk.
    if (kind->monster && !wasDead) {
        const HealthEval now(*model_, body, health, healthHpFactor(*model_, body, health));
        float rest = amount;
        int at = target;
        while (at > 0 && !healthVital(body, at)) {
            const float spare = std::max(0.0f, now.maxHp(at) - now.damage[static_cast<size_t>(at)] - 1.0f);
            if (rest <= spare) {
                break;
            }
            rest -= spare;
            at = body.parts[static_cast<size_t>(at)].parent;
        }
        if (at >= 0 && at != target) {
            damagePart(pawn, health, at, hediffFor(at), rest);
        }
    }
    bool hurt = damagePart(pawn, health, target, hediffFor(target), amount);
    if (hurt && hurtOuter && model_->innerHurtsOuter && body.parts[static_cast<size_t>(target)].inside) {
        int outer = body.parts[static_cast<size_t>(target)].parent;
        while (outer > 0 && body.parts[static_cast<size_t>(outer)].inside) {
            outer = body.parts[static_cast<size_t>(outer)].parent;
        }
        // The covering part may have just been destroyed along with the part hit.
        const HealthEval after(*model_, body, health, healthHpFactor(*model_, body, health));
        if (outer >= 0 && after.gone[static_cast<size_t>(outer)] == 0) {
            damagePart(pawn, health, outer, hediffFor(outer), amount);
        }
    }
    recompute(pawn, health, true);
    if (kind->monster && !wasDead && health.dead) {
        tearDead(pawn, health, damageType, amount, target);
        recompute(pawn, health, false);
    }
    // sneed (2026-11-19): what goes past the zone's 0 stays, hit after hit (many knife blows on a corpse), and once the
    // body is dead a zone with a quarter of its hit points piled up past 0 comes off. The zone hit goes first; on the
    // blow that kills, any other zone already piled high enough comes off with it.
    bool piled = false;
    const float overThisHit = zone >= 0 && zoneLeft >= 0.0f ? std::max(0.0f, amount - zoneLeft) : 0.0f;
    if (cuts && zone >= 0 && zoneLeft >= 0.0f && amount > zoneLeft) {
        health.zoneOverkill.resize(body.zones.size(), 0.0f);
        health.zoneOverkill[static_cast<size_t>(zone)] += amount - zoneLeft;
        piled = true;
    }
    // sneed (2026-11-30): a pawn killed outright by one blow, never downed first, loses the part that blow struck, however
    // little went past 0: the arm or leg (below the elbow or knee when the lower part was struck), the head, or for the
    // torso the head and every limb. What had piled on that zone starts again.
    if (cuts && !wasDead && !wasDowned && health.dead && zone >= 0 && model_->dismemberOutright > 0.0f &&
        healthZoneCanLose(*model_, body, health, zone)) {
        health.zoneOverkill.resize(body.zones.size(), 0.0f);
        if (body.zones[static_cast<size_t>(zone)].kind != HealthModel::ZoneKind::Torso) {
            health.zoneOverkill[static_cast<size_t>(zone)] = 0.0f;  // (the torso keeps its pile: a huge blow still bursts it below)
        }
        dismember(pawn, health, zone, target, overThisHit);
        recompute(pawn, health, false);
    }
    if (cuts && health.dead && zone >= 0 && !health.zoneOverkill.empty()) {
        const float factor = healthHpFactor(*model_, body, health);
        const auto enoughOf = [&](int z) { return model_->dismemberOverkill * body.zones[static_cast<size_t>(z)].hp * factor; };
        int torso = -1;
        for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
            if (body.zones[static_cast<size_t>(z)].kind == HealthModel::ZoneKind::Torso) {
                torso = z;
                break;
            }
        }
        // sneed (2026-11-22): overkill is kept until the body is all in pieces. What a cut limb had piled past its
        // quarter goes on to the torso's pile.
        const auto carry = [&](float excess) {
            if (torso >= 0 && excess > 0.0f && static_cast<size_t>(torso) < health.zoneOverkill.size()) {
                health.zoneOverkill[static_cast<size_t>(torso)] += excess;
            }
        };
        bool cut = false;
        for (int i = -1; i < static_cast<int>(body.zones.size()); ++i) {
            const int z = i < 0 ? zone : i;
            if ((i >= 0 && (z == zone || wasDead)) || static_cast<size_t>(z) >= health.zoneOverkill.size() || z == torso) {
                continue;
            }
            const float pile = health.zoneOverkill[static_cast<size_t>(z)];
            const float enough = enoughOf(z);
            if (pile > 0.0f && !healthZoneCanLose(*model_, body, health, z)) {
                // Nothing more can come off this zone (a shoulder or the neck left after the arm or head went): what piles
                // on it goes to the trunk, or blows on the stumps were lost and the trunk never burst (PC round 4).
                health.zoneOverkill[static_cast<size_t>(z)] = 0.0f;
                carry(pile);
                continue;
            }
            if (pile > 0.0f && pile >= enough) {
                health.zoneOverkill[static_cast<size_t>(z)] = 0.0f;  // what is left of the limb piles up again
                dismember(pawn, health, z, z == zone ? target : body.zones[static_cast<size_t>(z)].root, pile);
                carry(pile - enough);
                cut = true;
            }
        }
        if (torso >= 0 && static_cast<size_t>(torso) < health.zoneOverkill.size()) {
            float& pile = health.zoneOverkill[static_cast<size_t>(torso)];
            const float enough = enoughOf(torso);
            // One hit far enough past 0 on its own (a blast, a huge blow): the torso comes apart, the head and every limb
            // at once (with torsoSingleHit 0, any pile big enough does).
            if (zone == torso && enough > 0.0f && pile >= enough &&
                (model_->dismemberTorsoSingleHit <= 0.0f || overThisHit >= enough)) {
                // What went past that quarter is kept (sneed, 2026-11-22): a hit twice as far past 0 bursts the trunk too.
                pile -= enough;
                dismember(pawn, health, torso, target, overThisHit);
                cut = true;
            }
            // Blows piling up on the trunk (sneed, 2026-11-22: "if torso maxed another limb comes off and so forth until
            // none"): each quarter of the torso's hit points piled past 0 takes off one more limb, the one with the most
            // piled on it (the left before the right), then the head once no limb is left.
            for (int guard = 0; guard < static_cast<int>(body.zones.size()) && enough > 0.0f && pile >= enough; ++guard) {
                int next = -1;
                for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
                    const HealthModel::ZoneKind k = body.zones[static_cast<size_t>(z)].kind;
                    if ((k != HealthModel::ZoneKind::Arm && k != HealthModel::ZoneKind::Leg) || !healthZoneCanLose(*model_, body, health, z)) {
                        continue;
                    }
                    const float zp = static_cast<size_t>(z) < health.zoneOverkill.size() ? health.zoneOverkill[static_cast<size_t>(z)] : 0.0f;
                    if (next < 0 || zp > health.zoneOverkill[static_cast<size_t>(next)]) {
                        next = z;
                    }
                }
                if (next < 0) {
                    for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
                        if (body.zones[static_cast<size_t>(z)].kind == HealthModel::ZoneKind::Head && healthZoneCanLose(*model_, body, health, z)) {
                            next = z;
                            break;
                        }
                    }
                }
                if (next < 0) {
                    // Nothing left to come off but the trunk itself (sneed, 2026-11-22: "keep overkill damage until it
                    // gibs ... until none"): another quarter piled past 0 bursts it into gibs. The body stays as a record
                    // (who died, what they wore) with every part gone: nothing is left to hit, carry or draw.
                    if (healthTrunkGone(health)) {
                        break;
                    }
                    const float burst = pile;
                    pile = 0.0f;
                    destroyPart(pawn, health, 0, burst);
                    emit(EventType::PawnGibbed, pawn, DefId{}, 0, burst);
                    cut = true;
                    break;
                }
                pile -= enough;
                health.zoneOverkill[static_cast<size_t>(next)] = 0.0f;
                dismember(pawn, health, next, body.zones[static_cast<size_t>(next)].root, enough);
                cut = true;
            }
        }
        if (cut) {
            recompute(pawn, health, false);
        }
    } else if (cuts && !health.dead && piled && model_->dismemberLivingLimbs > 0.0f &&
               (body.zones[static_cast<size_t>(zone)].kind == HealthModel::ZoneKind::Arm ||
                body.zones[static_cast<size_t>(zone)].kind == HealthModel::ZoneKind::Leg)) {
        // sneed (2026-11-20): shooting or hacking an arm or a leg again and again takes it off a living body too, at the
        // same pile as on a corpse (the head and torso still only come off the dead).
        const float pile = health.zoneOverkill[static_cast<size_t>(zone)];
        const float enough = model_->dismemberOverkill * body.zones[static_cast<size_t>(zone)].hp * healthHpFactor(*model_, body, health);
        if (pile >= enough) {
            health.zoneOverkill[static_cast<size_t>(zone)] = 0.0f;
            dismember(pawn, health, zone, target, pile);
            recompute(pawn, health, true);
        }
    }
    return hurt || piled || wingHit;
}

bool HealthSystem::blastTear(Entity pawn, int part, float amount) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || (safe_ && safe_(pawn)) || part < 0 || !(amount > 0.0f) || model_->dismemberBlastTear <= 0.0f) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (health.dirty) {
        recompute(pawn, health, true);
    }
    if (health.dead || !cutsUp(health) || static_cast<size_t>(part) >= body.zoneOf.size()) {
        return false;
    }
    const int zone = body.zoneOf[static_cast<size_t>(part)];
    if (zone < 0 || static_cast<size_t>(zone) >= body.zones.size()) {
        return false;
    }
    const HealthModel::Zone& z = body.zones[static_cast<size_t>(zone)];
    if ((z.kind != HealthModel::ZoneKind::Arm && z.kind != HealthModel::ZoneKind::Leg) || !healthZoneCanLose(*model_, body, health, zone) ||
        amount + 1e-3f < model_->dismemberBlastTear * z.hp * healthHpFactor(*model_, body, health)) {
        return false;
    }
    const uint16_t before = severed(pawn);
    health.zoneOverkill.resize(body.zones.size(), 0.0f);
    health.zoneOverkill[static_cast<size_t>(zone)] = 0.0f;
    dismember(pawn, health, zone, part, amount);
    recompute(pawn, health, true);
    return severed(pawn) != before;  // (an artificial limb breaks and stays on)
}

bool HealthSystem::severAt(Entity pawn, int part) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr || part < 0 || (safe_ && safe_(pawn))) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (health.dirty) {
        recompute(pawn, health, true);
    }
    if (!cutsUp(health) || static_cast<size_t>(part) >= body.zoneOf.size()) {
        return false;
    }
    const int zone = body.zoneOf[static_cast<size_t>(part)];
    if (zone < 0 || static_cast<size_t>(zone) >= body.zones.size() || body.zones[static_cast<size_t>(zone)].kind == HealthModel::ZoneKind::Torso ||
        body.zones[static_cast<size_t>(zone)].kind == HealthModel::ZoneKind::Other || !healthZoneCanLose(*model_, body, health, zone)) {
        return false;
    }
    const uint16_t before = severed(pawn);
    health.zoneOverkill.resize(body.zones.size(), 0.0f);
    health.zoneOverkill[static_cast<size_t>(zone)] = 0.0f;
    dismember(pawn, health, zone, part, 0.0f);
    recompute(pawn, health, true);
    return severed(pawn) != before;
}

void HealthSystem::takeHead(Entity pawn) {
    entt::registry& reg = things_.registry();
    Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    const HealthModel::Kind* kind = health != nullptr ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr || !health->dead) {
        return;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
        if (body.zones[static_cast<size_t>(z)].kind == HealthModel::ZoneKind::Head) {
            dismember(pawn, *health, z, body.zones[static_cast<size_t>(z)].root, 0.0f);
        }
    }
    recompute(pawn, *health, true);
    std::erase_if(severedPieces_.pieces, [&](const SeveredPiece& p) { return p.from == pawn && p.bit == kSeveredHead; });
}

bool HealthSystem::cutsUp(const Health& health) const {
    return !health.zones.empty() && !health.protagonist && model_->dismemberOverkill > 0.0f;
}

bool HealthSystem::takesCorpseHits(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return health != nullptr && healthKindOf(*model_, reg, pawn) != nullptr && cutsUp(*health) && !healthTrunkGone(*health);
}

bool HealthSystem::gibbed(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return health != nullptr && health->dead && healthTrunkGone(*health);
}

bool HealthSystem::hasPart(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
        return false;
    }
    const Health& health = reg.get<Health>(pawn);
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    return eval.gone[static_cast<size_t>(part)] == 0;
}

float HealthSystem::zoneOverkill(Entity pawn, int zone) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || zone < 0 || static_cast<size_t>(zone) >= health->zoneOverkill.size()) {
        return 0.0f;
    }
    return health->zoneOverkill[static_cast<size_t>(zone)];
}

// Part F (sneed, 2026-11-17; piled up over hits since 2026-11-19): the zone went far enough past 0. An arm or a leg comes off,
// whole, or below the elbow or the knee when the lower limb was struck; the head comes off; a torso comes apart: the
// head and every limb it still had.
void HealthSystem::dismember(Entity pawn, Health& health, int zone, int struck, float overkill) {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const auto sideOf = [&](int z) {
        int nth = 0;
        for (int i = 0; i < z; ++i) {
            nth += body.zones[static_cast<size_t>(i)].kind == body.zones[static_cast<size_t>(z)].kind ? 1 : 0;
        }
        return nth == 0 ? "left " : "right ";
    };
    // The part of that def in the zone, if it is still there.
    const auto find = [&](int z, const std::string& def) {
        const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
        const int root = body.zones[static_cast<size_t>(z)].root;
        for (int i = root; i < body.parts[static_cast<size_t>(root)].end; ++i) {
            if (body.parts[static_cast<size_t>(i)].def == def && eval.gone[static_cast<size_t>(i)] == 0 &&
                body.parts[static_cast<size_t>(i)].destroyable) {
                return i;
            }
        }
        return -1;
    };
    const auto take = [&](int part, const std::string& what) {
        if (part >= 0) {
            destroyPart(pawn, health, part, overkill);
            emit(EventType::PawnDismembered, pawn, DefId{}, part, overkill, what.c_str());
        }
    };
    const auto takeLimb = [&](int z, bool lowerOnly) {
        const bool arm = body.zones[static_cast<size_t>(z)].kind == HealthModel::ZoneKind::Arm;
        const int whole = find(z, arm ? model_->dismemberArmWhole : model_->dismemberLegWhole);
        const int lower = find(z, arm ? model_->dismemberArmLower : model_->dismemberLegLower);
        const bool takeLower = lowerOnly && lower >= 0;
        take(takeLower ? lower : whole, std::string(sideOf(z)) + (arm ? (takeLower ? "forearm" : "arm") : (takeLower ? "lower leg" : "leg")));
    };
    const uint16_t severedBefore = severed(pawn);
    const HealthModel::Zone& z = body.zones[static_cast<size_t>(zone)];
    // An artificial whole limb on a living body breaks instead (sneed 2026-12-04): it snaps at the top, no blood, no gore,
    // and stays on at 0 hit points until a crafter repairs it. It only comes off a dead body (destroyPart drops it).
    if (!health.dead && (z.kind == HealthModel::ZoneKind::Arm || z.kind == HealthModel::ZoneKind::Leg)) {
        const int limb = zoneArtificialLimb(pawn, health, zone);
        if (limb >= 0) {
            const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
            const float left = eval.maxHp(limb) - eval.damage[static_cast<size_t>(limb)];
            if (left > 0.0f && model_->artificialHediff.valid()) {
                Injury injury;
                injury.part = static_cast<uint16_t>(limb);
                injury.hediff = model_->artificialHediff;
                injury.severity = left;
                health.injuries.push_back(injury);
                health.dirty = true;
            }
            const DefId hediff = addedAt(pawn, limb);
            Event e;
            e.type = EventType::ArtificialLimbBroken;
            e.thing = pawn;
            e.part = limb;
            e.def = hediff;
            e.count = hediff.valid() && hediff.value < model_->addedDefs.size() ? static_cast<int>(model_->addedDefs[hediff.value].tier) : 0;
            if (events_ != nullptr && left > 0.0f) {
                events_->push_back(std::move(e));
            }
            return;
        }
    }
    switch (z.kind) {
        case HealthModel::ZoneKind::Arm:
        case HealthModel::ZoneKind::Leg: {
            // Struck below the elbow or the knee: the hand or the foot, a part of it, or the bone beside it.
            const bool arm = z.kind == HealthModel::ZoneKind::Arm;
            const int lower = find(zone, arm ? model_->dismemberArmLower : model_->dismemberLegLower);
            const std::vector<std::string>& also = arm ? model_->dismemberArmLowerAlso : model_->dismemberLegLowerAlso;
            const std::string& struckDef = body.parts[static_cast<size_t>(struck)].def;
            const bool onLower = (lower >= 0 && struck >= lower && struck < body.parts[static_cast<size_t>(lower)].end) ||
                                 std::find(also.begin(), also.end(), struckDef) != also.end();
            takeLimb(zone, onLower);
            break;
        }
        case HealthModel::ZoneKind::Head:
            take(find(zone, model_->dismemberHead), "head");
            break;
        case HealthModel::ZoneKind::Torso:
            for (int other = 0; other < static_cast<int>(body.zones.size()); ++other) {
                const HealthModel::ZoneKind k = body.zones[static_cast<size_t>(other)].kind;
                if (k == HealthModel::ZoneKind::Head) {
                    take(find(other, model_->dismemberHead), "head");
                } else if (k == HealthModel::ZoneKind::Arm || k == HealthModel::ZoneKind::Leg) {
                    takeLimb(other, false);
                }
            }
            break;
        case HealthModel::ZoneKind::Other:
            break;
    }
    // What came off lies where the body was.
    const uint16_t fresh = static_cast<uint16_t>(severed(pawn) & ~severedBefore);
    for (uint16_t bit = 1; bit != 0 && bit <= kSeveredHead; bit = static_cast<uint16_t>(bit << 1)) {
        if ((fresh & bit) == 0) {
            continue;
        }
        dropPiece(pawn, bit);
    }
}

void HealthSystem::dropPiece(Entity pawn, uint16_t bit) {
    SeveredPiece piece;
    piece.id = severedPieces_.nextId++;
    piece.from = pawn;
    piece.bit = bit;
    if (const Position* at = things_.registry().try_get<Position>(pawn)) {
        piece.x = at->x;
        piece.y = at->y;
        piece.level = at->level;
    }
    piece.at = clock_ != nullptr ? *clock_ : 0;
    severedPieces_.pieces.push_back(piece);
}

// ---- Wings (docs/design/flight.md "Losing a wing") -------------------------------------------------------------------

bool HealthSystem::hitWing(Entity pawn, Health& health, int part, DefId damageType, float& amount) {
    const float share = wingShare_ ? wingShare_(pawn) : 0.0f;
    if (share <= 0.0f || !(amount > 0.0f)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const int zone = static_cast<size_t>(part) < body.zoneOf.size() ? body.zoneOf[static_cast<size_t>(part)] : -1;
    if (zone < 0) {
        return false;
    }
    const HealthModel::ZoneKind on = body.zones[static_cast<size_t>(zone)].kind;
    if (on != HealthModel::ZoneKind::Torso && on != HealthModel::ZoneKind::Arm) {
        return false;
    }
    Wings& wings = reg.get_or_emplace<Wings>(pawn);
    // Its own rolls, so nobody else's luck changes with them.
    const uint64_t roll = splitMix64((static_cast<uint64_t>(entt::to_integral(pawn)) << 32) ^ (static_cast<uint64_t>(++wings.hits) * 0x9E3779B97F4A7C15ULL) ^ seed_);
    if (static_cast<float>(roll % 10000U) >= share * 10000.0f) {
        return false;
    }
    const size_t side = static_cast<size_t>((roll >> 32) & 1U);
    if (wings.lost[side]) {
        return false;
    }
    const float full = model_->wingHitPoints * healthHpFactor(*model_, body, health);
    const float taken = amount;
    amount *= model_->wingBodyShare;
    wings.hurt[side] += taken;
    wings.hurtAt = clock_ != nullptr ? *clock_ : 0;
    const bool off = cutsUp(health) && model_->damageTypes[damageType.value].sharp && wings.hurt[side] >= full * (1.0f + model_->dismemberOverkill);
    if (!off) {
        wings.hurt[side] = std::min(wings.hurt[side], full * (1.0f + model_->dismemberOverkill * 0.96f));
        emit(EventType::PawnFlew, pawn, damageType, static_cast<int>(side), taken, "wing hurt");
        return true;
    }
    wings.hurt[side] = full;
    wings.lost[side] = true;
    dropPiece(pawn, static_cast<uint16_t>(kSeveredLeftWing << side));
    // The hole it leaves in the back bleeds like any cut, and never kills by itself on the spot.
    if (!health.dead) {
        const float left = static_cast<size_t>(body.zoneOf[0]) < health.zones.size()
                               ? health.zones[static_cast<size_t>(body.zoneOf[0])] * body.zones[static_cast<size_t>(body.zoneOf[0])].hp * healthHpFactor(*model_, body, health)
                               : 0.0f;
        const float wound = std::min(model_->wingLossWound, left * 0.5f - amount);
        if (wound > 0.0f) {
            damagePart(pawn, health, 0, model_->damageTypes[damageType.value].hediff, wound);
        }
    }
    emit(EventType::PawnDismembered, pawn, DefId{}, 0, taken, side == 0 ? "left wing" : "right wing");
    emit(EventType::PawnFlew, pawn, damageType, static_cast<int>(side), taken, "wing off");
    return true;
}

void HealthSystem::healWings(Entity pawn, Health& health, int64_t seconds) {
    Wings* wings = things_.registry().try_get<Wings>(pawn);
    if (wings == nullptr || (wings->hurtAt >= 0 && seconds - wings->hurtAt < static_cast<int64_t>(model_->healDelaySeconds * model_->stepsPerRealSecond))) {
        return;
    }
    const float keep = std::max(0.0f, 1.0f - model_->healPerSecond * health.healBoost * (asleep_ && asleep_(pawn) ? model_->healAsleepFactor : 1.0f));
    for (size_t side = 0; side < 2; ++side) {
        if (!wings->lost[side] && wings->hurt[side] > 0.0f) {
            wings->hurt[side] = wings->hurt[side] * keep < model_->healGoneBelow ? 0.0f : wings->hurt[side] * keep;
        }
    }
}

bool HealthSystem::wingsWhole(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Wings* wings = reg.valid(pawn) ? reg.try_get<Wings>(pawn) : nullptr;
    if (wings == nullptr) {
        return true;
    }
    const float full = wingHitPoints(kNoEntity) * 0.5f;
    return !wings->lost[0] && !wings->lost[1] && wings->hurt[0] < full && wings->hurt[1] < full;
}

float HealthSystem::wingHitPoints(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Wings* wings = reg.valid(pawn) ? reg.try_get<Wings>(pawn) : nullptr;
    float sum = model_->wingHitPoints * 2.0f;
    for (size_t side = 0; wings != nullptr && side < 2; ++side) {
        sum -= std::min(model_->wingHitPoints, wings->hurt[side]);
    }
    return sum;
}

float HealthSystem::wingHurt(Entity pawn, int side) const {
    const entt::registry& reg = things_.registry();
    const Wings* wings = reg.valid(pawn) ? reg.try_get<Wings>(pawn) : nullptr;
    if (wings == nullptr || side < 0 || side > 1) {
        return 0.0f;
    }
    if (wings->lost[side]) {
        return 1.0f;
    }
    const Health* health = reg.try_get<Health>(pawn);
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    const float factor = kind != nullptr && health != nullptr ? healthHpFactor(*model_, model_->bodies[static_cast<size_t>(kind->body)], *health) : 1.0f;
    return std::clamp(wings->hurt[side] / std::max(1.0f, model_->wingHitPoints * factor), 0.0f, 1.0f);
}

void HealthSystem::hashWings(Entity pawn, StateHasher& h) const {
    if (const Wings* wings = things_.registry().try_get<Wings>(pawn)) {
        h.add(wings->hurt[0]);
        h.add(wings->hurt[1]);
        h.add(wings->lost[0]);
        h.add(wings->lost[1]);
        h.add(wings->hurtAt);
        h.add(static_cast<uint64_t>(wings->hits));
    }
}

// sneed (2026-12-24): "gore is only when its killed (when it dies the body part hit is gored - its never dismember while living".
void HealthSystem::tearDead(Entity pawn, Health& health, DefId damageType, float amount, int struck) {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    const HealthModel::DamageType& type = model_->damageTypes[damageType.value];
    if (kind == nullptr || struck < 0) {
        return;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (!body.zones.empty() || static_cast<size_t>(struck) >= body.parts.size()) {
        return;  // a body with zones comes apart by its own rules (dismember)
    }
    if (healthTrunkGone(health)) {
        // Killed through the trunk: it lies there all the same, with no more to take (only a blast, below, leaves nothing).
        health.missing.erase(std::remove_if(health.missing.begin(), health.missing.end(), [](const MissingPart& m) { return m.part == 0; }), health.missing.end());
        const HealthEval whole(*model_, body, health, healthHpFactor(*model_, body, health));
        Injury wound;
        wound.part = 0;
        wound.hediff = type.hediff;
        wound.severity = std::max(0.0f, whole.maxHp(0) - 1.0f);
        health.injuries.push_back(wound);
    }
    if (!type.tears) {
        return;  // fire, cold and the like
    }
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    // What hangs on the trunk and holds the part it struck: the neck with the head, a leg, a wing.
    int top = struck;
    while (top > 0 && body.parts[static_cast<size_t>(top)].parent > 0) {
        top = body.parts[static_cast<size_t>(top)].parent;
    }
    int lost = top;
    std::string what = body.parts[static_cast<size_t>(top)].label;
    if (top == 0 || body.parts[static_cast<size_t>(top)].inside) {
        if (type.bursts && amount >= model_->dismemberOverkill * eval.maxHp(0)) {
            destroyPart(pawn, health, 0, amount);  // a blast that size leaves no trunk to speak of
            emit(EventType::PawnGibbed, pawn, damageType, 0, amount);
            return;
        }
        // Laid open: a rib cage stove in says so (severed).
        lost = -1;
        for (size_t i = 1; i < body.parts.size(); ++i) {
            if (body.parts[i].def == "Ribcage") {
                lost = static_cast<int>(i);
                break;
            }
        }
        what = "trunk";
    } else {
        for (int i = top; i < body.parts[static_cast<size_t>(top)].end; ++i) {
            if (body.parts[static_cast<size_t>(i)].def == model_->dismemberHead) {
                lost = i;
                what = "head";
                break;
            }
        }
    }
    if (lost < 0) {
        return;
    }
    destroyPart(pawn, health, lost, amount);
    if (type.bursts || amount >= 0.5f * eval.maxHp(lost)) {
        health.missing.back().tendQuality = kHealthBurstPart;
    }
    emit(EventType::PawnDismembered, pawn, damageType, lost, amount, what.c_str());
}

float HealthSystem::severedDecayDays() const { return model_->pieceDecayDays; }

float HealthSystem::attackSpeedFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn)) {
        return 1.0f;
    }
    // Never to a stop: a pawn with both arms gone still gets its blows off, at half speed.
    return std::max(0.5f, reg.get<Health>(pawn).limbAttack);
}

uint16_t HealthSystem::severed(Entity pawn) const {
    const Wings* wings = things_.registry().valid(pawn) ? things_.registry().try_get<Wings>(pawn) : nullptr;
    const uint16_t off = wings == nullptr ? uint16_t{0}
                                          : static_cast<uint16_t>((wings->lost[0] ? kSeveredLeftWing : 0) | (wings->lost[1] ? kSeveredRightWing : 0));
    return static_cast<uint16_t>(severedLimbs(pawn) | off);
}

uint16_t HealthSystem::severedLimbs(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || !reg.all_of<Health>(pawn)) {
        return 0;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const Health& health = reg.get<Health>(pawn);
    if (health.missing.empty()) {
        return 0;
    }
    if (body.zones.empty() && !kind->mechanical && !kind->monster) {
        return 0;
    }
    if (body.zones.empty()) {
        if (kind->monster && healthTrunkGone(health)) {
            return static_cast<uint16_t>(kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg | kSeveredTrunk | kSeveredBurst);
        }
        // No zones (a machine on RimWorld's rules, sneed 2026-12-01): a lost part takes what hangs on it, and its
        // label says which side ("left arm", "right foot").
        uint16_t out = 0;
        for (const MissingPart& lost : health.missing) {
            const int part = static_cast<int>(lost.part);
            if (part < 0 || static_cast<size_t>(part) >= body.parts.size() ||
                std::any_of(health.added.begin(), health.added.end(), [&](const AddedPart& a) { return a.part == lost.part; })) {
                continue;  // (an artificial part stands for it)
            }
            if (kind->monster && health.dead) {
                out |= static_cast<uint16_t>((body.parts[static_cast<size_t>(part)].def == "Ribcage" ? kSeveredTorn : 0) |
                                             (lost.tendQuality <= kHealthBurstPart ? kSeveredBurst : 0));
            }
            for (int i = part; i < body.parts[static_cast<size_t>(part)].end; ++i) {
                const HealthModel::Part& p = body.parts[static_cast<size_t>(i)];
                // On four legs the front ones are drawn as arms, the rear ones as legs.
                const bool front = p.label.rfind("front ", 0) == 0;
                const std::string side = front ? p.label.substr(6) : p.label.rfind("rear ", 0) == 0 ? p.label.substr(5) : p.label;
                const int shift = side.rfind("right", 0) == 0 ? 2 : side.rfind("left", 0) == 0 ? 0 : -1;
                if (front && shift >= 0 && p.def == model_->dismemberLegWhole) {
                    out |= static_cast<uint16_t>(kSeveredLeftArm << shift);
                } else if (p.def == model_->dismemberHead) {
                    out |= kSeveredHead;
                } else if (shift >= 0 && p.def == model_->dismemberArmWhole) {
                    out |= static_cast<uint16_t>(kSeveredLeftArm << shift);
                } else if (shift >= 0 && p.def == model_->dismemberArmLower) {
                    out |= static_cast<uint16_t>(kSeveredLeftForearm << shift);
                } else if (shift >= 0 && p.def == model_->dismemberLegWhole) {
                    out |= static_cast<uint16_t>(kSeveredLeftLeg << shift);
                } else if (shift >= 0 && p.def == model_->dismemberLegLower) {
                    out |= static_cast<uint16_t>(kSeveredLeftLowerLeg << shift);
                }
            }
        }
        for (const uint16_t whole : {kSeveredLeftArm, kSeveredRightArm, kSeveredLeftLeg, kSeveredRightLeg}) {
            if ((out & whole) != 0) {
                out = static_cast<uint16_t>(out & ~(whole >> 1));
            }
        }
        return out;
    }
    if (healthTrunkGone(health)) {
        return static_cast<uint16_t>(kSeveredHead | kSeveredLeftArm | kSeveredRightArm | kSeveredLeftLeg | kSeveredRightLeg | kSeveredTrunk);
    }
    uint16_t out = 0;
    for (const MissingPart& lost : health.missing) {
        const int part = static_cast<int>(lost.part);
        if (static_cast<size_t>(part) >= body.zoneOf.size() || body.zoneOf[static_cast<size_t>(part)] < 0 ||
            std::any_of(health.added.begin(), health.added.end(), [&](const AddedPart& a) { return a.part == lost.part; })) {
            continue;  // an artificial limb is fitted there: nothing to cap (artificial-limbs.md)
        }
        const int zone = body.zoneOf[static_cast<size_t>(part)];
        const HealthModel::Zone& z = body.zones[static_cast<size_t>(zone)];
        // Whether the lost part is the part of that def in this zone, or one it hangs on.
        const auto takes = [&](const std::string& def) {
            for (int i = part; i < body.parts[static_cast<size_t>(part)].end; ++i) {
                if (body.parts[static_cast<size_t>(i)].def == def) {
                    return true;
                }
            }
            return false;
        };
        int nth = 0;
        for (int i = 0; i < zone; ++i) {
            nth += body.zones[static_cast<size_t>(i)].kind == z.kind ? 1 : 0;
        }
        const int shift = nth == 0 ? 0 : 2;
        if (z.kind == HealthModel::ZoneKind::Arm) {
            out |= static_cast<uint16_t>(takes(model_->dismemberArmWhole) ? kSeveredLeftArm << shift : takes(model_->dismemberArmLower) ? kSeveredLeftForearm << shift : 0);
        } else if (z.kind == HealthModel::ZoneKind::Leg) {
            out |= static_cast<uint16_t>(takes(model_->dismemberLegWhole) ? kSeveredLeftLeg << shift : takes(model_->dismemberLegLower) ? kSeveredLeftLowerLeg << shift : 0);
        } else if (z.kind == HealthModel::ZoneKind::Head) {
            out |= static_cast<uint16_t>(takes(model_->dismemberHead) ? kSeveredHead : 0);
        }
    }
    // A whole limb gone says it all.
    for (const uint16_t whole : {kSeveredLeftArm, kSeveredRightArm, kSeveredLeftLeg, kSeveredRightLeg}) {
        if ((out & whole) != 0) {
            out = static_cast<uint16_t>(out & ~(whole >> 1));
        }
    }
    return out;
}


bool HealthSystem::damagePart(Entity pawn, Health& health, int part, DefId hediff, float amount) {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    if (kind == nullptr || !hediff.valid()) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    const HealthModel::Part& p = body.parts[static_cast<size_t>(part)];
    const float remaining = eval.maxHp(part) - eval.damage[static_cast<size_t>(part)];
    if (remaining <= 0.0f) {
        return false;
    }
    if (amount >= remaining) {
        // Body zones (sneed, 2026-11-17): an arm, a leg or the head at 0 stays on, and can heal; only the blow that kills
        // takes it off (dismember). Fingers, eyes and the like are still lost the old way.
        bool staysOn = false;
        if (!health.zones.empty() && static_cast<size_t>(part) < body.zoneOf.size() && body.zoneOf[static_cast<size_t>(part)] >= 0) {
            const HealthModel::Zone& zone = body.zones[static_cast<size_t>(body.zoneOf[static_cast<size_t>(part)])];
            staysOn = part == zone.root || p.def == model_->dismemberArmWhole || p.def == model_->dismemberArmLower ||
                      p.def == model_->dismemberLegWhole || p.def == model_->dismemberLegLower || p.def == model_->dismemberHead;
        }
        // (And a dead one keeps its trunk, however often it is shot: tearDead alone takes that.)
        const bool keeps = kind->monster && (health.dead ? part == 0 && body.zones.empty() : !healthVital(body, part));
        if (staysOn) {
            amount = remaining;
        } else if (p.destroyable && !keeps) {
            destroyPart(pawn, health, part, amount);
            return true;
        } else {
            // A part that can't be destroyed (skull, ribcage...) is left with one hit point.
            amount = remaining - 1.0f;
            if (amount <= 0.0f) {
                return false;
            }
        }
    }
    bool merged = false;
    if (hediff.value < model_->hediffs.size() && model_->hediffs[hediff.value].canMerge) {
        for (Injury& injury : health.injuries) {
            if (injury.part == part && injury.hediff == hediff && !injury.tended()) {
                injury.severity += amount;
                merged = true;
                break;
            }
        }
    }
    if (!merged) {
        Injury injury;
        injury.part = static_cast<uint16_t>(part);
        injury.hediff = hediff;
        injury.severity = amount;
        health.injuries.push_back(injury);
        if (!health.dead) {
            rollInfection(pawn, health, health.injuries.back());
        }
    }
    health.dirty = true;
    emit(EventType::PawnInjured, pawn, hediff, part, amount);
    return true;
}

void HealthSystem::destroyPart(Entity pawn, Health& health, int part, float amount) {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const int end = body.parts[static_cast<size_t>(part)].end;
    const auto inside = [&](int p) { return p >= part && p < end; };
    if (health.dead) {
        // An artificial limb blown or hacked off a dead body lands beside it as an item (artificial-limbs.md).
        const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
        for (const AddedPart& a : health.added) {
            if (inside(a.part) && a.hediff.value < model_->addedDefs.size() && model_->addedDefs[a.hediff.value].wholeLimb &&
                model_->addedDefs[a.hediff.value].item.valid()) {
                droppedParts_.push_back(DroppedPart{pawn, model_->addedDefs[a.hediff.value].item, eval.hpFraction(a.part)});
            }
        }
    }
    health.injuries.erase(std::remove_if(health.injuries.begin(), health.injuries.end(),
                                         [&](const Injury& i) { return inside(i.part); }),
                          health.injuries.end());
    health.missing.erase(std::remove_if(health.missing.begin(), health.missing.end(),
                                        [&](const MissingPart& m) { return inside(m.part); }),
                         health.missing.end());
    health.added.erase(std::remove_if(health.added.begin(), health.added.end(),
                                      [&](const AddedPart& a) { return inside(a.part); }),
                       health.added.end());
    health.diseases.erase(std::remove_if(health.diseases.begin(), health.diseases.end(),
                                         [&](const Disease& d) { return d.part >= 0 && inside(d.part); }),
                          health.diseases.end());
    MissingPart lost;
    lost.part = static_cast<uint16_t>(part);
    health.missing.push_back(lost);
    health.dirty = true;
    // `message` the part's def ("Head", "Leg"), so the sound can tell a head from a limb (docs/design/sound.md).
    emit(EventType::PawnPartLost, pawn, model_->missingHediff, part, amount, body.parts[static_cast<size_t>(part)].def.c_str());
}

bool HealthSystem::patchUp(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (healthKindOf(*model_, reg, pawn) == nullptr) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    if (health.dead) {
        return false;
    }
    std::erase_if(health.injuries, [&](const Injury& injury) { return !model_->hediffs[injury.hediff.value].permanent; });
    health.bloodLoss = 0.0f;
    health.zoneHurtAt.clear();
    health.zoneOverkill.clear();
    recompute(pawn, health, true);
    return true;
}

int HealthSystem::tendAll(Entity pawn, float quality) {
    entt::registry& reg = things_.registry();
    if (healthKindOf(*model_, reg, pawn) == nullptr) {
        return 0;
    }
    Health& health = reg.get<Health>(pawn);
    if (health.dead) {
        return 0;
    }
    quality = std::max(0.0f, quality);
    int tended = 0;
    const int64_t now = clock_ != nullptr ? *clock_ : 0;
    for (size_t i = 0; i < health.injuries.size(); ++i) {
        Injury& injury = health.injuries[i];
        if (!injury.tended() && !model_->hediffs[injury.hediff.value].permanent) {
            injury.tendQuality = quality;
            ++tended;
            // A wound that was going to turn infected may be cleaned in time: the chance falls by the tend quality.
            if (injury.infectAt >= 0) {
                Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL) ^
                                   (static_cast<uint64_t>(i) << 40) ^ static_cast<uint64_t>(now) ^ 0x7E4D0A11ULL));
                const float q = std::min(1.0f, quality);
                const float stillInfected = model_->tendedInfectionFactor0 + (model_->tendedInfectionFactor1 - model_->tendedInfectionFactor0) * q;
                if (rng.unit() >= stillInfected) {
                    injury.infectAt = -1;
                }
            }
        }
    }
    for (size_t i = 0; i < health.diseases.size();) {
        Disease& disease = health.diseases[i];
        if (!healthDiseaseNeedsTending(*model_, disease, now)) {
            ++i;
            continue;
        }
        const HealthModel::DiseaseDef* def = model_->diseaseOf(disease.def);
        disease.tendQuality = quality;
        disease.tendedUntil = now + static_cast<int64_t>(std::llround(static_cast<double>(def->tendDurationDays) * static_cast<double>(kSecondsPerDay)));
        disease.tendTotal += quality;
        ++tended;
        if (def->cureAtTotalQuality > 0.0f && disease.tendTotal >= def->cureAtTotalQuality) {
            cureDisease(pawn, health, i);  // the next one is at i now
            continue;
        }
        ++i;
    }
    for (MissingPart& missing : health.missing) {
        if (!missing.tended()) {
            missing.tendQuality = quality;
            ++tended;
        }
    }
    if (tended > 0) {
        recompute(pawn, health, true);
    }
    return tended;
}

bool HealthSystem::woundsNeedTending(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead || healthKindOf(*model_, reg, pawn) == nullptr) {
        return false;
    }
    for (const Injury& injury : health->injuries) {
        const HealthModel::Hediff& h = model_->hediffs[injury.hediff.value];
        if (!injury.tended() && h.tendable && !h.permanent) {
            return true;
        }
    }
    return std::any_of(health->missing.begin(), health->missing.end(), [](const MissingPart& m) { return !m.tended(); });
}

bool HealthSystem::needsTending(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead || healthKindOf(*model_, reg, pawn) == nullptr) {
        return false;
    }
    for (const Injury& injury : health->injuries) {
        const HealthModel::Hediff& h = model_->hediffs[injury.hediff.value];
        if (!injury.tended() && h.tendable && !h.permanent) {
            return true;
        }
    }
    if (std::any_of(health->missing.begin(), health->missing.end(), [](const MissingPart& m) { return !m.tended(); })) {
        return true;
    }
    const int64_t now = clock_ != nullptr ? *clock_ : 0;
    return std::any_of(health->diseases.begin(), health->diseases.end(),
                       [&](const Disease& d) { return healthDiseaseNeedsTending(*model_, d, now); });
}

bool HealthSystem::needsRest(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead || healthKindOf(*model_, reg, pawn) == nullptr) {
        return false;
    }
    if (health->bleedPerDay > 0.0f) {
        return true;
    }
    if (std::any_of(health->diseases.begin(), health->diseases.end(), [&](const Disease& d) { return healthDiseaseVisible(*model_, d); })) {
        return true;
    }
    return std::any_of(health->injuries.begin(), health->injuries.end(), [&](const Injury& injury) {
        return injury.tended() && !model_->hediffs[injury.hediff.value].permanent;
    });
}

bool HealthSystem::urgentlyNeedsTending(Entity pawn) const {
    const Health* health = things_.registry().valid(pawn) ? things_.registry().try_get<Health>(pawn) : nullptr;
    if (health == nullptr || !needsTending(pawn)) {
        return false;
    }
    if (health->bleedPerDay > 0.0f) {
        return true;
    }
    // A disease at a life-threatening stage that nobody is tending counts as urgent too.
    const int64_t now = clock_ != nullptr ? *clock_ : 0;
    return std::any_of(health->diseases.begin(), health->diseases.end(), [&](const Disease& d) {
        const HealthModel::DiseaseDef* def = model_->diseaseOf(d.def);
        const int stage = def != nullptr ? HealthModel::stageIn(def->stages, d.severity) : -1;
        return stage >= 0 && static_cast<size_t>(stage) < def->lifeThreatening.size() &&
               def->lifeThreatening[static_cast<size_t>(stage)] != 0 && healthDiseaseNeedsTending(*model_, d, now);
    });
}

// ---- Environment hediffs and injuries without a damage type ------------------------------------------

float HealthSystem::environmentSeverity(Entity pawn, DefId hediff) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn)) {
        return 0.0f;
    }
    for (const EnvironmentHediff& env : reg.get<Health>(pawn).environment) {
        if (env.def == hediff) {
            return env.severity;
        }
    }
    return 0.0f;
}

float HealthSystem::environmentLethalSeverity(DefId hediff) const {
    const HealthModel::EnvironmentDef* def = model_->environmentOf(hediff);
    return def != nullptr ? def->lethal : 0.0f;
}

bool HealthSystem::setEnvironmentSeverity(Entity pawn, DefId hediff, float severity) {
    entt::registry& reg = things_.registry();
    const HealthModel::EnvironmentDef* def = model_->environmentOf(hediff);
    if (def == nullptr || !tracks(pawn)) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    if (health.dead) {
        return false;
    }
    severity = std::max(0.0f, severity);
    if (def->lethal > 0.0f && safe_ && safe_(pawn)) {
        severity = std::min(severity, environmentSeverity(pawn, hediff));  // a deadly one never gets worse
    }
    auto it = std::find_if(health.environment.begin(), health.environment.end(),
                           [&](const EnvironmentHediff& e) { return e.def == hediff; });
    const bool had = it != health.environment.end();
    const float before = had ? it->severity : 0.0f;
    if (severity == before) {
        return true;
    }
    // A hediff that is not there has no stage, whatever the first stage's minimum.
    const int stageBefore = had ? HealthModel::stageIn(def->stages, before) : -1;
    if (severity <= 0.0f) {
        health.environment.erase(it);
    } else if (it != health.environment.end()) {
        it->severity = severity;
    } else {
        // Kept in def id order, so the state is the same however it came about.
        const auto at = std::find_if(health.environment.begin(), health.environment.end(),
                                     [&](const EnvironmentHediff& e) { return e.def.value > hediff.value; });
        health.environment.insert(at, EnvironmentHediff{hediff, severity});
    }
    // The capacities change only when the stage does, or the hediff becomes deadly.
    const int stageAfter = severity > 0.0f ? HealthModel::stageIn(def->stages, severity) : -1;
    if (stageAfter != stageBefore || (severity >= def->lethal) != (before >= def->lethal)) {
        health.dirty = true;
    }
    return true;
}

void HealthSystem::makeWell(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (!tracks(pawn) || !reg.all_of<Health>(pawn) || reg.get<Health>(pawn).dead) {
        return;
    }
    Health& health = reg.get<Health>(pawn);
    std::erase_if(health.injuries, [&](const Injury& injury) { return !model_->hediffs[injury.hediff.value].permanent; });
    for (MissingPart& lost : health.missing) {
        lost.tendQuality = std::max(lost.tendQuality, 1.0f);  // the stump no longer bleeds
    }
    health.bloodLoss = 0.0f;
    health.bleedStoppedAt = -1;
    std::erase_if(health.environment, [&](const EnvironmentHediff& e) { return environmentLethalSeverity(e.def) > 0.0f; });
    health.diseases.clear();
    std::fill(health.zoneOverkill.begin(), health.zoneOverkill.end(), 0.0f);
    recompute(pawn, health, true);
}

void HealthSystem::mend(Entity pawn, float share) {
    entt::registry& reg = things_.registry();
    if (share <= 0.0f || !tracks(pawn) || !reg.all_of<Health>(pawn) || reg.get<Health>(pawn).dead) {
        return;
    }
    Health& health = reg.get<Health>(pawn);
    const float keep = 1.0f - std::min(1.0f, share);
    std::erase_if(health.injuries, [&](Injury& injury) {
        const bool artificial = std::any_of(health.added.begin(), health.added.end(), [&](const AddedPart& a) { return a.part == injury.part; });
        if (artificial || model_->hediffs[injury.hediff.value].permanent) {
            return false;
        }
        injury.peak = std::max(injury.peak, injury.severity);
        injury.severity *= keep;
        return injury.severity < model_->healGoneBelow;
    });
    health.bloodLoss *= keep;
    recompute(pawn, health, true);
}

bool HealthSystem::addInjury(Entity pawn, int part, DefId hediff, float severity) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || (safe_ && safe_(pawn)) || !hediff.valid() || hediff.value >= model_->hediffs.size() || severity <= 0.0f) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (health.dead || part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
        return false;
    }
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    if (eval.gone[static_cast<size_t>(part)] != 0) {
        return false;
    }
    health.injuries.push_back(Injury{static_cast<uint16_t>(part), hediff, severity, -1.0f});
    recompute(pawn, health, true);
    return true;
}

std::vector<int> HealthSystem::partsOfDef(DefId pawnDef, const std::string& partDef) const {
    std::vector<int> out;
    if (const HealthModel::Kind* kind = model_->kindOf(pawnDef)) {
        const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
        for (size_t i = 0; i < body.parts.size(); ++i) {
            if (body.parts[i].def == partDef) {
                out.push_back(static_cast<int>(i));
            }
        }
    }
    return out;
}

// A healed injury may leave a scar (or, if it was a big one, an old wound that aches): the chance grows with the
// hit points it cost at its worst (HealthRules.scarChance). Bruises and the like never scar.
void HealthSystem::leaveScar(Entity pawn, Health& health, const Injury& healed, Rng& rng) {
    const HealthModel::Hediff& h = model_->hediffs[healed.hediff.value];
    if (h.neverScars || h.permanent || !model_->scarHediff.valid()) {
        return;
    }
    const float span = std::max(0.001f, model_->scarFullHp - model_->scarMinHp);
    const float chance = model_->scarMax * std::clamp((healed.peak - model_->scarMinHp) / span, 0.0f, 1.0f);
    if (chance <= 0.0f || rng.unit() >= chance) {
        return;
    }
    const DefId def = healed.peak >= model_->oldWoundFromHp && model_->oldWoundHediff.valid() ? model_->oldWoundHediff
                                                                                              : model_->scarHediff;
    Injury scar;
    scar.part = healed.part;
    scar.hediff = def;
    scar.severity = model_->scarSeverity;
    scar.peak = model_->scarSeverity;
    health.injuries.push_back(scar);
    emit(EventType::PawnScarred, pawn, def, healed.part, scar.severity);

    // V1: a scar on the skin shows. The part's own def and the side come from its chain of parents.
    if (PawnLooks* looks = things_.registry().try_get<PawnLooks>(pawn)) {
        const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
        if (kind != nullptr) {
            const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
            BodyRegion region = BodyRegion::Torso;
            bool left = false;
            bool found = false;
            for (int p = healed.part; p >= 0 && !found; p = body.parts[static_cast<size_t>(p)].parent) {
                const HealthModel::Part& part = body.parts[static_cast<size_t>(p)];
                left = left || part.label.rfind("left ", 0) == 0;
                found = bodyRegionOfPart(part.def, left, region) && !part.inside;
                if (!found && part.inside) {
                    break;  // an organ or bone: nothing shows on the skin
                }
            }
            if (found) {
                addScarMark(things_.defs(), *looks, region, things_.defs().get(healed.hediff).defName(), rng);
            }
        }
    }
}

// ---- Infections and diseases (H2) --------------------------------------------------------------------

namespace {

// The pawn's immunity record for a disease def, made (at 0) if it has none. Kept sorted by def id.
Immunity& healthImmunityOf(Health& health, DefId disease) {
    const auto at = std::lower_bound(health.immunities.begin(), health.immunities.end(), disease,
                                     [](const Immunity& i, DefId d) { return i.def.value < d.value; });
    if (at != health.immunities.end() && at->def == disease) {
        return *at;
    }
    return *health.immunities.insert(at, Immunity{disease, 0.0f});
}

const Immunity* healthImmunityFind(const Health& health, DefId disease) {
    const auto at = std::lower_bound(health.immunities.begin(), health.immunities.end(), disease,
                                     [](const Immunity& i, DefId d) { return i.def.value < d.value; });
    return at != health.immunities.end() && at->def == disease ? &*at : nullptr;
}

}  // namespace

void HealthSystem::rollInfection(Entity pawn, Health& health, Injury& injury) {
    if (clock_ == nullptr || !model_->infectionHediff.valid()) {
        return;
    }
    const HealthModel::Hediff& h = model_->hediffs[injury.hediff.value];
    if (h.infectionChance <= 0.0f || h.permanent ||
        std::any_of(health.added.begin(), health.added.end(), [&](const AddedPart& a) { return a.part == injury.part; })) {
        return;  // (an artificial part can't be infected)
    }
    float factor = 1.0f;
    if (cleanliness_) {
        factor = std::clamp(1.0f + model_->infectionCleanlinessSlope * cleanliness_(pawn), model_->infectionFactorMin,
                            model_->infectionFactorMax);
    }
    // The roll comes from the seed, the pawn, the second and the wound, not from the shared stream.
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL) ^
                       static_cast<uint64_t>(*clock_) ^ (static_cast<uint64_t>(injury.part) << 48) ^
                       (static_cast<uint64_t>(health.injuries.size()) << 32) ^ 0x1FEC7104ULL));
    if (rng.unit() >= h.infectionChance * factor) {
        return;
    }
    const uint32_t span = static_cast<uint32_t>(model_->infectDelayMax - model_->infectDelayMin);
    injury.infectAt = *clock_ + model_->infectDelayMin + static_cast<int64_t>(span > 0 ? rng.below(span + 1) : 0);
}

void HealthSystem::updateDiseases(Entity pawn, Health& health, int64_t now) {
    // Wounds that were going to turn infected, and haven't been cleaned, do now.
    for (size_t i = 0; i < health.injuries.size(); ++i) {
        if (health.injuries[i].infectAt >= 0 && now >= health.injuries[i].infectAt) {
            const int part = health.injuries[i].part;
            health.injuries[i].infectAt = -1;
            contract(pawn, model_->infectionHediff, -1.0f, part);
            if (health.dead) {
                return;
            }
        }
    }
    if (health.diseases.empty()) {
        return;
    }

    const float dt = static_cast<float>(model_->diseaseUpdate) / static_cast<float>(kSecondsPerDay);
    float gainSpeed = model_->immunityGainByRest[static_cast<size_t>(health.rest)];
    if (health.rest == RestKind::HospitalBed && immunityBonus_) {
        gainSpeed += immunityBonus_(pawn);
    }
    if (model_->bloodFiltrationCapacity >= 0 && static_cast<size_t>(model_->bloodFiltrationCapacity) < health.capacities.size()) {
        gainSpeed *= health.capacities[static_cast<size_t>(model_->bloodFiltrationCapacity)];
    }
    bool changed = false;
    std::vector<DefId> gained;  // the defs whose immunity has risen this update: it rises once, however many wounds
    for (size_t i = 0; i < health.diseases.size();) {
        Disease& disease = health.diseases[i];
        const HealthModel::DiseaseDef* def = model_->diseaseOf(disease.def);
        if (def == nullptr) {
            health.diseases.erase(health.diseases.begin() + static_cast<std::ptrdiff_t>(i));
            changed = true;
            continue;
        }
        const bool tended = disease.tendedUntil > now && disease.tendQuality >= 0.0f;
        if (!tended) {
            disease.tendQuality = -1.0f;
        }
        Immunity& record = healthImmunityOf(health, disease.def);
        if (std::find(gained.begin(), gained.end(), disease.def) == gained.end()) {
            gained.push_back(disease.def);
            record.level = std::min(1.0f, record.level + def->gainPerDaySick * gainSpeed * dt * (tended ? model_->immunityGainWhenTended : 1.0f));
        }
        float rate = record.level >= 1.0f ? def->immunePerDay : def->notImmunePerDay;
        if (tended) {
            rate += def->tendPerDayAtQuality1 * std::min(disease.tendQuality, 1.3f);
        }
        const int before = HealthModel::stageIn(def->stages, disease.severity);
        disease.severity = std::min(1.0f, disease.severity + rate * dt);
        if (disease.severity <= 0.0f) {
            cureDisease(pawn, health, i);
            changed = true;
            continue;
        }
        changed = changed || before != HealthModel::stageIn(def->stages, disease.severity) ||
                  (def->lethal > 0.0f && disease.severity >= def->lethal);
        ++i;
    }
    if (changed) {
        recompute(pawn, health, true);
    }
}

bool HealthSystem::cure(Entity pawn, DefId disease) {
    entt::registry& reg = things_.registry();
    Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead) {
        return false;
    }
    bool had = false;
    for (size_t i = health->diseases.size(); i-- > 0;) {
        if (health->diseases[i].def == disease) {
            cureDisease(pawn, *health, i);
            had = true;
        }
    }
    return had;
}

void HealthSystem::cureDisease(Entity pawn, Health& health, size_t index) {
    const DefId cured = health.diseases[index].def;
    const int part = health.diseases[index].part;
    const HealthModel::DiseaseDef* def = model_->diseaseOf(cured);
    health.diseases.erase(health.diseases.begin() + static_cast<std::ptrdiff_t>(index));
    const bool another = std::any_of(health.diseases.begin(), health.diseases.end(), [&](const Disease& d) { return d.def == cured; });
    if (!another) {
        const auto at = std::find_if(health.immunities.begin(), health.immunities.end(), [&](const Immunity& m) { return m.def == cured; });
        if (at != health.immunities.end() && (def == nullptr || !def->keepsImmunity || at->level <= 0.0f)) {
            health.immunities.erase(at);
        }
    }
    emit(EventType::PawnRecovered, pawn, cured, part);
    health.dirty = true;
}

bool HealthSystem::contract(Entity pawn, DefId disease, float severity, int part) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    const HealthModel::DiseaseDef* def = model_->diseaseOf(disease);
    if (kind == nullptr || def == nullptr || (safe_ && safe_(pawn))) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    if (health.dead) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (def->wound) {
        if (part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
            return false;
        }
        for (const MissingPart& missing : health.missing) {
            if (part >= missing.part && part < body.parts[missing.part].end) {
                return false;  // nothing there to infect
            }
        }
    } else {
        part = -1;
    }
    if (const Immunity* record = healthImmunityFind(health, disease); record != nullptr && record->level >= 1.0f) {
        return false;
    }
    if (std::any_of(health.diseases.begin(), health.diseases.end(), [&](const Disease& d) { return d.def == disease && d.part == part; })) {
        return false;
    }
    const float start = severity < 0.0f ? def->initialSeverity : std::min(severity, 1.0f);
    if (start <= 0.0f) {
        return false;
    }
    Disease sickness;
    sickness.def = disease;
    sickness.severity = start;
    sickness.part = part;
    const auto at = std::find_if(health.diseases.begin(), health.diseases.end(), [&](const Disease& d) {
        return d.def.value > disease.value || (d.def == disease && d.part > part);
    });
    health.diseases.insert(at, sickness);
    healthImmunityOf(health, disease);
    emit(EventType::PawnSick, pawn, disease, part, start);
    health.dirty = true;
    recompute(pawn, health, true);
    return true;
}

std::vector<Entity> HealthSystem::outbreak(DefId disease, std::vector<Entity> candidates, int victims, Rng& rng) {
    std::vector<Entity> caught;
    const entt::registry& reg = things_.registry();
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                    [&](Entity pawn) {
                                        const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
                                        return health == nullptr || health->dead || !tracks(pawn) || immunity(pawn, disease) >= 1.0f ||
                                               diseaseSeverity(pawn, disease) > 0.0f;
                                    }),
                     candidates.end());
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    for (size_t i = 0; i < candidates.size() && static_cast<int>(caught.size()) < victims; ++i) {
        std::swap(candidates[i], candidates[i + rng.below(static_cast<uint32_t>(candidates.size() - i))]);
        if (contract(candidates[i], disease)) {
            caught.push_back(candidates[i]);
        }
    }
    return caught;
}

DefId HealthSystem::diseaseId(const std::string& name) const {
    const DefId id = things_.defs().idOf(kHealthHediffsKind, name);
    return model_->diseaseOf(id) != nullptr ? id : DefId{};
}

bool HealthSystem::isDisease(DefId hediff) const { return model_->diseaseOf(hediff) != nullptr; }

float HealthSystem::diseaseSeverity(Entity pawn, DefId disease) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    float worst = 0.0f;
    if (health != nullptr) {
        for (const Disease& d : health->diseases) {
            if (d.def == disease) {
                worst = std::max(worst, d.severity);
            }
        }
    }
    return worst;
}

float HealthSystem::immunity(Entity pawn, DefId disease) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    const Immunity* record = health != nullptr ? healthImmunityFind(*health, disease) : nullptr;
    return record != nullptr ? record->level : 0.0f;
}

bool HealthSystem::setImmunity(Entity pawn, DefId disease, float level) {
    entt::registry& reg = things_.registry();
    if (!tracks(pawn) || model_->diseaseOf(disease) == nullptr) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    level = std::clamp(level, 0.0f, 1.0f);
    if (level <= 0.0f && !std::any_of(health.diseases.begin(), health.diseases.end(), [&](const Disease& d) { return d.def == disease; })) {
        health.immunities.erase(std::remove_if(health.immunities.begin(), health.immunities.end(),
                                               [&](const Immunity& m) { return m.def == disease; }),
                                health.immunities.end());
        return true;
    }
    healthImmunityOf(health, disease).level = level;
    return true;
}

bool HealthSystem::sick(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return health != nullptr && !health->dead &&
           std::any_of(health->diseases.begin(), health->diseases.end(), [&](const Disease& d) { return healthDiseaseVisible(*model_, d); });
}

float HealthSystem::foodRateFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    float factor = 1.0f;
    if (health != nullptr) {
        for (const Disease& d : health->diseases) {
            const HealthModel::DiseaseDef* def = model_->diseaseOf(d.def);
            factor *= def != nullptr && healthDiseaseVisible(*model_, d) ? def->hungerRateFactor : 1.0f;
        }
    }
    return factor;
}

float HealthSystem::restFallFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    float factor = 1.0f;
    if (health != nullptr) {
        for (const Disease& d : health->diseases) {
            const HealthModel::DiseaseDef* def = model_->diseaseOf(d.def);
            factor *= def != nullptr && healthDiseaseVisible(*model_, d) ? def->restFallFactor : 1.0f;
        }
    }
    return factor;
}

float HealthSystem::onsetMtbDays(DefId disease) const {
    for (const auto& [def, days] : model_->onsetMtbDays) {
        if (def == disease) {
            return days;
        }
    }
    return 0.0f;
}

void HealthSystem::registerSituations(MoodSystem& mood) const {
    mood.addSituation("illness", [this](Entity pawn) {
        const entt::registry& reg = things_.registry();
        const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
        if (health == nullptr || health->dead) {
            return -1;
        }
        for (const Disease& d : health->diseases) {
            const HealthModel::DiseaseDef* def = model_->diseaseOf(d.def);
            if (def != nullptr && def->makesSickThought && healthDiseaseVisible(*model_, d)) {
                return 0;
            }
        }
        return -1;
    });
}

// ---- Each game second -------------------------------------------------------------------------

float HealthSystem::mealHealFactor(Entity pawn, int64_t now) const {
    const Mood* mood = model_->healMemories.empty() ? nullptr : things_.registry().try_get<Mood>(pawn);
    float best = 0.0f;
    if (mood != nullptr) {
        for (const Memory& memory : mood->memories) {
            if (memory.expires <= now) {
                continue;
            }
            for (const auto& [name, factor] : model_->healMemories) {
                best = memory.def == name ? std::max(best, factor) : best;
            }
        }
    }
    return 1.0f + best;
}

void HealthSystem::step(int64_t seconds, uint64_t seed) {
    entt::registry& reg = things_.registry();
    // Severed pieces rot away (looked at once a game minute).
    if (!severedPieces_.pieces.empty() && seconds % 60 == 0) {
        const int64_t life = static_cast<int64_t>(model_->pieceDecayDays * static_cast<float>(kSecondsPerDay));
        std::erase_if(severedPieces_.pieces, [&](const SeveredPiece& p) { return seconds - p.at >= life; });
    }
    // A hurt wing mends by itself, whether or not anything else is wrong.
    const auto mendingWing = [&](Entity pawn) {
        const Wings* const wings = wingShare_ ? reg.try_get<Wings>(pawn) : nullptr;
        return wings != nullptr && ((!wings->lost[0] && wings->hurt[0] > 0.0f) || (!wings->lost[1] && wings->hurt[1] > 0.0f));
    };
    active_.clear();
    for (const auto [entity, health] : reg.view<Health>().each()) {
        if (!health.dead && (health.dirty || !health.injuries.empty() || !health.missing.empty() || health.bloodLoss > 0.0f ||
                             !health.diseases.empty() || mendingWing(entity))) {
            active_.push_back(entity);
        }
    }
    // Events come out in id order, whatever order the registry holds things in.
    std::sort(active_.begin(), active_.end());

    constexpr float kSecondsPerDayF = static_cast<float>(kSecondsPerDay);
    for (const Entity pawn : active_) {
        Health& health = reg.get<Health>(pawn);
        if (paused_ && paused_(pawn)) {
            continue;
        }
        if (health.dirty) {
            recompute(pawn, health, true);
        }
        if (health.dead) {
            continue;
        }

        // Bleeding: blood loss rises while the total bleed rate is at least the minimum, and
        // recovers slowly when it is not.
        // Body zones: once the bleeding stops (every bleeding zone patched), blood comes back at bloodRegenPerSecond after
        // bloodRegenDelaySeconds (real seconds, so steps).
        const bool safe = safe_ && safe_(pawn);
        const bool zoned = !health.zones.empty();
        const float unconsciousLoss = 1.0f - model_->bloodUnconscious / model_->bloodMax;
        const bool lowBefore = zoned && health.bloodLoss >= unconsciousLoss;
        if (!safe && health.bleedPerDay >= model_->bleedMinForBloodLoss) {
            health.bloodLoss += health.bleedPerDay * model_->bloodPerDayPerBleed / kSecondsPerDayF;
            health.bleedStoppedAt = -1;
        } else if (zoned) {
            if (health.bloodLoss <= 0.0f) {
                health.bleedStoppedAt = -1;
            } else if (health.bleedStoppedAt < 0) {
                health.bleedStoppedAt = seconds;
            } else if (static_cast<float>(seconds - health.bleedStoppedAt) >= model_->bloodRegenDelaySeconds * model_->stepsPerRealSecond) {
                health.bloodLoss =
                    std::max(0.0f, health.bloodLoss - model_->bloodRegenPerSecond / (model_->stepsPerRealSecond * model_->bloodMax));
            }
        } else if (health.bloodLoss > 0.0f) {
            health.bloodLoss = std::max(0.0f, health.bloodLoss - model_->bloodRecoveryPerDay / kSecondsPerDayF);
        }
        const bool lowAfter = zoned && health.bloodLoss >= unconsciousLoss;
        if (model_->stageOf(health.bloodLoss) != health.bloodStage || health.bloodLoss >= model_->bloodLethal || lowBefore != lowAfter) {
            recompute(pawn, health, true);
            if (health.dead) {
                continue;
            }
        }

        // Wounds turning infected and diseases moving on, once an update interval (each pawn at its own offset).
        if (!safe && (!health.diseases.empty() || !health.injuries.empty()) &&
            (seconds + static_cast<int64_t>(entt::to_integral(pawn))) % model_->diseaseUpdate == 0) {
            updateDiseases(pawn, health, seconds);
            if (health.dead) {
                continue;
            }
        }

        // Body zones: a zone that has not been hurt for healDelaySeconds (real seconds) and is not bleeding gets back
        // healPerSecond of its missing hit points once a real second, healAsleepFactor times that asleep.
        if (zoned && wingShare_ && (seconds + static_cast<int64_t>(entt::to_integral(pawn))) % std::max<int64_t>(1, static_cast<int64_t>(std::lround(model_->stepsPerRealSecond))) == 0) {
            healWings(pawn, health, seconds);
        }
        if (zoned && !health.injuries.empty()) {
            const int64_t perSecond = std::max<int64_t>(1, static_cast<int64_t>(std::lround(model_->stepsPerRealSecond)));
            const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
            if (kind != nullptr && (seconds + static_cast<int64_t>(entt::to_integral(pawn))) % perSecond == 0) {
                const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
                const int64_t delay = static_cast<int64_t>(model_->healDelaySeconds * model_->stepsPerRealSecond);
                const float keep =
                    std::max(0.0f, 1.0f - model_->healPerSecond * health.healBoost * (asleep_ && asleep_(pawn) ? model_->healAsleepFactor : 1.0f) *
                                              (talents_ != nullptr ? static_cast<float>(talents_->statFactor(pawn, "healSpeed")) : 1.0f));
                bool healedAny = false;
                for (size_t i = 0; i < health.injuries.size();) {
                    Injury& injury = health.injuries[i];
                    const size_t zone = injury.part < body.zoneOf.size() && body.zoneOf[injury.part] >= 0
                                            ? static_cast<size_t>(body.zoneOf[injury.part])
                                            : body.zones.size();
                    const bool rested = zone < body.zones.size() &&
                                        (zone >= health.zoneHurtAt.size() || health.zoneHurtAt[zone] < 0 ||
                                         seconds - health.zoneHurtAt[zone] >= delay) &&
                                        (zone >= health.zoneBleeds.size() || health.zoneBleeds[zone] == 0);
                    // A dirty wound on its way to an infection (rollInfection) festers until the infection has come. An
                    // artificial part does not heal: it is repaired (artificial-limbs.md).
                    const bool onArtificial = std::any_of(health.added.begin(), health.added.end(),
                                                          [&](const AddedPart& a) { return a.part == injury.part; });
                    if (!rested || onArtificial || model_->hediffs[injury.hediff.value].permanent || injury.infectAt >= 0) {
                        ++i;
                        continue;
                    }
                    injury.peak = std::max(injury.peak, injury.severity);
                    injury.severity *= keep;
                    healedAny = true;
                    if (injury.severity < model_->healGoneBelow) {
                        const Injury healed = injury;
                        health.injuries.erase(health.injuries.begin() + static_cast<std::ptrdiff_t>(i));
                        Rng scarRng(splitMix64(seed ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL) ^
                                               static_cast<uint64_t>(seconds) ^ (static_cast<uint64_t>(healed.part) << 40)));
                        leaveScar(pawn, health, healed, scarRng);
                    } else {
                        ++i;
                    }
                }
                if (healedAny) {
                    recompute(pawn, health, true);
                    if (health.dead) {
                        continue;
                    }
                }
            }
        }

        // Natural healing: every healInterval seconds (offset by the pawn's id so they don't all
        // heal in the same step), one random injury heals by the day's rate times a small factor.
        const int64_t interval = model_->healInterval;
        // Scars and old wounds never heal.
        healable_.clear();
        for (size_t i = 0; i < health.injuries.size(); ++i) {
            const uint16_t part = health.injuries[i].part;
            if (!model_->hediffs[health.injuries[i].hediff.value].permanent &&
                std::none_of(health.added.begin(), health.added.end(), [part](const AddedPart& a) { return a.part == part; })) {
                healable_.push_back(i);
            }
        }
        if (!healable_.empty() && (seconds + static_cast<int64_t>(entt::to_integral(pawn) % static_cast<uint32_t>(interval))) % interval == 0) {
            Rng rng(splitMix64(seed ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL) ^
                               static_cast<uint64_t>(seconds)));
            const size_t pick = healable_[rng.below(static_cast<uint32_t>(healable_.size()))];
            Injury& injury = health.injuries[pick];
            injury.peak = std::max(injury.peak, injury.severity);
            float rate = model_->naturalHealPerDay + model_->restBonus[static_cast<size_t>(health.rest)];
            if (injury.tended()) {
                const float q = std::clamp(injury.tendQuality, 0.0f, 1.0f);
                rate += model_->tendBonusLow + (model_->tendBonusHigh - model_->tendBonusLow) * q;
            }
            if (const PawnGenes* genes = reg.try_get<PawnGenes>(pawn)) {
                rate *= genes->effects.woundHealing;
            }
            rate *= mealHealFactor(pawn, seconds);
            injury.severity -= rate * health.healBoost * model_->healFactor;
            if (injury.severity <= 0.0f) {
                const Injury healed = injury;
                health.injuries.erase(health.injuries.begin() + static_cast<std::ptrdiff_t>(pick));
                leaveScar(pawn, health, healed, rng);
            }
            recompute(pawn, health, true);
        }
    }
}

// ---- Reading ---------------------------------------------------------------------------------------

float HealthSystem::partMaxHitPoints(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr) {
        return 0.0f;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
        return 0.0f;
    }
    return body.parts[static_cast<size_t>(part)].hitPoints * healthHpFactor(*model_, body, reg.get<Health>(pawn));
}

// ---- Surgery (task H3) ------------------------------------------------------------------------------

PartCondition HealthSystem::partCondition(Entity pawn, int part, bool* ok) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (ok != nullptr) {
        *ok = false;
    }
    if (kind == nullptr) {
        return PartCondition::Whole;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
        return PartCondition::Whole;
    }
    if (ok != nullptr) {
        *ok = true;
    }
    const Health& health = reg.get<Health>(pawn);
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    const size_t i = static_cast<size_t>(part);
    if (eval.covered[i] != 0) {
        return PartCondition::Covered;
    }
    if (eval.added[i] > 0.0f) {
        return PartCondition::Fitted;
    }
    if (eval.gone[i] == 0) {
        return PartCondition::Whole;
    }
    const bool exact = std::any_of(health.missing.begin(), health.missing.end(),
                                   [part](const MissingPart& m) { return m.part == part; });
    return exact ? PartCondition::Missing : PartCondition::Under;
}

std::string HealthSystem::partDef(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || part < 0) {
        return std::string();
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    return static_cast<size_t>(part) < body.parts.size() ? body.parts[static_cast<size_t>(part)].def : std::string();
}

bool HealthSystem::partIsUnder(Entity pawn, int part, int under) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr || under < 0) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    return static_cast<size_t>(under) < body.parts.size() && part > under && part < body.parts[static_cast<size_t>(under)].end;
}

bool HealthSystem::partIsLimb(Entity pawn, int part) const {
    const std::string def = partDef(pawn, part);
    if (def.empty()) {
        return false;
    }
    for (const HealthModel::Capacity& c : model_->capacities) {
        if (!c.limbs.present) {
            continue;
        }
        if (def == c.limbs.core || def == c.limbs.digit ||
            std::find(c.limbs.segments.begin(), c.limbs.segments.end(), def) != c.limbs.segments.end()) {
            return true;
        }
    }
    return false;
}

bool HealthSystem::canRemovePart(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || reg.get<Health>(pawn).dead || partCondition(pawn, part) != PartCondition::Whole) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const HealthModel::Part& p = body.parts[static_cast<size_t>(part)];
    if (!p.destroyable) {
        return false;
    }
    for (int i = part; i < p.end; ++i) {
        if (body.parts[static_cast<size_t>(i)].lethal) {
            return false;
        }
    }
    return true;
}

DefId HealthSystem::addedAt(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn)) {
        return DefId{};
    }
    for (const AddedPart& a : reg.get<Health>(pawn).added) {
        if (a.part == part) {
            return a.hediff;
        }
    }
    return DefId{};
}

bool HealthSystem::addedInfo(DefId hediff, std::string& partDef, DefId& item, float& efficiency) const {
    if (!hediff.valid() || hediff.value >= model_->addedDefs.size() || !model_->addedDefs[hediff.value].valid) {
        return false;
    }
    const HealthModel::AddedDef& a = model_->addedDefs[hediff.value];
    partDef = a.part;
    item = a.item;
    efficiency = a.efficiency;
    return true;
}

bool HealthSystem::installPart(Entity pawn, int part, DefId hediff, float tendQuality) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || !hediff.valid() || hediff.value >= model_->addedDefs.size() || !model_->addedDefs[hediff.value].valid) {
        return false;
    }
    Health& health = reg.get<Health>(pawn);
    const PartCondition condition = partCondition(pawn, part);
    if (health.dead || (condition != PartCondition::Whole && condition != PartCondition::Missing) ||
        model_->bodies[static_cast<size_t>(kind->body)].parts[static_cast<size_t>(part)].def != model_->addedDefs[hediff.value].part) {
        return false;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const int end = body.parts[static_cast<size_t>(part)].end;
    // The natural part and what is under it are replaced: their wounds go.
    health.injuries.erase(std::remove_if(health.injuries.begin(), health.injuries.end(),
                                         [&](const Injury& i) { return i.part >= part && i.part < end; }),
                          health.injuries.end());
    for (MissingPart& m : health.missing) {
        if (m.part == part && !m.tended()) {
            m.tendQuality = std::max(0.0f, tendQuality);
        }
    }
    // Lost parts under the one that was lost are covered by the new part.
    health.missing.erase(std::remove_if(health.missing.begin(), health.missing.end(),
                                        [&](const MissingPart& m) { return m.part > part && m.part < end; }),
                         health.missing.end());
    health.added.push_back(AddedPart{static_cast<uint16_t>(part), hediff});
    recompute(pawn, health, true);
    return true;
}

DefId HealthSystem::uninstallPart(Entity pawn, int part, float tendQuality) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || part < 0) {
        return DefId{};
    }
    Health& health = reg.get<Health>(pawn);
    const auto found = std::find_if(health.added.begin(), health.added.end(), [part](const AddedPart& a) { return a.part == part; });
    if (health.dead || found == health.added.end()) {
        return DefId{};
    }
    const DefId hediff = found->hediff;
    health.added.erase(found);
    const bool lost = std::any_of(health.missing.begin(), health.missing.end(),
                                  [part](const MissingPart& m) { return m.part == part; });
    if (!lost) {
        destroyPart(pawn, health, part, 0.0f);
    }
    for (MissingPart& m : health.missing) {
        if (m.part == part) {
            m.tendQuality = std::max(0.0f, tendQuality);
        }
    }
    recompute(pawn, health, true);
    return hediff;
}

bool HealthSystem::removePart(Entity pawn, int part, float tendQuality) {
    if (!canRemovePart(pawn, part)) {
        return false;
    }
    Health& health = things_.registry().get<Health>(pawn);
    destroyPart(pawn, health, part, 0.0f);
    for (MissingPart& m : health.missing) {
        if (m.part == part) {
            m.tendQuality = tendQuality < 0.0f ? -1.0f : tendQuality;  // below 0: left untended
        }
    }
    recompute(pawn, health, true);
    return true;
}

void HealthSystem::botch(Entity pawn, int part, float fraction) {
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr || part < 0 || !(fraction > 0.0f)) {
        return;
    }
    Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (health.dead || static_cast<size_t>(part) >= body.parts.size()) {
        return;
    }
    int target = part;
    while (target > 0 && partCondition(pawn, target) != PartCondition::Whole && partCondition(pawn, target) != PartCondition::Fitted) {
        target = body.parts[static_cast<size_t>(target)].parent;
    }
    const DefId cut = damageTypeId("Cut");
    if (!cut.valid() || target < 0) {
        return;
    }
    // A cut never destroys the part: it leaves one hit point at least.
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    const float room = eval.maxHp(target) - eval.damage[static_cast<size_t>(target)] - 1.0f;
    if (room <= 0.0f) {
        return;
    }
    const DefId hediff = model_->damageTypes[cut.value].hediff;
    damagePart(pawn, health, target, hediff, std::min(fraction * eval.maxHp(target), room));
    recompute(pawn, health, true);
}

// ---- Artificial limbs (docs/design/artificial-limbs.md) ----------------------------------------------------

int HealthSystem::zoneArtificialLimb(Entity pawn, const Health& health, int zone) const {
    const HealthModel::Kind* kind = healthKindOf(*model_, things_.registry(), pawn);
    if (kind == nullptr || zone < 0) {
        return -1;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    for (const AddedPart& a : health.added) {
        if (a.part < body.zoneOf.size() && body.zoneOf[a.part] == zone && a.hediff.valid() && a.hediff.value < model_->addedDefs.size() &&
            model_->addedDefs[a.hediff.value].wholeLimb) {
            return static_cast<int>(a.part);
        }
    }
    return -1;
}

LimbTier HealthSystem::limbTier(Entity pawn, int slot, float* hpShare) const {
    if (hpShare != nullptr) {
        *hpShare = 1.0f;
    }
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr || slot < 0 || slot >= kLimbSlots) {
        return LimbTier::None;
    }
    const Health& health = reg.get<Health>(pawn);
    if (health.added.empty()) {
        return LimbTier::None;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const HealthModel::ZoneKind want = slot <= kLimbRightArm ? HealthModel::ZoneKind::Arm : HealthModel::ZoneKind::Leg;
    const int nth = slot % 2;  // the first arm (or leg) zone is the left one
    int seen = 0;
    for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
        if (body.zones[static_cast<size_t>(z)].kind != want) {
            continue;
        }
        if (seen++ != nth) {
            continue;
        }
        const int limb = zoneArtificialLimb(pawn, health, z);
        if (limb < 0) {
            return LimbTier::None;
        }
        const DefId hediff = addedAt(pawn, limb);
        if (hpShare != nullptr) {
            const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
            *hpShare = eval.hpFraction(limb);
        }
        return model_->addedDefs[hediff.value].tier;
    }
    return LimbTier::None;
}

LimbTier HealthSystem::artificialAt(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr || part < 0) {
        return LimbTier::None;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    for (const AddedPart& a : reg.get<Health>(pawn).added) {
        if (a.part < body.parts.size() && part >= static_cast<int>(a.part) && part < body.parts[a.part].end &&
            a.hediff.value < model_->addedDefs.size()) {
            return model_->addedDefs[a.hediff.value].tier;
        }
    }
    return LimbTier::None;
}

float HealthSystem::limbStaminaFactor(Entity pawn, bool arms, bool legs) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn) || reg.get<Health>(pawn).added.empty() || (!arms && !legs)) {
        return 1.0f;
    }
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr) {
        return 1.0f;
    }
    const Health& health = reg.get<Health>(pawn);
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    float sum = 0.0f;
    int limbs = 0;
    for (int z = 0; z < static_cast<int>(body.zones.size()); ++z) {
        const HealthModel::ZoneKind k = body.zones[static_cast<size_t>(z)].kind;
        if (!((arms && k == HealthModel::ZoneKind::Arm) || (legs && k == HealthModel::ZoneKind::Leg))) {
            continue;
        }
        const int limb = zoneArtificialLimb(pawn, health, z);
        const DefId hediff = limb >= 0 ? addedAt(pawn, limb) : DefId{};
        sum += hediff.valid() ? model_->addedDefs[hediff.value].staminaFactor : 1.0f;
        ++limbs;
    }
    return limbs > 0 ? sum / static_cast<float>(limbs) : 1.0f;
}

std::vector<LimbRepair> HealthSystem::repairable(Entity pawn) const {
    std::vector<LimbRepair> out;
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr) {
        return out;
    }
    const Health& health = reg.get<Health>(pawn);
    if (health.dead || health.added.empty()) {
        return out;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    for (const AddedPart& a : health.added) {
        if (a.part >= body.parts.size() || eval.damage[a.part] <= 0.0f) {
            continue;
        }
        out.push_back(LimbRepair{static_cast<int>(a.part), std::min(eval.damage[a.part], eval.maxHp(a.part)), eval.maxHp(a.part)});
    }
    std::stable_sort(out.begin(), out.end(), [](const LimbRepair& x, const LimbRepair& y) { return x.damage / x.maxHp > y.damage / y.maxHp; });
    return out;
}

float HealthSystem::repairPart(Entity pawn, int part, float hp) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health>(pawn) || !(hp > 0.0f) || !addedAt(pawn, part).valid()) {
        return 0.0f;
    }
    Health& health = reg.get<Health>(pawn);
    float taken = 0.0f;
    for (size_t i = health.injuries.size(); i-- > 0 && hp > 0.0f;) {
        Injury& injury = health.injuries[i];
        if (injury.part != part) {
            continue;
        }
        const float off = std::min(hp, injury.severity);
        injury.severity -= off;
        hp -= off;
        taken += off;
        if (injury.severity <= 1.0e-4f) {
            health.injuries.erase(health.injuries.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    if (taken > 0.0f) {
        recompute(pawn, health, true);
    }
    return taken;
}

std::vector<TakenPart> HealthSystem::takeArtificialParts(Entity pawn) {
    std::vector<TakenPart> out;
    entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = reg.valid(pawn) ? healthKindOf(*model_, reg, pawn) : nullptr;
    if (kind == nullptr) {
        return out;
    }
    Health& health = reg.get<Health>(pawn);
    if (!health.dead || health.added.empty()) {
        return out;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    const std::vector<AddedPart> added = health.added;
    for (const AddedPart& a : added) {
        if (a.hediff.value >= model_->addedDefs.size() || !model_->addedDefs[a.hediff.value].item.valid() || a.part >= body.parts.size()) {
            continue;
        }
        const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
        out.push_back(TakenPart{model_->addedDefs[a.hediff.value].item, eval.hpFraction(a.part)});
        const int part = a.part;
        health.added.erase(std::remove_if(health.added.begin(), health.added.end(), [part](const AddedPart& x) { return x.part == part; }),
                           health.added.end());
        health.injuries.erase(std::remove_if(health.injuries.begin(), health.injuries.end(), [part](const Injury& i) { return i.part == part; }),
                              health.injuries.end());
        if (std::none_of(health.missing.begin(), health.missing.end(), [part](const MissingPart& m) { return m.part == part; })) {
            MissingPart lost;
            lost.part = static_cast<uint16_t>(part);
            lost.tendQuality = 0.0f;  // (a dead body: nothing bleeds)
            health.missing.push_back(lost);
        }
    }
    health.dirty = true;
    recompute(pawn, health, false);
    return out;
}

const std::vector<DefId>& HealthSystem::freeFitParts() const { return model_->freeFit; }

float HealthSystem::partHitPoints(Entity pawn, int part) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    if (kind == nullptr) {
        return 0.0f;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    if (part < 0 || static_cast<size_t>(part) >= body.parts.size()) {
        return 0.0f;
    }
    const Health& health = reg.get<Health>(pawn);
    const HealthEval eval(*model_, body, health, healthHpFactor(*model_, body, health));
    return eval.hpFraction(part) * eval.maxHp(part);
}

float HealthSystem::workSpeedFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return health != nullptr ? health->workSpeedFactor : 1.0f;
}

float HealthSystem::hungerFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return health != nullptr ? health->hungerFactor : 1.0f;
}

float HealthSystem::capacityValue(Entity pawn, const std::string& capacity) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead) {
        return health == nullptr ? 1.0f : 0.0f;
    }
    for (size_t i = 0; i < model_->capacities.size() && i < health->capacities.size(); ++i) {
        if (model_->capacities[i].name == capacity) {
            return std::max(0.0f, health->capacities[i]);
        }
    }
    return 1.0f;
}

bool HealthSystem::report(Entity pawn, HealthReport& out) const {
    const entt::registry& reg = things_.registry();
    const HealthModel::Kind* kind = healthKindOf(*model_, reg, pawn);
    out = HealthReport();
    if (kind == nullptr) {
        return false;
    }
    // A pawn that has not been through a step yet has no derived values: work them out on a copy.
    Health health = reg.get<Health>(pawn);
    if (health.dirty) {
        DeathCause cause = DeathCause::None;
        bool shouldBeDown = false;
        HealthMods mods;
        if (mods_) {
            mods_(pawn, mods);
        }
        const bool fightsToDeath = kind->monster && !healthWantedAlive(*model_, *kind, reg, health);
        derive(kind->body, kind->healthScale, kind->mechanical, fightsToDeath, mods, health, cause, shouldBeDown,
               traits_ != nullptr ? traits_->of(pawn).painShockOffset : 0.0f);
        if (!health.dead && cause != DeathCause::None) {
            health.dead = true;
            health.cause = cause;
        }
        health.downed = !health.dead && shouldBeDown;
    }
    const HealthModel::Body& body = model_->bodies[static_cast<size_t>(kind->body)];
    out.dead = health.dead;
    out.downed = health.downed;
    out.cause = health.cause;
    out.protagonist = health.protagonist;
    out.pain = health.pain;
    out.bleedPerDay = health.bleedPerDay;
    out.bloodLoss = health.bloodLoss;
    for (const Injury& injury : health.injuries) {
        HealthReport::InjuryLine line;
        line.part = body.parts[injury.part].label;
        line.injury = injury.hediff.valid() ? things_.defs().get(injury.hediff).label() : std::string();
        line.severity = injury.severity;
        line.tended = injury.tended();
        line.tendQuality = injury.tendQuality;
        line.permanent = injury.hediff.valid() && model_->hediffs[injury.hediff.value].permanent;
        out.injuries.push_back(std::move(line));
    }
    for (const MissingPart& missing : health.missing) {
        const bool fitted = std::any_of(health.added.begin(), health.added.end(),
                                        [&](const AddedPart& a) { return a.part == missing.part; });
        if (!fitted) {
            out.missingParts.push_back(body.parts[missing.part].label);
        }
    }
    for (const AddedPart& a : health.added) {
        if (a.part < body.parts.size() && a.hediff.valid() && a.hediff.value < model_->addedDefs.size()) {
            out.addedParts.push_back(HealthReport::AddedLine{body.parts[a.part].label, things_.defs().get(a.hediff).label(),
                                                             model_->addedDefs[a.hediff.value].efficiency});
        }
    }
    for (const EnvironmentHediff& env : health.environment) {
        const HealthModel::EnvironmentDef* def = model_->environmentOf(env.def);
        if (def == nullptr) {
            continue;
        }
        HealthReport::EnvironmentLine line;
        line.name = things_.defs().get(env.def).label();
        line.severity = env.severity;
        const int stage = HealthModel::stageIn(def->stages, env.severity);
        if (stage >= 0) {
            line.stage = things_.defs().get(env.def).text(("stages." + std::to_string(stage) + ".label").c_str());
            line.lifeThreatening = stage < static_cast<int>(def->lifeThreatening.size()) && def->lifeThreatening[static_cast<size_t>(stage)] != 0;
        }
        out.environment.push_back(std::move(line));
    }
    const int64_t reportNow = clock_ != nullptr ? *clock_ : 0;
    for (const Disease& disease : health.diseases) {
        const HealthModel::DiseaseDef* def = model_->diseaseOf(disease.def);
        if (def == nullptr) {
            continue;
        }
        HealthReport::DiseaseLine line;
        line.name = things_.defs().get(disease.def).label();
        if (disease.part >= 0 && static_cast<size_t>(disease.part) < body.parts.size()) {
            line.part = body.parts[static_cast<size_t>(disease.part)].label;
        }
        line.severity = disease.severity;
        line.immunity = immunity(pawn, disease.def);
        line.tended = disease.tendedUntil > reportNow && disease.tendQuality >= 0.0f;
        const int stage = HealthModel::stageIn(def->stages, disease.severity);
        if (stage >= 0) {
            line.stage = things_.defs().get(disease.def).text(("stages." + std::to_string(stage) + ".label").c_str());
            line.lifeThreatening = static_cast<size_t>(stage) < def->lifeThreatening.size() && def->lifeThreatening[static_cast<size_t>(stage)] != 0;
            line.visible = def->stages[static_cast<size_t>(stage)].visible;
        } else {
            line.visible = false;
        }
        out.diseases.push_back(std::move(line));
    }
    for (size_t i = 0; i < model_->capacities.size() && i < health.capacities.size(); ++i) {
        out.capacities.push_back(HealthReport::CapacityLine{model_->capacities[i].name, health.capacities[i]});
    }
    return true;
}

}  // namespace colony
