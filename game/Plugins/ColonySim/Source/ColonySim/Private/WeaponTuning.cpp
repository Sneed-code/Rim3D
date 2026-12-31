// The master menu's pages of weapons and of the rules of fighting (docs/design/ability-tuning.md, "Weapons"). What is on them stands in
// Rules/WeaponTuning.json; the weapons themselves are found here, so a new one has its page the day its def is there.
#include "ColonySim/AbilityTuning.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

struct WeaponMenuNumber {
    std::string of;     // "melee", "gun", "grenade", "shot", "grenadeShot" or a Rules def's name
    std::string path;   // '*' for any one part of it
    std::string page;   // for a rule; empty: the page is named by what stands for the '*'
    std::string label;
    std::string help;
    std::string unit;
    double low = 0.0;
    double high = 0.0;
    bool hasHigh = false;
    bool whole = false;
    bool hideZero = false;   // a gun that has none can't be given one here
    bool hasMissing = false;  // every such weapon has it in the menu; without one of its own it is worth `missing`
    double missing = 0.0;
};

std::vector<std::string> weaponMenuParts(const std::string& path) {
    std::vector<std::string> parts;
    size_t from = 0;
    while (from <= path.size()) {
        const size_t dot = std::min(path.find('.', from), path.size());
        parts.push_back(path.substr(from, dot - from));
        from = dot + 1;
    }
    return parts;
}

// Whether `path` fits `pattern`; `star` is what stood for its (first) '*'.
bool weaponMenuFits(const std::string& pattern, const std::string& path, std::string& star) {
    const std::vector<std::string> want = weaponMenuParts(pattern);
    const std::vector<std::string> have = weaponMenuParts(path);
    if (want.size() != have.size()) {
        return false;
    }
    star.clear();
    for (size_t i = 0; i < want.size(); ++i) {
        if (want[i] == "*") {
            star = star.empty() ? have[i] : star;
        } else if (want[i] != have[i]) {
            return false;
        }
    }
    return true;
}

std::vector<WeaponMenuNumber> weaponMenuNumbers(const Def& menu) {
    std::vector<WeaponMenuNumber> out;
    for (size_t i = 0; i < menu.count("numbers"); ++i) {
        const std::string at = "numbers." + std::to_string(i) + ".";
        const auto text = [&](const char* key) { return menu.text((at + key).c_str()); };
        const auto number = [&](const char* key) { return menu.number((at + key).c_str(), 0.0); };
        WeaponMenuNumber n;
        n.of = text("of");
        n.path = text("path");
        n.page = text("page");
        n.label = text("label");
        n.help = text("help");
        n.unit = text("unit");
        n.low = number("low");
        n.high = number("high");
        n.hasHigh = menu.has((at + "high").c_str());
        n.whole = menu.flag((at + "whole").c_str());
        n.hideZero = menu.flag((at + "hideZero").c_str());
        n.hasMissing = menu.has((at + "missing").c_str());
        n.missing = number("missing");
        out.push_back(std::move(n));
    }
    return out;
}

}  // namespace

