#include "ColonySim/ItemInfo.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Repair.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace colony {

namespace {

constexpr float kItemTipStepsPerSecond = 30.0f;  // steps per real second at 1x (CLAUDE.md "Units")

std::string itemTipNum(double v, int decimals) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

// A number with only the decimals it needs (12, 2.5, 0.25).
std::string itemTipShort(double v) {
    if (v != 0.0 && std::fabs(v) < 0.1) {
        return itemTipNum(v, 3);
    }
    if (std::fabs(v - std::round(v)) < 0.005) {
        return itemTipNum(std::round(v), 0);
    }
    if (std::fabs(v * 10.0 - std::round(v * 10.0)) < 0.05) {
        return itemTipNum(v, 1);
    }
    return itemTipNum(v, 2);
}

std::string itemTipSigned(double v, const std::string& text) { return (v >= 0.0 ? "+" : "") + text; }

std::string itemTipCapital(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') {
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    }
    return s;
}

// "shootingAccuracyPawn" -> "Shooting accuracy"; a few RimWorld stat names get plainer words.
std::string itemTipStatName(const std::string& key) {
    if (key == "shootingAccuracyPawn") return "Shooting accuracy";
    if (key == "aimingDelayFactor") return "Aiming time";
    if (key == "rangedCooldownFactor") return "Gun cooldown";
    if (key == "moveSpeed") return "Move speed";
    if (key == "workSpeedGlobal") return "Work speed";
    std::string out;
    for (const char c : key) {
        if (c >= 'A' && c <= 'Z') {
            out += ' ';
            out += static_cast<char>(c - 'A' + 'a');
        } else {
            out += c;
        }
    }
    return itemTipCapital(out);
}

// Stats that are shares (factors, resistances, sensitivities) read as percentages; the rest as plain numbers.
bool itemTipStatIsShare(const std::string& key) {
    const auto ends = [&](const char* tail) {
        const std::string t(tail);
        return key.size() >= t.size() && key.compare(key.size() - t.size(), t.size(), t) == 0;
    };
    return ends("Factor") || ends("Resistance") || ends("Sensitivity") || ends("Global") || ends("Multiplier");
}

std::string itemTipStatValue(const std::string& key, double v) {
    if (itemTipStatIsShare(key)) {
        return itemTipSigned(v, itemTipShort(v * 100.0) + "%");
    }
    return itemTipSigned(v, itemTipShort(v));
}

double itemTipQualityNumber(const DefDatabase& defs, int quality, const char* field, double fallback) {
    const Def* rules = defs.find("Rules", "QualityRules");
    if (rules == nullptr || quality < 0) {
        return fallback;
    }
    return rules->number(("levels." + std::to_string(quality) + "." + field).c_str(), fallback);
}

// The body slot words of a piece of apparel (the inventory window's slots).
const char* itemTipSlotOf(const ApparelStats& stats, DefId def) {
    const auto has = [](const std::vector<std::string>& list, const char* name) {
        return std::find(list.begin(), list.end(), name) != list.end();
    };
    const std::vector<std::string>& groups = stats.groups(def);
    const std::vector<std::string>& layers = stats.layers(def);
    if (stats.isShield(def)) return "Shield";
    if (has(layers, "Belt")) return "Belt";
    if (has(groups, "FullHead") || has(groups, "UpperHead") || has(groups, "Eyes") || has(layers, "Overhead")) return "Head";
    if (has(groups, "Torso") || has(groups, "Shoulders") || has(groups, "Arms")) return "Torso";
    if (has(groups, "Legs")) return "Legs";
    if (has(groups, "Feet")) return "Feet";
    if (has(groups, "Hands")) return "Hands";
    return "Accessory";
}

