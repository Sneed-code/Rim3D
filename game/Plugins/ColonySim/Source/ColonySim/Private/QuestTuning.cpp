// The quest tuning menu's knobs (docs/design/world-quests.md "The tuning menu").
#include "ColonySim/QuestTuning.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace colony {

namespace {

const Def* tuningDef(const DefDatabase& defs) {
    return defs.find("Rules", "QuestTuning");
}

// The slots of a text as plain words ("the guest"), and a capital in front.
std::string tuningWords(const Def& menu, std::string text) {
    for (size_t i = 0; i < menu.count("slots"); ++i) {
        const std::string at = "slots." + std::to_string(i);
        const std::string slot = menu.text((at + ".slot").c_str());
        const std::string word = menu.text((at + ".word").c_str());
        for (size_t from = text.find(slot); !slot.empty() && from != std::string::npos; from = text.find(slot, from + word.size())) {
            text.replace(from, slot.size(), word);
        }
    }
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

std::string tuningTrim(const std::string& text) {
    const size_t from = text.find_first_not_of(" \t\r");
    const size_t to = text.find_last_not_of(" \t\r");
    return from == std::string::npos ? std::string() : text.substr(from, to - from + 1);
}

}  // namespace

QuestTuning::QuestTuning(const DefDatabase& defs) {
    const Def* menu = tuningDef(defs);
    if (menu == nullptr) {
        return;
    }
    for (size_t i = 0; i < menu->count("knobs"); ++i) {
        const std::string at = "knobs." + std::to_string(i) + ".";
        const auto text = [&](const char* field) { return menu->text((at + field).c_str()); };
        const auto number = [&](const char* field, double fallback) { return static_cast<float>(menu->number((at + field).c_str(), fallback)); };
        QuestKnob k;
        k.key = text("key");
        k.group = text("group");
        k.label = text("label");
        k.help = text("help");
        k.unit = text("unit");
        k.low = number("low", 0.0);
        k.high = number("high", 1.0);
        k.step = number("step", 0.05);
        k.usual = number("usual", 1.0);
        // A knob on a number that has its home in another def starts at that number.
        if (const Def* home = defs.find(text("fromKind").c_str(), text("fromDef")); home != nullptr) {
            k.usual = static_cast<float>(home->number(text("fromField").c_str(), static_cast<double>(k.usual)));
        }
        knobs_.push_back(std::move(k));
    }
    for (size_t i = 0; i < menu->count("presets"); ++i) {
        const std::string at = "presets." + std::to_string(i) + ".";
        QuestPreset preset;
        preset.label = menu->text((at + "label").c_str());
        preset.help = menu->text((at + "help").c_str());
        for (const std::string& key : menu->keys((at + "values").c_str())) {
            // The knobs' names have dots in them, so the def writes them with a slash.
            std::string name = key;
            std::replace(name.begin(), name.end(), '/', '.');
            preset.set.push_back(QuestTune{name, static_cast<float>(menu->number((at + "values." + key).c_str(), 0.0))});
        }
        presets_.push_back(std::move(preset));
    }
    // How often something comes up against the others of its kind.
    const auto often = [&](const std::string& key, const std::string& group, const std::string& label, const std::string& help, float usual) {
        QuestKnob k;
        k.key = key;
        k.group = group;
        k.label = tuningWords(*menu, label);
        k.help = tuningWords(*menu, help);
        k.low = 0.0f;
        k.high = 5.0f;
        k.usual = usual;
        knobs_.push_back(std::move(k));
    };
    for (const DefId id : defs.idsOfKind("Incidents")) {
        const Def& def = defs.get(id);
        if (def.number("baseChance", 1.0) > 0.0) {  // the others have a day of their own
            often("incident." + def.defName(), "How likely each event is", def.label(), "Against the others of its side. 0 is never.", 1.0f);
        }
    }
    std::vector<const Def*> jobs;
    for (const DefId id : defs.idsOfKind("Quests")) {
        const Def& def = defs.get(id);
        if (def.flag("story") || def.flag("onlyAsked")) {
            continue;
        }
        // Words that are only known once there is somebody to ask ("{guest}") are not for the menu.
        const bool traveller = def.text("questType") == "Traveller";
        often("kind." + def.defName(), "Kinds of quest", def.label(), traveller ? "The traveller of the first day asks for one of these."
                                                                             : def.text("questType") == "Newcomer" ? def.text("help") : def.text("text"),
              static_cast<float>(def.number("weight", 1.0)));
        if (def.text("questType") == "Errand") {
            jobs.push_back(&def);
        }
    }
    for (const DefId id : defs.idsOfKind("ErrandTwists")) {
        const Def& def = defs.get(id);
        often("twist." + def.defName(), "Twists on the way", def.label(), std::string(), static_cast<float>(def.number("weight", 1.0)));
    }
    std::vector<std::string> foes;
    std::vector<std::string> places;
    for (const Def* def : jobs) {
        for (size_t i = 0; i < def->count("foes"); ++i) {
            if (const std::string foe = def->textAt("foes", i); std::find(foes.begin(), foes.end(), foe) == foes.end()) {
                foes.push_back(foe);
            }
        }
        for (size_t i = 0; i < def->count("places"); ++i) {
            if (const std::string place = def->textAt("places", i); std::find(places.begin(), places.end(), place) == places.end()) {
                places.push_back(place);
            }
        }
    }
    for (const std::string& foe : foes) {
        const Def* def = defs.find("Factions", foe);
        often("foe." + foe, "Who you face", def != nullptr ? def->label() : foe, std::string(), 1.0f);
    }
    for (const std::string& place : places) {
        const Def* def = defs.find("SiteKinds", place);
        often("place." + place, "Where they send you", def != nullptr ? def->label() : place, std::string(), 1.0f);
    }
    const Def* words = defs.find("QuestTexts", "QuestTexts");
    for (const Def* def : jobs) {
        for (size_t i = 0; i < def->count("endings"); ++i) {
            const std::string id = def->text(("endings." + std::to_string(i) + ".id").c_str());
            QuestKnob k;
            k.key = "ending." + def->defName() + "." + id;
            k.group = "Ways it can end";
            const std::string label = words != nullptr ? words->text(("jobs." + def->defName() + ".endings." + id + ".label").c_str()) : id;
            k.label = tuningWords(*menu, def->label()) + ": " + tuningWords(*menu, label);
            k.unit = "onoff";
            k.step = 1.0f;
            k.usual = 1.0f;
            knobs_.push_back(std::move(k));
        }
    }
    // Settings somebody exported from the menu and made the game's own (tools/quest_defaults.py).
    for (size_t i = 0; i < menu->count("shipped"); ++i) {
        const std::string at = "shipped." + std::to_string(i);
        const std::string key = menu->text((at + ".key").c_str());
        for (QuestKnob& k : knobs_) {
            if (k.key == key) {
                k.usual = std::clamp(static_cast<float>(menu->number((at + ".value").c_str(), static_cast<double>(k.usual))), k.low, k.high);
            }
        }
    }
}

bool QuestTuning::matches(const std::vector<QuestTune>& set, const QuestPreset& preset) const {
    return std::all_of(preset.set.begin(), preset.set.end(),
                       [&](const QuestTune& t) { return std::abs(value(set, t.key, t.value) - t.value) < 1.0e-4f; });
}

const QuestKnob* QuestTuning::knob(const std::string& key) const {
    const auto found = std::find_if(knobs_.begin(), knobs_.end(), [&](const QuestKnob& k) { return k.key == key; });
    return found != knobs_.end() ? &*found : nullptr;
}

float QuestTuning::value(const std::vector<QuestTune>& set, const std::string& key, float fallback) const {
    for (const QuestTune& t : set) {
        if (t.key == key) {
            return t.value;
        }
    }
    const QuestKnob* k = knob(key);
    return k != nullptr ? k->usual : fallback;
}

std::vector<QuestTune> QuestTuning::tidy(const std::vector<QuestTune>& wanted) const {
    std::vector<QuestTune> out;
    for (const QuestKnob& k : knobs_) {
        // The last word on a knob counts.
        const auto found = std::find_if(wanted.rbegin(), wanted.rend(), [&](const QuestTune& t) { return t.key == k.key; });
        if (found == wanted.rend() || !std::isfinite(found->value)) {
            continue;
        }
        const float held = std::clamp(found->value, k.low, k.high);
        if (std::abs(held - k.usual) > 0.0005f) {
            out.push_back(QuestTune{k.key, held});
        }
    }
    return out;
}

std::string questTuningText(const std::vector<QuestTune>& set) {
    std::string out = "# CRASHLANDED side quest settings\n";
    for (const QuestTune& t : set) {
        char number[40];
        std::snprintf(number, sizeof(number), "%.4g", static_cast<double>(t.value));
        out += t.key + " = " + number + "\n";
    }
    return out;
}

bool questTuningRead(const std::string& text, std::vector<QuestTune>& out, std::string& error) {
    out.clear();
    size_t from = 0;
    while (from < text.size()) {
        const size_t end = std::min(text.find('\n', from), text.size());
        const std::string line = tuningTrim(text.substr(from, end - from));
        from = end + 1;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t equals = line.find('=');
        const std::string key = equals != std::string::npos ? tuningTrim(line.substr(0, equals)) : std::string();
        const std::string number = equals != std::string::npos ? tuningTrim(line.substr(equals + 1)) : std::string();
        char* rest = nullptr;
        const float value = std::strtof(number.c_str(), &rest);
        if (key.empty() || number.empty() || rest == number.c_str() || *rest != '\0' || !std::isfinite(value)) {
            error = "this line is not a quest setting: " + line;
            out.clear();
            return false;
        }
        out.push_back(QuestTune{key, value});
    }
    return true;
}

}  // namespace colony
