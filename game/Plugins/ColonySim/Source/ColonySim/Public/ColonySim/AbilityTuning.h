#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

// The master menu of spells, moves and talents (sneed 2026-12-29: "a master menu to edit all the variables with these spells /
// abilities ... so i can tweak it and its a matter of locking it in later"; docs/design/ability-tuning.md).
//
// Every number of every Abilities, Talents, Powers and Rifts def, and of the Rules defs that Rules/AbilityTuning.json names, is a knob by itself,
// so a new spell has its page the day its def is there. The defs stay as they were read: what was changed lies over them as copies
// (`get`), a system reads its numbers through TunedDefs once at the start and again whenever something was changed. A game keeps
// only what was changed. tools/ability_defaults.py writes a copied text into the def files: that is the "locking in".

struct AbilityTune {
    std::string key;  // "Abilities/Fireball/spell.radius.1"
    float value = 0.0f;
};

struct AbilityKnob {
    std::string key;
    std::string page;    // the thing it belongs to, as the menu lists it: "fireball", "Focus"
    std::string group;   // "Martial arts", "Spells", "Talents", "Rules"
    std::string label;
    std::string help;
    std::string unit;    // "m", "s", "x", "kg", ""
    float low = 0.0f;
    float high = 1.0f;
    float step = 0.05f;
    float usual = 0.0f;  // what the game ships with
    bool onOff = false;  // 0 is off, 1 is on
    bool follows = false;  // the def doesn't hold it: until it is changed it is what the rule for all makes of it
    DefId def;
    std::string path;    // in the def
};

class COLONY_API AbilityTuning {
public:
    explicit AbilityTuning(const DefDatabase& defs);

    const std::vector<AbilityKnob>& knobs() const { return knobs_; }
    const AbilityKnob* knob(const std::string& key) const;
    // Known knobs only, each once, held to their range, those at their usual value left out, in the knobs' order.
    std::vector<AbilityTune> tidy(const std::vector<AbilityTune>& wanted) const;

    // Lays these over the defs, instead of what lay there. False when nothing is different.
    bool set(const std::vector<AbilityTune>& wanted);
    const std::vector<AbilityTune>& changed() const { return set_; }
    float value(const std::string& key, float fallback = 0.0f) const;

    // The def with what was changed.
    const Def& get(DefId id) const;
    const Def* find(const std::string& kind, const std::string& defName) const;
    // The whole database with what was changed; the game's own while nothing is. Weapons are read from this (docs/design/ability-tuning.md).
    const DefDatabase& all() const { return tuned_ != nullptr ? *tuned_ : defs_; }

private:
    void addWeapons();  // WeaponTuning.cpp
    void add(const Def& def, const std::string& group, const Def* menu);
    float ruleWait(const Def& ability) const;  // the wait of one that has none of its own

    const DefDatabase& defs_;
    std::vector<AbilityKnob> knobs_;
    std::map<std::string, size_t> byKey_;
    std::vector<AbilityTune> set_;
    std::map<uint32_t, Def> over_;
    std::unique_ptr<DefDatabase> tuned_;
};

// The defs as a system reads them: with or without what the master menu changed.
class COLONY_API TunedDefs {
public:
    TunedDefs(const DefDatabase& defs) : defs_(defs) {}  // NOLINT: meant to convert
    TunedDefs(const DefDatabase& defs, const AbilityTuning& tuning) : defs_(defs), tuning_(&tuning) {}
    const Def& get(DefId id) const { return tuning_ != nullptr ? tuning_->get(id) : defs_.get(id); }
    const Def* find(const std::string& kind, const std::string& defName) const {
        return tuning_ != nullptr ? tuning_->find(kind, defName) : defs_.find(kind, defName);
    }
    std::vector<DefId> idsOfKind(const std::string& kind) const { return defs_.idsOfKind(kind); }
    DefId idOf(const std::string& kind, const std::string& defName) const { return defs_.idOf(kind, defName); }
    const DefDatabase& all() const { return defs_; }

private:
    const DefDatabase& defs_;
    const AbilityTuning* tuning_ = nullptr;
};

// The settings as text, a "key = value" line each: what the menu keeps in a file and copies to the clipboard.
COLONY_API std::string abilityTuningText(const std::vector<AbilityTune>& set);
// Reads it back; lines that are empty or start with # are skipped. False if a line is none of these (`error` says which).
COLONY_API bool abilityTuningRead(const std::string& text, std::vector<AbilityTune>& out, std::string& error);

}  // namespace colony