void itemTipWeapon(const Sim& sim, Entity thing, const Def& usual, ItemTip& tip) {
    const DefDatabase& defs = sim.abilityTuning().all();  // with what the master menu changed
    const Def& def = defs.get(usual.id());
    const CombatSystem& combat = sim.combat();
    const DefId id = def.id();
    const bool gun = combat.isGun(id);
    tip.lines.push_back({combat.needsBothHands(id) ? "Two-hand" : "One-hand",
                         gun ? itemTipCapital(def.text("weaponSlot", "Primary")) : std::string("Melee"), TipTone::White});
    if (gun) {
        const Def* bullet = defs.find("Projectiles", def.text("verbs.0.defaultProjectile"));
        const float damage = (bullet != nullptr ? static_cast<float>(bullet->number("projectile.damageAmountBase", 0.0)) : 0.0f) *
                             combat.rangedDamageFactor(thing);
        int shots = static_cast<int>(def.number("verbs.0.burstShotCount", 1.0));
        if (const Def* rules = defs.find("Rules", "CombatRules"); rules != nullptr && rules->has("cooldownBursts")) {
            shots = std::max(1, static_cast<int>(std::lround(shots * rules->number("cooldownBursts.shotsFactor", 1.0))));
        }
        const double warmup = def.number("verbs.0.warmupTime", 0.0);
        const double cooldown = def.number("stats.rangedWeaponCooldown", 0.0);
        const double cycleSeconds = (warmup + cooldown) / kItemTipStepsPerSecond;
        if (damage > 0.0f) {
            tip.lines.push_back({itemTipShort(damage) + " Damage" + (shots > 1 ? " x" + std::to_string(shots) : std::string()),
                                 "Range " + itemTipShort(def.number("verbs.0.range", 0.0)) + " m", TipTone::White});
            if (cycleSeconds > 0.0) {
                tip.lines.push_back({"(" + itemTipNum(damage * shots / cycleSeconds, 1) + " damage per second)", "", TipTone::White});
            }
            // How many it holds and how long a new magazine takes, run dry (docs/design/reloading.md).
            if (const int holds = static_cast<int>(def.number("magazineSize", 0.0)); holds > 0) {
                tip.lines.push_back({"Magazine " + std::to_string(holds),
                                     "Reload " + itemTipShort(def.number("reloadTime", 0.0) / kItemTipStepsPerSecond) + " s", TipTone::White});
            }
            if (bullet != nullptr && bullet->number("projectile.armorPenetrationBase", 0.0) > 0.0) {
                tip.lines.push_back({"Armour penetration " + itemTipNum(100.0 * bullet->number("projectile.armorPenetrationBase", 0.0) *
                                                                          combat.rangedDamageFactor(thing), 0) + "%",
                                     "", TipTone::White});
            }
        }
        if (const int most = combat.ammoHolds(id); most > 0) {  // a launcher (docs/design/launcher-ammo.md)
            const int left = combat.ammoLeft(thing);
            tip.lines.push_back({"Ammo " + std::to_string(left < 0 ? most : left) + " of " + std::to_string(most),
                                 itemTipCapital(defs.get(combat.ammoOf(id)).label()), left == 0 ? TipTone::Red : TipTone::White});
        }
        const float accuracy = combat.rangedAccuracyFactor(thing);
        if (def.has("stats.accuracyShort")) {
            const auto pct = [&](const char* key) {
                return itemTipNum(std::min(100.0, 100.0 * def.number(key, 0.0) * accuracy), 0);
            };
            tip.lines.push_back({"Accuracy " + pct("stats.accuracyTouch") + " / " + pct("stats.accuracyShort") + " / " + pct("stats.accuracyMedium") +
                                     " / " + pct("stats.accuracyLong") + "%",
                                 "", TipTone::White});
        }
        for (const DefId part : sim.repair().fitted(thing)) {
            const Def& p = defs.get(part);
            std::string what;
            for (const std::string& key : p.keys("upgrade.stats")) {
                const double f = p.number(("upgrade.stats." + key).c_str(), 1.0);
                std::string name = key.size() > 6 && key.compare(key.size() - 6, 6, "Factor") == 0 ? key.substr(0, key.size() - 6) : key;
                what += (what.empty() ? "" : ", ") + itemTipSigned(f - 1.0, itemTipShort((f - 1.0) * 100.0) + "% " + name);
            }
            tip.lines.push_back({"Fitted: " + p.label() + (what.empty() ? "" : " (" + what + ")"), "", TipTone::Green});
        }
        return;
    }
    // A melee weapon: its blows' damage range, the time between blows and the damage a second, as fighters swing it.
    const Def* meleeRules = defs.find("Rules", "MeleeRules");
    const double timeFactor = (meleeRules != nullptr ? meleeRules->number("attackTimeFactor", 1.0) : 1.0) * def.number("stats.meleeCooldownMultiplier", 1.0) /
                              std::max(0.1, def.number("swingSpeed", 1.0));
    float lo = 0.0f, hi = 0.0f;
    double weightSum = 0.0, damageSum = 0.0, secondsSum = 0.0, penSum = 0.0;
    for (size_t i = 0; i < def.count("tools"); ++i) {
        const std::string base = "tools." + std::to_string(i);
        const DefId type = defs.idOf("DamageTypes", def.textAt((base + ".capacities").c_str(), 0));
        const float power = static_cast<float>(def.number((base + ".power").c_str(), 0.0)) * combat.meleeDamageFactor(thing, type);
        if (power <= 0.0f) {
            continue;
        }
        lo = lo == 0.0f ? power : std::min(lo, power);
        hi = std::max(hi, power);
        const double seconds = def.number((base + ".cooldownTime").c_str(), 60.0) * timeFactor / kItemTipStepsPerSecond;
        const double weight = def.number((base + ".chanceFactor").c_str(), 1.0) * std::max(0.1f, power);  // as MeleeSystem picks
        weightSum += weight;
        damageSum += weight * power;
        secondsSum += weight * seconds;
        penSum += weight * def.number((base + ".armorPenetration").c_str(), 0.0) * combat.meleeDamageFactor(thing, type);
    }
    if (weightSum > 0.0) {
        const std::string range = std::lround(lo) == std::lround(hi) ? itemTipNum(hi, 0) : itemTipNum(lo, 0) + " - " + itemTipNum(hi, 0);
        tip.lines.push_back({range + " Damage", "Speed " + itemTipNum(secondsSum / weightSum, 2), TipTone::White});
        tip.lines.push_back({"(" + itemTipNum(damageSum / secondsSum, 1) + " damage per second)", "", TipTone::White});
        if (penSum > 0.0) {
            tip.lines.push_back({"Armour penetration " + itemTipNum(100.0 * penSum / weightSum, 0) + "%", "", TipTone::White});
        }
    }
}

