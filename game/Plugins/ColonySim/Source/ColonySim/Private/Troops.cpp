#include "ColonySim/Troops.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Random.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

void troopRead(const Def& def, TroopSpec& out) {
    if (def.count("troops.skill") >= 2) {
        out.skillMin = static_cast<int>(def.integer("troops.skill.0", out.skillMin));
        out.skillMax = std::max(out.skillMin, static_cast<int>(def.integer("troops.skill.1", out.skillMin)));
    }
    out.quality = static_cast<int>(def.integer("troops.quality", out.quality));
    out.cost = static_cast<float>(def.number("troops.cost", out.cost));
    out.nerve = static_cast<float>(def.number("troops.nerve", out.nerve));
    if (const size_t n = def.count("troops.implants")) {
        out.implants.clear();
        for (size_t i = 0; i < n; ++i) {
            const std::string at = "troops.implants." + std::to_string(i);
            out.implants.emplace_back(def.text((at + ".hediff").c_str()), static_cast<float>(def.number((at + ".chance").c_str(), 1.0)));
        }
    }
    out.powerLevel = static_cast<int>(def.integer("troops.powers.level", out.powerLevel));
    for (size_t i = 0; i < def.count("troops.powers.names"); ++i) {
        out.powers.push_back(def.textAt("troops.powers.names", i));
    }
    for (size_t i = 0; i < def.count("troops.traits"); ++i) {
        out.traits.push_back(def.textAt("troops.traits", i));
    }
}

}  // namespace

TroopSpec readTroops(const Def* faction, const Def* kind) {
    TroopSpec spec;
    if (faction != nullptr) {
        troopRead(*faction, spec);
    }
    if (kind != nullptr) {
        troopRead(*kind, spec);
    }
    spec.cost = std::max(0.05f, spec.cost);
    spec.quality = std::min(spec.quality, 6);
    return spec;
}

void trainTroop(const DefDatabase& defs, const TroopSpec& spec, uint64_t seed, Colonist& person) {
    Rng rng(splitMix64(seed ^ 0x7120095ULL));
    if (spec.skillMin >= 0) {
        for (SkillRecord& skill : person.skills) {
            if (skill.def != "Shooting" && skill.def != "Melee") {
                continue;
            }
            const int level = spec.skillMin + static_cast<int>(rng.below(static_cast<uint32_t>(spec.skillMax - spec.skillMin + 1)));
            skill.level = skill.disabled ? skill.level : std::clamp(level, 0, 20);
            skill.xp = 0.0f;
        }
    }
    for (const std::string& trait : spec.traits) {
        const bool has = std::any_of(person.traits.begin(), person.traits.end(), [&](const TraitRecord& t) { return t.def == trait; });
        if (!has && defs.find("Traits", trait) != nullptr) {
            person.traits.push_back(TraitRecord{trait, 0});
        }
    }
}

void outfitTroop(Things& things, HealthSystem& health, const DefDatabase& defs, const TroopSpec& spec, uint64_t seed,
                 Entity pawn) {
    entt::registry& reg = things.registry();
    Rng rng(splitMix64(seed ^ 0x0F17ULL));
    if (const Gear* gear = reg.try_get<Gear>(pawn); gear != nullptr && spec.quality >= 0) {
        std::vector<Entity> worn = gear->apparel;
        if (gear->weapon != kNoEntity) {
            worn.push_back(gear->weapon);
        }
        for (const Entity item : worn) {
            const uint32_t roll = rng.below(5);
            const int level = std::clamp(spec.quality + (roll == 0 ? -1 : roll == 1 ? 1 : 0), 0, 6);
            if (reg.valid(item)) {
                reg.emplace_or_replace<Quality>(item, Quality{static_cast<uint8_t>(level)});
            }
        }
    }
    if (spec.powerLevel > 0 && reg.valid(pawn)) {
        Attunement given;
        given.level = spec.powerLevel;
        given.focus = 1.0f;
        for (const std::string& name : spec.powers) {
            if (const DefId id = defs.idOf("Powers", name); id.valid()) {
                given.powers.push_back(id);
            }
        }
        std::sort(given.powers.begin(), given.powers.end(), [](DefId x, DefId y) { return x.value < y.value; });
        reg.emplace_or_replace<Attunement>(pawn, std::move(given));
    }
    const Thing* body = reg.try_get<Thing>(pawn);
    for (const auto& [name, chance] : spec.implants) {
        const float roll = rng.unit();
        const uint32_t side = rng.next();
        const DefId hediff = defs.idOf("Hediffs", name);
        std::string partDef;
        DefId item;
        float efficiency = 0.0f;
        if (body == nullptr || roll >= chance || !hediff.valid() || !health.addedInfo(hediff, partDef, item, efficiency)) {
            continue;
        }
        const std::vector<int> parts = health.partsOfDef(body->def, partDef);
        for (size_t i = 0; i < parts.size(); ++i) {
            if (health.installPart(pawn, parts[(i + side) % parts.size()], hediff, 1.0f)) {
                break;  // the first side that is still its own
            }
        }
    }
}

bool factionEmerged(const Def& faction, double day, float points) {
    // Once the colony is worth their while, or in the end anyway: a small colony isn't left alone for ever.
    return day >= faction.number("emerges.day", 0.0) &&
           (points >= static_cast<float>(faction.number("emerges.points", 0.0)) || day >= faction.number("emerges.anyway", 1e9));
}

std::string factionStandIn(const DefDatabase& defs, const std::string& faction, double day, float points) {
    std::string name = faction;
    for (int guard = 0; guard < 8; ++guard) {
        const Def* def = defs.find("Factions", name);
        if (def == nullptr) {
            return faction;
        }
        if (factionEmerged(*def, day, points)) {
            return name;
        }
        name = def->text("beforeThen");
    }
    return faction;
}

}  // namespace colony
