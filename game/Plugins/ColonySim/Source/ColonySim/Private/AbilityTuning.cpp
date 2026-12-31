// The master menu of spells, moves and talents (docs/design/ability-tuning.md).
#include "ColonySim/AbilityTuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace colony {

namespace {

std::string abilityTuneTrim(const std::string& text) {
    const size_t from = text.find_first_not_of(" \t\r");
    const size_t to = text.find_last_not_of(" \t\r");
    return from == std::string::npos ? std::string() : text.substr(from, to - from + 1);
}

bool abilityTuneDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// "spell.surge.jumpRange" as words: "Jump range"; a place in a list is told apart: "Damage, 2nd".
std::string abilityTuneWords(const std::string& path) {
    std::vector<std::string> parts;
    size_t from = 0;
    while (from <= path.size()) {
        const size_t dot = std::min(path.find('.', from), path.size());
        parts.push_back(path.substr(from, dot - from));
        from = dot + 1;
    }
    std::string place;
    if (parts.size() > 1 && abilityTuneDigits(parts.back())) {
        const int n = std::atoi(parts.back().c_str()) + 1;
        place = ", " + std::to_string(n) + (n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th");
        parts.pop_back();
    }
    std::string words;
    for (const char c : parts.back()) {
        if (c >= 'A' && c <= 'Z') {
            words += ' ';
            words += static_cast<char>(c - 'A' + 'a');
        } else {
            words += c;
        }
    }
    if (!words.empty() && words[0] >= 'a' && words[0] <= 'z') {
        words[0] = static_cast<char>(words[0] - 'a' + 'A');
    }
    return words + place;
}

// The numbers that aren't for tuning: where a thing stands on a bar or a page.
bool abilityTuneSkips(const std::string& path) {
    static const std::set<std::string> kSkips = {"slot", "bar", "column", "row"};
    return kSkips.count(path) > 0;
}

// In steps from the usual value, so that it can always be had again.
float abilityTuneRound(float value, float usual, float step) { return step > 0.0f ? usual + std::round((value - usual) / step) * step : value; }

}  // namespace

AbilityTuning::AbilityTuning(const DefDatabase& defs) : defs_(defs) {
    const Def* menu = defs.find("Rules", "AbilityTuning");
    const auto kind = [&](const char* name, const char* group, bool martial) {
        for (const DefId id : defs.idsOfKind(name)) {
            const Def& def = defs.get(id);
            if ((def.number("focus", 0.0) > 0.0) == martial && !def.flag("abstract")) {
                add(def, group, menu);
            }
        }
    };
    kind("Abilities", "Martial arts", true);
    if (menu != nullptr) {
        for (size_t i = 0; i < menu->count("rules"); ++i) {
            if (const Def* rules = defs.find("Rules", menu->textAt("rules", i)); rules != nullptr) {
                add(*rules, "Rules", menu);
            }
        }
    }
    kind("Abilities", "Spells", false);
    kind("Powers", "Psychic powers", false);
    kind("Rifts", "Rifts", false);
    kind("Talents", "Talents", false);
    // Two of one name on a page: each says what it belongs to.
    std::map<std::string, int> times;
    const auto name = [](const AbilityKnob& k) { return k.group + "/" + k.page + "/" + k.label; };
    for (const AbilityKnob& k : knobs_) {
        ++times[name(k)];
    }
    for (AbilityKnob& k : knobs_) {
        std::string home = k.path.size() > 6 && k.path.compare(k.path.size() - 6, 6, ".value") == 0 ? k.path.substr(0, k.path.size() - 6) : k.path;
        const size_t dot = home.rfind('.');
        if (times[name(k)] > 1 && dot != std::string::npos) {
            const char c = k.label[0];
            k.label = abilityTuneWords(home.substr(0, dot)) + ": " + (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c) + k.label.substr(1);
        }
    }
    addWeapons();
}

float AbilityTuning::ruleWait(const Def& ability) const {
    const Def* rules = find("Rules", "AbilityRules");
    if (rules == nullptr) {
        return 0.0f;
    }
    const double dear = std::max(ability.number("mana", 0.0), ability.number("focus", 0.0));
    return static_cast<float>(rules->number(dear >= rules->number("dearFrom", 25.0) ? "waitDear" : "waitCheap", 0.0));
}

void AbilityTuning::add(const Def& def, const std::string& group, const Def* menu) {
    // A rules def may write a number as {"value", "min", "max", "name", "note"}: then that is its knob, and it says so itself.
    std::vector<std::pair<std::string, double>> numbers = def.numbers();
    const bool ruled = def.kind() == "Abilities" && !def.has("cooldown");
    if (ruled) {
        numbers.emplace_back("cooldown", static_cast<double>(ruleWait(def)));
    }
    for (const auto& [path, value] : numbers) {
        if (abilityTuneSkips(path)) {
            continue;
        }
        const size_t dot = path.rfind('.');
        const std::string last = dot == std::string::npos ? path : path.substr(dot + 1);
        const std::string home = dot == std::string::npos ? std::string() : path.substr(0, dot);
        const bool own = !home.empty() && def.has((home + ".value").c_str());
        if (own && last != "value") {
            continue;
        }
        AbilityKnob k;
        k.def = def.id();
        k.path = path;
        k.key = def.kind() + "/" + def.defName() + "/" + path;
        k.group = group;
        k.page = def.label();
        k.usual = static_cast<float>(value);
        k.label = abilityTuneWords(own ? home : path);
        const float size = std::max(std::fabs(k.usual), 0.05f);
        k.low = k.usual < 0.0f ? -4.0f * size : 0.0f;
        k.high = k.usual < 0.0f ? 0.0f : k.usual > 0.0f ? 4.0f * size : 10.0f;  // what is off can be switched on
        bool whole = false;
        // What the menu def says of a number of this name.
        if (menu != nullptr) {
            std::string bare = own ? home : path;
            if (const size_t end = bare.rfind('.'); end != std::string::npos && abilityTuneDigits(bare.substr(end + 1))) {
                bare = bare.substr(0, end);
            }
            if (const size_t end = bare.rfind('.'); end != std::string::npos) {
                bare = bare.substr(end + 1);
            }
            const std::string alone = "names." + def.defName() + "/" + bare;
            const std::string at = menu->has(alone.c_str()) ? alone : "names." + bare;
            if (menu->has(at.c_str())) {
                const std::string label = menu->text((at + ".label").c_str());
                const size_t comma = k.label.rfind(", ");
                if (!label.empty()) {
                    k.label = label + (comma != std::string::npos ? k.label.substr(comma) : std::string());
                }
                k.help = menu->text((at + ".help").c_str());
                k.unit = menu->text((at + ".unit").c_str());
                k.high = static_cast<float>(menu->number((at + ".high").c_str(), static_cast<double>(k.high)));
                whole = menu->number((at + ".whole").c_str(), 0.0) > 0.0;
            }
        }
        if (own) {
            k.label = def.text((home + ".name").c_str(), k.label);
            k.help = def.text((home + ".note").c_str(), k.help);
            k.unit = def.text((home + ".unit").c_str(), k.unit);
            k.low = static_cast<float>(def.number((home + ".min").c_str(), static_cast<double>(k.low)));
            k.high = static_cast<float>(def.number((home + ".max").c_str(), static_cast<double>(k.high)));
            whole = whole || (home.size() > 5 && home.compare(home.size() - 5, 5, "Steps") == 0);
            const std::string raw = def.json(path.c_str());
            if (raw == "true" || raw == "false") {
                k.onOff = whole = true;
                k.low = 0.0f;
                k.high = 1.0f;
            }
        }
        if (path.compare(0, 9, "requires.") == 0) {
            k.label = "Ranks it needs of " + abilityTuneWords(path);
            whole = true;
        }
        if (ruled && path == "cooldown") {
            k.follows = true;
            k.help = "It follows the rule for all (page Rules) until you change it here.";
            k.high = std::max(k.high, 120.0f);
        }
        if (path.compare(0, 4, "air.") == 0 && !k.label.empty()) {
            // The wave of air of a landing has a speed, a push and a reach of its own beside the move's.
            const char c = k.label[0];
            k.label = std::string("Wave of air: ") + (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c) + k.label.substr(1);
        }
        k.low = std::min(k.low, k.usual);
        k.high = std::max(k.high, k.usual);
        const float span = k.high - k.low;
        k.step = whole ? 1.0f : span > 2000.0f ? 10.0f : span > 200.0f ? 1.0f : span > 20.0f ? 0.1f : span > 2.0f ? 0.05f : span > 0.2f ? 0.005f : 0.001f;
        if (byKey_.emplace(k.key, knobs_.size()).second) {
            knobs_.push_back(std::move(k));
        }
    }
}

const AbilityKnob* AbilityTuning::knob(const std::string& key) const {
    const auto at = byKey_.find(key);
    return at != byKey_.end() ? &knobs_[at->second] : nullptr;
}

std::vector<AbilityTune> AbilityTuning::tidy(const std::vector<AbilityTune>& wanted) const {
    std::map<size_t, float> kept;
    for (const AbilityTune& t : wanted) {
        const auto at = byKey_.find(t.key);
        if (at == byKey_.end() || !std::isfinite(t.value)) {
            continue;
        }
        const AbilityKnob& k = knobs_[at->second];
        const float value = std::clamp(abilityTuneRound(t.value, k.usual, k.step), k.low, k.high);
        if (k.follows || std::fabs(value - k.usual) > 0.25f * k.step) {
            kept[at->second] = value;
        } else {
            kept.erase(at->second);
        }
    }
    std::vector<AbilityTune> out;
    out.reserve(kept.size());
    for (const auto& [i, value] : kept) {
        out.push_back(AbilityTune{knobs_[i].key, value});
    }
    return out;
}

bool AbilityTuning::set(const std::vector<AbilityTune>& wanted) {
    std::vector<AbilityTune> next = tidy(wanted);
    const bool same = next.size() == set_.size() &&
                      std::equal(next.begin(), next.end(), set_.begin(), [](const AbilityTune& a, const AbilityTune& b) { return a.key == b.key && a.value == b.value; });
    if (same) {
        return false;
    }
    set_ = std::move(next);
    over_.clear();
    tuned_.reset();
    std::map<uint32_t, std::vector<std::pair<std::string, double>>> byDef;
    for (const AbilityTune& t : set_) {
        const AbilityKnob& k = *knob(t.key);
        byDef[k.def.value].emplace_back(k.path, static_cast<double>(t.value));
    }
    for (const auto& [id, numbers] : byDef) {
        over_.emplace(id, defs_.get(DefId{id}).with(numbers));
    }
    if (!over_.empty()) {
        std::vector<const Def*> changed;
        for (const auto& [id, def] : over_) {
            changed.push_back(&def);
        }
        tuned_ = std::make_unique<DefDatabase>(defs_.with(changed));
    }
    return true;
}

float AbilityTuning::value(const std::string& key, float fallback) const {
    for (const AbilityTune& t : set_) {
        if (t.key == key) {
            return t.value;
        }
    }
    const AbilityKnob* k = knob(key);
    return k == nullptr ? fallback : k->follows ? ruleWait(get(k->def)) : k->usual;
}

const Def& AbilityTuning::get(DefId id) const {
    const auto at = over_.find(id.value);
    return at != over_.end() ? at->second : defs_.get(id);
}

const Def* AbilityTuning::find(const std::string& kind, const std::string& defName) const {
    const Def* def = defs_.find(kind, defName);
    return def != nullptr ? &get(def->id()) : nullptr;
}

std::string abilityTuningText(const std::vector<AbilityTune>& set) {
    std::string out;
    for (const AbilityTune& t : set) {
        char number[48];
        std::snprintf(number, sizeof number, "%.6g", static_cast<double>(t.value));
        out += t.key + " = " + number + "\n";
    }
    return out;
}

bool abilityTuningRead(const std::string& text, std::vector<AbilityTune>& out, std::string& error) {
    std::vector<AbilityTune> read;
    size_t from = 0;
    while (from < text.size()) {
        const size_t end = std::min(text.find('\n', from), text.size());
        const std::string line = abilityTuneTrim(text.substr(from, end - from));
        from = end + 1;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t equals = line.find('=');
        const std::string key = equals == std::string::npos ? std::string() : abilityTuneTrim(line.substr(0, equals));
        const std::string number = equals == std::string::npos ? std::string() : abilityTuneTrim(line.substr(equals + 1));
        char* stop = nullptr;
        const float value = std::strtof(number.c_str(), &stop);
        if (key.empty() || number.empty() || stop == nullptr || *stop != '\0' || !std::isfinite(value)) {
            error = "this line isn't a setting: " + line;
            return false;
        }
        read.push_back(AbilityTune{key, value});
    }
    out = std::move(read);
    return true;
}

}  // namespace colony