void itemTipApparel(const Sim& sim, Entity thing, const Def& def, ItemTip& tip) {
    const ApparelStats& stats = sim.apparel().stats();
    const entt::registry& reg = sim.things().registry();
    const GearKind kind = stats.gearKind(def.id());
    tip.lines.push_back({itemTipSlotOf(stats, def.id()),
                         kind == GearKind::Armour ? "Armour" : kind == GearKind::Clothing ? "Clothing" : "Gear", TipTone::White});
    const Mitigation m = stats.mitigation(reg, thing);
    for (int f = 0; f < kMitigationFields; ++f) {
        if (std::fabs(m.pct[f]) >= 0.5f) {
            tip.lines.push_back({itemTipSigned(m.pct[f], itemTipNum(m.pct[f], 0) + "% ") + itemTipCapital(Mitigation::fieldName(f)) + " armour", "",
                                 m.pct[f] < 0.0f ? TipTone::Red : TipTone::White});
        }
    }
    if (stats.isShield(def.id())) {
        tip.lines.push_back({"Block " + itemTipShort(stats.shieldBlock(reg, thing)), "Catch " + itemTipShort(100.0 * stats.catchChance(def.id())) + "%",
                             TipTone::White});
    }
    if (const BeltModel& belts = sim.belts(); belts.isBelt(def.id())) {
        const BeltStats& b = belts.stats(def.id());
        const float holds = belts.holds(def.id(), stats.qualityOf(reg, thing));
        const BeltCharge* charge = reg.try_get<BeltCharge>(thing);
        const float fill = charge != nullptr ? charge->fill : 1.0f;
        tip.lines.push_back({"Stops " + itemTipNum(holds, 0) + " ranged damage", charge != nullptr && charge->broken ? "Broken" : itemTipNum(100.0 * fill, 0) + "%",
                             charge != nullptr && charge->broken ? TipTone::Red : TipTone::White});
        tip.lines.push_back({"Charges in " + itemTipShort(static_cast<double>(b.rechargeSteps) / kStepsPerRealSecondAt1x / 60.0) + " min", "", TipTone::White});
        tip.lines.push_back({"Only while no gun is in hand", "", TipTone::White});
    }
    const float cold = stats.insulationCold(reg, thing);
    const float heat = stats.insulationHeat(reg, thing);
    if (cold >= 0.5f) {
        tip.lines.push_back({"+" + itemTipNum(cold, 0) + " \xC2\xB0" "C cold insulation", "", TipTone::White});
    }
    if (heat >= 0.5f) {
        tip.lines.push_back({"+" + itemTipNum(heat, 0) + " \xC2\xB0" "C heat insulation", "", TipTone::White});
    }
}

