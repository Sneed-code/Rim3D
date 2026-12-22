// Letters for events the narrator doesn't start (docs/design/letters.md). The texts are data/defs/Letters.
#include "ColonySim/Letters.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace colony {

namespace {

constexpr int64_t kLetterNamesEvery = 60;  // game seconds between looks at who our colonists are

LetterKind letterKindOf(const std::string& name) {
    for (int i = 0; i <= static_cast<int>(LetterKind::PositiveEvent); ++i) {
        if (name == letterKindName(static_cast<LetterKind>(i))) {
            return static_cast<LetterKind>(i);
        }
    }
    return LetterKind::NeutralEvent;
}

void letterReplace(std::string& text, const char* word, const std::string& with) {
    const std::size_t length = std::strlen(word);
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + with.size())) {
        text.replace(at, length, with);
    }
}

// A colonist of the player's: they have no Faction (FighterSystem::factionOf), or the player's.
bool letterIsOurs(const entt::registry& reg, Entity pawn) {
    if (!reg.valid(pawn) || !reg.all_of<Colonist>(pawn)) {
        return false;
    }
    const Faction* faction = reg.try_get<Faction>(pawn);
    return faction == nullptr || faction->id == kPlayerFaction;
}

std::string letterNumber(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%g", static_cast<double>(value));
    return buffer;
}

}  // namespace

LetterSystem::LetterSystem(const Things& things, const DefDatabase& defs, const GameTime& time)
    : things_(things), defs_(defs), time_(time) {
    for (const DefId id : defs_.idsOfKind("Letters")) {
        const Def& def = defs_.get(id);
        const std::string wanted = def.text("event");
        // eventTypeName answers "?" past the last type.
        for (int i = 0; std::strcmp(eventTypeName(static_cast<EventType>(i)), "?") != 0; ++i) {
            if (wanted != eventTypeName(static_cast<EventType>(i))) {
                continue;
            }
            Rule rule;
            rule.def = id;
            rule.message = def.text("message");
            rule.text = def.text("text");
            for (std::size_t n = 0; n < def.count("notDefs"); ++n) {
                rule.notDefs.push_back(def.textAt("notDefs", n));
            }
            rule.kind = letterKindOf(def.text("letter"));
            rule.aboutThing = def.text("who") == "thing";
            rule.aboutTarget = def.text("who") == "target";
            rule.notWithIncident = def.flag("notWithIncident");
            rule.quietSeconds = static_cast<int64_t>(def.number("quietHours", 1.0) * static_cast<double>(kSecondsPerHour));
            if (rules_.size() <= static_cast<std::size_t>(i)) {
                rules_.resize(static_cast<std::size_t>(i) + 1);
            }
            rules_[static_cast<std::size_t>(i)].push_back(std::move(rule));
            break;
        }
    }
    for (std::vector<Rule>& list : rules_) {
        std::stable_sort(list.begin(), list.end(), [](const Rule& a, const Rule& b) { return a.message.size() > b.message.size(); });
    }
}

const LetterSystem::Rule* LetterSystem::ruleFor(const Event& event) const {
    const std::size_t type = static_cast<std::size_t>(event.type);
    if (type >= rules_.size()) {
        return nullptr;
    }
    for (const Rule& rule : rules_[type]) {
        if (event.message.compare(0, rule.message.size(), rule.message) == 0) {
            const bool left = event.def.valid() && !rule.notDefs.empty() &&
                              std::find(rule.notDefs.begin(), rule.notDefs.end(), defs_.get(event.def).defName()) != rule.notDefs.end();
            return left ? nullptr : &rule;
        }
    }
    return nullptr;
}

void LetterSystem::noteNames() {
    names_.clear();
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, colonist] : reg.view<const Colonist>().each()) {
        if (letterIsOurs(reg, pawn)) {
            names_[pawn] = colonist.nickName.empty() ? colonist.firstName + " " + colonist.lastName : colonist.nickName;
        }
    }
    namesAt_ = time_.seconds;
}

bool LetterSystem::nameOf(Entity pawn, std::string& name) const {
    const auto known = names_.find(pawn);
    if (known == names_.end()) {
        return false;
    }
    name = known->second;
    return true;
}

std::string LetterSystem::labelOf(DefId def) const {
    return def.valid() ? defs_.get(def).label() : std::string("something");
}

std::string LetterSystem::fill(const Rule& rule, const Event& event, int events) const {
    std::string name = "Someone";
    nameOf(rule.aboutTarget ? event.target : event.thing, name);
    std::string other = "someone";
    nameOf(rule.aboutTarget ? event.thing : event.target, other);
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(event.thing) ? reg.try_get<Thing>(event.thing) : nullptr;
    std::string text = rule.text;
    letterReplace(text, "{def}", labelOf(event.def));
    letterReplace(text, "{label}", labelOf(thing != nullptr ? thing->def : event.def));
    letterReplace(text, "{count}", std::to_string(event.count));
    letterReplace(text, "{events}", std::to_string(events));
    letterReplace(text, "{days}", letterNumber(event.amount));
    letterReplace(text, "{where}", event.message.empty() ? std::string() : " at " + event.message);
    letterReplace(text, "{message}", event.message);
    letterReplace(text, "{name}", name);  // names last: they are free text
    letterReplace(text, "{other}", other);
    return text;
}

void LetterSystem::step(std::vector<Event>& events, std::size_t first) {
    if (rules_.empty()) {
        return;
    }
    struct Pending {
        const Rule* rule;
        Entity about;
        std::size_t event;
        int events;
    };
    std::vector<Pending> pending;
    const std::size_t end = events.size();
    bool incident = false;
    bool named = false;
    for (std::size_t i = first; i < end; ++i) {
        const Event& e = events[i];
        incident = incident || e.type == EventType::Letter;
        const Rule* rule = ruleFor(e);
        if (rule == nullptr) {
            continue;
        }
        Entity about = kNoEntity;
        if (rule->aboutThing || rule->aboutTarget) {
            about = rule->aboutThing ? e.thing : e.target;
            // One just recruited isn't in names_ yet. One who has just changed sides still is, and is wanted.
            if (!named && names_.count(about) == 0 && letterIsOurs(things_.registry(), about)) {
                noteNames();
                named = true;
            }
            if (names_.count(about) == 0) {
                continue;
            }
        }
        const auto same = std::find_if(pending.begin(), pending.end(),
                                       [&](const Pending& p) { return p.rule == rule && p.about == about; });
        if (same != pending.end()) {
            ++same->events;
        } else {
            pending.push_back(Pending{rule, about, i, 1});
        }
    }
    for (const Pending& p : pending) {
        if (p.rule->notWithIncident && incident) {
            continue;
        }
        const auto key = std::make_pair(static_cast<uint32_t>(p.rule->def.value), p.about);
        const auto last = sent_.find(key);
        if (last != sent_.end() && time_.seconds - last->second < p.rule->quietSeconds) {
            continue;
        }
        Event letter;
        letter.type = EventType::Letter;
        letter.def = p.rule->def;
        letter.thing = p.about;
        letter.cell = events[p.event].cell;
        letter.count = static_cast<int>(p.rule->kind);
        letter.message = fill(*p.rule, events[p.event], p.events);
        if (p.rule->quietSeconds > 0) {
            sent_[key] = time_.seconds;
        }
        events.push_back(std::move(letter));
    }
    // After the reading: whoever left in this step was still wanted by name.
    if (!named && (namesAt_ < 0 || time_.seconds - namesAt_ >= kLetterNamesEvery || time_.seconds < namesAt_)) {
        noteNames();
    }
}

}  // namespace colony