void AbilityTuning::addWeapons() {
    const Def* menu = defs_.find("Rules", "WeaponTuning");
    if (menu == nullptr) {
        return;
    }
    const std::vector<WeaponMenuNumber> numbers = weaponMenuNumbers(*menu);
    const Def* meleeRules = defs_.find("Rules", "MeleeRules");
    const auto put = [&](const Def& def, const WeaponMenuNumber& n, const std::string& path, double usual, const std::string& group,
                         const std::string& page, const std::string& label, const std::string& help) {
        if (n.hideZero && usual == 0.0) {
            return;
        }
        AbilityKnob k;
        k.def = def.id();
        k.path = path;
        k.key = def.kind() + "/" + def.defName() + "/" + path;
        k.group = group;
        k.page = page;
        k.label = label;
        k.help = help;
        k.unit = n.unit;
        k.usual = static_cast<float>(usual);
        k.low = std::min(static_cast<float>(n.low), k.usual);
        k.high = std::max(n.hasHigh ? static_cast<float>(n.high) : k.usual > 0.0f ? 4.0f * k.usual : 10.0f, k.usual);
        const float span = k.high - k.low;
        k.step = n.whole ? 1.0f : span > 200.0f ? 1.0f : span > 20.0f ? 0.1f : span > 2.0f ? 0.05f : span > 0.2f ? 0.005f : 0.001f;
        if (byKey_.emplace(k.key, knobs_.size()).second) {
            knobs_.push_back(std::move(k));
        }
    };
    // Every number of `def` the menu has a word for as an `of`, in the menu's order.
    const auto page = [&](const Def& def, const std::string& of, const std::string& group, const std::string& title, const std::string& note) {
        const std::vector<std::pair<std::string, double>> all = def.numbers();
        for (const WeaponMenuNumber& n : numbers) {
            if (n.of != of) {
                continue;
            }
            std::string help = n.help;
            if (!note.empty()) {
                help += (help.empty() ? "" : " ") + note;
            }
            bool found = false;
            for (const auto& [path, value] : all) {
                std::string star;
                if (!weaponMenuFits(n.path, path, star)) {
                    continue;
                }
                found = true;
                std::string label = n.label;
                if (of == "melee" && !star.empty() && def.count("tools") > 1) {  // which part of it: "Damage (blade)"
                    const std::string part = def.text(("tools." + star + ".label").c_str());
                    label += " (" + (part.empty() ? std::to_string(std::stoi(star) + 1) : part) + ")";
                }
                put(def, n, path, value, group, title, label, help);
            }
            if (!found && n.hasMissing) {
                double usual = n.missing;
                if (n.path == "reach" && meleeRules != nullptr) {
                    usual = meleeRules->number(("weaponReach." + def.defName()).c_str(), meleeRules->number("defaultWeaponReach", usual));
                }
                put(def, n, n.path, usual, group, title, n.label, help);
            }
        }
    };

    std::vector<const Def*> melee;
    std::vector<const Def*> guns;
    std::vector<const Def*> fixed;
    std::vector<const Def*> grenades;
    std::set<std::string> mounted;  // the guns of turrets and artillery
    std::map<std::string, std::vector<const Def*>> firedBy;
    for (const DefId id : defs_.idsOfKind("Things")) {
        for (const char* path : {"turret.gun", "artillery.gun"}) {
            if (const std::string gun = defs_.get(id).text(path); !gun.empty()) {
                mounted.insert(gun);
            }
        }
    }
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        if (const std::string shot = def.text("verbs.0.defaultProjectile"); !shot.empty()) {
            (mounted.count(def.defName()) > 0 ? fixed : guns).push_back(&def);
            firedBy[shot].push_back(&def);
        } else if (def.count("tools") > 0 && !def.has("race")) {
            melee.push_back(&def);
        } else if (def.has("thrown.projectile")) {
            grenades.push_back(&def);
            firedBy[def.text("thrown.projectile")].push_back(&def);
        }
    }
    // Two weapons of one name each say which they are.
    std::map<std::string, int> named;
    for (const auto* list : {&melee, &guns, &fixed, &grenades}) {
        for (const Def* def : *list) {
            ++named[def->label()];
        }
    }
    const auto title = [&](const Def& def) { return named[def.label()] > 1 ? def.label() + " (" + def.defName() + ")" : def.label(); };
    // A weapon's own shot stands on its page; one that several fire has a page by itself.
    const auto shoots = [&](const Def& def, const char* path, const char* of, const std::string& group) {
        const std::string shot = def.text(path);
        const Def* round = defs_.find("Projectiles", shot);
        if (round != nullptr && firedBy[shot].size() == 1) {
            page(*round, of, group, title(def), std::string());
        }
    };
    for (const Def* def : melee) {
        page(*def, "melee", "Melee weapons", title(*def), std::string());
    }
    for (const Def* def : guns) {
        page(*def, "gun", "Guns and bows", title(*def), std::string());
        shoots(*def, "verbs.0.defaultProjectile", "shot", "Guns and bows");
    }
    for (const Def* def : grenades) {
        page(*def, "grenade", "Grenades", title(*def), std::string());
        shoots(*def, "thrown.projectile", "grenadeShot", "Grenades");
    }
    for (const Def* def : fixed) {
        page(*def, "gun", "Turrets and artillery", title(*def), std::string());
        shoots(*def, "verbs.0.defaultProjectile", "shot", "Turrets and artillery");
    }
    for (const auto& [shot, users] : firedBy) {
        const Def* round = defs_.find("Projectiles", shot);
        if (round == nullptr || users.size() < 2) {
            continue;
        }
        std::string who;
        for (const Def* user : users) {
            who += (who.empty() ? "" : ", ") + title(*user);
        }
        page(*round, users.front()->has("thrown.projectile") ? "grenadeShot" : "shot", "Shots that several guns fire", round->label() + ": " + who,
             "For " + who + ".");
    }

    // The rules of fighting, page by page.
    const size_t before = knobs_.size();
    for (const WeaponMenuNumber& n : numbers) {
        const Def* rules = defs_.find("Rules", n.of);
        if (rules == nullptr) {
            continue;
        }
        for (const auto& [path, value] : rules->numbers()) {
            std::string star;
            if (weaponMenuFits(n.path, path, star)) {
                put(*rules, n, path, value, "Rules of fighting", n.page.empty() ? menu->text(("pages." + star).c_str(), star) : n.page, n.label, n.help);
            }
        }
    }
    // One page's numbers side by side, in the order the pages came up.
    std::map<std::string, size_t> order;
    for (size_t i = before; i < knobs_.size(); ++i) {
        order.emplace(knobs_[i].page, order.size());
    }
    std::stable_sort(knobs_.begin() + static_cast<std::ptrdiff_t>(before), knobs_.end(),
                     [&](const AbilityKnob& a, const AbilityKnob& b) { return order[a.page] < order[b.page]; });
    for (size_t i = before; i < knobs_.size(); ++i) {
        byKey_[knobs_[i].key] = i;
    }
}

}  // namespace colony