void itemTipBuilding(const Sim& sim, Entity thing, const Def& def, ItemTip& tip) {
    std::string category = def.text("designationCategory");
    tip.lines.push_back({category.empty() ? std::string("Building") : category, def.flag("building.art") ? "Art" : "", TipTone::White});
    const float beauty = sim.roomStats().buildingBeauty(thing, false);
    if (std::fabs(beauty) >= 0.5f) {
        tip.lines.push_back({itemTipSigned(beauty, itemTipNum(beauty, 0)) + " Beauty", "", beauty < 0.0f ? TipTone::Red : TipTone::White});
    }
    if (def.has("stats.comfort")) {
        tip.lines.push_back({"Comfort " + itemTipShort(100.0 * def.number("stats.comfort", 0.0)) + "%", "", TipTone::White});
    }    if (const std::string effect = def.text("facility.effect"); !effect.empty()) {
        tip.lines.push_back({effect, "", TipTone::Green});  // what a grave, pod or workshop is for (facilities.md)
    }
}

}  // namespace

ItemTip describeItem(const Sim& sim, Entity thing) {
    ItemTip tip;
    const entt::registry& reg = sim.things().registry();
    if (thing == kNoEntity || !reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        return tip;
    }
    const DefDatabase& defs = sim.defs();
    const Thing& t = reg.get<Thing>(thing);
    const Def& def = defs.get(t.def);
    tip.valid = true;
    const ApparelStats& stats = sim.apparel().stats();
    const bool building = t.category == ThingCategory::Building;

    DefId stuff;
    if (const MadeOf* made = reg.try_get<MadeOf>(thing)) {
        stuff = made->stuff;
    } else if (const BuiltOf* built = reg.try_get<BuiltOf>(thing)) {
        stuff = built->stuff;
    }
    tip.title = itemTipCapital((stuff.valid() ? defs.get(stuff).label() + " " : std::string()) + def.label());

    if (const Quality* q = reg.try_get<Quality>(thing)) {
        tip.quality = q->level;
    } else if (!building && sim.crafting().hasQuality(t.def)) {
        tip.quality = stats.defaultQuality();
    }
    if (tip.quality >= 0) {
        tip.qualityLabel = stats.qualityName(tip.quality);
        tip.lines.push_back({itemTipCapital(tip.qualityLabel), "", TipTone::Quality});
    }
    if (const StackCount* stack = reg.try_get<StackCount>(thing)) {
        tip.count = std::max(1, stack->count);
    }

    const bool weapon = sim.combat().isGun(t.def) || sim.combat().isMeleeWeapon(t.def);
    if (weapon) {
        itemTipWeapon(sim, thing, def, tip);
    } else if (stats.isApparel(t.def)) {
        itemTipApparel(sim, thing, def, tip);
    } else if (building) {
        itemTipBuilding(sim, thing, def, tip);
    }

    // Wear: apparel by its durability, everything else by hit points.
    if (stats.isApparel(t.def)) {
        const float condition = ApparelStats::condition(reg, thing);
        tip.lines.push_back({condition <= 0.0f ? std::string("Tattered: needs repair") : "Durability " + itemTipNum(100.0 * condition, 0) + "%", "",
                             condition <= 0.0f ? TipTone::Red : TipTone::White});
    } else if (const HitPoints* hp = reg.try_get<HitPoints>(thing); hp != nullptr && hp->max > 0 && (weapon || building)) {
        tip.lines.push_back({"Durability " + std::to_string(hp->current) + " / " + std::to_string(hp->max), "",
                             hp->current * 2 < hp->max ? TipTone::Red : TipTone::White});
    }
    if (!building) {
        const double mass = stats.isApparel(t.def) ? stats.weightKg(reg, thing) : def.number("stats.mass", 0.0);
        if (mass > 0.0) {
            tip.lines.push_back({"Weight " + itemTipShort(mass) + " kg" + (tip.count > 1 ? " each" : ""), "", TipTone::White});
        }
    }

    // Green: what it does when worn or held, and when used.
    for (const std::string& key : def.keys("equippedStatOffsets")) {
        const double v = def.number(("equippedStatOffsets." + key).c_str(), 0.0);
        if (v != 0.0) {
            tip.lines.push_back({"Equip: " + itemTipStatName(key) + " " + itemTipStatValue(key, v), "", TipTone::Green});
        }
    }
    if (def.has("ingestible") && def.number("stats.nutrition", 0.0) > 0.0) {
        tip.lines.push_back({"Use: +" + itemTipShort(def.number("stats.nutrition", 0.0)) + " nutrition", "", TipTone::Green});
    }
    if (def.has("ingestible.drug") || def.has("ingestible.outcomeHediff")) {
        tip.lines.push_back({"Use: a drug", "", TipTone::Green});
    }
    if (reg.all_of<Tainted>(thing)) {
        tip.lines.push_back({"Tainted: worn by someone who died", "", TipTone::Red});
    }
    if (const Biocode* lock = reg.try_get<Biocode>(thing)) {
        const Colonist* owner = reg.valid(lock->owner) ? reg.try_get<Colonist>(lock->owner) : nullptr;
        tip.lines.push_back({owner != nullptr ? "Locked to " + (owner->nickName.empty() ? owner->firstName : owner->nickName) + ": nobody else can use it" : "Locked to an owner who is gone: nobody can use it",
                             "", TipTone::Red});
    } else if (def.flag("biocoded")) {
        tip.lines.push_back({"Locks to the first person who takes it in hand", "", TipTone::Green});
    }
    const std::string description = def.text("description");
    if (!description.empty()) {
        tip.lines.push_back({"\"" + description + "\"", "", TipTone::Flavour});
    }

    // Market value: the def's own (or its materials and work), plus its stuff, times the quality's factor.
    const RoomStats& roomStats = sim.roomStats();
    float value = building ? roomStats.baseMarketValue(t.def) : roomStats.itemMarketValue(t.def);
    if (stuff.valid()) {
        const double stuffCount = building ? def.number("costStuffCount", 0.0) : roomStats.itemStuffCount(t.def);
        value += static_cast<float>(stuffCount * defs.get(stuff).number("stats.marketValue", 0.0));
    }
    if (tip.quality >= 0) {
        value *= static_cast<float>(itemTipQualityNumber(defs, tip.quality, "marketValueFactor", 1.0));
    }
    if (reg.all_of<Biocode>(thing)) {
        value = 0.0f;  // as RimWorld's bonded weapons: worth nothing to anyone else
    }
    tip.marketValue = value;
    return tip;
}

}  // namespace colony
